/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О63: one file by XMODEM (blocks of 128 and 1024 received, 128 sent; the check by CRC or by a sum) or by Punter C1 (the Commodore's:
 * "The Punter C1 Protocol", pagetable.com/?p=1663), no calls of the OS (built on the PC too: tests/o49bbs/xfhost.c). Neither tells the
 * file's name or its size. The files, the line and the endings are zmodem.h's. */
#ifndef XFER_H
#define XFER_H
#include "zmodem.h"

enum { XF_XMODEM, XF_PUNTER };
struct xf {
	struct zm_io io;
	int proto, kind, why, on;       /* ZM_RECV, ZM_SEND; ZM_RUN ..; it still takes the bytes */
	uint32_t pos, size;             /* size 0: not told */
	/* inside */
	int st, n, need, tries, cans, crc, opened, phase, seq, last, next, quiet;
	uint8_t blk, type;
	uint32_t now, t, t0, at;
	uint8_t w[3];
	uint8_t buf[1024 + 8];
};
void xf_recv(struct xf *x, const struct zm_io *io, int proto, const char *name, uint32_t now_ms);        /* open() with the first block */
void xf_send(struct xf *x, const struct zm_io *io, int proto, uint32_t size, int type, uint32_t now_ms);  /* type: Punter's, 0 PRG, 1 SEQ */
uint32_t xf_feed(struct xf *x, const uint8_t *s, uint32_t n);   /* the bytes taken; fewer than n: it ended there, the rest is text */
void xf_tick(struct xf *x, uint32_t now_ms);
void xf_cancel(struct xf *x);
void xf_gone(struct xf *x);                                     /* no connection any more */
#endif
