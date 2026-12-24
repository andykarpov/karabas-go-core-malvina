/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О53: RIPscrip 1.54: the parser and the drawing (rip.h). What the specification leaves open is done as RIPterm 1.54 does it,
 * compared with its screens dot by dot (docs/PLAN.md О53). All numbers come from a stranger: every dot is clipped. */
#include <string.h>
#include "rip.h"
#include "ripfont.h"

#define W RIP_W
#define H RIP_H_
#define HI 0x80808080u
#define K7F 0x7F7F7F7Fu

/* ---------------------------------------------------------------- dots, lines */
static int iabs(int v) { return v < 0 ? -v : v; }
void rip_touch(struct rip *r, int x0, int y0, int x1, int y1)
{
	if (x0 < r->dx0) r->dx0 = x0;
	if (y0 < r->dy0) r->dy0 = y0;
	if (x1 > r->dx1) r->dx1 = x1;
	if (y1 > r->dy1) r->dy1 = y1;
}
static void dirty(struct rip *r, int x0, int y0, int x1, int y1)        /* on the screen */
{
	if (x0 < r->vx0) x0 = r->vx0;
	if (y0 < r->vy0) y0 = r->vy0;
	if (x1 > r->vx1) x1 = r->vx1;
	if (y1 > r->vy1) y1 = r->vy1;
	if (x0 <= x1 && y0 <= y1) rip_touch(r, x0, y0, x1, y1);
}
static void dirty2(struct rip *r, int x0, int y0, int x1, int y1, int m)        /* two corners in any order, m around them */
{
	dirty(r, (x0 < x1 ? x0 : x1) - m, (y0 < y1 ? y0 : y1) - m, (x0 > x1 ? x0 : x1) + m, (y0 > y1 ? y0 : y1) + m);
}
static void rest(struct rip *r, uint32_t w)
{
	if ((r->work += w) < 20000) return;
	r->work = 0;
	if (r->rest) r->rest(r->ctx);
}
static inline void dot(struct rip *r, int x, int y, int xor)
{
	if (x < r->vx0 || x > r->vx1 || y < r->vy0 || y > r->vy1) return;
	uint8_t *p = r->pic + y * W + x;
	*p = xor ? *p ^ (uint8_t)r->color : (uint8_t)r->color;
}
static void line1(struct rip *r, int x0, int y0, int x1, int y1, uint32_t pat, int xor)
{
	if (y0 > y1) { int t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }  /* always down: a pattern begins at the upper end */
	int dx = iabs(x1 - x0), dy = y1 - y0, sx = x0 < x1 ? 1 : -1, sy = 1, n = dx > dy ? dx : dy, e = (n + 1) / 2;
	pat |= pat << 16;
	rest(r, (uint32_t)n);
	if (x0 >= r->vx0 && x0 <= r->vx1 && x1 >= r->vx0 && x1 <= r->vx1 && y0 >= r->vy0 && y0 <= r->vy1 && y1 >= r->vy0 && y1 <= r->vy1) {
		uint8_t *p = r->pic + y0 * W + x0, c = (uint8_t)r->color;
		int a = dx >= dy ? sx : sy * W, b = dx >= dy ? sy * W : sx, d = dx >= dy ? dy : dx;
		for (int i = n; i >= 0; i--) {
			if (pat & 1) *p = xor ? *p ^ c : c;
			pat = pat >> 1 | pat << 31;
			p += a;
			if ((e -= d) <= 0) { e += n; p += b; }
		}
		return;
	}
	for (int i = n; i >= 0; i--) {
		if (pat & 1) dot(r, x0, y0, xor);
		pat = pat >> 1 | pat << 31;
		if (dx >= dy) { x0 += sx; if ((e -= dy) <= 0) { e += dx; y0 += sy; } }
		else { y0 += sy; if ((e -= dx) <= 0) { e += dy; x0 += sx; } }
	}
}
static void line(struct rip *r, int x0, int y0, int x1, int y1)         /* on the screen, by the line style */
{
	int xx = iabs(x1 - x0) >= iabs(y1 - y0);
	if (r->thick < 3) line1(r, x0, y0, x1, y1, r->lpat, r->xor);
	else for (int k = -1; k <= 1; k++) line1(r, x0 + (xx ? 0 : k), y0 + (xx ? k : 0), x1 + (xx ? 0 : k), y1 + (xx ? k : 0), r->lpat, r->xor);
	dirty2(r, x0, y0, x1, y1, 1);
}

/* ---------------------------------------------------------------- filling */
static void row(struct rip *r, int a, int b, int y, uint32_t mark)      /* a .. b by the pattern, clipped; mark: HI or 0 */
{
	if (y < r->vy0 || y > r->vy1) return;
	if (a < r->vx0) a = r->vx0;
	if (b > r->vx1) b = r->vx1;
	if (a > b) return;
	uint32_t t[2], v = 0;
	int bits = r->fpat[y & 7];
	for (int k = 0; k < 8; k++) {
		v = v << 8 | (uint32_t)(bits & 0x80 >> k ? r->fcol : 0);
		if (k == 3) { t[0] = v | mark; v = 0; }
	}
	t[1] = v | mark;
	uint8_t *p = r->pic + y * W + a;
	for (; a <= b && a & 3; a++) *p++ = (uint8_t)(t[a >> 2 & 1] >> (24 - 8 * (a & 3)));
	uint32_t t0 = t[a >> 2 & 1], t1 = t[(a >> 2 & 1) ^ 1];
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
	uint32_t w0 = __builtin_bswap32(t0), w1 = __builtin_bswap32(t1);
#else
	uint32_t w0 = t0, w1 = t1;
#endif
	int n = b - a + 1;
	uint32_t *l = (uint32_t *)(void *)p;
	for (; n >= 8; n -= 8) { *l++ = w0; *l++ = w1; }
	if (n >= 4) { *l++ = w0; n -= 4; t0 = t1; }
	p = (uint8_t *)l;
	for (int s = 24; n > 0; n--, s -= 8) *p++ = (uint8_t)(t0 >> s);
}

/* the flood: up to the colour "border"; a filled dot has the bit 7 until the end */
#define NST 2048
static struct { int16_t x, y; } st[NST];
static void flood(struct rip *r, int x, int y, int border)
{
	int sp = 0, y0 = y, y1 = y, x0 = x, x1 = x, over = 0;
	const int L = r->vx0, R = r->vx1;
	const uint32_t B = (uint32_t)border * 0x01010101u;
	if (x < L || x > R || y < r->vy0 || y > r->vy1 || r->pic[y * W + x] == border) return;
	st[sp].x = (int16_t)x;
	st[sp++].y = (int16_t)y;
again:
	while (sp) {
		x = st[--sp].x;
		y = st[sp].y;
		uint8_t *q = r->pic + y * W;
		if (q[x] & 0x80 || q[x] == border) continue;
		const uint8_t *p = q + x, *e = q + L;
		const uint32_t *le = (const uint32_t *)(const void *)(q + ((L + 3) & ~3));
		for (;;) {                      /* to the left: by 4 while all 4 are free */
			if (!((uintptr_t)p & 3)) {
				const uint32_t *l = (const uint32_t *)(const void *)p;
				while (l > le) { uint32_t v = l[-1] ^ B; if (v & HI || ((v + K7F) & HI) != HI) break; l--; }
				p = (const uint8_t *)l;
			}
			if (p == e || p[-1] & 0x80 || p[-1] == border) break;
			p--;
		}
		int a = (int)(p - q);
		p = q + x + 1;
		e = q + R + 1;
		le = (const uint32_t *)(const void *)(q + ((R + 1) & ~3));
		for (;;) {
			if (!((uintptr_t)p & 3)) {
				const uint32_t *l = (const uint32_t *)(const void *)p;
				while (l < le) { uint32_t v = *l ^ B; if (v & HI || ((v + K7F) & HI) != HI) break; l++; }
				p = (const uint8_t *)l;
			}
			if (p == e || *p & 0x80 || *p == border) break;
			p++;
		}
		int b = (int)(p - q) - 1;
		row(r, a, b, y, HI);
		if (a < x0) x0 = a;
		if (b > x1) x1 = b;
		if (y < y0) y0 = y;
		if (y > y1) y1 = y;
		rest(r, (uint32_t)(b - a + 16));
		for (int d = -1; d <= 1; d += 2) {
			if (y + d < r->vy0 || y + d > r->vy1) continue;
			const uint8_t *u = q + d * W;
			int in = 0;
			for (p = u + a, e = u + b + 1; p < e; ) {
				if (!((uintptr_t)p & 3)) {
					const uint32_t *l = (const uint32_t *)(const void *)p, *l0 = l, *l1 = l + ((e - p) >> 2);
					while (l < l1 && (*l & HI) == HI) l++;          /* filled already */
					if (l != l0) in = 0;
					if (in) while (l < l1) { uint32_t v = *l ^ B; if (v & HI || ((v + K7F) & HI) != HI) break; l++; }
					if (l != l0) { p = (const uint8_t *)l; continue; }
				}
				if (*p & 0x80 || *p == border) in = 0;
				else if (!in) {
					in = 1;
					if (sp < NST) { st[sp].x = (int16_t)(p - u); st[sp++].y = (int16_t)(y + d); }
					else over = 1;
				}
				p++;
			}
		}
	}
	if (over) {                     /* the stack was too small: what is free beside a filled dot */
		over = 0;
		for (y = r->vy0; y <= r->vy1 && !over; y++) {
			const uint8_t *p = r->pic + y * W + L;
			rest(r, W);
			for (x = L; x <= R; x++, p++) {
				if (*p & 0x80 || *p == border) continue;
				if (!((x > L && p[-1] & 0x80) || (x < R && p[1] & 0x80) || (y > r->vy0 && p[-W] & 0x80) || (y < r->vy1 && p[W] & 0x80))) continue;
				if (sp == NST) { over = 1; break; }
				st[sp].x = (int16_t)x;
				st[sp++].y = (int16_t)y;
			}
		}
		if (sp) goto again;
	}
	uint32_t *l = (uint32_t *)(void *)(r->pic + y0 * W);
	for (int n = (y1 - y0 + 1) * (W / 16); n; n--) { *l++ &= K7F; *l++ &= K7F; *l++ &= K7F; *l++ &= K7F; }
	dirty(r, x0, y0, x1, y1);
}

/* a polygon's inside, by the even-odd rule */
#define NPT 512
static int16_t pt[2 * NPT + 2];
static struct edge { int16_t y0, y1; int32_t x, dx; } E[NPT];
static void polyfill(struct rip *r, int n)
{
	static int16_t act[NPT], xs[NPT];
	int m = 0, na = 0, next = 0, y0 = 32767, y1 = -32768;
	for (int i = 0; i < n; i++) {
		int j = i + 1 == n ? 0 : i + 1, a = pt[2 * i], b = pt[2 * i + 1], c = pt[2 * j], d = pt[2 * j + 1], t;
		if (b == d) continue;
		if (b > d) { t = a; a = c; c = t; t = b; b = d; d = t; }
		struct edge e = { (int16_t)b, (int16_t)d, (int32_t)a * 65536 + 0x8000, (int32_t)(c - a) * 65536 / (d - b) };
		if (b < y0) y0 = b;
		if (d > y1) y1 = d;
		for (j = m++; j && E[j - 1].y0 > e.y0; j--) E[j] = E[j - 1];
		E[j] = e;
	}
	for (int y = y0; y < y1; y++) {
		while (next < m && E[next].y0 == y) act[na++] = (int16_t)next++;
		int k = 0;
		for (int i = 0; i < na; i++) {          /* act stays in the order of x: hardly anything moves from row to row */
			int16_t id = act[i];
			struct edge *e = &E[id];
			if (e->y1 == y) continue;
			int16_t x = (int16_t)(e->x >> 16);
			e->x += e->dx;
			int j = k++;
			for (; j && xs[j - 1] > x; j--) { xs[j] = xs[j - 1]; act[j] = act[j - 1]; }
			xs[j] = x;
			act[j] = id;
		}
		na = k;
		for (int i = 0; i + 1 < k; i += 2) row(r, xs[i], xs[i + 1], y, 0);
		rest(r, 40 + 20 * (uint32_t)k);
	}
}
static void poly(struct rip *r, int n, int closed, int filled)
{
	int x0 = pt[0], y0 = pt[1], x1 = x0, y1 = y0;
	for (int i = 1; i < n; i++) {
		int x = pt[2 * i], y = pt[2 * i + 1];
		if (x < x0) x0 = x;
		if (x > x1) x1 = x;
		if (y < y0) y0 = y;
		if (y > y1) y1 = y;
	}
	if (filled) polyfill(r, n);
	for (int i = 0; i + 1 < n; i++) line(r, pt[2 * i], pt[2 * i + 1], pt[2 * i + 2], pt[2 * i + 3]);
	if (closed && n > 1) line(r, pt[2 * n - 2], pt[2 * n - 1], pt[0], pt[1]);
	dirty(r, x0, y0, x1, y1);
}

/* ---------------------------------------------------------------- ellipses */
static const uint16_t SIN[91] = {       /* 4096 = 1 */
	0, 71, 143, 214, 286, 357, 428, 499, 570, 641, 711, 782, 852, 921, 991, 1060, 1129, 1198, 1266, 1334, 1401, 1468, 1534, 1600, 1666, 1731,
	1796, 1860, 1923, 1986, 2048, 2110, 2171, 2231, 2290, 2349, 2408, 2465, 2522, 2578, 2633, 2687, 2741, 2793, 2845, 2896, 2946, 2996, 3044,
	3091, 3138, 3183, 3228, 3271, 3314, 3355, 3396, 3435, 3474, 3511, 3547, 3582, 3617, 3650, 3681, 3712, 3742, 3770, 3798, 3824, 3849, 3873,
	3896, 3917, 3937, 3956, 3974, 3991, 4006, 4021, 4034, 4046, 4056, 4065, 4074, 4080, 4086, 4090, 4094, 4095, 4096,
};
static int isin(int a)
{
	a %= 360;
	int s = a >= 180 ? -1 : 1;
	if (a >= 180) a -= 180;
	return s * SIN[a > 90 ? 180 - a : a];
}
static int icos(int a) { return isin(a + 90); }

struct sector { int all, wide; int32_t ax, ay, bx, by; int rx, ry; };   /* from a to b against the clock */
static void sector_set(struct sector *s, int a, int b, int rx, int ry)
{
	*s = (struct sector){ .rx = rx ? rx : 1, .ry = ry ? ry : 1 };
	int d = b - a;
	s->all = d >= 360 || d <= -360;
	if (d < 0) d += 360;
	s->wide = d > 180;
	s->ax = icos(a); s->ay = isin(a); s->bx = icos(b); s->by = isin(b);
}
static int sector_has(const struct sector *s, int x, int y)             /* y up */
{
	if (s->all) return 1;
	int32_t u = (int32_t)x * s->ry, v = (int32_t)y * s->rx;
	while (iabs(u) > 200000 || iabs(v) > 200000) { u /= 2; v /= 2; }
	int32_t p = s->ax * v - s->ay * u, q = s->bx * v - s->by * u;
	return s->wide ? p >= 0 || q <= 0 : p >= 0 && q <= 0;
}
static int16_t half[1300];              /* half[y]: how far the ellipse's row y goes from its middle */
static void nib(struct rip *r, int x, int y, int up)                    /* a dot of an arc; a thick one: three across it */
{
	dot(r, x, y, 0);
	if (r->thick < 3) return;
	dot(r, x - !up, y - up, 0);
	dot(r, x + !up, y + up, 0);
}
static void around(struct rip *r, int cx, int cy, int rx, int ry, const struct sector *s, int draw)
{
	int up = 0;
	int64_t aa = 2 * (int64_t)rx * rx, bb = 2 * (int64_t)ry * ry, dx = (1 - 2 * (int64_t)rx) * ry * ry, dy = (int64_t)rx * rx, e = 0;
	int x = rx, y = 0;
	int64_t ex = bb * rx, ey = 0;
	memset(half, 0xFF, (size_t)(ry + 1) * sizeof half[0]);
#define FOUR(X, Y) do { int X_ = (X), Y_ = (Y); \
	if (X_ > half[Y_]) half[Y_] = (int16_t)X_; \
	if (draw) { \
		if (sector_has(s, X_, Y_)) nib(r, cx + X_, cy - Y_, up); \
		if (sector_has(s, -X_, Y_)) nib(r, cx - X_, cy - Y_, up); \
		if (sector_has(s, -X_, -Y_)) nib(r, cx - X_, cy + Y_, up); \
		if (sector_has(s, X_, -Y_)) nib(r, cx + X_, cy + Y_, up); \
	} } while (0)
	if (!ry) { up = 1; for (x = 0; x <= rx; x++) FOUR(x, 0); return; }
	if (!rx) { for (y = 0; y <= ry; y++) FOUR(0, y); return; }
	while (ex >= ey) {
		FOUR(x, y);
		y++; ey += aa; e += dy; dy += aa;
		if (2 * e + dx > 0) { x--; ex -= bb; e += dx; dx += bb; }
	}
	x = 0; y = ry;
	up = 1;
	dx = (int64_t)ry * ry; dy = (1 - 2 * (int64_t)ry) * rx * rx; e = 0; ex = 0; ey = aa * ry;
	while (ex <= ey) {
		FOUR(x, y);
		x++; ex += bb; e += dx; dx += bb;
		if (2 * e + dy > 0) { y--; ey -= aa; e += dy; dy += aa; }
	}
	rest(r, 20 * (uint32_t)(rx + ry));
}
static void ellipse(struct rip *r, int cx, int cy, int a, int b, int rx, int ry, int fill, int pie)
{
	struct sector s;
	if (pie) {                      /* a slice never goes through 0: RIPterm turns its angles round */
		if (a >= 360) a %= 360;
		if (b > 360) b %= 360;
		if (a > b) { int t = a; a = b; b = t; }
	}
	sector_set(&s, a, b, rx, ry);
	if (rx > 1295) rx = 1295;
	if (ry > 1295) ry = 1295;
	if (fill) {
		around(r, cx, cy, rx, ry, &s, 0);
		for (int y = -ry; y <= ry; y++) {
			int w = half[iabs(y)], x = -w;
			if (w < 0 || cy - y < r->vy0 || cy - y > r->vy1) continue;
			if (s.all) { row(r, cx - w, cx + w, cy - y, 0); continue; }
			while (x <= w) {
				while (x <= w && !sector_has(&s, x, y)) x++;
				int f = x;
				while (x <= w && sector_has(&s, x, y)) x++;
				if (f < x) row(r, cx + f, cx + x - 1, cy - y, 0);
			}
			rest(r, 20 * (uint32_t)w);
		}
	}
	around(r, cx, cy, rx, ry, &s, 1);
	if (pie) {
		uint16_t p = r->lpat;
		int xo = r->xor;
		r->lpat = 0xFFFF;
		r->xor = 0;
		line(r, cx, cy, cx + (rx * icos(a) >> 12), cy - ry * isin(a) / 4096);
		line(r, cx, cy, cx + (rx * icos(b) >> 12), cy - ry * isin(b) / 4096);
		r->lpat = p;
		r->xor = xo;
	}
	dirty(r, cx - rx - 2, cy - ry - 2, cx + rx + 2, cy + ry + 2);
}
static int aspect(int rx) { return rx * 775 / 1000; }           /* EGA's dots at 640 x 350 */

/* ---------------------------------------------------------------- text */
static const uint8_t SCALE[11][2] = { { 1, 1 }, { 3, 5 }, { 2, 3 }, { 3, 4 }, { 1, 1 }, { 4, 3 }, { 5, 3 }, { 2, 1 }, { 5, 2 }, { 3, 1 }, { 4, 1 } };
static int scaled(int v, int size) { return v * SCALE[size][0] / SCALE[size][1]; }
static int size_of(const struct rip *r) { return r->size < 1 ? 1 : r->size > 10 ? 10 : r->size; }
static int advance(const struct rip *r, uint8_t c)
{
	if (!r->font) return 8 * size_of(r);
	const struct rip_font *f = &rip_fonts[r->font - 1];
	return c < 32 || c > 126 ? 0 : scaled(f->width[c - 32], size_of(r));
}
int rip_width(const struct rip *r, const char *s, int n)
{
	int w = 0;
	while (n-- > 0) w += advance(r, (uint8_t)*s++);
	return w;
}
static void bitmap(struct rip *r, int x, int y, uint8_t c)
{
	int z = size_of(r);
	const uint8_t *g = rip_8x8[c];
	int x0 = r->dir ? x - 8 * z : x, y0 = r->dir ? y - 8 * z + 1 : y;
	if (x0 < r->vx0 || x0 + 8 * z - 1 > r->vx1 || y0 < r->vy0 || y0 + 8 * z - 1 > r->vy1) return;   /* whole or not at all */
	for (int v = 0; v < 8 * z; v++) for (int u = 0; u < 8 * z; u++) {
		if (!(g[v / z] & 0x80 >> u / z)) continue;
		if (r->dir) dot(r, x - 8 * z + v, y - u, r->xor); else dot(r, x + u, y + v, r->xor);
	}
	rest(r, 200 * (uint32_t)(z * z));
}
void rip_text(struct rip *r, const char *s, int n)
{
	int x = r->x + r->vx0, y = r->y + r->vy0, z = size_of(r), w = rip_width(r, s, n);
	const struct rip_font *f = r->font ? &rip_fonts[r->font - 1] : 0;
	int base = f ? scaled(f->up + f->down, z) : 0, tall = f ? scaled(f->up + 2 * f->down, z) : 8 * z;
	if (r->dir) { dirty(r, x - 8 * z - 2, y - 2, x + tall + 2, y + w + 3); y += w + (f != 0); }
	else dirty(r, x - 2, y - 2, x + w + 2, y + tall + 2);
	for (; n > 0; n--, s++) {
		uint8_t c = (uint8_t)*s;
		int a = advance(r, c);
		if (!f) bitmap(r, x, r->dir ? y - 1 : y, c);
		else if (c >= 32 && c <= 126) {
			const int8_t *p = f->strokes + f->at[c - 32], *e = f->strokes + f->at[c - 31];
			int px = 0, py = 0, up = 1;
			for (; p < e; p += 2) {
				if (p[0] == -128) { up = 1; p--; continue; }            /* the pen goes up: one byte */
				int u = p[0] * SCALE[z][0] / (SCALE[z][1] * f->unit), v = p[1] * SCALE[z][0] / (SCALE[z][1] * f->unit);
				int nx = r->dir ? x + base - v : x + u, ny = r->dir ? y - u : y + base - v;
				if (!up) line1(r, px, py, nx, ny, 0xFFFF, r->xor);
				px = nx;
				py = ny;
				up = 0;
			}
		}
		if (r->dir) y -= a; else x += a;
	}
	if (!r->dir) r->x += w;
}

/* ---------------------------------------------------------------- the clipboard, the buttons, the text region (level 1) */
static const uint16_t MET[11][10][3] = {      /* a cell's rows: a capital's top, the base line, a descender's end (the specification's table, its misprints too: RIPterm has them) */
	{ { 0, 6, 7 }, { 0, 13, 15 }, { 0, 20, 23 }, { 0, 27, 31 }, { 0, 34, 39 }, { 0, 41, 47 }, { 0, 48, 55 }, { 0, 55, 63 }, { 0, 62, 71 }, { 0, 69, 79 } },
	{ { 6, 18, 22 }, { 6, 20, 24 }, { 8, 23, 28 }, { 10, 31, 38 }, { 13, 41, 50 }, { 16, 51, 62 }, { 20, 62, 76 }, { 25, 77, 94 }, { 30, 93, 114 }, { 40, 124, 152 } },
	{ { 2, 5, 6 }, { 2, 6, 7 }, { 2, 6, 7 }, { 3, 9, 11 }, { 4, 12, 14 }, { 5, 15, 18 }, { 6, 13, 22 }, { 7, 22, 27 }, { 9, 27, 33 }, { 12, 36, 44 } },
	{ { 7, 19, 23 }, { 7, 21, 25 }, { 9, 24, 29 }, { 11, 32, 39 }, { 14, 42, 51 }, { 18, 53, 64 }, { 22, 64, 78 }, { 28, 80, 97 }, { 33, 96, 117 }, { 74, 158, 186 } },
	{ { 7, 19, 23 }, { 7, 21, 25 }, { 9, 24, 29 }, { 11, 32, 39 }, { 14, 42, 51 }, { 18, 53, 64 }, { 22, 64, 78 }, { 28, 80, 97 }, { 33, 96, 117 }, { 44, 128, 156 } },
	{ { 10, 22, 29 }, { 10, 24, 32 }, { 12, 27, 36 }, { 16, 37, 49 }, { 21, 49, 65 }, { 26, 61, 80 }, { 32, 74, 98 }, { 40, 92, 122 }, { 48, 111, 147 }, { 63, 147, 195 } },
	{ { 9, 21, 25 }, { 9, 23, 27 }, { 11, 26, 31 }, { 14, 35, 42 }, { 18, 46, 56 }, { 23, 58, 69 }, { 28, 70, 84 }, { 35, 87, 104 }, { 42, 105, 126 }, { 56, 140, 168 } },
	{ { 5, 17, 21 }, { 5, 19, 23 }, { 7, 22, 27 }, { 9, 30, 37 }, { 12, 40, 49 }, { 15, 50, 61 }, { 19, 61, 75 }, { 24, 77, 93 }, { 29, 92, 113 }, { 39, 123, 151 } },
	{ { 8, 20, 24 }, { 8, 22, 26 }, { 10, 25, 30 }, { 13, 34, 41 }, { 17, 45, 54 }, { 22, 57, 68 }, { 27, 69, 83 }, { 34, 86, 103 }, { 41, 104, 125 }, { 54, 139, 167 } },
	{ { 7, 32, 38 }, { 7, 35, 41 }, { 9, 40, 47 }, { 12, 54, 64 }, { 16, 72, 85 }, { 20, 96, 106 }, { 25, 109, 129 }, { 31, 136, 161 }, { 38, 164, 194 }, { 51, 219, 259 } },
	{ { 11, 35, 39 }, { 13, 39, 43 }, { 14, 44, 49 }, { 19, 59, 66 }, { 27, 79, 88 }, { 33, 99, 110 }, { 39, 119, 133 }, { 49, 149, 166 }, { 59, 179, 200 }, { 79, 239, 267 } },
};
static const uint16_t *met(const struct rip *r) { return MET[r->font][size_of(r) - 1]; }
static int low(uint8_t c) { return c == 'g' || c == 'j' || c == 'p' || c == 'q' || c == 'y' || c == 'Q'; }
static void rect(struct rip *r, int x0, int y0, int x1, int y1, int c)  /* filled, on the screen */
{
	dirty(r, x0, y0, x1, y1);
	if (x0 < r->vx0) x0 = r->vx0;
	if (y0 < r->vy0) y0 = r->vy0;
	if (x1 > r->vx1) x1 = r->vx1;
	if (y1 > r->vy1) y1 = r->vy1;
	if (x0 > x1) return;
	for (; y0 <= y1; y0++) memset(r->pic + y0 * W + x0, c, (size_t)(x1 - x0 + 1));
}
static void frame(struct rip *r, int x0, int y0, int x1, int y1, int lt, int rb, int corner)     /* corner < 0: none */
{
	rect(r, x0, y0, x1, y0, lt);
	rect(r, x0, y0, x0, y1, lt);
	rect(r, x0, y1, x1, y1, rb);
	rect(r, x1, y0, x1, y1, rb);
	if (corner < 0) return;
	rect(r, x0, y0, x0, y0, corner);
	rect(r, x1, y0, x1, y0, corner);
	rect(r, x0, y1, x0, y1, corner);
	rect(r, x1, y1, x1, y1, corner);
}
static void touched(struct rip *r, int x0, int y0, int x1, int y1)      /* dirty() without the viewport */
{
	int a = r->vx0, b = r->vy0, c = r->vx1, d = r->vy1;
	r->vx0 = r->vy0 = 0;
	r->vx1 = W - 1;
	r->vy1 = H - 1;
	dirty(r, x0, y0, x1, y1);
	r->vx0 = a; r->vy0 = b; r->vx1 = c; r->vy1 = d;
}
static void turn(struct rip *r, int x0, int y0, int x1, int y1)         /* the colours turned round: a pressed button */
{
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= W) x1 = W - 1;
	if (y1 >= H) y1 = H - 1;
	if (x0 > x1) return;
	touched(r, x0, y0, x1, y1);
	for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) r->pic[y * W + x] ^= 15;
}
static void clip_get(struct rip *r, int x0, int y0, int x1, int y1)     /* on the screen */
{
	if (!r->clip || x0 < 0 || y0 < 0 || x0 > x1 || y0 > y1 || x1 >= W || y1 >= H) return;
	r->cw = x1 - x0 + 1;
	r->ch = y1 - y0 + 1;
	r->cx = x0;
	r->cy = y0;
	for (int y = 0; y < r->ch; y++) memcpy(r->clip + y * r->cw, r->pic + (y0 + y) * W + x0, (size_t)r->cw);
	rest(r, (uint32_t)(r->cw * r->ch) / 8);
}
void rip_blit(struct rip *r, int x, int y, const uint8_t *s, int w, int mode)
{
	uint8_t *d = r->pic + y * W + x;
	if (!mode) { memcpy(d, s, (size_t)w); return; }
	for (; w; w--, d++, s++) *d = mode == 1 ? *d ^ *s : mode == 2 ? *d | *s : mode == 3 ? *d & *s : *s ^ 15;
}
void rip_paste(struct rip *r, int x, int y, int mode)   /* on the screen, past the viewport; too wide: not at all */
{
	if (!r->clip || !r->cw || x < 0 || y < 0 || x + r->cw > W || mode < 0 || mode > 4) return;
	touched(r, x, y, x + r->cw - 1, y + r->ch - 1);
	for (int v = 0; v < r->ch && y + v < H; v++) rip_blit(r, x, y + v, r->clip + v * r->cw, r->cw, mode);
	rest(r, (uint32_t)(r->cw * r->ch) / 8);
}
static void text_at(struct rip *r, int x, int y, const char *s, int n, int c)   /* on the screen, nothing of the state changes */
{
	int o[5] = { r->x, r->y, r->color, r->xor, r->dir };
	r->x = x - r->vx0;
	r->y = y - r->vy0;
	r->color = c;
	r->xor = r->dir = 0;
	rip_text(r, s, n);
	r->x = o[0]; r->y = o[1]; r->color = o[2]; r->xor = o[3]; r->dir = o[4];
}
void rip_missing(struct rip *r, int x, int y, const char *what) /* as RIPterm draws it: on the screen, cut by the viewport */
{
	static const char no[] = "not available";
	int o[4] = { r->font, r->size, r->thick, r->color }, n = (int)strlen(what);
	uint16_t p = r->lpat;
	int xo = r->xor;
	r->font = 2; r->size = 4; r->thick = 1; r->color = 12; r->lpat = 0xCCCC; r->xor = 0;
	int w = rip_width(r, what, n), x1 = x + w + 24, y1 = y + 37;
	line(r, x, y, x1, y);
	line(r, x, y, x, y1);
	line(r, x1, y, x1, y1);
	line(r, x, y1, x1, y1);
	text_at(r, x + 12, y + 6, what, n, 12);
	text_at(r, x + 13 + (w - rip_width(r, no, 13)) / 2, y + 20, no, 13, 12);
	r->font = o[0]; r->size = o[1]; r->thick = o[2]; r->color = o[3];
	r->lpat = p;
	r->xor = xo;
}
static struct rip_field *field(struct rip *r, int x0, int y0, int x1, int y1, int key, int how, int grp, const char *s, int n)
{
	if (r->nf >= RIP_FIELDS || r->npool + n + 1 > RIP_POOL) return 0;
	struct rip_field *f = &r->f[r->nf++];
	*f = (struct rip_field){ .x0 = (int16_t)x0, .y0 = (int16_t)y0, .x1 = (int16_t)x1, .y1 = (int16_t)y1, .at = (uint16_t)r->npool, .n = (uint16_t)n, .key = (uint8_t)key, .group = (uint8_t)grp, .how = (uint16_t)how };
	memcpy(r->pool + r->npool, s, (size_t)n);
	r->pool[r->npool + n] = 0;
	r->npool += n + 1;
	return f;
}
static int same(uint8_t a, uint8_t b) { return (a >= 'a' && a <= 'z' ? a - 32 : a) == (b >= 'a' && b <= 'z' ? b - 32 : b); }
static void label(struct rip *r, const struct rip_field *f, const char *s, int on)      /* a button's text in the font set; on: 15 or 0 */
{
	if (f->how & RIP_SHADOW) text_at(r, f->lx + 1, f->ly + 1, s, f->nl, f->back ^ on);
	text_at(r, f->lx, f->ly, s, f->nl, f->fore ^ on);
	for (int i = 0; f->key && f->how & (RIP_ULINE | RIP_HILITE) && i < f->nl; i++) {       /* the key's letter */
		if (!same((uint8_t)s[i], f->key)) continue;
		int a = f->lx + rip_width(r, s, i), e = a + rip_width(r, s + i, 1) - 2, v = f->ly + met(r)[low((uint8_t)s[i]) ? 2 : 1] + 3;
		if (f->how & RIP_HILITE) text_at(r, a, f->ly, s + i, 1, f->uline ^ on);
		if (f->how & RIP_ULINE) rect(r, a, v, e, v, f->uline ^ on);
		break;
	}
}
static int inset(int h) { static const int16_t t[8] = { 12, 25, 40, 75, 150, 200, 250, 300 }; int k = 0; while (k < 8 && h >= t[k]) k++; return k; }
enum { B_CLIP = 1, B_INVERT = 2, B_RESET = 4, B_CHISEL = 8, B_RECESS = 16, B_SHADOW = 32, B_STAMP = 64, B_ICON = 128, B_PLAIN = 256, B_BEVEL = 512, B_MOUSE = 1024,
	B_ULINE = 2048, B_HOT = 4096, B_ADJ = 8192, B_RADIO = 16384, B_SUNKEN = 32768 };
static void cut(const char **s, int *n, int *len)       /* the next block of a text up to "<>" */
{
	int k = 0;
	while (k + 1 < *n && !((*s)[k] == '<' && (*s)[k + 1] == '>')) k++;
	if (k + 1 >= *n) k = *n;
	*len = k;
	if (k < *n) k += 2;
	*s += k;
	*n -= k;
}
static void button(struct rip *r, int x0, int y0, int x1, int y1, int key, int how, const char *s, int n)
{
	struct rip_style *b = &r->sty;
	const char *icon = s, *text, *cmd;
	int ni, nl, nc;
	cut(&s, &n, &ni);
	text = s;
	cut(&s, &n, &nl);
	cmd = s;
	nc = n;
	if (!(b->flags & (B_CLIP | B_ICON)) && !(b->w && b->h)) {               /* else the second corner says nothing */
		if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
		if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
	}
	x0 += r->vx0; x1 += r->vx0; y0 += r->vy0; y1 += r->vy0;
	if (b->flags & B_CLIP) {
		if (!r->cw) return;
		rip_paste(r, x0, y0, 0);
		x1 = x0 + r->cw;
		y1 = y0 + r->ch;
	} else if (b->flags & B_ICON) {
		if (!r->icon || !r->icon(r->ctx, icon, ni, x0, y0, 0, &x1, &y1)) return;   /* it draws it, x1, y1: behind it */
	} else if (b->flags & B_PLAIN) {
		if (b->w && b->h) { x1 = x0 + b->w; y1 = y0 + b->h; }
		rect(r, x0, y0, x1 - 1, y1 - 1, b->surface);
	} else return;
	r->xor = 0;                             /* RIPterm forgets it here */
	x1--;                                   /* its last dot */
	y1--;
	int h = y1 - y0 + 1, bev = b->flags & B_BEVEL ? b->size : 0, rec = b->flags & B_RECESS ? 1 : 0;
	if (b->flags & B_CHISEL) {
		static const uint8_t in[9][2] = { { 1, 1 }, { 3, 2 }, { 4, 3 }, { 6, 5 }, { 7, 5 }, { 8, 6 }, { 10, 7 }, { 11, 8 }, { 13, 9 } };
		int ix = in[inset(h)][0], iy = in[inset(h)][1];
		rect(r, x0 + ix, y0 + iy, x1 - ix, y0 + iy, b->dark);
		rect(r, x0 + ix, y0 + iy, x0 + ix, y1 - iy, b->dark);
		frame(r, x0 + ix + 1, y0 + iy + 1, x1 - ix, y1 - iy, b->bright, b->bright, -1);
		rect(r, x1 - ix - 1, y0 + iy + 2, x1 - ix - 1, y1 - iy - 1, b->dark);
		rect(r, x0 + ix + 2, y1 - iy - 1, x1 - ix - 1, y1 - iy - 1, b->dark);
	}
	if (b->flags & B_SUNKEN) frame(r, x0, y0, x1, y1, b->dark, b->bright, b->corner);
	if (b->flags & B_BEVEL) for (int k = b->size ? 1 : 0; k <= (b->size ? b->size : 1); k++) frame(r, x0 - k, y0 - k, x1 + k, y1 + k, b->bright, b->dark, b->corner);
	const int ix0 = x0 - bev, iy0 = y0 - bev, ix1 = x1 + bev, iy1 = y1 + bev;       /* the image: what a click turns round */
	if (rec) {
		frame(r, ix0 - 1, iy0 - 1, ix1 + 1, iy1 + 1, 0, 0, -1);
		frame(r, ix0 - 2, iy0 - 2, ix1 + 2, iy1 + 2, b->dark, b->bright, b->corner);
	}
	const int flags = b->flags, on = how & 1 && flags & B_INVERT ? 15 : 0;      /* a chosen one that does not turn round: its picture does all the same */
	if (flags & B_STAMP) {
		clip_get(r, ix0, iy0, ix1, iy1);
		b->flags = (b->flags & ~(B_STAMP | B_ICON | B_PLAIN | B_CHISEL | B_BEVEL | B_SUNKEN)) | B_CLIP;
	}
	const int cx0 = ix0 > r->vx0 ? ix0 : r->vx0, cy0 = iy0 > r->vy0 ? iy0 : r->vy0, cx1 = ix1 < r->vx1 ? ix1 : r->vx1, cy1 = iy1 < r->vy1 ? iy1 : r->vy1;
	const int hot = flags & B_HOT && flags & B_ICON && flags & B_MOUSE && ni < 256;
	int hoton = 0, dx, dy;
	if (how & 1) { turn(r, cx0, cy0, cx1, cy1); hoton = hot && r->icon(r->ctx, icon, ni, x0, y0, 1, &dx, &dy); }
	struct rip_field f = { .key = flags & B_MOUSE ? (uint8_t)key : 0, .nl = (uint16_t)nl, .font = (uint8_t)r->font, .size = (uint8_t)size_of(r), .fore = (uint8_t)b->fore, .back = (uint8_t)b->back, .uline = (uint8_t)b->uline,
		.how = (uint16_t)((flags & B_SHADOW ? RIP_SHADOW : 0) | (flags & B_ULINE ? RIP_ULINE : 0) | (b->flags2 & 2 ? RIP_HILITE : 0)) };
	if (nl) {
		const uint16_t *m = met(r);
		int w = rip_width(r, text, nl), drop = 0, x = x0 + (x1 - x0 + 1 - w) / 2, y, in = flags & B_CHISEL ? 20 : 10;
		for (int i = 0; i < nl; i++) drop |= low((uint8_t)text[i]);
		drop = drop && flags & B_ADJ ? m[2] : m[1];
		if (b->flags2 & 8) x = ix0 + in - 2 * rec;
		else if (b->flags2 & 16) x = ix1 + 1 - w - in - 2 * rec;
		switch (b->orient) {
		case 0: y = iy0 - 7 - drop; break;
		case 1: x = ix0 - 8 - w - 2 * rec; y = y0 + (h + 1 - m[1] + m[0]) / 2 - m[0]; break;
		case 3: x = ix1 + 8 + 2 * rec; y = y0 + (h + 1 - m[1] + m[0]) / 2 - m[0]; break;
		case 4: y = iy1 + 2 + 4 * rec - m[0]; break;
		default: y = y0 + (h - 1 - drop + m[0]) / 2 - m[0];
		}
		f.lx = (int16_t)x;
		f.ly = (int16_t)y;
		label(r, &f, text, on);
	}
	if (!(flags & B_MOUSE) || cx0 > cx1 || cy0 > cy1) return;
	how = f.how | RIP_BUTTON | (flags & B_INVERT ? RIP_INVERT : 0) | (flags & B_RESET ? RIP_CLEAR : 0) | (how & 1 ? RIP_DOWN : 0) | (hot ? RIP_HOT : 0) | (hoton ? RIP_HOTON : 0) | (how & 2 ? RIP_DEFAULT : 0) | (flags & B_RADIO ? RIP_RADIO : b->flags2 & 1 ? RIP_CHECK : 0);
	int out = nl && (b->orient != 2 || hot) ? nl : 0;        /* a text beside the button is kept: a click turns it round too */
	const int in = hot ? ni : 0;
	if (r->npool + nc + 1 + out + in > RIP_POOL) return;
	struct rip_field *g = field(r, cx0, cy0, cx1, cy1, key, how, b->group, cmd, nc);
	if (!g) return;
	if (g->how & RIP_DOWN && g->how & (RIP_RADIO | RIP_CHECK) && r->field) r->field(r->ctx, r->nf - 1);
	g->ni = (uint8_t)in;
	g->ix = (int16_t)x0;
	g->iy = (int16_t)y0;
	if (!out && !in) return;
	g->lx = f.lx; g->ly = f.ly; g->font = f.font; g->size = f.size; g->fore = f.fore; g->back = f.back; g->uline = f.uline;
	g->nl = (uint16_t)out;
	memcpy(r->pool + r->npool, text, (size_t)out);
	memcpy(r->pool + r->npool + out, icon, (size_t)in);
	r->npool += out + in;
}
int rip_hit(const struct rip *r, int x, int y)
{
	for (int i = r->nf - 1; i >= 0; i--) if (x >= r->f[i].x0 && x <= r->f[i].x1 && y >= r->f[i].y0 && y <= r->f[i].y1) return i;
	return -1;
}
int rip_key(const struct rip *r, int c)
{
	for (int i = r->nf - 1; i >= 0; i--) if (r->f[i].how & RIP_BUTTON && r->f[i].key && (r->f[i].key == 255 || same(r->f[i].key, (uint8_t)c))) return i;
	if (c == 13) for (int i = r->nf - 1; i >= 0; i--) if (r->f[i].how & RIP_DEFAULT) return i;
	return -1;
}
void rip_press(struct rip *r, int i, int on)
{
	if (i < 0 || i >= r->nf) return;
	struct rip_field *f = &r->f[i];
	if (!(f->how & RIP_DOWN) == !on) return;
	f->how ^= RIP_DOWN;
	const int hot = f->how & RIP_HOT;
	if (!(f->how & (RIP_INVERT | RIP_RADIO | RIP_CHECK)) && !hot) return;
	int o[7] = { r->vx0, r->vy0, r->vx1, r->vy1, r->font, r->size, r->von };
	r->vx0 = r->vy0 = 0;
	r->vx1 = W - 1;
	r->vy1 = H - 1;
	turn(r, f->x0, f->y0, f->x1, f->y1);
	r->font = f->font;
	r->size = f->size;
	const char *t = r->pool + f->at + f->n + 1;
	int up = on ? 15 : 0, dx, dy;
	if (hot) {                              /* its other picture, never turned round; none: all of it is turned */
		int was = f->how & RIP_HOTON;
		f->how &= (uint16_t)~RIP_HOTON;
		if (on && r->icon && r->icon(r->ctx, t + f->nl, f->ni, f->ix, f->iy, 1, &dx, &dy)) { f->how |= RIP_HOTON; if (!(f->how & RIP_INVERT)) up = 0; }
		else if (!on && was && r->icon) r->icon(r->ctx, t + f->nl, f->ni, f->ix, f->iy, 0, &dx, &dy);
	}
	if (f->nl && (hot || f->how & RIP_INVERT)) label(r, f, t, up);
	r->vx0 = o[0]; r->vy0 = o[1]; r->vx1 = o[2]; r->vy1 = o[3]; r->font = o[4]; r->size = o[5]; r->von = o[6];
}
static void region(struct rip *r, const char *s, int n, int both)       /* a line of the text region; both: up to both edges */
{
	int x = r->tx0, y = r->ty, w = 0, gaps = 0, k = 0;
	if (!r->ton) return;
	const int z = size_of(r), tall = r->font ? scaled(rip_fonts[r->font - 1].up + rip_fonts[r->font - 1].down, z) : 8 * z;
	r->ty += tall + 3;
	if (!both) { text_at(r, x, y, s, n, r->color); return; }
	for (int i = 0; i < n; i++) {
		if (s[i] == ' ') continue;
		w += rip_width(r, s + i, 1);
		if (i + 1 < n && s[i + 1] == ' ') gaps++;
	}
	while (n && s[n - 1] == ' ') n--;
	for (int i = 0; i < n; i++) if (s[i] != ' ' && i + 1 == n) k = 1;
	if (!k) return;
	if (n && gaps) { int g = 0; for (int i = 0; i + 1 < n; i++) g += s[i] != ' ' && s[i + 1] == ' '; gaps = g; }
	int left = r->tx1 - r->tx0 - w;
	for (int i = 0; i < n;) {
		int e = i;
		while (e < n && s[e] != ' ') e++;
		if (e > i) {
			text_at(r, x, y, s + i, e - i, r->color);
			x += rip_width(r, s + i, e - i);
			if (gaps) { int g = left / gaps; x += g; left -= g; gaps--; }
		}
		while (e < n && s[e] == ' ') e++;
		i = e;
	}
}

/* ---------------------------------------------------------------- the commands */
uint32_t rip_rgb(int v)
{
	uint32_t c = 0;
	for (int k = 2; k >= 0; k--) c = c << 8 | (uint32_t)((v >> k & 1) * 0xAA + (v >> (k + 3) & 1) * 0x55);
	return c;
}
static const uint8_t PAL[16] = { 0, 1, 2, 3, 4, 5, 20, 7, 56, 57, 58, 59, 60, 61, 62, 63 };     /* 20, 7: the specification has them the wrong way round */
static const uint8_t PATTERN[12][8] = {
	{ 0, 0, 0, 0, 0, 0, 0, 0 }, { 255, 255, 255, 255, 255, 255, 255, 255 }, { 255, 255, 0, 0, 255, 255, 0, 0 }, { 1, 2, 4, 8, 16, 32, 64, 128 },
	{ 0xE0, 0xC1, 0x83, 0x07, 0x0E, 0x1C, 0x38, 0x70 }, { 0xF0, 0x78, 0x3C, 0x1E, 0x0F, 0x87, 0xC3, 0xE1 }, { 0xA5, 0xD2, 0x69, 0xB4, 0x5A, 0x2D, 0x96, 0x4B },
	{ 0xFF, 0x88, 0x88, 0x88, 0xFF, 0x88, 0x88, 0x88 }, { 0x81, 0x42, 0x24, 0x18, 0x18, 0x24, 0x42, 0x81 }, { 0xCC, 0x33, 0xCC, 0x33, 0xCC, 0x33, 0xCC, 0x33 },
	{ 0x80, 0, 0x08, 0, 0x80, 0, 0x08, 0 }, { 0x88, 0, 0x22, 0, 0x88, 0, 0x22, 0 },
};
static const uint16_t LINES[4] = { 0xFFFF, 0xCCCC, 0xFC78, 0xF8F8 };
int rip_num(const char *s, int n, int at, int w)
{
	int v = 0;
	for (; w > 0 && at < n; w--, at++) {
		int c = (uint8_t)s[at], d = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : c >= 'a' && c <= 'z' ? c - 'a' + 10 : -1;
		if (d < 0) break;
		v = v * 36 + d;
	}
	return v;
}
void rip_seen(struct rip *r) { r->dx0 = W; r->dy0 = H; r->dx1 = r->dy1 = -1; }
static void erase(struct rip *r)
{
	if (!r->von || !r->pic) return;
	for (int y = r->vy0; y <= r->vy1; y++) memset(r->pic + y * W + r->vx0, 0, (size_t)(r->vx1 - r->vx0 + 1));
	dirty(r, 0, 0, W - 1, H - 1);
}
void rip_reset(struct rip *r)
{
	r->von = 1;
	r->vx0 = r->vy0 = 0;
	r->vx1 = W - 1;
	r->vy1 = H - 1;
	memcpy(r->pal, PAL, sizeof PAL);
	r->newpal = 1;
	erase(r);
	r->nf = r->npool = r->cw = r->ton = 0;
}
void rip_init(struct rip *r, uint8_t *pic)
{
	memset(r, 0, sizeof *r);
	r->pic = pic;
	r->bol = 1;
	r->color = 15;
	r->thick = 1;
	r->lpat = 0xFFFF;
	r->fcol = 7;
	memset(r->fpat, 0xFF, 8);
	r->size = 1;
	rip_seen(r);
	rip_reset(r);
}
static int unescape(char *s, int n)
{
	int k = 0;
	for (int i = 0; i < n; i++) {
		if (s[i] == '\\' && i + 1 < n && (s[i + 1] == '\\' || s[i + 1] == '|' || s[i + 1] == '!')) i++;
		s[k++] = s[i];
	}
	return k;
}
static void bezier(struct rip *r, const int *v, int cnt)
{
	int x0 = v[0], y0 = v[1];
	if (cnt < 1) return;
	const int64_t all = (int64_t)cnt * cnt * cnt;
	for (int i = 1; i <= cnt; i++) {
		const int64_t t = i, u = cnt - i, a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
		int x = (int)((a * v[0] + b * v[2] + c * v[4] + d * v[6]) / all), y = (int)((a * v[1] + b * v[3] + c * v[5] + d * v[7]) / all);
		rest(r, 100);
		line(r, x0, y0, x, y);
		x0 = x;
		y0 = y;
	}
}
static int level1(struct rip *r, char c, char *s, int n)        /* 0: not done here */
{
	int v[8];
	for (int i = 0; i < 8; i++) v[i] = rip_num(s, n, 2 * i, 2);
	const int X = r->vx0, Y = r->vy0;
#define TEXT(k) (n > (k) ? s + (k) : s), (n > (k) ? unescape(s + (k), n - (k)) : 0)
	switch (c) {
	case 'K': r->nf = r->npool = 0; return 1;
	case 'M': field(r, X + v[1], Y + v[2], X + v[3], Y + v[4], 0, (rip_num(s, n, 10, 1) ? RIP_INVERT : 0) | (rip_num(s, n, 11, 1) ? RIP_CLEAR : 0), 0, TEXT(17)); return 1;
	case 'B': {
		struct rip_style *b = &r->sty;
		*b = (struct rip_style){ v[0], v[1], v[2], rip_num(s, n, 6, 4), rip_num(s, n, 10, 2), rip_num(s, n, 12, 2) & 15, rip_num(s, n, 14, 2) & 15, rip_num(s, n, 16, 2) & 15,
			rip_num(s, n, 18, 2) & 15, rip_num(s, n, 20, 2) & 15, rip_num(s, n, 22, 2), rip_num(s, n, 24, 2), rip_num(s, n, 26, 2) & 15, rip_num(s, n, 28, 2) & 15 };
		if (b->size > W) b->size = W;
		return 1;
	}
	case 'U': if (r->von) button(r, v[0], v[1], v[2], v[3], v[4], rip_num(s, n, 10, 1), TEXT(12)); return 1;
	case 'C': clip_get(r, X + v[0], Y + v[1], X + v[2], Y + v[3]); return 1;
	case 'P': rip_paste(r, X + v[0], Y + v[1], v[2]); return 1;
	case 'G': {                     /* by 8 dots, cut on the right, not made wider as the specification has it */
		int x0 = v[0] & ~7, x1 = (v[2] & ~7) - 1, y0 = v[1], y1 = v[3], d = v[5], h = y1 - y0;
		if (x1 >= W) x1 = W - 1;
		if (x0 > x1 || h < 0 || y1 >= H || d + h >= H || d == y0) return 1;
		for (int i = 0; i <= h; i++) { int k = d < y0 ? i : h - i; memcpy(r->pic + (d + k) * W + x0, r->pic + (y0 + k) * W + x0, (size_t)(x1 - x0 + 1)); }
		touched(r, x0, d, x1, d + h);
		return 1;
	}
	case 'T': r->ton = 1; r->tx0 = X + v[0]; r->ty = Y + v[1]; r->tx1 = X + v[2]; r->ty1 = Y + v[3]; return 1;
	case 't': if (r->von) region(r, TEXT(1), rip_num(s, n, 0, 1)); return 1;
	case 'E': r->ton = 0; return 1;
	}
	return 0;
}
static void run(struct rip *r, char *s, int n)
{
	int v[9];
	if (!n) return;
	char c = *s++;
	n--;
	if (c == '1' && n && level1(r, s[0], s + 1, n - 1)) return;
	if (c >= '1' && c <= '9') { if (r->other) r->other(r->ctx, s - 1, unescape(s - 1, n + 1)); return; }
#define N(k) rip_num(s, n, 2 * (k), 2)
	for (int i = 0; i < 9; i++) v[i] = N(i);
	const int X = r->vx0, Y = r->vy0;
	switch (c) {                    /* what does not draw */
	case '*': rip_reset(r); if (r->other) r->other(r->ctx, "*", 1); return;
	case 'v':
		r->von = v[0] || v[1] || v[2] || v[3];
		if (!r->von) return;
		if (v[2] >= W) v[2] = W - 1;
		if (v[3] >= H) v[3] = H - 1;
		if (v[0] > v[2] || v[1] > v[3]) { r->von = 0; return; }
		r->vx0 = v[0]; r->vy0 = v[1]; r->vx1 = v[2]; r->vy1 = v[3];
		return;
	case 'c': r->color = v[0] & 15; return;
	case 'Q': for (int i = 0; i < 16; i++) r->pal[i] = (uint8_t)(N(i) & 63); r->newpal = 1; return;
	case 'a': r->pal[v[0] & 15] = (uint8_t)(v[1] & 63); r->newpal = 1; return;
	case 'W': r->xor = v[0] == 1; return;
	case 'm': r->x = v[0]; r->y = v[1]; return;
	case 'Y': r->font = v[0] > 10 ? 0 : v[0]; r->dir = v[1] == 1; r->size = v[2]; return;
	case '=': r->lpat = v[0] < 4 ? LINES[v[0]] : (uint16_t)rip_num(s, n, 2, 4); r->thick = v[3]; return;
	case 'S': if (v[0] > 11) return; memcpy(r->fpat, PATTERN[v[0]], 8); r->fcol = (uint8_t)(v[1] & 15); return;
	case 's': for (int i = 0; i < 8; i++) r->fpat[i] = (uint8_t)v[i]; r->fcol = (uint8_t)(v[8] & 15); return;
	case 'w': case 'e': case 'g': case 'H': case '>': case '#': if (r->other) r->other(r->ctx, s - 1, n + 1); return;
	}
	if (!r->von) return;
	switch (c) {
	case 'E': erase(r); break;
	case 'T': rip_text(r, s, unescape(s, n)); break;
	case '@': r->x = v[0]; r->y = v[1]; if (n > 4) rip_text(r, s + 4, unescape(s + 4, n - 4)); break;
	case 'X': dot(r, X + v[0], Y + v[1], 0); dirty(r, X + v[0], Y + v[1], X + v[0], Y + v[1]); break;
	case 'L': line(r, X + v[0], Y + v[1], X + v[2], Y + v[3]); break;
	case 'R':
		line(r, X + v[0], Y + v[1], X + v[2], Y + v[1]);
		line(r, X + v[2], Y + v[1], X + v[2], Y + v[3]);
		line(r, X + v[2], Y + v[3], X + v[0], Y + v[3]);
		line(r, X + v[0], Y + v[3], X + v[0], Y + v[1]);
		break;
	case 'B': {
		int a = v[0] < v[2] ? 0 : 2, b = v[1] < v[3] ? 1 : 3;
		for (int y = v[b]; y <= v[4 - b]; y++) row(r, X + v[a], X + v[2 - a], Y + y, 0);
		dirty2(r, X + v[0], Y + v[1], X + v[2], Y + v[3], 0);
		break;
	}
	case 'C': ellipse(r, X + v[0], Y + v[1], 0, 360, v[2], aspect(v[2]), 0, 0); break;
	case 'O': case 'V': if (v[2] != v[3]) ellipse(r, X + v[0], Y + v[1], v[2], v[3], v[4], v[5], 0, 0); break;
	case 'o': ellipse(r, X + v[0], Y + v[1], 0, 360, v[2], v[3], 1, 0); break;
	case 'A': if (v[2] != v[3]) ellipse(r, X + v[0], Y + v[1], v[2], v[3], v[4], aspect(v[4]), 0, 0); break;
	case 'I': if (v[2] != v[3]) ellipse(r, X + v[0], Y + v[1], v[2], v[3], v[4], aspect(v[4]), 1, 1); break;
	case 'i': if (v[2] != v[3]) ellipse(r, X + v[0], Y + v[1], v[2], v[3], v[4], v[5], 1, 1); break;
	case 'Z': for (int i = 0; i < 8; i++) v[i] += i & 1 ? Y : X; bezier(r, v, v[8]); break;
	case 'P': case 'p': case 'l': {
		int k = v[0] > NPT ? NPT : v[0];
		if (k > (n - 2) / 4) k = (n - 2) / 4;
		if (k < 2) break;
		for (int i = 0; i < k; i++) { pt[2 * i] = (int16_t)(X + N(1 + 2 * i)); pt[2 * i + 1] = (int16_t)(Y + N(2 + 2 * i)); }
		poly(r, k, c != 'l', c == 'p');
		break;
	}
	case 'F': flood(r, X + v[0], Y + v[1], v[2] & 15); break;
	}
}

/* ---------------------------------------------------------------- the parser */
enum { S_TEXT, S_BANG, S_CMD, S_SKIP };
static void done(struct rip *r)
{
	if (r->before) r->before(r->ctx);
	if (!r->over) run(r, r->cmd, r->len);
	r->len = r->over = 0;
}
void rip_do(struct rip *r, const char *s, int n)
{
	char b[32];                     /* not r->cmd: it may hold half a command */
	if (n > (int)sizeof b) return;
	memcpy(b, s, (size_t)n);
	run(r, b, n);
}
void rip_aside(struct rip *r, struct rip_aside *a)
{
	*a = (struct rip_aside){ .st = r->st, .bol = r->bol, .esc = r->esc, .cont = r->cont, .ansi = r->ansi, .held = r->held, .hold = { r->hold[0], r->hold[1], r->hold[2] }, .local = r->local, .len = r->len, .over = r->over };
	memcpy(a->cmd, r->cmd, (size_t)r->len);
	r->st = S_TEXT;
	r->bol = r->local = 1;
	r->esc = r->cont = r->ansi = r->held = 0;
	r->len = r->over = 0;
}
void rip_back(struct rip *r, const struct rip_aside *a)
{
	if (r->st == S_CMD) done(r);
	r->st = a->st; r->bol = a->bol; r->esc = a->esc; r->cont = a->cont; r->ansi = a->ansi; r->held = a->held; r->local = a->local;
	memcpy(r->hold, a->hold, 3);
	r->len = a->len;
	r->over = a->over;
	memcpy(r->cmd, a->cmd, (size_t)a->len);
}
void rip_feed(struct rip *r, const uint8_t *b, uint32_t n)
{
	const uint8_t *from = 0;        /* plain text not given on yet */
#define FLUSH() do { if (from && r->text && b > from) r->text(r->ctx, from, (uint32_t)(b - from)); from = 0; } while (0)
	for (; n; n--, b++) {
		uint8_t c = *b;
		if (r->held) {                  /* ESC [ 0 ! asks what we are, 1 switches off, 2 on; a line's start stays one */
			if (r->held == 1 ? c == '[' : r->held == 2 && c >= '0' && c <= '2') { r->hold[r->held++] = c; continue; }
			if (r->held > 1 && c == '!') {
				int k = r->held == 3 ? r->hold[2] - '0' : 0;
				r->held = 0;
				if (r->local) continue;
				if (k) r->off = k == 1;
				else if (r->query) r->query(r->ctx);
				continue;
			}
			if (r->text) r->text(r->ctx, r->hold, r->held);
			r->ansi = r->held > 1 ? 2 : 1;
			r->held = 0;
		}
		if (c == 27 && r->st == S_TEXT) { FLUSH(); r->hold[0] = c; r->held = 1; r->ansi = 0; continue; }
		switch (r->st) {
		case S_TEXT:
			if (r->ansi && c >= ' ') {      /* inside a sequence: as if it were not there */
				if (!from) from = b;
				if (r->ansi == 1 || (c >= '@' && c <= '~')) r->ansi = 0;
				break;
			}
			r->ansi = 0;
			if (!r->off && ((c == '!' && r->bol) || c == 1 || c == 2)) { FLUSH(); r->st = S_BANG; r->esc = c; break; }
			if (!from) from = b;
			r->bol = c < ' ';               /* RIPterm: behind any control character */
			break;
		case S_BANG:
			if (c == '|') { r->st = S_CMD; r->len = r->over = 0; r->esc = r->cont = 0; break; }
			if (r->text) r->text(r->ctx, &r->esc, 1);
			r->st = S_TEXT;
			r->bol = c < ' ';
			from = b;
			break;
		case S_CMD:
			if (r->cont) {          /* after a backslash at a line's end */
				if (c == '\n' || c == '\r') break;
				r->cont = 0;
			}
			if (c == '\n' || c == '\r') {
				if (r->esc) { r->esc = 0; r->cont = 1; if (r->len) r->len--; break; }
				done(r);
				r->st = S_TEXT;
				r->bol = 1;
				if (c == '\r') r->st = S_SKIP;
				break;
			}
			if (c == '|' && !r->esc) { done(r); break; }
			r->esc = c == '\\' && !r->esc;
			if (r->len < RIP_CMD) r->cmd[r->len++] = (char)c; else r->over = 1;
			break;
		case S_SKIP:                    /* the LF of the CR LF of a line of commands */
			r->st = S_TEXT;
			if (c == '\n') break;
			n++;
			b--;
			break;
		}
	}
	FLUSH();
}
