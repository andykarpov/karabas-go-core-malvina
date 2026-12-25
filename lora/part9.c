/* Part 9: the cards of the five authors come one after another, each portrait lives a little (they blink, the eyes in the helmet look aside, the hand plays);
 * behind them silk that shimmers, below the line with little pictures of the parts.
 * Windows: 0 the card, 1 the one that comes, 2 the line, 7 the silk (its palette goes round). Sprites: glints on the golden name. */
#include "lora.h"
#include "art/part9.h"
#define TXT 446
#define STAY 660                             /* frames from card to card */
#define TURN 64
static const uint32_t sets[4][8] = {
	{ 0x0C0628, 0x3A1080, 0x9A28C0, 0x4A1490, 0x0A0C3C, 0x1440A0, 0x2A1C88, 0x120834 }, { 0x06102C, 0x0A3C80, 0x18A0B8, 0x105090, 0x0A0C3C, 0x5A1CA0, 0x301478, 0x0A0A30 },
	{ 0x1C0428, 0x700C58, 0xD02C70, 0x7A1050, 0x20083C, 0x4020A8, 0x301070, 0x160630 }, { 0x100A30, 0x3018A0, 0x4A60E0, 0x302090, 0x1A0634, 0x8A1C98, 0x501070, 0x140628 } };
static uint32_t ring9[256];
static void colours(int t, int all)
{
	int k = t / 1500 & 3, f = t % 1500 - 900; if (f < 0) f = 0; f = f * 256 / 600; static uint32_t c[9]; static int was = -1, at;
	if (was != f || all) { was = f; for (int i = 0; i < 9; i++) c[i] = mix(sets[k][i & 7], sets[(k + 1) & 3][i & 7], f); }
	for (int n = all ? 256 : 8; n; n--) { at = (at + 1) & 255; int p = at * 8; ring9[at] = mix(c[p >> 8], c[(p >> 8) + 1], p & 255); }
}
static uint32_t card[5], pose[5], rnd = 1991;
static int is[5];                            /* the pose that is drawn */
static void stand(int n, int p) { if (is[n] == p) return; is[n] = p; int w = box9[n].w, h = box9[n].h; blt(BLT_COPY, pose[n] + (uint32_t)(p * h) * (uint32_t)w * 2, w * 2, card[n] + (uint32_t)box9[n].y * 1600 + (uint32_t)box9[n].x * 2, 1600, w, h); }
static int any(int n) { rnd = rnd * 69069 + 1; return (int)((rnd >> 16) * (uint32_t)n >> 16); }
static int live(int n, int t)                /* which pose now */
{
	static int next, from, look, to; if (t == 0) { next = 90; look = to = 0; }
	if (n == 4) return t < 30 ? 0 : (t - 30) / 3 & 7;
	if (t < next) { if (n != 2) return 0; } else if (n != 2) { int k = t - next; static const uint8_t lid[12] = { 1, 1, 1, 2, 2, 2, 2, 1, 1, 1, 0, 0 }; if (k < 12) return lid[k]; next = t + (any(4) ? 100 + any(160) : 14); return 0; }
	if (n == 2) {                            /* -2 .. 2, a step in 5 frames */
		if (t >= next) { to = look ? 0 : any(2) ? 2 : -2; next = t + 60 + any(90); from = t; }
		if (look != to && (t - from) % 5 == 4) look += to > look ? 1 : -1;
		return look == -2 ? 1 : look == -1 ? 2 : look == 1 ? 3 : look == 2 ? 4 : 0;
	}
	return 0;
}
void part9(void)
{
	static font_t f; static ring_t r; static uint32_t pal[256]; char name[8] = "card90";
	uint32_t silk = whole(1600u * 600), star = whole(8 * 2048);
	if (!cfont(&f, "abc9", abc9_h) || !res_vram("flash", star) || !res_vram("silk9", silk + 800u * 600)) return;
	for (int y = 0; y < 600; y++) for (int k = 0; k < 2; k++) blt(BLT_COPY, silk + 800u * (uint32_t)(600 + y), 800, silk + (uint32_t)y * 1600 + (uint32_t)k * 800, 1600, 400, 1);
	for (int i = 0; i < 5; i++) {
		card[i] = whole(1600u * CARD9_H); pose[i] = whole((uint32_t)box9[i].w * 2 * (uint32_t)box9[i].h * (uint32_t)box9[i].n); is[i] = 0; name[5] = (char)('0' + i);
		memcpy(name, "card9", 5); if (!res_vram(name, card[i])) return;
		memcpy(name, "pose9", 5); if (!res_vram(name, pose[i])) return;
	}
	ring_new(&r, &f, text9, TEXT9_LEN, 0); colours(0, 1); if (!song(9)) return;
	static struct { int x, y, g; } glint[4]; for (int i = 0; i < 4; i++) glint[i].g = -20 - i * 17;
	uint32_t go = 0; int cur = 4, at = STAY - TURN; fresh();              /* the first card comes as the others do, from an empty place */
	for (int t = 0; ; t++) {
		uint32_t base = ring_go(&r, 6); colours(t, 0); go += 40 + (uint32_t)wave(t / 3, 18);
		int o = (int)(go >> 6), in = t < 100 ? t * 256 / 100 : 256, nx = cur == 4 ? 0 : cur + 1, k = at - (STAY - TURN), off = k <= 0 ? 0 : 400 - wave(256 + k * 512 / TURN, 400);
		for (int i = 0; i < 256; i++) { uint32_t c = ring9[(i - o) & 255]; pal[i] = in < 256 ? mix(0, c, in) : c; }
		show(); pal256(pal); int first = t < STAY && cur == 4;
		if (first) VID_WIN[0].ctrl = 0; else win(0, -off, 10, 800, CARD9_H, card[cur], 1600, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255));
		if (k > 0) win(1, 800 - off, 10, 800, CARD9_H, card[nx], 1600, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255)); else VID_WIN[1].ctrl = 0;
		win(2, 0, TXT, 800, ABC9_H, base, r.stride, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255)); win(7, 0, 0, 800, 600, silk + (uint32_t)(t >> 1) % 800, 1600, WIN_EN | WIN_CLUT8 | WIN_ALPHA(255));
		for (int i = 0; i < 4; i++) {
			int g = ++glint[i].g; if (g == 0) { glint[i].x = 440 + any(250); glint[i].y = 66 + any(56); if (first || k > -50) glint[i].g = -30; }
			if (g > 47) glint[i].g = g = -20 - any(70);
			int z = g < 0 ? -1 : g < 16 ? g >> 1 : g < 48 ? (47 - g) >> 2 : -1; sprite(i, glint[i].x - 16, glint[i].y - 16, z < 0 || first || k > 0 ? 0 : star + (uint32_t)z * 2048);
		}
		if (!first) stand(cur, k > 0 ? is[cur] : live(cur, at));
		if (++at == STAY) { stand(cur, 0); at = 0; cur = nx; }
		if (keys()) return;
	}
}
