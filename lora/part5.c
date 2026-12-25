/* Part 5: "BELT": belts of colour behind 80 x 40 lamps, below them a dim reflection, gold balls that make THE LYRA II, a line of letters.
 * Windows: 0 the lamps, 1 the balls, 2 the line, 6 the belts, 7 the reflection. The belts: a map of phases, the palette goes round; each row of lamps is taken from another place of the map. */
#include "lora.h"
#include "art/part5.h"
#define DIM 200                              /* the reflection's lines */
#define BALLY 404
#define BALLH 148
#define TXT 552
#define C5 10
static const uint32_t sets[4][8] = {
	{ 0x100A3A, 0x1A2AE0, 0xC01AE0, 0xFF2A5A, 0xFF9A1A, 0xFFF27A, 0x4AF07A, 0x1AD0E8 }, { 0x06122A, 0x0A5AC8, 0x18C8E8, 0xD8FFF0, 0x38E8A0, 0x0A8A6A, 0x3828C0, 0x7818C8 },
	{ 0x200418, 0x8A0A50, 0xFF2A40, 0xFF8A10, 0xFFE860, 0xFFFFF0, 0xFF60C0, 0x7018B8 }, { 0x100A3A, 0x2838FF, 0x18C0FF, 0x20F090, 0xE8F838, 0xFF9020, 0xFF2070, 0x9018D0 } };
static uint32_t ring5[128];                  /* the colours, slowly turned into the next set */
static void colours(int t, int all)
{
	int k = t / 1200 & 3, f = t % 1200 - 700; if (f < 0) f = 0; f = f * 256 / 500; static uint32_t c[9]; static int was = -1, at;
	if (was != f || all) { was = f; for (int i = 0; i < 9; i++) c[i] = mix(sets[k][i & 7], sets[(k + 1) & 3][i & 7], f); }
	for (int n = all ? 128 : 8; n; n--) { at = (at + 1) & 127; int p = at * 16; ring5[at] = mix(c[p >> 8], c[(p >> 8) + 1], p & 255); }
}
void part5(void)
{
	static font_t f; static ring_t r; static uint32_t pal[256];
	uint32_t map = whole(MAP5_W * MAP5_H), low = whole(MAP5_W * MAP5_H), belt = whole(800 * 400), dim = whole(800 * DIM), lamps = whole(1600 * 400), ball = whole(20 * 160 * 2), page[2];
	for (int i = 0; i < 2; i++) { page[i] = whole(1600 * BALLH); fill(page[i], 1600, 800, BALLH, 0); }
	fill(belt, 800, 400, 400, 0xFFFFFF);      /* 255: always black */ fill(dim, 800, 400, DIM, 0);
	if (!res_vram("belt5", map) || !res_vram("lamp5", lamps) || !res_vram("ball5", ball) || !cfont(&f, "abc5", abc5_h)) return;
	for (int y = C5; y < 400; y += C5) blt(BLT_COPY, lamps, 1600, lamps + (uint32_t)y * 1600, 1600, 800, C5);
	/* the same map in half as many colours, twice: 128.. dim, 192.. dimmer yet */
	{
		blt_wait(); for (uint32_t y = 0; y < MAP5_H; y += 4) {
			vram_at(map + y * MAP5_W); static uint32_t line[MAP5_W]; copy32(line, (void *)VRAM(map + y * MAP5_W), MAP5_W); for (int i = 0; i < MAP5_W; i++) line[i] = (line[i] >> 1 & 0x3F3F3F3F) | 0x80808080;
			vram_at(low + y * MAP5_W); copy32((void *)VRAM(low + y * MAP5_W), line, MAP5_W);
		}
	}
	ring_new(&r, &f, text5, TEXT5_LEN, 0); colours(0, 1); if (!song(5)) return;
	fresh(); uint32_t go = 0;
	for (int t = 0; ; t++) {
		int b = t & 1; if (t < 16) fresh();
		/* a fourth of the rows for each frame, all of them at first */
		for (int k = t < 1 ? 0 : t & 3; k < 40; k += t < 1 ? 1 : 4) {
			int sx = MAP5_X + wave(t + k * 9, 46) + wave(t * 7 / 4 + k * 23 + 300, 34), sy = MAP5_Y + k * C5 + wave(t * 5 / 4 + k * 13, 24) + wave(t * 2 + 100, 22); sx &= ~1;
			blt(BLT_COPY, map + (uint32_t)sy * MAP5_W + (uint32_t)sx, MAP5_W, belt + (uint32_t)(k * C5 + 1) * 800, 800, 400, C5 - 2);
			int j = 39 - k; blt(BLT_COPY, low + (uint32_t)sy * MAP5_W + (uint32_t)(sx & ~1), MAP5_W, dim + (uint32_t)j * 5 * 800, 800, 400, 5);
		}
		for (int i = 0; i < BALLS5; i++) {
			int x = spot5[i].x, y, w = wave(x + t * 6, 5) + wave(x / 2 + t * 4 + 200, 4), l = 3 + wave(x - t * 9 + spot5[i].row * 24, 4); if (l < 0) l = 0; if (l > 7) l = 7;
			y = 6 + spot5[i].row * 20 + w - 2; if (y < 0) y = 0; if (y > BALLH - 20) y = BALLH - 20;
			blt(BLT_COPY, ball + (uint32_t)l * 800, 40, page[b] + (uint32_t)y * 1600 + (uint32_t)(x - 10) * 2, 1600, 20, 20);
		}
		uint32_t base = ring_go(&r, 4); colours(t, 0);
		go += 90 + (uint32_t)wave(t / 2, 60); int o = (int)(go >> 7), in = t < 100 ? t * 256 / 100 : 256;                /* outwards, now faster, now slower */
		for (int i = 0; i < 128; i++) { uint32_t c = ring5[(i - o) & 127]; if (in < 256) c = mix(0, c, in); pal[i] = c; if (!(i & 1)) { c = (c >> 2 & 0x3F3F3F) + (c >> 4 & 0x0F0F0F); pal[128 + (i >> 1)] = c; } }
		show(); pal256(pal);
		win(0, 0, 0, 800, 400, lamps, 1600, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255)); win(1, 0, BALLY, 800, BALLH, page[b], 1600, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255)); win(2, 0, TXT, 800, 48, base, r.stride, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255));
		win(6, 0, 0, 800, 400, belt, 800, WIN_EN | WIN_CLUT8 | WIN_ALPHA(255)); win(7, 0, 400, 800, DIM, dim, 800, WIN_EN | WIN_CLUT8 | WIN_ALPHA(255));
		if (keys()) return;
	}
}
