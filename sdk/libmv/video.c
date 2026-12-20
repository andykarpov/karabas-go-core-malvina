/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* libmv: screen mode, video memory, windows, sprites, palette (Ф6.4). The window / sprite / palette
 * registers are write-only: the copies here are what mv_win_get returns. */
#include "mv.h"
#include "mv/hw.h"

#define VRAM_SDK  0x1E00000u        /* top 2 MB: fonts (gfx.c), cursor */

static int mode;
static mv_win_t wins[MV_NWIN];
static uint32_t vram_next;

void mv_video_mode(int m) { mode = m == MV_MODE_640x480; VID_MODE = (uint16_t)mode; }
int mv_screen_w(void) { return mode ? 640 : 800; }
int mv_screen_h(void) { return mode ? 480 : 600; }
void mv_backcol(uint32_t rgb) { VID_BACKCOL = rgb & 0xFFFFFF; }

uint32_t mv_vram_alloc(uint32_t bytes)
{
	if (!vram_next) vram_next = 64;          /* 0 means "failed" */
	uint32_t a = (vram_next + 63) & ~63u;
	if (!bytes || a + bytes > VRAM_SDK || a + bytes < a) return 0;
	vram_next = a + bytes;
	return a;
}

void mv_vram_free_all(void) { vram_next = 0; }

/* through the 4 MB CPU window; longs when both sides are even (the 68000 makes two word cycles of each: half the
 * loop, О8: the boot screen's 960 KB) */
void mv_vram_write(uint32_t addr, const void *src, uint32_t n)
{
	const uint8_t *p = src;
	while (n) {
		uint32_t off = addr & 0x3FFFFF, run = 0x400000 - off;
		if (run > n) run = n;
		VID_VRAM_BANK = (uint16_t)(addr >> 22);
		volatile uint8_t *d = VWIN + off;
		uint32_t i = 0;
		if (!(((uintptr_t)p | off) & 1)) {
			for (; i + 3 < run; i += 4) *(volatile uint32_t *)(d + i) = *(const uint32_t *)(p + i);
			for (; i + 1 < run; i += 2) *(volatile uint16_t *)(d + i) = *(const uint16_t *)(p + i);
		}
		for (; i < run; i++) d[i] = p[i];
		p += run; addr += run; n -= run;
	}
}

void mv_vram_read(void *dst, uint32_t addr, uint32_t n)
{
	uint8_t *p = dst;
	while (n) {
		uint32_t off = addr & 0x3FFFFF, run = 0x400000 - off;
		if (run > n) run = n;
		VID_VRAM_BANK = (uint16_t)(addr >> 22);
		volatile uint8_t *s = VWIN + off;
		uint32_t i = 0;
		if (!(((uintptr_t)p | off) & 1))
			for (; i + 1 < run; i += 2) *(uint16_t *)(p + i) = *(volatile uint16_t *)(s + i);
		for (; i < run; i++) p[i] = s[i];
		p += run; addr += run; n -= run;
	}
}

int mv_surf_alloc(mv_surf_t *s, int w, int h)
{
	if (w <= 0 || h <= 0 || w > 2047 || h > 2047) return MV_EINVAL;
	uint32_t stride = ((uint32_t)w * 2 + 15) & ~15u;
	uint32_t a = mv_vram_alloc(stride * (uint32_t)h);
	if (!a) return MV_ENOMEM;
	s->base = a; s->stride = (uint16_t)stride; s->w = (uint16_t)w; s->h = (uint16_t)h;
	return 0;
}

static void win_regs(int n)
{
	const mv_win_t *w = &wins[n];
	volatile hw_win_t *r = &VID_WIN[n];
	r->x = (int16_t)w->x; r->y = (int16_t)w->y;
	r->w = w->surf.w; r->h = w->surf.h;
	r->base = w->surf.base; r->stride = w->surf.stride;
	r->ctrl = (uint16_t)((w->visible ? WIN_EN : 0) | (w->fmt & 3) << 1 | (w->shadow ? WIN_SHADOW : 0) | w->alpha << 8);
}

void mv_win_set(int n, const mv_win_t *w)
{
	if (n < 0 || n >= MV_NWIN) return;
	wins[n] = *w;
	win_regs(n);
}

void mv_win_move(int n, int x, int y)
{
	if (n < 0 || n >= MV_NWIN) return;
	wins[n].x = x; wins[n].y = y;
	VID_WIN[n].x = (int16_t)x; VID_WIN[n].y = (int16_t)y;
}

void mv_win_show(int n, int visible)
{
	if (n < 0 || n >= MV_NWIN) return;
	wins[n].visible = visible != 0;
	win_regs(n);
}

const mv_win_t *mv_win_get(int n) { return n >= 0 && n < MV_NWIN ? &wins[n] : 0; }

void mv_spr_set(int n, uint32_t base, int x, int y, int visible)
{
	if (n < 0 || n >= MV_NSPR) return;
	volatile hw_spr_t *r = &VID_SPR[n];
	r->x = (int16_t)x; r->y = (int16_t)y; r->base = base;
	r->ctrl = visible ? 1 : 0;
}

void mv_spr_move(int n, int x, int y)
{
	if (n < 0 || n >= MV_NSPR) return;
	VID_SPR[n].x = (int16_t)x; VID_SPR[n].y = (int16_t)y;
}

void mv_palette_set(int first, int count, const uint32_t *rgb)
{
	for (int i = 0; i < count && first + i < 256; i++)
		if (first + i >= 0) VID_PALETTE[first + i] = rgb[i] & 0xFFFFFF;
}
