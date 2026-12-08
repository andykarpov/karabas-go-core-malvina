/* Malvina OS gfx: inflate (RFC 1950 / 1951) for PNG, О7.3 (OS-API 65): our own, for the 68000 - codes by a table of
 * 9 bits (longer ones by the canonical limits), the output into a 64 KB window read by the caller as a stream. */
#ifndef GFX_INFLATE_H
#define GFX_INFLATE_H
#include <stdint.h>

#define INF_FAST 9
#define INF_WIN (32768u + 32768u + 258u)        /* 32 KB of history, 32 KB decoded at a time, one match over */

struct inf_huff {
	uint16_t fast[1 << INF_FAST];   /* (length << 9) | symbol; 0: a code longer than 9 bits */
	int32_t maxcode[17];            /* the limit per length, left-aligned to 16 bits */
	uint16_t firstcode[16], firstsym[16];
	uint16_t value[288];            /* the symbols by code order */
};

struct inf {
	int32_t (*in)(void *arg, uint8_t *buf, uint32_t n);   /* the compressed bytes: > 0 read, 0 the end, < 0 an error */
	void *arg;
	const uint8_t *ip, *ie;
	uint8_t ibuf[512];
	uint32_t bits;                  /* LSB first */
	int nb;
	uint8_t *win;                   /* INF_WIN bytes */
	uint32_t wpos, rpos;
	int state;                      /* 0 a block's header, 1 stored, 2 Huffman, 3 the end */
	int last;
	uint32_t left;                  /* stored: bytes left */
	int err;                        /* 0, or MV_EINVAL / MV_EIO */
	struct inf_huff lit, dist;
};

/* z->in, z->arg and z->win set by the caller; reads the zlib header: 0 or MV_EINVAL / MV_EIO */
int32_t inf_start(struct inf *z);
/* n bytes of the output into dst: 0, or an error (MV_EINVAL damaged / short, MV_EIO) */
int32_t inf_read(struct inf *z, uint8_t *dst, uint32_t n);
#endif
