/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О46: the PLATO terminal's protocol (ASCII, "TTY" and PLATO modes) without a screen: bytes in, drawing calls and bytes
 * out. After PAD's protocol.c by Steve Peltz (1990, "can be considered public domain", as PLATOTermAmiga has it),
 * written again as one structure with the calls in a table. Built on the PC too (tests/o46plasma).
 * The coordinates are PLATO's: 512 x 512, y up; a character 8 x 16, its place the lower left corner. */
#ifndef PLATOCORE_H
#define PLATOCORE_H
#include <stdint.h>

enum { PL_INVERSE, PL_WRITE, PL_ERASE, PL_REWRITE };            /* the writing mode */

struct plato;
struct plato_ops {
	void (*send)(void *ctx, const uint8_t *b, uint32_t n);
	void (*clear)(void *ctx);
	void (*block)(void *ctx, int x0, int y0, int x1, int y1);       /* corners, inclusive; ink by the mode */
	void (*dot)(void *ctx, int x, int y);
	void (*line)(void *ctx, int x0, int y0, int x1, int y1);
	void (*text)(void *ctx, int x, int y, const uint8_t *ch, int n);        /* memory p->mem; n > 1: a plain row (no bold, rotate, reverse) */
	void (*colour)(void *ctx, int back, uint32_t rgb);
	void (*paint)(void *ctx, int x, int y);
	void (*glyph)(void *ctx, int n, const uint8_t *rows);           /* loaded character n (0..127): 16 rows from the top, bit 7 left */
	void (*beep)(void *ctx);
	void (*mode)(void *ctx);                                        /* p->tty, p->touch changed */
};

struct plato {
	const struct plato_ops *op;
	void *ctx;
	uint8_t tty, touch, bold, rotate, reverse, mode, mem;     /* mem: M0 .. M3 */
	/* the decoder's */
	uint8_t cleared, esc, last, pmode, ptype, cmode, ctype, sub, phase, nload;
	uint16_t lowx, hix, lowy, hiy;
	int x, y, margin;
	uint32_t word, addr, rgb;
	uint16_t load[8];
	uint8_t buf[64];
	int nbuf, bx, by, tx, ty;
};

/* the keys: codes of the PLATO keyboard; + PK_SHIFT the second one (NEXT -> SHIFT-NEXT) */
#define PK_SHIFT  0x20
enum { PK_MULTIPLY = 0x0A, PK_DIVIDE, PK_TAB, PK_ASSIGN, PK_PLUS, PK_MINUS, PK_SUPER, PK_SUB, PK_ANS, PK_ERASE, PK_MICRO, PK_HELP,
       PK_NEXT, PK_EDIT, PK_BACK, PK_DATA, PK_STOP, PK_COPY, PK_SQUARE, PK_LAB, PK_TERM = 0x32, PK_FONT = 0x34, PK_ACCESS = 0x3C };

void plato_init(struct plato *p, const struct plato_ops *op, void *ctx);
uint32_t plato_feed(struct plato *p, const uint8_t *b, uint32_t n);     /* the bytes taken: it stops after one that cleared the screen (p->cleared) */
void plato_key(struct plato *p, int pk);        /* a PK_* key; in the TTY mode NEXT = CR, ERASE = BS, the rest nothing */
void plato_char(struct plato *p, int c);        /* an ASCII character typed (some are ACCESS + a key) */
void plato_touch(struct plato *p, int x, int y);        /* nothing unless the server allowed it */

#endif
