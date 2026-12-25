/* Part 6: an oscilloscope; the text runs along its wave, later two texts along two waves that cross. The knobs turn as the waves change.
 * Windows: 0 the letters, 7 the device; sprite 0 the lamp. */
#include "lora.h"
#include "art/part6.h"
#define SX 102
#define SY 38
#define SW 442
#define SH 348
#define PW 512                               /* a page: the glass begins at 32 */
#define BEAM 50                              /* a step of the curve is 10 */
/* everything that moves is counted in sixteenths of a pixel and shown by quarters: each letter is made at 4 x 4 places between the pixels */
typedef struct { const uint8_t *text; int len, first; int32_t s; int amp, freq, phase, mid; } beam_t;      /* freq, phase: 65536 is the circle */
typedef struct { uint32_t at; int16_t size, w, h, dx, dy, adv; } fine_t;
static fine_t f[80], halo[80]; static struct { int n; uint32_t at[80]; uint8_t w[80], h[80]; } was[2]; static uint16_t hyp[512];
static int fine(fine_t *g, const char *name, const uint16_t *ink)
{
	static uint8_t mid[4][256], flat[64 * 64]; static uint16_t to[4][256], row[64];      /* the shifts are 1/8, 3/8, 5/8, 7/8: so none of them is sharper than its neighbour */
	if (!res_ram(name, big, BIG)) return 0;
	const int16_t *q = (const int16_t *)big; int n = q[0], h = q[1]; q += 2; const uint8_t *s = (const uint8_t *)(q + n * 3);
	for (int k = 0; k < 4; k++) for (int i = 0; i < 256; i++) { int v = ((i & 15) * (7 - 2 * k) + (i >> 4) * (2 * k + 1) + 4) >> 3; mid[k][i] = (uint8_t)v; to[k][i] = ink[v]; }
	for (int i = 0; i < n; i++, q += 3, g++) {
		int w = q[0]; g->w = w ? (int16_t)(w + 2) : 0; g->adv = q[1]; g->dx = q[2]; if (!w) continue;
		int a = 0, z = h; for (; ; a++) { int x = 0; while (x < w / 2 && !s[a * (w / 2) + x]) x++; if (x < w / 2) break; }        /* only the lines that are not clear */
		for (; ; z--) { int x = 0; while (x < w / 2 && !s[(z - 1) * (w / 2) + x]) x++; if (x < w / 2) break; }
		int rows = z - a, high = rows + 1; g->dy = (int16_t)a; g->h = (int16_t)high; g->size = (int16_t)((w + 2) * 2 * high); g->at = whole((uint32_t)g->size * 16);
		for (int k = 0; k < 4; k++) {
			const uint8_t *p = s + a * (w / 2); uint8_t *o = flat;
			for (int y = 0; y < rows; y++) { unsigned v = 0; for (int x = 0; x < w; x += 2) { uint8_t b = *p++; v = (v << 4 & 0xF0) | b >> 4; *o++ = mid[k][v]; v = (v << 4 & 0xF0) | (b & 15); *o++ = mid[k][v]; } *o++ = mid[k][v << 4 & 0xF0]; *o++ = 0; }
			for (int x = 0; x < w + 2; x++) *o++ = 0;
			for (int j = 0; j < 4; j++) {
				uint32_t d = g->at + (uint32_t)(j * 4 + k) * (uint32_t)g->size; const uint16_t *t = to[j]; const uint8_t *c = flat, *u = flat + rows * (w + 2);        /* above the first line is the empty one */
				vram_at(d); for (int y = 0; y < high; y++) { for (int x = 0; x < w + 2; x++) row[x] = t[*u++ << 4 | *c++]; if (!y) u = flat; copy32((void *)VRAM(d), row, (uint32_t)(w + 2) >> 1); d += (uint32_t)(w + 2) * 2; }
			}
		}
		s += w * h / 2;
	}
	return 1;
}
static struct { const fine_t *g; int x, y; } let[80];
static inline int muldiv(int a, int b, int c) { int32_t r = (int16_t)a; __asm__("muls.w %1,%0\n\tdivs.w %2,%0" : "+d"(r) : "dmi"((int16_t)b), "dmi"((int16_t)c) : "cc"); return (int16_t)r; }       /* the 68000's own 16 bits: the library's take the frame */
static uint32_t page[2], knobs, dev; static int lets; static int face[5] = { -1, -1, -1, -1, -1 };
static void turn(int i, int v)               /* 0..95 */
{
	static const int16_t xy[5][2] = { { 104, 466 }, { 300, 466 }, { 496, 466 }, { 692, 466 }, { 680, 248 } };
	v = v < 0 ? 0 : v > KNOBS6 - 1 ? KNOBS6 - 1 : v; if (v == face[i]) return;
	face[i] = v; blt_wait(); BLT_KEY = 0xF81F; blt(BLT_COPY_KEY, knobs + (uint32_t)v * (KNOB6 * KNOB6 * 2), KNOB6 * 2, dev + (uint32_t)(xy[i][1] - KNOB6 / 2) * 1600 + (uint32_t)(xy[i][0] - KNOB6 / 2) * 2, 1600, KNOB6, KNOB6); blt_wait(); BLT_KEY = 0;
}
static void place(int b, const fine_t *g, int x, int y)       /* x, y: sixteenths */
{
	x = (x + 2) >> 2; y = (y + 2) >> 2; uint32_t to = page[b] + (uint32_t)((y >> 2) + g->dy) * (PW * 2) + (uint32_t)((x >> 2) + g->dx) * 2;
	blt(BLT_COPY_KEY, g->at + (uint32_t)mul((int16_t)((y & 3) << 2 | (x & 3)), g->size), g->w * 2, to, PW * 2, g->w, g->h);
}
static int beam(beam_t *m, int b, int speed) /* 1: the text is over */
{
	int16_t y[BEAM + 1]; int len[BEAM + 1]; int a = m->phase; len[0] = 0;
	for (int i = 0; i <= BEAM; i++, a += m->freq) { y[i] = (int16_t)(m->mid + ((mul((int16_t)sin16((uint16_t)a), (int16_t)m->amp) + 8192) >> 14)); if (i) { int d = y[i] - y[i - 1]; if (d < 0) d = -d; len[i] = len[i - 1] + hyp[d > 511 ? 511 : d]; } }
	int adv = f[1].adv << 4, all = len[BEAM]; m->s -= speed; while (m->s < -adv) { m->s += adv; m->first++; }
	int k = 0, i = m->first; blt_wait(); BLT_KEY = 0;
	for (int s = (int)m->s; s < all; s += adv, i++) {
		if (i < 0 || s < 0) continue;
		if (i >= m->len) break;
		const fine_t *g = &halo[m->text[i]]; if (!g->w) continue;
		while (k < BEAM - 1 && len[k + 1] <= s) k++;
		int e = len[k + 1] - len[k], p = s - len[k], x = k * 160 + muldiv(p, 160, e) + (32 - 24) * 16, yy = y[k] + muldiv(y[k + 1] - y[k], p, e) - 20 * 16;       /* the middle of a letter on the beam */
		int px = ((x + 2) >> 4) + g->dx, py = ((yy + 2) >> 4) + g->dy; if (px < 0 || px + g->w > PW || py < 0 || py > SH - g->h || lets >= 80) continue;
		place(b, g, x, yy); was[b].at[lets] = page[b] + (uint32_t)py * (PW * 2) + (uint32_t)px * 2; was[b].w[lets] = (uint8_t)g->w; was[b].h[lets] = (uint8_t)g->h; let[lets].g = &f[m->text[i]]; let[lets].x = x; let[lets++].y = yy;
	}
	return m->first >= m->len;
}
static void cores(int b)
{
	for (int i = 0; i < lets; i++) if (let[i].g->w) place(b, let[i].g, let[i].x, let[i].y);
	was[b].n = lets;
}
#define SWAY(rate, from, amp) ((mul((int16_t)sin16((uint16_t)(t * (rate) + (from))), (int16_t)(amp)) + 8192) >> 14)
void part6(void)
{
	static uint16_t ink[2][16]; static beam_t one, two; dev = whole(960000); knobs = whole(KNOB6 * KNOB6 * 2 * KNOBS6); uint32_t led = whole(2048);
	for (int i = 0; i < 2; i++) { page[i] = whole(PW * 2 * SH); fill(page[i], PW * 2, PW, SH, 0); was[i].n = 0; }
	for (int i = 0; i < 5; i++) face[i] = -1;
	for (int i = 0, r = 160; i < 512; i++) { while ((r + 1) * (r + 1) <= 160 * 160 + i * i) r++; hyp[i] = (uint16_t)r; }
	for (int y = 0; y < 2; y++) { ink[y][0] = 0; for (int i = 1; i < 16; i++) ink[y][i] = i < 8 ? argb4(mix(0x10C850, 0x30FF70, i * 32), i + (i >> 1)) : argb4(mix(0x40FF78, 0xD8FFE0, (i - 8) * 32), 8 + (i - 8)); }
	if (!res_vram("scope6", dev) || !res_vram("knob6", knobs) || !res_vram("led6", led) || !fine(halo, "halo6", ink[0]) || !fine(f, "abc6", ink[1]) || !song(6)) return;
	int two_ = 0, lamp = 0; memset(&one, 0, sizeof one); one.text = text6a; one.len = TEXT6A_LEN; one.s = 560 * 16; fresh();
	for (int t = 0; ; t++) {
		int b = t & 1; for (int i = 0; i < was[b].n; i++) fill(was[b].at[i], PW * 2, was[b].w[i], was[b].h[i], 0);
		lets = 0;
		int ka = SWAY(48, 0, 640), kb = SWAY(80, 16384, 544), kx = SWAY(32, 6400, 7680), kf = SWAY(26, 44800, 320), grow = t < 200 ? t * 256 / 200 : 256;     /* what the hands do */
		one.freq = 960 + kf; one.phase = t * 320 + kx + 6400; one.amp = (78 * 16 + ka) * grow >> 8; one.mid = 174 * 16 + (two_ ? 0 : SWAY(43, 0, 320)); int end = beam(&one, b, 48);
		if (two_) { two.freq = one.freq; two.phase = one.phase + 32768 + SWAY(21, 0, 3840); two.amp = 78 * 16 + kb; two.mid = 174 * 16; end &= beam(&two, b, 48); }
		cores(b);
		if (end) { two_ ^= 1; one.text = two_ ? text6b : text6a; one.len = two_ ? TEXT6B_LEN : TEXT6A_LEN; one.first = 0; one.s = 560 * 16; two = one; two.text = text6c; two.len = TEXT6C_LEN; }
		turn(0, 48 + (ka >> 4)); turn(1, 48 + (two_ ? kb >> 4 : ka >> 5)); turn(2, 48 + kx * 3 / 512); turn(3, 48 + (two_ ? kb >> 5 : SWAY(43, 0, 40))); turn(4, 48 + kf / 7);
		int l = song_level[9]; lamp = l > lamp ? l : lamp - (lamp >> 4) - 1; if (lamp < 0) lamp = 0;
		show(); int a = t < 64 ? t * 4 : 255; win(7, 0, 0, 800, 600, dev, 1600, WIN_EN | WIN_RGB565 | WIN_ALPHA(a));
		win(0, SX, SY, SW, SH, page[b] + 64, PW * 2, t > 64 ? WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255) : 0); sprite(0, 586 + 148 + 15 - 16, 136 + 8 - 16, lamp > 40 && t > 64 ? led : 0);
		if (keys()) return;
	}
}
