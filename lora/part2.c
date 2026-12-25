/* Part 2: a line of big letters cut out of a street; the street goes behind them at its own pace. Below is a tape deck: the needles show the music, the clock goes from 03:49.
 * Windows: 0 the dark band with holes for the letters, 1 the street right under it, 7 the rest of the screen. */
#include "lora.h"
#include "art/part2.h"
#define BANDY 24
static uint32_t deck, clean, figs, needles, lay;
static void fig(int x, int y, int w, int h, uint32_t at) { blt(BLT_COPY, at, w * 2, deck + (uint32_t)y * 1600 + (uint32_t)x * 2, 1600, w, h); }
static void figure(int x, int n) { fig(x, 334, BIG2_W, BIG2_H, figs + (uint32_t)n * BIG2_W * BIG2_H * 2); }
static void small(int x, int n) { fig(x, 364, SMALL2_W, SMALL2_H, figs + 10u * BIG2_W * BIG2_H * 2 + (uint32_t)n * SMALL2_W * SMALL2_H * 2); }
void part2(void)
{
	static font_t f; static ring_t r; static uint32_t pal[256]; int32_t v[3] = { 0, 0, 0 }, sp[3] = { 0, 0, 0 };
	deck = whole(960000); clean = whole(3 * 98 * 72 * 2); lay = whole(98 * 72 * 2); figs = whole(200000); needles = whole(64 * 72 * 49); uint32_t street = whole(2400u * BAND_H);
	if (!res_vram("deck2", deck) || !cfont(&f, "panel2", panel2_h) || !res_vram("street2", street) || !res_vram("figs2", figs) || !res_vram("needle2", needles) || !res_ram("spal2", pal, 1024)) return;
	ring_new(&r, &f, text2, TEXT2_LEN, 0xF00090); pal256(pal);                      /* the word F012 */
	for (int i = 0; i < 3; i++) blt(BLT_COPY, deck + 331 * 1600 + (uint32_t)(55 + i * 124) * 2, 1600, clean + (uint32_t)i * 98 * 72 * 2, 196, 98, 72);
	if (!song(2)) return;
	uint32_t sx = 0; int was = -1, half = -1; fresh();
	for (int t = 0; ; t++) {
		uint32_t base = ring_go(&r, 6); sx += 2; if (sx >= 1600) sx -= 1600;
		show(); int a = t < 64 ? t * 4 : 255;
		win(1, 0, BANDY, 800, BAND_H, street + sx, 2400, WIN_EN | WIN_CLUT8 | WIN_ALPHA(255)); win(0, 0, BANDY, 800, BAND_H, base, r.stride, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255)); win(7, 0, 0, 800, 600, deck, 1600, WIN_EN | WIN_RGB565 | WIN_ALPHA(a));
		if (t < 64) VID_WIN[0].ctrl = VID_WIN[1].ctrl = 0;
		/* the needles: the bass and the drums to the left, the tune to the right, all of it in the third; heavy, as real ones */
		static const uint16_t ear[3] = { 1 << 0 | 1 << 2 | 1 << 5 | 1 << 9, 1 << 1 | 1 << 3 | 1 << 6 | 1 << 8, 0xFFFF };
		for (int i = 0; i < 3; i++) {
			int m = 0, s = 0; for (int c = 0; c < 16; c++) if (ear[i] >> c & 1) { int l = song_level[c]; s += l; if (l > m) m = l; }
			int32_t to = (m * 5 + s / 3) * 86; if (to > 60 * 1024) to = 60 * 1024;
			sp[i] += (to - v[i]) >> 4; sp[i] -= sp[i] >> 2; v[i] += sp[i]; if (v[i] < 0) { v[i] = 0; sp[i] = 0; } if (v[i] > 63 * 1024) { v[i] = 63 * 1024; sp[i] = 0; }
			blt(BLT_COPY, clean + (uint32_t)i * 98 * 72 * 2, 196, lay, 196, 98, 72); blt_wait(); BLT_COLOR = 0xFF1A0404; blt(BLT_GLYPH, needles + (uint32_t)(v[i] >> 10) * 72 * 49, 49, lay, 196, 98, 72);
			blt(BLT_COPY, lay, 196, deck + 331 * 1600 + (uint32_t)(55 + i * 124) * 2, 1600, 98, 72);
		}
		uint32_t ms = (uint32_t)t * 1000u / 603 * 10; int s = (int)(ms / 1000), h = ms % 1000 < 500;
		if (s != was) { was = s; int c = 3 * 3600 + 49 * 60 + 14 + s; int mm = c / 60 % 60, hh = c / 3600; c %= 60; figure(460, hh / 10); figure(508, hh % 10); figure(584, mm / 10); figure(632, mm % 10); small(692, c / 10); small(720, c % 10); }
		if (h != half) { half = h; fig(558, 344, COLON2_W, 60,        /* between the figures: 508 + 48 and 584 */  figs + 10u * (BIG2_W * BIG2_H + SMALL2_W * SMALL2_H) * 2 + (h ? 0 : COLON2_W * 60 * 2)); }
		if (keys()) return;
	}
}
