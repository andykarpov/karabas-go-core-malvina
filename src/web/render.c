/* Malvina in the browser (О73): the frame of video_render (src/emu/gpu.c), the same pixels, faster. A row is cut
 * into runs where the layer, the shadow and the palette stay the same; the opaque ones are plain loops. gpu.c is
 * the reference (docs/HW.md, the RTL's benches): a change there comes here, test/run.sh compares the two. */
#include <string.h>
#include "malvina.h"
#include "render.h"

static uint32_t pal[256];               /* 0x00RRGGBB, as the registers hold it */

static inline int a256(int a) { return a + (a >> 7); }
static inline int mix(int s, int d, int a) { int k = a256(a); return (s * k + d * (256 - k)) >> 8; }
static inline int darken(int c, int st) { return c - ((c * st) >> 8); }
static inline uint32_t rgbx(int r, int g, int b) { return 0xFF000000u | (uint32_t)b << 16 | (uint32_t)g << 8 | (uint32_t)r; }
static inline uint32_t swap(uint32_t p) { return 0xFF000000u | (p & 255) << 16 | (p & 0xFF00) | ((p >> 16) & 255); }
static inline uint32_t vr16(uint32_t a) { a &= VRAM_SIZE - 2; return (uint32_t)M->vram[a] << 8 | M->vram[a + 1]; }
static inline uint32_t px565(uint32_t p)
{
	uint32_t r = p >> 11, g = (p >> 5) & 63, b = p & 31;
	return 0xFF000000u | (b << 3 | b >> 2) << 16 | (g << 2 | g >> 4) << 8 | (r << 3 | r >> 2);
}

#define SH_DX 4
#define SH_DY 6
#define SH_IN 4
static const int sh_tab[10] = { 256, 230, 198, 164, 130, 98, 70, 45, 25, 10 };

/* the windows of this row: a layer from x0 to x1, its shadow from s0 to s1 (without the layer's own place) */
static struct row { const win_t *w; int on, x0, x1, sh, s0, s1, k, fx0, fx1; } R[N_WIN];

static void row_set(struct row *r, const win_t *w, int y)
{
	r->w = w;
	r->on = r->sh = 0;
	if (!(w->ctrl & 1) || !w->w || !w->h) return;
	r->x0 = w->x; r->x1 = w->x + w->w;
	r->on = y >= w->y && y < w->y + w->h;
	if ((w->ctrl & 8) && y >= w->y + 1 && y <= w->y + w->h + 10) {
		int y0 = w->y + SH_DY + SH_IN, y1 = w->y + SH_DY + w->h - 1 - SH_IN;
		int dy = y < y0 ? y0 - y : y > y1 ? y - y1 : 0;
		r->sh = 1;
		r->s0 = w->x - 1; r->s1 = w->x + w->w + 9;
		r->k = dy >= 10 ? 0 : (((sh_tab[dy] * 102) >> 8) * a256(w->ctrl >> 8)) >> 8;
		r->fx0 = w->x + SH_DX + SH_IN; r->fx1 = w->x + SH_DX + w->w - 1 - SH_IN;
	}
}
static inline int sh_at(const struct row *r, int x)
{
	if (!r || !r->k) return 0;
	int dx = x < r->fx0 ? r->fx0 - x : x > r->fx1 ? x - r->fx1 : 0;
	return dx >= 10 ? 0 : (sh_tab[dx] * r->k) >> 8;
}
/* from window i on: the layer over x (0: none), the first shadow over it above that layer */
static const struct row *top(int i, int x, const struct row **sh, int *next)
{
	*sh = 0;
	for (; i < N_WIN; i++) {
		if (R[i].on && x >= R[i].x0 && x < R[i].x1) { *next = i + 1; return &R[i]; }
		if (!*sh && R[i].sh && x >= R[i].s0 && x < R[i].s1) *sh = &R[i];
	}
	*next = N_WIN;
	return 0;
}

static void pixel(const win_t *w, uint32_t row, int x, int *r, int *g, int *b, int *a)
{
	int fmt = (w->ctrl >> 1) & 3, ga = w->ctrl >> 8;
	if (fmt == 1) {
		uint32_t p = pal[M->vram[(row + (uint32_t)x) & (VRAM_SIZE - 1)]];
		*r = (p >> 16) & 255; *g = (p >> 8) & 255; *b = p & 255; *a = ga;
	} else {
		uint32_t p = vr16(row + 2u * (uint32_t)x);
		if (fmt == 2) {
			*a = (a256(ga) * ((int)(p >> 12) * 17)) >> 8;
			*r = (int)((p >> 8) & 15) * 17; *g = (int)((p >> 4) & 15) * 17; *b = (int)(p & 15) * 17;
		} else {
			uint32_t q = px565(p);
			*r = q & 255; *g = (q >> 8) & 255; *b = (q >> 16) & 255; *a = ga;
		}
	}
}

static void run(uint32_t *o, int y, int x, int xe)
{
	const struct row *s1, *s2 = 0, *l1, *l2 = 0;
	const uint32_t back = M->backcol_live;
	const int br = (back >> 16) & 255, bg = (back >> 8) & 255, bb = back & 255;
	int nx;
	l1 = top(0, x, &s1, &nx);
	if (!l1 && !s1) { for (uint32_t c = swap(back); x < xe; x++) o[x] = c; return; }
	uint32_t r1 = 0, r2 = 0;
	if (l1) {
		const win_t *w = l1->w;
		int fmt = (w->ctrl >> 1) & 3;
		r1 = w->base + (uint32_t)(y - w->y) * w->stride;
		if (fmt != 2 && w->ctrl >> 8 == 255 && !s1) {
			uint32_t a = (r1 + (uint32_t)(x - l1->x0) * (fmt == 1 ? 1 : 2)) & (VRAM_SIZE - (fmt == 1 ? 1 : 2));
			int n = xe - x;
			if (a + (uint32_t)n * 2 <= VRAM_SIZE) {
				const uint8_t *p = M->vram + a;
				uint32_t *q = o + x;
				if (fmt == 1) for (int i = 0; i < n; i++) q[i] = swap(pal[p[i]]);
				else for (int i = 0; i < n; i++) q[i] = px565((uint32_t)p[2 * i] << 8 | p[2 * i + 1]);
				return;
			}
		}
		if (fmt == 2 || w->ctrl >> 8 != 255) {
			l2 = top(nx, x, &s2, &nx);
			if (l2) r2 = l2->w->base + (uint32_t)(y - l2->w->y) * l2->w->stride;
		}
	}
	for (; x < xe; x++) {
		int r = br, g = bg, b = bb, a = 255;
		if (l1) pixel(l1->w, r1, x - l1->x0, &r, &g, &b, &a);
		if (a < 255) {
			int p = br, q = bg, s = bb, a2, d = sh_at(s2, x);
			if (l2) pixel(l2->w, r2, x - l2->x0, &p, &q, &s, &a2);
			r = mix(r, darken(p, d), a); g = mix(g, darken(q, d), a); b = mix(b, darken(s, d), a);
		}
		int d = sh_at(s1, x);
		o[x] = rgbx(darken(r, d), darken(g, d), darken(b, d));
	}
}

static void sprites(uint32_t *o, int y, int H)
{
	for (int i = 0; i < N_SPR; i++) {
		const spr_t *s = &M->spr_live[i];
		int ly = y - s->y;
		if (!(s->ctrl & 1) || ly < 0 || ly >= 32) continue;
		for (int lx = 0; lx < 32; lx++) {
			int x = s->x + lx, k;
			if (x < 0 || x >= H) continue;
			uint32_t p = vr16(s->base + (uint32_t)ly * 64 + 2u * (uint32_t)lx);
			if (!(p >> 12)) continue;
			for (k = 0; k < i; k++) {       /* a sprite above has a pixel here */
				const spr_t *t = &M->spr_live[k];
				int kx = x - t->x, ky = y - t->y;
				if ((t->ctrl & 1) && kx >= 0 && kx < 32 && ky >= 0 && ky < 32
				    && vr16(t->base + (uint32_t)ky * 64 + 2u * (uint32_t)kx) >> 12) break;
			}
			if (k < i) continue;
			int a = (int)(p >> 12) * 17;
			uint32_t c = o[x];
			o[x] = rgbx(mix((int)((p >> 8) & 15) * 17, c & 255, a), mix((int)((p >> 4) & 15) * 17, (c >> 8) & 255, a),
			            mix((int)(p & 15) * 17, (c >> 16) & 255, a));
		}
	}
}

void fast_render(uint32_t *out, int *pw, int *ph)
{
	int H, V, lt, cut[4 * N_WIN + 2]; double lu;
	video_timing(M->mode_live, &H, &V, &lt, &lu);
	*pw = H; *ph = V;
	const int pf = M->line == V ? 0 : 1, pn = M->pal[pf].n;  /* which palette: as video_render says */
	int pk = 0, raster = pf == 0;
	for (int k = 0; k < pn && !raster; k++) if (M->pal[pf].ev[k].row < V) raster = 1;
	memcpy(pal, raster ? M->pal[pf].base : M->palette, sizeof pal);
	if (!raster) pk = pn;
	for (int y = 0; y < V; y++) {
		uint32_t *o = out + y * H;
		int n = 0;
		cut[n++] = H;
		for (int i = 0; i < N_WIN; i++) {
			row_set(&R[i], &M->win_live[i], y);
			int e[4], m = 0;
			if (R[i].on) { e[m++] = R[i].x0; e[m++] = R[i].x1; }
			if (R[i].sh) { e[m++] = R[i].s0; e[m++] = R[i].s1; }
			while (m--) {                   /* sorted in, once each */
				int v = e[m], k = 0;
				if (v <= 0 || v >= H) continue;
				while (cut[k] < v) k++;
				if (cut[k] == v) continue;
				memmove(cut + k + 1, cut + k, (size_t)(n - k) * sizeof cut[0]);
				cut[k] = v; n++;
			}
		}
		for (int x = 0, c = 0; x < H; ) {
			while (pk < pn && (M->pal[pf].ev[pk].row < y || (M->pal[pf].ev[pk].row == y && M->pal[pf].ev[pk].x <= x))) {
				pal[M->pal[pf].ev[pk].i] = M->pal[pf].ev[pk].v;
				pk++;
			}
			int xe = cut[c];
			if (pk < pn && M->pal[pf].ev[pk].row == y && M->pal[pf].ev[pk].x < xe) xe = M->pal[pf].ev[pk].x;
			else c++;
			run(o, y, x, xe);
			x = xe;
		}
		sprites(o, y, H);
	}
}
