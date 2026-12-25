/* Part 8: seventeen gold balls fly along a curve; what makes the curve is on four displays, and there are keys that change it (the text does not tell which:
 * Q A, W S, E D, R F, also the arrows). Below a slanted red line on a wave.
 * Windows: 0 the balls with their shadows, 1 the line, 6 the floor with the displays, 7 the sky. */
#include "lora.h"
#include "art/part8.h"
#define N8 17
#define AIR 412                              /* lines of the balls' window */
#define TXT 478
#define TALL (600 - TXT)
static uint32_t page[2], nums, floor8; static struct { int n; struct { uint32_t at; int w, h; } r[N8 * 2]; } was[2];
static void put(int b, uint32_t from, int x, int y, int w, int h)
{
	if (x < 0 || y < 0 || x + w > 800 || y + h > AIR) return;
	uint32_t to = page[b] + (uint32_t)y * 1600 + (uint32_t)x * 2; blt(BLT_COPY_KEY, from, w * 2, to, 1600, w, h); int n = was[b].n++; was[b].r[n].at = to; was[b].r[n].w = w; was[b].r[n].h = h;
}
static void hex(int i, int v)
{
	for (int k = 0; k < 2; k++) blt(BLT_COPY, nums + (uint32_t)(k ? v & 15 : v >> 4 & 15) * (HEX8_W * HEX8_H * 2), HEX8_W * 2, floor8 + (uint32_t)(HEX8_Y - FLOOR8) * 1600 + (uint32_t)(HEX8_X + i * 194 + k * HEX8_ADV) * 2, 1600, HEX8_W, HEX8_H);
}
static int sway(int x, int i) { (void)i; return 2 * 38 + wave(x + (int)tick60 * 3, 40) + wave(x / 3 - (int)tick60 * 2, 18); }
void part8(void)
{
	static font_t f; static line_t l; static uint16_t ink[64][16]; static const uint32_t red[3] = { 0xFFD0C0, 0xFF3A2A, 0xA00414 }; memset(was, 0, sizeof was);
	uint32_t sky = whole(4800u * FLOOR8), gold = whole(GOLD8), shade = whole(SHADE8), strip[2]; floor8 = whole(1600u * (600 - FLOOR8)); nums = whole(HEX8_W * HEX8_H * 32);
	for (int i = 0; i < 2; i++) { page[i] = whole(1600 * AIR); strip[i] = whole(2048 * TALL); fill(page[i], 1600, 800, AIR, 0); fill(strip[i], 2048, 1024, TALL, 0); }
	inks(ink, 43, 3, 32, red, 3, 0x1A0004);
	if (!res_vram("sky8", sky) || !res_vram("floor8", floor8) || !res_vram("hex8", nums) || !res_vram("gold8", gold) || !res_vram("shade8", shade) || !font(&f, "red8", ink, 1)) return;
	static const uint8_t key[4][4] = { { 20, 4, 79, 80 }, { 26, 22, 82, 81 }, { 8, 7, 0, 0 }, { 21, 9, 0, 0 } }; int v[4] = { 0x0A, 0x08, 0x00, 0x3A }; int32_t now[4]; for (int i = 0; i < 4; i++) { hex(i, v[i]); now[i] = v[i] << 8; }
	line_new(&l, &f, text8, TEXT8_LEN); if (!song(8)) return;
	uint32_t ax = 0, ay = 0, as = 0; int hold = 0; fresh();
	for (int t = 0; ; t++) {
		int b = t & 1, in = t < 90 ? t * 256 / 90 : 256; for (int i = 0; i < was[b].n; i++) fill(was[b].r[i].at, 1600, was[b].r[i].w, was[b].r[i].h, 0);
		was[b].n = 0; blt_wait(); BLT_KEY = 0;
		int any = 0; for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) if (key[i][k] && held[key[i][k]]) { any = 1; if (hold == 0 || (hold > 20 && !(hold & 3))) { v[i] = (v[i] + (k & 1 ? -1 : 1)) & 255; hex(i, v[i]); } }
		hold = any ? hold + 1 : 0;
		for (int i = 0; i < 4; i++) { int32_t d = ((v[i] << 8) - now[i]) & 0xFFFF; if (d & 0x8000) d -= 0x10000; now[i] = (now[i] + (d >> 4) + (d > 0 && d < 16)) & 0xFFFF; }                   /* 256 is the circle; they glide to what is shown */
		ax += 290; ay += 215; as += 180; static struct { int16_t x, y, r; } p[N8]; uint8_t ord[N8];
		for (int i = 0; i < N8; i++) {
			int r = 22 + (int)((sin16((uint16_t)(as + (uint32_t)i * 7300)) * 12) >> 14); r = r < 10 ? 10 : r > 35 ? 35 : r;
			p[i].x = (int16_t)(400 + (int)((sin16((uint16_t)(ax + (uint32_t)now[2] + (uint32_t)i * (uint32_t)now[0])) * 330) >> 14)); p[i].y = (int16_t)(198 + (int)((sin16((uint16_t)(ay + (uint32_t)now[3] + (uint32_t)i * (uint32_t)now[1])) * 146) >> 14)); p[i].r = (int16_t)r;
			if (in < 256) p[i].y = (int16_t)(p[i].y - ((256 - in) * (256 - in) >> 7));
			int k = i; while (k && p[ord[k - 1]].r > r) { ord[k] = ord[k - 1]; k--; } ord[k] = (uint8_t)i;
		}
		for (int i = 0; i < N8; i++) { const uint32_t *g = shade8_at[p[i].r - 10]; int n = (int)(g[0] & 255), h = (int)(g[0] >> 8); put(b, shade + g[1], p[i].x + 14 - (n >> 1), 401 - (h >> 1), n, h); }
		for (int k = 0; k < N8; k++) { int i = ord[k]; const uint32_t *g = gold8_at[p[i].r - 10]; int n = (int)g[0]; put(b, gold + g[1], p[i].x - (n >> 1), p[i].y - (n >> 1), n, n); }
		line_go(&l, 5); line_draw(&l, strip[b], TALL, sway); show(); int a = t < 64 ? t * 4 : 255; uint32_t pan = (uint32_t)(t >> 1) % 1600;
		win(0, 0, 0, 800, AIR, page[b], 1600, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255)); win(1, 0, TXT, 800, TALL, strip[b] + EDGE * 2, 2048, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255));
		if (t < 64) VID_WIN[0].ctrl = VID_WIN[1].ctrl = 0;
		win(6, 0, FLOOR8, 800, 600 - FLOOR8, floor8, 1600, WIN_EN | WIN_RGB565 | WIN_ALPHA(a)); win(7, 0, 0, 800, FLOOR8, sky + pan * 2, 4800, WIN_EN | WIN_RGB565 | WIN_ALPHA(a));
		if (keys()) return;
	}
}
