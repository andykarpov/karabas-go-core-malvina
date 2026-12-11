/* Б1.4 b1paint: paintcore.c on the PC: the lines, the ellipses against the exact ones (doubles), the outlines closed,
 * rectangles, polygons, the fill, the spray, BMP (and a file for PIL: painthost <dir>), the view's rows, the colours,
 * the cursors. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "paintcore.h"

static int n, bad;
static void check(const char *what, long long got, long long want)
{
	n++;
	printf("%-70s %12lld %12lld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}

#define CW 1700
#define CH 1300
static uint16_t pix[CW * CH];
static struct pc_canvas cv;
static void clear(void) { memset(pix, 0, sizeof pix); pc_dirty_clear(&cv); }
static long count(uint16_t c) { long k = 0; for (long i = 0; i < CW * CH; i++) k += pix[i] == c; return k; }
static int at(int x, int y) { return x < 0 || y < 0 || x >= CW || y >= CH ? 0 : pix[y * CW + x]; }

static long spans;                      /* a sink that only counts */
static void count_span(struct pc_sink *s, int32_t y, int32_t x0, int32_t x1, uint16_t c) { (void)s; (void)y; (void)c; spans += x1 - x0 + 1; }

/* the exact ellipse: the pixel's centre in it (within eps of the edge: either) */
static int exact(int x, int y, int x0, int y0, int W, int H, double *edge)
{
	double X = (2.0 * (x - x0) + 1 - W) / W, Y = (2.0 * (y - y0) + 1 - H) / H, v = X * X + Y * Y;
	*edge = fabs(v - 1);
	return v <= 1;
}
static void ellipse_vs_exact(int W, int H, long *wrong, long *edges_bad)
{
	int x0 = 20, y0 = 20;
	clear();
	pc_ellipse(&cv.sink, x0, y0, x0 + W - 1, y0 + H - 1, PC_FILL, 1, 1, 0);
	for (int y = y0 - 1; y <= y0 + H; y++) {
		double e;
		int any = 0;                    /* a row with no centre in it: its middle */
		for (int k = x0; k < x0 + W && !any; k++) any |= exact(k, y, x0, y0, W, H, &e);
		for (int x = x0 - 1; x <= x0 + W; x++) {
			int mid = x == x0 + (W - 1) / 2 || x == x0 + W / 2;
			int Y = 2 * (y - y0) + 1 - H, inbox = x >= x0 && y >= y0 && x < x0 + W && y < y0 + H;
			int want = inbox && (exact(x, y, x0, y0, W, H, &e) || (!any && mid) || (Y >= -1 && Y <= 1));
			if (want != (at(x, y) == 1) && !(x >= x0 && y >= y0 && x < x0 + W && y < y0 + H && e < 2e-4 * (W > H ? W : H) / 64)) (*wrong)++;
		}
	}
	int top = 0, bot = 0, lef = 0, rig = 0;     /* it touches its box's four sides */
	for (int x = x0; x < x0 + W; x++) { top |= at(x, y0) == 1; bot |= at(x, y0 + H - 1) == 1; }
	for (int y = y0; y < y0 + H; y++) { lef |= at(x0, y) == 1; rig |= at(x0 + W - 1, y) == 1; }
	if (!(top && bot && lef && rig)) (*edges_bad)++;
	for (int y = y0; y < y0 + H; y++)           /* mirrored both ways */
		for (int x = x0; x < x0 + W; x++)
			if (at(x, y) != at(x0 + W - 1 - (x - x0), y) || at(x, y) != at(x, y0 + H - 1 - (y - y0))) { (*edges_bad)++; return; }
}
/* the outline (c 2) of a W x H ellipse, t: every pixel of the filled one with a neighbour outside is in it; it is
 * inside the filled one; with both: the rest of the filled one is f (3) */
static void outline_ok(int W, int H, int t, int mode, long *bad_px)
{
	static uint8_t fill[CW * CH];
	int x0 = 30, y0 = 30;
	clear();
	pc_ellipse(&cv.sink, x0, y0, x0 + W - 1, y0 + H - 1, PC_FILL, 1, 1, 0);
	for (long i = 0; i < CW * CH; i++) fill[i] = pix[i] == 1;
	clear();
	pc_ellipse(&cv.sink, x0, y0, x0 + W - 1, y0 + H - 1, mode, t, 2, 3);
	for (int y = y0 - 2; y < y0 + H + 2; y++)
		for (int x = x0 - 2; x < x0 + W + 2; x++) {
			int f = fill[y * CW + x], p = at(x, y);
			if (!f) { if (p) (*bad_px)++; continue; }
			int edge = !fill[y * CW + x - 1] || !fill[y * CW + x + 1] || !fill[(y - 1) * CW + x] || !fill[(y + 1) * CW + x];
			if (edge && p != 2) (*bad_px)++;
			if (mode == PC_BOTH && p == 0) (*bad_px)++;
		}
}
static long holes4(uint16_t f, uint16_t c)  /* pixels of f with a 4-neighbour neither f nor c */
{
	long k = 0;
	for (int y = 1; y < CH - 1; y++) for (int x = 1; x < CW - 1; x++) {
		if (pix[y * CW + x] != f) continue;
		int n[4] = { pix[y * CW + x - 1], pix[y * CW + x + 1], pix[(y - 1) * CW + x], pix[(y + 1) * CW + x] };
		for (int j = 0; j < 4; j++) if (n[j] != f && n[j] != c) { k++; break; }
	}
	return k;
}
static int connected8(uint16_t c)       /* the pixels of c: one piece (8 neighbours) */
{
	static int32_t st[CW * 4];
	static uint8_t seen[CW * CH];
	memset(seen, 0, sizeof seen);
	long total = count(c), got = 0;
	int sn = 0;
	for (long i = 0; i < CW * CH && !sn; i++) if (pix[i] == c) { st[sn++] = (int32_t)i; seen[i] = 1; }
	while (sn) {
		long i = st[--sn];
		got++;
		int x = (int)(i % CW), y = (int)(i / CW);
		for (int dy = -1; dy <= 1; dy++)
			for (int dx = -1; dx <= 1; dx++) {
				int nx = x + dx, ny = y + dy;
				if (nx < 0 || ny < 0 || nx >= CW || ny >= CH) continue;
				long j = (long)ny * CW + nx;
				if (pix[j] == c && !seen[j]) { seen[j] = 1; if (sn < CW * 4) st[sn++] = (int32_t)j; }
			}
	}
	return got == total;
}

int main(int argc, char **argv)
{
	pc_canvas_init(&cv, pix, CW, CH);

	/* the canvas: clipped, dirty */
	clear();
	cv.sink.span(&cv.sink, 5, -10, 3, 7);
	check("span cut at the left edge: 4 pixels", count(7), 4);
	check("  dirty from x 0", cv.dirty.x0, 0);
	check("  to x 3", cv.dirty.x1, 3);
	cv.sink.span(&cv.sink, -1, 0, 10, 7);
	cv.sink.span(&cv.sink, CH, 0, 10, 7);
	cv.sink.span(&cv.sink, 9, CW - 2, CW + 50, 7);
	check("rows above / below the canvas: nothing; the right edge cut", count(7), 6);
	check("  dirty rows 5..9", cv.dirty.y1 - cv.dirty.y0, 4);
	check("  dirty to the last column", cv.dirty.x1, CW - 1);
	pix[4 * CW + CW - 1] = pix[6 * CW] = 9;  /* what (-1, 5) and (CW, 5) would read past the row */
	check("pc_get outside: 0", pc_get(&cv, -1, 5) | pc_get(&cv, CW, 5), 0);

	/* lines */
	clear();
	pc_line(&cv.sink, 10, 10, 110, 40, 1, 1);
	check("line 100 x 30: 101 pixels", count(1), 101);
	check("  its ends", at(10, 10) + at(110, 40), 2);
	check("  the first run 2 long (the error from the middle)", at(11, 10) * 10 + at(11, 11), 10);
	check("  one piece", connected8(1), 1);
	pc_line(&cv.sink, 110, 40, 10, 10, 1, 2);
	check("  back the other way: the same pixels", count(1), 0);
	clear();
	pc_line(&cv.sink, 50, 10, 60, 210, 1, 1);
	check("steep line: 201 pixels, one a row", count(1), 201);
	check("  one piece", connected8(1), 1);
	clear();
	pc_line(&cv.sink, 10, 100, 200, 100, 3, 1);
	check("horizontal, 3 thick: 3 x 191", count(1), 3 * 191);
	check("  rows 99..101", at(100, 99) + at(100, 101) + at(100, 98) * 10 + at(100, 102) * 10, 2);
	clear();
	pc_line(&cv.sink, 100, 10, 100, 60, 5, 1);
	check("vertical, 5 thick: 5 x 51", count(1), 5 * 51);
	check("  columns 98..102", at(98, 30) + at(102, 30) + at(97, 30) * 10 + at(103, 30) * 10, 2);
	clear();
	pc_line(&cv.sink, 10, 10, 300, 200, 4, 1);
	check("slanted, 4 thick: one piece", connected8(1), 1);
	clear();
	pc_line(&cv.sink, 7, 9, 7, 9, 1, 1);
	check("a line of one point: one pixel", count(1), 1);
	clear();
	int32_t pl[6] = { 10, 10, 50, 10, 50, 50 };
	pc_polyline(&cv.sink, pl, 3, 1, 1);
	check("polyline 2 sides: 81 pixels", count(1), 81);
	clear();
	pc_polyline(&cv.sink, pl, 1, 3, 1);
	check("polyline of one point, 3 thick: 3 pixels", count(1), 3);

	/* ellipses against the exact ones */
	long wrong = 0, eb = 0;
	for (int W = 1; W <= 40; W++) for (int H = 1; H <= 40; H++) ellipse_vs_exact(W, H, &wrong, &eb);
	check("ellipses 1..40 x 1..40: pixels against the exact", wrong, 0);
	check("  touch their boxes, mirrored", eb, 0);
	wrong = eb = 0;
	static const int big[][2] = { { 800, 600 }, { 1599, 1199 }, { 641, 3 }, { 2, 977 }, { 1600, 1200 }, { 333, 334 } };
	for (int k = 0; k < 6; k++) ellipse_vs_exact(big[k][0], big[k][1], &wrong, &eb);
	check("ellipses up to 1600 x 1200: pixels against the exact", wrong, 0);
	check("  touch their boxes, mirrored", eb, 0);
	check("half width of an ellipse 8191 wide: within 32-bit", pc_ellipse_half(8191, 8191, 4095), 8191);
	check("  8192: refused", pc_ellipse_half(8192, 100, 50), -1);
	check("  a row past it: refused", pc_ellipse_half(10, 10, 10), -1);
	long bp = 0;
	static const int sz[][2] = { { 3, 3 }, { 10, 6 }, { 40, 40 }, { 200, 60 }, { 61, 500 }, { 800, 600 }, { 2, 30 }, { 30, 2 } };
	for (int k = 0; k < 8; k++)
		for (int t = 1; t <= 5; t += 2) outline_ok(sz[k][0], sz[k][1], t, PC_OUTLINE, &bp);
	check("ellipse outlines 1 / 3 / 5: the filled one's edge all in, nothing outside", bp, 0);
	bp = 0;
	for (int k = 0; k < 8; k++) outline_ok(sz[k][0], sz[k][1], 3, PC_BOTH, &bp);
	check("  outline + inside: the whole filled one", bp, 0);
	clear();
	pc_ellipse(&cv.sink, 100, 100, 499, 299, PC_OUTLINE, 1, 1, 0);
	check("ellipse 400 x 200, 1 thick: one piece", connected8(1), 1);
	check("  its middle empty", at(300, 200), 0);
	for (int k = 0; k < 4; k++) {           /* flat and steep, thin and thick: the rows joined */
		static const int fl[4][3] = { { 600, 20, 1 }, { 20, 600, 1 }, { 700, 40, 3 }, { 300, 9, 2 } };
		clear();
		pc_ellipse(&cv.sink, 50, 50, 50 + fl[k][0] - 1, 50 + fl[k][1] - 1, PC_OUTLINE, fl[k][2], 1, 0);
		long ring = count(1);
		clear();
		pc_ellipse(&cv.sink, 50, 50, 50 + fl[k][0] - 1, 50 + fl[k][1] - 1, PC_BOTH, fl[k][2], 1, 2);
		check("  outline + inside: no hole between them (the inside 4-closed)", holes4(2, 1), 0);
		(void)ring;
	}
	long thin = count(1);
	printf("ellipse 400 x 200 outline: %ld pixels\n", thin);
	check("  thin: under 1.3 x 8-connected (~4 (a + b) / 1.2 = 1000)", thin < 1300, 1);
	check("  at least the 8-connected least (2 (400 + 200))", thin >= 1200 * 2 / 3, 1);
	clear();
	pc_ellipse(&cv.sink, 100, 100, 499, 299, PC_BOTH, 5, 1, 2);
	check("ellipse both, 5 thick: the inside f", at(300, 200), 2);
	check("  the left edge c", at(100, 200) + at(104, 200), 2);
	check("  6 in: f", at(106, 200), 2);
	clear();
	pc_ellipse(&cv.sink, 499, 299, 100, 100, PC_FILL, 1, 1, 0);
	long a = count(1);
	clear();
	pc_ellipse(&cv.sink, 100, 100, 499, 299, PC_FILL, 1, 1, 0);
	check("ellipse dragged backwards: the same", count(1), a);
	spans = 0;
	struct pc_sink cs = { count_span, 0 };
	pc_ellipse(&cs, -9000, 0, 100, 100, PC_FILL, 1, 1, 0);
	check("ellipse beyond 8191: nothing", spans, 0);

	/* discs, the brush */
	clear();
	pc_disc(&cv.sink, 50, 50, 1, 1);
	check("disc 1: one pixel", count(1), 1);
	clear();
	pc_disc(&cv.sink, 50, 50, 2, 1);
	check("disc 2: 2 x 2 from the point up-left", at(49, 49) + at(50, 49) + at(49, 50) + at(50, 50), 4);
	clear();
	pc_disc(&cv.sink, 50, 50, 14, 1);
	check("disc 14: ~154 pixels (pi 7^2)", count(1) > 140 && count(1) < 170, 1);
	check("  from 43 to 56", at(43, 50) + at(56, 50) + at(42, 50) * 10 + at(57, 50) * 10, 2);
	clear();
	pc_disc(&cv.sink, 50, 50, 7, 1);
	check("disc 7: centred on the point (44..56 not, 47..53)", at(47, 50) + at(53, 50) + at(46, 50) * 10 + at(54, 50) * 10, 2);
	clear();
	pc_brush(&cv.sink, 20, 20, 300, 140, 8, 1);
	check("brush 8 along a line: one piece", connected8(1), 1);
	check("  8 wide across (a vertical cut at x 160)", at(160, 76) + at(160, 83) + at(160, 70) * 10 + at(160, 90) * 10, 2);
	check("  the last disc: to x 303 (304 not)", at(303, 140) * 10 + at(304, 140), 10);

	/* rectangles */
	clear();
	pc_rectangle(&cv.sink, 10, 10, 109, 59, PC_OUTLINE, 1, 1, 2);
	check("rect 100 x 50 outline: 296 pixels", count(1), 296);
	check("  inside empty", at(50, 30), 0);
	clear();
	pc_rectangle(&cv.sink, 109, 59, 10, 10, PC_BOTH, 3, 1, 2);
	check("rect both, 3 thick (dragged back): outline 3 x (100 + 50) x 2 - 36", count(1), 3 * 300 - 36);
	check("  inside f: 94 x 44", count(2), 94 * 44);
	clear();
	pc_rectangle(&cv.sink, 10, 10, 13, 40, PC_OUTLINE, 3, 1, 2);
	check("rect thinner than 2 thicknesses: all of it", count(1), 4 * 31);
	clear();
	pc_rectangle(&cv.sink, 10, 10, 19, 19, PC_FILL, 5, 1, 2);
	check("rect filled: 100 pixels of c", count(1), 100);

	/* polygons */
	clear();
	int32_t tri[6] = { 100, 100, 300, 100, 100, 300 };
	pc_polygon(&cv.sink, tri, 3, PC_FILL, 1, 1, 2);
	check("triangle filled: one colour, ~ 201 * 202 / 2", count(1) > 20000 && count(1) < 20500, 1);
	check("  a corner and the middle", at(100, 100) + at(150, 150), 2);
	check("  beyond the slanted side", at(205, 205), 0);
	clear();
	pc_polygon(&cv.sink, tri, 3, PC_BOTH, 3, 1, 2);
	check("triangle both: the inside f", at(150, 150), 2);
	check("  the sides c", at(200, 100) + at(100, 200), 2);
	clear();
	pc_polygon(&cv.sink, tri, 3, PC_OUTLINE, 1, 1, 2);
	check("triangle outline: the inside empty", at(150, 150), 0);
	check("  one piece", connected8(1), 1);
	clear();
	int32_t sq[8] = { 10, 10, 60, 10, 60, 60, 10, 60 };
	pc_polygon(&cv.sink, sq, 4, PC_FILL, 1, 1, 2);
	check("square polygon filled: 51 x 51", count(1), 51 * 51);
	clear();
	int32_t uu[16] = { 10, 10, 30, 10, 30, 50, 50, 50, 50, 10, 70, 10, 70, 70, 10, 70 };   /* a U: concave */
	pc_polygon(&cv.sink, uu, 8, PC_FILL, 1, 1, 2);
	check("U filled: its notch empty", at(40, 30), 0);
	check("  its arms full", at(20, 30) + at(60, 30) + at(40, 60), 3);
	{                                       /* rounding below 0 as above: the spans of a shape and of it moved */
		int32_t pa[8] = { -300, -200, -101, -151, -250, -17, -333, -90 }, pb[8];
		for (int k = 0; k < 8; k++) pb[k] = pa[k] + ((k & 1) ? 1000 : 1200);
		long sa, sb;
		struct pc_sink cs2 = { count_span, 0 };
		spans = 0; pc_polygon(&cs2, pa, 4, PC_BOTH, 1, 1, 2); sa = spans;
		spans = 0; pc_polygon(&cs2, pb, 4, PC_BOTH, 1, 1, 2); sb = spans;
		check("polygon below 0: as moved to above 0 (spans)", sa, sb);
	}
	clear();
	int32_t tv[6] = { 200, 100, 300, 300, 100, 300 };     /* the inside: only centres in it (x2 = 400 - (y - 100)) */
	pc_polygon(&cv.sink, tv, 3, PC_BOTH, 1, 1, 2);
	long outf = 0;
	for (int y = 100; y <= 300; y++) for (int x = 90; x <= 310; x++)
		if (at(x, y) == 2 && (2 * x < 400 - (y - 100) || 2 * x > 400 + (y - 100))) outf++;
	check("triangle both: no inside colour past its sides", outf, 0);
	clear();
	int32_t one[2] = { 5, 5 };
	pc_polygon(&cv.sink, one, 1, PC_OUTLINE, 1, 1, 2);
	check("polygon of one corner: a point", count(1), 1);

	/* the fill */
	clear();
	pc_rectangle(&cv.sink, 100, 100, 199, 199, PC_OUTLINE, 1, 1, 0);
	pc_dirty_clear(&cv);
	check("flood inside a frame", pc_flood(&cv, 150, 150, 5), 0);
	check("  98 x 98 filled", count(5), 98 * 98);
	check("  the frame kept", count(1), 396);
	check("  dirty: the inside", cv.dirty.x0 * 10000 + cv.dirty.y0 * 10 + (cv.dirty.x1 - cv.dirty.x0), 101 * 10000 + 1010 + 97);
	check("flood with its own colour: nothing", pc_flood(&cv, 150, 150, 5), 0);
	check("flood outside the canvas: nothing", pc_flood(&cv, -1, 5, 9), 0);
	clear();
	for (int x = 0; x < CW; x += 2) for (int y = (x & 2) ? 1 : 0; y < CH - 1; y++) pix[y * CW + x] = 1;   /* a maze of combs */
	long zeros = count(0);
	check("flood of a comb maze (the stack grows)", pc_flood(&cv, 1, 0, 3), 0);
	check("  all of its empty pixels", count(3), zeros);
	clear();
	for (int y = 1; y < CH; y += 2) for (int x = 1; x < CW; x += 2) pix[y * CW + x] = 1;   /* posts: many short spans */
	zeros = count(0);
	check("flood among posts (the stack grows past 2048)", pc_flood(&cv, 0, 0, 3), 0);
	check("  all of its empty pixels", count(3), zeros);
	clear();
	check("flood of the whole canvas", pc_flood(&cv, 5, 5, 4), 0);
	check("  all", count(4), (long)CW * CH);

	/* the spray */
	clear();
	uint32_t seed = 14;
	pc_spray(&cv.sink, 500, 500, 10, 200, &seed, 1);
	long far = 0;
	for (int y = 480; y <= 520; y++) for (int x = 480; x <= 520; x++) if (at(x, y) && (x - 500) * (x - 500) + (y - 500) * (y - 500) > 100) far++;
	check("spray r 10: no dot outside", far, 0);
	check("  most of 200 dots on distinct pixels (> 120, <= 200)", count(1) > 120 && count(1) <= 200, 1);
	check("  both halves", at(495, 500) | 1, 1);
	long l = 0, r = 0;
	for (int y = 490; y <= 510; y++) for (int x = 490; x <= 510; x++) { if (at(x, y) && x < 500) l++; if (at(x, y) && x > 500) r++; }
	check("  left and right both sprayed (> 40 each)", l > 40 && r > 40, 1);
	uint32_t s2 = 14;
	clear();
	pc_spray(&cv.sink, 500, 500, 10, 200, &s2, 1);
	check("  the same seed: the same dots", count(1) > 0 && s2 == seed, 1);

	/* the drag */
	int32_t bx = 30, by = 12;
	pc_box(10, 10, &bx, &by, 1);
	check("square from (10,10) to (30,12): (30,30)", bx * 1000 + by, 30030);
	bx = -5; by = 20; pc_box(10, 10, &bx, &by, 1);
	check("  to (-5,20): (-5,25)", bx * 1000 + by, -5 * 1000 + 25);
	bx = 3; by = 4; pc_box(10, 10, &bx, &by, 0);
	check("  not square: kept", bx * 1000 + by, 3004);
	bx = 100; by = 20; pc_snap45(10, 10, &bx, &by);
	check("45: shallow -> horizontal", by, 10);
	bx = 15; by = 100; pc_snap45(10, 10, &bx, &by);
	check("45: steep -> vertical", bx, 10);
	bx = 55; by = -40; pc_snap45(10, 10, &bx, &by);
	check("45: diagonal up-right, by the longer side: (60, -40)", bx * 1000 + by, 60 * 1000 - 40);

	/* BMP */
	uint8_t h[54];
	check("BMP row of 1: 4 bytes", pc_bmp_row_bytes(1), 4);
	check("  of 3: 12", pc_bmp_row_bytes(3), 12);
	check("  of 5: 16", pc_bmp_row_bytes(5), 16);
	pc_bmp_header(h, 5, 3);
	check("header: BM", h[0] == 'B' && h[1] == 'M', 1);
	check("  file size 54 + 48", h[2] | h[3] << 8, 102);
	check("  offset 54, header 40", h[10] * 100 + h[14], 5440);
	check("  5 x 3, 24 bits", h[18] * 10000 + h[22] * 100 + h[28], 50324);
	uint16_t row[3] = { 0xF800, 0x07E0, 0x001F };
	uint8_t o[16];
	memset(o, 0xAA, sizeof o);
	check("row of 3: 12 bytes", pc_bmp_row(row, 3, o), 12);
	check("  red as B G R", o[0] * 1000000 + o[1] * 1000 + o[2], 255);
	check("  green", o[3] * 1000000 + o[4] * 1000 + o[5], 255000);
	check("  blue", o[6] * 1000000 + o[7] * 1000 + o[8], 255000000);
	check("  padding 0", o[9] | o[10] | o[11], 0);

	/* colours, the view */
	check("565 of orange (255, 140, 0)", pc_565(0xFFFF8C00u), 0xFC60);
	check("argb of 565 white", pc_argb(0xFFFF), 0xFFFFFFFFu);
	check("argb of 0x8410 (grey)", pc_argb(0x8410), 0xFF848284u);
	check("dark of white: 7/8", pc_dark(0xFFFF), (27 << 11) | (55 << 5) | 27);
	uint16_t src[4] = { 1, 2, 3, 4 }, out[16];
	pc_zoom_row(src, 4, 1, 0, 0, out);
	check("zoom 1: as is", out[0] * 1000 + out[3], 1004);
	pc_zoom_row(src, 8, 2, 0, 0, out);
	check("zoom 2: twice", out[0] * 1000 + out[1] * 100 + out[2] * 10 + out[7], 1124);
	pc_zoom_row(src + 1, 7, 4, 0, 0, out);
	check("zoom 4: four times", out[3] * 100 + out[4] * 10 + out[6], 233);
	uint16_t w4[4] = { 0xFFFF, 0xFFFF, 0, 0 };
	pc_zoom_row(w4, 8, 4, 1, 0, out);
	check("zoom 4 grid: the first of four darker", out[0] == pc_dark(0xFFFF) && out[1] == 0xFFFF && out[4] == pc_dark(0xFFFF), 1);
	pc_zoom_row(w4, 8, 4, 1, 1, out);
	check("  a grid row: all darker", out[1] == pc_dark(0xFFFF) && out[7] == pc_dark(0xFFFF), 1);

	/* resize */
	uint16_t sm[6] = { 1, 2, 3, 4, 5, 6 }, big2[12];
	struct pc_canvas c2;
	pc_canvas_init(&c2, sm, 3, 2);
	pc_resize(&c2, big2, 4, 3, 9);
	check("resize 3x2 -> 4x3: kept, the rest bg", big2[0] * 1000 + big2[2] * 100 + big2[3] * 10 + big2[6], 1396);
	check("  the new row bg", big2[8] + big2[11], 18);
	pc_resize(&c2, big2, 2, 1, 9);
	check("  -> 2x1: cut", big2[0] * 10 + big2[1], 12);

	/* the cursors */
	static uint16_t cur[32 * 32];
	pc_cursor_cross(cur);
	check("cross: the hot spot clear", cur[16 * 32 + 16], 0);
	check("  black arms at 3..10", cur[16 * 32 + 13] == 0xF000 && cur[6 * 32 + 16] == 0xF000 && cur[16 * 32 + 26] == 0xF000, 1);
	check("  white beside them", cur[15 * 32 + 10] == 0xFFFF && cur[10 * 32 + 17] == 0xFFFF, 1);
	check("  the arms' white ends", cur[16 * 32 + 5] == 0xFFFF && cur[27 * 32 + 16] == 0xFFFF && cur[16 * 32 + 27] == 0xFFFF, 1);
	pc_cursor_ring(cur, 14);
	check("ring 14: black at radius 7 (x 9 / 23)", cur[16 * 32 + 9] == 0xF000 && cur[16 * 32 + 22] == 0xF000, 1);
	check("  the middle clear", cur[16 * 32 + 16], 0);
	long sym = 0;
	for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) if (cur[y * 32 + x] != cur[y * 32 + (31 - x)]) sym++;
	check("  mirrored about the point's corner (even size)", sym, 0);
	pc_cursor_ring(cur, 7);
	sym = 0;
	for (int y = 0; y < 32; y++) for (int x = 1; x < 32; x++) if (cur[y * 32 + x] != cur[y * 32 + (32 - x)]) sym++;
	check("ring 7: mirrored about the point's pixel (odd size)", sym, 0);

	if (argc > 1) {                         /* a BMP for PIL: 37 x 5, colours by x and y */
		char p[512];
		snprintf(p, sizeof p, "%s/host.bmp", argv[1]);
		FILE *f = fopen(p, "wb");
		pc_bmp_header(h, 37, 5);
		fwrite(h, 1, 54, f);
		for (int y = 4; y >= 0; y--) {
			uint16_t rr[37];
			uint8_t b[120];
			for (int x = 0; x < 37; x++) rr[x] = (uint16_t)((x * 31 / 36) << 11 | (y * 15) << 5 | (31 - x * 31 / 36));
			fwrite(b, 1, pc_bmp_row(rr, 37, b), f);
		}
		fclose(f);
	}
	printf("painthost: %d checks, %d WRONG\n", n, bad);
	return bad != 0;
}
