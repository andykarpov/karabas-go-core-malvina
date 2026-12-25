/* Shick, part 4 (Shock Megademo: "IF YOU STAY BETTER SEAT DOWN, THE CYCLON IS COMING"): in a frame of vines and grass one line
 * jumps and six columns of letters climb. There each column is a sine, 60 degrees from the next: six lines on a drum that
 * turns. Here the drum is seen: what is near is bigger and brighter. The wind moves the vines and the grass, and one round
 * of the tune is one day: sunset, night, morning, noon.
 *
 * The columns run twice as fast as the line, as there (the line speaks of them). The drum and the jumps are half as fast as
 * there: on 800 pixels the original's 16 a frame would only tire the eye.
 *
 * Windows: 0 the vines above, 1 and 2 at the sides, 3 the grass (ready pictures of the wind), 7 the page. Each frame, in the
 * page not on the screen: the ground comes back where things were two frames ago, then the petals, the letters from far to
 * near, the line. The blitter does the list of this frame (pump) while the processor writes the next one. The ground gets
 * the colours of the hour strip by strip: painted, copied to one page, to the other. */
#include <stdio.h>
#include "mega.h"
#include "part1.h"
#include "part4.h"

#define PITCH 30                             /* between the letters of a column */
#define CLIMB 6                              /* pixels a frame: 12 letters a second */
#define CELL4 30                             /* the line's letters, 3 pixels a frame: 6 a second */
#define ROUND 265                            /* the columns' words go round from the place 96 */
#define SPIN 283                             /* 65536 a turn: 2 bars */
#define JUMP 318
#define TWIST 9                              /* the drum's lines are not upright: so much a pixel */
#define SEEN 720
#define LINE_TOP 2                           /* the rows of its letters that have something */
#define LINE_ROWS 32
#define SX ((800 - SEEN) / 2)
#define WINDS 32
#define SIDE_H (600 - TH - GH4)
#define STRIPH 12
#define AHEAD (SEEN / CELL4 + 1)               /* the line's beginning is once more at its end */
#define PETALS 14
#define MOST4 170
#define STEP_US 120000u
#ifndef DIAG
#define DIAG 0
#endif
#define S(a) (sin1k[(a) & 1023])
static inline int32_t M(int16_t a, int16_t b)
{
	int32_t r = a;
	__asm__("muls.w %1,%0" : "+d"(r) : "dmi"(b) : "cc");
	return r;
}
static uint32_t ground, page[2], words, letters, petals, flies, glow, hill[3], top_w[WINDS], left_w[WINDS], right_w[WINDS], grass_w[WINDS], row4[600];

/* ---------------------------------------------------------------- the list for the blitter */
typedef struct { uint32_t src, dst, strides, size, c1, c2; uint16_t cmd, pad; } op_t;
static op_t ops[2][2 * MOST4 + 60], *put_at; static const op_t *do_at, *do_end;
static struct { uint32_t off, size; } was[2][MOST4]; static int was_n[2];
static void pump4(void)
{
	const op_t *q = do_at;
	if (q == do_end) return;
	__asm__ volatile("movem.l (%0),%%d0-%%d5\n\tmovem.l %%d0-%%d5,0xE20004\n\tmove.w 24(%0),0xE20000" : : "a"(q) : "d0", "d1", "d2", "d3", "d4", "d5", "memory");
	do_at = q + 1;
}
#define PUMP() do { if (!(BLT_STATUS & 1)) pump4(); } while (0)
static void op(int cmd, uint32_t src, uint32_t dst, uint32_t strides, uint32_t size, uint32_t c1, uint32_t c2)
{
	op_t *q = put_at++;
	q->src = src; q->dst = dst; q->strides = strides; q->size = size; q->c1 = c1; q->c2 = c2; q->cmd = (uint16_t)cmd;
}
#define WH(w, h) ((uint32_t)(w) << 16 | (uint32_t)(h))
static void show(int b, uint32_t src, uint32_t sstride, int x, int y, int w, int h)     /* a picture on the page; it is wiped two frames later */
{
	uint32_t off = row4[y] + (uint32_t)(x + x), size = WH(w, h);
	if (was_n[b] == MOST4) return;
	was[b][was_n[b]].off = off; was[b][was_n[b]++].size = size;
	op_t *q = put_at++;
	q->src = src; q->dst = page[b] + off; q->strides = sstride << 16 | 1600; q->size = size; q->cmd = BLT_BLEND;
}

/* ---------------------------------------------------------------- the hour */
static const struct { uint32_t sky[5], hill[3], glow; uint8_t light, stars; int16_t sun; } hour[8] = {
	{ { 0x0B1440, 0x37307C, 0xA8487E, 0xFF9A5A, 0xFFE0A0 }, { 0x6A3A78, 0x3F2A62, 0x1F2148 }, 0xFFF0B0, 150, 60, 430 },
	{ { 0x080E34, 0x2A2468, 0x7A3676, 0xE0685A, 0xFFB070 }, { 0x552F6C, 0x322456, 0x181C40 }, 0xFFC080, 130, 130, 490 },
	{ { 0x050822, 0x141648, 0x33255E, 0x663A6E, 0x9A5470 }, { 0x33245A, 0x201C48, 0x101434 }, 0xD07080, 60, 220, 540 },
	{ { 0x030518, 0x080F30, 0x10204C, 0x1A356A, 0x28508A }, { 0x18284E, 0x101C3C, 0x080E26 }, 0x90B8FF, 0, 255, 300 },
	{ { 0x030518, 0x0A1236, 0x142852, 0x204274, 0x3A6698 }, { 0x1C3056, 0x122042, 0x0A122A }, 0xA0C8FF, 0, 240, 540 },
	{ { 0x0C1E50, 0x30508E, 0x8A6EA8, 0xF0A098, 0xFFE4B4 }, { 0x6A5A92, 0x3E3F76, 0x1E2A54 }, 0xFFE8C0, 140, 70, 440 },
	{ { 0x1A50A4, 0x3C82CC, 0x78B4E4, 0xB4DCF0, 0xF4F4DC }, { 0x5E92A8, 0x3A7480, 0x1F4C58 }, 0xFFFFE8, 150, 0, 260 },
	{ { 0x163C88, 0x4A62AC, 0xA088B0, 0xF4BA84, 0xFFE8A8 }, { 0x70608E, 0x46466E, 0x223050 }, 0xFFF4C0, 150, 10, 350 },
};
static int hr, part_h;                       /* the hour, how much of the next one 0..256 */
static uint32_t of_hour(const uint32_t *a, const uint32_t *b) { return mix(*a, *b, part_h); }
#define HOUR(f) of_hour(&hour[hr].f, &hour[(hr + 1) & 7].f)
static int hour_i(int a, int b) { return a + (int)(M((int16_t)(b - a), (int16_t)part_h) >> 8); }
static uint32_t sky_at(int y)                /* 5 colours over 560 lines */
{
	int k = y / 140, f; if (k > 3) k = 3;
	f = (y - k * 140) * 468 >> 8; if (f > 256) f = 256;
	uint32_t a = HOUR(sky[k]); PUMP(); uint32_t b = HOUR(sky[k + 1]); PUMP();
	return mix(a, b, f);
}
static struct { int16_t x, y; uint8_t big, light; } star4[70];
static const int16_t hill_y[3] = { 417, 447, 474 };
#define HILL_H 64
#define GLOW 480                             /* the light around the sun: its picture is so wide and high */
static void strip_ops(int i)                 /* a strip of the ground, painted anew */
{
	int y = i * STRIPH, nx = (hr + 1) & 7; uint32_t at = ground + row4[y];
	int near = 0;                            /* the nearest hill that hides the whole strip */
	for (int k = 2; k >= 0; k--) if (y >= hill_y[k] + HILL_H) { op(BLT_FILL, 0, at, 1600, WH(800, STRIPH), 0xFF000000u | HOUR(hill[k]), 0); near = k + 1; goto hills; }
	op(BLT_GRADV, 0, at, 1600, WH(800, STRIPH), 0xFF000000u | sky_at(y), 0xFF000000u | sky_at(y + STRIPH - 1));
	int st = hour_i(hour[hr].stars, hour[nx].stars);
	if (st > 8) for (int k = 0; k < 70; k++)
		if (star4[k].y >= y && star4[k].y < y + STRIPH - 1) op(BLT_FILL, 0, ground + row4[star4[k].y] + (uint32_t)star4[k].x * 2, 1600, star4[k].big ? WH(2, 2) : WH(1, 1), (uint32_t)(M((int16_t)st, star4[k].light) >> 8) << 24 | 0xDCE8FF, 0);
	PUMP();
	{ int light = hour_i(hour[hr].light, hour[nx].light), sy = hour_i(hour[hr].sun, hour[nx].sun) - GLOW / 2, a = y - sy, h = STRIPH, d = 0;
	if (a < 0) { d = -a; h -= d; a = 0; }
	if (a + h > GLOW) h = GLOW - a;
	if (h > 0 && light > 3) op(BLT_GLYPH, glow + (uint32_t)a * (GLOW / 2), at + row4[d] + (400 - GLOW / 2) * 2, (uint32_t)(GLOW / 2) << 16 | 1600, WH(GLOW, h), (uint32_t)light << 24 | HOUR(glow), 0); }
hills:
	for (int k = near; k < 3; k++) {
		int r = y - hill_y[k], n = STRIPH, e = 0;
		if (r + n <= 0) continue;
		if (r < 0) { e = -r; n -= e; r = 0; }
		uint32_t c = 0xFF000000u | HOUR(hill[k]); PUMP();
		int m = r + n > HILL_H ? HILL_H - r : n; if (m < 0) m = 0;
		if (m) op(BLT_GLYPH, hill[k] + (uint32_t)r * 400, at + row4[e], 400u << 16 | 1600, WH(800, m), c, 0);
		if (n > m) op(BLT_FILL, 0, at + row4[e + m], 1600, WH(800, n - m), c, 0);
	}
}

/* ---------------------------------------------------------------- made once */
static uint32_t rnd4(uint32_t n) { static uint32_t s = 77773; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (uint32_t)(((s & 0xFFFF) * n) >> 16); }
static void clear4(uint32_t at, int stride, int h) { blt_wait(); BLT_COLOR = 0xFF000000; BLT_DST = at; BLT_DSTRIDE = (uint16_t)stride; BLT_W = (uint16_t)(stride / 2); BLT_H = (uint16_t)h; BLT_CMD = BLT_FILL; blt_wait(); }
static void copy4(uint32_t src, uint32_t dst, int ss, int ds, int w, int h)
{
	while (BLT_STATUS & 1) ;
	BLT_SRC = src; BLT_DST = dst; BLT_SSTRIDE = (uint16_t)ss; BLT_DSTRIDE = (uint16_t)ds; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h; BLT_CMD = BLT_COPY;
}
/* FILL leaves the word 0: ARGB4444 of nothing */
static const uint8_t *unpack(const uint8_t *s, volatile uint16_t *d, int w) { while (w) { int n = *s++; uint16_t c = p4_ink[*s++]; w -= n; while (n--) *d++ = c; } return s; }
static uint16_t lawn[GH4][816];
static int ramp4(int x, int a, int b) { return x <= a ? 0 : x >= b ? 256 : (x - a) * 256 / (b - a); }
static void make_wind(void)
{
	uint32_t top = whole(1600 * (TH + 8)), side[2] = { whole(200 * SIDE_H), whole(200 * SIDE_H) };
	const uint8_t *s = p4_frame;
	clear4(top, 1600, TH + 8); clear4(side[0], 200, SIDE_H); clear4(side[1], 200, SIDE_H);
	vram_at(top); for (int y = 0; y < TH; y++) s = unpack(s, (volatile uint16_t *)VRAM(top + row4[y + 4]), 800);
	for (int k = 0; k < 2; k++) { vram_at(side[k]); for (int y = 0; y < SIDE_H; y++) s = unpack(s, (volatile uint16_t *)VRAM(side[k] + (uint32_t)y * 200 + 12), SW); }
	for (int y = 0; y < GH4; y++) s = unpack(s, lawn[y] + 8, 800);
	static int16_t env[SIDE_H], amp[GH4];
	for (int y = 0; y < SIDE_H; y++) { int a = ramp4(y, 0, 90), b = ramp4(SIDE_H - 1 - y, 0, 90); env[y] = (int16_t)((a < b ? a : b) * 4); }     /* 4 pixels: 1024 */
	for (int y = 0; y < GH4; y++) { int a = GH4 - y; amp[y] = (int16_t)((uint32_t)(a * a) * 1792u / (GH4 * GH4)); }     /* 7 pixels at the tips */
	for (int f = 0; f < WINDS; f++) {
		int ph = f * 1024 / WINDS;
		top_w[f] = whole(1600 * TH); left_w[f] = whole((uint32_t)SW * 2 * SIDE_H); right_w[f] = whole((uint32_t)SW * 2 * SIDE_H); grass_w[f] = whole(1600 * GH4);
		for (int x = 0; x < 800; x += 8) {       /* the vines above go up and down; the corners and the logo stand */
			int q = x < 400 ? x : 792 - x, a = ramp4(q, 60, 150), b = ramp4(320 - q, 0, 70); if (b < a) a = b;
			int dy = (int)((M((int16_t)(a * 3), S(ph + x * 2)) + 2097152) >> 22);
			copy4(top + row4[4 + dy] + (uint32_t)x * 2, top_w[f] + (uint32_t)x * 2, 1600, 1600, 8, TH);
		}
		for (int k = 0; k < 2; k++) for (int y = 0; y < SIDE_H; y++) {
			int dx = (int)((M(env[y], (int16_t)((S(ph + y * 3 + k * 400) * 3 >> 2) + (S(ph * 2 + y * 7) >> 2))) + 2097152) >> 22);
			copy4(side[k] + (uint32_t)y * 200 + 12 + (uint32_t)(dx * 2), (k ? right_w : left_w)[f] + (uint32_t)y * (SW * 2), 200, SW * 2, SW, 1);
		}
		int16_t sn[100];
		for (int c = 0; c < 100; c++) { int q = c < 50 ? c : 99 - c, e = ramp4(q, 8, 15); sn[c] = (int16_t)(M((int16_t)((S(ph - c * 20) * 3 >> 2) + (S(ph * 2 - c * 47) >> 2)), (int16_t)e) >> 8); }
		vram_at(grass_w[f]);
		volatile uint32_t *d = (volatile uint32_t *)VRAM(grass_w[f]);
		int rows = f ? GH4 - 28 : GH4;           /* the roots stand still */
		if (f) copy4(grass_w[0] + row4[rows], grass_w[f] + row4[rows], 1600, 1600, 800, 28);
		for (int y = 0; y < rows; y++) {
			const uint16_t *l = lawn[y] + 8; int16_t a = amp[y];
			for (int c = 0; c < 100; c++, l += 8, d += 4) {
				const uint32_t *p = (const uint32_t *)(l - (int16_t)((M(a, sn[c]) + 2097152) >> 22));
				d[0] = p[0]; d[1] = p[1]; d[2] = p[2]; d[3] = p[3];
			}
		}
	}
	blt_wait();
}
static uint32_t letter_at(int s, int k, int c) { return letters + (uint32_t)((s * 6 + k) * CHARS4 + c) * (BOX4 * BOX4 * 2); }
static uint16_t ink4[BIG4][16];
static void inks(int h, uint32_t hi, uint32_t lo, uint32_t edge, int a)
{
	for (int y = 0; y < h; y++) {
		uint32_t c = mix(hi, lo, y < 8 ? 0 : y > h - 8 ? 256 : (y - 8) * 256 / (h - 16));
		ink4[y][0] = 0;
		for (int l = 1; l < 16; l++) ink4[y][l] = l < 8 ? argb4(edge, l * a / 7) : argb4(mix(edge, c, (l - 8) * 256 / 7), a);
	}
}
static void letter4(uint32_t at, int stride, const uint8_t *s, int half, int x, int y, int w, int h)     /* its box only: x, w in pairs of pixels */
{
	vram_at(at); s += y * half + x; at += (uint32_t)(y * stride + x * 4);
	for (const uint16_t (*k)[16] = ink4 + y; h--; k++, s += half, at += (uint32_t)stride) {
		volatile uint32_t *d = (volatile uint32_t *)VRAM(at); const uint8_t *p = s; const uint16_t *c = *k;
		for (int n = w; n--; p++, d++) if (*p) *d = (uint32_t)c[*p >> 4] << 16 | c[*p & 15];
	}
}
static void make_letters(void)
{
	static const uint32_t col[6] = { 0xD89AFF, 0xFFB07A, 0xFF7A9A, 0xFFD25A, 0x7AFFC8, 0x7AC8FF };
	letters = whole((uint32_t)(SIZES4 * 6 * CHARS4) * (BOX4 * BOX4 * 2));
	for (int s = 0; s < SIZES4; s++) clear4(letter_at(s, 0, 0), BOX4 * 2, 6 * CHARS4 * BOX4 > 2047 ? 2047 : 6 * CHARS4 * BOX4);
	for (int s = 0; s < SIZES4; s++) for (int k = 0; k < 6; k++) {
		clear4(letter_at(s, k, 0), BOX4 * 2, CHARS4 * BOX4);
		uint32_t c = mix(0x3A3C74, col[k], 116 + s * 28);          /* far is darker */
		inks(BOX4, mix(c, 0xFFFFFF, 60 + s * 24), c, 0x0A0826, s < 2 ? 13 + s : 15);
		for (int i = 0; i < CHARS4; i++) { const uint8_t *q = p4_box[s][i]; letter4(letter_at(s, k, i), BOX4 * 2, p4_font + (uint32_t)(s * CHARS4 + i) * (BOX4 * BOX4 / 2), BOX4 / 2, q[0] >> 1, q[1], (q[2] >> 1) + 1, q[3]); }
	}
	uint32_t st = (uint32_t)(LINE4 + AHEAD) * CELL4 * 2; words = whole(st * BIG4);
	blt_wait(); BLT_COLOR = 0xFF000000; BLT_DST = words; BLT_DSTRIDE = 2048; BLT_W = 1024; BLT_H = (uint16_t)(st * BIG4 / 2048 + 1); BLT_CMD = BLT_FILL; blt_wait();
	inks(BIG4, 0xFFFFFF, 0xFFD25A, 0x140A20, 15);
	uint32_t one = whole((uint32_t)CHARS4 * BIG4 * BIG4 * 2); clear4(one, BIG4 * 2, CHARS4 * BIG4);     /* every letter once; the line is copies */
	for (int i = 0; i < CHARS4; i++) letter4(one + (uint32_t)i * (BIG4 * BIG4 * 2), BIG4 * 2, p4_big + (uint32_t)i * (BIG4 * BIG4 / 2), BIG4 / 2, 0, 0, BIG4 / 2, BIG4);
	for (int i = 0; i < LINE4 + AHEAD; i++) { int c = p4_line[i < LINE4 ? i : i - LINE4]; if (c) copy4(one + (uint32_t)(c - 1) * (BIG4 * BIG4 * 2) + (BIG4 - CELL4), words + (uint32_t)(i * CELL4 * 2), BIG4 * 2, (int)st, CELL4, BIG4); }
	blt_wait();
}
static void make_ground(void)
{
	static const uint8_t bay[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
	static uint8_t fall[1024];               /* e^-(d/110)^2 by d^2 / 57: 0..240 */
	uint32_t v = 240u << 16;
	for (int i = 0; i < 1024; i++) { fall[i] = (uint8_t)(v >> 16); v -= (v >> 8) + (v >> 12) * 3 / 2 - (v >> 9) + (v >> 10); }
	glow = whole((uint32_t)GLOW / 2 * GLOW); vram_at(glow);
	for (int y = 0; y < GLOW / 2; y++) {     /* the lower half is the upper one, mirrored */
		static uint8_t q[GLOW]; volatile uint8_t *d = (volatile uint8_t *)VRAM(glow + (uint32_t)y * (GLOW / 2)); int dy = y - GLOW / 2;
		uint32_t dd = (uint32_t)(dy * dy);
		for (int x = 0; x < GLOW / 2; x++) { uint32_t e = (dd + (uint32_t)M((int16_t)(GLOW / 2 - x), (int16_t)(GLOW / 2 - x))) >> 6; int f = e > 899 ? 0 : fall[e] - (int)(e >> 6); q[x] = q[GLOW - 1 - x] = (uint8_t)(f < 0 ? 0 : f); }
		for (int x = 0; x < GLOW; x += 2) { int a = q[x] + bay[y & 3][x & 3], b = q[x + 1] + bay[y & 3][(x + 1) & 3]; if (q[x] < 2) a = 0; if (q[x + 1] < 2) b = 0; *d++ = (uint8_t)((a >> 4 > 15 ? 15 : a >> 4) << 4 | (b >> 4 > 15 ? 15 : b >> 4)); }
	}
	for (int y = 0; y < GLOW / 2; y++) copy4(glow + (uint32_t)y * (GLOW / 2), glow + (uint32_t)(GLOW - 1 - y) * (GLOW / 2), GLOW / 2, GLOW / 2, GLOW / 4, 1);
	blt_wait();
	for (int k = 0; k < 3; k++) {
		static const int16_t off[3] = { 0, 326, 652 };     /* 0, 2, 4 of 2 pi */
		hill[k] = whole(400 * HILL_H); vram_at(hill[k]);
		static int16_t edge[800];
		for (int x = 0; x < 800; x++) edge[x] = (int16_t)((31 * 16384 - (int)(M(S((x * 439 >> 8) + off[k]), 22)) - (int)M(S((x * 1346 >> 8) + 2 * off[k]), 9)) >> 10);     /* 1/16 */
		for (int y = 0; y < HILL_H; y++) {
			volatile uint8_t *d = (volatile uint8_t *)VRAM(hill[k] + (uint32_t)y * 400); int l = y * 16 + 16;
			for (int x = 0; x < 800; x += 2) { int a = l - edge[x], b = l - edge[x + 1]; *d++ = (uint8_t)((a < 0 ? 0 : a > 15 ? 15 : a) << 4 | (b < 0 ? 0 : b > 15 ? 15 : b)); }
		}
	}
	for (int i = 0; i < 70; i++) { star4[i].x = (int16_t)rnd4(798); star4[i].y = (int16_t)(60 + rnd4(260)); star4[i].big = rnd4(5) == 0; star4[i].light = (uint8_t)(90 + rnd4(165) - (uint32_t)star4[i].y / 4); }
}
static struct { int32_t x, y; int16_t vy, ph; uint8_t k, turn; } fall4[PETALS];
static void make_small(void)
{
	static const uint32_t pc[4] = { 0xFF9AC0, 0xFFD0E0, 0xFFE08A, 0xE8A0FF };
	petals = whole(4 * 8 * 288); flies = whole(8 * 2048);
	vram_at(petals); volatile uint16_t *d = (volatile uint16_t *)VRAM(petals);
	for (int k = 0; k < 4; k++) for (int i = 0; i < 8 * 144; i++) *d++ = argb4(pc[k], p4_petal[i]);
	vram_at(flies); d = (volatile uint16_t *)VRAM(flies);
	for (int k = 0; k < 8; k++) for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
		int q = (2 * x - 31) * (2 * x - 31) + (2 * y - 31) * (2 * y - 31), a = q < 14 ? 15 : q > 900 ? 0 : (900 - q) * (900 - q) / 90000 + (q < 60 ? 3 : 0);
		*d++ = argb4(q < 40 ? 0xFFFFE0 : 0xD8FF70, a * (k + 1) >> 3);
	}
	for (int i = 0; i < PETALS; i++) { fall4[i].x = (int32_t)rnd4(660) + 70; fall4[i].y = (int32_t)rnd4(480) << 8; fall4[i].vy = (int16_t)(200 + rnd4(220)); fall4[i].ph = (int16_t)rnd4(1024); fall4[i].k = (uint8_t)(i & 3); fall4[i].turn = (uint8_t)rnd4(64); }
}

/* ---------------------------------------------------------------- the next frame's list */
static int32_t climb; static uint32_t rot, jump, lx; static int clock4, run4, up4;
static void columns(int b)
{
	int16_t z[6]; uint8_t o[6];
	for (int k = 0; k < 6; k++) {            /* from far to near */
		uint16_t a = (uint16_t)(rot + (uint32_t)k * 10923u); int i = k;
		z[k] = S((a >> 6) + 256);
		while (i && z[o[i - 1]] > z[k]) { o[i] = o[i - 1]; i--; }
		o[i] = (uint8_t)k;
	}
	int first = (int)((climb - 544 + PITCH - 1) / PITCH); if (first < 0) first = 0;      /* the letter n is at 590 + 30 n - climb */
	for (int i = 0; i < 6; i++) {
		int k = o[i], n = first, y = 590 + first * PITCH - (int)climb;
		const uint8_t *t = p4_col[k];
		uint16_t a = (uint16_t)(rot + (uint32_t)k * 10923u + (uint32_t)((y - 300) * TWIST));
		if (n >= PLACES) n -= ROUND;
		for (; y < 552; y += PITCH, a = (uint16_t)(a + PITCH * TWIST)) {
			int c = t[n]; if (++n == PLACES) n -= ROUND;
			if (!c) continue;
			PUMP();
			const int16_t *q = &sin1k[a >> 6];
			int s = (int)((M((int16_t)((sin1k[((a >> 6) + 256) & 1023] + 16384) >> 2), 6 * 4)) >> 15); if (s > 5) s = 5;
			const uint8_t *bx = p4_box[s][c - 1];
			show(b, letter_at(s, k, c - 1) + ((uint32_t)bx[1] << 6) + (uint32_t)(bx[0] * 2), BOX4 * 2, 400 - BOX4 / 2 + (int)(M(*q, 300) >> 14) + bx[0], y - BOX4 / 2 + bx[1], bx[2], bx[3]);
			PUMP();
		}
	}
}
static void next_frame(int b, int strip, int what)
{
	uint32_t pg = page[b];
	for (int i = 0; i < was_n[b]; i++) { op_t *q = put_at++; uint32_t f = was[b][i].off; q->src = ground + f; q->dst = pg + f; q->strides = 1600u << 16 | 1600; q->size = was[b][i].size; q->cmd = BLT_COPY; if (!(i & 3)) PUMP(); }
	was_n[b] = 0;
	if (what == 0) strip_ops(strip);
	if (what || strip < 34 || strip > 44) op(BLT_COPY, ground + row4[strip * STRIPH], pg + row4[strip * STRIPH], 1600u << 16 | 1600, WH(800, STRIPH), 0, 0);
	PUMP();
	for (int i = 0; i < PETALS; i++) {
		int y = (int)(fall4[i].y >> 8) + 40, x = (int)fall4[i].x + (int)(M(S(fall4[i].ph), 34) >> 14);
		show(b, petals + (uint32_t)(fall4[i].k * 8 + (fall4[i].turn >> 3 & 7)) * 288, 24, x, y, 12, 12); PUMP();
		fall4[i].y += fall4[i].vy; fall4[i].ph += 5; fall4[i].turn++;
		if (fall4[i].y > 520 << 8) { fall4[i].y = 0; fall4[i].x = (int32_t)rnd4(660) + 70; }
	}
	if (up4) columns(b);
	if (run4) {
		int y = 305 - BIG4 / 2 - (int)(M(S(jump >> 6), 165) >> 14);
		show(b, words + lx * 2 + LINE_TOP * (uint32_t)(LINE4 + AHEAD) * CELL4 * 2, (uint32_t)(LINE4 + AHEAD) * CELL4 * 2, SX, y + LINE_TOP, SEEN, LINE_ROWS);
	}
}

void part4(void)
{
	uint32_t from = SYS_US;
	loader(4);
	for (int y = 0; y < 600; y++) row4[y] = (uint32_t)y * 1600;
	ground = whole(1600 * 600); page[0] = whole(1600 * 600); page[1] = whole(1600 * 600);
	uint32_t t0 = SYS_US; make_ground(); uint32_t t1 = SYS_US; make_small(); uint32_t t2 = SYS_US; make_letters(); uint32_t t3 = SYS_US; make_wind(); uint32_t t4 = SYS_US;
	if (DIAG) printf("made: ground %lu small %lu letters %lu wind %lu\n", (unsigned long)(t1 - t0), (unsigned long)(t2 - t1), (unsigned long)(t3 - t2), (unsigned long)(t4 - t3));
	hr = part_h = 0; was_n[0] = was_n[1] = 0; put_at = ops[0]; do_at = do_end = 0;
	for (int i = 0; i < 50; i++) { put_at = ops[0]; strip_ops(i); do_at = ops[0]; do_end = put_at; while (do_at != do_end) PUMP(); blt_wait(); }
	for (int k = 0; k < 2; k++) copy4(ground, page[k], 1600, 1600, 800, 600);
	blt_wait();
#ifdef STAT
	printf("part 4 made in %lu us\n", (unsigned long)(SYS_US - from));
#endif
	while (SYS_US - from < 2500000) if (keys()) break;
	int t = 0, step = 0, b = 0, cur = 0, strip = 0, what = 0, late = 0, bar_was = 0, balls = 0; uint32_t most = 0, busy = 0, idle = 0;
	climb = 0; rot = 0; jump = 0; lx = (uint32_t)(LINE4 - AHEAD + 1) * CELL4; run4 = up4 = 0; clock4 = 0; do_at = do_end = ops[0];
	song_start(song4, 1);
	uint32_t at = SYS_US, last;
	while (VID_LINE & 0x8000) ;
	while (!(VID_LINE & 0x8000)) ;
	last = SYS_US;
	for (;; t++) {
		while (last - at >= STEP_US) { at += STEP_US; if (++step == 72 * 16) step = 0; }
		if ((step >> 4) != bar_was) {
			if (late || DIAG) printf("bar %d: %lu us, counting %lu, then waiting %lu, pictures %d, late %d\n", bar_was, (unsigned long)most, (unsigned long)busy, (unsigned long)idle, balls, late);
			bar_was = step >> 4; most = 0; late = 0;
		}
		hr = step / 144; part_h = (int)((uint32_t)(step - hr * 144) * 256 / 144);
		/* the blitter paints this frame, the processor writes the next: for the other page */
		put_at = ops[cur ^ 1];
		run4 = t >= 60; up4 = t >= 60 + 277;
		next_frame(b, strip, what);
		uint32_t mid = SYS_US;
		while (do_at != do_end) PUMP();
		blt_wait();
		if (++what == (strip < 34 || strip > 44 ? 2 : 3)) {     /* where the hills are the painting has a frame of its own */
			 what = 0; if (++strip == 48) strip = 0; }     /* (the last two are behind the grass) */
		if (run4) { lx += 3; if (lx >= (uint32_t)LINE4 * CELL4) lx -= (uint32_t)LINE4 * CELL4; jump = (uint16_t)(jump + JUMP); }
		if (up4) { climb += CLIMB; if (climb - 544 >= (int32_t)PLACES * PITCH) climb -= (int32_t)ROUND * PITCH; }
		rot = (uint16_t)(rot + SPIN);
		{ uint32_t now = SYS_US; if (now - last > most) { most = now - last; busy = mid - last; idle = now - mid; balls = was_n[b]; } }
		while (VID_LINE & 0x8000) ;
		while (!(VID_LINE & 0x8000)) ;
		uint32_t now = SYS_US;
		if (now - last > 25000) { lost++; late++; }
		last = now;
		/* what was just painted: the other page */
		win(7, 0, 0, 800, 600, page[b ^ 1], 1600, WIN_EN | WIN_RGB565 | WIN_ALPHA(255));
		if (++clock4 == WINDS * 12) clock4 = 0;
		int f = clock4 / 6 % WINDS, g = clock4 / 4 % WINDS;
		win(0, 0, 0, 800, TH, top_w[f], 1600, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255));
		win(1, 0, TH, SW, SIDE_H, left_w[f], SW * 2, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255));
		win(2, 800 - SW, TH, SW, SIDE_H, right_w[f], SW * 2, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255));
		win(3, 0, 600 - GH4, 800, GH4, grass_w[g], 1600, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255));
		int dark = hour_i(hour[hr].stars, hour[(hr + 1) & 7].stars) - 40;
		for (int i = 0; i < 4; i++) {            /* the fireflies come with the dark */
			int l = dark <= 0 ? 0 : (int)(M((int16_t)(S(t * (5 + i) / 2 + i * 300) + 16384), (int16_t)dark) >> 20);
			if (l > 7) l = 7;
			VID_SPR[i].base = flies + (uint32_t)l * 2048;
			VID_SPR[i].x = (int16_t)(384 + (S(t + i * 260) * 5 >> 8) + (S(t * 3 / 2 + i * 90) >> 10));
			VID_SPR[i].y = (int16_t)(430 + (S(t * (3 + i) / 3 + i * 170) >> 8) + (S(t * 2 + i * 60) >> 11));
			VID_SPR[i].ctrl = dark > 0;
		}
		do_at = ops[cur ^ 1]; do_end = put_at; cur ^= 1; b ^= 1;
		if (keys()) break;
	}
	do_at = do_end; blt_wait();
}
