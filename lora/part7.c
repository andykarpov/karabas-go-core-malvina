/* Part 7: the logo with stripes that run, giant letters cut out of a dark band over stripes that run the other way, their reflection.
 * The joke stays: only two clean guitars until LET'S PLAY THE MUSIC !!!; then a whole rock band from the beginning (the text says it is Iron Maiden), and everything comes to life. (Space always works.)
 * Windows: 0 the band with holes, 1 the reflection, 2 the light and the bevel over the logo, 6 the logo, 7 the stripes; sprites: sparks on the logo. */
#include "lora.h"
#include "art/part7.h"
#define LOGO 446
#define BAND_Y 446
#define LOW_Y 560
void part7(void)
{
	static font_t f, m; static ring_t r, q; static uint32_t pal[256], band[BAND7], arm[2][32]; uint32_t logo = whole(800 * LOGO), over = whole(1600 * LOGO), strip = whole(800 * 154), star = whole(8 * 2048);
	if (!res_vram("logo7", logo) || !res_vram("over7", over) || !res_vram("strip7", strip) || !res_vram("flash", star) || !cfont(&f, "giant7", giant7_h) || !cfont(&m, "mirror7", mirror7_h) || !res_ram("band7", band, sizeof band) || !res_ram("fix7", pal + 224, 96)) return;
	for (int i = 0; i < 32; i++) { int v = 128 + wave(i * 32, 127), w = v * v >> 8; arm[0][i] = mix(0x05030C, 0x140A2A, w); arm[1][i] = mix(0x08041A, i < 16 ? 0x4A1890 : 0x18409A, w); }
	ring_new(&r, &f, text7, TEXT7_LEN, WORD4(DARK7)); ring_new(&q, &m, text7, TEXT7_LEN, WORD4(DARK7)); if (!song(7)) return;
	song_mask = 1 << 7 | 1 << 8;             /* two clean guitars alone */
	static const int16_t at[10][2] = { { 122, 40 }, { 236, 60 }, { 420, 150 }, { 640, 42 }, { 60, 240 }, { 230, 360 }, { 330, 246 }, { 470, 250 }, { 640, 344 }, { 760, 238 } };
	int loud = 0, was = 0, a1 = 0, a2 = 0, a3 = 0; fresh();
	for (int t = 0; ; t++) {
		int speed = 11; uint32_t b0 = ring_go(&r, speed), b1 = ring_go(&q, speed); if (r.i < was) r.i = q.i = YEAH7;       /* round again: from YEEEE ! */
		was = r.i; if (!loud && r.i >= PLAY7 + 12) { loud = 1; song_again(); song_mask = 0xFFFF & ~(1 << 7 | 1 << 8); }
		if (loud && loud < 256) loud++;
		a1 += 96 + loud / 2; a2 += 128 + (loud * 3 >> 2); a3 += 24 + (loud >> 2); int o1 = (a1 >> 8) % BAND7, o2 = (a2 >> 8) % BAND7, o3 = a3 >> 8, in = t < 64 ? t * 4 : 256, dim = 150 + (loud * 106 >> 8), fl = loud > 1 && loud < 60 ? (60 - loud) * 4 : 0;
		for (int i = 0; i < BAND7; i++) { int j = i + o1; if (j >= BAND7) j -= BAND7; uint32_t c = band[j]; if (dim < 256) c = mix(0, c, dim); if (fl) c = mix(c, 0xFFFFFF, fl); pal[i] = in < 256 ? mix(0, c, in) : c; }
		for (int i = 0; i < BAND7; i++) { int j = i + o2; if (j >= BAND7) j -= BAND7; pal[96 + i] = band[j]; }
		for (int i = 0; i < 32; i++) { int j = (i - o3) & 31; uint32_t c = loud < 2 ? arm[0][j] : loud < 256 ? mix(arm[0][j], arm[1][j], loud) : arm[1][j]; if (fl) c = mix(c, 0xC0C0FF, fl); pal[192 + i] = c; }
		show(); pal256(pal);
		win(0, 0, BAND_Y, 800, 114, b0, r.stride, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255)); win(1, 0, LOW_Y, 800, 40, b1, q.stride, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255));
		win(2, 0, 0, 800, LOGO, over, 1600, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(in > 255 ? 255 : in)); win(6, 0, 0, 800, LOGO, logo, 800, WIN_EN | WIN_CLUT8 | WIN_ALPHA(255)); win(7, 0, BAND_Y, 800, 154, strip, 800, WIN_EN | WIN_CLUT8 | WIN_ALPHA(255));
		for (int i = 0; i < 4; i++) { int k = t + i * 17, n = k % 68, w = (k / 68 * 7 + i * 3) % 10; n = n < 8 ? n : n < 16 ? 15 - n : -1; sprite(i, at[w][0] - 16, at[w][1] - 16, n >= 0 && t > 64 && loud ? star + (uint32_t)n * 2048 : 0); }
		if (keys()) return;
	}
}
