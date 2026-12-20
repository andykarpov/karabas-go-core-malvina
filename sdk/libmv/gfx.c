/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* libmv: drawing with the blitter, text (Ф6.4). Rectangles are clipped to the surfaces; a call waits
 * only for the previous blitter operation, then starts its own and returns. */
#include "mv.h"
#include "mv/hw.h"

#define FONT_VRAM 0x1E00000u        /* the SDK's area of the video memory (video.c) */

void mv_blit_wait(void) { while (BLT_STATUS & 1) ; }

static uint32_t at(const mv_surf_t *s, int x, int y) { return s->base + (uint32_t)y * s->stride + 2u * (uint32_t)x; }

/* clip (x, y, w, h) to the surface; 0 = nothing left */
static int clip(const mv_surf_t *s, int *x, int *y, int *w, int *h)
{
	if (*x < 0) { *w += *x; *x = 0; }
	if (*y < 0) { *h += *y; *y = 0; }
	if (*x + *w > s->w) *w = s->w - *x;
	if (*y + *h > s->h) *h = s->h - *y;
	return *w > 0 && *h > 0;
}

/* clip a copy against both surfaces (the source rectangle moves with the destination one) */
static int clip2(const mv_surf_t *d, int *dx, int *dy, const mv_surf_t *s, int *sx, int *sy, int *w, int *h)
{
	if (*sx < 0) { *dx -= *sx; *w += *sx; *sx = 0; }
	if (*sy < 0) { *dy -= *sy; *h += *sy; *sy = 0; }
	if (*sx + *w > s->w) *w = s->w - *sx;
	if (*sy + *h > s->h) *h = s->h - *sy;
	int x0 = *dx, y0 = *dy;
	if (!clip(d, dx, dy, w, h)) return 0;
	*sx += *dx - x0; *sy += *dy - y0;
	return 1;
}

void mv_fill(const mv_surf_t *s, int x, int y, int w, int h, uint32_t argb)
{
	if (!clip(s, &x, &y, &w, &h)) return;
	mv_blit_wait();
	BLT_DST = at(s, x, y); BLT_DSTRIDE = s->stride; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h; BLT_COLOR = argb;
	BLT_CMD = BLT_FILL;
}

void mv_gradv(const mv_surf_t *s, int x, int y, int w, int h, uint32_t top, uint32_t bottom)
{
	/* clipping the top changes the start colour: the blitter runs from the visible first line */
	int y0 = y, h0 = h;
	if (!clip(s, &x, &y, &w, &h)) return;
	if (y != y0 || h != h0) {
		uint32_t t = 0, b = 0;
		for (int sh = 0; sh < 32; sh += 8) {
			int c1 = (int)(top >> sh & 255), c2 = (int)(bottom >> sh & 255), n = h0 > 1 ? h0 - 1 : 1;
			t |= (uint32_t)(c1 + (c2 - c1) * (y - y0) / n) << sh;
			b |= (uint32_t)(c1 + (c2 - c1) * (y - y0 + h - 1) / n) << sh;
		}
		top = t; bottom = b;
	}
	mv_blit_wait();
	BLT_DST = at(s, x, y); BLT_DSTRIDE = s->stride; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h;
	BLT_COLOR = top; BLT_COLOR2 = bottom;
	BLT_CMD = BLT_GRADV;
}

static void copy_op(int cmd, const mv_surf_t *d, int dx, int dy, const mv_surf_t *s, int sx, int sy, int w, int h, uint16_t key)
{
	if (!clip2(d, &dx, &dy, s, &sx, &sy, &w, &h)) return;
	mv_blit_wait();
	BLT_SRC = at(s, sx, sy); BLT_DST = at(d, dx, dy);
	BLT_SSTRIDE = s->stride; BLT_DSTRIDE = d->stride; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h; BLT_KEY = key;
	BLT_CMD = (uint16_t)cmd;
}

void mv_copy(const mv_surf_t *d, int dx, int dy, const mv_surf_t *s, int sx, int sy, int w, int h)
{ copy_op(BLT_COPY, d, dx, dy, s, sx, sy, w, h, 0); }
void mv_copy_key(const mv_surf_t *d, int dx, int dy, const mv_surf_t *s, int sx, int sy, int w, int h, uint16_t key)
{ copy_op(BLT_COPY_KEY, d, dx, dy, s, sx, sy, w, h, key); }
void mv_blend(const mv_surf_t *d, int dx, int dy, const mv_surf_t *s, int sx, int sy, int w, int h)
{ copy_op(BLT_BLEND, d, dx, dy, s, sx, sy, w, h, 0); }

void mv_upload(const mv_surf_t *s, int x, int y, int w, int h, const uint16_t *px)
{
	int x0 = x, y0 = y, w0 = w;
	if (!clip(s, &x, &y, &w, &h)) return;
	px += (y - y0) * w0 + (x - x0);
	mv_blit_wait();
	for (int r = 0; r < h; r++, px += w0) mv_vram_write(at(s, x, y + r), px, 2u * (uint32_t)w);
}

/* ---------------------------------------------------------------- text */

/* fonts go to the SDK's area of the video memory on first use, one after the other; only the fonts a
 * program uses are linked into it */
#define NFONT 8
static const mv_font_t *font_list[NFONT];
static uint32_t font_at[NFONT], font_next = FONT_VRAM;

static uint32_t font_bytes(const mv_font_t *f)
{
	uint32_t max = 0;
	for (int i = 0; i < f->count; i++) {
		uint32_t e = f->g[i].off + (uint32_t)((f->g[i].w + 1) / 2) * f->g[i].h;
		if (e > max) max = e;
	}
	return max;
}

static uint32_t font_addr(const mv_font_t *f)
{
	int i;
	for (i = 0; i < NFONT && font_list[i]; i++) if (font_list[i] == f) return font_at[i];
	if (i == NFONT) i = NFONT - 1;               /* more fonts than slots: the last one is reused */
	uint32_t n = font_bytes(f);
	font_list[i] = f; font_at[i] = font_next;
	mv_vram_write(font_next, f->data, n);
	font_next = (font_next + n + 15) & ~15u;
	return font_at[i];
}

static uint32_t utf8_next(const char **ps)
{
	const unsigned char *s = (const unsigned char *)*ps;
	uint32_t c = *s++;
	if (c >= 0xC0 && c < 0xE0 && (*s & 0xC0) == 0x80) c = (c & 0x1F) << 6 | (*s++ & 0x3F);
	else if (c >= 0xE0 && c < 0xF0 && (s[0] & 0xC0) == 0x80 && (s[1] & 0xC0) == 0x80) { c = (c & 0x0F) << 12 | (s[0] & 0x3F) << 6 | (s[1] & 0x3F); s += 2; }
	*ps = (const char *)s;
	return c;
}

static const mv_glyph_t *find(const mv_font_t *f, uint32_t c)
{
	int lo = 0, hi = f->count - 1;
	while (lo <= hi) {
		int m = (lo + hi) >> 1;
		if (f->g[m].code == c) return &f->g[m];
		if (f->g[m].code < c) lo = m + 1; else hi = m - 1;
	}
	return c == '?' ? 0 : find(f, '?');
}

int mv_text_width(const mv_font_t *f, const char *s)
{
	int x = 0;
	while (*s) { const mv_glyph_t *g = find(f, utf8_next(&s)); if (g) x += g->adv; }
	return x;
}

int mv_text(const mv_surf_t *s, const mv_font_t *f, int x, int y, const char *str, uint32_t argb)
{
	uint32_t fv = font_addr(f);
	while (*str) {
		const mv_glyph_t *g = find(f, utf8_next(&str));
		if (!g) continue;
		int gx = x + g->xoff, gy = y + g->yoff, w = g->w, h = g->h, cx = gx, cy = gy;
		if (w && h && clip(s, &cx, &cy, &w, &h)) {
			int sstride = (g->w + 1) / 2;
			if ((cx - gx) & 1) {                 /* A4 source (2 pixels a byte) cannot start in the middle */
				cx++; w--;                        /* of a byte: one more column cut at the surface's left edge */
				if (w <= 0) goto next;
			}
			mv_blit_wait();
			BLT_SRC = fv + g->off + (uint32_t)(cy - gy) * (uint32_t)sstride + (uint32_t)(cx - gx) / 2;
			BLT_SSTRIDE = (uint16_t)sstride;
			BLT_DST = at(s, cx, cy); BLT_DSTRIDE = s->stride; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h; BLT_COLOR = argb;
			BLT_CMD = BLT_GLYPH;
		}
	next:
		x += g->adv;
	}
	return x;
}
