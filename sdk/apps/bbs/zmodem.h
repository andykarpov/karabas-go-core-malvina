/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О52: ZMODEM, no calls of the OS (built on the PC too: tests/o49bbs/zmhost.c): files received and one sent, by Chuck Forsberg's
 * "The ZMODEM Inter Application File Transfer Protocol" (Oct-14-88). Bytes in (zm_feed), bytes out (io.send: without telnet, that is
 * the caller's), the time (zm_tick); the files are the caller's. A command from the other side (ZCOMMAND) is never run. */
#ifndef ZMODEM_H
#define ZMODEM_H
#include <stdint.h>

#define ZM_MAX 8192                     /* a data subpacket: 1024 by the paper, 8192 by newer programs */
#define ZM_NAME 64
enum { ZM_PEEK, ZM_RECV, ZM_SEND };     /* PEEK: a header "I wait for a file" (ZRINIT) read, nothing answered */
enum {                                  /* how it ended */
	ZM_RUN, ZM_OK,
	ZM_NOT,                         /* it was not ZMODEM after all */
	ZM_CANCEL,                      /* zm_cancel */
	ZM_PEER,                        /* the other side gave up */
	ZM_SILENT, ZM_ERRORS,
	ZM_DISK,                        /* open, write, close or read said no */
	ZM_SKIPPED,                     /* sent: the other side does not want it */
};

struct zm_io {
	void (*send)(void *ctx, const uint8_t *b, uint32_t n);
	int (*open)(void *ctx, const char *name, uint32_t size);        /* a file comes, its name as sent, its size (0: not told): 0, 1 not wanted, -1 */
	int (*write)(void *ctx, const uint8_t *b, uint32_t n);          /* 0, -1 */
	int (*close)(void *ctx, int whole);                             /* 0, -1; whole 0: broken off */
	int32_t (*read)(void *ctx, uint32_t at, uint8_t *b, uint32_t n);        /* of the file sent: its bytes, 0 the end, -1 */
	void *ctx;
};
struct zm {
	struct zm_io io;
	int kind, why;                  /* ZM_RUN .. */
	int on;                         /* it still takes the bytes */
	uint32_t pos, size;             /* of the file now; size 0: not told */
	int files;                      /* whole ones */
	/* inside */
	int lex, ret, esc, cans, n, need, endc, wide, tail;
	int st, tries, errs, file, resync, seen;
	uint32_t now, t, t0;
	uint32_t caps, blen, acked, crcat, crcend, crcv;
	uint8_t hdr[10], fcs[4], last, attn[33];
	uint32_t lastv, mtime;
	char name[ZM_NAME * 2];
	uint8_t buf[ZM_MAX + 1], out[2 * 1024 + 64];
	uint32_t nout;
};

void zm_start(struct zm *z, const struct zm_io *io, int kind, uint32_t now_ms);        /* PEEK, RECV: the first bytes are fed next */
void zm_send(struct zm *z, const struct zm_io *io, const char *name, uint32_t size, uint32_t mtime, uint32_t now_ms);
uint32_t zm_feed(struct zm *z, const uint8_t *s, uint32_t n);   /* the bytes taken; fewer than n: it ended there, the rest is text */
void zm_tick(struct zm *z, uint32_t now_ms);                    /* often: what waits too long */
int zm_pump(struct zm *z);                                      /* what went out has left: some more of the file; 1: something was sent */
void zm_cancel(struct zm *z);
void zm_gone(struct zm *z);                                     /* no connection any more */
void zm_name(char *out, uint32_t size, const char *in);         /* a name from the other side -> one of FAT, no folders in it */
#endif
