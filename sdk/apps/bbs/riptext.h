/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О53: the text window of a RIPscrip screen, no calls of the OS (tests/o53rip/riphost.c): what is no command is written into the
 * picture, letters of five sizes, ANSI. It is kept as characters until ript_flush(): many lines are one move of the picture. */
#ifndef RIPTEXT_H
#define RIPTEXT_H
#include "rip.h"

#define RIPT_W 91
#define RIPT_H 43
struct ript {
	struct rip *r;
	int cp;                         /* BB_CP437 .. */
	int on, font, wrap, x0, y0, x1, y1;     /* the window: font 0 .. 4, its corners in characters */
	int x, y, cursor;               /* in the window; x may be behind the last one: the next character goes on below */
	int st, sb, sx, sy;             /* the lines that scroll; the place kept */
	uint8_t fg, bg, bold, blink, inv;
	int up;                         /* lines the picture has to move */
	uint8_t row[RIPT_H];            /* the window's line -> the one of cell */
	uint32_t cell[RIPT_H][RIPT_W];  /* 0: as the picture is */
	int fresh;                      /* there is something in cell */
	int state, np, len, par[16];
	uint8_t priv, inter;
	uint32_t u;
	int need;
	void (*send)(void *ctx, const uint8_t *b, uint32_t n);  /* its answers to the BBS */
	void *ctx;
};
void ript_init(struct ript *t, struct rip *r, int cp);  /* send, ctx: set after it */
void ript_feed(struct ript *t, const uint8_t *b, uint32_t n);
int ript_command(struct ript *t, const char *s, int n); /* one of rip's other(): w e g H > and *; 0: not for the text */
void ript_window(struct ript *t, int on, int font, int wrap, int x0, int y0, int x1, int y1);
void ript_off(struct ript *t);                          /* no window */
void ript_flush(struct ript *t);                        /* into the picture: before a command draws, before it is shown */
int ript_cursor(const struct ript *t, int *x, int *y, int *w, int *h);  /* its place in the picture; 0: not seen */
#endif
