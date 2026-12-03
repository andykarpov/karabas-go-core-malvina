/* Malvina emulator: window compositor, sprites, blitter, PNG frames. See docs/HW.md (VIDEO, BLIT). */
#include <math.h>
#include <string.h>
#include <png.h>
#include "malvina.h"

/* ---------------------------------------------------------------- timing */

void video_timing(int mode, int *h, int *v, int *lines_total, double *line_us)
{
	if (mode == 1) {        /* 640x480@60, 25.175 MHz, 800 x 525 */
		*h = 640; *v = 480; *lines_total = 525; *line_us = 800 / 25.175;
	} else {                /* 800x600@60, 40 MHz, 1056 x 628 */
		*h = 800; *v = 600; *lines_total = 628; *line_us = 1056 / 40.0;
	}
}

void video_latch(void)
{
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

/* window pixel -> rgb + alpha 0..255 */
static void win_pixel(const win_t *w, int x, int y, int *r, int *g, int *b, int *a)
{
	int fmt = (w->ctrl >> 1) & 3;
	uint32_t row = w->base + (uint32_t)y * w->stride;
	int ga = w->ctrl >> 8;
	if (fmt == 1) {         /* CLUT8 */
		uint32_t p = M->palette[M->vram[(row + (uint32_t)x) & (VRAM_SIZE - 1)]];
		*r = (p >> 16) & 255; *g = (p >> 8) & 255; *b = p & 255; *a = ga;
	} else if (fmt == 2) {  /* ARGB4444 */
		uint16_t p = vr16(row + 2u * (uint32_t)x);
		*a = ga * ((p >> 12) * 17) / 255;
		*r = ((p >> 8) & 15) * 17; *g = ((p >> 4) & 15) * 17; *b = (p & 15) * 17;
	} else {
		rgb565(vr16(row + 2u * (uint32_t)x), r, g, b);
		*a = ga;
	}
}

/* soft shadow strength (0..1) of window w at screen pixel (x, y); 0 inside the window */
#define SH_DX 4
#define SH_DY 6
#define SH_R 10.0
#define SH_MAX 0.40
static double shadow_at(const win_t *w, int x, int y)
{
	if (x >= w->x && x < w->x + w->w && y >= w->y && y < w->y + w->h)
		return 0;
	double x0 = w->x + SH_DX, x1 = w->x + SH_DX + w->w, y0 = w->y + SH_DY, y1 = w->y + SH_DY + w->h;
	/* separable soft edges: coverage of a box blur of the offset rectangle */
	double cx = fmin(fmax((x + 0.5 - (x0 - SH_R / 2)) / SH_R, 0), 1) * fmin(fmax(((x1 + SH_R / 2) - (x + 0.5)) / SH_R, 0), 1);
	double cy = fmin(fmax((y + 0.5 - (y0 - SH_R / 2)) / SH_R, 0), 1) * fmin(fmax(((y1 + SH_R / 2) - (y + 0.5)) / SH_R, 0), 1);
	double c = cx * cy;
	return SH_MAX * c * c * (3 - 2 * c);   /* smoothstep */
}

void video_render(uint8_t *rgb, int *pw, int *ph)
{
	int H, V, lt; double lu;
	video_timing(M->mode_live, &H, &V, &lt, &lu);
	*pw = H; *ph = V;
	for (int y = 0; y < V; y++) {
		for (int x = 0; x < H; x++) {
			int r = (M->backcol_live >> 16) & 255, g = (M->backcol_live >> 8) & 255, b = M->backcol_live & 255;
			/* bottom-up painter; hardware fetches top-down only the visible spans, same result */
			for (int i = N_WIN - 1; i >= 0; i--) {
				const win_t *w = &M->win_live[i];
				if (!(w->ctrl & 1) || !w->w || !w->h)
					continue;
				int lx = x - w->x, ly = y - w->y;
				if (lx >= 0 && lx < w->w && ly >= 0 && ly < w->h) {
					int sr, sg, sb, a;
					win_pixel(w, lx, ly, &sr, &sg, &sb, &a);
					r = (sr * a + r * (255 - a) + 127) / 255;
					g = (sg * a + g * (255 - a) + 127) / 255;
					b = (sb * a + b * (255 - a) + 127) / 255;
				} else if (w->ctrl & 8) {
					double s = shadow_at(w, x, y) * (w->ctrl >> 8) / 255.0;
					if (s > 0) {
						r = (int)(r * (1 - s) + 0.5);
						g = (int)(g * (1 - s) + 0.5);
						b = (int)(b * (1 - s) + 0.5);
					}
				}
			}
			for (int i = N_SPR - 1; i >= 0; i--) {
				const spr_t *s = &M->spr_live[i];
				int lx = x - s->x, ly = y - s->y;
				if (!(s->ctrl & 1) || lx < 0 || lx >= 32 || ly < 0 || ly >= 32)
					continue;
				uint16_t p = vr16(s->base + (uint32_t)ly * 64 + 2u * (uint32_t)lx);
				int a = (p >> 12) * 17;
				r = (((p >> 8) & 15) * 17 * a + r * (255 - a) + 127) / 255;
				g = (((p >> 4) & 15) * 17 * a + g * (255 - a) + 127) / 255;
				b = ((p & 15) * 17 * a + b * (255 - a) + 127) / 255;
			}
			uint8_t *o = rgb + 3 * (y * H + x);
			o[0] = (uint8_t)r; o[1] = (uint8_t)g; o[2] = (uint8_t)b;
		}
	}
}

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

/* ---------------------------------------------------------------- blitter */

/* Mpx/s from the Ф0 model (docs/PLAN.md Ф0.3, 100 MHz, 800x600x16) */
static const double blit_rate[7] = { 1, 55, 27, 27, 18, 18, 55 };

static void blend_px(uint32_t a, int sr, int sg, int sb, int al)
{
	int r, g, b;
	rgb565(vr16(a), &r, &g, &b);
	r = (sr * al + r * (255 - al) + 127) / 255;
	g = (sg * al + g * (255 - al) + 127) / 255;
	b = (sb * al + b * (255 - al) + 127) / 255;
	vw16(a, to565(r, g, b));
}

static const int bayer4[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

static inline int dith(int v, int bits, int d)
{
	/* add ordered dither below the kept bits, then truncate */
	int step = 1 << (8 - bits);
	int t = v + (d * step) / 16;
	if (t > 255) t = 255;
	return t;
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
				blend_px(dst + (uint32_t)y * M->b_dstride + 2u * x, cr, cg, cb, a4 * 17 * ca / 255);
			}
		break;
	case 6: {  /* GRADV with 4x4 ordered dither */
		int a2 = M->b_color2 >> 24, r2 = (M->b_color2 >> 16) & 255, g2 = (M->b_color2 >> 8) & 255, b2 = M->b_color2 & 255;
		(void)a2;
		for (int y = 0; y < Hh; y++) {
			double t = Hh > 1 ? (double)y / (Hh - 1) : 0;
			int r = (int)(cr + (r2 - cr) * t + .5), g = (int)(cg + (g2 - cg) * t + .5), b = (int)(cb + (b2 - cb) * t + .5);
			for (int x = 0; x < W; x++) {
				int d = bayer4[y & 3][x & 3];
				vw16(dst + (uint32_t)y * M->b_dstride + 2u * x, to565(dith(r, 5, d), dith(g, 6, d), dith(b, 5, d)));
			}
		}
		break;
	}
	default:
		return;
	}
	M->blit_px[op] += (uint64_t)W * Hh;
	M->blit_busy = 1;
	M->blit_done_us = (uint64_t)(machine_now_us() + 0.5 + (double)W * Hh / blit_rate[op]);
}

uint16_t blit_reg_read(uint32_t off)
{
	machine_poll_events();
	switch (off) {
	case 0x02: return (uint16_t)M->blit_busy;
	case 0x04: return (uint16_t)(M->b_src >> 16);
	case 0x06: return (uint16_t)M->b_src;
	case 0x08: return (uint16_t)(M->b_dst >> 16);
	case 0x0A: return (uint16_t)M->b_dst;
	case 0x0C: return M->b_sstride;
	case 0x0E: return M->b_dstride;
	case 0x10: return M->b_w;
	case 0x12: return M->b_h;
	case 0x14: return (uint16_t)(M->b_color >> 16);
	case 0x16: return (uint16_t)M->b_color;
	case 0x18: return (uint16_t)(M->b_color2 >> 16);
	case 0x1A: return (uint16_t)M->b_color2;
	case 0x1C: return M->b_key;
	}
	return 0xFFFF;
}

void blit_reg_write(uint32_t off, uint16_t v)
{
	switch (off) {
	case 0x00:
		if (M->blit_busy && !M->quiet)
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
