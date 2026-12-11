/* Malvina OS gfx: deflate (RFC 1950 / 1951) for PNG saving, Б1.4 (mv_image_save, gfx 26): our own, small and fast on
 * the 68000 rather than tight - one block of the fixed Huffman codes; matches by a hash of 3 bytes (its last place
 * only) and two places a picture repeats itself at: the pixel before and the row above (the caller's distances).
 * Plain C, no kernel calls: the caller gives the memory and the output (built on the PC too: tests/o7img). */
#ifndef GFX_DEFLATE_H
#define GFX_DEFLATE_H
#include <stdint.h>

#define DFL_BUF 65536u                  /* the input window: 32 KB of history, up to 32 KB more */
#define DFL_HASH 4096u

struct dfl {
	int32_t (*out)(void *arg, const uint8_t *p, uint32_t n);  /* the compressed bytes: 0, or an error (kept, returned) */
	void *arg;
	uint32_t d1, d2;                /* the distances tried first (a pixel's bytes, a row's bytes); 0: none */
	uint8_t *buf;                   /* DFL_BUF bytes, the caller's */
	uint16_t *head;                 /* DFL_HASH entries, the caller's: a place + 1, 0 none */
	uint32_t pos, end;              /* the next byte to code, the end of the input in buf */
	uint32_t bits;                  /* LSB first */
	int nb;
	uint32_t s1, s2;                /* adler-32 */
	int32_t err;
	uint8_t obuf[512];
	uint32_t on;
	uint16_t lcode[288];            /* the fixed codes, reversed */
	uint8_t llen[288];
	uint8_t lsym[259];              /* a length 3..258: its code - 257 */
	uint8_t dlo[257], dhi[256];     /* a distance: its code (1..256: dlo[d], else dhi[(d - 1) >> 7]) */
};

/* z->out, arg, d1, d2, buf, head set by the caller: the zlib header and the block's header; 0 or the out error */
int32_t dfl_start(struct dfl *z);
/* n more bytes of the input; 0 or the out error */
int32_t dfl_write(struct dfl *z, const uint8_t *p, uint32_t n);
/* the rest, the block's end, adler-32; 0 or the out error */
int32_t dfl_end(struct dfl *z);
#endif
