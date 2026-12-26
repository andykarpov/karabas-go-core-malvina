/* Part 6: everything at once, the greetings, and the clocks left. The text is one tall picture, drawn letter by letter
 * while the logo swings; a window goes down it, a line a frame. The floor is the palette, the portrait a window, the
 * balls the four sprites; only the torus is drawn. The number is measured: the time the CPU waits for the next picture. */
#include <stdio.h>
#include "demo.h"
#include "part3.h"
#include "finale.h"
#include "art/song.h"

#define ROW 1024                         /* bytes a line of the text; 500 pixels are seen */
#define VIEW 520
#define TX 292
#define TY 16
#define SOFT 14                          /* lines at both ends of the text, half seen */
#define BAR_W 760
#define BAR_H 32
#define BAR_BG 0x9013
#define GAUGE_X 420                      /* the gauge: 320 pixels */
#define GAUGE_W 320
#define G (&greets[en])                  /* the texts in the language */
#ifdef TEST
#define HOLD 4
#define END_T 8
#define IN 4
#define LETTERS 3
#define SCROLL 4
#else
#define END_T 80
#define IN 60
#define HOLD (FINALE_FRAMES - IN - SCROLL - END_T)
#define LETTERS (G->n)
#define SCROLL (G->stop)
#endif

extern const uint8_t bob_ball[1024];
extern const int16_t bob_sin[1024];
#define SIN(a) (bob_sin[(a) & 1023])
static uint32_t text_at, bar_at[2], ball_at;
static int row, letter;
static uint16_t ink[3][16];
static volatile int t0, bar_on = -1;

static void blt_wait(void) { while (BLT_STATUS & 1) ; }
void greet_mem(uint32_t at) { if (!text_at) text_at = (at + ROW - 1) & ~(uint32_t)(ROW - 1); }
static void inks(void)
{
	static const uint8_t c[3][3] = { { 15, 15, 15 }, { 8, 13, 15 }, { 15, 14, 10 } };
	for (int s = 0; s < 3; s++)
		for (int i = 0; i < 16; i++) {
			int f = i < 6 ? 0 : i - 5, a = i < 6 ? i * 3 : 15;
			ink[s][i] = (uint16_t)(a << 12 | c[s][0] * f / 10 << 8 | c[s][1] * f / 10 << 4 | (2 + (c[s][2] - 2) * f / 10));
		}
}
int greet_step(void)
{
	if (row < G->h) {                     /* first a clean sheet, 32 lines at a time */
		if (!row) { if (!text_at) greet_mem(mv_vram_alloc((uint32_t)G->h * ROW + ROW)); inks(); }
		int n = G->h - row < 32 ? G->h - row : 32;
		blt_wait();
		BLT_COLOR = 0xFF000000; BLT_DST = text_at + (uint32_t)row * ROW; BLT_DSTRIDE = ROW; BLT_W = ROW / 2; BLT_H = (uint16_t)n;
		BLT_CMD = BLT_FILL;
		row += n;
#ifdef TEST
		if (row >= 640) row = G->h;
#endif
		return 1;
	}
	if (letter >= LETTERS) return 0;
	blt_wait();
	const greet_t *g = &G->at[letter++];
	const uint8_t *s = G->font + G->ofs[g->g];
	const uint16_t *c = ink[g->style];
	int w = G->w[g->g];
	uint32_t at = text_at + (uint32_t)g->y * ROW + (uint32_t)(g->x * 2);
	for (int y = 0; y < g->h; y++, at += ROW) {
		vram_at(at);                             /* (a line never goes over the edge of the 4 MB) */
		volatile uint16_t *d = (volatile uint16_t *)VRAM(at);
		for (int x = 0; x < w; x += 2, s++, d += 2) {
			if (!*s) continue;
			int a = *s >> 4, b = *s & 15;            /* an outline does not go over the letter before */
			if (a && (a > 5 || !d[0])) d[0] = c[a];
			if (b && (b > 5 || !d[1])) d[1] = c[b];
		}
	}
	return 1;
}

/* ---------------------------------------------------------------- the gauge */
static uint16_t plain[16];
static void cells(uint32_t to, const uint8_t *s, int w)  /* 24 lines, 4 bits a pixel */
{
	for (int y = 0; y < 24; y++, to += BAR_W * 2) {
		volatile uint16_t *d = (volatile uint16_t *)VRAM(to);
		for (int x = 0; x < w; x += 2, s++) { *d++ = plain[*s >> 4]; *d++ = plain[*s & 15]; }
	}
}
static void box(uint32_t b, int x, int y, int w, int h, uint16_t v)
{
	if (w <= 0) return;
	blt_wait();                              /* the word v as it is */
	BLT_COLOR = 0xFF000000u | (uint32_t)(v >> 11) << 19 | (uint32_t)(v >> 5 & 63) << 10 | (v & 31) << 3;
	BLT_DST = b + (uint32_t)(y * BAR_W * 2 + x * 2); BLT_DSTRIDE = BAR_W * 2; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h; BLT_CMD = BLT_FILL;
}
static void gauges(void)
{
	for (int a = 0; a < 16; a++) plain[a] = (uint16_t)((9 + a * 6 / 15) << 12 | a << 8 | (1 + a * 14 / 15) << 4 | (3 + a * 12 / 15));
	for (int i = 0; i < 2; i++) {
		if (!bar_at[i]) bar_at[i] = whole(BAR_W * 2 * BAR_H);
		box(bar_at[i], 0, 0, BAR_W, BAR_H, BAR_BG);
		box(bar_at[i], GAUGE_X - 2, 6, GAUGE_W + 4, 20, 0xF89B);
		blt_wait();
		vram_at(bar_at[i]);
		cells(bar_at[i] + 4 * BAR_W * 2 + 14 * 2, G->free_text, G->free_w);
	}
}
static void gauge(int i, int promille, int mean)
{
	int w = promille * GAUGE_W / 1000, v = mean / 10;
	box(bar_at[i], GAUGE_X, 8, w, 16, 0xF3D7);
	box(bar_at[i], GAUGE_X + w, 8, GAUGE_W - w, 16, 0xF413);
	blt_wait();
	vram_at(bar_at[i]);
	uint32_t at = bar_at[i] + 4 * BAR_W * 2 + (uint32_t)(GAUGE_X - 64) * 2;
	cells(at, free_digit + (v >= 100 ? 1 : 10) * 144, 12);
	cells(at + 24, free_digit + (v >= 10 ? v / 10 % 10 : 10) * 144, 12);
	cells(at + 48, free_digit + v % 10 * 144, 12);
	cells(at + 78, free_digit + 11 * 144, 12);
}

/* ---------------------------------------------------------------- each blanking */
static void see(void)
{
	int t = now_t - t0, last = IN + SCROLL + HOLD;
	int in = t < IN ? IN - t : 0, off = in * in / 8;
	int a = t < last ? 255 : t < last + END_T / 2 ? (last + END_T / 2 - t) * 255 / (END_T / 2) : 0;
	int line = t < IN ? 0 : t - IN < SCROLL ? t - IN : SCROLL;
	show_shot(2, portrait(t), -265 - off, SIN(t * 7) >> 12, a);
	VID_WIN[1].x = (int16_t)-off;
	VID_WIN[1].ctrl = a ? WIN_EN | 2 << 1 | WIN_ALPHA(a) : 0;
	for (int i = 0; i < 3; i++) {            /* the text: its ends are paler */
		static const int16_t y[3] = { SOFT, 0, VIEW - SOFT }, h[3] = { VIEW - 2 * SOFT, SOFT, SOFT };
		static const uint8_t n[3] = { 0, 3, 4 };
		shot_t s = { text_at + (uint32_t)(line + y[i]) * ROW, TX, (int16_t)(TY + y[i]), 500, h[i] };
		show_shot(n[i], &s, 0, 0, i ? a * 3 / 8 : a);
		VID_WIN[n[i]].stride = ROW;
	}
	if (bar_on >= 0) {
		shot_t s = { bar_at[bar_on], 20, 560, BAR_W, BAR_H };
		show_shot(5, &s, 0, off / 8, a);
	}
	for (int i = 0; i < 4; i++) {            /* the balls go around the torus */
		int k = t * 5 + i * 256;
		VID_SPR[i].x = (int16_t)(124 - off + (SIN(k + 256) * 118 >> 14)); VID_SPR[i].y = (int16_t)(392 + (SIN(k) * 112 >> 14));
		VID_SPR[i].base = ball_at + (uint32_t)i * 2048; VID_SPR[i].ctrl = a == 255;
	}
	if (t >= last + END_T / 2) {             /* then the floor goes out */
		int f = (last + END_T - t) * 255 / (END_T / 2);
		VID_WIN[7].ctrl = WIN_EN | WIN_CLUT8 | WIN_ALPHA(f < 0 ? 0 : f);
	}
}
static void balls(void)
{
	static const uint8_t hue[4][3] = { { 15, 4, 5 }, { 15, 12, 3 }, { 5, 14, 6 }, { 5, 9, 15 } };
	ball_at = whole(4 * 2048);
	vram_at(ball_at);
	volatile uint16_t *d = (volatile uint16_t *)VRAM(ball_at);
	for (int h = 0; h < 4; h++)
		for (int i = 0; i < 1024; i++) {
			int v = bob_ball[i], c = v ? 15 : 0;
			for (int q = 0; q < 3; q++) c = c << 4 | (!v ? 0 : v < 22 ? hue[h][q] * v / 22 : hue[h][q] + (15 - hue[h][q]) * (v - 22) / 9);
			*d++ = (uint16_t)c;
		}
}
void finale_ready(void) { if (!ball_at) { balls(); gauges(); } }
void finale(void)                        /* the blanking's interrupt is on, the floor runs */
{
	while (greet_step()) if (keys()) return;
	finale_ready();
	for (int i = 0; i < 6; i++) win(i, 0, 0, 0, 0, 0, 0, 0);
	win(1, 0, 268, 280, 280, 0, 1600, 0);
	torus_small(0);
	int b = 0, mean = 500, t, end = IN + SCROLL + HOLD + END_T;
	gauge(0, 500, 500);
	music_part(SONG_FINALE);
	t0 = now_t; bar_on = 0; each_frame = see;
	uint32_t from = SYS_US;
	while ((t = now_t - t0) < end) {
		torus_small(t);
		gauge(b ^ 1, mean, mean);                /* (the buffer that is not on the screen) */
		bar_on = b ^= 1;
		if (keys()) break;
		/* what is left of two frames; the interrupt's work is not rest */
		uint32_t i0 = SYS_US, v0 = vbl_us;
		while (now_t - t0 < t + 2) ;
		uint32_t i1 = SYS_US, rest = i1 - i0 - (vbl_us - v0), all = i1 - from;
		if (rest > all) rest = 0;
		from = i1;
		mean += (int)((int)(rest * 1000 / all) - mean) / 4;
#ifdef TEST
		printf("finale: %d frames, %lu of %lu us left\n", now_t - t0 - t, (unsigned long)rest, (unsigned long)all);
		if (t >= 8 && t < 10) shot(95);
#endif
	}
	each_frame = 0;
	for (int i = 0; i < 4; i++) VID_SPR[i].ctrl = 0;
}
