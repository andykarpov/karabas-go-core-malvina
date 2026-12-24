/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О54: NAPLPS (ANSI X3.110-1983), no calls of the OS (built on the PC too: tests/o54nap/naphost.c): the codes of a service or of
 * a .nap file, the picture they draw: 640 x 480 dots of 16 colours. The unit screen: X 0 .. 1, Y 0 .. 0.78125 are seen. */
#ifndef NAP_H
#define NAP_H
#include <stdint.h>

#define NAP_W 640
#define NAP_H_ 480
#define NAP_POINTS 1024                 /* corners of a polygon; the standard asks for 256 */
#define NAP_POOL 16384                  /* macros, characters and masks of the service's own; the standard asks for 3 KB */
#define NAP_DEEP 8                      /* macros in macros */
#define NAP_BLINKS 16
#define NAP_ONE 0x100000                /* 1.0 */

struct nap_blink { uint8_t from, to, on, off, lit; uint32_t next; };    /* on, off: 1/10 s */
struct nap_def { uint16_t at, n; uint8_t w, h; };       /* in the pool; n 0: none */

struct nap {
	uint8_t *pic;                   /* NAP_W x NAP_H_, a byte a dot (0 .. 15), the caller's */
	uint16_t map[16];               /* the colours, 5 bits each: green, red, blue */
	uint16_t newpal;                /* a bit a colour that looks different now: the caller clears it */
	int16_t cx0[16], cy0[16], cx1[16], cy1[16];     /* where a colour may be: cx1 < cx0: nowhere */
	int dx0, dy0, dx1, dy1;         /* drawn since nap_seen(): dx1 < dx0: nothing */
	uint8_t cursor;                 /* 0: not seen, 1: steady, 2: flashing */
	uint8_t bell;                   /* rung: the caller clears it */
	uint8_t leave;                  /* ESC % @: what follows is not NAPLPS, nap_feed() stopped behind it; the caller clears it */
	uint32_t now;                   /* ms, the caller's clock: nap_tick() */
	/* where it is drawn: the picture, or a character or a mask being defined */
	uint8_t *to;
	int tw, th;
	int kx, ky;                     /* dots of 1.0; ky: five times as many */
	/* the state */
	uint8_t g[4], gl, gr, ss;       /* the sets */
	uint8_t sv, mv, d3;             /* bytes of an operand */
	int32_t pw, ph;                 /* the logical pel */
	uint8_t mode, fg, bg;
	uint16_t used;                  /* colours taken in mode 0 */
	uint8_t rot, path, ics, irs, move, look, rev, under, wrap, scroll, autonl;
	int32_t cw, ch;                 /* a character's field */
	int32_t lw;                     /* proportional: the letter's own width while it is drawn, else 0 */
	uint8_t ltex, high, pat;
	int32_t mw, mh;
	int32_t fx, fy, fw, fh;         /* the active field */
	int32_t x, y, tx, ty;           /* the drawing point, the cursor */
	uint8_t acc;                    /* an accent waits for its letter */
	uint8_t last, lastset;
	uint8_t rep, eol;               /* the last letter so many times more; to the line's end */
	struct nap_blink bl[NAP_BLINKS];
	int nbl;
	/* the parser */
	int op;                         /* -1: none */
	int na, step;                   /* bytes of an operand so far; operands or bytes of the command so far */
	uint8_t arg[24];
	int32_t ox, oy;                 /* an increment's step */
	uint8_t pen, nib;
	uint32_t bits;
	int nbits;
	int np;
	int32_t pt[NAP_POINTS][2];
	uint8_t esc, inter, inter2, pend, pend1, more;
	uint8_t word[40], wset[40];     /* word wrap: the word so far */
	int nw;
	/* definitions */
	uint8_t def, name, dcol;        /* 1 .. 5: DEF MACRO, DEFP, DEFT, DRCS, TEXTURE */
	uint16_t defat;
	struct nap_def macro[96], drcs[96], mask[4];
	uint8_t pool[NAP_POOL];
	uint8_t cell[64 * 64];
	uint8_t tile[2048], tpat;       /* the mask in use in dots: which, 0: none */
	int16_t tilew, tileh;
	int npool;
	struct { uint16_t at, end; uint8_t name; } play[NAP_DEEP];
	int deep;
	uint32_t steps;                 /* bytes from macros since the last byte of the line */
	uint8_t waiting;
	uint32_t until;
	uint32_t work, work0;           /* of this nap_feed(); before the command that is drawn */
};

void nap_init(struct nap *n, uint8_t *pic);     /* the picture: black */
/* takes bytes until a pause or enough work for one go; how many were taken. Call it with 0 bytes too while nap_busy() */
uint32_t nap_feed(struct nap *n, const uint8_t *b, uint32_t len);
int nap_busy(const struct nap *n);              /* a pause or a macro is not at its end */
void nap_end(struct nap *n);                    /* a file ended: what is begun is drawn */
void nap_skip(struct nap *n);                   /* the pause ends now */
int nap_tick(struct nap *n, uint32_t ms);       /* the clock: blinking (in newpal) */
void nap_seen(struct nap *n);
void nap_touch(struct nap *n, int x0, int y0, int x1, int y1);
uint32_t nap_rgb(const struct nap *n, int c);   /* a colour as it looks now: 0xRRGGBB */
int nap_cursor(const struct nap *n, int *x, int *y, int *w, int *h);    /* 0: not seen */
#endif
