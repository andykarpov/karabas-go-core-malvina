/* Part 4: "endless" bobs. The old trick: eight screens shown round and round, and in each frame BOBS balls put into the
 * one that is shown next, a step further on their way. Nothing is ever wiped, so every ball ever put moves. The counter
 * is honest: balls put into the screen on show (an eighth of all), and balls the blitter has really finished in a frame. At the end the circle slows down. */
#include "demo.h"
#include "part3.h"
#include "finale.h"
#include "art/song.h"

#define PAGES 8
#define BOBS 32
#define FIGS 3
#define B 32                             /* a ball: 32 x 32, RGB565, KEY around it */
#define KEY 0xF81F
#define STRIDE 1600
#define BAR_H 44
#define BAR_Y 540
#define BAR_BG 0x9013                    /* ARGB4444: dark blue, 9/15 */
#define DIG_W 20
#define GROUND_N 16                      /* lines of the next figure's screens made clean in a frame */
#ifdef TEST
#ifndef FIG_T
#define FIG_T 7
#endif
#define FADE 2
#define SLOW 2
#define TURNS 4
#else
#define FIG_T (BOBS_FRAMES / FIGS)
#define FADE 30
#define SLOW 25
#define TURNS 24
#endif

extern const uint8_t bob_ball[1024], bob_text[], bob_digit[];
extern const int16_t bob_sin[1024];
extern const uint16_t bob_lw[];
static uint32_t page[2][PAGES], ground, ball, bar[2], label[3], digit;
static const uint16_t *lw;               /* the labels' widths in the language */
static uint32_t blits;                   /* balls the blitter has finished */

static void blt_wait(void) { while (BLT_STATUS & 1) ; }
static uint32_t need(uint32_t n)
{
	uint32_t a = mv_vram_alloc(n);
	if (!a) { VID_BACKCOL = 0xFF0000; lost += 100000; leave(); }
	return a;
}
static int sn(int a, int k) { return ((int32_t)bob_sin[a & 1023] * k) >> 14; }

/* a figure: ball k of BOBS at the moment t; the turns are 1024 to a circle */
typedef struct { int16_t ax, fx, px, bx, gx, qx, ay, fy, py, by, gy, qy; } fig_t;
static const fig_t fig[FIGS] = {
	{ 250, 5, 32, 120, -7, 64,   150, 5, 32, 85, 9, 96 },
	{ 190, 6, 128, 180, 2, 32,   130, 6, 128, 115, 3, 32 },
	{ 370, 3, 32, 0, 0, 0,   170, 4, 64, 65, 11, 32 },
};
static void place(const fig_t *f, int t, int k, int *x, int *y)
{
	*x = 384 + sn(f->fx * t + f->px * k, f->ax) + sn(f->gx * t + f->qx * k, f->bx);
	*y = 256 + sn(f->fy * t + f->py * k + 256, f->ay) + sn(f->gy * t + f->qy * k + 256, f->by);
}

static void cells(uint32_t to, const uint8_t *s, int n)      /* 4 bits a pixel -> white on the bar's ground */
{
	static uint16_t c[16];
	vram_at(to);
	volatile uint16_t *d = (volatile uint16_t *)VRAM(to);
	if (!c[0]) for (int a = 0; a < 16; a++) c[a] = (uint16_t)((9 + a * 6 / 15) << 12 | a << 8 | (1 + a * 14 / 15) << 4 | (3 + a * 12 / 15));
	for (; n > 0; n -= 2, s++) { *d++ = c[*s >> 4]; *d++ = c[*s & 15]; }
}
static void one_ball(int h)
{
	static const uint8_t hue[8][3] = { {255,60,70}, {255,140,30}, {250,215,50}, {90,220,80}, {40,210,200}, {70,140,255}, {150,90,255}, {255,90,190} };
	uint16_t ramp[32];
	ramp[0] = KEY;
	for (int i = 1; i < 32; i++) {           /* black, the colour at 22, white at 31 */
		int c[3];
		for (int q = 0; q < 3; q++) c[q] = i < 22 ? hue[h][q] * i / 22 : hue[h][q] + (255 - hue[h][q]) * (i - 22) / 9;
		ramp[i] = (uint16_t)(c[0] >> 3 << 11 | c[1] >> 2 << 5 | c[2] >> 3);
	}
	vram_at(ball);
	volatile uint16_t *d = (volatile uint16_t *)VRAM(ball + (uint32_t)h * (B * B * 2));
	for (int i = 0; i < B * B; i++) *d++ = ramp[bob_ball[i]];
}
#define CELLS 1024                       /* pixels a step */
#define BAND 75                          /* lines a step */
int bobs_step(void)                      /* what the part needs, a piece a frame while the tunnel runs; 0: all done */
{
	static int st, i;
	static const uint8_t *t;
	if (BLT_STATUS & 1) return 1;
	if (st == 0) {
		lw = bob_lw + en * 3;
		for (int s = 0; s < 2; s++) for (int p = 0; p < PAGES; p++) page[s][p] = need(STRIDE * 600);
		ground = need(STRIDE * 600);
		ball = need(8 * B * B * 2);
		for (int k = 0; k < 2; k++) bar[k] = need(STRIDE * BAR_H);
		for (int k = 0; k < 3; k++) label[k] = whole((uint32_t)lw[k] * BAR_H * 2);
		digit = whole(10 * DIG_W * BAR_H * 2);
		t = bob_text + (en ? (uint32_t)(bob_lw[0] + bob_lw[1] + bob_lw[2]) * BAR_H / 2 : 0); st = 1;
	} else if (st <= 4) {                    /* the three labels, the digits */
		int all = st < 4 ? lw[st - 1] * BAR_H : 10 * DIG_W * BAR_H, n = all - i < CELLS ? all - i : CELLS;
		cells((st < 4 ? label[st - 1] : digit) + (uint32_t)i * 2, (st < 4 ? t : bob_digit) + i / 2, n);
		if ((i += n) == all) { if (st < 4) t += all / 2; i = 0; st++; }
	} else if (st == 5) {
		one_ball(i);
		if (++i == 8) { i = 0; st = 6; }
	} else if (st == 6) {
		BLT_DST = ground; BLT_DSTRIDE = STRIDE; BLT_W = 800; BLT_H = 600; BLT_COLOR = 0xFF02020C; BLT_COLOR2 = 0xFF1C1040; BLT_CMD = BLT_GRADV;
		st = 7;
	} else if (st == 7) {
		uint32_t o = (uint32_t)(i % (600 / BAND)) * BAND * STRIDE;
		BLT_SRC = ground + o; BLT_SSTRIDE = STRIDE; BLT_DST = page[0][i / (600 / BAND)] + o; BLT_DSTRIDE = STRIDE; BLT_W = 800; BLT_H = BAND; BLT_CMD = BLT_COPY;
		if (++i == PAGES * 600 / BAND) st = 8;
	} else return 0;
	return 1;
}

static void put(uint32_t src, int ss, int w, uint32_t dst)   /* a piece of the bar */
{
	blt_wait();
	BLT_SRC = src; BLT_SSTRIDE = (uint16_t)ss; BLT_W = (uint16_t)w; BLT_H = BAR_H; BLT_DST = dst; BLT_DSTRIDE = STRIDE;
	BLT_CMD = BLT_COPY;
}
static void number(uint32_t at, unsigned v, int n)
{
	for (at += (uint32_t)(n - 1) * DIG_W * 2; n--; at -= DIG_W * 2, v /= 10) put(digit + (v % 10) * (DIG_W * BAR_H * 2), DIG_W * 2, DIG_W, at);
}
static void bar_clean(uint32_t b)
{
	blt_wait();                              /* the words as they are: RGB565 of 0x9013 comes back as 0x9013 */
	BLT_COLOR = 0xFF000000u | (uint32_t)(BAR_BG >> 11) << 19 | (uint32_t)(BAR_BG >> 5 & 63) << 10 | (BAR_BG & 31) << 3;
	BLT_DST = b; BLT_DSTRIDE = STRIDE; BLT_W = 800; BLT_H = BAR_H; BLT_CMD = BLT_FILL;
}
static int late;
#ifdef TEST
#include <stdio.h>
static int busy;                         /* the last line a frame's work has reached */
#endif
static void show(uint32_t p, uint32_t b, int a)  /* in the blanking: what the next frame looks like */
{
	if (!(VID_LINE & 0x8000)) while (LINE_NOW < 600) ; else if (LINE_NOW > 620) late = 1;
	VID_WIN[7].base = p; VID_WIN[7].ctrl = WIN_EN | WIN_ALPHA(a);
	VID_WIN[0].base = b; VID_WIN[0].ctrl = b && a == 255 ? WIN_EN | 2 << 1 | WIN_ALPHA(255) : 0;
}

static void spare(void)                  /* the last figure never shows the other eight screens and the ground: the logo's */
{
	logo_mem(page[1][0], ground == page[1][0] + PAGES * STRIDE * 600 ? (PAGES + 1) * STRIDE * 600 : PAGES * STRIDE * 600);
}
void part_bobs(void)
{
#ifdef TEST
	unsigned long most = 0;
	for (int on = 1; on; ) { uint32_t t1 = SYS_US; on = bobs_step(); t1 = SYS_US - t1; if (t1 > most) most = t1; }
	printf("bobs: a step of the preparations: at most %lu lines\n", most * 10 / 264);
#else
	while (bobs_step()) ;
#endif
	logo_first();
	for (int i = 0; i < 2; i++) {
		bar_clean(bar[i]);
		put(label[0], lw[0] * 2, lw[0], bar[i] + 24 * 2);
		put(label[1], lw[1] * 2, lw[1], bar[i] + 436 * 2);
	}
	while (LINE_NOW != 602) ;
	win(7, 0, 0, 800, 600, 0, STRIDE, 0); win(0, 0, BAR_Y, 800, BAR_H, 0, STRIDE, 0);
	int t = 0, last = 0;
	uint32_t was = 0;
	for (int g = 0; g < FIGS; g++) {
		const fig_t *f = &fig[g];
		if (g == FIGS - 1) spare();
		uint32_t wipe = 0;                       /* the other eight screens: made clean meanwhile */
		uint16_t in[PAGES] = { 0 };              /* balls put into each */
		for (int u = 0; u < FIG_T; u++, t++) {
			uint32_t to = page[g & 1][u & (PAGES - 1)], b0 = blits;
			int x, y;
			for (int k = 0; k < BOBS; k++) {
				place(f, u, k, &x, &y);
				uint32_t dst = to + (uint32_t)(y * STRIDE) + (uint32_t)(x * 2);
				blt_wait();
				if (!k) { BLT_SSTRIDE = B * 2; BLT_DSTRIDE = STRIDE; BLT_W = B; BLT_H = B; BLT_KEY = KEY; }
				else blits++;
				BLT_SRC = ball + (uint32_t)(((k >> 2) + (u >> 5)) & 7) * (B * B * 2);
				BLT_DST = dst;
				BLT_CMD = BLT_COPY_KEY;
			}
			blt_wait(); blits++;
			in[u & (PAGES - 1)] += (uint16_t)(blits - b0);
			number(bar[t & 1] + 300 * 2, in[u & (PAGES - 1)], 4);
			number(bar[t & 1] + 700 * 2, (unsigned)last, 3);
			last = (int)(blits - b0);
			if (g + 1 < FIGS && wipe < PAGES * 600) {
				uint32_t o = wipe % 600 * STRIDE;
				int n = 600 - (int)(wipe % 600);
				if (n > GROUND_N) n = GROUND_N;
				blt_wait();
				BLT_SRC = ground + o; BLT_SSTRIDE = STRIDE; BLT_DST = page[~g & 1][wipe / 600] + o; BLT_W = 800; BLT_H = (uint16_t)n; BLT_CMD = BLT_COPY;
				wipe += (uint32_t)n;
			}
			if (!(VID_LINE & 0x8000) && LINE_NOW < 400) floor_line();
			while (!(VID_LINE & 0x8000) && LINE_NOW < 420 && logo_step()) ;
			blt_wait();
#ifdef TEST
			if ((VID_LINE & 0x8000) || LINE_NOW > busy) busy = VID_LINE & 0x8000 ? 600 : LINE_NOW;
#endif
			int a = g || u >= FADE ? 255 : (u + 1) * 255 / (FADE + 1);
			show(to, bar[t & 1], a);
			if (t) music(); else music_part(SONG_BOBS);
			uint32_t now = SYS_FRAME;
			if (t && now - was != 1) lost += now - was - 1;
			was = now;
#ifdef TEST
			if (u == FIG_T - 2) shot(80 + g);
#endif
			while (VID_LINE & 0x8000) ;              /* the window is latched; the screen shown before is free */
			if (keys()) goto out;
		}
	}
	/* the secret: the same eight screens, slower and slower; not a ball more */
	bar_clean(bar[t & 1]);
	put(label[2], lw[2] * 2, lw[2], bar[t & 1] + (800 - lw[2]) / 2 * 2);
	blt_wait();
	for (int i = 0, n = 2; i < TURNS; i++) {
		show(page[(FIGS - 1) & 1][(FIG_T + i) & (PAGES - 1)], bar[t & 1], 255);
		music(); music_turn(i);
#ifdef TEST
		if (i == 3) shot(83);
#endif
		for (int k = 0; k < n; k++) {
			while (VID_LINE & 0x8000) ;
			while (!(VID_LINE & 0x8000)) if (LINE_NOW < 500) logo_step();
			if (keys()) goto out;
		}
		if (n < SLOW) n += 1 + n / 8;
	}
	music_turn(-1);
	for (int a = FADE; a--; ) {
		show(page[(FIGS - 1) & 1][(FIG_T + TURNS - 1) & (PAGES - 1)], 0, a * 255 / FADE);
		while (VID_LINE & 0x8000) ;
	}
out:
	blt_wait();
	spare();
	greet_mem(page[0][0]);                   /* this figure's eight screens: the greetings' */
#ifdef TEST
	printf("bobs: a frame's work ends by line %d of 600\n", busy);
#endif
	lost += (uint32_t)late;
	VID_WIN[7].ctrl = VID_WIN[0].ctrl = 0;
}
