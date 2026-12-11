/* Malvina OS: the Paint's core (Б1.4), paintcore.h. Every tool gives spans of rows to a sink: the canvas' writes them
 * (clipped), the program's preview draws them on the screen, so a shape dragged looks as it will be. */
#include <stdlib.h>
#include "paintcore.h"

#define LIM 8191                        /* a shape's coordinates and sides kept within: the products stay 32-bit */

static int32_t clampc(int32_t v) { return v < -LIM ? -LIM : v > LIM ? LIM : v; }
static void swap(int32_t *a, int32_t *b) { int32_t t = *a; *a = *b; *b = t; }

void pc_rect_add(struct pc_rect *r, int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
	if (x0 > x1 || y0 > y1) return;
	if (r->x0 > r->x1) { r->x0 = x0; r->y0 = y0; r->x1 = x1; r->y1 = y1; return; }
	if (x0 < r->x0) r->x0 = x0;
	if (y0 < r->y0) r->y0 = y0;
	if (x1 > r->x1) r->x1 = x1;
	if (y1 > r->y1) r->y1 = y1;
}
void pc_dirty_clear(struct pc_canvas *cv) { cv->dirty.x0 = cv->dirty.y0 = 0; cv->dirty.x1 = cv->dirty.y1 = -1; }

static void canvas_span(struct pc_sink *s, int32_t y, int32_t x0, int32_t x1, uint16_t c)
{
	struct pc_canvas *cv = s->arg;
	if (y < 0 || y >= cv->h) return;
	if (x0 < 0) x0 = 0;
	if (x1 > cv->w - 1) x1 = cv->w - 1;
	if (x0 > x1) return;
	uint16_t *p = cv->p + y * cv->w + x0, *e = p + (x1 - x0) + 1;
	while (p < e) *p++ = c;
	pc_rect_add(&cv->dirty, x0, y, x1, y);
}
void pc_canvas_init(struct pc_canvas *cv, uint16_t *p, int32_t w, int32_t h)
{
	cv->p = p; cv->w = w; cv->h = h;
	cv->sink.span = canvas_span; cv->sink.arg = cv;
	pc_dirty_clear(cv);
}
uint16_t pc_get(const struct pc_canvas *cv, int32_t x, int32_t y)
{
	return x < 0 || y < 0 || x >= cv->w || y >= cv->h ? 0 : cv->p[y * cv->w + x];
}

/* ---------------------------------------------------------------- lines */
static void runs_x(struct pc_sink *s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)   /* |dx| >= |dy| */
{
	if (x0 > x1) { swap(&x0, &x1); swap(&y0, &y1); }
	int32_t dx = x1 - x0, dy = y1 > y0 ? y1 - y0 : y0 - y1, sy = y1 >= y0 ? 1 : -1;
	int32_t err = dx >> 1, y = y0, start = x0;
	for (int32_t x = x0; x <= x1; x++) {
		err -= dy;
		if (err < 0) { s->span(s, y, start, x, c); y += sy; err += dx; start = x + 1; }
	}
	if (start <= x1) s->span(s, y, start, x1, c);
}
void pc_line(struct pc_sink *s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t t, uint16_t c)
{
	x0 = clampc(x0); y0 = clampc(y0); x1 = clampc(x1); y1 = clampc(y1);
	if (t < 1) t = 1;
	int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1, a = (t - 1) >> 1, b = t >> 1;
	if (dx >= dy) {                         /* t lines, one under another */
		for (int32_t k = -a; k <= b; k++) runs_x(s, x0, y0 + k, x1, y1 + k, c);
		return;
	}
	if (y0 > y1) { swap(&x0, &x1); swap(&y0, &y1); }
	int32_t sx = x1 >= x0 ? 1 : -1, err = dy >> 1, x = x0;
	for (int32_t y = y0; y <= y1; y++) {    /* a span t wide on every row */
		s->span(s, y, x - a, x + b, c);
		err -= dx;
		if (err < 0) { x += sx; err += dy; }
	}
}
void pc_polyline(struct pc_sink *s, const int32_t *xy, int n, int32_t t, uint16_t c)
{
	if (n == 1) pc_line(s, xy[0], xy[1], xy[0], xy[1], t, c);
	for (int k = 0; k + 1 < n; k++) pc_line(s, xy[2 * k], xy[2 * k + 1], xy[2 * k + 2], xy[2 * k + 3], t, c);
}

/* ---------------------------------------------------------------- ellipses, discs */
static uint32_t isqrt(uint32_t v)
{
	uint32_t r = 0, b = 1u << 30;
	while (b > v) b >>= 2;
	while (b) {
		if (v >= r + b) { v -= r + b; r = (r >> 1) + b; }
		else r >>= 1;
		b >>= 2;
	}
	return r;
}
/* the ellipse inside W x H pixels: pixel x of row is in it when |2x + 1 - W| <= the result (W sqrt(1 - (Y/H)^2),
 * Y = 2 row + 1 - H): to 1/32768 */
int32_t pc_ellipse_half(int32_t W, int32_t H, int32_t row)
{
	if (W < 1 || H < 1 || W > LIM || H > LIM || row < 0 || row >= H) return -1;
	int32_t Y = 2 * row + 1 - H;
	if (Y < 0) Y = -Y;
	uint32_t t = ((uint32_t)Y << 15) / (uint32_t)H;
	uint32_t s = isqrt((1u << 30) - t * t);
	return (int32_t)(((uint32_t)W * s) >> 15);
}
static void row_ends(int32_t W, int32_t H, int32_t row, int32_t *l, int32_t *r)   /* l > r: none */
{
	int32_t X = pc_ellipse_half(W, H, row);
	if (X < 0) { *l = 1; *r = 0; return; }
	*l = (W - X) >> 1;                      /* ceil((W - 1 - X) / 2) */
	*r = (W - 1 + X) >> 1;
	if (*l > *r) { *l = (W - 1) >> 1; *r = W >> 1; }   /* the box touched: a row with no centre in it, its middle; */
	if (2 * row + 1 - H <= 1 && 2 * row + 1 - H >= -1) { *l = 0; *r = W - 1; }   /* the middle rows, all of it */
}
void pc_ellipse(struct pc_sink *s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int mode, int32_t t, uint16_t c, uint16_t f)
{
	if (x0 > x1) swap(&x0, &x1);
	if (y0 > y1) swap(&y0, &y1);
	int32_t W = x1 - x0 + 1, H = y1 - y0 + 1;
	if (W > LIM || H > LIM || x0 < -LIM || y0 < -LIM || x1 > LIM || y1 > LIM) return;
	if (t < 1) t = 1;
	int32_t iW = W - 2 * t, iH = H - 2 * t, inner = mode != PC_FILL && iW > 0 && iH > 0;
	int32_t pl, pr, cl, cr, nl, nr;
	row_ends(W, H, 0, &cl, &cr);
	pl = 1; pr = 0;
	for (int32_t r = 0; r < H; r++) {
		row_ends(W, H, r + 1, &nl, &nr);
		int32_t y = y0 + r, li = 1, ri = 0;
		if (inner && r >= t && r < H - t) { row_ends(iW, iH, r - t, &li, &ri); li += t; ri += t; }
		if (cl <= cr) {
			if (li > ri) s->span(s, y, x0 + cl, x0 + cr, c);
			else {
				int32_t e = li - 1, b = ri + 1;     /* the outline joined to the rows above and below */
				if (pl <= pr) { if (pl - 1 > e) e = pl - 1; if (pr + 1 < b) b = pr + 1; }
				if (nl <= nr) { if (nl - 1 > e) e = nl - 1; if (nr + 1 < b) b = nr + 1; }
				if (e < cl) e = cl;
				if (b > cr) b = cr;
				if (mode == PC_BOTH) s->span(s, y, x0 + li, x0 + ri, f);
				if (e + 1 >= b) s->span(s, y, x0 + cl, x0 + cr, c);
				else { s->span(s, y, x0 + cl, x0 + e, c); s->span(s, y, x0 + b, x0 + cr, c); }
			}
		}
		pl = cl; pr = cr; cl = nl; cr = nr;
	}
}
static int32_t disc_d = -1, disc_l[32], disc_r[32];     /* the brush's rows, kept for its size */
void pc_disc(struct pc_sink *s, int32_t cx, int32_t cy, int32_t d, uint16_t c)
{
	if (d < 1) d = 1;
	if (d > 32) d = 32;
	if (d != disc_d) { for (int32_t r = 0; r < d; r++) row_ends(d, d, r, &disc_l[r], &disc_r[r]); disc_d = d; }
	int32_t x0 = cx - (d >> 1), y0 = cy - (d >> 1);
	for (int32_t r = 0; r < d; r++) if (disc_l[r] <= disc_r[r]) s->span(s, y0 + r, x0 + disc_l[r], x0 + disc_r[r], c);
}
void pc_brush(struct pc_sink *s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t d, uint16_t c)
{
	x0 = clampc(x0); y0 = clampc(y0); x1 = clampc(x1); y1 = clampc(y1);
	int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1;
	int32_t sx = x1 >= x0 ? 1 : -1, sy = y1 >= y0 ? 1 : -1, err = dx - dy, x = x0, y = y0;
	for (;;) {
		pc_disc(s, x, y, d, c);
		if (x == x1 && y == y1) break;
		int32_t e2 = 2 * err;
		if (e2 > -dy) { err -= dy; x += sx; }
		if (e2 < dx) { err += dx; y += sy; }
	}
}

/* ---------------------------------------------------------------- rectangles, polygons */
void pc_rectangle(struct pc_sink *s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int mode, int32_t t, uint16_t c, uint16_t f)
{
	if (x0 > x1) swap(&x0, &x1);
	if (y0 > y1) swap(&y0, &y1);
	x0 = clampc(x0); y0 = clampc(y0); x1 = clampc(x1); y1 = clampc(y1);
	if (t < 1) t = 1;
	int full = mode == PC_FILL || x1 - x0 + 1 <= 2 * t || y1 - y0 + 1 <= 2 * t;
	for (int32_t y = y0; y <= y1; y++) {
		if (full || y < y0 + t || y > y1 - t) s->span(s, y, x0, x1, c);
		else {
			s->span(s, y, x0, x0 + t - 1, c);
			if (mode == PC_BOTH) s->span(s, y, x0 + t, x1 - t, f);
			s->span(s, y, x1 - t + 1, x1, c);
		}
	}
}
static int32_t fdiv(int32_t a, int32_t b) { int32_t q = a / b; return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q; }
static void poly_fill(struct pc_sink *s, const int32_t *xy, int n, uint16_t c)   /* even-odd, at the pixels' centres */
{
	int32_t ymin = LIM, ymax = -LIM, xs[PC_POLY];
	for (int k = 0; k < n; k++) { if (xy[2 * k + 1] < ymin) ymin = xy[2 * k + 1]; if (xy[2 * k + 1] > ymax) ymax = xy[2 * k + 1]; }
	for (int32_t y = ymin; y <= ymax; y++) {
		int m = 0;
		for (int k = 0; k < n; k++) {
			int32_t xa = xy[2 * k], ya = xy[2 * k + 1], j = (k + 1) % n, xb = xy[2 * j], yb = xy[2 * j + 1];
			if (ya == yb || !((y >= ya && y < yb) || (y >= yb && y < ya))) continue;
			int32_t x16 = xa * 16 + fdiv((y - ya) * (xb - xa) * 16, yb - ya);   /* 1/16 of a pixel */
			int i = m++;
			while (i > 0 && xs[i - 1] > x16) { xs[i] = xs[i - 1]; i--; }
			xs[i] = x16;
		}
		for (int k = 0; k + 1 < m; k += 2) {
			int32_t a = fdiv(xs[k] + 15, 16), b = fdiv(xs[k + 1], 16);
			if (a <= b) s->span(s, y, a, b, c);
		}
	}
}
void pc_polygon(struct pc_sink *s, const int32_t *xy, int n, int mode, int32_t t, uint16_t c, uint16_t f)
{
	if (n < 1) return;
	if (n > PC_POLY) n = PC_POLY;
	int32_t p[2 * PC_POLY + 2];
	for (int k = 0; k < 2 * n; k++) p[k] = clampc(xy[k]);
	p[2 * n] = p[0]; p[2 * n + 1] = p[1];   /* closed */
	if (mode == PC_FILL) { poly_fill(s, p, n, c); pc_polyline(s, p, n + 1, 1, c); return; }
	if (mode == PC_BOTH) poly_fill(s, p, n, f);
	pc_polyline(s, p, n + 1, t, c);
}

/* ---------------------------------------------------------------- the spray, the fill */
static uint32_t rnd(uint32_t *seed) { *seed = *seed * 1103515245u + 12345u; return *seed >> 16; }   /* 0..65535 */
void pc_spray(struct pc_sink *s, int32_t cx, int32_t cy, int32_t r, int32_t n, uint32_t *seed, uint16_t c)
{
	if (r < 1) r = 1;
	int32_t side = 2 * r + 1;
	for (int32_t tries = 4 * n; n > 0 && tries > 0; tries--) {
		int32_t dx = (int32_t)((rnd(seed) * (uint32_t)side) >> 16) - r, dy = (int32_t)((rnd(seed) * (uint32_t)side) >> 16) - r;
		if (dx * dx + dy * dy > r * r) continue;
		s->span(s, cy + dy, cx + dx, cx + dx, c);
		n--;
	}
}
int pc_flood(struct pc_canvas *cv, int32_t x, int32_t y, uint16_t c)
{
	if (x < 0 || y < 0 || x >= cv->w || y >= cv->h) return 0;
	uint16_t old = cv->p[y * cv->w + x];
	if (old == c) return 0;
	uint32_t cap = 1024, n = 0, *st = malloc(cap * sizeof *st);
	if (!st) return -1;
	int r = 0;
	st[n++] = (uint32_t)y << 16 | (uint32_t)x;
	while (n) {
		uint32_t v = st[--n];
		int32_t sx = (int32_t)(v & 0xFFFF), sy = (int32_t)(v >> 16);
		uint16_t *row = cv->p + sy * cv->w;
		if (row[sx] != old) continue;
		int32_t l = sx, rr = sx;
		while (l > 0 && row[l - 1] == old) l--;
		while (rr < cv->w - 1 && row[rr + 1] == old) rr++;
		for (int32_t i = l; i <= rr; i++) row[i] = c;
		pc_rect_add(&cv->dirty, l, sy, rr, sy);
		for (int32_t ny = sy - 1; ny <= sy + 1; ny += 2) {
			if (ny < 0 || ny >= cv->h) continue;
			const uint16_t *q = cv->p + ny * cv->w;
			int in = 0;
			for (int32_t i = l; i <= rr; i++) {
				if (q[i] != old) { in = 0; continue; }
				if (in) continue;
				in = 1;
				if (n == cap) {
					uint32_t *g = realloc(st, 2 * cap * sizeof *st);
					if (!g) { r = -1; goto out; }
					st = g; cap *= 2;
				}
				st[n++] = (uint32_t)ny << 16 | (uint32_t)i;
			}
		}
	}
out:
	free(st);
	return r;
}

/* ---------------------------------------------------------------- the drag */
void pc_box(int32_t ax, int32_t ay, int32_t *bx, int32_t *by, int square)
{
	if (!square) return;
	int32_t dx = *bx - ax, dy = *by - ay, m = dx < 0 ? -dx : dx, my = dy < 0 ? -dy : dy;
	if (my > m) m = my;
	*bx = ax + (dx < 0 ? -m : m);
	*by = ay + (dy < 0 ? -m : m);
}
void pc_snap45(int32_t ax, int32_t ay, int32_t *bx, int32_t *by)
{
	int32_t dx = *bx - ax, dy = *by - ay, mx = dx < 0 ? -dx : dx, my = dy < 0 ? -dy : dy;
	if (my * 128 < mx * 53) *by = ay;       /* tan 22.5 = 0.414 */
	else if (mx * 128 < my * 53) *bx = ax;
	else { int32_t m = mx > my ? mx : my; *bx = ax + (dx < 0 ? -m : m); *by = ay + (dy < 0 ? -m : m); }
}

/* ---------------------------------------------------------------- BMP, colours, the view */
uint32_t pc_bmp_row_bytes(int32_t w) { return ((uint32_t)w * 3 + 3) & ~3u; }
static void le32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
void pc_bmp_header(uint8_t *h, int32_t w, int32_t hgt)
{
	uint32_t img = pc_bmp_row_bytes(w) * (uint32_t)hgt;
	for (int k = 0; k < 54; k++) h[k] = 0;
	h[0] = 'B'; h[1] = 'M';
	le32(h + 2, 54 + img);
	le32(h + 10, 54);
	le32(h + 14, 40);
	le32(h + 18, (uint32_t)w);
	le32(h + 22, (uint32_t)hgt);            /* > 0: bottom-up */
	h[26] = 1; h[28] = 24;
	le32(h + 34, img);
	le32(h + 38, 2835); le32(h + 42, 2835); /* 72 dpi */
}
uint32_t pc_bmp_row(const uint16_t *src, int32_t w, uint8_t *dst)
{
	uint32_t n = pc_bmp_row_bytes(w);
	uint8_t *o = dst;
	for (int32_t x = 0; x < w; x++) {
		uint32_t c = src[x], r = c >> 11, g = c >> 5 & 63, b = c & 31;
		*o++ = (uint8_t)(b << 3 | b >> 2); *o++ = (uint8_t)(g << 2 | g >> 4); *o++ = (uint8_t)(r << 3 | r >> 2);
	}
	while ((uint32_t)(o - dst) < n) *o++ = 0;
	return n;
}
uint16_t pc_dark(uint16_t c)
{
	uint32_t r = c >> 11, g = c >> 5 & 63, b = c & 31;
	return (uint16_t)((r * 7 >> 3) << 11 | (g * 7 >> 3) << 5 | (b * 7 >> 3));
}
uint16_t pc_565(uint32_t argb) { return (uint16_t)((argb >> 8 & 0xF800) | (argb >> 5 & 0x07E0) | (argb >> 3 & 0x001F)); }
uint32_t pc_argb(uint16_t c)
{
	uint32_t r = c >> 11, g = c >> 5 & 63, b = c & 31;
	return 0xFF000000u | (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
}
void pc_zoom_row(const uint16_t *src, int32_t n, int32_t z, int grid, int grid_row, uint16_t *out)
{
	if (z <= 1) { for (int32_t i = 0; i < n; i++) out[i] = grid_row ? pc_dark(src[i]) : src[i]; return; }
	int32_t z4 = z >= 4, k = 0;
	uint16_t *o = out, *e = out + (n & ~(z4 ? 3 : 1));
	while (o < e) {                         /* whole canvas pixels */
		uint16_t v = src[k++], d = grid_row ? pc_dark(v) : v, f = grid_row || grid ? pc_dark(v) : v;
		*o++ = f; *o++ = d;
		if (z4) { *o++ = d; *o++ = d; }
	}
	for (int32_t i = 0; o < out + n; i++) { uint16_t v = src[k]; *o++ = grid_row || (grid && !i) ? pc_dark(v) : v; }
}
void pc_resize(const struct pc_canvas *cv, uint16_t *dst, int32_t nw, int32_t nh, uint16_t bg)
{
	for (int32_t y = 0; y < nh; y++)
		for (int32_t x = 0; x < nw; x++)
			dst[y * nw + x] = x < cv->w && y < cv->h ? cv->p[y * cv->w + x] : bg;
}

/* ---------------------------------------------------------------- the cursors */
void pc_cursor_cross(uint16_t *px)
{
	for (int k = 0; k < 32 * 32; k++) px[k] = 0;
	for (int pass = 0; pass < 2; pass++)
		for (int a = 3; a <= 10; a++)
			for (int sgn = -1; sgn <= 1; sgn += 2)
				for (int w = -1; w <= 1; w++) {
					if (pass && w) continue;
					int x = 16 + sgn * a, y = 16 + w;
					uint16_t v = pass ? 0xF000 : 0xFFFF;
					px[y * 32 + x] = v;                     /* the horizontal arm */
					px[x * 32 + 16 + w] = v;                /* the vertical */
				}
	static const int8_t ends[4] = { 5, 14, 18, 27 };   /* the arms' white ends */
	for (int k = 0; k < 4; k++)
		for (int w = -1; w <= 1; w++) px[(16 + w) * 32 + ends[k]] = px[ends[k] * 32 + 16 + w] = 0xFFFF;
}
void pc_cursor_ring(uint16_t *px, int32_t d)
{
	if (d < 2) d = 2;
	if (d > 30) d = 30;
	int32_t c2 = 32 + (d & 1);              /* the disc's centre, doubled: as pc_disc puts it */
	int32_t bi = 10 * d - 12, bo = 10 * d + 12, wi = 10 * d - 32, wo = 10 * d + 32;
	if (bi < 0) bi = 0;
	if (wi < 0) wi = 0;
	for (int y = 0; y < 32; y++)
		for (int x = 0; x < 32; x++) {
			int32_t dx = 2 * x + 1 - c2, dy = 2 * y + 1 - c2, D = 100 * (dx * dx + dy * dy);
			px[y * 32 + x] = D >= bi * bi && D <= bo * bo ? 0xF000 : D >= wi * wi && D <= wo * wo ? 0xFFFF : 0;
		}
}
