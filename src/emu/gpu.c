/* Malvina emulator: window compositor, sprites, blitter, PNG frames. See docs/HW.md (VIDEO, BLIT). */
#include <string.h>
#ifndef __EMSCRIPTEN__
#include <png.h>
#endif
#include "malvina.h"

extern int (*pal_cycles)(void);          /* main.c: Musashi's clocks run in this line; 0 in the benches */
int (*pal_cycles)(void);
#define m68k_cycles_run_() ((double)(pal_cycles ? pal_cycles() : 0))

/* ---------------------------------------------------------------- timing */

void video_timing(int mode, int *h, int *v, int *lines_total, double *line_us)
{
	if (mode == 1) {        /* 640x480@60, 25.175 MHz, 800 x 525 */
		*h = 640; *v = 480; *lines_total = 525; *line_us = 800 / 25.175;
	} else {                /* 800x600@60, 40 MHz, 1056 x 628 */
		*h = 800; *v = 600; *lines_total = 628; *line_us = 1056 / 40.0;
	}
}

/* ---------------------------------------------------------------- the palette in the middle of a frame
 * mv_comp builds line y while the beam is on line y - 1: it reads the palette for pixel x when the beam is at
 * PAL_X0 + x / 2.5 pixels of that line (measured on the RTL, run_disp.sh 0 1 pal: one window; more windows
 * on the line start up to ~80 px earlier). So a write shows from line + 1 (from x on) or line + 2. */
#define PAL_X0 281

void pal_write(int i, uint32_t v)
{
	int H, V, lt; double lu;
	video_timing(M->mode_live, &H, &V, &lt, &lu);
	double pos = M->line_cyc > 0 ? m68k_cycles_run_() / M->line_cyc : M->line_pos;
	int line = M->line + (int)pos;
	int x = (int)(((pos - (int)pos) * (M->mode_live ? 800 : 1056) - PAL_X0) * 2.5), row = line + 1;
	if (x < 0) x = 0;
	if (x >= H) { x = 0; row++; }
	M->palette[i] = v;
	if (M->pal[0].n == PAL_EVENTS) { if (!M->pal[0].lost++ && !M->quiet) fprintf(stderr, "malvina: too many palette writes in a frame for the picture\n"); return; }
	M->pal[0].ev[M->pal[0].n].row = (int16_t)row;
	M->pal[0].ev[M->pal[0].n].x = (int16_t)x;
	M->pal[0].ev[M->pal[0].n].i = (uint8_t)i;
	M->pal[0].ev[M->pal[0].n++].v = v;
}

static void pal_latch(void)              /* the frame ends: [0] -> [1]; writes for the first lines of the next one stay */
{
	int H, V, lt, n = 0; double lu;
	video_timing(M->mode_live, &H, &V, &lt, &lu);
	memcpy(M->pal[1].base, M->pal[0].base, sizeof M->pal[0].base);
	M->pal[1].n = M->pal[0].n;
	memcpy(M->pal[1].ev, M->pal[0].ev, (size_t)M->pal[0].n * sizeof M->pal[0].ev[0]);
	for (int k = 0; k < M->pal[0].n; k++) {
		if (M->pal[0].ev[k].row < lt) M->pal[0].base[M->pal[0].ev[k].i] = M->pal[0].ev[k].v;
		else { M->pal[0].ev[n] = M->pal[0].ev[k]; M->pal[0].ev[n++].row -= (int16_t)lt; }
	}
	M->pal[0].n = n;
	M->pal[0].lost = 0;
}

static uint32_t pal_now[256];            /* video_render: the palette at the pixel being drawn */

void video_latch(void)
{
	pal_latch();
	memcpy(M->win_live, M->win, sizeof M->win);
	memcpy(M->spr_live, M->spr, sizeof M->spr);
	M->backcol_live = M->backcol;
	M->mode_live = M->mode;
}

/* ---------------------------------------------------------------- pixels */

static inline uint16_t vr16(uint32_t a)
{
	a &= VRAM_SIZE - 2;
	return (uint16_t)(M->vram[a] << 8 | M->vram[a + 1]);
}

static inline void vw16(uint32_t a, uint16_t v)
{
	a &= VRAM_SIZE - 2;
	M->vram[a] = (uint8_t)(v >> 8);
	M->vram[a + 1] = (uint8_t)v;
}

/* 565 -> 888 by repeating the top bits */
static inline void rgb565(uint16_t p, int *r, int *g, int *b)
{
	int r5 = p >> 11, g6 = (p >> 5) & 63, b5 = p & 31;
	*r = r5 << 3 | r5 >> 2;
	*g = g6 << 2 | g6 >> 4;
	*b = b5 << 3 | b5 >> 2;
}

static inline uint16_t to565(int r, int g, int b)
{
	return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
}

/* integer pixel math shared with the RTL (docs/HW.md "Пиксельная арифметика") */
static inline int a256(int a) { return a + (a >> 7); }                       /* 0..255 -> 0..256 */
static inline int mix(int s, int d, int a) { int k = a256(a); return (s * k + d * (256 - k)) >> 8; }
static inline int darken(int c, int st) { return c - ((c * st) >> 8); }      /* st 0..256 */

/* window pixel -> rgb + alpha 0..255 (global ALPHA x pixel alpha) */
static void win_pixel(const win_t *w, int x, int y, int *r, int *g, int *b, int *a)
{
	int fmt = (w->ctrl >> 1) & 3;
	uint32_t row = w->base + (uint32_t)y * w->stride;
	int ga = w->ctrl >> 8;
	if (fmt == 1) {         /* CLUT8 */
		uint32_t p = pal_now[M->vram[(row + (uint32_t)x) & (VRAM_SIZE - 1)]];
		*r = (p >> 16) & 255; *g = (p >> 8) & 255; *b = p & 255; *a = ga;
	} else if (fmt == 2) {  /* ARGB4444 */
		uint16_t p = vr16(row + 2u * (uint32_t)x);
		*a = (a256(ga) * ((p >> 12) * 17)) >> 8;
		*r = ((p >> 8) & 15) * 17; *g = ((p >> 4) & 15) * 17; *b = (p & 15) * 17;
	} else {
		rgb565(vr16(row + 2u * (uint32_t)x), r, g, b);
		*a = ga;
	}
}

static inline int inside(const win_t *w, int x, int y)
{
	return (w->ctrl & 1) && w->w && w->h && x >= w->x && x < w->x + w->w && y >= w->y && y < w->y + w->h;
}

/* soft shadow strength 0..256 of window w at (x, y): offset rectangle, falloff table by distance */
#define SH_DX 4
#define SH_DY 6
#define SH_IN 4     /* the falloff starts this far inside the offset rectangle: softer edge */
static const int sh_tab[10] = { 256, 230, 198, 164, 130, 98, 70, 45, 25, 10 };
static int shadow_at(const win_t *w, int x, int y)
{
	if (!(w->ctrl & 1) || !(w->ctrl & 8) || !w->w || !w->h)
		return 0;
	int x0 = w->x + SH_DX + SH_IN, x1 = w->x + SH_DX + w->w - 1 - SH_IN;
	int y0 = w->y + SH_DY + SH_IN, y1 = w->y + SH_DY + w->h - 1 - SH_IN;
	int dx = x < x0 ? x0 - x : x > x1 ? x - x1 : 0;
	int dy = y < y0 ? y0 - y : y > y1 ? y - y1 : 0;
	if (dx >= 10 || dy >= 10)
		return 0;
	/* K: the per-line part (dy, 40 %, window ALPHA), then one multiply per pixel */
	int k = (((sh_tab[dy] * 102) >> 8) * a256(w->ctrl >> 8)) >> 8;
	return (sh_tab[dx] * k) >> 8;
}

/* the shadow of w reaches (x, y): enabled, SHADOW, outside w, both distances < 10 (strength may be 0) */
static int shadow_cov(const win_t *w, int x, int y)
{
	return (w->ctrl & 9) == 9 && w->w && w->h && !inside(w, x, y) &&
	       x >= w->x - 1 && x <= w->x + w->w + 8 && y >= w->y + 1 && y <= w->y + w->h + 10;
}

static int warned_layers;

void video_render(uint8_t *rgb, int *pw, int *ph)
{
	int H, V, lt; double lu;
	video_timing(M->mode_live, &H, &V, &lt, &lu);
	*pw = H; *ph = V;
	const win_t *W = M->win_live;
	/* at the first blank line: the frame just drawn; after video_latch: that same frame's palette if it was
	 * written in its lines, else the registers as they are (a still palette, and the RTL benches) */
	const int pf = M->line == V ? 0 : 1, pn = M->pal[pf].n;
	int pk = 0, raster = pf == 0;
	for (int k = 0; k < pn; k++) if (M->pal[pf].ev[k].row < V) raster = 1;
	memcpy(pal_now, raster ? M->pal[pf].base : M->palette, sizeof pal_now);
	if (!raster) pk = pn;
	for (int y = 0; y < V; y++) {
		for (int x = 0; x < H; x++) {
			while (pk < pn && (M->pal[pf].ev[pk].row < y || (M->pal[pf].ev[pk].row == y && M->pal[pf].ev[pk].x <= x))) {
				pal_now[M->pal[pf].ev[pk].i] = M->pal[pf].ev[pk].v;
				pk++;
			}
			/* top-down: shadows of the windows above the first covering layer L1 (max), L1;
			 * a translucent L1 shows the next covering layer L2 as opaque (one translucent layer) */
			int sh1 = -1, l1 = -1;
			for (int i = 0; i < N_WIN && l1 < 0; i++) {
				if (inside(&W[i], x, y)) l1 = i;
				else if (sh1 < 0 && shadow_cov(&W[i], x, y)) sh1 = shadow_at(&W[i], x, y);
			}
			if (sh1 < 0) sh1 = 0;
			int r, g, b;
			int br = (M->backcol_live >> 16) & 255, bg = (M->backcol_live >> 8) & 255, bb = M->backcol_live & 255;
			if (l1 < 0) {
				r = br; g = bg; b = bb;
			} else {
				int a;
				win_pixel(&W[l1], x - W[l1].x, y - W[l1].y, &r, &g, &b, &a);
				if (a < 255) {
					int sh2 = -1, l2 = -1;
					for (int i = l1 + 1; i < N_WIN && l2 < 0; i++) {
						if (inside(&W[i], x, y)) l2 = i;
						else if (sh2 < 0 && shadow_cov(&W[i], x, y)) sh2 = shadow_at(&W[i], x, y);
					}
					if (sh2 < 0) sh2 = 0;
					int r2 = br, g2 = bg, b2 = bb, a2;
					if (l2 >= 0) {
						win_pixel(&W[l2], x - W[l2].x, y - W[l2].y, &r2, &g2, &b2, &a2);
						if (a2 < 255 && !warned_layers++ && !M->quiet)
							fprintf(stderr, "malvina: two translucent layers at (%d,%d): the lower one is shown opaque\n", x, y);
					}
					r = mix(r, darken(r2, sh2), a);
					g = mix(g, darken(g2, sh2), a);
					b = mix(b, darken(b2, sh2), a);
				}
			}
			r = darken(r, sh1); g = darken(g, sh1); b = darken(b, sh1);
			for (int i = 0; i < N_SPR; i++) {   /* only the topmost sprite pixel with alpha > 0 */
				const spr_t *s = &M->spr_live[i];
				int lx = x - s->x, ly = y - s->y;
				if (!(s->ctrl & 1) || lx < 0 || lx >= 32 || ly < 0 || ly >= 32)
					continue;
				uint16_t p = vr16(s->base + (uint32_t)ly * 64 + 2u * (uint32_t)lx);
				if (!(p >> 12))
					continue;
				int a = (p >> 12) * 17;
				r = mix(((p >> 8) & 15) * 17, r, a);
				g = mix(((p >> 4) & 15) * 17, g, a);
				b = mix((p & 15) * 17, b, a);
				break;
			}
			uint8_t *o = rgb + 3 * (y * H + x);
			o[0] = (uint8_t)r; o[1] = (uint8_t)g; o[2] = (uint8_t)b;
		}
	}
}

#ifndef __EMSCRIPTEN__                   /* src/web: no files */
int png_write(const char *path, const uint8_t *rgb, int w, int h)
{
	FILE *f = fopen(path, "wb");
	if (!f)
		return -1;
	png_structp p = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
	png_infop info = png_create_info_struct(p);
	if (setjmp(png_jmpbuf(p))) {
		fclose(f);
		return -1;
	}
	png_init_io(p, f);
	png_set_IHDR(p, info, (png_uint_32)w, (png_uint_32)h, 8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE,
	             PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
	png_write_info(p, info);
	for (int y = 0; y < h; y++)
		png_write_row(p, (png_const_bytep)(rgb + 3 * y * w));
	png_write_end(p, NULL);
	png_destroy_write_struct(&p, &info);
	fclose(f);
	return 0;
}
#endif

/* ---------------------------------------------------------------- blitter */

/* Mpx/s from the Ф0 model (docs/PLAN.md Ф0.3, 100 MHz, 800x600x16) */
double blit_slow = 1, blit_row_us, blit_op_us;       /* --blit-cost */
static const double blit_rate[7] = { 1, 55, 27, 27, 18, 18, 55 };

static void blend_px(uint32_t a, int sr, int sg, int sb, int al)
{
	int r, g, b;
	rgb565(vr16(a), &r, &g, &b);
	vw16(a, to565(mix(sr, r, al), mix(sg, g, al), mix(sb, b, al)));
}

static const int bayer4[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

/* ordered dither: add d/16 of one output step below the kept bits, clamp, truncate in to565 */
static inline int dith(int v, int bits, int d)
{
	int t = v + ((d << (8 - bits)) >> 4);
	return t > 255 ? 255 : t;
}

static void blit_run(int op)
{
	uint32_t src = M->b_src, dst = M->b_dst;
	int W = M->b_w, Hh = M->b_h;
	int ca = M->b_color >> 24, cr = (M->b_color >> 16) & 255, cg = (M->b_color >> 8) & 255, cb = M->b_color & 255;
	switch (op) {
	case 1:    /* FILL */
		for (int y = 0; y < Hh; y++)
			for (int x = 0; x < W; x++) {
				uint32_t a = dst + (uint32_t)y * M->b_dstride + 2u * x;
				if (ca == 255) vw16(a, to565(cr, cg, cb));
				else blend_px(a, cr, cg, cb, ca);
			}
		break;
	case 2: case 3: {   /* COPY / COPY_KEY, overlap-safe: direction by addresses */
		int back = dst > src;
		for (int yy = 0; yy < Hh; yy++) {
			int y = back ? Hh - 1 - yy : yy;
			for (int xx = 0; xx < W; xx++) {
				int x = back ? W - 1 - xx : xx;
				uint16_t p = vr16(src + (uint32_t)y * M->b_sstride + 2u * x);
				if (op == 3 && p == M->b_key) continue;
				vw16(dst + (uint32_t)y * M->b_dstride + 2u * x, p);
			}
		}
		break;
	}
	case 4:    /* BLEND ARGB4444 */
		for (int y = 0; y < Hh; y++)
			for (int x = 0; x < W; x++) {
				uint16_t p = vr16(src + (uint32_t)y * M->b_sstride + 2u * x);
				int al = (p >> 12) * 17;
				if (!al) continue;
				blend_px(dst + (uint32_t)y * M->b_dstride + 2u * x,
				         ((p >> 8) & 15) * 17, ((p >> 4) & 15) * 17, (p & 15) * 17, al);
			}
		break;
	case 5:    /* GLYPH A4 */
		for (int y = 0; y < Hh; y++)
			for (int x = 0; x < W; x++) {
				uint8_t q = M->vram[(src + (uint32_t)y * M->b_sstride + (uint32_t)x / 2) & (VRAM_SIZE - 1)];
				int a4 = (x & 1) ? (q & 15) : (q >> 4);
				if (!a4) continue;
				blend_px(dst + (uint32_t)y * M->b_dstride + 2u * x, cr, cg, cb, (a4 * 17 * a256(ca)) >> 8);
			}
		break;
	case 6: {  /* GRADV: 16.16 step per line, 4x4 ordered dither */
		int c1[3] = { cr, cg, cb }, c2[3] = { (M->b_color2 >> 16) & 255, (M->b_color2 >> 8) & 255, M->b_color2 & 255 };
		int32_t step[3];
		for (int k = 0; k < 3; k++)
			step[k] = (int32_t)(((c2[k] - c1[k]) * 65536) / (Hh > 1 ? Hh - 1 : 1));
		for (int y = 0; y < Hh; y++) {
			int v[3];
			for (int k = 0; k < 3; k++)
				v[k] = (int)(((int32_t)c1[k] * 65536 + step[k] * y) >> 16);
			for (int x = 0; x < W; x++) {
				int d = bayer4[y & 3][x & 3];
				vw16(dst + (uint32_t)y * M->b_dstride + 2u * x, to565(dith(v[0], 5, d), dith(v[1], 6, d), dith(v[2], 5, d)));
			}
		}
		break;
	}
	default:
		return;
	}
	M->blit_px[op] += (uint64_t)W * Hh;
	M->blit_busy = 1;
	M->blit_done_us = (uint64_t)(machine_now_us() + 0.5 + blit_op_us + blit_row_us * Hh + (double)W * Hh * blit_slow / blit_rate[op]);
}

uint16_t blit_reg_read(uint32_t off)
{
	machine_poll_events();
	switch (off) {
	case 0x02: return (uint16_t)M->blit_busy;
	}
	return 0;                               /* the parameters are write-only (docs/HW.md) */
}

void blit_reg_write(uint32_t off, uint16_t v)
{
	switch (off) {
	case 0x00:
		if (M->blit_busy)       /* a bug of the software on the machine: said even with --quiet (the tests look for it) */
			fprintf(stderr, "malvina: blit started while busy (frame %u)\n", M->frame);
		blit_run(v);
		break;
	case 0x04: M->b_src = (M->b_src & 0xFFFF) | (uint32_t)v << 16; break;
	case 0x06: M->b_src = (M->b_src & 0xFFFF0000u) | v; break;
	case 0x08: M->b_dst = (M->b_dst & 0xFFFF) | (uint32_t)v << 16; break;
	case 0x0A: M->b_dst = (M->b_dst & 0xFFFF0000u) | v; break;
	case 0x0C: M->b_sstride = v; break;
	case 0x0E: M->b_dstride = v; break;
	case 0x10: M->b_w = v; break;
	case 0x12: M->b_h = v; break;
	case 0x14: M->b_color = (M->b_color & 0xFFFF) | (uint32_t)v << 16; break;
	case 0x16: M->b_color = (M->b_color & 0xFFFF0000u) | v; break;
	case 0x18: M->b_color2 = (M->b_color2 & 0xFFFF) | (uint32_t)v << 16; break;
	case 0x1A: M->b_color2 = (M->b_color2 & 0xFFFF0000u) | v; break;
	case 0x1C: M->b_key = v; break;
	}
}
