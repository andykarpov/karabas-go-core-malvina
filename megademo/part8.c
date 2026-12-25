/* Shick, part 8 (Shock Megademo: "THE END IS NEAR"): five letters bounce and turn over, five depths of stars fly behind them, the last
 * words of the group go along a wave.
 *
 * Windows: 0..4 the letters, each a ready picture (320 of them: 64 turns), 5 the strip with the words, 6 the nebula. No two of 0..5 meet:
 * under a clear pixel only the next window is seen (HW.md). The nebula is of 256 colours, lives by its palette and drifts; the stars are
 * put into it, 15 hues x 16 depths leave 16 colours for them. The strip and the nebula are kept twice, a frame shows one of each.
 * There, by the tables of the original: a letter turns there and back twice in 200 frames of 50 Hz, its height is two sines, one of 200 and
 * one of 200 / 3 frames, the next letter is 20 frames later. Here 288 frames of 60.3 Hz: a little calmer. */
#include <stdio.h>
#include "mega.h"
#include "part1.h"
#include "part8.h"
#include "res.h"

#define STR8 2048                            /* the strip: 1024 wide, the screen begins at 64: what goes over an edge is not cut */
#define EDGE8 64
#define PER8 288
#define MID8 212
#define GAP8 132
#define FIRST8 136
#define WAVEY 512
#define STRIPY 440
#define STRIPH 128
#define SWING8 38
#define SPEED8 3
#define STARS8 150
#define BIG8 5
#define STEP8_US 120000u
#define BARS8 56
#define T8(n) ((n) * PER8 / 200)             /* frames of the original -> ours: the dance of 200 lasts PER8 */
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
static uint32_t page8[2], sky8[2], glyph8, seed8;
static uint32_t rnd8(uint32_t n) { seed8 ^= seed8 << 13; seed8 ^= seed8 >> 17; seed8 ^= seed8 << 5; return ((seed8 & 0xFFFF) * n) >> 16; }
static void fill8(uint32_t at, int stride, int w, int h) { blt_wait(); BLT_COLOR = 0xFF000000; BLT_DST = at; BLT_DSTRIDE = (uint16_t)stride; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h; BLT_CMD = BLT_FILL; }
/* the blitter's work of a frame waits in a line: the next one is given whenever a star is done, so both work at once */
static struct job { uint32_t src, dst; uint16_t cmd, w, h, ss, ds; } jobs8[128], *jin, *jout;
static void job8(int cmd, uint32_t src, int ss, uint32_t dst, int ds, int w, int h) { struct job *j = jin++; j->cmd = (uint16_t)cmd; j->src = src; j->ss = (uint16_t)ss; j->dst = dst; j->ds = (uint16_t)ds; j->w = (uint16_t)w; j->h = (uint16_t)h; }
static void start8(void) { struct job *j = jout++; BLT_SRC = j->src; BLT_DST = j->dst; BLT_SSTRIDE = j->ss; BLT_DSTRIDE = j->ds; BLT_W = j->w; BLT_H = j->h; BLT_CMD = j->cmd; }
static inline void feed8(void) { if (jout != jin && !(BLT_STATUS & 1)) start8(); }
static uint32_t at8(uint32_t pg, int x, int y) { return pg + ((uint32_t)(y - STRIPY) << 11) + (uint32_t)(x + EDGE8) * 2; }

/* ---------------------------------------------------------------- the letters: unpacked while the stars already fly */
static uint8_t turn8[TURN8_LEN] __attribute__((aligned(4)));
static uint32_t pic8[5][ANG8]; static uint8_t top8[5][ANG8], tall8[5][ANG8];
static uint32_t ink8[2][128][16];            /* two pixels side by side; by the line's parity and the height on the letter */
static int un_n, un_y; static const uint8_t *un_p;
static uint32_t pair8(uint32_t c, int a, int odd)
{
	uint32_t v = 0; static const uint8_t t[2][2] = { { 30, 158 }, { 222, 94 } };
	for (int k = 0; k < 2; k++) {
		int q[3]; for (int i = 0; i < 3; i++) { q[i] = ((int)(c >> (16 - i * 8) & 255) * 15 + t[odd][k]) >> 8; if (q[i] > 15) q[i] = 15; }
		uint32_t w = (uint32_t)(a << 12 | q[0] << 8 | q[1] << 4 | q[2]); v = v << 16 | (w & 0xFFFF);
	}
	return v;
}
static void inks8(void)
{
	static const uint32_t stop[4] = { 0xFFFFFF, 0x8FE0FF, 0x3A6AFF, 0xC04AFF };
	for (int o = 0; o < 2; o++) for (int v = 0; v < 128; v++) {
		int p = v * 768 / 128; uint32_t face = mix(stop[p >> 8], stop[(p >> 8) + 1], p & 255), *d = ink8[o][v];
		d[0] = 0; for (int k = 1; k < 4; k++) d[k] = pair8(0x3C2CB8, k * 2, o);
		if (v) { for (int k = 4; k < 11; k++) d[k] = ink8[o][0][k]; d[13] = ink8[o][0][13]; }
		else { d[4] = pair8(0x241A60, 8, o); d[5] = pair8(0xDCE4FF, 9, o); d[6] = pair8(0x1E1450, 15, o); d[7] = pair8(0x33247C, 15, o); d[8] = pair8(0x4C38AC, 15, o); d[9] = pair8(0x9A90D8, 15, o); d[10] = pair8(0xFFFFFF, 15, o); d[13] = pair8(0xCCC8EE, 15, o); }
		d[11] = pair8(mix(face, 0xFFFFFF, 128), 15, o); d[12] = pair8(face, 15, o); d[14] = pair8(mix(face, 0xFFFFFF, 64), 15, o); d[15] = pair8(mix(face, 0xFFFFFF, 192), 15, o);
	}
}
static int order8(int n, int *i) { *i = n % 5; n /= 5; return n < 33 ? 32 - n : n; }     /* they open from edge-on: 32..0 are wanted first */
static void places8(void)                    /* a clear place for each of the 320 */
{
	for (int i = 0; i < 5; i++) for (int j = 0; j < ANG8; j++) { const uint8_t *h = turn8 + (i * ANG8 + j) * 8; top8[i][j] = h[4]; tall8[i][j] = h[5]; pic8[i][j] = whole(LW8 * 2 * h[5]); fill8(pic8[i][j], LW8 * 2, LW8, h[5]); }
}
static int unpack(uint32_t until)            /* until that time; how many are ready */
{
	while (un_n < 5 * ANG8) {
		int i, j = order8(un_n, &i); const uint8_t *h = turn8 + (i * ANG8 + j) * 8; uint32_t rows = h[5];
		if (!un_y) un_p = turn8 + 5 * ANG8 * 8 + *(const uint32_t *)h;
		int32_t f = S(256 + j * 512 / (ANG8 - 1)) * 60 >> 14; if (!f) f = 1;
		int32_t slope = 64 * 256 / f, v = (int32_t)(top8[i][j] + un_y - LCY8) * slope + 64 * 256;
		uint32_t at = pic8[i][j] + (uint32_t)un_y * LW8 * 2;
		for (;;) {
			if ((uint32_t)un_y == rows) { un_y = 0; un_n++; break; }
			feed8(); if ((int32_t)(until - SYS_US) < 150) return un_n;
			const uint32_t *ink = ink8[un_y & 1][v < 0 ? 0 : v > 127 * 256 ? 127 : v >> 8]; const uint8_t *p = un_p;
			vram_at(at); volatile uint16_t *d = (volatile uint16_t *)VRAM(at);
			for (;;) {
				uint8_t b = *p++; uint32_t n = b & 15; b >>= 4;
				if (!n) { n = *p++; if (!n) break; }
				if (!b) { d += n; continue; }
				uint32_t c = ink[b];
				if ((uintptr_t)d & 2) { *d++ = (uint16_t)c; n--; }
				for (uint32_t k = n >> 1; k--; d += 2) *(volatile uint32_t *)d = c;
				if (n & 1) *d++ = (uint16_t)(c >> 16);
			}
			un_p = p; un_y++; at += LW8 * 2; v += slope;
		}
	}
	return un_n;
}

/* ---------------------------------------------------------------- the words' letters */
static uint8_t part8b[65536] __attribute__((aligned(4)));
static int words8(void)                      /* 4 bits a pixel, by twos: the colours are of the line */
{
	static uint32_t two[CH8][256]; uint16_t c[16];
	for (int y = 0; y < CH8; y++) {
		int f = (y - 8) * 256 / 23; f = f < 0 ? 0 : f > 256 ? 256 : f; uint32_t face = mix(0xFFFFFF, 0xFFB0E8, f);
		for (int k = 0; k < 16; k++) c[k] = k < 8 ? (uint16_t)(k ? argb4(0x080420, k * 11 / 7) | 1 : 0) : argb4(mix(0x080420, face, (k - 7) * 32), 15);
		for (int b = 0; b < 256; b++) two[y][b] = (uint32_t)c[b >> 4] << 16 | c[b & 15];
	}
	if (res_open("glyph8") != (int32_t)GLYPH8_LEN) return 0;
	glyph8 = whole(GLYPH8_LEN * 4); vram_at(glyph8); volatile uint32_t *d = (volatile uint32_t *)VRAM(glyph8); int y = 0, x = 0;
	for (uint32_t left = GLYPH8_LEN; left; ) {
		uint32_t n = left < 64800 ? left : 64800; if (!res_read(part8b, n)) return 0;
		const uint8_t *s = part8b; left -= n;
		for (uint32_t r = n / (CW8 / 2); r--; ) { const uint32_t *t = two[y]; for (x = CW8 / 2; x--; ) *d++ = t[*s++]; if (++y == CH8) y = 0; }
	}
	return 1;
}
static int wavet8[2];                        /* the wave's time of each page */
#define COL8 64
static int crest8(int m, int t) { return (int)((M(S((uint32_t)((m * 5325 >> 12) + t * 7 / 2)), SWING8) + 8192) >> 14); }
static void unline8(uint32_t pg, int b)      /* wiped along the wave, by columns: a half of the strip */
{
	for (int m = -CW8 / 2 - 14, y0 = crest8(m - CW8 / 2, wavet8[b]); m < 800 + CW8 / 2; m += COL8) {
		int y1 = crest8(m + COL8 + CW8 / 2, wavet8[b]), y2 = crest8(m + COL8 / 2, wavet8[b]), y3 = crest8(m + COL8 - CW8 / 2, wavet8[b]), lo = y0 < y1 ? y0 : y1, hi = y0 < y1 ? y1 : y0;
		if (y2 < lo) lo = y2;
		if (y2 > hi) hi = y2;
		job8(BLT_FILL, 0, 0, at8(pg, m, WAVEY + lo - BASE8 - 4), STR8, COL8, hi - lo + CH8 + 8); y0 = y3;
	}
	start8();
}
static int first8, x8;                       /* the first letter that is seen, where it is */
static void line8(uint32_t pg, int t)
{
	for (int i = first8, x = x8; x < 800 + CW8 / 2; i = i + 1 == LETTERS8 ? 0 : i + 1) {
		int c = p8_text[i], w = p8_adv[c];
		if (c) {
			int m = x + (w >> 1); uint32_t a = (uint32_t)((m * 5325 >> 12) + t * 7 / 2);                  /* a wave in 788 pixels, back by 4.9 s */
			int y2 = 2 * WAVEY + (int)((M(S(a), 2 * SWING8) + 8192) >> 14), sl = TILT8 / 2 + (int)((M(S(a + 256), TILT8 / 2) + 8192) >> 14);
			const uint8_t *q = p8_box[(c - 1) * TILT8 + sl];      /* only where the letter is */
			job8(BLT_COPY_KEY, glyph8 + (uint32_t)(((c - 1) * TILT8 + sl) * 2 + (y2 & 1)) * (CW8 * CH8 * 2) + (uint32_t)(q[1] * CW8 + q[0]) * 2, CW8 * 2, at8(pg, m - CW8 / 2 + q[0], (y2 >> 1) - BASE8 + q[1]), STR8, q[2], q[3]); feed8();
		}
		x += w;
	}
	x8 -= SPEED8;
	int w = p8_adv[p8_text[first8]]; if (x8 + w < -CW8 / 2) { x8 += w; if (++first8 == LETTERS8) first8 = 0; }
}

/* ---------------------------------------------------------------- the stars: spots of 3 x 3, between the pixels too */
#define WIDE8 (832 * 64)                     /* 832 x 632 places that go round; in 1/64 of a pixel */
#define DEEP8 (632 * 64)
#define RAYS8 180
static struct { int16_t n, at[9]; uint8_t a[10]; } spot8[5][16]; static struct { uint16_t x, y; uint8_t deep; } star8[STARS8];
static struct { uint16_t x, y; int16_t age; } sun8[BIG8]; static int32_t ray_at[RAYS8]; static uint8_t ray_a[8][RAYS8]; static int rays8;
static struct { uint32_t at; const int16_t *of; int16_t n; uint8_t was[10]; } *wp8, was8[2][STARS8]; static int wasn8[2];        /* what a spot has covered */
static struct { uint32_t at; uint8_t was[RAYS8]; } wassun8[2][BIG8];
/* the star a letter comes out of: long thin rays, the brightest points first, so a weak one takes few */
static int beam_n[16]; static struct { int16_t x, y, big, small; } flare8[5];
static struct { uint32_t at; int n; const int32_t *of; uint8_t was[FLARE8]; } wasflare8[2][5];
static void beams8(void)
{
	for (int l = 0; l < 16; l++) { int k = 0; while (k < FLARE8 && p8_beam[k] * l >= 30) k++; beam_n[l] = k; }
}
static void flares8(int b, uint32_t base)
{
	for (int k = 0; k < 5; k++) {
		int l = flare8[k].big, s = flare8[k].small, n = l ? beam_n[l] : s ? rays8 : 0; wasflare8[b][k].n = 0; if (!n) continue;
		volatile uint8_t *q = (volatile uint8_t *)(base + (uint32_t)M(flare8[k].y, SKY8W) + (uint32_t)flare8[k].x); const int32_t *o = l ? p8_beam_at : ray_at; uint8_t *w = wasflare8[b][k].was;
		wasflare8[b][k].at = (uint32_t)q; wasflare8[b][k].n = n; wasflare8[b][k].of = o;
		if (l) { uint8_t c[16]; for (int i = 0; i < 16; i++) c[i] = (uint8_t)(0xF0 | i * l / 15); const uint8_t *a = p8_beam; for (; n--; o++) { *w++ = q[*o]; q[*o] = c[*a++]; } }
		else { const uint8_t *a = ray_a[s]; for (; n--; o++) { uint8_t z = *a++; *w++ = q[*o]; if (z) q[*o] = z; } }
		feed8();
	}
}
static void unflares8(int b)
{
	for (int k = 4; k >= 0; k--) { volatile uint8_t *q = (volatile uint8_t *)wasflare8[b][k].at; const uint8_t *w = wasflare8[b][k].was; const int32_t *o = wasflare8[b][k].of; for (int n = wasflare8[b][k].n; n--; ) q[*o++] = *w++; }
}
static void stars8(void)
{
	static const int16_t light[5] = { 340, 230, 165, 120, 90 }, fall[5] = { 15, 22, 32, 38, 44 };
	for (int d = 0; d < 5; d++) for (int p = 0; p < 16; p++) { spot8[d][p].n = 0; for (int k = 0; k < 9; k++) {
		int u = (k % 3) * 4 - 4 - (p & 3) + 1, v = (k / 3) * 4 - 4 - (p >> 2) + 1, r = u * u + v * v, a = light[d] / 10 * 16 / (16 + r * fall[d] / 16) - 1; a = a < 2 ? 0 : a > 15 ? 15 : a;
		if (a) { int n = spot8[d][p].n++; spot8[d][p].at[n] = (int16_t)(k / 3 * SKY8W + k % 3); spot8[d][p].a[n] = (uint8_t)(0xF0 | a); }
	} }
	for (int k = 0; k < STARS8; k++) { star8[k].x = (uint16_t)rnd8(WIDE8); star8[k].y = (uint16_t)rnd8(DEEP8); star8[k].deep = (uint8_t)(k < 14 ? 0 : k < 36 ? 1 : k < 68 ? 2 : k < 106 ? 3 : 4); }
	for (int k = 0; k < BIG8; k++) { sun8[k].x = (uint16_t)rnd8(65535); sun8[k].y = (uint16_t)rnd8(65535); sun8[k].age = (int16_t)(-k * 50 - 20); }
	rays8 = 0;
	for (int y = -12; y <= 12; y++) for (int x = -12; x <= 12; x++) {
		int u = 2 * (x < 0 ? -x : x), v = 2 * (y < 0 ? -y : y), a = 460 / (14 + u * v * 3 / 2 + 2 * (u + v)) - 5; if (a > 15) a = 15;
		if (a < 2 || rays8 == RAYS8) continue;
		ray_at[rays8] = y * SKY8W + x; for (int k = 0; k < 8; k++) { int q = a * k / 7; ray_a[k][rays8] = q > 1 ? (uint8_t)(0xF0 | q) : 0; } rays8++;
	}
}
static void sky(int b, int t, int wx0, int wy0)     /* the way of the original: a sine across, a cosine down, each depth goes half as far */
{
	int32_t gx = M(S(t * 8 / 7), 420) >> 8, gy = M(S(t * 10 / 7 + 256), 260) >> 8; vram_at(sky8[b]); uint32_t base = VRAM(sky8[b]) + (uint32_t)M((int16_t)wy0, SKY8W) + (uint32_t)wx0;
	int32_t ox[5], oy[5]; uint32_t wx[5], wy[5]; for (int d = 0; d < 5; d++) { ox[d] = gx >> d; oy[d] = gy >> d; wx[d] = (uint32_t)(ox[d] < 0 ? ox[d] + WIDE8 : ox[d]); wy[d] = (uint32_t)(oy[d] < 0 ? oy[d] + DEEP8 : oy[d]); }
	wp8 = was8[b];
	for (int k = 0; k < STARS8; k++) {
		int d = star8[k].deep; uint32_t x = star8[k].x + wx[d], y = star8[k].y + wy[d]; if (x >= WIDE8) x -= WIDE8; if (y >= DEEP8) y -= DEEP8;
		int px = (int)(x >> 6) - 8, py = (int)(y >> 6) - 8; if ((unsigned)py > 596 || (unsigned)px > 796) continue;
		int p = (int)((y >> 4 & 3) << 2 | (x >> 4 & 3)), n = spot8[d][p].n; const uint8_t *s = spot8[d][p].a; const int16_t *o = spot8[d][p].at; volatile uint8_t *q = (volatile uint8_t *)(base + (uint32_t)M((int16_t)py, SKY8W) + (uint32_t)px);
		uint8_t *w = wp8->was; wp8->at = (uint32_t)q; wp8->of = o; wp8->n = (int16_t)n; wp8++;
		while (n--) { volatile uint8_t *z = q + *o++; *w++ = *z; *z = *s++; }
		feed8();
	}
	wasn8[b] = (int)(wp8 - was8[b]);
	for (int k = 0; k < BIG8; k++) {             /* a few shine up and go out, each time in a new place */
		int g = sun8[k].age++, l = g < 0 ? 0 : g < 80 ? g / 10 : g < 160 ? 7 : g < 240 ? (239 - g) / 10 : 0; wassun8[b][k].at = 0;
		if (g > 240) { sun8[k].age = (int16_t)(-(int)rnd8(60) - 5); sun8[k].x = (uint16_t)rnd8(65535); sun8[k].y = (uint16_t)rnd8(65535); }
		if (!l) continue;
		int x = (int)((uint32_t)sun8[k].x * 800u >> 16) + (int)(ox[2] >> 6), y = (int)((uint32_t)sun8[k].y * 600u >> 16) + (int)(oy[2] >> 6); if (x < 13 || x > 786 || y < 13 || y > 586) continue;
		volatile uint8_t *q = (volatile uint8_t *)(base + (uint32_t)M((int16_t)y, SKY8W) + (uint32_t)x); wassun8[b][k].at = (uint32_t)q; uint8_t *w = wassun8[b][k].was; const uint8_t *s = ray_a[l]; const int32_t *o = ray_at;
		for (int n = rays8; n--; o++) { uint8_t z = q[*o], a = *s++; *w++ = z; if (a) q[*o] = a; }
	}
	flares8(b, base);
}
static void unsky(int b)                     /* back, the last one first */
{
	vram_at(sky8[b]); unflares8(b);
	for (int k = BIG8 - 1; k >= 0; k--) if (wassun8[b][k].at) { volatile uint8_t *q = (volatile uint8_t *)wassun8[b][k].at; const uint8_t *w = wassun8[b][k].was; const int32_t *o = ray_at; for (int n = rays8; n--; ) q[*o++] = *w++; }
	for (int k = wasn8[b]; k--; ) { volatile uint8_t *q = (volatile uint8_t *)was8[b][k].at; const uint8_t *w = was8[b][k].was; const int16_t *o = was8[b][k].of; for (int n = was8[b][k].n; n--; ) q[*o++] = *w++; feed8(); }
}

/* ---------------------------------------------------------------- the nebula's light */
static uint32_t pal8[256];
static void light8(int t)                    /* a hue a frame: all fifteen in a quarter of a second */
{
	static const uint32_t stop[5] = { 0x14786E, 0x0E5CA8, 0x7A22A6, 0xB02C66, 0xB02C66 };
	int h = t % 15, p = h * 768 / 14 + (int)(M(S(t * 3 / 5), 110) >> 14); p = p < 0 ? 0 : p > 1023 ? 1023 : p;
	uint32_t c = mix(stop[p >> 8], stop[(p >> 8) + 1], p & 255); int l = 270 + (int)(M(S(t * 11 / 10 + h * 60), 46) >> 14), r[3], v[3];
	for (int k = 0; k < 3; k++) { r[k] = (int)(M((int16_t)(c >> (16 - k * 8) & 255), (int16_t)l) >> 4) / 15; v[k] = (k == 0 ? 5 : k == 1 ? 4 : 20) << 4; }
	for (int i = 0; i < 16; i++) { uint32_t q = 0; for (int k = 0; k < 3; k++) { int z = v[k] >> 4; v[k] += r[k]; q = q << 8 | (uint32_t)(z > 255 ? 255 : z); } pal8[h << 4 | i] = q; }
}
static int nebula(void)
{
	for (int k = 0; k < 2; k++) sky8[k] = whole(SKY8W * SKY8H);
	if (res_open("sky8") != (int32_t)(SKY8W * SKY8H)) return 0;
	vram_at(sky8[0]); volatile uint32_t *o = (volatile uint32_t *)VRAM(sky8[0]);
	for (uint32_t left = SKY8W * SKY8H; left; ) {
		uint32_t n = left < sizeof part8b ? left : sizeof part8b; if (!res_read(part8b, n)) return 0;
		const uint32_t *q = (const uint32_t *)part8b; for (uint32_t k = n >> 2; k--; ) *o++ = *q++;
		left -= n;
	}
	blt_wait(); BLT_SRC = sky8[0]; BLT_DST = sky8[1]; BLT_SSTRIDE = SKY8W; BLT_DSTRIDE = SKY8W; BLT_W = SKY8W / 2; BLT_H = SKY8H; BLT_CMD = BLT_COPY;
	for (int k = 1; k < 16; k++) pal8[0xF0 | k] = mix(0x5A88BC, 0xFFFFFF, k * 256 / 15);
	return 1;
}

/* ---------------------------------------------------------------- where a letter is. u: frames since they begin to open */
static void place8(int k, int32_t u, int *y, int *j)
{
	int32_t d = u - T8(449);                 /* the dance's clock; the k-th comes in at -99 + 20 k, turns from its first upright moment on */
	int32_t in = T8(20 * k - 99), on = T8(k < 3 ? 20 * k - 49 : 20 * k - 149), h = 0; *j = 0;
	int32_t o = u - T8(8 * k); if (o < T8(32)) { *j = o < 0 ? -1 : 32 - (int)(o * 32 / T8(32)); }
	int32_t s = u - T8(120 + 18 * k), len = T8(180 - 26 * k);
	if (s >= 0 && s < len && d < in) {       /* it springs up and comes to rest */
		int32_t a = 104 - k * 13; a = a * (len - s) / len; a = a * (len - s) / len; if (s < 40) a = a * (16384 - S(256 + s * 512 / 40)) >> 15; h = -(M(S((uint32_t)(s * 1024 / T8(53))), (int16_t)a) >> 14);
	} else if (d >= in) {                    /* two sines: they are together nought when it comes in */
		uint32_t p = (uint32_t)(d * 1024 / PER8) - (uint32_t)(k * 1024 / 10); int32_t e = d - in, a = e < 60 ? e : 60;
		h = (M(S(p + 512), 56) + M(S(3 * p), 56)) >> 14; h = h * a / 60;
	}
	if (d >= on) { int32_t c = S((uint32_t)(d * 2048 / PER8) - (uint32_t)(k * 2048 / 10) + 256); *j = (int)((M((int16_t)c, 32) + 8192) >> 14) + 32; if (*j < 0) *j = 0; if (*j > ANG8 - 1) *j = ANG8 - 1; }
	*y = MID8 + (int)h;
}
static const uint8_t cut8[5] = CUT8;         /* clear at both its sides */
static struct { int16_t x, y; uint16_t w, h, alpha; uint32_t at; } next8[5];
static void show8(void) { for (int k = 0; k < 5; k++) if (next8[k].h) win(k, next8[k].x, next8[k].y, next8[k].w, next8[k].h, next8[k].at, LW8 * 2, (uint16_t)(WIN_EN | WIN_ARGB4444 | WIN_ALPHA(next8[k].alpha))); }
/* now and then the letters melt into the nebula, one after another, and each comes back out of a star: the windows' own alpha, no work for the blitter */
#define EACH8 1600
#define NEXT8 40
#define OUT8 50
#define IN8 70
#define BACK8 130
#define TURNS8 (EACH8 + 4 * NEXT8 + BACK8 + 50)
static int ease8(int s, int n) { s = s <= 0 ? 0 : s >= n ? 256 : s * 256 / n; return (int)((uint32_t)(s * s) * (uint32_t)(768 - 2 * s) >> 16); }
static void letters8(int32_t u, int loose)
{
	for (int k = 0; k < 5; k++) {
		int y, j; place8(k, u, &y, &j); next8[k].h = 0; flare8[k].big = flare8[k].small = 0; if (j < 0) continue;
		int h = tall8[k][j], cut = cut8[k], w = LW8 - 2 * cut, up = y + top8[k][j] - LCY8, x = FIRST8 + k * GAP8 - LW8 / 2 + cut, s = loose - k * NEXT8, a = 255;
		if (s >= 0 && s < BACK8) a = (s < IN8 ? 256 - ease8(s, OUT8) : ease8(s - IN8, BACK8 - IN8)) * 255 >> 8;
		if (s > IN8 - 14 && s < IN8 + 46) { flare8[k].big = (int16_t)(15 * (s < IN8 + 8 ? ease8(s - IN8 + 14, 22) : 256 - ease8(s - IN8 - 8, 38)) >> 8); flare8[k].x = (int16_t)(x + w / 2); flare8[k].y = (int16_t)y; }
		else if (s > BACK8 - 14 && s < BACK8 + 40) { flare8[k].small = (int16_t)(7 * (s < BACK8 + 4 ? ease8(s - BACK8 + 14, 18) : 256 - ease8(s - BACK8 - 4, 36)) >> 8); flare8[k].x = (int16_t)(x + w - 4); flare8[k].y = (int16_t)(up + 5); }
		if (!a) continue;
		next8[k].x = (int16_t)x; next8[k].y = (int16_t)up; next8[k].w = (uint16_t)w; next8[k].h = (uint16_t)h; next8[k].alpha = (uint16_t)a; next8[k].at = pic8[k][j] + (uint32_t)cut * 2;
	}
}

void part8(void)
{
	uint32_t from = SYS_US, t1, t2;
	loader(8);
	seed8 = 1992; for (int k = 0; k < 2; k++) { page8[k] = whole(STR8 * STRIPH); fill8(page8[k], STR8, 1024, STRIPH); wasn8[k] = 0; wavet8[k] = 0; for (int i = 0; i < 5; i++) wasflare8[k][i].n = 0; for (int i = 0; i < BIG8; i++) wassun8[k][i].at = 0; }
	int ok = nebula(); t1 = SYS_US; ok = ok && words8(); t2 = SYS_US;
	ok = ok && res_open("turn8") == (int32_t)TURN8_LEN; for (uint32_t n = 0; ok && n < TURN8_LEN; n += 65536) ok = res_read(turn8 + n, TURN8_LEN - n < 65536 ? TURN8_LEN - n : 65536);
	if (!ok) { for (uint32_t t = SYS_US; SYS_US - t < 3000000; ) if (keys()) break; return; }
	uint32_t t3 = SYS_US; inks8(); places8(); stars8(); beams8(); un_n = un_y = 0; for (int k = 0; k < 5; k++) next8[k].h = 0, flare8[k].big = flare8[k].small = 0; first8 = 0; x8 = 800 + CW8;
	for (int k = 0; k < 15; k++) light8(k);
	if (DIAG) printf("made: the nebula %lu, the words %lu, the letters %lu, the rest %lu\n", (unsigned long)(t1 - from), (unsigned long)(t2 - t1), (unsigned long)(t3 - t2), (unsigned long)(SYS_US - t3));
	while (SYS_US - from < 2500000) if (keys()) break;
	int wx[2] = { 0, 0 }, wy[2] = { 0, 0 }, t = 0, step = 0, late = 0, bar_was = 0, b = 0, loose = 0; uint32_t most = 0; int32_t u = -1;
	BLT_KEY = 0;
	while (VID_LINE & 0x8000) ;
	while (!(VID_LINE & 0x8000)) ;
	VID_WIN[0].ctrl = 0; VID_WIN[1].ctrl = 0;
	song_start(song8, 1);
	uint32_t at = SYS_US, last = at;
	for (;; t++) {
		pal256(pal8);                        /* still in the blanking */
		while (last - at >= STEP8_US) { at += STEP8_US; if (++step == BARS8 * 16) step = 0; }
		if ((step >> 4) != bar_was) {
			if (late || DIAG) printf("bar %d: %lu us, late %d, letters made %d, u %ld\n", bar_was, (unsigned long)most, late, un_n, (long)u);
			bar_was = step >> 4; most = 0; late = 0;
		}
		/* what the last frame made is shown now */
		if (t) { win(6, -wx[b], -wy[b], SKY8W, SKY8H, sky8[b], SKY8W, (uint16_t)(WIN_EN | WIN_CLUT8 | WIN_ALPHA(t < 64 ? t * 4 : 255))); show8(); }
		win(5, 0, STRIPY, 800, STRIPH, page8[b] + EDGE8 * 2, STR8, (uint16_t)(t < 66 ? 0 : WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255)));
		b ^= 1; uint32_t pg = page8[b];
		blt_wait(); BLT_COLOR = 0xFF000000; jin = jout = jobs8;
		unline8(pg, b); wavet8[b] = t;
		if (t >= 60) line8(pg, t);
		if (un_n >= 33 * 5 && t > 200) {      /* they open when their first half is made; the whole is made long before they turn over */
			if (u < T8(340) || un_n == 5 * ANG8) u++;
			if (u > 0 && ++loose == TURNS8) loose = 0;
			letters8(u, loose - EACH8);
		}
		wx[b] = 48 + (int)(M(S(t / 3), 46) >> 14); wy[b] = 36 + (int)(M(S(t / 4 + 256), 34) >> 14);
		unsky(b); sky(b, t, wx[b], wy[b]); light8(t);
		if (un_n < 5 * ANG8) unpack(last + 15000);         /* beside the blitter, too */
		while (jout != jin) { blt_wait(); start8(); }
		blt_wait();
		{ uint32_t now = SYS_US; if (now - last > most) most = now - last; }
		while (VID_LINE & 0x8000) ;
		while (!(VID_LINE & 0x8000)) ;
		uint32_t now = SYS_US;
		if (now - last > 25000) { lost++; late++; }
		last = now;
		if (keys()) break;
	}
	blt_wait();
}
