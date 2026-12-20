/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: types of the gfx library (surfaces in video memory, the blitter, fonts, images). О0.
 * A surface is a rectangle of pixels in video memory. The blitter draws into RGB565 surfaces only;
 * the other formats are drawn by the CPU (mv_surface_lock) or used as sources / window contents.
 * Drawing is direct: a call takes the blitter lock for one operation (docs/OS-PLAN.md 3.4), so tasks
 * can draw at the same time without corrupting each other. */
#ifndef OS_GFX_TYPES_H
#define OS_GFX_TYPES_H
#include "os/types.h"

#define MV_FMT_RGB565   0               /* 16 bit: the blitter's destination, windows */
#define MV_FMT_CLUT8    1               /* 8 bit, the palette of the window (wm) */
#define MV_FMT_ARGB4444 2               /* 16 bit with alpha: icons, cursors, sprites, shaped windows */
#define MV_FMT_A4       3               /* 4-bit alpha, 2 pixels a byte (high nibble left): glyphs, masks */

#define MV_SURF_CLEAR   0x0001          /* filled with 0 */

struct mv_surface_info {
	uint32_t size;
	uint32_t format;                /* MV_FMT_* */
	uint32_t w, h;
	uint32_t stride;                /* bytes per row */
	uint32_t vram;                  /* the VRAM address of the top-left pixel */
};

#define MV_FONT_BOLD    0x0001
#define MV_FONT_ITALIC  0x0002
#define MV_FONT_MONO    0x0004          /* the monospaced family whatever the name */

struct mv_font_metrics {
	uint32_t size;
	int32_t ascent, descent;        /* pixels above / below the baseline */
	int32_t line_height;
	int32_t max_advance;            /* the widest glyph (= every glyph in a monospaced font) */
	uint32_t px;                    /* О4.6: the size opened (the nearest there is) */
	uint32_t style;                 /* MV_FONT_BOLD / ITALIC as opened */
};

/* О7.3 images (OS-API 65) */
#define MV_IMAGE_BMP    1
#define MV_IMAGE_PNG    2
#define MV_IMAGE_JPEG   3
#define MV_IMAGE_ALPHA  0x0001          /* the file has alpha (PNG with alpha or tRNS, BMP with an alpha mask) */

struct mv_image_info {
	uint32_t size;
	uint32_t kind;                  /* MV_IMAGE_* */
	uint32_t w, h;                  /* in the file */
	uint32_t bits;                  /* a pixel in the file */
	uint32_t flags;                 /* MV_IMAGE_ALPHA */
};

struct mv_image_load {
	uint32_t size;
	const char *path;
	uint32_t format;                /* MV_FMT_RGB565 or MV_FMT_ARGB4444 */
	uint32_t max_w, max_h;          /* 0: 2047; the result fits, never enlarged */
	int32_t (*band)(void *arg, mv_surface_t *s, uint32_t y0, uint32_t y1);   /* after every band of rows; nonzero: stop */
	void *arg;
};

#endif
