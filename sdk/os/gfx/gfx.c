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
 * Fonts: О4.6 (below); images later. */
#include <string.h>
#include "exec.h"
#include "gfx.h"
#include "dos.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

#define SURF_MAGIC 0x4D565346u          /* 'MVSF' */
struct mv_surface {
	uint32_t magic;
	uint32_t vram;                  /* the top-left pixel */
	uint32_t w, h, stride, format;
	mv_rect_t clip;                 /* inside the surface */
	mv_tid_t proc;                  /* the process that made it: only it frees it (a window's is the server's) */
	uint32_t view;                  /* О4.7: a part of another surface (a decorated window's content): no memory of its own */
};

enum { B_FILL = 1, B_COPY, B_COPY_KEY, B_BLEND, B_GLYPH, B_GRADV };

static int ok(const mv_surface_t *s) { return s && s->magic == SURF_MAGIC; }

static uint32_t row_bytes(uint32_t w, uint32_t format)
{
	uint32_t b = format == MV_FMT_A4 ? (w + 1) / 2 : format == MV_FMT_CLUT8 ? w : 2 * w;
	return (b + 7) & ~7u;           /* even rows for the blitter, 8 for the windows */
}

/* ---------------------------------------------------------------- the blitter's lock */
/* Б2.3: polled first (most blits are short), then asleep until the BLIT interrupt (correction 77; yielding cost wm
 * ~35 % while programs started: 16 000 traps and schedules). The interrupt is on only while somebody waits: the task's
 * bit in k_pub.blit_wait, then IRQ_BLIT in IRQ_MASK (each one instruction: no interrupt splits it), then the status
 * read again - an end after it finds the mask on and the bit set. The interrupt takes the mask bit out and signals the
 * set. IRQ_STAT keeps the bit of every end while masked: cleared before the mask goes on (only when nobody waits). The
 * timeout is a guard only (an end lost between a clear and an enable). */
static void blt_wait(void)
{
	for (int k = 0; k < 32; k++) if (!(BLT_STATUS & 1)) return;
	uint32_t slot = (uint32_t)K_PUB->cur->id & 63, bit = 1u << (slot & 31);
	volatile uint32_t *set = &K_PUB->blit_wait[slot >> 5];
	do {                                    /* woken and idle: out, the mask left as the interrupt left it (off) */
		__asm__ volatile("or.l %1,%0" : "+m"(*set) : "d"(bit) : "memory");
		if (!(SYS_IRQ_MASK & IRQ_BLIT)) SYS_IRQ_STAT = IRQ_BLIT;
		__asm__ volatile("or.w %0,0xE0000A" : : "i"(IRQ_BLIT) : "memory");
		if (!(BLT_STATUS & 1)) break;
		mv_wait(K_SIG_BLIT, 20000);
	} while (BLT_STATUS & 1);
	__asm__ volatile("and.l %1,%0" : "+m"(*set) : "d"(~bit) : "memory");
	mv_wait(K_SIG_BLIT, 0);                 /* a late signal: not left for the next wait */
}
static void blt_take(void)
{
	mv_sem_obtain(K_PUB->blit_sem, MV_FOREVER);
	blt_wait();
}
static void blt_go(uint16_t cmd)
{
	BLT_CMD = cmd;
	mv_sem_release(K_PUB->blit_sem);
}

void mv_sync(void)
{
	blt_wait();
}

/* ---------------------------------------------------------------- surfaces */
mv_surface_t *mv_surface_new(uint32_t w, uint32_t h, uint32_t format, uint32_t flags)
{
	if (!w || !h || w > 2047 || h > 2047 || format > MV_FMT_A4) return 0;
	uint32_t stride = row_bytes(w, format), bytes = stride * h;
	mv_surface_t *s = mv_alloc(sizeof *s, MV_MEM_CLEAR | MV_MEM_PROCESS);   /* the process's (correction 66): */
	if (!s) return 0;                                                       /* a thread's outlives it */
	s->vram = mv_vram_alloc(bytes, MV_VRAM_SURFACE | MV_VRAM_PROCESS);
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
	if (!s->view) mv_vram_free(s->vram);   /* the kernel keeps it while the blitter runs */
	mv_free(s);
}

/* О4.7, for wm only (not a slot): a surface showing the rectangle of s - the same video memory and stride;
 * freeing it frees the record only (s must outlive it) */
mv_surface_t *__mv_surface_view(mv_surface_t *s, int32_t x, int32_t y, int32_t w, int32_t h)
{
	if (!ok(s) || s->view || x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > (int32_t)s->w || y + h > (int32_t)s->h || s->format == MV_FMT_A4) return 0;
	mv_surface_t *v = mv_alloc(sizeof *v, MV_MEM_CLEAR | MV_MEM_PROCESS);
	if (!v) return 0;
	*v = *s;
	v->vram = s->vram + (uint32_t)y * s->stride + (uint32_t)x * (s->format == MV_FMT_CLUT8 ? 1u : 2u);
	v->w = (uint32_t)w; v->h = (uint32_t)h;
	v->clip = (mv_rect_t){ 0, 0, (int16_t)w, (int16_t)h };
	v->view = 1;
	v->proc = K_PUB->cur->process;
	return v;
}

/* О8, for wm only (not a slot): the boot ROM's boot screen (RGB565, w x h, stride as mv_surface_new's) as a surface of
 * this process - the kernel gives its video memory once (K_BOOTPIC); 0 if there is none */
int32_t __mv_bootpic_take(void);
mv_surface_t *__mv_surface_boot(uint32_t w, uint32_t h)
{
	mv_surface_t *s = mv_alloc(sizeof *s, MV_MEM_CLEAR | MV_MEM_PROCESS);
	if (!s) return 0;
	int32_t a = __mv_bootpic_take();
	if (a == -1) { mv_free(s); return 0; }
	s->magic = SURF_MAGIC;
	s->vram = (uint32_t)a;
	s->proc = K_PUB->cur->process;
	s->w = w; s->h = h; s->stride = row_bytes(w, MV_FMT_RGB565); s->format = MV_FMT_RGB565;
	s->clip = (mv_rect_t){ 0, 0, (int16_t)w, (int16_t)h };
	return s;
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
	if (s->format == MV_FMT_RGB565) {       /* Б2.3: four fills by the blitter (wm's frames: 33 000 pixels by the CPU
	                                         * while 5 programs start, 10 % of wm); opaque, as the lines were (put_px:
	                                         * RGB565 has no alpha), not blended as a fill with alpha would be */
		c |= 0xFF000000u;
		mv_fill(s, &(mv_rect_t){ r->x, r->y, r->w, 1 }, c);
		if (r->h > 1) mv_fill(s, &(mv_rect_t){ r->x, (int16_t)y1, r->w, 1 }, c);
		if (r->h > 2) {
			mv_fill(s, &(mv_rect_t){ r->x, (int16_t)(r->y + 1), 1, (int16_t)(r->h - 2) }, c);
			if (r->w > 1) mv_fill(s, &(mv_rect_t){ (int16_t)x1, (int16_t)(r->y + 1), 1, (int16_t)(r->h - 2) }, c);
		}
		return;
	}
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
	uint8_t *v = mv_surface_lock(s) + (uint32_t)y * s->stride + (uint32_t)(x * bpp2) / 2, *m = mem;
	uint32_t n = (uint32_t)(w * bpp2 + 1) / 2, vs = s->stride;
	for (int r = 0; r < h; r++, v += vs, m += stride)       /* no multiplication a row (__mulsi3: О7.3 JPEG) */
		if (to_vram) memcpy(v, m, n); else memcpy(m, v, n);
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

/* ---------------------------------------------------------------- fonts (О4.6, OS-API 47)
 * Files made on the PC (tools/mkmvf.py), one a family, style and size: /disk/System/Fonts/
 * <Family>[-Bold|-Italic|-BoldItalic]-<px>.mvf. A font opened once is the system's until the machine
 * stops: its table in memory given to the system, its glyphs (A4, one atlas) in the cache, video memory of
 * the system taken in 256 KB pieces from the top. A load is the caller's until the last byte is in (its
 * death frees it all); the cache's place is taken and the entry put in the table last. Lock: font_sem. */
#define FONT_DIR "/disk/System/Fonts"
#define FONT_N 48
#define FONT_CHUNK (256u * 1024)
#define FONT_MAGIC 0x4D56464Eu          /* 'MVFN' */
struct mvf_head {                       /* the file's first 64 bytes (big-endian: the 68000's order) */
	char magic[4];                  /* "MVF1" */
	uint16_t version, flags, px;    /* flags: MV_FONT_BOLD / ITALIC */
	int16_t ascent, descent, line, max_adv;
	uint16_t n, aw, ah;             /* glyphs; the atlas (A4, rows of (aw + 1) / 2 bytes) */
	uint32_t abytes, reserved;
	char family[32];
};
struct mvf_glyph {                      /* n of them after the header, by code point; then the atlas */
	uint32_t cp;
	int16_t adv, bx, by;            /* by: the top of the ink from the baseline (< 0: above it) */
	uint16_t w, h, ax, ay, pad;     /* ax even: an A4 source starts a byte */
};
_Static_assert(sizeof(struct mvf_head) == 64, "mvf head");
_Static_assert(sizeof(struct mvf_glyph) == 20, "mvf glyph");
struct mv_font {
	uint32_t magic;
	struct mvf_head h;
	const struct mvf_glyph *g;
	mv_surface_t *atlas;
	const uint16_t *fast;           /* code points below FAST_N: the glyph's index ('?' for a missing one) */
};
#define FAST_N 0x480                    /* ASCII, Latin-1, Latin Extended-A, Cyrillic */
static struct mv_font *fonts[FONT_N];   /* by the directory's entry; loaded, whole */
static struct fdir { char file[40]; char fam[24]; uint16_t flags, px, first; } *fdir;   /* first: of its family */   /* the directory, read once */
static int nfdir = -1;
static uint32_t chunk, chunk_used, chunk_size;   /* the cache's current piece */

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int same_family(const char *name, const char *fam)   /* "Malvina Sans" = "MalvinaSans" */
{
	for (;;) {
		while (*name == ' ') name++;
		if (!*name || !*fam) return !*name && !*fam;
		if (lower(*name++) != lower(*fam++)) return 0;
	}
}
static void parse_name(const char *n, struct fdir *e)   /* "MalvinaSans-Bold-13.mvf" */
{
	size_t len = strlen(n);
	e->px = 0;
	if (len < 7 || len >= sizeof e->file || strcmp(n + len - 4, ".mvf")) return;
	const char *d1 = strchr(n, '-'), *d2 = n + len - 4;
	while (d2 > n && d2[-1] != '-') d2--;
	if (!d1 || d2 <= n || (size_t)(d1 - n) >= sizeof e->fam) return;
	memcpy(e->fam, n, (size_t)(d1 - n));
	e->fam[d1 - n] = 0;
	strcpy(e->file, n);
	e->flags = 0;
	if (d1 + 1 < d2) {
		if (!strncmp(d1 + 1, "Bold", 4)) e->flags |= MV_FONT_BOLD;
		const char *it = strstr(d1 + 1, "Italic");
		if (it && it < d2) e->flags |= MV_FONT_ITALIC;
	}
	uint32_t px = 0;
	for (const char *p = d2; *p >= '0' && *p <= '9' && px < 1000; p++) px = px * 10 + (uint32_t)(*p - '0');
	e->px = (uint16_t)px;
}
static void scan(void)                  /* no directory (dos not up yet): tried again at the next open */
{
	struct fdir *t = mv_alloc(FONT_N * sizeof *t, MV_MEM_CLEAR);     /* the caller's until whole */
	if (!t) return;
	int32_t d = mv_opendir(FONT_DIR);
	if (d < 0) { mv_free(t); return; }
	static struct mv_dirent de;
	int n = 0;
	de.size = sizeof de;
	while (n < FONT_N && mv_readdir(d, &de) == 0) {
		parse_name(de.name, &t[n]);
		if (!t[n].px) continue;
		t[n].first = (uint16_t)n;
		for (int j = 0; j < n; j++)
			if (!strcmp(t[j].fam, t[n].fam)) { t[n].first = (uint16_t)j; break; }
		n++;
	}
	mv_close(d);
	mv_mem_give(t, 0);
	fdir = t;
	nfdir = n;
}

static mv_err_t read_all(int32_t fd, void *p, uint32_t n)
{
	while (n) {
		int32_t r = mv_read(fd, p, n);
		if (r <= 0) return r < 0 ? r : MV_EIO;
		p = (char *)p + r;
		n -= (uint32_t)r;
	}
	return 0;
}
static int glyphs_ok(const struct mvf_head *h, const struct mvf_glyph *g)
{
	for (uint32_t i = 0; i < h->n; i++) {
		if ((g[i].ax & 1) || g[i].ax + g[i].w > h->aw || g[i].ay + g[i].h > h->ah) return 0;
		if (i && g[i].cp <= g[i - 1].cp) return 0;
	}
	return 1;
}
static int glyph_slow(const struct mvf_head *h, const struct mvf_glyph *g, uint32_t cp)   /* missing: '?'; -1 */
{
	for (int pass = 0; pass < 2; pass++) {
		int lo = 0, hi = h->n - 1;
		while (lo <= hi) {
			int mid = (lo + hi) >> 1;
			uint32_t c = g[mid].cp;
			if (c == cp) return mid;
			if (c < cp) lo = mid + 1; else hi = mid - 1;
		}
		cp = '?';
	}
	return -1;
}
static struct mv_font *load(int best, mv_err_t *err)
{
	char path[80];
	strcpy(path, FONT_DIR "/");
	strcat(path, fdir[best].file);
	int32_t fd = mv_open(path, MV_O_RDONLY, 0);
	if (fd < 0) { *err = fd; return 0; }
	struct mv_font *f = mv_alloc(sizeof *f, MV_MEM_CLEAR);   /* the caller's until whole */
	struct mvf_glyph *g = 0;
	mv_surface_t *a = 0;
	uint8_t *buf = 0;
	uint16_t *fast = 0;
	*err = MV_EINVAL;
	if (!f || read_all(fd, &f->h, sizeof f->h) || memcmp(f->h.magic, "MVF1", 4) || f->h.version != 1 || !f->h.n || f->h.n > 32767
	    || !f->h.aw || !f->h.ah || f->h.aw > 2047 || f->h.ah > 2047
	    || f->h.abytes != row_bytes(f->h.aw, MV_FMT_A4) * f->h.ah) goto bad;
	*err = MV_ENOMEM;
	g = mv_alloc((uint32_t)f->h.n * sizeof *g, 0);
	a = mv_alloc(sizeof *a, MV_MEM_CLEAR);
	buf = mv_alloc(4096, 0);
	fast = mv_alloc(FAST_N * sizeof *fast, 0);
	if (!g || !a || !buf || !fast) goto bad;
	a->stride = row_bytes(f->h.aw, MV_FMT_A4);
	uint32_t bytes = (f->h.abytes + 31) & ~31u;
	if (chunk_used + bytes > chunk_size) {          /* a new piece; the rest of the old one is lost */
		uint32_t n = bytes > FONT_CHUNK ? bytes : FONT_CHUNK;
		mv_forbid();            /* taken and remembered as one step: a kill in between would lose it */
		uint32_t v = mv_vram_alloc(n, MV_VRAM_SURFACE | MV_VRAM_SHARED);
		if (v != 0xFFFFFFFFu) { chunk = v; chunk_used = 0; chunk_size = n; }
		mv_permit();
		if (v == 0xFFFFFFFFu) goto bad;
	}
	*err = MV_EIO;
	if (read_all(fd, g, (uint32_t)f->h.n * sizeof *g)) goto bad;
	*err = MV_EINVAL;
	if (!glyphs_ok(&f->h, g)) goto bad;
	uint16_t q = (uint16_t)glyph_slow(&f->h, g, '?');
	for (uint32_t c = 0; c < FAST_N; c++) fast[c] = q;
	for (uint32_t i = 0; i < f->h.n && g[i].cp < FAST_N; i++) fast[g[i].cp] = (uint16_t)i;
	a->magic = SURF_MAGIC;
	a->vram = chunk + chunk_used;
	a->proc = 0;                    /* nobody's: never freed */
	a->w = f->h.aw; a->h = f->h.ah; a->format = MV_FMT_A4;
	a->clip = (mv_rect_t){ 0, 0, (int16_t)a->w, (int16_t)a->h };
	*err = MV_EIO;
	uint16_t bank = VID_VRAM_BANK;  /* the caller's window into video memory, as it was */
	uint32_t nrows = 4096 / a->stride;
	for (uint32_t y = 0; y < a->h; y += nrows) {
		uint32_t k = a->h - y < nrows ? a->h - y : nrows;
		if (read_all(fd, buf, k * a->stride)) { VID_VRAM_BANK = bank; goto bad; }
		rows(a, 0, (int)y, (int)a->w, (int)k, buf, a->stride, 1);
	}
	VID_VRAM_BANK = bank;
	mv_close(fd);
	mv_free(buf);
	f->g = g;
	f->atlas = a;
	f->fast = fast;
	f->magic = FONT_MAGIC;
	mv_forbid();                    /* whole: the system's from here, in one step */
	chunk_used += bytes;
	mv_mem_give(g, 0);
	mv_mem_give(fast, 0);
	mv_mem_give(a, 0);
	mv_mem_give(f, 0);
	fonts[best] = f;                /* last: the entry whole */
	mv_permit();
	return f;
bad:
	mv_close(fd);
	if (buf) mv_free(buf);
	if (g) mv_free(g);
	if (fast) mv_free(fast);
	if (a) mv_free(a);
	if (f) mv_free(f);
	return 0;
}

/* the family and style asked; no such style: without italic, then without bold, then regular; of the
 * sizes the nearest, the smaller of two as near */
static int pick(const char *fam, uint32_t style, uint32_t px)
{
	const uint32_t tries[4] = { style, style & ~MV_FONT_ITALIC, style & ~MV_FONT_BOLD, 0 };
	uint8_t mine[FONT_N];
	for (int i = 0; i < nfdir; i++)         /* the name compared once a family */
		mine[i] = fdir[i].first == i ? (uint8_t)same_family(fam, fdir[i].fam) : mine[fdir[i].first];
	for (int t = 0; t < 4; t++) {
		int best = -1;
		uint32_t bd = ~0u;
		for (int i = 0; i < nfdir; i++) {
			if (!mine[i] || fdir[i].flags != tries[t]) continue;
			uint32_t d = fdir[i].px > px ? fdir[i].px - px : px - fdir[i].px;
			if (d < bd || (d == bd && fdir[i].px < fdir[best].px)) { bd = d; best = i; }
		}
		if (best >= 0) return best;
	}
	return -1;
}

mv_font_t *mv_font_open(const char *name, uint32_t px, uint32_t flags)
{
	const char *fam = (flags & MV_FONT_MONO) ? "MalvinaMono" : (!name || !*name) ? "MalvinaSans" : name;
	/* the fonts are made from Liberation 2.1.5, whose name is reserved (OFL): renamed for the publication (2026-12-16);
	 * the old names stay aliases of the programs written before */
	if (same_family(fam, "LiberationSans")) fam = "MalvinaSans";
	else if (same_family(fam, "LiberationMono")) fam = "MalvinaMono";
	mv_sem_obtain(K_PUB->font_sem, MV_FOREVER);
	if (nfdir < 0) scan();
	int best = pick(fam, flags & (MV_FONT_BOLD | MV_FONT_ITALIC), px);
	if (best < 0) {                         /* an image made before the renaming: its files are Liberation*.mvf */
		const char *old = same_family(fam, "MalvinaSans") ? "LiberationSans" : same_family(fam, "MalvinaMono") ? "LiberationMono" : 0;
		if (old) best = pick(old, flags & (MV_FONT_BOLD | MV_FONT_ITALIC), px);
	}
	struct mv_font *f = 0;
	mv_err_t err = MV_ENOENT;
	if (best >= 0) {
		f = fonts[best];
		if (!f) f = load(best, &err);
	}
	mv_sem_release(K_PUB->font_sem);
	if (!f) K_PUB->cur->errno_ = -err;
	return f;
}
static int font_ok(const mv_font_t *f) { return f && f->magic == FONT_MAGIC; }
void mv_font_close(mv_font_t *f) { (void)f; }  /* the font stays in the cache for every task */
void mv_font_metrics(mv_font_t *f, struct mv_font_metrics *m)
{
	if (!font_ok(f) || !m || m->size < 4) return;
	struct mv_font_metrics r = { sizeof r, f->h.ascent, f->h.descent, f->h.line, f->h.max_adv, f->h.px, f->h.flags };
	uint32_t n = m->size < sizeof r ? m->size : sizeof r;
	r.size = n;
	memcpy(m, &r, n);
}
/* the next code point of UTF-8; a broken sequence is U+FFFD, one byte */
static uint32_t utf8_next(const uint8_t **p, const uint8_t *e)
{
	const uint8_t *s = *p;
	uint32_t c = *s++;
	int more = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
	if (more < 0 || s + more > e) { *p = *p + 1; return 0xFFFD; }
	c &= more ? 0x3F >> more : 0x7F;
	for (int k = 0; k < more; k++) {
		if ((s[k] & 0xC0) != 0x80) { *p = *p + 1; return 0xFFFD; }
		c = c << 6 | (s[k] & 0x3F);
	}
	*p = s + more;
	return c;
}
static const struct mvf_glyph *glyph(const mv_font_t *f, uint32_t cp)   /* missing: '?' */
{
	int i = cp < FAST_N ? (int16_t)f->fast[cp] : glyph_slow(&f->h, f->g, cp);
	return i < 0 ? 0 : &f->g[i];
}
static const uint8_t *text_end(const char *s, int32_t bytes) { return (const uint8_t *)s + (bytes < 0 ? (int32_t)strlen(s) : bytes); }

int32_t mv_text(mv_surface_t *s, mv_font_t *f, int32_t x, int32_t y, const char *utf8, int32_t bytes, mv_color_t c)
{
	if (!ok(s) || !font_ok(f) || !utf8 || s->format != MV_FMT_RGB565) return 0;
	const uint8_t *p = (const uint8_t *)utf8, *e = text_end(utf8, bytes);
	const mv_surface_t *a = f->atlas;
	int32_t x_start = x;
	mv_sem_obtain(K_PUB->blit_sem, MV_FOREVER);     /* one take for the line: a glyph is a few microseconds */
	while (p < e) {
		const struct mvf_glyph *g = glyph(f, utf8_next(&p, e));
		if (!g) continue;
		int dx = x + g->bx, dy = y + g->by, w = g->w, h = g->h, sx = g->ax, sy = g->ay;
		x += g->adv;
		int x0 = dx, y0 = dy;
		if (!w || !h || !clip(s, &dx, &dy, &w, &h)) continue;
		sx += dx - x0; sy += dy - y0;
		if (sx & 1) { sx++; dx++; if (--w <= 0) continue; }   /* as mv_mask: a source column starts a byte */
		while (BLT_STATUS & 1) {}
		BLT_SRC = a->vram + (uint32_t)sy * a->stride + (uint32_t)sx / 2; BLT_DST = at(s, dx, dy);
		BLT_SSTRIDE = (uint16_t)a->stride; BLT_DSTRIDE = (uint16_t)s->stride; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h;
		BLT_COLOR = c;
		BLT_CMD = B_GLYPH;
	}
	mv_sem_release(K_PUB->blit_sem);
	return x - x_start;
}
int32_t mv_text_width(mv_font_t *f, const char *utf8, int32_t bytes)
{
	if (!font_ok(f) || !utf8) return 0;
	const uint8_t *p = (const uint8_t *)utf8, *e = text_end(utf8, bytes);
	int32_t w = 0;
	while (p < e) { const struct mvf_glyph *g = glyph(f, utf8_next(&p, e)); if (g) w += g->adv; }
	return w;
}
int32_t mv_text_fit(mv_font_t *f, const char *utf8, int32_t bytes, int32_t width)
{
	if (!font_ok(f) || !utf8) return 0;
	const uint8_t *p = (const uint8_t *)utf8, *e = text_end(utf8, bytes);
	int32_t w = 0;
	while (p < e) {
		const uint8_t *q = p;
		const struct mvf_glyph *g = glyph(f, utf8_next(&q, e));
		if (g && w + g->adv > width) break;
		if (g) w += g->adv;
		p = q;
	}
	return (int32_t)(p - (const uint8_t *)utf8);
}

/* ---------------------------------------------------------------- images: image.c (О7.3); saving later */

void __mv_surface_white(mv_surface_t *s)        /* image.c: a loading picture starts white (OS-API 65) */
{
	if (!ok(s)) return;
	blt_take();
	BLT_DST = s->vram; BLT_DSTRIDE = (uint16_t)s->stride; BLT_W = (uint16_t)(s->stride / 2); BLT_H = (uint16_t)s->h;
	BLT_COLOR = 0xFFFFFFFFu;
	blt_go(B_FILL);
}
