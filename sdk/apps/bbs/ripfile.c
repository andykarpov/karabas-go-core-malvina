/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О53: ripfile.h. An .ICN (learnt from one RIPterm 1.54 wrote): the width - 1, the height - 1 (16 bits, low byte first), then a row
 * after a row its four planes, the one of 8 first, (width + 7) / 8 bytes each; two bytes more. */
#include <stdio.h>
#include <string.h>
#include "ripfile.h"

int ripf_name(char out[RIPF_NAME], const char *s, int n, const char *ext)
{
	int k = 0, dot = -1;
	for (int i = 0; i < n; i++) if (s[i] == '/' || s[i] == '\\' || s[i] == ':') { s += i + 1; n -= i + 1; i = -1; }
	while (n && (*s == ' ' || *s == '.')) { s++; n--; }
	while (n && (s[n - 1] == ' ' || s[n - 1] == '.')) n--;
	for (int i = 0; i < n; i++) if (s[i] == '.') dot = i;
	if (!n) return 0;
	const char *e = dot >= 0 ? s + dot : ext ? ext : "";
	int base = dot >= 0 ? dot : n, m = dot >= 0 ? n - dot : (int)strlen(e);
	if (m > 8) m = 8;
	if (base > RIPF_NAME - 1 - m) base = RIPF_NAME - 1 - m;
	for (int i = 0; i < base + m; i++) {
		uint8_t c = (uint8_t)(i < base ? s[i] : e[i - base]);
		if (c >= 'a' && c <= 'z') c -= 32;
		out[k++] = (char)(c < 0x20 || c > 0x7E || strchr("\"*<>?|", c) ? '_' : c);
	}
	out[k] = 0;
	return k;
}
void ripf_init(struct ripf *f, struct rip *r)
{
	memset(f, 0, sizeof *f);
	f->r = r;
	f->work = RIPF_WORK;
}
void ripf_tick(struct ripf *f) { f->work = RIPF_WORK; }

/* ---------------------------------------------------------------- how much */
static void know(struct ripf *f) { if (!f->known) { f->known = 1; f->files = f->bytes = 0; f->scan(f->ctx, &f->files, &f->bytes); } }
int ripf_room(struct ripf *f, const char *name, uint32_t size)
{
	struct ripf_stat o;
	know(f);
	int old = f->stat(f->ctx, name, &o) == 0;
	uint32_t has = f->bytes - (old && o.size <= f->bytes ? o.size : 0);
	return size <= RIPF_BYTES && has <= RIPF_BYTES - size && (old || f->files < RIPF_FILES);
}
void ripf_kept(struct ripf *f, const char *name, uint32_t was, int old)
{
	struct ripf_stat o;
	know(f);
	if (old) f->bytes -= was < f->bytes ? was : f->bytes; else f->files++;
	if (f->stat(f->ctx, name, &o) == 0) f->bytes += o.size;
}

/* ---------------------------------------------------------------- icons */
static int need(struct ripf *f, uint8_t *to, uint32_t n)        /* n bytes more of the file f->h */
{
	while (n) {
		if (f->at == f->have) {
			int32_t k = f->read(f->ctx, f->h, f->b, sizeof f->b);
			if (k <= 0) return -1;
			f->at = 0;
			f->have = (uint32_t)k;
		}
		uint32_t k = f->have - f->at;
		if (k > n) k = n;
		memcpy(to, f->b + f->at, k);
		f->at += k;
		to += k;
		n -= k;
	}
	return 0;
}
static int show(struct ripf *f, const char *name, int x, int y, int mode, int clip, int *x1, int *y1)   /* on the screen; 0: no such icon */
{
	struct rip *r = f->r;
	uint8_t p[4 * ((RIP_W + 7) / 8)], row[RIP_W + 8], head[4];
	if ((f->h = f->open(f->ctx, name, 0)) < 0) return 0;
	f->at = f->have = 0;
	int bad = need(f, head, 4), w = (head[0] | head[1] << 8) + 1, h = (head[2] | head[3] << 8) + 1, line = (w + 7) / 8;
	if (bad || w > RIP_W || h > RIP_H_) { f->close(f->ctx, f->h, 1); return 0; }
	*x1 = x + w;
	*y1 = y + h;
	int seen = r->pic && x >= 0 && y >= 0 && x + w <= RIP_W && mode >= 0 && mode <= 4, keep = clip && r->clip;
	if (keep) { r->cw = w; r->ch = h; r->cx = x; r->cy = y; }
	int v = 0;
	for (; v < h && (keep || (seen && y + v < RIP_H_)); v++) {
		if (bad || need(f, p, (uint32_t)line * 4)) { if (!keep) break; bad = 1; memset(p, 0, sizeof p); }     /* cut short: the rest of a clipboard is black */
		for (int i = 0; i < line; i++) {
			unsigned a = p[i], b = p[line + i], c = p[2 * line + i], d = p[3 * line + i];
			for (int k = 7; k >= 0; k--, a >>= 1, b >>= 1, c >>= 1, d >>= 1) row[8 * i + k] = (uint8_t)((a & 1) << 3 | (b & 1) << 2 | (c & 1) << 1 | (d & 1));
		}
		if (keep) memcpy(r->clip + v * w, row, (size_t)w);
		if (seen && y + v < RIP_H_) rip_blit(r, x, y + v, row, w, mode);
	}
	if (seen && v) rip_touch(r, x, y, x + w - 1, y + v - 1 < RIP_H_ ? y + v - 1 : RIP_H_ - 1);
	f->close(f->ctx, f->h, 1);
	return 1;
}
static void missing(struct ripf *f, const char *what, const char *name, int x, int y)
{
	char b[RIPF_NAME + 20];
	snprintf(b, sizeof b, "%s %s", what, name);
	rip_missing(f->r, x, y, b);
}
int ripf_icon(struct ripf *f, const char *s, int n, int x, int y, int hot, int *x1, int *y1)
{
	char name[RIPF_NAME];
	if (!ripf_name(name, s, n, ".ICN")) return 0;
	if (hot) { char *d = strrchr(name, '.'); if (d - name > RIPF_NAME - 5) return 0; strcpy(d, ".HIC"); }
	if (show(f, name, x, y, 0, 0, x1, y1)) return 1;
	if (!hot) missing(f, "Button Icon", name, x, y);
	return 0;
}
static int save(struct ripf *f, const char *name)       /* the clipboard */
{
	struct rip *r = f->r;
	uint8_t p[4 * ((RIP_W + 7) / 8)];
	const int w = r->cw, h = r->ch, line = (w + 7) / 8;
	const uint32_t size = 6 + (uint32_t)(line * 4 * h);
	struct ripf_stat o = { 0 };
	int old = f->stat(f->ctx, name, &o) == 0, no;
	if (!w || !r->clip || !ripf_room(f, name, size)) return 0;
	int fd = f->open(f->ctx, name, 1);
	if (fd < 0) return 0;
	const uint8_t head[4] = { (uint8_t)(w - 1), (uint8_t)((w - 1) >> 8), (uint8_t)(h - 1), (uint8_t)((h - 1) >> 8) }, end[2] = { 0, 0 };
	no = f->write(f->ctx, fd, head, 4);
	for (int v = 0; v < h && !no; v++) {
		const uint8_t *d = r->clip + v * w;
		memset(p, 0, sizeof p);
		for (int i = 0; i < w; i++) for (int k = 0; k < 4; k++) if (d[i] & 8 >> k) p[k * line + i / 8] |= (uint8_t)(0x80 >> (i & 7));
		no = f->write(f->ctx, fd, p, (uint32_t)line * 4);
	}
	if (!no) no = f->write(f->ctx, fd, end, 2);
	if (f->close(f->ctx, fd, !no)) no = 1;
	if (no) f->known = 0; else ripf_kept(f, name, o.size, old);
	return !no;
}

/* ---------------------------------------------------------------- pictures, commands, the question */
int ripf_play(struct ripf *f, const char *s, int n)
{
	char name[RIPF_NAME];
	uint8_t b[256];
	int32_t k;
	if (!f->work || f->deep >= RIPF_DEEP || !ripf_name(name, s, n, ".RIP")) return 0;
	f->work -= f->work < RIPF_OPEN ? f->work : RIPF_OPEN;
	int fd = f->open(f->ctx, name, 0);
	if (fd < 0) return 0;
	rip_aside(f->r, &f->a[f->deep++]);
	while (f->work && (k = f->read(f->ctx, fd, b, sizeof b < f->work ? sizeof b : f->work)) > 0) { f->work -= (uint32_t)k; rip_feed(f->r, b, (uint32_t)k); }
	f->close(f->ctx, fd, 1);
	rip_back(f->r, &f->a[f->deep - 1]);     /* its last command may play another one: this place is still taken */
	f->deep--;
	return 1;
}
int ripf_command(struct ripf *f, const char *s, int n)
{
	char name[RIPF_NAME];
	int x1, y1;
	if (n < 2 || s[0] != '1') return 0;
	switch (s[1]) {
	case 'I': {
		int x = rip_num(s, n, 2, 2) + f->r->vx0, y = rip_num(s, n, 4, 2) + f->r->vy0;
		if (n <= 11 || !ripf_name(name, s + 11, n - 11, ".ICN")) return 1;
		if (f->r->von && !show(f, name, x, y, rip_num(s, n, 6, 2), rip_num(s, n, 8, 1) == 1, &x1, &y1)) missing(f, "Icon", name, x, y);
		return 1;
	}
	case 'W': if (n > 3 && ripf_name(name, s + 3, n - 3, ".ICN") && (!strcmp(strrchr(name, '.'), ".ICN") || !strcmp(strrchr(name, '.'), ".HIC"))) save(f, name); return 1;
	case 'R': if (n > 10) ripf_play(f, s + 10, n - 10); return 1;
	}
	return 0;
}
int ripf_query(struct ripf *f, const char *s, int n, char *b, int size)
{
	char name[RIPF_NAME] = "";
	struct ripf_stat o = { 0 };
	int mode = rip_num(s, n, 0, 2), k;
	if (n <= 6 || size < 100) return 0;
	int there = ripf_name(name, s + 6, n - 6, 0) && f->stat(f->ctx, name, &o) == 0;
	if (mode < 2) k = snprintf(b, (size_t)size, "%d%s", there, mode ? "\r" : "");
	else if (mode == 4) k = snprintf(b, (size_t)size, "%d.%s:%lu.%02d/%02d/%02d.%02d:%02d:%02d\r", there, name, (unsigned long)o.size, o.mon, o.day, o.year % 100, o.h, o.m, o.s);        /* the ":" is RIPterm's, the specification has a dot */
	else if (!there) k = snprintf(b, (size_t)size, "0\r");
	else if (mode == 2) k = snprintf(b, (size_t)size, "1.%lu\r", (unsigned long)o.size);
	else k = snprintf(b, (size_t)size, "1.%lu.%02d/%02d/%02d.%02d:%02d:%02d\r", (unsigned long)o.size, o.mon, o.day, o.year % 100, o.h, o.m, o.s);
	return k < size ? k : 0;
}
