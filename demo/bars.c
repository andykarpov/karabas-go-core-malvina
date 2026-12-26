/* Part 2: the raster bars, the waving logo, the big scroller. The pixels of the ground and of the scroller are never
 * written again: the ground is one line of 800 bytes, the bars are the palette. beam() gives 8 colours a line; in the
 * rest of each line one step of the next frame's work is done: its table of the ground, the logo's 112 blits. */
#include "demo.h"
#include "part3.h"
#include "art/song.h"

#define GY 600
#define LW 704                           /* the logo's window; its source has room on both sides */
#define SW 1024
static uint32_t ground[2][GY] __attribute__((aligned(4)));
static uint32_t ink[(GY + 256) * 7];
static uint32_t night[GY], bar[9][32];
static uint32_t src[2], dst[2], text, line1;
static int tw, tick, cur, done;
static const uint8_t *say; static int say_n;    /* the scroller's letters in the language */

#define smooth(v) ((int)sm[(v) & 255])
static uint32_t rgb(int r, int g, int b) { return (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b; }

/* ---- the steps: each under ~400 clocks */
static void (*job)(void);
static int jn;
static uint32_t *jd; static const uint32_t *js;
static void j_bar(void), j_logo(void);
static void j_end(void) { gen_job(); }   /* the lines left: part 3 is made */
static void copy8(uint32_t *d, const uint32_t *s)
{
	d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; d[4] = s[4]; d[5] = s[5]; d[6] = s[6]; d[7] = s[7];
}
static void j_night(void)
{
	copy8(jd, js); jd += 8; js += 8;
	if (++jn == GY / 8) { jn = 0; job = j_bar; }
}
static void j_bar(void)                  /* 9 bars, 4 steps each, the ones behind first */
{
	int b = jn >> 2, k = jn & 3;
	int y = 272 + wave[(tick * 2 + b * 17) & 255] * 6 + wave[(tick * 3 + b * 9) & 255];
	copy8(&ground[!cur][y + k * 8], &bar[b][k * 8]);
	if (++jn == 36) { jn = 0; job = j_logo; }
}
static void j_logo(void)                 /* a line of the logo: one COPY of 352 words, sideways by the wave */
{
	if (BLT_STATUS & 1) return;
	int x = 160 + (wave[(tick * 3 + jn) & 255] >> 1) + (wave[(tick * 2 - jn * 2) & 255] >> 3);
	uint32_t row = (uint32_t)jn * SW;
	BLT_SRC = src[x & 1] + row + (uint32_t)((x + 1) & ~1);   /* odd: the copy one to the right */
	BLT_DST = dst[!cur] + (uint32_t)jn * LW;
	BLT_CMD = BLT_COPY;
	if (++jn == LOGO_H) { job = j_end; done = 1; }
}
static void step(void) { job(); }

static void prepare(void)
{
	line1 = mv_vram_alloc(800);
	src[0] = mv_vram_alloc(SW * LOGO_H); src[1] = mv_vram_alloc(SW * LOGO_H);
	dst[0] = mv_vram_alloc(LW * LOGO_H); dst[1] = mv_vram_alloc(LW * LOGO_H);
	say = art_text + (en ? art_text_n[0] : 0); say_n = art_text_n[en];
	tw = 1600;
	for (int i = 0; i < say_n; i++) tw += art_gw[say[i]] - 2 * GLYPH_PAD + 2;
	tw = (tw + 15) & ~15;                    /* x 64 rows = whole KB */
	text = mv_vram_alloc((uint32_t)tw * GLYPH_H);
	uint32_t cache = mv_vram_alloc(64 * GLYPH_H);
	vram_at(line1);                          /* all of it in the first 4 MB */
	BLT_COLOR = 0xFF002008;                  /* RGB565 0101: two pixels of colour 1 */
	BLT_DST = line1; BLT_DSTRIDE = 1024; BLT_W = 512;
	BLT_H = (uint16_t)((text - line1) / 1024 + 1); BLT_CMD = BLT_FILL; while (BLT_STATUS & 1) ;
	BLT_DST = text; BLT_H = (uint16_t)((uint32_t)tw * GLYPH_H / 1024); BLT_CMD = BLT_FILL; while (BLT_STATUS & 1) ;
	const uint8_t *q = art_logo;
	for (uint32_t y = 0; y < LOGO_H; y++) {          /* the same, and a pixel to the right */
		volatile uint16_t *d0 = (volatile uint16_t *)VRAM(src[0] + y * SW + 160 + (LW - LOGO_W) / 2);
		volatile uint16_t *d1 = (volatile uint16_t *)VRAM(src[1] + y * SW + 160 + (LW - LOGO_W) / 2);
		uint16_t o = 1;
		for (int x = 0; x < LOGO_W; x += 2, q += 2) {
			uint16_t v = (uint16_t)(q[0] << 8 | q[1]);
			*d0++ = v; *d1++ = (uint16_t)(o << 8 | q[0]);
			o = v & 255;
		}
		*d1 = (uint16_t)(o << 8 | 1);
	}
	int x = 800;
	for (int i = 0; i < say_n; i++) {
		int g = say[i], w = art_gw[g];
		const uint8_t *p = art_glyph + art_gofs[g];
		volatile uint16_t *d = (volatile uint16_t *)VRAM(cache);
		BLT_SRC = cache; BLT_SSTRIDE = 64; BLT_DST = text + (uint32_t)x; BLT_DSTRIDE = (uint16_t)tw;
		BLT_W = (uint16_t)(w / 2); BLT_H = GLYPH_H; BLT_KEY = 0x0101;
		for (int y = 0; y < GLYPH_H; y++, d += 32 - w / 2)
			for (int k = 0; k < w; k += 2, p++) *d++ = (uint16_t)((*p & 0xF0) << 4 | (*p & 15));
		BLT_CMD = BLT_COPY_KEY; while (BLT_STATUS & 1) ;
		x += w - 2 * GLYPH_PAD + 2;
	}
	for (int y = 0; y < GY; y++) { int d = y < 300 ? 300 - y : y - 300; night[y] = rgb(d / 14, d / 10, 14 + d / 5); }
	static const uint8_t hue[9][3] = { {255,40,60}, {255,120,30}, {255,220,40}, {110,240,60}, {40,230,170}, {50,190,255}, {70,100,255}, {160,80,255}, {255,70,200} };
	for (int b = 0; b < 9; b++)
		for (int k = 0; k < 32; k++) {
			int m = k < 16 ? k : 31 - k;             /* a tube: dark edge, colour, a highlight */
			int l = 40 + m * 18, w = m > 11 ? (m - 11) * 38 : 0, c[3];
			for (int q = 0; q < 3; q++) { c[q] = hue[b][q] * (l > 255 ? 255 : l) / 255 + w; if (c[q] > 255) c[q] = 255; }
			bar[b][k] = rgb(c[0], c[1], c[2]);
		}
	for (int y = 0; y < GY + 256; y++) {             /* period 256: the colours run by moving the pointer */
		uint32_t *p = &ink[y * 7];
		int a = smooth(y * 2), b = smooth(y + 85), c = smooth(y * 3 + 40);
		p[0] = 0x000008;                             /* 2 the logo: outline, face, light, shade */
		p[1] = rgb(40 + a * 5 / 8, 110 + b / 2, 255);
		p[2] = rgb(200 + a / 5, 240, 255);
		p[3] = rgb(20 + a / 3, 50 + b / 4, 170);
		p[4] = 0x080000;                             /* 6 the scroller: outline, face, light */
		p[5] = rgb(255, 90 + c * 5 / 8, 20 + a / 3);
		p[6] = rgb(255, 235, 190);
	}
}

void part_bars(void)
{
	VID_PALETTE[1] = 0;
	music_setup();
	prepare();
	gen_start();
	BLT_SSTRIDE = SW; BLT_DSTRIDE = LW; BLT_W = LW / 2; BLT_H = 1;
	while (LINE_NOW != 602) ;
	for (int i = 0; i < 7; i++) win(i, 0, 0, 0, 0, 0, 0, 0);
	win(7, 0, 0, 800, 600, line1, 0, 1);
	int sx = 32;                             /* (so the text has gone by the last bar) */
	music_part(SONG_BARS);
	for (tick = 0;; tick++) {
		jd = ground[!cur]; js = night; jn = 0; job = j_night; done = 0;
		lost += beam(ground[cur], &ink[(tick & 255) * 7], step);
		while (!done || BLT_STATUS & 1) { if (!done) { job(); lost++; } }    /* the work did not fit: counted */
		cur = !cur;
		/* lines 600..624: the registers of the next frame */
		win(1, (800 - LW) / 2, 90 + wave[(tick * 2 + 2) & 255] / 2, LW, LOGO_H, dst[cur], LW, 1);
		win(0, 0, 490 + wave[(tick * 4) & 255] / 2, 800, GLYPH_H, text + (uint32_t)sx, tw, 1);
		music();
		sx += 4;
		if (tick >= BARS_FRAMES - 1 && gen_ready) return;     /* the text has just gone */
		if (sx >= tw - 800) sx = 0;
		if (keys() && gen_ready) return;
#ifdef TEST
		if (LINE_NOW < 598 || LINE_NOW > 624) lost++;
		if (tick == 2) sx = 820;
		if (tick == 6 || tick == 30) shot(10 + tick);
		if (tick == 31) return;
#endif
	}
}
