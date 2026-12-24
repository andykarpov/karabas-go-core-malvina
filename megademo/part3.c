/* Shick, part 3 (Shock Megademo: "WE ARE THE CHAMPIONS OF THE WORLD"): the letters E S I lean from side to side; under them a
 * line of dots runs along a band that turns as it goes, and the dots take their colour from the height they are at.
 *
 * The leaning logo is ready pictures: the period is 77 frames, the lean is a sine, so 39 of them are enough and each is exact
 * (tools/mkart3.py: the logo four times, a quarter of a pixel apart; a picture is made of its lines by the blitter). The balls
 * are drawn each frame, back to front, into the buffer that is not on the screen; before that the ground comes back under those
 * of two frames ago. The music goes by the timer. */
#include <stdio.h>
#include "mega.h"
#include "part1.h"
#include "part3.h"

#define TURN 77                              /* frames: 1.28 s, as there */
#define LEANS 39
#define LEFT 132                             /* the lean's room on both sides */
#define FW 760                               /* a picture of the logo */
#define FRAME ((uint32_t)FW * 2 * LH)
#define HUES 64
#define CELL 28                              /* between the dots, across */
#define RUN 2245                             /* 1/256 of a pixel a frame: 3.125 letters of 6 columns a second */
#define BALL ((uint32_t)BOX * BOX * 2)
#define LINE_PX ((uint32_t)(CHARS * 6 + 30) * CELL)     /* 5 letters of nothing first: it comes in from the right */
#define MOST 240
#ifdef FROM                                  /* (the core's model is slow: one lean, 8 colours, a plain ground) */
#define SPARSE 8
#define LEANED 1
#else
#define SPARSE 1
#define LEANED LEANS
#endif
#define STARS 60

static uint32_t ground, page[2], lean, ball, glint;
static uint32_t row_at[600];
static uint8_t hue_at[600];
static uint16_t phase[TURN];
static uint32_t under[2][MOST]; static uint8_t wide[2][MOST]; static int unders[2];
static struct { uint32_t at; uint16_t c; uint8_t turn; } star[STARS];
static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
static uint32_t seed = 1992;
static int rnd(int n) { seed = seed * 1664525u + 1013904223u; return (int)((seed >> 16) * (uint32_t)n >> 16); }

/* ---------------------------------------------------------------- made once */
static uint16_t to16(uint32_t c, int d)
{
	int r = (int)(c >> 16 & 255) + (d >> 1), g = (int)(c >> 8 & 255) + (d >> 2), b = (int)(c & 255) + (d >> 1);
	if (r > 255) r = 255;
	if (g > 255) g = 255;
	if (b > 255) b = 255;
	return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | b >> 3);
}
static void make_ground(void)                /* light in the middle, stars */
{
	static uint16_t col[4][4][256], fx[800];
	for (int i = 0; i < 256; i++) {              /* i: the square of the distance */
		uint32_t c = i < 96 ? mix(0x1F3272, 0x0C1238, i * 8 / 3) : i < 224 ? mix(0x0C1238, 0x03040F, (i - 96) * 2) : 0x03040F;
		for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) col[y][x][i] = to16(c, bayer[y][x]);
	}
	for (int x = 0; x < 800; x++) fx[x] = (uint16_t)((uint32_t)((x - 400) * (x - 400)) * 51 >> 8);
	for (int y = 0; y < 600; y += SPARSE) {
		uint16_t fy = (uint16_t)((uint32_t)((y - 330) * (y - 330)) * 78 >> 8);
		const uint16_t *a = col[y & 3][0], *b = col[y & 3][1], *c = col[y & 3][2], *e = col[y & 3][3], *f = fx;
		vram_at(ground + row_at[y]);
		volatile uint16_t *d = (volatile uint16_t *)VRAM(ground + row_at[y]);
		for (int x = 0; x < 200; x++, f += 4) {
			*d++ = a[(uint16_t)(f[0] + fy) >> 8]; *d++ = b[(uint16_t)(f[1] + fy) >> 8];
			*d++ = c[(uint16_t)(f[2] + fy) >> 8]; *d++ = e[(uint16_t)(f[3] + fy) >> 8];
		}
	}
	for (int i = 0; i < 170; i++) {
		int y = 2 + rnd(596), v = 60 + rnd(150);
		uint32_t at = ground + row_at[y] + (uint32_t)(2 + rnd(796)) * 2;
		vram_at(at);
		volatile uint16_t *d = (volatile uint16_t *)VRAM(at);
		d[0] = to16((uint32_t)v << 16 | (uint32_t)v << 8 | (uint32_t)(v + 40), 0);
		if (i % 5 == 0) { d[-1] = d[1] = d[-800] = d[800] = to16(0x4A5A90, 0); d[0] = 0xFFFF; }
		if (i < STARS) {                         /* these twinkle: only above the balls */
			y = 2 + rnd(190); star[i].at = row_at[y] + (uint32_t)(2 + rnd(796)) * 2; star[i].turn = (uint8_t)rnd(256);
			vram_at(ground + star[i].at); star[i].c = *(volatile uint16_t *)VRAM(ground + star[i].at);
		}
	}
	blt_wait();
	for (int i = 0; i < 2; i++) { BLT_SRC = ground; BLT_DST = page[i]; BLT_SSTRIDE = BLT_DSTRIDE = 1600; BLT_W = 800; BLT_H = 600; BLT_CMD = BLT_COPY; blt_wait(); }
}
static uint32_t metal(int y)                 /* y 0..LTALL */
{
	static const uint32_t c[6] = { 0xF4FBFF, 0x7FB4E8, 0x1C3F86, 0xE8F4FF, 0x5A8AC8, 0x5A8AC8 };
	int p = y < 0 ? 0 : y * 1024 / LTALL;
	return p >= 1024 ? c[4] : mix(c[p >> 8], c[(p >> 8) + 1], p & 255);
}
static void make_logo(void)
{
	uint32_t from = whole((uint32_t)LW * 2 * LH * 4);
	blt_wait();
	BLT_COLOR = 0xFF000000; BLT_DST = from; BLT_DSTRIDE = LW * 2; BLT_W = LW; BLT_H = LH * 4; BLT_CMD = BLT_FILL; blt_wait();
	static uint16_t c[4][64];
	for (int y = 0; y < LH; y++) {
		uint32_t m = metal(y - LTOP);
		for (int l = y ? 48 : 1; l < 64; l++) {  /* the glow and the edges are the same on each line */
			int f = (l & 15) * 17;
			uint32_t v = l < 16 ? 0x3F7AF0 : l < 32 ? mix(0x24488F, 0x0A1430, f) : l < 48 ? mix(0x0A1430, 0xFFFFFF, f) : mix(0xFFFFFF, m, f);
			for (int d = 0; d < 4; d++) c[d][l] = argb4(v, 0);
			if (l >= 48) for (int d = 0; d < 4; d++) {       /* the metal's shades are dithered */
				int e = bayer[y & 3][d], q = 0;
				for (int s = 16; s >= 0; s -= 8) { int n = ((int)(v >> s & 255) * 15 + e * 16 + 8) >> 8; q = q << 4 | (n > 15 ? 15 : n); }
				c[d][l] = (uint16_t)q;
			}
			int a = l < 16 ? l : l < 32 ? 9 + ((l & 15) * 6 + 7) / 15 : 15;
			for (int d = 0; d < 4; d++) c[d][l] |= (uint16_t)(a << 12);
		}
		for (int k = 0; k < 4; k++) {
			const uint8_t *s = p3_logo + p3_row[k][y];
			uint32_t at = from + (uint32_t)(k * LH + y) * (LW * 2);
			vram_at(at);
			volatile uint16_t *d = (volatile uint16_t *)VRAM(at);
			for (int x = 0; x < LW; s += 2) {
				int n = s[0], l = s[1];
				x += n;
				if (!l) { d += n; continue; }        /* (the blitter has cleared it) */
				for (; n && ((uint32_t)d & 6); n--, d++) *d = c[(uint32_t)d >> 1 & 3][l];
				uint32_t p = (uint32_t)c[0][l] << 16 | c[1][l], q = (uint32_t)c[2][l] << 16 | c[3][l];
				for (; n > 3; n -= 4, d += 4) { *(volatile uint32_t *)d = p; *(volatile uint32_t *)(d + 2) = q; }
				for (; n; n--, d++) *d = c[(uint32_t)d >> 1 & 3][l];
			}
		}
	}
	blt_wait();
	BLT_COLOR = 0xFF000000; BLT_DSTRIDE = FW * 2; BLT_W = FW; BLT_H = LH;
	for (int i = 0; i < LEANED; i++) { BLT_DST = lean + FRAME * (uint32_t)i; BLT_CMD = BLT_FILL; blt_wait(); }
	BLT_SSTRIDE = LW * 2; BLT_W = LW; BLT_H = 1;
	for (int i = 0; i < LEANED; i++) {
		int f = i < 20 ? i : i + 19, s = (int)SIN(((uint32_t)(4 * f + 1) * 1024 / TURN + 2) >> 2);     /* sin(f + 1/4): 0..19 rise, 39..57 fall */
		uint32_t to = lean + FRAME * (uint32_t)i;
		for (int y = 0; y < LH; y++, to += FW * 2) {
			int q = (464 - (y - LTOP) * 412 / LTALL) * s >> 14;          /* quarters: 116 pixels at the top, 13 at the foot */
			q += LEFT * 4;
			while (BLT_STATUS & 1) ;
			BLT_SRC = from + (uint32_t)((q & 3) * LH + y) * (LW * 2); BLT_DST = to + (uint32_t)(q >> 2) * 2; BLT_CMD = BLT_COPY;
		}
	}
	blt_wait();
}
static uint32_t picture(int f)               /* f 0..76: the sine is the same on its way back */
{
	int i = f < 20 ? f : f < 39 ? 38 - f : f < 58 ? f - 19 : 115 - f - 19;
	return lean + FRAME * (uint32_t)(i % LEANED);
}
static void make_balls(void)
{
	static const uint32_t c[8] = { 0xFFFFFF, 0xFFE21A, 0x3AFFA0, 0x35D0FF, 0x6A7CFF, 0xD85AFF, 0xFF5A90, 0xFFFFFF };
	for (int h = 0; h < HUES; h += SPARSE) {
		uint16_t m[MATS]; int p = h * 7 * 4;     /* 256 a colour */
		uint32_t own = mix(c[p >> 8], c[(p >> 8) + 1], p & 255);
		for (int i = 0; i < MATS; i++) m[i] = argb4(mix(mix(0, own, p3_mat[i][0] + 1), 0xFFFFFF, p3_mat[i][1] + (p3_mat[i][1] >> 7)), 0);
		for (int s = 0; s < SIZES; s++) {
			uint32_t at = ball + (uint32_t)(h * SIZES + s) * BALL;
			const uint8_t *q = p3_ball[s][0];
			vram_at(at);
			volatile uint16_t *d = (volatile uint16_t *)VRAM(at);
			for (int i = 0; i < BOX * BOX; i++, q += 2) *d++ = q[0] ? (uint16_t)(q[0] << 12 | m[q[1]]) : 0;
		}
	}
	for (int y = 0; y < 600; y++) hue_at[y] = (uint8_t)((uint32_t)(y + 154 * 4 - 224) * HUES / 154 % HUES / SPARSE * SPARSE);     /* white at the top of the wave */
	for (int i = 0; i < TURN; i++) phase[i] = (uint16_t)(i * 1024 / TURN);
}

/* ---------------------------------------------------------------- a frame */
static void draw(int b, int f, uint32_t sx)
{
	uint32_t to = page[b];
	int n = unders[b];
	blt_wait();
	BLT_SSTRIDE = BLT_DSTRIDE = 1600;
	for (int i = 0; i < n; i++) {
		uint32_t o = under[b][i]; uint16_t w = wide[b][i];
		while (BLT_STATUS & 1) ;
		BLT_SRC = ground + o; BLT_DST = to + o; BLT_W = w; BLT_H = w; BLT_CMD = BLT_COPY;
	}
	n = 0;
	blt_wait();
	BLT_SSTRIDE = BOX * 2;
	uint16_t col = (uint16_t)(sx / CELL);        /* the first column on the screen */
	int x = -(int)(sx - (uint32_t)col * CELL), ph = phase[f];
	int ch = col / 6 - 5; uint16_t in = (uint16_t)(col % 6);
	for (; x < 800; x += CELL) {
		if (ch >= 0 && ch < CHARS && in < 5) {
			uint8_t bits = p3_font[p3_text[ch]][in];
			if (bits) {
				int a = ph + (int)((uint16_t)x * (uint16_t)111 >> 8);        /* 0.34 of a turn on the screen's width */
				if (x < 0) a = ph - (int)((uint16_t)-x * (uint16_t)111 >> 8);
				int16_t s1 = sin1k[(a - 74) & 1023], s2 = sin1k[(a + 214) & 1023];
				int y = (338 << 8) + ((int32_t)s1 * (int16_t)116 >> 6);      /* 1/256: the top dot */
				int st = (14 << 8) + ((int32_t)s2 * (int16_t)15 >> 7);       /* from dot to dot: 6.5..21.5 */
				int sz = (int)((int32_t)(st - 1664) * 5 >> 11);              /* the wider the bigger */
				sz = sz < 0 ? 0 : sz > 9 ? 9 : sz;
				int w = sz + 19, h2 = w >> 1, px = x + 14 - h2;
				for (; bits; bits >>= 1, y += st) {
					if (!(bits & 1)) continue;
					int cy = y >> 8, X = px, W = w, skip = 0;
					if (X < 0) { skip = -X; W += X; X = 0; }
					if (X + W > 800) W = 800 - X;
					if (W <= 0 || n >= MOST) continue;
					uint32_t o = row_at[cy - h2] + (uint32_t)(X * 2);
					uint32_t src = ball + (uint32_t)(uint16_t)(hue_at[cy] * SIZES + sz) * (uint16_t)BALL + (uint32_t)(skip * 2);
					under[b][n] = o; wide[b][n++] = (uint8_t)w;
					while (BLT_STATUS & 1) ;
					BLT_SRC = src; BLT_DST = to + o; BLT_W = (uint16_t)W; BLT_H = (uint16_t)w; BLT_CMD = BLT_BLEND;
				}
			}
		}
		if (++in == 6) { in = 0; ch++; }
	}
	unders[b] = n;
}
static void twinkle(int i)
{
	int v = 110 + (int)(SIN(star[i].turn * 4) * 100 >> 14);
	star[i].turn = (uint8_t)(star[i].turn + 21 + (i & 15));
	uint16_t c = v < 40 ? star[i].c : to16((uint32_t)v << 16 | (uint32_t)v << 8 | (uint32_t)(v + 45), 0);
	for (int b = 0; b < 2; b++) { vram_at(page[b] + star[i].at); *(volatile uint16_t *)VRAM(page[b] + star[i].at) = c; }
}

void part3(void)
{
	/* where the metal flashes: in the logo's upright picture; its line; when */
	static const struct { int16_t x, y, at; } spot[3] = { { 21, 15, 0 }, { 387, 15, 70 }, { 229, 129, 140 } };
	uint32_t from = SYS_US;
	loader(3);
	for (int y = 0; y < 600; y++) row_at[y] = (uint32_t)y * 1600;
	ground = whole(1600 * 600); page[0] = whole(1600 * 600); page[1] = whole(1600 * 600);
	ball = whole(BALL * HUES * SIZES); glint = whole(8 * 2048);
	lean = mv_vram_alloc(FRAME * LEANS);
	if (!lean) { printf("megademo: no video memory for the logo\n"); leave(); }
#ifdef STAT
#define STEP(f) do { uint32_t a_ = SYS_US; f(); printf("%s %lu us\n", #f, (unsigned long)(SYS_US - a_)); } while (0)
#else
#define STEP(f) f()
#endif
	STEP(make_ground); STEP(make_logo); STEP(make_balls);
	vram_at(glint);
	volatile uint16_t *d = (volatile uint16_t *)VRAM(glint);
	for (int i = 0; i < 8 * 512; i++) { *d++ = (uint16_t)((p1_glint[i] & 0xF0) << 8 | 0xFFF); *d++ = (uint16_t)(p1_glint[i] << 12 | 0xFFF); }
#ifdef STAT
	printf("part 3 made in %lu us\n", (unsigned long)(SYS_US - from));
#endif
#ifdef FROM
	uint32_t sx = 60000;                     /* (for the core's model: at once in the thick of it) */
	int t = 460;
#else
	while (SYS_US - from < 2500000) if (keys()) break;
	uint32_t sx = 0;
	int t = 0;
#endif
	int f = t % TURN, b = 0; uint32_t frac = 0, last;
	unders[0] = unders[1] = 0;
	song_start(song3, 1);
	while (VID_LINE & 0x8000) ;
	while (!(VID_LINE & 0x8000)) ;
	last = SYS_US;
	for (;; t++) {
		uint32_t u0 = SYS_US;
		(void)u0;
		b ^= 1;
		int run = t >= 442;                      /* the line comes 7.2 s after the logo, and in from the right */
		if (run) {
			draw(b, f, sx);
			frac += RUN; sx += frac >> 8; frac &= 255;
			if (sx >= LINE_PX) sx = 0;
		}
		for (int i = 0; i < 3; i++) twinkle((t * 3 + i) % STARS);
		blt_wait();
#ifdef STAT
		static uint32_t sum, top; u0 = SYS_US - u0; sum += u0; if (u0 > top) top = u0;
		if (t % STAT == STAT - 1) { printf("stat: %d: %lu us, at most %lu, balls %d, late %lu\n", t, (unsigned long)(sum / STAT), (unsigned long)top, unders[b], (unsigned long)lost); sum = top = 0; }
#endif
#if defined STAT && defined FROM
		if (t == 466) printf("EMU SHOTS 2 build/c\n");
#endif
		while (VID_LINE & 0x8000) ;              /* (the work ended before the blanking did) */
		while (!(VID_LINE & 0x8000)) ;
		uint32_t now = SYS_US;
		if (now - last > 25000) lost++;
		last = now;
		win(7, 0, 0, 800, 600, page[b], 1600, WIN_EN | WIN_RGB565 | WIN_ALPHA(255));
		int drop = t < 48 ? (48 - t) * (48 - t) / 11 : 0;
		win(0, 400 - LEFT - LW / 2, 45 - drop, FW, LH, picture(f), FW * 2, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255));
		if (t == 0) win(1, 0, 0, 0, 0, glint, 0, 0);
		int s = (int)SIN(((uint32_t)(4 * f + 1) * 1024 / TURN + 2) >> 2);
		for (int i = 0; i < 3; i++) {
			int k = (t + spot[i].at) % 211;
			if (k > 31 || drop) { VID_SPR[i].ctrl = 0; continue; }
			k = k < 16 ? k >> 1 : (31 - k) >> 1;
			VID_SPR[i].base = glint + (uint32_t)k * 2048;
			VID_SPR[i].x = (int16_t)(400 - LW / 2 + spot[i].x - 16 + ((116 - (spot[i].y - LTOP) * 103 / LTALL) * s >> 14));
			VID_SPR[i].y = (int16_t)(45 + spot[i].y - 16);
			VID_SPR[i].ctrl = 1;
		}
		if (++f == TURN) f = 0;
		if (keys()) break;
	}
}
