/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* «Видеотекс» (О46): a viewdata screen, 40 x 24 (Prestel, the SAA5050's look): bytes in, changed places out. Built on the PC
 * too (tests/o46videotex). A place keeps the code received: 0 .. 0x1F an attribute (ESC + 0x40 .. 0x5F), 0x20 .. 0x7F a
 * character; what a place looks like is worked out from its row, from the left. */
#ifndef VDCORE_H
#define VDCORE_H
#include <stdint.h>
#define VD_W 40
#define VD_H 24
/* a place as shown: the code, the colours 0 .. 7 (bits red, green, blue) */
#define VD_CH(c) ((c) & 0x7F)
#define VD_FG(c) ((c) >> 8 & 7)
#define VD_BG(c) ((c) >> 11 & 7)
#define VD_MOSAIC (1u << 14)
#define VD_SEP (1u << 15)               /* a mosaic of separate blocks */
#define VD_TOP (1u << 16)               /* the upper half of a double-height character */
#define VD_BOTTOM (1u << 17)
#define VD_FLASH (1u << 18)
#define VD_CONCEAL (1u << 19)

struct vd {
	uint8_t cell[VD_H][VD_W];
	int x, y, cursor;               /* the cursor's place; seen */
	int esc, iac;
	uint32_t clears;                /* pages begun (FF) */
	uint32_t dirty;                 /* rows changed since the last vd_show */
	uint8_t dbl[VD_H], low[VD_H];   /* a row with double-height characters; the row under one: its lower halves */
	uint32_t look[VD_H][VD_W];      /* as shown last */
};
void vd_init(struct vd *v);
void vd_feed(struct vd *v, const uint8_t *b, uint32_t n);
/* the places which look otherwise than at the last call */
void vd_show(struct vd *v, void (*put)(void *ctx, int x, int y, uint32_t look), void *ctx);
/* a place's picture w x 20 (w: 12 or 16), 0 .. 15 a dot, by the bits of its look */
void vd_glyph(uint32_t look, int w, uint8_t *a);
int vd_text(const struct vd *v, char *b, int size);     /* the screen's text in UTF-8, at most size - 1 bytes; its length */
#endif
