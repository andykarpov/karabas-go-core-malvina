/* Part 3: a bottle rocks in the evening sea, a line of letters comes up from the water, goes over it in a half of a ring and sinks; all of it is seen in the water.
 * Windows: 0 the bottle, 1 its reflection, 2..5 the page of the letters around those two (two clear layers must not meet), 7 the sea of 256 colours, the glints are 40 of them.
 * The bottle is turned beforehand to 72 places between its two ends: one a frame, there and back. */
#include "lora.h"
#include "art/part3.h"
#define CX 400
#define WATER 350
#define BW 256
#define BH 176
#define SWING 72
#define LEFT 144                             /* the page of the letters: 512 wide, from here */
#define PS 1024
typedef struct { uint32_t at; int16_t w, h, x, y; } turned_t;
static void shine(void); static void glints(void);
static turned_t let[PLACES3][CHARS3], deep3[PLACES3 / 4 + 1][CHARS3];     /* for the air; for the water, at every fourth place */
static uint16_t master[256 * 480] __attribute__((aligned(4)));
static uint32_t pic[SWING]; static int16_t box[SWING][2], tall[SWING];     /* its left edge and width; its height over the water */
static uint32_t page[2], refl[2]; static int t3;
static struct { uint32_t at; uint8_t w, h; } was[2][64]; static int nwas[2];
void two3(const uint8_t *p, const uint32_t *t, volatile uint32_t *a, volatile uint32_t *b, int n);     /* t: 256 for the letter, 64 x 256 further those for the water */
void one3(const uint8_t *p, const uint32_t *t, volatile uint32_t *a, int n);
void turn3(const uint16_t *master, int32_t ac, int32_t al, int32_t dac, int32_t dal, volatile uint16_t *a, volatile uint16_t *b, int n);

static uint32_t two[2][64][256];              /* two points of 4 bits -> two words, by the height on the letter; the second is for the water */
static uint32_t pal[256]; static void still(void);
static void tables(void)
{
	static uint16_t ink[2][64][16]; static const uint32_t up[3] = { 0xFFFFFF, 0xFFF08A, 0xFFB01A }, low[3] = { 0xFFD080, 0xD8D0A0, 0xA8C8D8 };
	inks(ink[0], 64, 0, 64, up, 3, 0x5A2A00); inks(ink[1], 64, 0, 64, low, 3, 0x0A2050);
	for (int k = 0; k < 2; k++) for (int y = 0; y < 64; y++) for (int b = 0; b < 256; b++) { uint32_t v = (uint32_t)ink[k][y][b >> 4] << 16 | ink[k][y][b & 15]; if (k) v = (v & 0x0FFF0FFF) | ((v >> 1 & 0x70007000) + ((v >> 3) & 0x10001000)); two[k][y][b] = v; }
}
static int done, spent;                      /* pieces unpacked; frames it took */
static void ready(uint32_t until)            /* the letters into the video memory, those the text needs first go first, while there is time */
{
	static const uint8_t *p; static const int16_t *q; static int n; static uint32_t room, at; const uint32_t *dir = (const uint32_t *)raw;
	if (done == JOBS3) return;
	if (!done && !spent) { p = 0; room = 0; }
	for (spent++; done < JOBS3 && (int32_t)(until - SYS_US) > 0; ) {
		const job3_t *j = &job3[done]; if (!p) { if ((int32_t)(until - SYS_US) < 3000) return; unlz(raw + dir[1 + done * 2], dir[2 + done * 2], big); q = (const int16_t *)big; p = big + j->n * 8; n = 0; continue; }
		int i = j->from - n * j->step; turned_t *g = &let[i][j->c], *u = i & 3 ? 0 : &deep3[i >> 2][j->c]; int w = q[0], h = q[1]; g->h = (int16_t)h; g->x = q[2]; g->y = q[3]; q += 4; if (u) *u = *g;
		uint32_t z = (uint32_t)(w * h) * 2; if (room < z * 2) { room = 1 << 18; at = whole(room); } g->at = at; at += z; room -= z; vram_at(at);
		volatile uint32_t *d = (volatile uint32_t *)VRAM(g->at), *e = 0; if (u) { u->at = at; at += z; room -= z; e = (volatile uint32_t *)VRAM(at - z) + (z >> 2); } uint32_t f = 0, df = (64u << 16) / (uint32_t)h; int l = w >> 1;
		for (int y = 0; y < h; y++, f += df, p += l, d += l) if (e) { e -= l; two3(p, two[0][f >> 16], d, e, l); } else one3(p, two[0][f >> 16], d, l);
		g->w = (int16_t)w; if (u) u->w = (int16_t)w;
		if (++n == j->n) { p = 0; done++; }
	}
}
static int soon(void)                        /* may the first letter come in: at 0.4 of the pace so far each piece must be ready before its letter comes there */
{
	if (done == JOBS3) return 1;
	if (done < 8) return 0;
	for (int i = done; i < JOBS3; i++) if ((i + 1 - done) * spent * 5 > ((int)job3[i].when - 4) * done * 2) return 0;
	return 1;
}
static void shine(void)                      /* five depths of the sea, four moments of its glints, each at a pace of its own; two brightnesses */
{
	static uint32_t lit[10][33]; if (!lit[0][0]) for (int i = 0; i < 10; i++) for (int k = 0; k < 33; k++) lit[i][k] = mix(glint3[i >> 1], i < 4 ? 0xFFF0C0 : 0xD8E4FF, i & 1 ? k * 7 : k * 21 >> 3);
	for (int i = 0; i < 40; i++) { int k = i & 3, v = 14 + wave(t3 * (3 + k) + k * 300 + (i >> 3) * 130, 18); pal[216 + i] = lit[i >> 2][v < 0 ? 0 : v]; }
}
static void glints(void) { for (int i = 216; i < 256; i++) VID_PALETTE[i] = pal[i]; }
static void still(void) { static uint32_t f; uint32_t n = SYS_FRAME; if (n != f) { t3 += (int)(n - f) > 8 ? 1 : (int)(n - f); f = n; shine(); glints(); } }
static void bottle(int k)                    /* the k-th place: the picture and, under it, the same upside down */
{
	uint16_t a = (uint16_t)(1820 + (sin16((uint16_t)(k * 32768 / (SWING - 1) - 16384)) * 3640 >> 14));      /* 10 degrees and 22 to each side */
	int32_t s = sin16(a), c = sin16((uint16_t)(a + 16384)), half = (int32_t)58 * 16384 / c; int l = 0, r = 0;
	static const int16_t edge[6][2] = { { 0, 58 }, { 40, 55 }, { 66, 48 }, { 88, 29 }, { 106, 20 }, { 173, 21 } };     /* its outline: how high, how far from the axis */
	for (int i = 0; i < 6; i++) { int m = (int)((edge[i][0] * s) >> 14), d = i ? (int)((edge[i][1] * c) >> 14) + 1 : (int)half; if (m - d < l) l = m - d; if (m + d > r) r = m + d; }
	l &= ~1; if (l < -BW / 2) l = -BW / 2; if (r > BW / 2) r = BW / 2; int w = (r - l + 1) & ~1;
	box[k][0] = (int16_t)(l + BW / 2); box[k][1] = (int16_t)w; tall[k] = (int16_t)(173 * c / 16384 + 19 * (s < 0 ? -s : s) / 16384 + 3); pic[k] = whole((uint32_t)w * BH * 4); fill(pic[k], w * 2, w, BH * 2, 0); blt_wait(); vram_at(pic[k]);
	for (int y = 0; y < BH; y++) {
		int32_t v = BH - y, mid = v * s / c; int x0 = (int)(mid - half), x1 = (int)(mid + half); if (x0 < l) x0 = l; if (x1 > l + w) x1 = l + w;      /* v above the water; across the bottle -58..58 */
		int32_t ac = (x0 * c - v * s) * 8 + (128 << 16), al = (360 << 9) - ((v * c + x0 * s) >> 4);     /* two points of the master a pixel: 16.16; 512 bytes a line */
		turn3(master, ac, al, c * 8, -(s >> 4), (volatile uint16_t *)VRAM(pic[k] + (uint32_t)(y * w + x0 - l) * 2), (volatile uint16_t *)VRAM(pic[k] + (uint32_t)((2 * BH - 1 - y) * w + x0 - l) * 2), x1 - x0);
	}
}
static inline int apart(int i) { int j = i + 1 == TEXT3_LEN ? 0 : i + 1; return (half3[text3[i]] + half3[text3[j]] + 16) >> 5; }      /* places from a letter to the next one */
static void ring(int b, int head, int first) /* head: how many places the first letter has gone */
{
	int n = 0; uint32_t pg = page[b] - LEFT * 2;
	for (int k = 0; k < nwas[b]; k++) fill(was[b][k].at, PS, was[b][k].w, was[b][k].h, 0);
	blt_wait(); BLT_KEY = 0;
	for (int i = first, at = head; at >= 0; at -= apart(i), i = i + 1 == TEXT3_LEN ? 0 : i + 1) {
		int c = text3[i], p = PLACES3 - 1 - at; if (!c || p < 0) continue;
		const turned_t *g = &let[p][c]; int x = 0, y = 0; if (!g->w && p & 1) { const int8_t *m = near3[p]; g = &let[p + m[0]][c]; x = m[1]; y = m[2]; }
		if (!g->w) { int f = (p + 2) >> 2 << 2; if (f >= PLACES3) f = (PLACES3 - 1) & ~3; g = &let[f][c]; x = low3[p][0]; y = low3[p][1]; }
		x += g->x; y += g->y; int h = g->h; if (y + h > WATER) h = WATER - y;
		if (h > 0) { uint32_t to = pg + (uint32_t)y * PS + (uint32_t)x * 2; blt(BLT_COPY_KEY, g->at, g->w * 2, to, PS, g->w, h); was[b][n].at = to; was[b][n].w = (uint8_t)g->w; was[b][n++].h = (uint8_t)h; }
		int k = (p + 2) >> 2; if (k > (PLACES3 - 1) / 4) k = (PLACES3 - 1) / 4;
		g = &deep3[k][c]; x = g->x + low3[p][0]; y = g->y + low3[p][1]; h = g->h; if (y + h > WATER) h = WATER - y;
		if (h > 0) {
			int y0 = 2 * WATER - y - h, skip = g->h - h; was[b][n].at = pg + (uint32_t)y0 * PS + (uint32_t)(x - 12) * 2; was[b][n].w = (uint8_t)(g->w + 24); was[b][n++].h = (uint8_t)h;
			for (int q = 0; q < h; q += 8) { int yy = y0 + q, d = yy - WATER; blt(BLT_COPY_KEY, g->at + (uint32_t)mul((int16_t)(skip + q), g->w) * 2, g->w * 2, pg + (uint32_t)yy * PS + (uint32_t)(x + wave(d * 13 - t3 * 9, 1 + (d >> 6)) + wave(d * 31 + t3 * 14, 1 + (d >> 7))) * 2, PS, g->w, h - q < 8 ? h - q : 8); }
		}
	}
	nwas[b] = n;
}
void part3(void)
{
	uint32_t sea = whole(480000); if (!res_vram("sea3", sea) || !res_ram("pal3", pal, 1024)) return;
	t3 = 0; shine();
	pal256(pal); if (!song(3)) return;
	show(); win(7, 0, 0, 800, 600, sea, 800, WIN_EN | WIN_CLUT8 | WIN_ALPHA(255));
	for (int k = 0; k < 2; k++) { page[k] = whole(PS * 600); fill(page[k], PS, 512, 600, 0); refl[k] = whole(BW * BH * 2); fill(refl[k], BW * 2, BW, BH, 0); nwas[k] = 0; }
	if (!res_ram("bottle3", master, sizeof master)) return;
		for (int k = 0; k < SWING; k++) { bottle(k); still(); if (keys()) return; }
	tables(); if (!res_ram("ring3", raw, RAW)) return;
	done = spent = 0; memset(let, 0, sizeof let); memset(deep3, 0, sizeof deep3);
	static struct { int k, rise, x, w, t; } now, next; int side = 0; memset(&now, 0, sizeof now); memset(&next, 0, sizeof next); int head = 0, first = 0, go = 0; fresh();
	for (int t = 0; ; t++, t3++) {
		int b = t3 & 1, k = t % (2 * SWING), rise = t < 120 ? (int)((16384 + sin16((uint16_t)(16384 + t * 32768 / 120))) * BH >> 15) : 0; if (k >= SWING) k = 2 * SWING - 1 - k;
		if (go) head++; else if (!(t & 7) && soon()) go = 1;
		while (head >= PLACES3) { head -= apart(first); if (++first == TEXT3_LEN) first = 0; }
		if (go) ring(b, head, first);
		/* the bottle in the water: strips of 3 lines; the picture is made in two frames, a half in each, and shown for two */
		int half = t & 1; if (!half) { now = next; next.k = k; next.rise = rise; next.x = box[k][0] - 8 < 0 ? 0 : box[k][0] - 8; next.w = box[k][1] + 16; if (next.x + next.w > BW) next.w = BW - next.x; next.t = t3; side ^= 1; }
		{
			int kk = next.k, pw = box[kk][1], deep = tall[kk] - next.rise, y0 = half ? BH / 2 : 0, y1 = half ? BH : BH / 2; if (deep < 0) deep = 0;
			uint32_t to = refl[side]; fill(to + (uint32_t)(y0 * BW + next.x) * 2, BW * 2, next.w, BH / 2, 0); if (y1 > deep) y1 = deep;
			for (int y = y0; y < y1; y += 4) { int d = wave(y * 13 - next.t * 9, 2 + (y >> 6)) + wave(y * 47 + next.t * 14, 1 + (y >> 6)), x = box[kk][0] + d; if (x < 0) x = 0; if (x + pw > BW) x = BW - pw; blt(BLT_COPY, pic[kk] + (uint32_t)((BH + y + next.rise) * pw) * 2, pw * 2, to + (uint32_t)(y * BW + x) * 2, BW * 2, pw, y1 - y < 4 ? y1 - y : 4); }
		}
		shine();
		ready(frame_us() + 12300); show(); glints();
		int pw = box[k][1], x0 = now.x < box[k][0] ? now.x : box[k][0], w = now.x + now.w > box[k][0] + pw ? now.x + now.w : box[k][0] + pw; w -= x0;
		int bx = CX - BW / 2 + x0, px = CX - BW / 2 + box[k][0], top = tall[k] - rise > 0 ? tall[k] - rise : 0, by = WATER - top; uint32_t p = page[b] - LEFT * 2; const uint16_t on = WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255); int show_b = rise < BH;
		win(0, px, by, pw, top, pic[k] + (uint32_t)((BH - tall[k]) * pw) * 2, pw * 2, show_b && top ? on : 0); win(1, CX - BW / 2 + now.x, WATER, now.w, BH - rise, refl[side ^ 1] + (uint32_t)now.x * 2, BW * 2, show_b && now.w ? WIN_EN | WIN_ARGB4444 | WIN_ALPHA(150) : 0);
		/* the side pieces go down to the water by the bottle, and further by its reflection, which is 8 wider each way: so they keep to the reflection's edges */
		win(2, LEFT, 0, bx - LEFT, 600, page[b], PS, on); win(3, bx + w, 0, LEFT + 512 - bx - w, 600, p + (uint32_t)(bx + w) * 2, PS, on); win(4, bx, 0, w, by, p + (uint32_t)bx * 2, PS, on); int b1 = WATER + BH - rise; win(5, bx, b1, w, 600 - b1, p + (uint32_t)b1 * PS + (uint32_t)bx * 2, PS, on);
		win(7, 0, 0, 800, 600, sea, 800, WIN_EN | WIN_CLUT8 | WIN_ALPHA(255));
		if (keys()) return;
	}
}
