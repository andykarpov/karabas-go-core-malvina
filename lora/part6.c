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
typedef struct { const uint8_t *text; int len, first; int32_t s; int amp, freq, phase, mid; } beam_t;
static font_t f, halo; static struct { int n; uint32_t at[80]; uint8_t w[80]; } was[2];
static uint32_t page[2], knobs, dev; static struct { const gl_t *g; int x, y; } let[80]; static int lets; static int face[5] = { -1, -1, -1, -1, -1 };
static void turn(int i, int v)               /* 0..95 */
{
	static const int16_t xy[5][2] = { { 104, 466 }, { 300, 466 }, { 496, 466 }, { 692, 466 }, { 680, 248 } };
	v = v < 0 ? 0 : v > KNOBS6 - 1 ? KNOBS6 - 1 : v; if (v == face[i]) return;
	face[i] = v; blt_wait(); BLT_KEY = 0xF81F; blt(BLT_COPY_KEY, knobs + (uint32_t)v * (KNOB6 * KNOB6 * 2), KNOB6 * 2, dev + (uint32_t)(xy[i][1] - KNOB6 / 2) * 1600 + (uint32_t)(xy[i][0] - KNOB6 / 2) * 2, 1600, KNOB6, KNOB6); blt_wait(); BLT_KEY = 0;
}
static int beam(beam_t *m, int b, int speed) /* 1: the text is over */
{
	int16_t y[BEAM + 1], len[BEAM + 1]; int a = m->phase; len[0] = 0;
	for (int i = 0; i <= BEAM; i++, a += m->freq) { y[i] = (int16_t)(m->mid * 2 + wave(a, m->amp * 2)); if (i) { int d = y[i] - y[i - 1]; if (d < 0) d = -d; d >>= 1; len[i] = (int16_t)(len[i - 1] + (d > 10 ? d + 4 : 10 + ((d * 3) >> 3))); } }
	m->s -= speed; int adv = f.g[1].adv, all = len[BEAM]; while (m->s < -adv) { m->s += adv; m->first++; }
	int k = 0, i = m->first; blt_wait(); BLT_KEY = 0;
	for (int s = (int)m->s; s < all; s += adv, i++) {
		if (i < 0 || s < 0) continue;
		if (i >= m->len) break;
		const gl_t *g = &halo.g[m->text[i]]; if (!g->w) continue;
		while (k < BEAM - 1 && len[k + 1] <= s) k++;
		int e = len[k + 1] - len[k], p = s - len[k], x = k * 10 + p * 10 / e, yy = y[k] + (y[k + 1] - y[k]) * p / e - 2 * 20;       /* the middle of a letter on the beam */
		int px = x + 32 - 24 + g->dx, py = yy >> 1; if (px < 0 || px + g->w > PW || py < 0 || py > SH - f.h - 1 || lets >= 80) continue;
		uint32_t to = page[b] + (uint32_t)py * (PW * 2) + (uint32_t)px * 2; blt(BLT_COPY_KEY, g->at[yy & 1], g->w * 2, to, PW * 2, g->w, f.h + 1); was[b].at[lets] = to; was[b].w[lets] = (uint8_t)g->w; let[lets].g = &f.g[m->text[i]]; let[lets].x = x + 32 - 24; let[lets++].y = yy;
	}
	return m->first >= m->len;
}
static void cores(int b)
{
	for (int i = 0; i < lets; i++) { const gl_t *g = let[i].g; if (g->w) blt(BLT_COPY_KEY, g->at[let[i].y & 1], g->w * 2, page[b] + (uint32_t)(let[i].y >> 1) * (PW * 2) + (uint32_t)(let[i].x + g->dx) * 2, PW * 2, g->w, f.h + 1); }
	was[b].n = lets;
}
void part6(void)
{
	static uint16_t ink[64][16]; static beam_t one, two; dev = whole(960000); knobs = whole(KNOB6 * KNOB6 * 2 * KNOBS6); uint32_t led = whole(2048);
	for (int i = 0; i < 2; i++) { page[i] = whole(PW * 2 * SH); fill(page[i], PW * 2, PW, SH, 0); was[i].n = 0; }
	for (int i = 0; i < 5; i++) face[i] = -1;
	for (int y = 0; y < 64; y++) { ink[y][0] = 0; for (int i = 1; i < 16; i++) ink[y][i] = i < 8 ? argb4(mix(0x10C850, 0x30FF70, i * 32), i + (i >> 1)) : argb4(mix(0x40FF78, 0xD8FFE0, (i - 8) * 32), 8 + (i - 8)); }
	if (!res_vram("scope6", dev) || !res_vram("knob6", knobs) || !res_vram("led6", led) || !font(&halo, "halo6", ink, 1) || !font(&f, "abc6", ink, 1) || !song(6)) return;
	int two_ = 0, lamp = 0; memset(&one, 0, sizeof one); one.text = text6a; one.len = TEXT6A_LEN; one.s = 560; fresh();
	for (int t = 0; ; t++) {
		int b = t & 1; for (int i = 0; i < was[b].n; i++) fill(was[b].at[i], PW * 2, was[b].w[i], f.h + 1, 0);
		lets = 0;
		int ka = wave(t * 3 / 4, 40), kb = wave(t * 5 / 4 + 256, 34), kx = wave(t / 2 + 100, 60), kf = wave(t * 2 / 5 + 700, 5), grow = t < 200 ? t * 256 / 200 : 256;     /* what the hands do */
		one.freq = 15 + kf; one.phase = t * 5 + kx * 2 + 100; one.amp = (78 + ka) * grow >> 8; one.mid = 174 + (two_ ? 0 : wave(t * 2 / 3, 20)); int end = beam(&one, b, 3);
		if (two_) { two.freq = one.freq; two.phase = one.phase + 512 + wave(t / 3, 60); two.amp = 78 + kb; two.mid = 174; end &= beam(&two, b, 3); }
		cores(b);
		if (end) { two_ ^= 1; one.text = two_ ? text6b : text6a; one.len = two_ ? TEXT6B_LEN : TEXT6A_LEN; one.first = 0; one.s = 560; two = one; two.text = text6c; two.len = TEXT6C_LEN; }
		turn(0, 48 + ka); turn(1, 48 + (two_ ? kb : ka / 2)); turn(2, 48 + kx * 3 / 4); turn(3, 48 + (two_ ? kb / 2 : wave(t * 2 / 3, 40))); turn(4, 48 + kf * 8 + wave(t * 2 / 5 + 700, 5));
		int l = song_level[9]; lamp = l > lamp ? l : lamp - (lamp >> 4) - 1; if (lamp < 0) lamp = 0;
		show(); int a = t < 64 ? t * 4 : 255; win(7, 0, 0, 800, 600, dev, 1600, WIN_EN | WIN_RGB565 | WIN_ALPHA(a));
		win(0, SX, SY, SW, SH, page[b] + 64, PW * 2, t > 64 ? WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255) : 0); sprite(0, 586 + 148 + 15 - 16, 136 + 8 - 16, lamp > 40 && t > 64 ? led : 0);
		if (keys()) return;
	}
}
