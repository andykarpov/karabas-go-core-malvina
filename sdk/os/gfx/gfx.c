/* Malvina OS gfx (О4.1): surfaces in video memory, the blitter, drawing by the CPU. A built-in library
 * (id 3), called in the task of the program (os/lib/gfx.def, docs/OS-PLAN.md 3.4).
 *
 * The blitter is one for the machine and its registers are written one by one: an operation takes the
 * blitter's lock (K_PUB->blit_sem, a semaphore of the system; the kernel hands it on when its holder
 * dies), waits until the blitter is idle, writes every register the operation uses, starts it and lets
 * the lock go. It does not wait for the end: the next operation (of any task) waits for it. A surface
 * freed while the blitter may still write it is kept taken by the kernel until the blitter is idle.
 *
 * The CPU reaches video memory through the window at 800000, 4 MB of it chosen by VIDEO.VRAM_BANK; the
 * bank belongs to the task (the kernel keeps it per task) and a surface never crosses a bank, so
 * mv_surface_lock gives one pointer. One locked surface at a time per task: a lock sets the bank.
 * Fonts and images: О4.6. */
#include <string.h>
#include "exec.h"
#include "gfx.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

#define SURF_MAGIC 0x4D565346u          /* 'MVSF' */
struct mv_surface {
	uint32_t magic;
	uint32_t vram;                  /* the top-left pixel */
	uint32_t w, h, stride, format;
	mv_rect_t clip;                 /* inside the surface */
	mv_tid_t proc;                  /* the process that made it: only it frees it (a window's is the server's) */
};

enum { B_FILL = 1, B_COPY, B_COPY_KEY, B_BLEND, B_GLYPH, B_GRADV };

static int ok(const mv_surface_t *s) { return s && s->magic == SURF_MAGIC; }

static uint32_t row_bytes(uint32_t w, uint32_t format)
{
	uint32_t b = format == MV_FMT_A4 ? (w + 1) / 2 : format == MV_FMT_CLUT8 ? w : 2 * w;
	return (b + 7) & ~7u;           /* even rows for the blitter, 8 for the windows */
}

/* ---------------------------------------------------------------- the blitter's lock */
static void blt_take(void)
{
	mv_sem_obtain(K_PUB->blit_sem, MV_FOREVER);
	while (BLT_STATUS & 1) mv_yield();
}
static void blt_go(uint16_t cmd)
{
	BLT_CMD = cmd;
	mv_sem_release(K_PUB->blit_sem);
}

void mv_sync(void)
{
	while (BLT_STATUS & 1) mv_yield();
}

/* ---------------------------------------------------------------- surfaces */
mv_surface_t *mv_surface_new(uint32_t w, uint32_t h, uint32_t format, uint32_t flags)
{
	if (!w || !h || w > 2047 || h > 2047 || format > MV_FMT_A4) return 0;
	uint32_t stride = row_bytes(w, format), bytes = stride * h;
	mv_surface_t *s = mv_alloc(sizeof *s, MV_MEM_CLEAR);
	if (!s) return 0;
	s->vram = mv_vram_alloc(bytes, MV_VRAM_SURFACE);
	if (s->vram == 0xFFFFFFFFu) { mv_free(s); return 0; }
	s->magic = SURF_MAGIC;
	s->proc = K_PUB->cur->process;
	s->w = w; s->h = h; s->stride = stride; s->format = format;
	s->clip = (mv_rect_t){ 0, 0, (int16_t)w, (int16_t)h };
	if (flags & MV_SURF_CLEAR) {    /* any format: the rows as RGB565 pixels of 0 */
		blt_take();
		BLT_DST = s->vram; BLT_DSTRIDE = (uint16_t)stride; BLT_W = (uint16_t)(stride / 2); BLT_H = (uint16_t)h;
		BLT_COLOR = 0xFF000000u;
		blt_go(B_FILL);
	}
	return s;
}

void mv_surface_free(mv_surface_t *s)
{
	if (!ok(s)) return;
	if (s->proc != K_PUB->cur->process) return;   /* not this process's (a window's, the server's): stays whole */
	s->magic = 0;
	mv_vram_free(s->vram);          /* the kernel keeps it while the blitter runs */
	mv_free(s);
}

mv_err_t mv_surface_info(mv_surface_t *s, struct mv_surface_info *in)
{
	if (!ok(s) || !in || in->size < 8) return MV_EINVAL;
	struct mv_surface_info r = { in->size < sizeof r ? in->size : sizeof r, s->format, s->w, s->h, s->stride, s->vram };
	for (uint32_t i = 0; i < r.size; i++) ((uint8_t *)in)[i] = ((uint8_t *)&r)[i];
	return 0;
}

void *mv_surface_lock(mv_surface_t *s)
{
	if (!ok(s)) return 0;
	mv_sync();
	VID_VRAM_BANK = (uint16_t)(s->vram >> 22);
	return (void *)(0x800000u + (s->vram & 0x3FFFFFu));
}
void mv_surface_unlock(mv_surface_t *s) { (void)s; }

void mv_clip(mv_surface_t *s, const mv_rect_t *r)
{
	if (!ok(s)) return;
	mv_rect_t c = { 0, 0, (int16_t)s->w, (int16_t)s->h };
	if (r) {
		int x0 = r->x > 0 ? r->x : 0, y0 = r->y > 0 ? r->y : 0;
		int x1 = r->x + r->w, y1 = r->y + r->h;
		if (x1 > (int)s->w) x1 = (int)s->w;
		if (y1 > (int)s->h) y1 = (int)s->h;
		c = (mv_rect_t){ (int16_t)x0, (int16_t)y0, (int16_t)(x1 > x0 ? x1 - x0 : 0), (int16_t)(y1 > y0 ? y1 - y0 : 0) };
	}
	s->clip = c;
}

/* (x, y, w, h) inside the clip of s; 0: nothing left */
static int clip(const mv_surface_t *s, int *x, int *y, int *w, int *h)
{
	int cx = s->clip.x, cy = s->clip.y;
	if (*x < cx) { *w -= cx - *x; *x = cx; }
	if (*y < cy) { *h -= cy - *y; *y = cy; }
	if (*x + *w > cx + s->clip.w) *w = cx + s->clip.w - *x;
	if (*y + *h > cy + s->clip.h) *h = cy + s->clip.h - *y;
	return *w > 0 && *h > 0;
}
static uint32_t at(const mv_surface_t *s, int x, int y) { return s->vram + (uint32_t)y * s->stride + 2u * (uint32_t)x; }

/* ---------------------------------------------------------------- the blitter's operations */
void mv_fill(mv_surface_t *s, const mv_rect_t *r, mv_color_t c)
{
	if (!ok(s) || s->format != MV_FMT_RGB565) return;
	int x = r ? r->x : 0, y = r ? r->y : 0, w = r ? r->w : (int)s->w, h = r ? r->h : (int)s->h;
	if (!clip(s, &x, &y, &w, &h)) return;
	blt_take();
	BLT_DST = at(s, x, y); BLT_DSTRIDE = (uint16_t)s->stride; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h; BLT_COLOR = c;
	blt_go(B_FILL);
}

void mv_gradient(mv_surface_t *s, const mv_rect_t *r, mv_color_t top, mv_color_t bottom)
{
	if (!ok(s) || s->format != MV_FMT_RGB565) return;
	int x = r ? r->x : 0, y = r ? r->y : 0, w = r ? r->w : (int)s->w, h = r ? r->h : (int)s->h;
	int y0 = y, h0 = h;
	if (!clip(s, &x, &y, &w, &h)) return;
	if (y != y0 || h != h0) {       /* clipped rows: the colours of the first and last row shown */
		uint32_t t = 0, b = 0;
		for (int sh = 0; sh < 32; sh += 8) {
			int c1 = (int)(top >> sh & 255), c2 = (int)(bottom >> sh & 255), n = h0 > 1 ? h0 - 1 : 1;
			t |= (uint32_t)(c1 + (c2 - c1) * (y - y0) / n) << sh;
			b |= (uint32_t)(c1 + (c2 - c1) * (y - y0 + h - 1) / n) << sh;
		}
		top = t; bottom = b;
	}
	blt_take();
	BLT_DST = at(s, x, y); BLT_DSTRIDE = (uint16_t)s->stride; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h;
	BLT_COLOR = top; BLT_COLOR2 = bottom;
	blt_go(B_GRADV);
}

/* a copy clipped to the destination's clip and the source's whole surface */
static void copy_op(uint16_t cmd, mv_surface_t *d, int dx, int dy, mv_surface_t *s, const mv_rect_t *from, uint32_t sfmt, uint32_t key, mv_color_t c)
{
	if (!ok(d) || !ok(s) || d->format != MV_FMT_RGB565 || s->format != sfmt) return;
	int sx = from ? from->x : 0, sy = from ? from->y : 0, w = from ? from->w : (int)s->w, h = from ? from->h : (int)s->h;
	if (sx < 0) { dx -= sx; w += sx; sx = 0; }
	if (sy < 0) { dy -= sy; h += sy; sy = 0; }
	if (sx + w > (int)s->w) w = (int)s->w - sx;
	if (sy + h > (int)s->h) h = (int)s->h - sy;
	int x0 = dx, y0 = dy;
	if (w <= 0 || h <= 0 || !clip(d, &dx, &dy, &w, &h)) return;
	sx += dx - x0; sy += dy - y0;
	uint32_t src;
	if (sfmt == MV_FMT_A4) {        /* 2 pixels a byte: a source column must start a byte */
		if (sx & 1) { sx++; dx++; if (--w <= 0) return; }
		src = s->vram + (uint32_t)sy * s->stride + (uint32_t)sx / 2;
	} else src = at(s, sx, sy);
	blt_take();
	BLT_SRC = src; BLT_DST = at(d, dx, dy);
	BLT_SSTRIDE = (uint16_t)s->stride; BLT_DSTRIDE = (uint16_t)d->stride; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h;
	BLT_KEY = (uint16_t)key; BLT_COLOR = c;
	blt_go(cmd);
}

void mv_copy(mv_surface_t *d, int32_t x, int32_t y, mv_surface_t *s, const mv_rect_t *from)
{ copy_op(B_COPY, d, x, y, s, from, MV_FMT_RGB565, 0, 0); }
void mv_copy_key(mv_surface_t *d, int32_t x, int32_t y, mv_surface_t *s, const mv_rect_t *from, uint32_t key)
{ copy_op(B_COPY_KEY, d, x, y, s, from, MV_FMT_RGB565, key, 0); }
void mv_blend(mv_surface_t *d, int32_t x, int32_t y, mv_surface_t *s, const mv_rect_t *from)
{ copy_op(B_BLEND, d, x, y, s, from, MV_FMT_ARGB4444, 0, 0); }
void mv_mask(mv_surface_t *d, int32_t x, int32_t y, mv_surface_t *s, const mv_rect_t *from, mv_color_t c)
{ copy_op(B_GLYPH, d, x, y, s, from, MV_FMT_A4, 0, c); }

/* ---------------------------------------------------------------- the CPU */
static uint32_t conv(uint32_t format, mv_color_t c)
{
	uint32_t a = c >> 24, r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
	switch (format) {
	case MV_FMT_RGB565: return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
	case MV_FMT_ARGB4444: return (a >> 4) << 12 | (r >> 4) << 8 | (g >> 4) << 4 | b >> 4;
	case MV_FMT_CLUT8: return c & 255;
	default: return a >> 4;         /* A4 */
	}
}
static void put_px(const mv_surface_t *s, uint8_t *base, int x, int y, uint32_t v)
{
	uint8_t *row = base + (uint32_t)y * s->stride;
	switch (s->format) {
	case MV_FMT_CLUT8: row[x] = (uint8_t)v; break;
	case MV_FMT_A4: {
		uint8_t *p = row + x / 2;
		*p = x & 1 ? (uint8_t)((*p & 0xF0) | v) : (uint8_t)((*p & 0x0F) | v << 4);
		break;
	}
	default: ((uint16_t *)row)[x] = (uint16_t)v;
	}
}
static int inside(const mv_surface_t *s, int x, int y)
{
	return x >= s->clip.x && y >= s->clip.y && x < s->clip.x + s->clip.w && y < s->clip.y + s->clip.h;
}

void mv_plot(mv_surface_t *s, int32_t x, int32_t y, mv_color_t c)
{
	if (!ok(s) || !inside(s, x, y)) return;
	uint8_t *b = mv_surface_lock(s);
	put_px(s, b, x, y, conv(s->format, c));
}

void mv_line(mv_surface_t *s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, mv_color_t c)
{
	if (!ok(s)) return;
	uint8_t *b = mv_surface_lock(s);
	uint32_t v = conv(s->format, c);
	int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
	int32_t sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
	for (;;) {
		if (inside(s, x0, y0)) put_px(s, b, x0, y0, v);
		if (x0 == x1 && y0 == y1) break;
		int32_t e2 = 2 * e;
		if (e2 >= dy) { e += dy; x0 += sx; }
		if (e2 <= dx) { e += dx; y0 += sy; }
	}
}

void mv_frame(mv_surface_t *s, const mv_rect_t *r, mv_color_t c)
{
	if (!ok(s) || !r || r->w <= 0 || r->h <= 0) return;
	int x1 = r->x + r->w - 1, y1 = r->y + r->h - 1;
	mv_line(s, r->x, r->y, x1, r->y, c);
	if (y1 != r->y) mv_line(s, r->x, y1, x1, y1, c);
	if (r->h > 2) {
		mv_line(s, r->x, r->y + 1, r->x, y1 - 1, c);
		if (x1 != r->x) mv_line(s, x1, r->y + 1, x1, y1 - 1, c);
	}
}

/* rows of the surface's own format between SRAM and the surface; RGB565 / ARGB4444 / CLUT8 whole pixels,
 * A4 from an even x */
static mv_err_t rows(mv_surface_t *s, int x, int y, int w, int h, uint8_t *mem, uint32_t stride, int to_vram)
{
	int bpp2 = s->format == MV_FMT_A4 ? 1 : s->format == MV_FMT_CLUT8 ? 2 : 4;    /* half-bytes a pixel */
	if (s->format == MV_FMT_A4 && (x & 1)) return MV_EINVAL;
	uint8_t *b = mv_surface_lock(s);
	for (int r = 0; r < h; r++) {
		uint8_t *v = b + (uint32_t)(y + r) * s->stride + (uint32_t)(x * bpp2) / 2, *m = mem + (uint32_t)r * stride;
		uint32_t n = (uint32_t)(w * bpp2 + 1) / 2;
		if (to_vram) memcpy(v, m, n); else memcpy(m, v, n);
	}
	return 0;
}

mv_err_t mv_put(mv_surface_t *d, int32_t x, int32_t y, const void *pixels, uint32_t w, uint32_t h, uint32_t stride, uint32_t format)
{
	if (!ok(d) || !pixels || format != d->format) return MV_EINVAL;
	int cx = x, cy = y, cw = (int)w, ch = (int)h;
	if (!clip(d, &cx, &cy, &cw, &ch)) return 0;
	int bpp2 = format == MV_FMT_A4 ? 1 : format == MV_FMT_CLUT8 ? 2 : 4;
	const uint8_t *p = (const uint8_t *)pixels + (uint32_t)(cy - y) * stride + (uint32_t)((cx - x) * bpp2) / 2;
	return rows(d, cx, cy, cw, ch, (uint8_t *)p, stride, 1);
}

mv_err_t mv_get(mv_surface_t *s, const mv_rect_t *r, void *pixels, uint32_t stride)
{
	if (!ok(s) || !r || !pixels) return MV_EINVAL;
	if (r->x < 0 || r->y < 0 || r->w <= 0 || r->h <= 0 || r->x + r->w > (int)s->w || r->y + r->h > (int)s->h) return MV_EINVAL;
	return rows(s, r->x, r->y, r->w, r->h, pixels, stride, 0);
}

/* ---------------------------------------------------------------- fonts and images: О4.6 */
mv_font_t *mv_font_open(const char *name, uint32_t px, uint32_t flags) { (void)name; (void)px; (void)flags; return 0; }
void mv_font_close(mv_font_t *f) { (void)f; }
void mv_font_metrics(mv_font_t *f, struct mv_font_metrics *m) { (void)f; (void)m; }
int32_t mv_text(mv_surface_t *s, mv_font_t *f, int32_t x, int32_t y, const char *utf8, int32_t bytes, mv_color_t c)
{ (void)s; (void)f; (void)y; (void)utf8; (void)bytes; (void)c; return x; }
int32_t mv_text_width(mv_font_t *f, const char *utf8, int32_t bytes) { (void)f; (void)utf8; (void)bytes; return 0; }
int32_t mv_text_fit(mv_font_t *f, const char *utf8, int32_t bytes, int32_t width) { (void)f; (void)utf8; (void)bytes; (void)width; return 0; }
mv_surface_t *mv_image_load(const char *path, uint32_t format) { (void)path; (void)format; return 0; }
mv_err_t mv_image_save(mv_surface_t *s, const char *path) { (void)s; (void)path; return MV_ENOSYS; }
