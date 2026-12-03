/* Drawing into window buffers in the video memory with the blitter. */
#ifndef GFX_H
#define GFX_H
#include <stdint.h>
#include "font.h"

typedef struct { uint32_t base; uint16_t stride, w, h; } surf_t;   /* RGB565 buffer in VRAM */

void gfx_init(void);                          /* fonts -> VRAM */
void blt_wait(void);
void gfx_fill(const surf_t *s, int x, int y, int w, int h, uint32_t argb);
void gfx_gradv(const surf_t *s, int x, int y, int w, int h, uint32_t top, uint32_t bottom);
void gfx_copy(const surf_t *s, int sx, int sy, int dx, int dy, int w, int h);
int gfx_text(const surf_t *s, const font_t *f, int x, int y, const char *utf8, uint32_t argb);  /* y = top; returns end x */
int gfx_text_width(const font_t *f, const char *utf8);
void vram_write(uint32_t addr, const void *src, uint32_t n);   /* CPU copy through the window */
#endif
