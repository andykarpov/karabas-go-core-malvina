/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О67: tnfscore.h */
#include <string.h>
#include "tnfscore.h"

enum { MOUNT = 0x00, UMOUNT = 0x01, OPENDIR = 0x10, READDIR = 0x11, CLOSEDIR = 0x12, OPENDIRX = 0x17, READDIRX = 0x18, READ = 0x21, CLOSE = 0x23, LSEEK = 0x25, OPEN = 0x29 };
#define TRIES 5
#define RETRY_MAX 8000

static uint32_t le16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }

static int build(struct tnfs *t, uint8_t *q, int cmd, const uint8_t *body, int n)
{
	q[0] = (uint8_t)t->sid;
	q[1] = (uint8_t)(t->sid >> 8);
	q[2] = ++t->seq;
	q[3] = (uint8_t)cmd;
	if (n) memcpy(q + 4, body, (size_t)n);
	return n + 4;
}
static void post(struct tnfs *t, int cmd, const uint8_t *body, int n)   /* no answer waited for: a farewell */
{
	uint8_t q[16];
	t->io.send(t->io.ctx, q, build(t, q, cmd, body, n));
}
static int once(struct tnfs *t, int cmd, const uint8_t *body, int n, int tries)
{
	uint8_t q[TN_PATH + 60];
	int len = build(t, q, cmd, body, n), before = t->resent;
	uint32_t wait = t->retry;
	t->resent = 0;
	for (int k = 0; k < tries; k++, wait = wait * 2 > RETRY_MAX ? RETRY_MAX : wait * 2) {
		if (k) t->resent = 1;
		int r = t->io.send(t->io.ctx, q, len);
		if (r < 0) return r;
		uint32_t t0 = t->io.ms(t->io.ctx), gone;
		while ((gone = t->io.ms(t->io.ctx) - t0) < wait) {
			r = t->io.recv(t->io.ctx, t->b, sizeof t->b, wait - gone);
			if (r < 0) return r;
			if (r < 5) continue;
			if (before && t->b[2] == (uint8_t)(q[2] - 1)) {         /* two answers to the last one: not lost, we were in a hurry */
				before = 0;
				t->retry = t->retry * 2 > RETRY_MAX ? RETRY_MAX : t->retry * 2;
			}
			if (t->b[2] != q[2] || t->b[3] != q[3]) continue;       /* late or foreign */
			if (cmd != MOUNT && le16(t->b) != t->sid && t->b[4] != TN_ESESSION) continue;
			t->len = r - 5;
			return t->b[4];
		}
	}
	return TN_ESILENT;
}
static int call(struct tnfs *t, int cmd, const uint8_t *body, int n, int tries)
{
	for (int k = 0;; k++) {
		int r = once(t, cmd, body, n, tries);
		if (r != TN_EAGAIN || k == 9) return r;
		uint32_t ms = t->len >= 2 ? le16(t->b + 5) : 500, t0 = t->io.ms(t->io.ctx), gone;       /* busy: it says how long */
		if (ms > RETRY_MAX) ms = RETRY_MAX;
		while ((gone = t->io.ms(t->io.ctx) - t0) < ms) {
			uint8_t skip[8];
			if ((r = t->io.recv(t->io.ctx, skip, sizeof skip, ms - gone)) < 0) return r;
		}
	}
}

int tn_mount(struct tnfs *t)
{
	static const uint8_t body[] = { 2, 1, '/', 0, 0, 0 };           /* version 1.2; the root, no user, no password */
	t->sid = 0;
	t->retry = 1000;
	int r = call(t, MOUNT, body, sizeof body, 4);
	if (r) return r;
	t->sid = (uint16_t)le16(t->b);
	t->retry = t->len >= 4 ? le16(t->b + 7) : 1000;                 /* not to be asked again sooner */
	if (t->retry < 1000) t->retry = 1000;
	if (t->retry > RETRY_MAX) t->retry = RETRY_MAX;
	return 0;
}
void tn_umount(struct tnfs *t) { if (t->sid) post(t, UMOUNT, 0, 0); t->sid = 0; }

static int has_end(const uint8_t *p, int n) { return n > 0 && memchr(p, 0, (size_t)n) != 0; }
static int dots(const char *s) { return !strcmp(s, ".") || !strcmp(s, "..") || !*s || strchr(s, '/') != 0; }

static int list_x(struct tnfs *t, const char *path, const char *pattern, int (*put)(void *, const struct tn_entry *), void *ctx)
{
	uint8_t q[TN_PATH + 50] = { 0, 0, 0, 0 }, h[2] = { 0, 0 };      /* folders first, by name, all of them */
	int n = 4, pl = pattern ? (int)strlen(pattern) : 0, r, lost = 0;
	uint32_t all, got = 0;
	if (pl > 40) return TN_ELONG;
	if (pl) memcpy(q + n, pattern, (size_t)pl);
	q[n += pl] = 0;
	n++;
	strcpy((char *)q + n, path);
	n += (int)strlen(path) + 1;
	if ((r = call(t, OPENDIRX, q, n, 3)) != 0) return r;
	if (t->len < 3) return TN_EBAD;
	h[0] = t->b[5];
	all = le16(t->b + 6);
	for (;;) {
		if ((r = call(t, READDIRX, h, 2, TRIES)) != 0) break;
		lost |= t->resent;
		const uint8_t *p = t->b + 9;
		int left = t->len - 4, c = t->b[5];
		if (left < 0) { r = TN_EBAD; break; }
		for (int k = 0; k < c && !r; k++) {
			if (left < 14 || !has_end(p + 13, left - 13)) { r = TN_EBAD; break; }
			struct tn_entry e = { (const char *)p + 13, le32(p + 1), le32(p + 5), p[0] & 1, 1 };
			int l = 14 + (int)strlen(e.name);
			got++;
			if (!dots(e.name)) r = put(ctx, &e);
			p += l;
			left -= l;
		}
		if (r) break;
		if (!c || (t->b[6] & 1)) { r = TN_EOF; break; }
	}
	if (r == TN_ESESSION || r == TN_ESILENT) return r;
	post(t, CLOSEDIR, h, 1);
	if (r != TN_EOF) return r;
	return lost && got != all ? TN_ESHORT : 0;      /* a server that does not answer again: some are missed */
}
static int list_plain(struct tnfs *t, const char *path, const char *pattern, int (*put)(void *, const struct tn_entry *), void *ctx)
{
	uint8_t h;
	int r = call(t, OPENDIR, (const uint8_t *)path, (int)strlen(path) + 1, TRIES);
	if (r) return r;
	if (t->len < 1) return TN_EBAD;
	h = t->b[5];
	while ((r = call(t, READDIR, &h, 1, TRIES)) == 0) {
		if (!has_end(t->b + 5, t->len)) { r = TN_EBAD; break; }
		struct tn_entry e = { (const char *)t->b + 5, 0, 0, 0, 0 };
		if (dots(e.name) || (pattern && !tn_match(e.name, pattern))) continue;
		if ((r = put(ctx, &e)) != 0) break;
	}
	if (r == TN_ESESSION || r == TN_ESILENT) return r;
	post(t, CLOSEDIR, &h, 1);
	return r == TN_EOF ? 0 : r;
}
int tn_list(struct tnfs *t, const char *path, const char *pattern, int (*put)(void *, const struct tn_entry *), void *ctx)
{
	int r = 0;
	if (strlen(path) >= TN_PATH) return TN_ELONG;
	for (int k = 0; k < 3; k++) {
		if (k && (r = put(ctx, 0)) != 0) return r;
		if (!t->sid && (r = tn_mount(t)) != 0) return r;
		if (!t->plain) {
			r = list_x(t, path, pattern, put, ctx);
			if (r == TN_ENOSYS || (r == TN_ESILENT && !k)) {        /* some servers say nothing to what they do not know */
				int silent = r == TN_ESILENT;
				if ((r = put(ctx, 0)) != 0) return r;
				if (silent && (r = tn_mount(t)) != 0) return r;
				t->plain = 1;
				r = list_plain(t, path, pattern, put, ctx);
				if (r < 0 || r == TN_ESESSION) t->plain = 0;
			}
		} else r = list_plain(t, path, pattern, put, ctx);
		if (r != TN_ESESSION && r != TN_ESILENT && r != TN_ESHORT) return r;
		if (r != TN_ESHORT) t->sid = 0;         /* the server forgot us */
	}
	return r;
}

int tn_get(struct tnfs *t, const char *path, uint32_t size, int (*put)(void *, const uint8_t *, int), void *ctx)
{
	uint8_t q[TN_PATH + 8] = { 1, 0, 0, 0 }, rd[3] = { 0, 0, 2 }, sk[6];     /* for reading; 512 bytes at once */
	int r, open = 0, seek = 0, lives = 3, vain = 0;
	uint32_t off = 0;
	if (strlen(path) >= TN_PATH) return TN_ELONG;
	strcpy((char *)q + 4, path);
	for (;;) {
		r = t->sid ? 0 : tn_mount(t);
		if (r) return r;
		if (!open) {
			r = call(t, OPEN, q, 5 + (int)strlen(path), TRIES);
			if (!r && t->len < 1) return TN_EBAD;
			if (!r) { rd[0] = t->b[5]; open = 1; seek = off != 0; }
		}
		if (!r && seek) {
			sk[0] = rd[0]; sk[1] = 0;
			for (int k = 0; k < 4; k++) sk[2 + k] = (uint8_t)(off >> 8 * k);
			r = call(t, LSEEK, sk, 6, TRIES);
			if (!r) seek = 0;
		}
		if (!r) {
			r = call(t, READ, rd, 3, TRIES);
			if ((!r || r == TN_EOF) && t->resent) {         /* was it read once or twice there? again from the known place */
				if (++vain > 8) { r = TN_ESILENT; break; }
				seek = 1;
				continue;
			}
		}
		if (r == TN_ESESSION || r == TN_ESILENT) {              /* forgotten: from the place reached */
			if (!lives--) return r;
			t->sid = 0;
			open = 0;
			continue;
		}
		if (r) break;
		int n = t->len < 2 ? 0 : (int)le16(t->b + 5);
		if (!n || n > 512 || n > t->len - 2) { r = TN_EBAD; break; }
		if ((r = put(ctx, t->b + 7, n)) != 0) break;
		off += (uint32_t)n;
		vain = 0;
		lives = 3;
	}
	if (open) post(t, CLOSE, rd, 1);
	if (r != TN_EOF) return r;
	return size != 0xFFFFFFFFu && off != size ? TN_ESHORT : 0;
}

int tn_join(char *out, int size, const char *dir, const char *name)
{
	size_t d = strlen(dir), n = strlen(name);
	int s = !d || dir[d - 1] != '/';
	if (d + (size_t)s + n + 1 > (size_t)size) return TN_ELONG;
	memmove(out, dir, d);
	if (s) out[d++] = '/';
	memcpy(out + d, name, n + 1);
	return 0;
}
void tn_up(char *path)
{
	char *p = strrchr(path, '/');
	if (p) p[p == path] = 0;
}
static int utf8(const uint8_t *s)       /* the bytes of a right character, 0: it is not */
{
	int n = s[0] < 0x80 ? 1 : s[0] >= 0xC2 && s[0] < 0xE0 ? 2 : (s[0] & 0xF0) == 0xE0 ? 3 : 0;      /* over 3: none in FAT's UCS-2 here */
	for (int k = 1; k < n; k++) if ((s[k] & 0xC0) != 0x80) return 0;
	if (n == 3 && ((s[0] == 0xE0 && s[1] < 0xA0) || (s[0] == 0xED && s[1] >= 0xA0))) return 0;
	return n;
}
static int clean(char *out, int size, const char *name, const char *no)
{
	const uint8_t *s = (const uint8_t *)name;
	int o = 0;
	while (*s) {
		int n = utf8(s);
		if (o + (n ? n : 1) >= size) break;
		if (!n || *s < 32 || *s == 127 || strchr(no, *s)) { out[o++] = '_'; s++; continue; }
		while (n--) out[o++] = (char)*s++;
	}
	out[o] = 0;
	return o;
}
void tn_shown(char *out, int size, const char *name) { clean(out, size, name, ""); }
void tn_local(char *out, int size, const char *name)
{
	int o = clean(out, size, name, "\"*/:<>?\\|");
	for (int k = o - 1; k >= 0 && (out[k] == '.' || out[k] == ' '); k--) out[k] = '_';      /* FAT drops them at the end */
	if (!o && size > 1) strcpy(out, "_");
}
static int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int glob(const char *s, const char *p)
{
	const char *star = 0, *back = 0;
	while (*s) {
		if (*p == '*') { star = ++p; back = s; }
		else if (*p && (*p == '?' || low(*p) == low(*s))) { p++; s++; }
		else if (star) { p = star; s = ++back; }
		else return 0;
	}
	while (*p == '*') p++;
	return !*p;
}
int tn_match(const char *name, const char *what)
{
	if (strpbrk(what, "*?")) return glob(name, what);
	size_t n = strlen(what);
	for (;; name++) {
		size_t k = 0;
		while (k < n && name[k] && low(name[k]) == low(what[k])) k++;
		if (k == n) return 1;
		if (!*name) return 0;
	}
}
