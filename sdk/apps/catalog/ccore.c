/* Malvina OS (О24): the core of Catalog.mvx (ccore.h). */
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include "ccore.h"
#include "bearssl_hash.h"
#include "bearssl_rsa.h"

static int b64(int c)
{
	return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
}
static int signature(const char *s, uint8_t sig[256])   /* 344 characters: 256 bytes, two '=' */
{
	uint32_t acc = 0, n = 0;
	for (int k = 0; k < 342; k++) {
		int v = b64((uint8_t)s[k]);
		if (v < 0) return 0;
		acc = acc << 6 | (uint32_t)v;
		if ((k & 3) == 3) for (int i = 16; i >= 0; i -= 8) sig[n++] = (uint8_t)(acc >> i);
	}
	sig[n] = (uint8_t)(acc >> 4);
	return !(acc & 15) && s[342] == '=' && s[343] == '=' && s[344] == '\n';       /* the last character's spare bits: 0, one text for one signature */
}
static int signed_by(const uint8_t key[256], const char *body, uint32_t n, const uint8_t sig[256])
{
	uint8_t want[32], got[32], e = 3;
	br_sha256_context h;
	br_rsa_public_key pk = { (unsigned char *)key, 256, &e, 1 };
	br_sha256_init(&h);
	br_sha256_update(&h, body, n);
	br_sha256_out(&h, got);
	return br_rsa_i15_pkcs1_vrfy(sig, 256, BR_HASH_OID_SHA256, 32, &pk, want) && !memcmp(want, got, 32);
}

int cat_hex(const char *s, uint8_t sum[32])
{
	for (int k = 0; k < 64; k++) {
		int c = (uint8_t)s[k], v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
		if (v < 0) return 0;
		sum[k / 2] = (uint8_t)(k & 1 ? sum[k / 2] | v : v << 4);
	}
	return 1;
}
static const char *num(const char *s, uint32_t *v)
{
	uint32_t n = 0;
	int k = 0;
	for (; *s >= '0' && *s <= '9'; s++) { if (++k > 9) return 0; n = n * 10 + (uint32_t)(*s - '0'); }
	*v = n;
	return k ? s : 0;
}
static const char *sum_bytes(const char *s, uint8_t sum[32], uint32_t *n)     /* "<sum> <bytes>": what follows */
{
	if (!cat_hex(s, sum) || s[64] != ' ') return 0;
	return num(s + 65, n);
}
static int ids_ok(const char *s) { size_t n = strspn(s, "abcdefghijklmnopqrstuvwxyz0123456789-"); return n && n <= 24 && !s[n]; }

static char *body_of(char *t, uint32_t n, uint32_t max, const uint8_t key[256], int *e)    /* what follows the signature, when it is right */
{
	uint8_t sig[256];
	*e = CE_SIG;
	if (n < 349 || n > max || strncmp(t, "sig ", 4) || !signature(t + 4, sig)) return 0;
	t += 349;
	n -= 349;
	if (!signed_by(key, t, n, sig)) return 0;
	*e = CE_TEXT;
	return strlen(t) == n ? t : 0;
}
static int os_of(const char *a, int32_t *os)             /* "0.12" */
{
	uint32_t v, lo;
	const char *q = num(a, &v);
	if (!q || *q != '.' || !(q = num(q + 1, &lo)) || *q || v > 255 || lo > 255) return 0;
	*os = (int32_t)(v << 8 | lo);
	return 1;
}
static int file_of(struct cat *c, struct cat_pkg *p, const char *a, int keep)
{
	struct cat_file x, *f = keep ? &c->file[c->nfiles] : &x;
	if (keep && (c->nfiles == CAT_MAX * 4 || p->nfiles == CAT_FILES)) return 0;
	const char *q = sum_bytes(a, f->sum, &f->bytes);
	if (!q || *q != ' ' || !f->bytes || strlen(q + 1) > 80) return 0;
	f->place = q + 1;
	if (keep) { c->nfiles++; p->nfiles++; p->bytes += f->bytes; }
	return 1;
}
int cat_open(char *t, uint32_t n, const uint8_t key[256], int32_t os, struct cat *c)
{
	static const char *const kinds[CK_N] = { "game", "app", "net", "system" };
	uint32_t v;
	int bad;
	memset(c, 0, sizeof *c);
	if (!(t = body_of(t, n, CAT_TEXT, key, &bad))) return bad;
	if (strncmp(t, "malvina-catalog 1\n", 18)) return strncmp(t, "malvina-catalog ", 16) ? CE_TEXT : CE_NEW;
	struct cat_pkg *p = 0;
	for (char *s = t + 18, *e; *s; s = e + 1) {
		if (!(e = strchr(s, '\n'))) return CE_TEXT;
		*e = 0;
		char *a = strchr(s, ' ');
		if (a) *a++ = 0;
		else if (!strcmp(s, "done")) return !p && c->n && c->serial && c->icons_bytes == (uint32_t)c->n * CAT_ICON && !e[1] ? CE_OK : CE_TEXT;
		else if (!strcmp(s, "end")) {
			if (!p || !p->ver || !p->show || !p->name[0] || !p->about[0] || !p->nfiles || p->os < 0 || p->kind < 0) return CE_TEXT;
			if (!p->name[1]) p->name[1] = p->name[0];
			if (!p->about[1]) p->about[1] = p->about[0];
			if (!p->news[1]) p->news[1] = p->news[0];
			if (!p->name[2]) p->name[2] = p->name[0];   /* no Ukrainian: the English (user, 2026-12-21) */
			if (!p->about[2]) p->about[2] = p->about[0];
			if (!p->news[2]) p->news[2] = p->news[0];
			if (p->new_show) p->news[0] = p->news[1] = p->news[2] = 0;     /* the news are of the latest */
			p = 0;
			continue;
		} else return CE_TEXT;
		if (!p) {
			if (!strcmp(s, "serial")) { const char *q = num(a, &c->serial); if (!q || *q) return CE_TEXT; }
			else if (!strcmp(s, "icons")) { const char *q = sum_bytes(a, c->icons, &c->icons_bytes); if (!q || *q) return CE_TEXT; }
			else if (!strcmp(s, "changes")) { const char *q = sum_bytes(a, c->chg, &c->chg_bytes); if (!q || *q || c->chg_bytes > CHG_TEXT) return CE_TEXT; }
			else if (!strcmp(s, "id")) {
				if (c->n == CAT_MAX || !ids_ok(a)) return CE_TEXT;
				p = &c->p[c->n++];
				p->id = a;
				p->os = p->kind = -1;
				p->file0 = c->nfiles;
			}
			continue;                       /* a line of a later catalogue: passed over */
		}
		const char *end = strlen(s) > 3 ? s + strlen(s) - 3 : s;
		int ru = !strcmp(end, ".ru") ? 1 : !strcmp(end, ".uk") ? 2 : 0;
		if (ru) s[strlen(s) - 3] = 0;
		if (!strcmp(s, "ver")) { const char *q = num(a, &v); if (!q || *q || v > 999999) return CE_TEXT; p->ver = (int32_t)v; }
		else if (!strcmp(s, "show")) { if (strlen(a) > 11) return CE_TEXT; p->show = a; }
		else if (!strcmp(s, "name")) p->name[ru] = a;
		else if (!strcmp(s, "about")) p->about[ru] = a;
		else if (!strcmp(s, "news")) p->news[ru] = a;
		else if (!strcmp(s, "kind")) { for (int k = 0; k < CK_N; k++) if (!strcmp(a, kinds[k])) p->kind = k; if (p->kind < 0) p->kind = CK_APP; }
		else if (!strcmp(s, "os")) { if (p->olds || !os_of(a, &p->os)) return CE_TEXT; }
		else if (!strcmp(s, "file")) { if (p->olds || !file_of(c, p, a, 1)) return CE_TEXT; }
		else if (!strcmp(s, "changes")) { const char *q = sum_bytes(a, p->chg, &p->chg_bytes); if (!q || *q || p->chg_bytes > CHG_TEXT || p->olds) return CE_TEXT; }
		else if (!strcmp(s, "old")) {           /* О34: "<ver> <show> <os>", newest first */
			char *sh = strchr(a, ' '), *o = sh ? strchr(sh + 1, ' ') : 0;
			int32_t oos;
			if (!o || p->os < 0 || !p->nfiles) return CE_TEXT;
			*sh++ = 0;
			*o++ = 0;
			const char *q = num(a, &v);
			int32_t before = p->olds < 0 ? -p->olds : p->olds ? p->olds : p->ver;     /* each older than the one before */
			if (!q || *q || !v || v >= (uint32_t)before || !*sh || strlen(sh) > 11 || !os_of(o, &oos)) return CE_TEXT;
			int take = p->os > os && oos <= os;     /* the first that fits: the latest for this system */
			if (take) {
				p->new_show = p->show;
				p->new_os = p->os;
				p->ver = (int32_t)v;
				p->show = sh;
				p->os = oos;
				c->nfiles = p->file0;
				p->nfiles = 0;
				p->bytes = 0;
			}
			p->olds = take ? -(int32_t)v : (int32_t)v;
		} else if (!strcmp(s, "ofile")) { if (!p->olds || !file_of(c, p, a, p->olds < 0)) return CE_TEXT; }
	}
	return CE_TEXT;                                 /* no "done" */
}

int chg_open(char *t, uint32_t n, struct chg *h)
{
	memset(h, 0, sizeof *h);
	if (n > CHG_TEXT || strlen(t) != n) return CE_TEXT;
	struct chg_ver *v = 0;
	for (char *s = t, *e; *s; s = e + 1) {
		if (!(e = strchr(s, '\n'))) return CE_TEXT;
		*e = 0;
		for (const char *c = s; *c; c++) if ((uint8_t)*c < 32) return CE_TEXT;
		if (!*s || *s == '#') continue;
		if (s[0] == '=' && s[1] == ' ') {
			char *sh = s + 2, *d = strchr(sh, ' ');
			if (h->nv == CHG_VERS || (v && !v->n) || !d || d == sh || d - sh > 11) return CE_TEXT;
			*d++ = 0;
			for (int k = 0; k < 10; k++) if (k == 4 || k == 7 ? d[k] != '-' : d[k] < '0' || d[k] > '9') return CE_TEXT;
			if (d[10]) return CE_TEXT;
			v = &h->v[h->nv++];
			v->show = sh;
			v->date = d;
			v->item0 = h->ni;
			continue;
		}
		int l = (s[0] == 'r' && s[1] == 'u' && s[2] == ' ') ? 1 : (s[0] == 'u' && s[1] == 'k' && s[2] == ' ') ? 2 : 0;
		if (!v) return CE_TEXT;
		if (l) {
			if (!v->n || h->item[h->ni - 1][l] || !s[3]) return CE_TEXT;
			h->item[h->ni - 1][l] = s + 3;
		} else {
			if (h->ni == CHG_ITEMS) return CE_TEXT;
			h->item[h->ni++][0] = s;
			v->n++;
		}
	}
	if (!h->nv || !v->n) return CE_TEXT;
	for (int k = 0; k < h->ni; k++) for (int l = 1; l < 3; l++) if (!h->item[k][l]) h->item[k][l] = h->item[k][0];
	return CE_OK;
}

static int sys_place(const char *s, int k)
{
	if (k <= SYSD_START) return !strcmp(s, k ? "start.mvx" : "kernel.mvx");
	if (strlen(s) > 80 || (strncmp(s, "Programs/", 9) && strncmp(s, "System/", 7)) || !strncmp(s, "System/Settings/", 16)) return 0;
	for (; *s; s++) if ((uint8_t)*s < 32 || strchr("\\:*?\"<>|", *s) || (*s == '/' && (!s[1] || s[1] == '/' || s[1] == '.'))) return 0;
	return 1;
}
int sysd_open(char *t, uint32_t n, const uint8_t key[256], uint32_t img, struct sysd *d)
{
	int bad, named = 0, ru = 0, uk = 0;
	memset(d, 0, sizeof *d);
	if (!(t = body_of(t, n, SYSD_TEXT, key, &bad))) return bad;
	if (strncmp(t, "malvina-system 1\n", 17)) return strncmp(t, "malvina-system ", 15) ? CE_TEXT : CE_NEW;
	for (char *s = t + 17, *e; *s; s = e + 1) {
		if (!(e = strchr(s, '\n'))) return CE_TEXT;
		*e = 0;
		char *a = strchr(s, ' ');
		const char *q;
		if (!a) {
			if (strcmp(s, "done") || e[1] || !d->ver || !d->show || d->n <= SYSD_START || ru != d->nnews || (uk && uk != ru)) return CE_TEXT;
			for (int k = uk; k < ru; k++) d->news[k][2] = d->news[k][0];
			for (int k = 0; k < d->n; k++) {
				if (!named) d->want[k] = k != SYSD_START;
				if (d->want[k]) d->bytes += d->file[k].bytes;
			}
			return CE_OK;
		}
		*a++ = 0;
		if (!strcmp(s, "ver")) { if (!(q = num(a, &d->ver)) || *q) return CE_TEXT; }
		else if (!strcmp(s, "show")) { if (strlen(a) > 11) return CE_TEXT; d->show = a; }
		else if (!strcmp(s, "news")) { if (d->nnews == SYSD_NEWS) return CE_TEXT; d->news[d->nnews++][0] = a; }
		else if (!strcmp(s, "news.ru")) { if (ru == SYSD_NEWS) return CE_TEXT; d->news[ru++][1] = a; }
		else if (!strcmp(s, "news.uk")) { if (uk == SYSD_NEWS) return CE_TEXT; d->news[uk++][2] = a; }
		else if (!strcmp(s, "file")) {
			if (d->n == SYSD_FILES) return CE_TEXT;
			struct cat_file *f = &d->file[d->n];
			if (!(q = sum_bytes(a, f->sum, &f->bytes)) || *q != ' ' || !f->bytes || !sys_place(q + 1, d->n)) return CE_TEXT;
			f->place = q + 1;
			d->n++;
		} else if (!strcmp(s, "base")) {
			uint32_t v;
			if (!(q = num(a, &v))) return CE_TEXT;
			if (v != img) continue;
			for (named = 1; *q; ) {
				if (*q != ' ' || !(q = num(q + 1, &v)) || v >= (uint32_t)d->n || v == SYSD_START) return CE_TEXT;
				d->want[v] = 1;
			}
			if (!d->want[SYSD_KERNEL]) return CE_TEXT;
		}                                       /* else a line of a later one: passed over */
	}
	return CE_TEXT;
}

int cat_state(const struct cat_pkg *p, int32_t img, int32_t sd, int32_t os)
{
	int32_t here = sd > img ? sd : img;
	if (p->ver <= here) return CS_HAVE;
	if (p->os > os) return here ? CS_HAVE : CS_OLD_OS;
	return here ? CS_UPDATE : CS_NEW;
}

static const char *fold(const char *s, uint32_t *c)     /* a character of UTF-8, small; ё = е */
{
	uint32_t a = (uint8_t)*s++;
	if (a >= 0xC0 && a < 0xE0 && ((uint8_t)*s & 0xC0) == 0x80) a = (a & 31) << 6 | ((uint8_t)*s++ & 63);
	if ((a >= 'A' && a <= 'Z') || (a >= 0x410 && a <= 0x42F)) a += 32;
	if (a >= 0x400 && a <= 0x40F) a += 0x50;        /* Ё, Є, І, Ї .. */
	if (a == 0x490) a = 0x491;
	if (a == 0x451) a = 0x435;
	*c = a;
	return s;
}
static int in(const char *s, const char *q)
{
	for (; s && *s; ) {
		const char *a = s, *b = q;
		uint32_t x, y;
		while (*b) {
			const char *nb = fold(b, &y);
			if (!*a) break;
			a = fold(a, &x);
			if (x != y) break;
			b = nb;
		}
		if (!*b) return 1;
		s = fold(s, &x);
	}
	return 0;
}
int cat_find(const struct cat_pkg *p, const char *q)
{
	if (!*q) return 1;
	for (int k = 0; k < 3; k++) if (in(p->name[k], q) || in(p->about[k], q)) return 1;
	return in(p->id, q);
}
int cat_cmp(const char *a, const char *b)
{
	uint32_t x = 0, y = 0;
	while (*a && *b) {
		a = fold(a, &x);
		b = fold(b, &y);
		if (x != y) return x < y ? -1 : 1;
	}
	return *a ? 1 : *b ? -1 : 0;
}
void cat_do_text(const struct cat *c, const struct cat_pkg *p, char *o, size_t n)
{
	size_t at = (size_t)snprintf(o, n, "ver %ld\nshow %s\nos %ld.%ld\n", (long)p->ver, p->show, (long)(p->os >> 8), (long)(p->os & 255));
	for (int k = 0; k < p->nfiles && at < n; k++) at += (size_t)snprintf(o + at, n - at, "file %s\n", c->file[p->file0 + k].place);
}
void cat_url(const char *base, const uint8_t sum[32], char *o, size_t n)
{
	size_t at = (size_t)snprintf(o, n, "%s/files/", base);
	for (int k = 0; k < 32 && at + 2 < n; k++) at += (size_t)snprintf(o + at, n - at, "%02x", sum[k]);
}
int cat_addr(const char *in, char *o, size_t n)
{
	while (*in == ' ') in++;
	size_t len = strlen(in);
	while (len && in[len - 1] == ' ') len--;
	if (len >= 8 && !strncasecmp(in, "https://", 8)) return CA_HTTPS;
	if (len >= 7 && !strncasecmp(in, "http://", 7)) { in += 7; len -= 7; }
	while (len && in[len - 1] == '/') len--;
	if (len > 12 && !strncmp(in + len - 12, "/catalog.txt", 12)) len -= 12;
	while (len && in[len - 1] == '/') len--;
	if (len + 8 > n) return CA_BAD;
	size_t k = 0;
	while (k < len && (isalnum((unsigned char)in[k]) || in[k] == '.' || in[k] == '-')) k++;
	if (!k) return CA_BAD;
	if (k < len && in[k] == ':') {
		uint32_t port = 0;
		size_t d = ++k;
		while (k < len && k - d < 5 && in[k] >= '0' && in[k] <= '9') port = port * 10 + (uint32_t)(in[k++] - '0');
		if (!port || port > 65535) return CA_BAD;
	}
	if (k < len && in[k] != '/') return CA_BAD;
	for (; k < len; k++) if ((unsigned char)in[k] <= ' ' || (unsigned char)in[k] >= 127 || strchr("?#\"\\<>", in[k])) return CA_BAD;
	memcpy(o, "http://", 7);
	memcpy(o + 7, in, len);
	o[7 + len] = 0;
	return CA_OK;
}
void cat_host(const char *addr, char *o, size_t n)
{
	if (!strncmp(addr, "http://", 7)) addr += 7;
	size_t k = strcspn(addr, ":/");
	if (k >= n) k = n - 1;
	memcpy(o, addr, k);
	o[k] = 0;
}

void h_start(struct chttp *h, uint32_t max, int (*sink)(void *, const uint8_t *, uint32_t), void *ctx)
{
	memset(h, 0, sizeof *h);
	h->sink = sink;
	h->ctx = ctx;
	h->max = max;
	h->len = -1;
}
int h_feed(struct chttp *h, const uint8_t *b, uint32_t n)
{
	while (n && !h->body) {
		char ch = (char)*b++;
		n--;
		if (ch != '\n') { if (ch != '\r' && h->hn < (int)sizeof h->line - 1) h->line[h->hn++] = ch; continue; }
		h->line[h->hn] = 0;
		if (!h->code) {
			if (strncmp(h->line, "HTTP/1.", 7) || strlen(h->line) < 12 || (h->code = atoi(h->line + 9)) != 200) return -1;
		} else if (!h->hn) {
			h->body = 1;
			if (!h->len) return -1;
		} else if (!strncasecmp(h->line, "Content-Length:", 15)) {
			const char *s = h->line + 15;
			uint32_t v;
			while (*s == ' ') s++;
			if (!(s = num(s, &v)) || *s || v > h->max) return -1;
			h->len = (int32_t)v;
		} else if (!strncasecmp(h->line, "Transfer-Encoding:", 18)) return -1;  /* HTTP/1.0 was asked */
		h->hn = 0;
	}
	if (!n) return 0;
	if (h->len >= 0 && n > (uint32_t)h->len - h->got) n = (uint32_t)h->len - h->got;
	if (n > h->max - h->got) return -1;
	int r = h->sink(h->ctx, b, n);
	if (r < 0) return r;
	h->got += n;
	return h->len >= 0 && h->got == (uint32_t)h->len;
}
int h_end(const struct chttp *h) { return h->body && h->got && (h->len < 0 || h->got == (uint32_t)h->len) ? 1 : -1; }
