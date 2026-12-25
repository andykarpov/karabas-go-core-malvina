/* Letters and lines of text. A font of lora.dat (tools/art.py): how many, their height, {width, advance, shift} of each, then 4 bits a pixel. */
#include "lora.h"
int32_t sin16(uint16_t a) { int i = a >> 6; int32_t p = sin1k[i], q = sin1k[(i + 1) & 1023]; return p + (((q - p) * (a & 63)) >> 6); }
void ramp(uint32_t *to, int n, const uint32_t *stop, int stops)
{
	for (int i = 0; i < n; i++) { int p = n > 1 ? i * (stops - 1) * 256 / (n - 1) : 0, k = p >> 8; to[i] = k >= stops - 1 ? stop[stops - 1] : mix(stop[k], stop[k + 1], p & 255); }
}
void inks(uint16_t (*ink)[16], int h, int y0, int y1, const uint32_t *stop, int stops, uint32_t line)
{
	for (int y = 0; y < h; y++) {
		int p = y <= y0 ? 0 : y >= y1 ? (stops - 1) * 256 : (y - y0) * (stops - 1) * 256 / (y1 - y0), k = p >> 8; uint32_t c = k >= stops - 1 ? stop[stops - 1] : mix(stop[k], stop[k + 1], p & 255);
		ink[y][0] = 0;
		for (int l = 1; l < 16; l++) ink[y][l] = l < 8 ? argb4(line, l * 15 / 7) : argb4(mix(line, c, (l - 7) * 32), 15);
	}
}
static uint16_t half2(uint16_t a, uint16_t b)    /* between two pixels, by their alpha */
{
	int p = a >> 12, q = b >> 12, s = p + q; if (!s) return 0;
	uint16_t r = (uint16_t)((s + 1) >> 1) << 12;
	for (int k = 8; k >= 0; k -= 4) r |= (uint16_t)((((a >> k & 15) * p + (b >> k & 15) * q) + s / 2) / s) << k;
	return r;
}
int font(font_t *f, const char *name, const uint16_t (*ink)[16], int half)
{
	uint32_t l = res_ram(name, big, BIG); if (!l) return 0;
	const int16_t *q = (const int16_t *)big; f->n = q[0]; f->h = q[1]; q += 2;
	uint32_t sum = 0; for (int i = 0; i < f->n; i++, q += 3) { f->g[i].w = q[0]; f->g[i].adv = q[1]; f->g[i].dx = q[2]; sum += (uint32_t)q[0]; }
	const uint8_t *s = (const uint8_t *)q; int H = f->h + 1; uint32_t at = 0, len = 0; static uint16_t up[256], row[256];
	for (int i = 0; i < f->n; i++) {
		gl_t *g = &f->g[i]; uint32_t n = (uint32_t)g->w * 2 * (uint32_t)H; if (!n) continue;
		for (int k = 0; k <= (half != 0); k++) { if (len < n) { len = n > 262144 ? n : 262144; at = whole(len); } g->at[k] = at; at += n; len -= n; }
		if (!half) g->at[1] = g->at[0];
		for (int x = 0; x < g->w; x++) up[x] = 0;
		for (int y = 0; y < H; y++) {
			if (y < f->h) for (int x = 0; x < g->w; x += 2, s++) { row[x] = ink[y][*s >> 4]; row[x + 1] = ink[y][*s & 15]; } else for (int x = 0; x < g->w; x++) row[x] = 0;
			uint32_t to = (uint32_t)y * (uint32_t)g->w * 2; vram_at(g->at[0]); copy32((void *)VRAM(g->at[0] + to), row, (uint32_t)g->w >> 1);
			if (half) { for (int x = 0; x < g->w; x++) { uint16_t v = row[x]; row[x] = v == up[x] ? v : half2(v, up[x]); up[x] = v; } vram_at(g->at[1]); copy32((void *)VRAM(g->at[1] + to), row, (uint32_t)g->w >> 1); }
		}
	}
	(void)sum; return 1;
}
int cfont(font_t *f, const char *name, const int16_t *q)
{
	uint32_t n = 0; f->n = q[0]; f->h = q[1]; q += 2;
	for (int i = 0; i < f->n; i++, q += 3) { gl_t *g = &f->g[i]; g->w = q[0]; g->adv = q[1]; g->dx = q[2]; g->at[0] = n; n += (uint32_t)g->w * 2 * (uint32_t)f->h; }
	uint32_t at = whole(n); for (int i = 0; i < f->n; i++) f->g[i].at[0] = f->g[i].at[1] = f->g[i].at[0] + at;
	return res_vram(name, at);
}
void line_new(line_t *l, const font_t *f, const uint8_t *text, int len) { memset(l, 0, sizeof *l); l->f = f; l->text = text; l->len = len; l->x = 800; }
void line_go(line_t *l, int speed)
{
	l->x -= speed;
	for (;;) { int w = l->f->g[l->text[l->first]].adv; if (l->x + w > -EDGE + 8) break; l->x += w; if (++l->first == l->len) l->first = 0; }
}
void line_draw(line_t *l, uint32_t page, int h, int (*y2)(int x, int i))
{
	int i = l->first, x = l->x, n = 0, b = l->page[0] == page || !l->page[0] ? 0 : 1; l->page[b] = page;
	for (int k = 0; k < l->n[b]; k++) fill(l->was[b][k].at, 2048, l->was[b][k].w, l->f->h + 1, 0);
	blt_wait(); BLT_KEY = 0;
	while (x < 800 + 24) {
		const gl_t *g = &l->f->g[l->text[i]];
		if (g->w) { int y = y2(x + (g->adv >> 1), i), t = y >> 1, px = x + g->dx + EDGE; if (px >= 0 && px + g->w <= 1024 && t >= 0 && t + l->f->h < h && n < 72) { uint32_t at = page + (uint32_t)t * 2048 + (uint32_t)px * 2; blt(BLT_COPY_KEY, g->at[y & 1], g->w * 2, at, 2048, g->w, l->f->h + 1); l->was[b][n].at = at; l->was[b][n++].w = g->w; } }
		x += g->adv; if (++i == l->len) i = 0;
	}
	l->n[b] = n;
}
#define ROUND 1600                           /* the strip goes round by 1600; what is drawn at p is also at p - 1600, cut to the strip */
#define LONG (ROUND + 800 + 300)
void ring_new(ring_t *r, const font_t *f, const uint8_t *text, int len, uint32_t clear)
{
	r->f = f; r->text = text; r->len = len; r->i = 0; r->stride = LONG * 2; r->under = clear; r->at = whole((uint32_t)r->stride * (uint32_t)f->h); r->x = 0; r->to = 800; r->span = 0;
	for (int x = 0; x < LONG; x += 1000) fill(r->at + (uint32_t)x * 2, r->stride, LONG - x < 1000 ? LONG - x : 1000, f->h, clear);
}
uint32_t ring_go(ring_t *r, int speed)       /* a letter is drawn when its place is just beyond the right edge; its columns are wiped first */
{
	r->x += (uint32_t)speed; r->to -= speed; if (r->x >= ROUND) r->x -= ROUND;
	while (r->to < 800 + 16) {
		const gl_t *g = &r->f->g[r->text[r->i]]; if (++r->i == r->len) r->i = 0;
		int end = g->w + g->dx > g->adv ? g->w + g->dx : g->adv, h = r->f->h;
		for (int k = 0; k < 2; k++) {
			int p = (int)r->x + r->to - k * ROUND, a = p + r->span, b = p + end + 8, s = p + g->dx, c = 0;
			if (a < 0) a = 0;
			if (b > LONG) b = LONG;
			if (b > a) fill(r->at + (uint32_t)a * 2, r->stride, b - a, h, r->under);
			if (s < 0) c = -s;
			int w = s + g->w > LONG ? LONG - s : g->w;
			if (w > c) { blt_wait(); BLT_KEY = 0; blt(BLT_COPY_KEY, g->at[0] + (uint32_t)c * 2, g->w * 2, r->at + (uint32_t)(s + c) * 2, r->stride, w - c, h); }
		}
		r->span = end + 8 - g->adv; r->to += g->adv;
	}
	return r->at + r->x * 2;
}
