/* Part 1: on the black a line of small blue letters goes along a wave; then the sky, and silver letters rise in it, eight in a row: all that was needed to make the demo.
 * Windows: 7 the sky with the logo and the planets; 3 the strip of the rows, it goes round by eight rows; 0..2, 4..6 its edges, eight lines each, paler and paler.
 * The Earth turns: 31 000 points, an eighth of them a frame. Q and A: how fast the letters go, as there. */
#include "lora.h"
#include "art/part1.h"
#define TOP 304
#define ROW 98
#define SLOTS 8
void earth1(const uint32_t *where, const uint16_t *light, const uint8_t *globe, const uint16_t *lut, volatile uint16_t *to, int pairs);
static uint32_t sky, strip, page[2]; static font_t f1, silver; static int t1;
static int up1(int x, int i) { (void)i; return 2 * 150 + wave(x * 5 / 4 + t1 * 6, 210) + wave(x * 2 - t1 * 3, 40); }
static int next, step;
static int row1(void)                        /* the next row into its place, and once more after the round: a letter a frame */
{
	int s = next % SLOTS, i = step - 1;
	for (int k = 0; k < 2; k++, s += SLOTS) if (s < SLOTS + 4) {
		uint32_t at = strip + (uint32_t)s * ROW * 1600; BLT_KEY = 0;
		if (!step) fill(at, 1600, 800, ROW, 0); else { const gl_t *g = &silver.g[rows1[next % ROWS1][i]]; if (g->w) blt(BLT_COPY_KEY, g->at[0], g->w * 2, at + (uint32_t)(12 + i * 97) * 2, 1600, g->w, ROW); }
	}
	if (++step == 9) { step = 0; next++; }
	return step;
}
void part1(void)
{
	static uint16_t ink[64][16]; static const uint32_t blue[] = { 0xFFFFFF, 0x9CF4FF, 0x20C8F0 };
	static const int16_t at[14][2] = { { 92, 70 }, { 250, 340 }, { 330, 355 }, { 56, 160 }, { 455, 330 }, { 560, 320 }, { 770, 190 }, { 30, 578 }, { 22, 308 }, { 382, 508 }, { 516, 470 }, { 740, 330 }, { 200, 470 }, { 300, 560 } };
	sky = whole(800 * 600 * 2); strip = whole((SLOTS + 4) * ROW * 1600u); page[0] = whole(2048 * 360); page[1] = whole(2048 * 360); uint32_t flash = whole(8 * 2048);
	inks(ink, 42, 8, 34, blue, 3, 0x00406A);
	if (!font(&f1, "line1", ink, 1) || !cfont(&silver, "silver1", silver1_h) || !res_vram("sky1", sky) || !res_vram("flash", flash)) return;
	uint32_t *where = (uint32_t *)big; uint16_t *light = (uint16_t *)(where + DOTS1), *lut = light + DOTS1; uint8_t *globe = (uint8_t *)(lut + 8192);
	if (!res_ram("where1", where, DOTS1 * 4) || !res_ram("light1", light, DOTS1 * 2) || !res_ram("lut1", lut, 16384) || !res_ram("globe1", globe, 131072)) return;
	song(1); song_mask = 1 << 7 | 1 << 8 | 1 << 10;                    /* only its air until the sky opens */
	static line_t l; int go = 0; line_new(&l, &f1, text1, TEXT1_LEN); fill(page[0], 2048, 1000, 360, 0); fill(page[1], 2048, 1000, 360, 0);
	for (t1 = 0; !go; t1++) {
		uint32_t p = page[t1 & 1]; line_draw(&l, p, 360, up1); line_go(&l, 4);
		if (l.first > TEXT1_LEN - 84) go = 1;
		show(); win(0, 0, 120, 800, 360, p + EDGE * 2, 2048, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255));
		if (keys()) go = 1;
	}
	win(0, 0, 0, 1, 1, 0, 0, 0); song_again(); song_mask = 0xFFFF;
	next = step = 0; int speed = 1, s = 0, dot = 0; uint32_t y = 0; static struct { uint8_t at, age; } star[4]; uint32_t seed = 77;
	fill(strip, 1600, 800, (SLOTS + 4) * ROW, 0); for (int i = 0; i < 4; i++) star[i].age = (uint8_t)(i * 20 + 1);
	int turn = 511; fresh();
	for (int t = 0; ; t++) {
		if (pressed == MV_KEY_A + 'Q' - 'A' && speed < 5) speed++;
		if (pressed == MV_KEY_A && speed) speed--;
		pressed = 0;
		if (t > 80) y += (uint32_t)speed;
		if (y >= ROWS1 * ROW * 8u) { y -= ROWS1 * ROW * 8; next -= ROWS1 * 8; }     /* 8 rounds: the rows' places too */
		if ((int)(y / ROW) + 2 > next) row1();
		/* the Earth */
		vram_at(sky + 397 * 1600);
		for (int k = SPANS1 / 8 + 1; k--; ) {
			const int16_t *q = span1[s]; earth1(where + dot, light + dot, globe + turn, lut, (volatile uint16_t *)VRAM(sky + (uint32_t)q[1] * 1600 + (uint32_t)q[0] * 2), q[2] >> 1);
			dot += q[2]; if (++s == SPANS1) { s = dot = 0; turn = turn ? turn - 1 : 511; }
		}
		show();
		int a = t < 75 ? t * 255 / 75 : 255; win(7, 0, 0, 800, 600, sky, 1600, WIN_EN | WIN_RGB565 | WIN_ALPHA(a));
		/* the row n is at n * ROW below the top's bottom edge */
		uint32_t p = y % (SLOTS * ROW); int d = TOP;                    /* the line of the strip at the bottom edge is y */
		uint32_t first = (p + SLOTS * ROW - (uint32_t)d) % (SLOTS * ROW);
		if (t == 76) for (int i = 0; i < 7; i++) win(i, 0, 0, 1, 1, 0, 0, 0);
		if (t > 76) for (int i = 0; i < 7; i++) {
			static const uint8_t pale[7] = { 60, 128, 196, 255, 196, 128, 60 }; int y0 = i < 4 ? i * 8 : TOP - (7 - i) * 8, h = i == 3 ? TOP - 48 : 8;
			win(i, 0, y0, 800, h, strip + (first + (uint32_t)y0) * 1600, 1600, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(pale[i]));
		}
		for (int i = 0; i < 4; i++) {
			int g = star[i].age++; if (g >= 64) { seed = seed * 1103515245u + 12345; star[i].at = (uint8_t)((seed >> 16) % 14); star[i].age = 0; g = 0; }
			int z = g < 16 ? g >> 1 : g < 48 ? (47 - g) >> 2 : -1; sprite(i, at[star[i].at][0] - 16, at[star[i].at][1] - 16, z < 0 || t < 90 ? 0 : flash + (uint32_t)z * 2048);
		}
		if (keys()) return;
	}
}
