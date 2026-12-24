/* Shick, part 7 (Shock Megademo: "MAT GUEST SCREEN"): balls without end run along a curve that turns all the time, a counter counts
 * them, Mat of E.S.I. types about SPECTRUM and SAM. RETURN gives the next of the seven curves, as Mat says.
 *
 * Nothing is ever erased: the pages go round, and each frame one more ball is put into the page that is shown next but one. A page
 * has every fifth place of the way, the next page has the places after them: so all the balls seem to run. There 4 pages at 50 Hz,
 * here 5 at 60.3 Hz: the same way in the same time, 62 balls a turn for 64, and 12.1 balls a second on the counter for 12.5.
 *
 * The pages are ARGB4444, clear where there is no ball: a ball is copied with a key, its shadow goes only where there is no ball.
 * Under them a picture of 256 colours, 16 depths of blue x 16 phases of a slow wave of light, that lives by its palette.
 * Windows: 0 the words' cursor, 1 the words, 2 the counter, 3 the badge, 4 the balls, 5 the blue. A window over a clear window shows
 * black (HW.md: what is under is taken as solid), so 1..4 are side by side. Sprites: three glints. */
#include <stdio.h>
#include "mega.h"
#include "part1.h"
#include "part7.h"
#include "res.h"

#define PGS 5
#define PX7 88
#define PY7 40
#define PW7 636
#define PH7 368
#define PSTR 1280
#define CX7 400
#define CY7 218
#define AX7 285
#define AY7 148
#define TURNX 212                            /* 65536 a turn: 256 and 249 frames of 50 Hz */
#define TURNY 218
#define CURVES 7
#define MOST7 1024                           /* balls, then the next curve; there 4096, 5.5 minutes */
#define FADE7 48
#define INKS7 64
#define INK_T 38                             /* balls of one colour */
#define TX7 60
#define TY7 452
#define PITCH7 15
#define NUMX 578
#define NUMY 408
#define STEP7_US 140000u
#define BARS7 112
#ifndef DIAG
#define DIAG 0
#endif
void pal256(const uint32_t *p);
#define S(a) (sin1k[(a) & 1023])
static inline int32_t M(int16_t a, int16_t b)
{
	int32_t r = a;
	__asm__("muls.w %1,%0" : "+d"(r) : "dmi"(b) : "cc");
	return r;
}
static uint32_t page7[PGS], ball7[INKS7], blue7, words7, nums7, digit7, badge7, cur7, star7, seed7;
static uint32_t rnd7(uint32_t n) { seed7 ^= seed7 << 13; seed7 ^= seed7 >> 17; seed7 ^= seed7 << 5; return ((seed7 & 0xFFFF) * n) >> 16; }
static void wipe7(uint32_t at, int stride, int w, int h) { blt_wait(); BLT_COLOR = 0xFF000000; BLT_DST = at; BLT_DSTRIDE = (uint16_t)stride; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h; BLT_CMD = BLT_FILL; }

/* ---------------------------------------------------------------- made once */
static uint32_t wave7[16][256], pal7[256];
static int blue(void)                        /* the picture is in shick.dat; here its 16 depths, and the light on each by 256 phases */
{
	static const uint32_t ramp[9] = { 0x2C70EC, 0x2563DE, 0x1E56CC, 0x1849B8, 0x133EA2, 0x0E328C, 0x0A2674, 0x071B5C, 0x041040 };
	static uint8_t part[65536] __attribute__((aligned(4)));
	for (int r = 0; r < 16; r++) {
		uint32_t c = mix(ramp[r >> 1], ramp[(r >> 1) + 1], (r & 1) * 128);
		for (int p = 0; p < 256; p++) wave7[r][p] = mix(c, 0x58B4FF, ((S(p * 4) + 16384) * 60) >> 15);
	}
	blue7 = whole(BLUE7_LEN);
	if (res_open("blue7") != (int32_t)BLUE7_LEN) return 0;
	vram_at(blue7); volatile uint32_t *o = (volatile uint32_t *)VRAM(blue7);
	for (uint32_t left = BLUE7_LEN; left; ) {
		uint32_t n = left < sizeof part ? left : sizeof part; if (!res_read(part, n)) return 0;
		const uint32_t *q = (const uint32_t *)part; for (uint32_t k = n >> 2; k--; ) *o++ = *q++;
		left -= n;
	}
	return 1;
}
static void light(int t)                     /* the wave goes on: one phase of 256 in 3 frames, a turn in 13 s */
{
	uint32_t *d = pal7; int p = -(t / 3);
	for (int r = 0; r < 16; r++) { const uint32_t *w = wave7[r]; for (int k = 0; k < 16; k++) *d++ = w[(k * 16 + p) & 255]; }
}
#define RIM7 160                             /* a ball's edge: pixels that are not solid */
static uint16_t rim7[INKS7][4][RIM7]; static int16_t rim_at[4][RIM7]; static uint8_t rims[4];
static uint16_t dith(int r, int g, int b, int t) { r = (r * 15 + t) >> 8; g = (g * 15 + t) >> 8; b = (b * 15 + t) >> 8; return (uint16_t)((r > 15 ? 15 : r) << 8 | (g > 15 ? 15 : g) << 4 | (b > 15 ? 15 : b)); }
static void balls(void)
{
	static uint16_t lut[1024], which[4 * PIC7 * PIC7], solid[4 * PIC7 * PIC7];
	static const uint8_t two[2][2] = { { 0, 2 }, { 3, 1 } }; const uint8_t *s = p7_ball;
	static uint16_t rim_from[4][RIM7]; for (int k = 0; k < 4; k++) rims[k] = 0;
	for (int k = 0, n = 0; k < 4; k++) for (int y = 0; y < PIC7; y++) for (int x = 0; x < PIC7; x++, s += 2, n++) { which[n] = s[1] ? (uint16_t)(s[0] << 2 | two[y & 1][x & 1]) : 0; solid[n] = s[1] == 15 ? 0xF000 : 0; if (s[1] && s[1] < 15 && rims[k] < RIM7) { rim_from[k][rims[k]] = (uint16_t)n; rim_at[k][rims[k]++] = (int16_t)(y * (PSTR / 2) + x); } }
	for (int i = 0; i < INKS7; i++) {
		int c[3]; static const int16_t at[3] = { 82, 430, 768 }, add[3] = { 60, 40, 40 };
		for (int k = 0; k < 3; k++) { c[k] = 127 + (int)(M(S(i * (1024 / INKS7) + at[k]), 127) >> 14) + add[k]; if (c[k] > 255) c[k] = 255; }
		for (int v = 8; v < 256; v++) {
			int s = v >> 3, w = (v & 7) * 36, q[3];
			for (int k = 0; k < 3; k++) { int z = (int)M((int16_t)c[k], (int16_t)s) / 29; z = z > 255 ? 255 : z; q[k] = z + (int)(M((int16_t)(255 - z), (int16_t)w) >> 8); }
			for (int t = 0; t < 4; t++) { uint16_t z = dith(q[0], q[1], q[2], t * 64 + 24); lut[v << 2 | t] = z ? z : 1; }     /* never quite black: that is a shadow */
		}
		ball7[i] = whole(4 * PIC7 * PIC7 * 2); vram_at(ball7[i]); volatile uint16_t *d = (volatile uint16_t *)VRAM(ball7[i]);
		const uint16_t *w = which, *a = solid; for (int n = 4 * PIC7 * PIC7; n--; w++) { uint16_t z = *a++; *d++ = z ? (uint16_t)(z | lut[*w]) : 0; }
		for (int k = 0; k < 4; k++) for (int n = 0; n < rims[k]; n++) { int q = rim_from[k][n]; rim7[i][k][n] = (uint16_t)(p7_ball[q * 2 + 1] << 12 | lut[which[q]]); }
	}
}
static uint16_t ink7[64][16];
static void inks7(uint32_t top, uint32_t low, uint32_t under, int from, int to, int h, int solid)
{
	for (int y = 0; y < h; y++) {
		int f = (y - from) * 256 / (to - from); f = f < 0 ? 0 : f > 256 ? 256 : f; uint32_t c = mix(top, low, f);
		for (int k = 0; k < 16; k++) ink7[y][k] = k < 8 ? (uint16_t)(k ? argb4(under, k * solid / 7) | 1 : 0) : argb4(mix(under, c, (k - 7) * 32), 15);
	}
}
static void small7(void)
{
	digit7 = whole(10 * DW7 * DH7 * 2); wipe7(digit7, DW7 * 2, DW7, 10 * DH7); badge7 = whole(BW7 * BH7 * 2); wipe7(badge7, BW7 * 2, BW7, BH7);
	nums7 = whole(4 * 35 * 2 * DH7 + 1024); wipe7(nums7, 320, 160, DH7); words7 = whole(1024 * 136); wipe7(words7, 1024, 512, 136); cur7 = whole(1024);
	blt_wait(); BLT_COLOR = 0xFFFFF29A; BLT_DST = cur7; BLT_DSTRIDE = 32; BLT_W = 16; BLT_H = 26; BLT_CMD = BLT_FILL; blt_wait();
	inks7(0xFFFFFF, 0xFFE03A, 0x00001A, 10, 52, DH7, 13); for (int k = 0; k < 10; k++) glyph(digit7 + (uint32_t)k * DW7 * DH7 * 2, DW7 * 2, p7_digits + k * DW7 * DH7 / 2, DW7, DH7, (const uint16_t (*)[16])ink7);
	inks7(0xFFF6C0, 0xFFB428, 0x00001A, 4, 36, BH7, 12); glyph(badge7, BW7 * 2, p7_badge, BW7, BH7, (const uint16_t (*)[16])ink7);
	star7 = whole(8 * 2048); vram_at(star7); volatile uint16_t *d = (volatile uint16_t *)VRAM(star7);     /* 8 steps of a glint; not over the edge of its ball: a sprite over a clear place of a window shows black */
	for (int k = 0; k < 8; k++) for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
		int u = 2 * x - 31, v = 2 * y - 31, bx = u - 13, by = v - 17, a; u = u < 0 ? -u : u; v = v < 0 ? -v : v;
		a = 420 / (12 + u * v + 2 * (u + v)) - 5; if (u + v > 30 || bx * bx + by * by > 31 * 31) a = 0; if (a > 15) a = 15;
		a = a * k / 7; *d++ = a > 0 ? argb4(0xFFFFFF, a) : 0;
	}
}

/* ---------------------------------------------------------------- the curves: -16384..16384 both ways, down is more */
static int32_t sine(uint32_t a)              /* 65536 a turn, between the steps of the table too */
{
	uint32_t k = a >> 6; int32_t s = S(k); return s + (M((int16_t)(S(k + 1) - s), (int16_t)(a & 63)) >> 6);
}
static int32_t abs7(int32_t a) { return a < 0 ? -a : a; }
static int32_t cube(int32_t s) { return M((int16_t)(M((int16_t)s, (int16_t)s) >> 14), (int16_t)s) >> 14; }
static int32_t roof(uint32_t a) { a &= 65535; if (a > 32768) a = 65536 - a; return 16384 - (int32_t)a; }      /* a cosine of straight lines */
static void place(int curve, uint32_t i, int *x2, int *y2)           /* the ball i in halves of a pixel */
{
	uint32_t a = i * TURNX, b = i * TURNY; int32_t x, y;
	switch (curve) {
	default: x = sine(a); y = sine(b + 16384); break;
	case 1: x = cube(sine(a)); y = cube(sine(b + 16384)); break;
	case 2: x = sine(a); y = 2 * abs7(sine(b + 16384)) - 16384; break;
	case 3: x = sine(a); y = sine(2 * b); break;
	case 4: x = 2 * abs7(sine(a >> 1)) - 16384; y = 2 * abs7(sine((b >> 1) + 16384)) - 16384; break;
	case 5: x = roof(a); y = sine(b); break;
	case 6: x = roof(2 * a - 16384); y = -roof(b); break;
	}
	*x2 = 2 * CX7 + (int)((M((int16_t)x, 2 * AX7) + 8192) >> 14); *y2 = 2 * CY7 + (int)((M((int16_t)y, 2 * AY7) + 8192) >> 14);
}
static void put_ball(uint32_t pg, int curve, uint32_t i)
{
	int x2, y2; place(curve, i, &x2, &y2);
	int x = (x2 >> 1) - PIC7 / 2 - PX7, y = (y2 >> 1) - PIC7 / 2 - PY7;
	/* the shadow, only where there is no ball: such a pixel has no colour. It is right of the ball and lower */
	uint32_t at = pg + (uint32_t)M((int16_t)(y + 12), PSTR) + (uint32_t)(x + 7) * 2; vram_at(at);
	const uint8_t *s = p7_shade; volatile uint16_t *d = (volatile uint16_t *)VRAM(at);
	for (int k = SHADE7; k--; d += PSTR / 2 - SHADE7) for (int n = SHADE7; n--; d++) { uint16_t v = (uint16_t)(*s++ << 12); if (v) { uint16_t w = *d; if (!(w & 0xFFF) && w < v) *d = v; } }
	int ink = (int)(i / INK_T % INKS7), half = (y2 & 1) << 1 | (x2 & 1);
	blt_wait();
	BLT_SRC = ball7[ink] + (uint32_t)half * (PIC7 * PIC7 * 2); BLT_DST = pg + (uint32_t)M((int16_t)y, PSTR) + (uint32_t)x * 2;
	BLT_SSTRIDE = PIC7 * 2; BLT_DSTRIDE = PSTR; BLT_W = PIC7; BLT_H = PIC7; BLT_KEY = 0; BLT_CMD = BLT_COPY_KEY;
	/* its edge: over a ball the two are mixed and it stays solid, over the clear or a shadow it is as solid as it is */
	at = pg + (uint32_t)M((int16_t)y, PSTR) + (uint32_t)x * 2; vram_at(at); d = (volatile uint16_t *)VRAM(at);
	const uint16_t *e = rim7[ink][half]; const int16_t *o = rim_at[half];
	for (int n = rims[half]; n--; ) {
		volatile uint16_t *q = d + *o++; uint16_t c = *e++, w = *q; int a = c >> 12, u = 15 - a, v = w >> 12;
		if (v == 15) c = (uint16_t)(0xF000 | ((M(c >> 8 & 15, a) + M(w >> 8 & 15, u) + 7) * 17 >> 8) << 8 | ((M(c >> 4 & 15, a) + M(w >> 4 & 15, u) + 7) * 17 >> 8) << 4 | ((M(c & 15, a) + M(w & 15, u) + 7) * 17 >> 8));
		else if (v) { v = a + (int)(M(v, u) >> 4); c = (uint16_t)((v > 14 ? 14 : v) << 12 | (c & 0xFFF)); }
		*q = c;
	}
}

/* ---------------------------------------------------------------- the words: a letter a frame of 50 Hz, 256 frames to read, gone */
static int tp, tc, tw, tacc;                 /* the page, its next letter, waiting */
static void words(void)
{
	int a = 255;
	if (tc < 128) {
		for (tacc += 829; tacc >= 1000 && tc < 128; tacc -= 1000, tc++) {
			int c = p7_text[tp * 128 + tc]; if (c) glyph(words7 + (uint32_t)(tc >> 5) * 32 * 1024 + (uint32_t)(tc & 31) * PITCH7 * 2, 1024, p7_font + (c - 1) * FW7 * FH7 / 2, FW7, FH7, (const uint16_t (*)[16])ink7);
		}
		tw = 0;
	} else if (++tw > 309) {
		a = 255 - (tw - 309) * 10;
		if (a < 0) { a = 0; if (tw == 336) wipe7(words7, 1024, 512, 136); if (tw > 338) { tc = 0; tacc = 0; if (++tp == PAGES7) tp = 0; } }
	}
	int c = tc < 128 ? tc : 127;
	win(1, TX7, TY7, 484, 136, words7, 1024, (uint16_t)(WIN_EN | WIN_ARGB4444 | WIN_ALPHA(a)));
	win(0, TX7 + (c & 31) * PITCH7, TY7 + (c >> 5) * 32 + 3, 14, 25, cur7, 32, (uint16_t)(tc < 128 ? WIN_EN | WIN_RGB565 | WIN_ALPHA(255) : 0));
}
static int shown7[4];
static void count7(int n)
{
	for (int k = 3; k >= 0; k--) {
		int q = n / 10, c = n - q * 10; n = q; if (shown7[k] == c) continue;
		shown7[k] = c; blt_wait(); BLT_SRC = digit7 + (uint32_t)c * DW7 * DH7 * 2 + 4; BLT_DST = nums7 + (uint32_t)k * 70; BLT_SSTRIDE = DW7 * 2; BLT_DSTRIDE = 320; BLT_W = 35; BLT_H = DH7; BLT_CMD = BLT_COPY;
	}
}

void part7(void)
{
	uint32_t from = SYS_US;
	loader(7);
	seed7 = 19920; for (int k = 0; k < PGS; k++) { page7[k] = whole(PSTR * PH7); wipe7(page7[k], PSTR, PSTR / 2, PH7); }
	if (!blue()) { for (uint32_t t = SYS_US; SYS_US - t < 3000000; ) if (keys()) break; return; }
	uint32_t t1 = SYS_US; balls(); uint32_t t2 = SYS_US; small7();
	if (DIAG) printf("made: the blue %lu, the balls %lu, the rest %lu\n", (unsigned long)(t1 - from), (unsigned long)(t2 - t1), (unsigned long)(SYS_US - t2));
	inks7(0xFFF8C4, 0xFFE884, 0x00001F, 6, 24, FH7, 14);
	for (int k = 0; k < 4; k++) shown7[k] = -1;
	count7(0); blt_wait();
	while (SYS_US - from < 2500000) if (keys()) break;
	int t = 0, step = 0, late = 0, bar_was = 0, curve = 0, gone = 0, b = 0; uint32_t most = 0, i = 0; tp = tc = tw = tacc = 0;
	struct { uint32_t i; int t; } glint[3] = { { 0, 0 }, { 0, -40 }, { 0, -80 } };
	light(0);
	while (VID_LINE & 0x8000) ;
	while (!(VID_LINE & 0x8000)) ;
	VID_WIN[0].ctrl = 0; VID_WIN[1].ctrl = 0;
	song_start(song7, 1);
	uint32_t at = SYS_US, last = at;
	for (;; t++) {
		pal256(pal7);                        /* still in the blanking */
		while (last - at >= STEP7_US) { at += STEP7_US; if (++step == BARS7 * 16) step = 0; }
		if ((step >> 4) != bar_was) {
			if (late || DIAG) printf("bar %d: %lu us, late %d, curve %d ball %lu\n", bar_was, (unsigned long)most, late, curve, (unsigned long)i);
			bar_was = step >> 4; most = 0; late = 0;
		}
		int a = t < 64 ? t * 4 : 255;
		win(5, 0, 0, 800, 600, blue7, 800, (uint16_t)(WIN_EN | WIN_CLUT8 | WIN_ALPHA(a)));
		a = t < 64 ? 0 : t < 96 ? (t - 64) * 8 : 255;       /* after the blue: only one layer is seen under a clear one */
		win(3, 728, 26, BW7, BH7, badge7, BW7 * 2, (uint16_t)(a ? WIN_EN | WIN_ARGB4444 | WIN_ALPHA(a) : 0));
		win(2, NUMX, NUMY, 142, DH7, nums7, 320, (uint16_t)(a ? WIN_EN | WIN_ARGB4444 | WIN_ALPHA(a) : 0));
		int see = 255, x2, y2, soft = 7;
		if (gone) { see = gone < FADE7 ? 255 - gone * 255 / FADE7 : 0; soft = see >> 5; }
		win(4, PX7, PY7, PW7, PH7, page7[b], PSTR, (uint16_t)(WIN_EN | WIN_ARGB4444 | WIN_ALPHA(see)));
		if (t >= 64) {
			words();
			if (!gone) {
				put_ball(page7[(b + 2) % PGS], curve, i);
				if (++i % PGS == 0) count7((int)(i / PGS));
				if (i == MOST7 * PGS) gone = 1;
			}
			for (int k = 0; k < 3; k++) {    /* a glint sits on a ball and runs with it: the page b has the balls i - 3, i - 8.. now */
				int g = glint[k].t++; if (g == 0) { if (i < 40 || gone) { glint[k].t = -10; } else glint[k].i = i - 3 - 5 * rnd7(i < 300 ? i / 5 : 60); }
				int l = g < 0 ? 0 : g < 28 ? g / 4 : g < 56 ? (55 - g) / 4 : 0; if (l > soft) l = soft;
				if (l) { place(curve, glint[k].i + (uint32_t)g, &x2, &y2); VID_SPR[k].base = star7 + (uint32_t)l * 2048; VID_SPR[k].x = (int16_t)((x2 >> 1) - 22); VID_SPR[k].y = (int16_t)((y2 >> 1) - 24); }
				VID_SPR[k].ctrl = l != 0; if (g >= 60) glint[k].t = -(int)rnd7(70) - 10;
			}
			if (gone && ++gone > FADE7 + 2) {           /* all five are wiped, half a page a frame, then the next curve begins */
				int k = gone - FADE7 - 3; if (k < PGS * 2) wipe7(page7[k >> 1] + (k & 1 ? PSTR * (PH7 / 2) : 0), PSTR, PSTR / 2, PH7 / 2);
				else { gone = 0; i = 0; if (++curve == CURVES) curve = 0; count7(0); }
			}
		}
		if (++b == PGS) b = 0;
		light(t);
		blt_wait();
		{ uint32_t now = SYS_US; if (now - last > most) most = now - last; }
		while (VID_LINE & 0x8000) ;
		while (!(VID_LINE & 0x8000)) ;
		uint32_t now = SYS_US;
		if (now - last > 25000) { lost++; late++; }
		last = now;
		int k = keys();
		if (k == 1) break;
		if (k == 2 && t > 64 && !gone && i > 10) gone = 1;
	}
	blt_wait();
}
