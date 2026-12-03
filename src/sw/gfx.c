#include "gfx.h"
#include "hw.h"

#define FONT_VRAM 0x1E00000u
static uint32_t font_vram[2];

void vram_write(uint32_t addr, const void *src, uint32_t n)
{
	const uint8_t *p = src;
	while (n) {
		uint32_t bank = addr >> 22, off = addr & 0x3FFFFF, run = 0x400000 - off;
		if (run > n) run = n;
		VID_VRAM_BANK = (uint16_t)bank;
		volatile uint8_t *d = VWIN + off;
		for (uint32_t i = 0; i < run; i++) d[i] = p[i];
		p += run; addr += run; n -= run;
	}
}

static uint32_t font_bytes(const font_t *f)
{
	const glyph_t *g = &f->g[f->count - 1];
	uint32_t last = g->off + (uint32_t)((g->w + 1) / 2) * g->h, max = last;
	for (int i = 0; i < f->count; i++) {
		uint32_t e = f->g[i].off + (uint32_t)((f->g[i].w + 1) / 2) * f->g[i].h;
		if (e > max) max = e;
	}
	return max;
}

void gfx_init(void)
{
	font_vram[0] = FONT_VRAM;
	uint32_t n = font_bytes(&font_ui);
	vram_write(font_vram[0], font_ui.data, n);
	font_vram[1] = (FONT_VRAM + n + 15) & ~15u;
	vram_write(font_vram[1], font_bold.data, font_bytes(&font_bold));
}

void blt_wait(void) { while (BLT_STATUS & 1) ; }

void gfx_fill(const surf_t *s, int x, int y, int w, int h, uint32_t argb)
{
	if (w <= 0 || h <= 0) return;
	blt_wait();
	BLT_DST = s->base + (uint32_t)y * s->stride + 2u * (uint32_t)x;
	BLT_DSTRIDE = s->stride; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h; BLT_COLOR = argb;
	BLT_CMD = BLT_FILL;
}

void gfx_gradv(const surf_t *s, int x, int y, int w, int h, uint32_t top, uint32_t bottom)
{
	blt_wait();
	BLT_DST = s->base + (uint32_t)y * s->stride + 2u * (uint32_t)x;
	BLT_DSTRIDE = s->stride; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h;
	BLT_COLOR = top; BLT_COLOR2 = bottom;
	BLT_CMD = BLT_GRADV;
}

void gfx_copy(const surf_t *s, int sx, int sy, int dx, int dy, int w, int h)
{
	blt_wait();
	BLT_SRC = s->base + (uint32_t)sy * s->stride + 2u * (uint32_t)sx;
	BLT_DST = s->base + (uint32_t)dy * s->stride + 2u * (uint32_t)dx;
	BLT_SSTRIDE = s->stride; BLT_DSTRIDE = s->stride; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h;
	BLT_CMD = BLT_COPY;
}

static uint32_t utf8_next(const char **ps)
{
	const unsigned char *s = (const unsigned char *)*ps;
	uint32_t c = *s++;
	if (c >= 0xC0 && c < 0xE0 && (*s & 0xC0) == 0x80) c = (c & 0x1F) << 6 | (*s++ & 0x3F);
	else if (c >= 0xE0 && c < 0xF0) { c = (c & 0x0F) << 12 | (s[0] & 0x3F) << 6 | (s[1] & 0x3F); s += 2; }
	*ps = (const char *)s;
	return c;
}

static const glyph_t *find(const font_t *f, uint32_t c)
{
	int lo = 0, hi = f->count - 1;
	while (lo <= hi) {
		int m = (lo + hi) >> 1;
		if (f->g[m].code == c) return &f->g[m];
		if (f->g[m].code < c) lo = m + 1; else hi = m - 1;
	}
	return c == '?' ? 0 : find(f, '?');
}

int gfx_text_width(const font_t *f, const char *s)
{
	int x = 0;
	while (*s) { const glyph_t *g = find(f, utf8_next(&s)); if (g) x += g->adv; }
	return x;
}

int gfx_text(const surf_t *s, const font_t *f, int x, int y, const char *str, uint32_t argb)
{
	uint32_t fv = f == &font_bold ? font_vram[1] : font_vram[0];
	while (*str) {
		const glyph_t *g = find(f, utf8_next(&str));
		if (!g) continue;
		if (g->w && g->h) {
			blt_wait();
			BLT_SRC = fv + g->off;
			BLT_SSTRIDE = (uint16_t)((g->w + 1) / 2);
			BLT_DST = s->base + (uint32_t)(y + g->yoff) * s->stride + 2u * (uint32_t)(x + g->xoff);
			BLT_DSTRIDE = s->stride; BLT_W = g->w; BLT_H = g->h; BLT_COLOR = argb;
			BLT_CMD = BLT_GLYPH;
		}
		x += g->adv;
	}
	return x;
}
