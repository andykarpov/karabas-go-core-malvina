/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О54: NAPLPS, ANSI X3.110-1983: the parser and the drawing (nap.h). What the standard leaves open is done as TurShow 1.05 does
 * it (docs/PLAN.md О54). All numbers come from a stranger: every dot is clipped, every sum is kept small. */
#include <string.h>
#include "nap.h"
#include "napfont.h"

#define W NAP_W
#define H NAP_H_
#define TOP (NAP_ONE * 25 / 32)         /* 0.78125: the top of what is seen */
#define FAR (2 * NAP_ONE)
#define WORK 5000                       /* for one nap_feed(): about 40 ms, and what the last command takes */
#define MOST 200000                     /* for one command, under a second: the rest of its lines is not drawn; pictures stay under a half of it */
#define STEPS 200000                    /* bytes of macros a byte of the line may cause */
enum { RESET, DOMAIN, TEXT, TEXTURE, PSETA, PSETR, POINTA, POINTR, LINEA, LINER, SLINEA, SLINER, ARC, ARCF, SARC, SARCF, RECT, RECTF, SRECT, SRECTF,
	POLY, POLYF, SPOLY, SPOLYF, FIELD, INCPT, INCLN, INCPOLY, SETCOL, WAIT, SELCOL, BLINK };
enum { PRIM, SUPP, PDI, MOSAIC, MACRO, DRCS, NONE };
enum { P_NAME = 1, P_REPEAT, P_APS, P_NSR };

static int32_t lim(int32_t v) { return v < -FAR ? -FAR : v > FAR ? FAR : v; }
static int32_t ab(int32_t v) { return v < 0 ? -v : v; }
/* 32 of a million: 1/40, a character's width, is not a whole number of them, 40 of these are short of 640 dots */
static int px(const struct nap *n, int32_t x) { return ((x + 32) >> 4) * n->kx >> 16; }
static int py(const struct nap *n, int32_t y)           /* rows up from the bottom */
{
	int32_t v = ((y + 32) >> 4) * n->ky;
	return (v >= 0 ? v / 5 : -((4 - v) / 5)) >> 16;
}
static int row_of(const struct nap *n, int32_t y) { return n->th - 1 - py(n, y); }

/* ---------------------------------------------------------------- what is drawn, where */
void nap_touch(struct nap *n, int x0, int y0, int x1, int y1)
{
	if (x0 < n->dx0) n->dx0 = x0;
	if (y0 < n->dy0) n->dy0 = y0;
	if (x1 > n->dx1) n->dx1 = x1;
	if (y1 > n->dy1) n->dy1 = y1;
}
void nap_seen(struct nap *n) { n->dx0 = W; n->dy0 = H; n->dx1 = n->dy1 = -1; }
static void took(struct nap *n, int c, int x0, int y0, int x1, int y1)  /* the colour c is there now */
{
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= n->tw) x1 = n->tw - 1;
	if (y1 >= n->th) y1 = n->th - 1;
	if (n->to != n->pic || x0 > x1 || y0 > y1) return;
	nap_touch(n, x0, y0, x1, y1);
	if (x0 < n->cx0[c]) n->cx0[c] = (int16_t)x0;
	if (y0 < n->cy0[c]) n->cy0[c] = (int16_t)y0;
	if (x1 > n->cx1[c]) n->cx1[c] = (int16_t)x1;
	if (y1 > n->cy1[c]) n->cy1[c] = (int16_t)y1;
}
static int spent(const struct nap *n) { return n->work - n->work0 > MOST; }     /* thousands of strokes by a pel as large as the screen */
static void drew(struct nap *n, int x0, int y0, int x1, int y1)
{
	took(n, n->fg, x0, y0, x1, y1);
	if (n->mode == 2) took(n, n->bg, x0, y0, x1, y1);
}
static void clear(struct nap *n, int c)
{
	memset(n->to, c, (size_t)(n->tw * n->th));
	n->work += 20000;
	if (n->to != n->pic) return;
	for (int i = 0; i < 16; i++) { n->cx0[i] = W; n->cy0[i] = H; n->cx1[i] = n->cy1[i] = -1; }
	took(n, c, 0, 0, W - 1, H - 1);
}
static inline void dot(struct nap *n, int x, int y, int c) { if (x >= 0 && x < n->tw && y >= 0 && y < n->th) n->to[y * n->tw + x] = (uint8_t)c; }

static int masked(const struct nap *n, const struct nap_def *m, int u, int v, int w, int h)     /* a dot of a mask of w x h dots, v from below */
{
	int k = (n->mw < 0 ? w - 1 - u : u) * m->w / w, j = (n->mh < 0 ? h - 1 - v : v) * m->h / h;
	return n->pool[m->at + j * ((m->w + 7) / 8) + (k >> 3)] & 0x80 >> (k & 7);
}
/* a row of an area, both ends with it: solid, hatched, by a mask */
static void row(struct nap *n, int a, int b, int y, int solid)
{
	if (y < 0 || y >= n->th || b < 0 || a >= n->tw) return;
	if (a < 0) a = 0;
	if (b >= n->tw) b = n->tw - 1;
	if (a > b) return;
	uint8_t *p = n->to + y * n->tw;
	int pat = solid ? 0 : n->pat, up = n->th - 1 - y;
	if (pat && pat < 4) {
		int w = px(n, ab(n->pw)), h = py(n, ab(n->ph));
		if (!n->pw && !n->ph) pat = 0;
		if (w < 1) w = 1;
		if (h < 1) h = 1;
		if (pat & 2 && !(up / h & 1)) pat = 0;          /* a line lies here */
		else if (pat & 1) {
			int left = w - a % w, on = !(a / w & 1);
			for (int x = a; x <= b; x++) {
				if (on) p[x] = n->fg; else if (n->mode == 2) p[x] = n->bg;
				if (!--left) { left = w; on = !on; }
			}
			n->work += (uint32_t)(b - a) / 2;
			return;
		} else if (pat) {
			if (n->mode == 2) memset(p + a, n->bg, (size_t)(b - a + 1));
			return;
		}
	}
	if (pat && n->mask[pat - 4].n) {        /* a mask nobody has defined: solid, as TurShow */
		const struct nap_def *m = &n->mask[pat - 4];
		int w = px(n, ab(n->mw)), h = py(n, ab(n->mh));
		if (w < 1) w = 1;
		if (h < 1) h = 1;
		int v = up % h, u = a % w;
		if (w * h <= (int)sizeof n->tile) {     /* the mask in dots, made once */
			if (n->tpat != pat || n->tilew != w || n->tileh != h) {
				n->tpat = (uint8_t)pat;
				n->tilew = (int16_t)w;
				n->tileh = (int16_t)h;
				for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) n->tile[j * w + i] = (uint8_t)masked(n, m, i, j, w, h);
				n->work += (uint32_t)(w * h) * 4;
			}
			const uint8_t *s = n->tile + v * w, *t = s + u, *e = s + w;
			const uint8_t fg = n->fg, bg = n->bg;
			uint8_t *q = p + a, *z = p + b;
			if (n->mode == 2) for (; q <= z; q++) { *q = *t ? fg : bg; if (++t == e) t = s; }
			else for (; q <= z; q++) { if (*t) *q = fg; if (++t == e) t = s; }
			n->work += (uint32_t)(b - a) / 4 + 6;
			return;
		}
		for (int x = a; x <= b; x++) {
			if (masked(n, m, u, v, w, h)) p[x] = n->fg; else if (n->mode == 2) p[x] = n->bg;
			if (++u == w) u = 0;
		}
		n->work += (uint32_t)(b - a) * 5;
		return;
	}
	n->work += (uint32_t)(b - a) / 16 + 4;
	if (b - a < 8) { for (uint8_t *q = p + a, *e = p + b, f = n->fg; q <= e; ) *q++ = f; return; }
	memset(p + a, n->fg, (size_t)(b - a + 1));
}
static void box(struct nap *n, int x0, int y0, int x1, int y1, int solid)
{
	if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
	if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
	drew(n, x0, y0, x1, y1);
	if (y0 < 0) y0 = 0;
	if (y1 >= n->th) y1 = n->th - 1;
	for (int y = y0; y <= y1; y++) row(n, x0, x1, y, solid);
}

/* ---------------------------------------------------------------- polygons */
struct edge { int16_t y0, y1; int32_t x, dx; };
static struct edge E[NAP_POINTS + 2];
static int16_t P[NAP_POINTS + 2][2], act[NAP_POINTS + 2], xs[NAP_POINTS + 2];

static void area(struct nap *n, int16_t (*p)[2], int k, int solid)
{
	int m = 0, x0 = p[0][0], y0 = p[0][1], x1 = x0, y1 = y0;
	for (int i = 0; i < k; i++) {
		const int16_t *a = p[i], *b = p[i + 1 == k ? 0 : i + 1];
		if (a[0] < x0) x0 = a[0];
		if (a[0] > x1) x1 = a[0];
		if (a[1] < y0) y0 = a[1];
		if (a[1] > y1) y1 = a[1];
		if (a[1] == b[1]) continue;
		if (a[1] > b[1]) { const int16_t *t = a; a = b; b = t; }
		if (b[1] <= 0 || a[1] >= n->th) continue;
		struct edge e = { a[1], b[1], (int32_t)a[0] * 65536 + 32768, (int32_t)(b[0] - a[0]) * 65536 / (b[1] - a[1]) };
		if (e.y0 < 0) { e.x -= e.y0 * e.dx; e.y0 = 0; }
		E[m++] = e;
	}
	for (int gap = m / 2; gap; gap /= 2) for (int i = gap; i < m; i++) {
		struct edge e = E[i];
		int j = i;
		for (; j >= gap && E[j - gap].y0 > e.y0; j -= gap) E[j] = E[j - gap];
		E[j] = e;
	}
	drew(n, x0, y0, x1, y1);
	int na = 0, next = 0;
	for (int y = m ? E[0].y0 : n->th; y < n->th && (na || next < m) && !spent(n); y++) {
		while (next < m && E[next].y0 == y) act[na++] = (int16_t)next++;
		int c = 0;
		for (int i = 0; i < na; i++) {
			int16_t id = act[i];
			struct edge *e = &E[id];
			if (e->y1 == y) continue;
			int16_t x = (int16_t)(e->x >> 16);
			e->x += e->dx;
			int j = c++;
			for (; j && xs[j - 1] > x; j--) { xs[j] = xs[j - 1]; act[j] = act[j - 1]; }
			xs[j] = x;
			act[j] = id;
		}
		na = c;
		for (int i = 0; i + 1 < c; i += 2) row(n, xs[i], xs[i + 1], y, solid);
		n->work += 4 + (uint32_t)c * 2;
	}
}

/* ---------------------------------------------------------------- lines: the logical pel goes along them */
static void pel(const struct nap *n, int *x, int *y, int *w, int *h)    /* its box when the drawing point is at x, y */
{
	*w = px(n, ab(n->pw) + NAP_ONE / (2 * W));      /* to the nearest */
	*h = py(n, ab(n->ph) + NAP_ONE / (2 * W));
	if (*w < 1) *w = 1;
	if (*h < 1) *h = 1;
	if (n->pw < 0) *x -= *w - 1;
	if (n->ph >= 0) *y -= *h - 1;
}
static void line1(struct nap *n, int x0, int y0, int x1, int y1)        /* one dot wide */
{
	int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1, sx = x1 > x0 ? 1 : -1, sy = y1 > y0 ? 1 : -1, k = dx > dy ? dx : dy, e = k / 2;
	n->work += (uint32_t)k;
	for (int i = 0; i <= k; i++) {
		dot(n, x0, y0, n->fg);
		if (dx > dy) { x0 += sx; if ((e -= dy) < 0) { e += dx; y0 += sy; } }
		else { y0 += sy; if ((e -= dx) < 0) { e += dy; x0 += sx; } }
	}
}
static void stroke(struct nap *n, int x0, int y0, int x1, int y1)
{
	int w, h, ox = 0, oy = 0;
	pel(n, &ox, &oy, &w, &h);
	x0 += ox; x1 += ox; y0 += oy; y1 += oy;
	if (x0 > x1) { int t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
	w--; h--;
	if (x0 == x1 || y0 == y1) { if (y0 > y1) { int t = y0; y0 = y1; y1 = t; } box(n, x0, y0, x1 + w, y1 + h, 1); return; }
	drew(n, x0, y0 < y1 ? y0 : y1, x1 + w, (y0 < y1 ? y1 : y0) + h);
	if (!w && !h) { line1(n, x0, y0, x1, y1); return; }
	int16_t d[6][2] = { { (int16_t)x0, (int16_t)y0 }, { (int16_t)(x0 + w), (int16_t)y0 }, { (int16_t)(x1 + w), (int16_t)y1 }, { (int16_t)(x1 + w), (int16_t)(y1 + h) }, { (int16_t)x1, (int16_t)(y1 + h) }, { (int16_t)x0, (int16_t)(y0 + h) } };
	if (y0 > y1) {                  /* it goes up */
		d[1][0] = (int16_t)x1; d[1][1] = (int16_t)y1;
		d[2][0] = (int16_t)(x1 + w); d[2][1] = (int16_t)y1;
		d[4][0] = (int16_t)(x0 + w); d[4][1] = (int16_t)(y0 + h);
	}
	area(n, d, 6, 1);
}
static void line(struct nap *n, int x0, int y0, int x1, int y1)         /* with its texture */
{
	static const uint8_t dash[4][4] = { { 0 }, { 1, 1, 1, 1 }, { 3, 3, 3, 3 }, { 3, 1, 1, 1 } };
	int dx = x1 - x0, dy = y1 - y0, across = ab(dx) >= ab(dy), k = across ? (int)ab(dx) : (int)ab(dy), at = 0, i = 0;
	int u = across ? px(n, ab(n->pw)) : py(n, ab(n->ph));
	if (!n->ltex || u < 1 || !k) { stroke(n, x0, y0, x1, y1); return; }
	if (n->mode == 2) { uint8_t f = n->fg; n->fg = n->bg; stroke(n, x0, y0, x1, y1); n->fg = f; }
	for (; at <= k && !spent(n); i++) {
		int b = at + dash[n->ltex][i & 3] * u, e = i & 1 ? at : b - u;          /* the pel itself is u long */
		if (e > k) e = k;
		if (!(i & 1)) stroke(n, x0 + dx * at / k, y0 + dy * at / k, x0 + dx * e / k, y0 + dy * e / k);
		at = b;
	}
	stroke(n, x1, y1, x1, y1);
}
static void put(struct nap *n, int i, int32_t x, int32_t y) { P[i][0] = (int16_t)px(n, x); P[i][1] = (int16_t)row_of(n, y); }
static void outline(struct nap *n, int k, int closed)
{
	for (int i = 0; i + 1 < k && !spent(n); i++) line(n, P[i][0], P[i][1], P[i + 1][0], P[i + 1][1]);
	if (closed && k > 1) line(n, P[k - 1][0], P[k - 1][1], P[0][0], P[0][1]);
}
static void figure(struct nap *n, int k, int filled, int closed)        /* the k corners in P */
{
	if (!filled) { outline(n, k, closed); return; }
	uint8_t t = n->ltex, f = n->fg;
	n->ltex = 0;
	if (k > 2) area(n, P, k, 0);
	if (!n->pat || !(n->pw | n->ph) || k < 3) outline(n, k, 1);
	n->ltex = t;
	if (!n->high) return;
	n->fg = n->mode == 2 ? n->bg : 0;
	outline(n, k, 1);
	n->fg = f;
}

/* ---------------------------------------------------------------- arcs: angles of 65536 to the circle */
static const int16_t ATAN[14] = { 8192, 4836, 2555, 1297, 651, 326, 163, 81, 41, 20, 10, 5, 3, 1 };
static int angle(int32_t x, int32_t y)
{
	int a = 0;
	while (ab(x) > 0x1000000 || ab(y) > 0x1000000) { x /= 2; y /= 2; }
	while ((x || y) && ab(x) < 0x800000 && ab(y) < 0x800000) { x *= 2; y *= 2; }
	if (x < 0) { x = -x; y = -y; a = 32768; }
	for (int i = 0; i < 14; i++) {
		int32_t t = x;
		if (y > 0) { x += y >> i; y -= t >> i; a += ATAN[i]; }
		else { x -= y >> i; y += t >> i; a -= ATAN[i]; }
	}
	return a & 65535;
}
static void turned(int a, int32_t *c, int32_t *s)               /* cos, sin, 16384 = 1 */
{
	int32_t x = 9949, y = 0;
	int far = (a + 16384) & 32768;
	a = (int16_t)(far ? a + 32768 : a);
	x *= 256;
	for (int i = 0; i < 14; i++) {
		int32_t t = x;
		if (a >= 0) { x -= y >> i; y += t >> i; a -= ATAN[i]; }
		else { x += y >> i; y -= t >> i; a += ATAN[i]; }
	}
	x = (x + 128) >> 8;
	y = (y + 128) >> 8;
	*c = far ? -x : x;
	*s = far ? -y : y;
}
static int32_t root(uint64_t v)
{
	uint64_t r = 0;
	for (uint64_t b = (uint64_t)1 << 30; b; b >>= 1) if ((r + b) * (r + b) <= v) r += b;
	return (int32_t)r;
}
static void round_arc(struct nap *n, int32_t cx, int32_t cy, int32_t r, int from, int sweep, int32_t (*end)[2])
{
	int k = (int)((int64_t)r * ab(sweep) / 65536 * n->kx * 2 / 3 >> 20);    /* corners about 9 dots from one another */
	k = k < 12 ? 12 : k > 200 ? 200 : k;
	n->work += (uint32_t)k * 30;
	for (int i = 0; i <= k; i++) {
		int32_t c, s;
		turned((from + sweep * i / k) & 65535, &c, &s);
		put(n, i, lim(cx + (int32_t)((int64_t)r * c >> 14)), lim(cy + (int32_t)((int64_t)r * s >> 14)));
	}
	if (end) { put(n, 0, end[0][0], end[0][1]); put(n, k, end[2][0], end[2][1]); }
	n->np = k + 1;
}
static int32_t curve(int32_t a, int32_t b, int32_t c, int32_t d, int t) /* Catmull-Rom from b to c, t of 16 */
{
	return (int32_t)((2 * (int64_t)b * 4096 + (int64_t)(c - a) * t * 256 + (2 * (int64_t)a - 5 * (int64_t)b + 4 * (int64_t)c - d) * t * t * 16 + (3 * (int64_t)b - a - 3 * (int64_t)c + d) * t * t * t) >> 13);
}
static void arc(struct nap *n, int filled)
{
	int32_t (*p)[2] = n->pt;
	int k = n->np, full = 0;
	if (k < 2) return;
	if (k > 3) {                    /* a curve through all */
		int m = (NAP_POINTS - 1) / (k - 1), o = 0;
		m = m > 16 ? 16 : m > 8 ? 8 : m > 4 ? 4 : m > 1 ? 2 : 1;
		for (int i = 0; i < k - 1; i++) for (int t = 0; t < m; t++) {
			const int32_t *a = p[i ? i - 1 : 0], *d = p[i + 2 < k ? i + 2 : k - 1];
			put(n, o++, lim(curve(a[0], p[i][0], p[i + 1][0], d[0], t * 16 / m)), lim(curve(a[1], p[i][1], p[i + 1][1], d[1], t * 16 / m)));
		}
		put(n, o++, p[k - 1][0], p[k - 1][1]);
		n->np = o;
	} else if (k == 2 || (p[0][0] == p[2][0] && p[0][1] == p[2][1])) {
		int32_t dx = (p[0][0] - p[1][0]) / 2, dy = (p[0][1] - p[1][1]) / 2;
		full = 1;
		round_arc(n, p[1][0] + dx, p[1][1] + dy, root((uint64_t)((int64_t)dx * dx + (int64_t)dy * dy)), angle(dx, dy), 65536, 0);
	} else {
		int64_t bx = (p[1][0] - p[0][0]) >> 4, by = (p[1][1] - p[0][1]) >> 4, cx = (p[2][0] - p[0][0]) >> 4, cy = (p[2][1] - p[0][1]) >> 4;
		int64_t d = 2 * (bx * cy - by * cx), bb = bx * bx + by * by, cc = cx * cx + cy * cy, ux = 0, uy = 0;
		if (d) { ux = (cy * bb - by * cc) / d; uy = (bx * cc - cx * bb) / d; }
		if (!d || ux > 0x80000 || ux < -0x80000 || uy > 0x80000 || uy < -0x80000) {     /* nearly straight */
			for (int i = 0; i <= 16; i++) {
				int32_t v[2];
				for (int j = 0; j < 2; j++) {
					int64_t q = 2 * (int64_t)p[1][j] - (p[0][j] + (int64_t)p[2][j]) / 2;
					v[j] = lim((int32_t)((p[0][j] * (int64_t)((16 - i) * (16 - i)) + 2 * q * i * (16 - i) + p[2][j] * (int64_t)(i * i)) >> 8));
				}
				put(n, i, v[0], v[1]);
			}
			n->np = 17;
		} else {
			int32_t x = (int32_t)ux, y = (int32_t)uy;
			int a = angle(-x, -y), t1 = (angle((int32_t)bx - x, (int32_t)by - y) - a) & 65535, t2 = (angle((int32_t)cx - x, (int32_t)cy - y) - a) & 65535;
			round_arc(n, p[0][0] + x * 16, p[0][1] + y * 16, root((uint64_t)((int64_t)x * x + (int64_t)y * y)) * 16, a, t1 <= t2 ? t2 : t2 - 65536, p);
		}
	}
	figure(n, n->np, filled, full);
}

/* ---------------------------------------------------------------- the memory of the service's own things */
static void drop(struct nap *n, struct nap_def *d)
{
	int at = d->at, k = d->n;
	d->n = 0;
	if (!k) return;
	memmove(n->pool + at, n->pool + at + k, (size_t)(n->npool - at - k));
	n->npool -= k;
	for (int i = 0; i < 96; i++) {
		if (n->macro[i].n && n->macro[i].at > at) n->macro[i].at = (uint16_t)(n->macro[i].at - k);
		if (n->drcs[i].n && n->drcs[i].at > at) n->drcs[i].at = (uint16_t)(n->drcs[i].at - k);
		if (i < 4 && n->mask[i].n && n->mask[i].at > at) n->mask[i].at = (uint16_t)(n->mask[i].at - k);
	}
	if (n->defat > at) n->defat = (uint16_t)(n->defat - k);
	for (int i = 0; i < n->deep; i++) {
		if (n->play[i].at >= at + k) { n->play[i].at = (uint16_t)(n->play[i].at - k); n->play[i].end = (uint16_t)(n->play[i].end - k); }
		else if (n->play[i].end > at) n->play[i].at = n->play[i].end = 0;       /* it is this one: over */
	}
}
static void screen(struct nap *n) { n->to = n->pic; n->tw = W; n->th = H; n->kx = W; n->ky = 3072; }
static void def_begin(struct nap *n, int kind, int name)
{
	n->def = (uint8_t)kind;
	n->tpat = 0;
	n->name = (uint8_t)name;
	if (kind <= 3) { drop(n, &n->macro[name]); n->defat = (uint16_t)n->npool; return; }
	int32_t w = ab(kind == 4 ? n->cw : n->mw), h = ab(kind == 4 ? n->ch : n->mh);
	int dw, dh;
	drop(n, kind == 4 ? &n->drcs[name] : &n->mask[name]);
	screen(n);
	while (px(n, w) > 64 || py(n, h) > 64) { w /= 2; h /= 2; }
	dw = px(n, w);
	dh = py(n, h);
	n->tw = dw < 1 ? 1 : dw;
	n->th = dh < 1 ? 1 : dh;
	if (w < h) w = h;               /* the longer side is the whole of 1.0 */
	n->kx = (int)((w >> 4) * W >> 16);
	n->ky = (int)((w >> 4) * 3072 >> 16);
	n->to = n->cell;
	memset(n->cell, 0, sizeof n->cell);
}
static void def_end(struct nap *n)
{
	int kind = n->def;
	n->def = n->tpat = 0;
	if (!kind) return;
	if (kind <= 3) {
		n->macro[n->name] = (struct nap_def){ n->defat, (uint16_t)(n->npool - n->defat), (uint8_t)kind, 0 };
		n->defat = 0;
		return;
	}
	struct nap_def *d = kind == 4 ? &n->drcs[n->name] : &n->mask[n->name];
	int line = (n->tw + 7) / 8, k = line * n->th, any = 0;
	if (n->npool + k <= NAP_POOL) {
		uint8_t *p = n->pool + n->npool;
		memset(p, 0, (size_t)k);
		for (int y = 0; y < n->th; y++) for (int x = 0; x < n->tw; x++)        /* rows from the bottom up */
			if (n->cell[(n->th - 1 - y) * n->tw + x]) { p[y * line + (x >> 3)] |= (uint8_t)(0x80 >> (x & 7)); any = 1; }
		if (any || kind == 5) { *d = (struct nap_def){ (uint16_t)n->npool, (uint16_t)k, (uint8_t)n->tw, (uint8_t)n->th }; n->npool += k; }
	}
	screen(n);
	n->x = n->y = n->tx = n->ty = 0;
}
static void store(struct nap *n, int c)
{
	if (n->npool < NAP_POOL) n->pool[n->npool++] = (uint8_t)c;
}

/* ---------------------------------------------------------------- text */
struct place { int32_t x0, y0, x1, y1; };
static struct place field_of(const struct nap *n)               /* the character's field on the unit screen; proportional: as wide as the letter itself */
{
	int32_t w = n->ics == 3 ? n->lw : ab(n->cw), h = ab(n->ch), x = n->tx, y = n->ty;
	switch (n->rot) {
	case 0: return (struct place){ x, y, x + w, y + h };
	case 1: return (struct place){ x - h, y, x, y + w };
	case 2: return (struct place){ x - w, y - h, x, y };
	default: return (struct place){ x, y - w, x + h, y };
	}
}
static struct place room(const struct nap *n)                   /* where the text may be: the active field while it is inside */
{
	struct place f = { n->fx, n->fy, n->fx + n->fw, n->fy + n->fh }, c = field_of(n);
	if (n->fw < 0) { f.x0 = f.x1; f.x1 = n->fx; }
	if (n->fh < 0) { f.y0 = f.y1; f.y1 = n->fy; }
	if (c.x0 >= f.x0 && c.y0 >= f.y0 && c.x1 <= f.x1 && c.y1 <= f.y1 && f.y1 <= TOP) return f;
	return (struct place){ 0, 0, NAP_ONE, TOP };
}
static void cursor_moved(struct nap *n) { n->tx = lim(n->tx); n->ty = lim(n->ty); if (n->move < 2) { n->x = n->tx; n->y = n->ty; } }
static void point_moved(struct nap *n)
{
	n->autonl = 0;
	if (n->move & 1) return;
	n->tx = n->x;
	n->ty = n->y;
	struct place c = field_of(n);           /* not out of the screen */
	if (c.x1 > NAP_ONE) n->tx -= c.x1 - NAP_ONE;
	if (c.x0 < 0) n->tx -= c.x0;
	if (c.y1 > NAP_ONE) n->ty -= c.y1 - NAP_ONE;
	if (c.y0 < 0) n->ty -= c.y0;
}
static void home(struct nap *n) { n->tx = 0; n->ty = TOP - ab(n->ch); cursor_moved(n); }
static void roll(struct nap *n, const struct place *r, int32_t dx, int32_t dy)          /* the picture in r goes by dx, dy */
{
	int x0 = px(n, r->x0), x1 = px(n, r->x1) - 1, y0 = row_of(n, r->y1) + 1, y1 = row_of(n, r->y0), mx = dx < 0 ? -px(n, -dx) : px(n, dx), my = dy < 0 ? py(n, -dy) : -py(n, dy);
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= n->tw) x1 = n->tw - 1;
	if (y1 >= n->th) y1 = n->th - 1;
	if (x0 > x1 || y0 > y1 || (!mx && !my)) return;
	uint8_t c = n->mode == 2 ? n->bg : 0;
	int w = x1 - x0 + 1, keep = w - (int)ab(mx);
	for (int i = 0; i <= y1 - y0; i++) {
		int y = my > 0 ? y1 - i : y0 + i, from = y - my;
		uint8_t *d = n->to + y * n->tw + x0, *s = n->to + from * n->tw + x0;
		if (from < y0 || from > y1 || keep <= 0) { memset(d, c, (size_t)w); continue; }
		memmove(d + (mx > 0 ? mx : 0), s + (mx < 0 ? -mx : 0), (size_t)keep);
		if (mx) memset(mx > 0 ? d : d + keep, c, (size_t)ab(mx));
	}
	n->work += (uint32_t)(w * (y1 - y0 + 1)) / 8;
	for (int i = 0; i < 16; i++) if (i == c || n->cx1[i] >= 0) took(n, i, x0, y0, x1, y1);
}
static void feed_line(struct nap *n, int up)                    /* APD, APU */
{
	static const uint8_t K[4] = { 4, 5, 6, 8 };
	struct place r = room(n), c;
	int hor = n->path < 2;
	int32_t d = (hor == !(n->rot & 1) ? ab(n->ch) : ab(n->cw)) / 4 * K[n->irs], o;
	if (n->path == 0 || n->path == 3) d = -d;       /* -90 degrees from the path: right - down, left - up, up - right, down - left */
	if (up) d = -d;
	if (hor) n->ty += d; else n->tx += d;
	c = field_of(n);
	if (hor) {
		o = c.y0 < r.y0 ? r.y0 - c.y0 : c.y1 > r.y1 ? r.y1 - c.y1 : 0;
		if (o) { if (n->scroll) { n->ty += o; roll(n, &r, 0, o); } else n->ty += o > 0 ? r.y1 - c.y1 : r.y0 - c.y0; }
	} else {
		o = c.x0 < r.x0 ? r.x0 - c.x0 : c.x1 > r.x1 ? r.x1 - c.x1 : 0;
		if (o) { if (n->scroll) { n->tx += o; roll(n, &r, o, 0); } else n->tx += o > 0 ? r.x1 - c.x1 : r.x0 - c.x0; }
	}
	cursor_moved(n);
}
static void to_start(struct nap *n)                             /* APR */
{
	struct place r = room(n), c = field_of(n);
	switch (n->path) {
	case 0: n->tx += r.x0 - c.x0; break;
	case 1: n->tx += r.x1 - c.x1; break;
	case 2: n->ty += r.y0 - c.y0; break;
	default: n->ty += r.y1 - c.y1;
	}
	cursor_moved(n);
}
static int fits(const struct nap *n, const struct place *r)
{
	struct place c = field_of(n);
	return n->path == 0 ? c.x1 <= r->x1 : n->path == 1 ? c.x0 >= r->x0 : n->path == 2 ? c.y1 <= r->y1 : c.y0 >= r->y0;
}
static int32_t advance(const struct nap *n, int32_t wide)       /* wide: of a proportional character */
{
	int32_t d = (n->path < 2) == !(n->rot & 1) ? ab(n->cw) : ab(n->ch);
	return n->ics == 1 ? d + d / 4 : n->ics == 2 ? d + d / 2 : n->ics == 3 && wide ? wide : d;
}
static void along(struct nap *n, int32_t d) { if (n->path == 0) n->tx += d; else if (n->path == 1) n->tx -= d; else if (n->path == 2) n->ty += d; else n->ty -= d; }
static void step(struct nap *n, int32_t d)
{
	struct place r = room(n);
	along(n, d);
	cursor_moved(n);
	if (n->ics == 3 || fits(n, &r)) return;         /* proportional: only the next letter tells if it goes in */
	along(n, -d);                   /* the room is told by where it was */
	to_start(n);
	feed_line(n, 0);
	n->autonl = 1;
}

/* the glyph for a field of w x h dots: the largest that goes in, once or twice as large if it can */
struct look { const uint8_t *g; int gw, gh, line, mx, my, ox, oy, sw; };         /* mx 0: none goes in, the smallest is squeezed into sw dots */
static void choose(struct look *l, int w, int h)
{
	static const struct { const uint8_t *g; uint8_t w, h; } F[4] = { { nap_8x16, 8, 16 }, { nap_12x24, 12, 24 }, { nap_14x28, 14, 28 }, { nap_16x32, 16, 32 } };
	int best = 0, few = 0;
	l->g = nap_8x16; l->gw = 8; l->gh = 16; l->line = 1; l->mx = l->my = 0; l->ox = l->oy = 0; l->sw = w;
	for (int i = 0; i < 4; i++) {
		int mx = w / F[i].w, my = h / F[i].h, a = mx * F[i].w * my * F[i].h, f = mx <= 2 && my <= 2;
		if (!a || f < few || (f == few && a <= best)) continue;
		best = a;
		few = f;
		*l = (struct look){ F[i].g, F[i].w, F[i].h, (F[i].w + 7) / 8, mx, my, (w - mx * F[i].w) / 2, (h - my * F[i].h) / 2, w };
	}
}
static int glyph_of(int c) { return c > 32 && c < 127 ? c - 33 : -1; }
static void inked(const uint8_t *g, const struct look *l, int *a, int *b)        /* the first and the last column of a glyph */
{
	uint32_t any = 0;
	for (int y = 0; y < l->gh; y++) any |= l->line == 1 ? (uint32_t)g[y] << 8 : (uint32_t)(g[2 * y] << 8 | g[2 * y + 1]);
	*a = 0;
	*b = l->gw - 1;
	if (!any) { *b = l->gw / 2 - 2; return; }
	while (!(any & 0x8000u >> *a)) ++*a;
	while (!(any & 0x8000u >> *b)) --*b;
}
static int32_t shape(struct nap *n, int c, int set, int w, int h, struct look *l, const uint8_t **g)     /* the glyphs of a letter; how wide it is, 0: as its field */
{
	int k = set == PRIM ? glyph_of(c) : nap_supp[c - 32] - 1;
	choose(l, n->ics == 3 ? (w * 3 + 3) / 4 : w, h);        /* proportional: the pages count on letters narrower than their field */
	if (n->acc) {
		for (unsigned i = 0; i < sizeof nap_pair / sizeof nap_pair[0]; i++) if (nap_pair[i][0] == n->acc && set == PRIM && nap_pair[i][1] == c) { k = nap_pair[i][2]; n->acc = 0; break; }
		if (n->acc && nap_acc[n->acc]) g[1] = l->g + (nap_acc[n->acc] - 1) * l->line * l->gh;
		n->acc = 0;
	}
	if (k >= 0) g[0] = l->g + k * l->line * l->gh;
	if (!g[0]) { g[0] = g[1]; g[1] = 0; }
	if (n->ics != 3) return 0;
	int a = 0, b = l->gw / 2 - 2, gap = l->mx + 1;           /* what is inked and a gap */
	if (!l->mx) l->sw = (w * 2 + 2) / 3;
	if (g[0]) inked(g[0], l, &a, &b);
	if (l->mx) { a *= l->mx; b = (b + 1) * l->mx; } else { a = a * l->sw / l->gw; b = ((b + 1) * l->sw + l->gw - 1) / l->gw; }
	l->ox = gap / 2 - a;
	return ab(n->cw) / w * (b - a + gap);
}
static int cell_w(const struct nap *n) { int v = n->rot & 1 ? py(n, ab(n->cw)) : px(n, ab(n->cw)); return v < 1 ? 1 : v; }
static int cell_h(const struct nap *n) { int v = n->rot & 1 ? px(n, ab(n->ch)) : py(n, ab(n->ch)); return v < 1 ? 1 : v; }
static int part(int k, int of, int n) { return (k * of + n - 1) / n; }  /* where the k-th of n parts begins */
/* a rectangle of a letter's field of w x h dots, u from its left, t from its top, by the turn and the mirrors; the lowest rows are left out */
static void patch(struct nap *n, int x, int y, int w, int h, int u0, int u1, int t0, int t1, int low)
{
	if (u0 < 0) u0 = 0;
	if (u1 > w) u1 = w;
	if (t1 > h - low) t1 = h - low;
	if (u0 >= u1 || t0 >= t1) return;
	int v0 = h - t1, v1 = h - t0, X0, X1, Y0, Y1;
	if (n->cw < 0) { int t = w - u1; u1 = w - u0; u0 = t; }
	if (n->ch < 0) { int t = h - v1; v1 = h - v0; v0 = t; }
	switch (n->rot) {
	case 0: X0 = u0; X1 = u1; Y0 = v0; Y1 = v1; break;
	case 1: X0 = -v1; X1 = -v0; Y0 = u0; Y1 = u1; break;
	case 2: X0 = -u1; X1 = -u0; Y0 = -v1; Y1 = -v0; break;
	default: X0 = v0; X1 = v1; Y0 = -u1; Y1 = -u0;
	}
	Y1 = y - Y1 + 1;                /* the rows of the picture: from Y1 down to Y0 */
	Y0 = y - Y0;
	if (Y1 < 0) Y1 = 0;
	if (Y0 >= n->th) Y0 = n->th - 1;
	for (; Y1 <= Y0; Y1++) row(n, x + X0, x + X1 - 1, Y1, 1);
}
static void letter(struct nap *n, int c, int set)               /* drawn at the cursor, the cursor goes on */
{
	struct look l = { 0 };
	const uint8_t *g[2] = { 0, 0 };
	int w = cell_w(n), h = cell_h(n), over = 0;
	int32_t wide = 0;
	const struct nap_def *d = set == DRCS && n->drcs[c - 32].n ? &n->drcs[c - 32] : 0;
	if (set == SUPP && c >> 4 == 4 && c != 0x40 && c != 0x49 && c != 0x4C) { n->acc = (uint8_t)(c & 15); return; }
	if (set <= SUPP) wide = shape(n, c, set, w, h, &l, g);
	if (n->ics == 3) {
		struct place r = room(n);
		n->lw = wide ? wide : ab(n->cw);
		if (!fits(n, &r)) { n->lw = 0; to_start(n); feed_line(n, 0); n->lw = wide ? wide : ab(n->cw); }
	}
	int x = px(n, n->tx), y = row_of(n, n->ty), quick = !n->rot && n->cw >= 0 && n->ch >= 0, fg = n->fg, bg = n->bg, back = n->mode == 2;
	struct place f = field_of(n);
	int x0 = px(n, f.x0), x1 = px(n, f.x1) - 1, y0 = row_of(n, f.y1) + 1, y1 = row_of(n, f.y0);
	if (n->rev) { fg = n->bg; bg = n->fg; back = 1; over = n->mode != 2; }  /* over: the letter's dots stay as they were */
	if (n->rot || n->ch < 0) { x0--; y0--; x1++; y1++; }
	drew(n, x0, y0, x1, y1);
	n->work += 200 + (uint32_t)(w * h) / 4;
	if (back && !over) {
		uint8_t t = n->fg;
		n->fg = (uint8_t)bg;
		box(n, px(n, f.x0), row_of(n, f.y1) + 1, px(n, f.x1) - 1, row_of(n, f.y0), 1);
		n->fg = t;
	}
	int under = n->under && set != MOSAIC ? py(n, ab(n->ph)) : 0, su = 0, sv = 0;
	if (n->under && set != MOSAIC && under < 1) under = 1;
	if (n->under && set == MOSAIC) { su = px(n, ab(n->pw)); sv = py(n, ab(n->ph)); if (su < 1) su = 1; if (sv < 1) sv = 1; }
	if (quick && !over && set <= SUPP && l.mx && l.mx <= 2 && !under && x >= 0 && y < n->th && x + w <= n->tw && y - h + 1 >= 0) {
		for (int k = 0; k < 2 && g[k]; k++) for (int v = 0; v < l.gh; v++) {
			uint32_t b = l.line == 1 ? (uint32_t)g[k][v] << 8 : (uint32_t)(g[k][2 * v] << 8 | g[k][2 * v + 1]);
			uint8_t *p = n->to + (y - h + 1 + l.oy + v * l.my) * n->tw + x + l.ox, *q = p;
			if (!b) continue;
			for (; b & 0xFFFF; b <<= 1, q += l.mx) if (b & 0x8000 && q >= n->to) for (int m = 0; m < l.mx; m++) q[m] = (uint8_t)fg;
			for (int m = 1; m < l.my; m++) for (int u = 0; u < l.gw * l.mx; u++) if (p[u] == fg && x + l.ox + u >= 0) p[u + m * n->tw] = (uint8_t)fg;
		}
	} else {                        /* in any size, turned, seen in a mirror: a rectangle for each run of a glyph's row */
		int rows = set == MOSAIC ? 3 : d ? d->h : set <= SUPP ? l.gh : 0, cols = set == MOSAIC ? 2 : d ? d->w : l.gw;
		uint8_t f = n->fg;
		n->fg = (uint8_t)(over ? n->fg : fg);
		if (over) {                     /* the field round the letter */
			int in0 = set <= SUPP && l.mx ? l.oy : 0, in1 = set <= SUPP && l.mx ? l.oy + l.gh * l.my : rows ? h : 0;
			patch(n, x, y, w, h, 0, w, 0, in0, under);
			patch(n, x, y, w, h, 0, w, in1, h, under);
		} else if (under) patch(n, x, y, w, h, 0, w, h - under, h, 0);
		for (int gv = 0; gv < rows; gv++) {     /* from the top */
			int t0, t1, open = 0, run = 0;
			if (set == DRCS) { t0 = h - part(rows - gv, h, rows); t1 = h - part(rows - gv - 1, h, rows); }
			else if (set == MOSAIC || !l.mx) { t0 = part(gv, h, rows); t1 = part(gv + 1, h, rows); }
			else { t0 = l.oy + gv * l.my; t1 = t0 + l.my; }
			if (t0 == t1) continue;
			for (int gu = over ? -1 : 0; gu <= cols + over; gu++) {         /* over: the columns beside it are empty ones */
				int on = 0;
				if (gu < 0 || gu >= cols) on = 0;
				else if (set == MOSAIC) on = c == 0x5F || (c & (gv < 2 ? 1 << (2 * gv + gu) : gu ? 64 : 16));
				else if (d) on = n->pool[d->at + (rows - 1 - gv) * ((cols + 7) / 8) + (gu >> 3)] >> (7 - (gu & 7)) & 1;
				else for (int k = 0; k < 2 && g[k]; k++) on |= g[k][gv * l.line + (gu >> 3)] >> (7 - (gu & 7)) & 1;
				if (over) on = !on && gu <= cols;
				const int cut = !on || (su && !over);           /* separated mosaics: each by itself */
				if (on && !run) { open = gu; run = 1; }
				if (!run || !cut) continue;
				run = 0;
				int a = open, e = on ? gu + 1 : gu, u0, u1;
				if (set > SUPP) { u0 = a < 0 ? 0 : part(a, w, cols); u1 = e > cols ? w : part(e, w, cols); }
				else if (l.mx) { u0 = a < 0 ? 0 : l.ox + a * l.mx; u1 = e > cols ? w : l.ox + e * l.mx; }
				else { u0 = a < 0 ? 0 : l.ox + part(a, l.sw, cols); u1 = e > cols ? w : l.ox + part(e, l.sw, cols); }
				patch(n, x, y, w, h, u0, u1 - (over ? 0 : su), t0 + (over ? 0 : sv), t1, over ? under : 0);
			}
		}
		n->fg = f;
	}
	n->last = (uint8_t)c;
	n->lastset = (uint8_t)set;
	n->autonl = 0;
	wide = n->ics == 3 ? n->lw : 0;
	n->lw = 0;
	step(n, advance(n, wide));
}
static void word_out(struct nap *n)
{
	int k = n->nw;
	n->nw = 0;
	if (!k) return;
	struct place r = room(n);
	int32_t x = n->tx, y = n->ty;
	if (n->ics == 3) for (int i = 0; i < k; i++) {
		struct look l;
		const uint8_t *g[2] = { 0, 0 };
		if (n->wset[i] == PRIM || n->word[i] >> 4 != 4) along(n, shape(n, n->word[i], n->wset[i], cell_w(n), cell_h(n), &l, g));
	} else along(n, advance(n, 0) * (k - 1));
	int in = fits(n, &r);
	n->tx = x;
	n->ty = y;
	if (!in) { to_start(n); feed_line(n, 0); }
	for (int i = 0; i < k; i++) letter(n, n->word[i], n->wset[i]);
}
static void character(struct nap *n, int c, int set)
{
	if (c == 127 && set <= SUPP) return;
	if (!n->wrap || set > SUPP) { word_out(n); letter(n, c, set); return; }
	if (c == 32) {
		word_out(n);
		struct place r = room(n);
		if (fits(n, &r) && !n->autonl) letter(n, c, set);
		return;
	}
	n->word[n->nw] = (uint8_t)c;
	n->wset[n->nw++] = (uint8_t)set;
	if (n->nw == (int)sizeof n->word || advance(n, 0) * (n->nw + 1) > NAP_ONE) word_out(n);
}

/* ---------------------------------------------------------------- colours, blinking */
static const uint16_t MAP[16] = { 0, 0111, 0222, 0333, 0444, 0555, 0666, 0777, 0007, 0057, 0074, 0270, 0770, 0720, 0704, 0507 };       /* green, red, blue: 3 bits */
static int five(int v, int most) { return (v * 62 + most) / (2 * most); }       /* of 0 .. most: of 0 .. 31 */
static void colour(struct nap *n, int i, uint16_t v)
{
	if (n->map[i] == v) return;
	n->map[i] = v;
	n->newpal |= (uint16_t)(1u << i);
	for (int k = 0; k < n->nbl; k++) if (n->bl[k].to == i) n->newpal |= (uint16_t)(1u << n->bl[k].from);
}
static void colours(struct nap *n) 
{
	for (int i = 0; i < 16; i++) colour(n, i, (uint16_t)(five(MAP[i] >> 6, 7) << 10 | five(MAP[i] >> 3 & 7, 7) << 5 | five(MAP[i] & 7, 7)));
	n->used = 0x81;
}
static int find(struct nap *n, uint16_t v)                      /* mode 0: the place of a colour */
{
	int best = 0, d0 = 10000;
	for (int i = 0; i < 16; i++) if (n->map[i] == v) { n->used |= (uint16_t)(1u << i); return i; }
	for (int i = 0; i < 16; i++) if (!(n->used & 1u << i)) { n->used |= (uint16_t)(1u << i); colour(n, i, v); return i; }
	for (int i = 0; i < 16; i++) {
		int d = 0;
		for (int s = 0; s < 15; s += 5) { int e = (n->map[i] >> s & 31) - (v >> s & 31); d += e * e; }
		if (d < d0) { d0 = d; best = i; }
	}
	return best;
}
static uint16_t colour_of(const uint8_t *b, int k)
{
	int g = 0, r = 0, u = 0, bits = 0;
	for (int i = 0; i < k && bits < 5; i++) for (int s = 3; s >= 0 && bits < 5; s -= 3, bits++) { int v = b[i] >> s; g = g << 1 | (v >> 2 & 1); r = r << 1 | (v >> 1 & 1); u = u << 1 | (v & 1); }
	return (uint16_t)(five(g, (1 << bits) - 1) << 10 | five(r, (1 << bits) - 1) << 5 | five(u, (1 << bits) - 1));
}
static void blink_off(struct nap *n, int i)
{
	n->newpal |= (uint16_t)(1u << n->bl[i].from);
	memmove(&n->bl[i], &n->bl[i + 1], (size_t)(--n->nbl - i) * sizeof n->bl[0]);
}
static void blink(struct nap *n, int from, int to, int on, int off, int delay)
{
	uint32_t base = n->now;
	for (int i = n->nbl; i--; ) if (n->bl[i].lit) { base = n->bl[i].next - n->bl[i].on * 100u; break; }
	for (int i = n->nbl; i--; ) if (n->bl[i].from == from && n->bl[i].to == to) blink_off(n, i);
	if (!on || !off || n->nbl == NAP_BLINKS) return;
	base = n->nbl ? base + (uint32_t)delay * 100u : n->now;
	n->bl[n->nbl++] = (struct nap_blink){ (uint8_t)from, (uint8_t)to, (uint8_t)on, (uint8_t)off, 0, base };
}
static void blink_stop(struct nap *n, int from) { for (int i = n->nbl; i--; ) if (from < 0 || n->bl[i].from == from) blink_off(n, i); }
int nap_tick(struct nap *n, uint32_t ms)
{
	n->now = ms;
	if (n->waiting && (int32_t)(ms - n->until) >= 0) n->waiting = 0;
	for (int i = 0; i < n->nbl; i++) {
		struct nap_blink *b = &n->bl[i];
		if ((int32_t)(ms - b->next) < 0) continue;
		b->lit = !b->lit;
		b->next += (b->lit ? b->on : b->off) * 100u;
		if ((int32_t)(ms - b->next) >= 0) b->next = ms + (b->lit ? b->on : b->off) * 100u;     /* late: no catching up */
		n->newpal |= (uint16_t)(1u << b->from);
	}
	return n->newpal != 0;
}
uint32_t nap_rgb(const struct nap *n, int c)
{
	int v = n->map[c];
	for (int i = n->nbl; i--; ) if (n->bl[i].from == c && n->bl[i].lit) { v = n->map[n->bl[i].to]; break; }
	return (uint32_t)((v >> 5 & 31) * 255 / 31) << 16 | (uint32_t)((v >> 10) * 255 / 31) << 8 | (uint32_t)((v & 31) * 255 / 31);
}

/* ---------------------------------------------------------------- the commands with coordinates */
static void operand(const struct nap *n, const uint8_t *b, int k, int32_t *x, int32_t *y)
{
	int32_t u = 0, v = 0;
	int bits = 0;
	for (int i = 0; i < k && i < 7; i++) {
		if (n->d3) { u = u << 2 | (b[i] >> 4 & 3); v = v << 2 | (b[i] >> 2 & 3); bits += 2; }
		else { u = u << 3 | (b[i] >> 3 & 7); v = v << 3 | (b[i] & 7); bits += 3; }
	}
	if (u >> (bits - 1) & 1) u -= (int32_t)1 << bits;
	if (v >> (bits - 1) & 1) v -= (int32_t)1 << bits;
	bits--;                         /* behind the point */
	*x = bits <= 20 ? u * ((int32_t)1 << (20 - bits)) : u;
	*y = bits <= 20 ? v * ((int32_t)1 << (20 - bits)) : v;
}
static void rect(struct nap *n, int32_t w, int32_t h, int filled)
{
	int32_t x1 = lim(n->x + w), y1 = lim(n->y + h);
	put(n, 0, n->x, n->y); put(n, 1, x1, n->y); put(n, 2, x1, y1); put(n, 3, n->x, y1);
	if (!filled) outline(n, 4, 1);
	else {
		int a = P[0][0], b = P[2][0], c = P[0][1], d = P[2][1], ox = 0, oy = 0, pw, ph;
		pel(n, &ox, &oy, &pw, &ph);
		if (a > b) { int t = a; a = b; b = t; }
		if (c > d) { int t = c; c = d; d = t; }
		box(n, a + ox, c + oy, b + ox + pw - 1, d + oy + ph - 1, 0);
		if (n->high) { uint8_t f = n->fg, t = n->ltex; n->ltex = 0; n->fg = n->mode == 2 ? n->bg : 0; outline(n, 4, 1); n->fg = f; n->ltex = t; }
	}
	n->x = x1;
}
static void mark(struct nap *n)                                 /* the pel at the drawing point: side by side they leave no gap */
{
	int x0 = px(n, n->x), x1 = px(n, n->x + n->pw), y0 = row_of(n, n->y), y1 = row_of(n, n->y + n->ph);
	if (x1 > x0) x1--; else if (x1 < x0) x0--;
	if (y1 < y0) y1++; else if (y1 > y0) y0++;
	box(n, x0, y0, x1, y1, 1);
}
static void add(struct nap *n, int32_t x, int32_t y) { if (n->np < NAP_POINTS) { n->pt[n->np][0] = x; n->pt[n->np++][1] = y; } }
static void to_point(struct nap *n, int32_t x, int32_t y, int rel)      /* the drawing point goes there with a line */
{
	int a = px(n, n->x), b = row_of(n, n->y);
	n->x = lim(rel ? n->x + x : x);
	n->y = lim(rel ? n->y + y : y);
	line(n, a, b, px(n, n->x), row_of(n, n->y));
}
static void pair(struct nap *n, int32_t x, int32_t y)
{
	int i = n->step++, op = n->op;
	switch (op) {
	case PSETA: case POINTA: n->x = x; n->y = y; if (op == POINTA) mark(n); break;
	case PSETR: case POINTR: n->x = lim(n->x + x); n->y = lim(n->y + y); if (op == POINTR) mark(n); break;
	case LINEA: case LINER: to_point(n, x, y, op == LINER); break;
	case SLINEA: case SLINER: if (i & 1) to_point(n, x, y, op == SLINER); else { n->x = x; n->y = y; } break;
	case RECT: case RECTF: rect(n, x, y, op == RECTF); break;
	case SRECT: case SRECTF: if (i & 1) rect(n, x, y, op == SRECTF); else { n->x = x; n->y = y; } break;
	case SARC: case SARCF: case SPOLY: case SPOLYF: if (!i) { add(n, x, y); break; } /* fall through */
	default:
		if (!n->np) add(n, n->x, n->y);
		x = lim(n->pt[n->np - 1][0] + x);
		y = lim(n->pt[n->np - 1][1] + y);
		add(n, x, y);
	}
}
static void nibble(struct nap *n, int v)                        /* of an incremental line or polygon */
{
	if (n->nib) {
		n->nib = 0;
		if (v & 1) n->ox = -n->ox;
		if (v & 2) n->oy = -n->oy;
		if (!v && n->op == INCLN) n->pen = !n->pen;
		else if (!v) n->nib = 1;
		return;
	}
	if (!v) { n->nib = 1; return; }
	int32_t x = v & 1 ? n->ox : 0, y = v & 2 ? n->oy : 0;
	if (n->op == INCPOLY) {
		if (!n->np) add(n, n->x, n->y);
		add(n, lim(n->pt[n->np - 1][0] + x), lim(n->pt[n->np - 1][1] + y));
	} else if (n->pen) to_point(n, x, y, 1);
	else { n->x = lim(n->x + x); n->y = lim(n->y + y); }
}
static void picture_byte(struct nap *n, int v)                  /* INCREMENTAL POINT: colours in rows */
{
	const int count = n->arg[0];
	int32_t x0 = n->fw < 0 ? n->fx + n->fw : n->fx, x1 = x0 + ab(n->fw), y0 = n->fh < 0 ? n->fy + n->fh : n->fy, y1 = y0 + ab(n->fh);
	if (count < 1 || count > 48 || !n->pw) return;
	for (int i = 5; i >= 0; i--) {
		if (n->nbits < 9) n->bits = n->bits << 1 | (uint32_t)(v >> i & 1);
		if (++n->nbits < count) continue;
		uint8_t f = n->fg;
		int k = count < 9 ? count : 9;
		if (n->mode) n->fg = (uint8_t)((k >= 4 ? n->bits >> (k - 4) : n->bits << (4 - k)) & 15);
		else {
			uint8_t b[3];
			uint32_t t = n->bits << (9 - k);
			b[0] = (uint8_t)(t >> 3);
			b[1] = (uint8_t)(t << 3);
			n->fg = (uint8_t)find(n, colour_of(b, k > 6 ? 2 : 1));
		}
		n->bits = 0;
		n->nbits = 0;
		int32_t e = n->x + n->pw;
		if ((n->pw > 0 ? e <= x1 : e >= x0)) { mark(n); n->x = e; }
		n->fg = f;
		n->work += 20;
		if (n->pw > 0 ? n->x + n->pw <= x1 : n->x + n->pw >= x0) continue;
		n->x = n->pw > 0 ? x0 : x1;     /* the row is full: what is left of the byte is nothing */
		e = n->y + 2 * n->ph;
		if (e <= y1 && e >= y0) n->y += n->ph;
		else { struct place r = { x0, y0, x1, y1 }; roll(n, &r, 0, -n->ph); }
		return;
	}
}

/* ---------------------------------------------------------------- a command: its bytes, its end */
static void reset(struct nap *n, int a, int b)
{
	if (a & 1) { n->sv = 1; n->mv = 3; n->d3 = 0; n->pw = n->ph = 0; }
	if (a & 6) {
		int m = a >> 1 & 3;
		colours(n);
		if (m == 1) { n->mode = 0; n->fg = 7; }
		else if (m == 3 || !n->mode) { n->mode = 1; n->fg = 7; }
		else n->mode = 1;
	}
	switch (a >> 3 & 7) {
	case 1: case 7: clear(n, 0); break;
	case 2: case 5: case 6: clear(n, n->fg); break;
	}
	if (b & 1) {
		n->rot = n->path = n->ics = n->irs = n->move = n->look = n->rev = n->under = n->wrap = n->scroll = n->cursor = 0;
		n->cw = NAP_ONE / 40;
		n->ch = NAP_ONE / 128 * 5;
		n->fx = n->fy = 0;
		n->fw = n->fh = NAP_ONE;
		home(n);
	}
	if (b & 2) blink_stop(n, -1);
	if (b & 8) { n->tpat = n->ltex = n->high = n->pat = 0; n->mw = NAP_ONE / 40; n->mh = NAP_ONE / 128 * 5; }
	if (b & 16) for (int i = 0; i < 96; i++) drop(n, &n->macro[i]);
	if (b & 32) for (int i = 0; i < 96; i++) drop(n, &n->drcs[i]);
}
static void blink_bytes(struct nap *n, int k)                   /* k: how many are there */
{
	if (k >= n->sv + 2) blink(n, (n->fg + n->step++) & 15, n->arg[0] >> 2, n->arg[n->sv], n->arg[n->sv + 1], k > n->sv + 2 ? n->arg[n->sv + 2] : 0);
}
static void finish(struct nap *n)                               /* the command ends */
{
	uint8_t *b = n->arg;
	int op = n->op, k = n->na;
	int32_t x, y;
	if (op < 0) return;
	switch (op) {
	case RESET: reset(n, k > 0 ? b[0] : 0, k > 1 ? b[1] : 0); break;
	case DOMAIN:
		if (!k) break;
		n->sv = (uint8_t)((b[0] & 3) + 1);
		n->mv = (uint8_t)((b[0] >> 2 & 7) + 1);
		n->d3 = b[0] >> 5 & 1;
		if (k > 1) operand(n, b + 1, n->mv, &n->pw, &n->ph);
		break;
	case TEXT:
		if (k) { n->rot = b[0] & 3; n->path = b[0] >> 2 & 3; n->ics = b[0] >> 4 & 3; }
		if (k > 1) { n->irs = b[1] & 3; n->move = b[1] >> 2 & 3; n->look = b[1] >> 4 & 3; }
		if (k > 2) operand(n, b + 2, n->mv, &n->cw, &n->ch);
		break;
	case TEXTURE:
		if (k) { n->ltex = b[0] & 3; n->high = b[0] >> 2 & 1; n->pat = b[0] >> 3 & 7; }
		if (k > 1) operand(n, b + 1, n->mv, &n->mw, &n->mh);
		n->tpat = 0;
		break;
	case SELCOL:
		if (!k) { n->mode = 0; break; }
		n->mode = k > n->sv ? 2 : 1;
		if (n->mode == 1 || b[0] >> 2 != b[n->sv] >> 2) n->fg = b[0] >> 2;
		n->used |= (uint16_t)(1u << (b[0] >> 2));
		if (n->mode == 2) { n->bg = b[n->sv] >> 2; n->used |= (uint16_t)(1u << n->bg); }
		break;
	case WAIT:
		if (n->bits) { n->waiting = 1; n->until = n->now + n->bits * 100u; }
		break;
	case BLINK:
		if (!k && !n->step) blink_stop(n, n->fg);
		else if (k) blink_bytes(n, k);
		break;
	case FIELD:
		n->fx = n->fy = 0;
		n->fw = n->fh = NAP_ONE;
		if (k) {
			operand(n, b, n->mv, &n->fx, &n->fy);
			if (k > n->mv) operand(n, b + n->mv, n->mv, &n->fw, &n->fh);
			else { n->fw = n->fx; n->fh = n->fy; n->fx = n->x; n->fy = n->y; }
		}
		n->x = n->fx;
		n->y = n->fy;
		point_moved(n);
		break;
	case SETCOL: if (k) { uint16_t c = colour_of(b, k); if (n->mode) { colour(n, (n->fg + n->step) & 15, c); n->used |= (uint16_t)(1u << ((n->fg + n->step) & 15)); } else n->fg = (uint8_t)find(n, c); } break;
	case INCPT: n->x = n->fx; n->y = n->fy; point_moved(n); break;
	case INCLN: point_moved(n); break;
	default:
		if (k && op != INCPOLY) { operand(n, b, n->mv, &x, &y); pair(n, x, y); }
		if (op == INCPOLY || (op >= POLY && op <= SPOLYF)) {
			int32_t ex = n->x, ey = n->y;
			if (!n->np) break;
			for (int i = 0; i < n->np; i++) put(n, i, n->pt[i][0], n->pt[i][1]);
			if (op == SPOLY || op == SPOLYF) { ex = n->pt[0][0]; ey = n->pt[0][1]; }
			figure(n, n->np, op == INCPOLY || op == POLYF || op == SPOLYF, 1);
			n->x = ex;
			n->y = ey;
		} else if (op >= ARC && op <= SARCF && n->np) {
			int32_t ex = n->pt[n->np > 2 ? n->np - 1 : 0][0], ey = n->pt[n->np > 2 ? n->np - 1 : 0][1];
			arc(n, op & 1);
			n->x = ex;
			n->y = ey;
		}
		point_moved(n);
	}
	n->op = -1;
	n->na = 0;
}
static void data(struct nap *n, int v)                          /* six bits for the command */
{
	int op = n->op, full;
	int32_t x, y;
	if (op < 0) return;
	switch (op) {
	case RESET: case DOMAIN: case TEXT: case TEXTURE: case SELCOL: case FIELD:
		if (n->na < (int)sizeof n->arg) n->arg[n->na++] = (uint8_t)v;
		return;
	case WAIT: if (n->step++) n->bits += (uint32_t)v; if (n->bits > 6000) n->bits = 6000; return;
	case INCPT: if (!n->step) { n->step = 1; n->arg[0] = (uint8_t)v; } else picture_byte(n, v); return;
	case INCLN: case INCPOLY: if (n->step) { nibble(n, v >> 4); nibble(n, v >> 2 & 3); nibble(n, v & 3); return; } break;
	}
	n->arg[n->na++] = (uint8_t)v;
	full = op == BLINK ? n->sv + 3 : n->mv;
	if (n->na < full) return;
	if (op == BLINK) blink_bytes(n, full);
	else if (op == SETCOL) {
		uint16_t c = colour_of(n->arg, full);
		int i = (n->fg + n->step++) & 15;
		if (n->mode) { colour(n, i, c); n->used |= (uint16_t)(1u << i); } else n->fg = (uint8_t)find(n, c);
	} else {
		operand(n, n->arg, full, &x, &y);
		if (op == INCLN || op == INCPOLY) { n->ox = x; n->oy = y; n->step = 1; n->pen = 1; } else pair(n, x, y);
	}
	memset(n->arg, 0, sizeof n->arg);
	n->na = 0;
}

/* ---------------------------------------------------------------- controls */
static void again(struct nap *n)                                /* a letter of a REPEAT */
{
	int32_t x = n->tx, y = n->ty;
	n->rep--;
	letter(n, n->last, n->lastset);
	if (!n->eol) return;
	struct place r = room(n);
	n->lw = n->ics == 3 ? ab(n->cw) : 0;
	if (n->autonl || (n->tx == x && n->ty == y) || !fits(n, &r)) n->rep = 0;
	n->lw = 0;
}
static void c1(struct nap *n, int c)                            /* c: 0 .. 31 */
{
	static const uint8_t SIZE[6][4] = { { 80, 5 }, { 32, 6 }, { 40, 5 }, { 40, 10 }, { 0, 0 }, { 20, 10 } };
	finish(n);
	word_out(n);
	if (c <= 5) {
		int next = c == 3 && n->def == 4 ? (n->name + 1) % 96 : -1;
		def_end(n);
		if (next >= 0) def_begin(n, 4, next);
		else if (c < 5) { n->pend = P_NAME; n->pend1 = (uint8_t)(c + 1); }
		return;
	}
	switch (c) {
	case 6: n->pend = P_REPEAT; break;
	case 7: if (n->last) { n->rep = 200; n->eol = 1; } break;
	case 8: case 9: n->rev = c == 8; break;
	case 10: case 11: case 12: case 13: case 15: n->cw = NAP_ONE / SIZE[c - 10][0]; n->ch = NAP_ONE / 128 * SIZE[c - 10][1]; break;
	case 14: blink(n, n->fg, n->mode == 2 ? n->bg : 0, 5, 5, 0); break;
	case 21: case 22: n->wrap = c == 21; break;
	case 23: case 24: n->scroll = c == 23; break;
	case 25: case 26: n->under = c == 25; break;
	case 27: n->cursor = 2; break;
	case 28: n->cursor = 1; break;
	case 29: n->cursor = 0; break;
	case 30: blink_stop(n, n->fg); break;
	}
}
static void sets(struct nap *n) { n->g[0] = PRIM; n->g[1] = PDI; n->g[2] = SUPP; n->g[3] = MOSAIC; n->gl = 0; n->gr = 1; n->ss = 0; }
static void escape(struct nap *n, int c)                        /* the last byte of a sequence */
{
	int i = n->inter;
	n->esc = 0;
	if (!i) {
		if (c >= 0x40 && c < 0x60) { c1(n, c - 0x40); return; }
		if (c == 0x6E || c == 0x6F) n->gl = (uint8_t)(c - 0x6C);
		else if (c == 0x7E || c == 0x6B) n->gr = 1;
		else if (c == 0x7D || c == 0x6C) n->gr = 2;
		else if (c == 0x7C || c == 0x6D) n->gr = 3;
		return;
	}
	finish(n);
	if (i == '%' && c == '@') { word_out(n); n->leave = 1; return; }
	if (i == '$' || n->inter2 == '$') { n->g[i == '$' ? 0 : (i - 0x28) & 3] = NONE; return; }       /* two bytes a character (Japanese): not drawn */
	if (i < 0x28 || i == 0x2C || n->inter2) return;                 /* other sets: not of the standard */
	n->g[(i - 0x28) & 3] = c == 0x42 ? PRIM : c == 0x7C ? SUPP : c == 0x57 ? PDI : c == 0x7D ? MOSAIC : c == 0x7A ? MACRO : c == 0x7B ? DRCS : NONE;
}
static void c0(struct nap *n, int c)
{
	if (c < 7 || (c >= 16 && c < 24)) return;                       /* no effect, not even an end */
	if (c == 27) { n->esc = 1; n->inter = n->inter2 = 0; return; }
	finish(n);
	if (c != 14 && c != 15 && c != 25 && c != 29) word_out(n);
	switch (c) {
	case 7: n->bell = 1; break;
	case 8: case 9: {
		struct place r = room(n);
		if (c == 9) { step(n, advance(n, 0)); break; }
		along(n, -advance(n, 0));
		struct place f = field_of(n);
		if (f.x0 < r.x0 || f.x1 > r.x1 || f.y0 < r.y0 || f.y1 > r.y1) along(n, advance(n, 0));  /* no further back */
		cursor_moved(n);
		break;
	}
	case 10: if (!n->autonl) feed_line(n, 0); break;
	case 11: feed_line(n, 1); break;
	case 12: clear(n, n->mode == 2 ? n->bg : 0); home(n); break;
	case 13: if (!n->autonl) to_start(n); break;
	case 14: n->gl = 1; break;
	case 15: n->gl = 0; break;
	case 24: n->deep = 0; n->rep = 0; break;
	case 25: n->ss = 2; break;
	case 28: n->pend = P_APS; n->more = 0; break;
	case 29: n->ss = 3; break;
	case 30: home(n); break;
	case 31:
		sets(n);
		reset(n, 1, 9);
		n->mode = 0;
		n->fg = 7;
		n->pend = P_NSR;
		n->more = 0;
		break;
	}
	if (c != 10 && c != 13) n->autonl = 0;
}
static void pending(struct nap *n, int c)
{
	int k = n->pend;
	n->pend = 0;
	switch (k) {
	case P_NAME:
		if (n->pend1 == 5) { if (c >= 0x41 && c <= 0x44) def_begin(n, 5, c - 0x41); }
		else if (c >= 32) def_begin(n, n->pend1, c - 32);
		break;
	case P_REPEAT: if (c >= 64 && n->last) { n->rep = c & 63; n->eol = 0; } break;
	default:
		if (!n->more) { n->more = (uint8_t)c; n->pend = (uint8_t)k; break; }
		if (k == P_APS) { n->ty = (n->more - 32) * ab(n->ch); n->tx = (c - 32) * ab(n->cw); cursor_moved(n); }
		else if (n->more >= 64 && c >= 64) { n->ty = TOP - (n->more - 63) * (NAP_ONE / 128 * 5); n->tx = (c - 64) * (NAP_ONE / 40); cursor_moved(n); }
		n->autonl = 0;
	}
}
static void play(struct nap *n, int c)
{
	const struct nap_def *m = &n->macro[c];
	if (!m->n || m->w == 3 || n->deep == NAP_DEEP) return;          /* DEFT: a text for the service: nobody has asked us to send it */
	n->play[n->deep].at = m->at;
	n->play[n->deep++].end = (uint16_t)(m->at + m->n);
}
static void byte(struct nap *n, int c)
{
	n->work0 = n->work;
	if (n->def && n->def <= 3 && !n->pend) {        /* a macro is written down */
		int end = c >= 0x80 && c <= 0x85 ? c - 0x80 : -1;
		if (n->esc == 9) {
			n->esc = 0;
			if (c >= 0x40 && c <= 0x45) end = c - 0x40;
			else { store(n, 27); if (n->def == 2) byte(n, 27 | 0x100); }
		} else if (c == 27 && !(n->def == 2 && n->esc)) { n->esc = 9; return; }
		if (end >= 0) { c1(n, end); return; }
		if (!(c & 0x100)) store(n, c & 255);
		if (n->def != 2) return;
	}
	c &= 255;
	if (!c) return;
	if (n->pend && (c & 0x60)) { pending(n, c & 127); return; }
	n->pend = 0;
	if (n->esc) {
		if (c >= 0x20 && c < 0x30) { n->inter2 = n->inter; n->inter = (uint8_t)c; return; }
		if (c >= 0x30 && c < 0x7F) { escape(n, c); return; }
		n->esc = 0;
	}
	if (c < 32) { n->ss = 0; c0(n, c); return; }
	if (c >= 128 && c < 160) { n->ss = 0; c1(n, c - 128); return; }
	int set = n->g[n->ss ? n->ss : c & 128 ? n->gr : n->gl];
	n->ss = 0;
	c &= 127;
	if (set == PDI) {
		if (c >= 64) { data(n, c & 63); return; }
		finish(n);
		word_out(n);
		n->op = c - 32;
		n->na = n->step = n->np = n->nbits = 0;
		n->nib = 0;
		n->bits = 0;
		memset(n->arg, 0, sizeof n->arg);
		return;
	}
	if (set == MACRO) { play(n, c - 32); return; }  /* it may go on with the command's bytes */
	finish(n);
	if (set != NONE) character(n, c, set);
}

/* ---------------------------------------------------------------- the caller's */
void nap_init(struct nap *n, uint8_t *pic)
{
	uint32_t now = n->now;
	memset(n, 0, sizeof *n);
	n->now = now;
	n->pic = pic;
	n->op = -1;
	screen(n);
	nap_seen(n);
	sets(n);
	reset(n, 1 | 1 << 1 | 7 << 3, 63);
	n->newpal = 0xFFFF;
	n->work = 0;
}
uint32_t nap_feed(struct nap *n, const uint8_t *b, uint32_t len)
{
	uint32_t k = 0;
	n->work = 0;
	while (!n->waiting && !n->leave && n->work < WORK) {
		if (n->rep) again(n);
		else if (n->deep) {
			int d = n->deep - 1;
			if (n->play[d].at >= n->play[d].end) { n->deep--; continue; }
			if (++n->steps > STEPS) { n->deep = 0; continue; }
			n->work += 4;
			byte(n, n->pool[n->play[d].at++]);
		} else if (k < len) { n->steps = 0; n->work += 4; byte(n, b[k++]); }
		else break;
	}
	return k;
}
int nap_busy(const struct nap *n) { return n->waiting || n->deep || n->rep; }
void nap_end(struct nap *n) { finish(n); word_out(n); def_end(n); }
void nap_skip(struct nap *n) { n->waiting = 0; }
int nap_cursor(const struct nap *n, int *x, int *y, int *w, int *h)
{
	struct nap *m = (struct nap *)n;
	m->lw = ab(n->cw);              /* proportional too: a whole field */
	struct place f = field_of(n);
	m->lw = 0;
	*x = px(n, f.x0);
	*y = row_of(n, f.y1) + 1;
	*w = px(n, f.x1) - *x;
	*h = row_of(n, f.y0) - *y + 1;
	return n->cursor && !n->def && *x >= 0 && *y >= 0 && *x + *w <= W && *y + *h <= H;
}
