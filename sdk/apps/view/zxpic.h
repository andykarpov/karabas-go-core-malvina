/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О67: the pictures of the ZX Spectrum and its kin (zxart.ee's formats): the file whole in memory, rows of RGB565 out of it.
 * Without the system: built on the PC too (tests/o67zx). The layouts are of moroz1999/zx-image (CC0), the colours its "srgb". */
#ifndef ZXPIC_H
#define ZXPIC_H
#include <stdint.h>

#define ZX_FILE_MAX 262144u             /* a file longer than this: its beginning is enough (an animation's first frame) */

struct zx_pic {
	uint16_t w, h;                  /* the picture */
	uint8_t twice;                  /* its points are big: worth showing doubled */
	/* inside */
	const uint8_t *d;
	uint32_t n;
	uint8_t kind, ah, flags, bpp;
	uint16_t ox, oy;                /* the screen in it: a border round it */
	uint16_t sw, sh;
	struct { const uint8_t *px, *at; } s[2];
	const uint8_t *border;
	uint8_t b[2];                   /* a plain border's colours */
	uint16_t pal[256];
	uint8_t row[2][256];            /* the colour numbers of a row of a screen */
};

int zx_known(const char *name, uint32_t size);  /* a name and a size that may be such a picture: 1 */
int zx_open(struct zx_pic *p, const char *name, const uint8_t *d, uint32_t n, uint32_t size);   /* d: the first n bytes of the file of size; stays the caller's while p is used: 1, 0: not one */
void zx_row(struct zx_pic *p, uint32_t y, uint16_t *out);       /* the row y (0 .. h - 1): w points */
#endif
