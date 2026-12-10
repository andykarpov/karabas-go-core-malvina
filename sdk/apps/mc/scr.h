/* Malvina Commander (О9.3): the screen as cells, no calls of the OS (tests/o9mc/schost.c runs it on the host).
 * The program draws into the cells; sc_flush sends to the terminal only the cells changed since the last flush
 * (as VT100 / ANSI: CUP, SGR of the 16 colours, UTF-8), then the cursor. Nothing blinks: the terminal's screen
 * goes from one state to the next cell by cell. */
#ifndef SCR_H
#define SCR_H
#include <stdint.h>

#define SC_MAXC 100                     /* as the terminal's VT_MAXC, VT_MAXR */
#define SC_MAXR 40
#define SC_DEF 16                       /* fg / bg: the terminal's own colour */
#define SC_BOLD 1

struct sc_cell {
	uint16_t ch;                    /* Unicode (BMP), 0x20 blank */
	uint8_t fg, bg, attr, pad;
};

struct scr {
	int cols, rows;
	struct sc_cell cell[SC_MAXR][SC_MAXC], was[SC_MAXR][SC_MAXC];
	int valid;                      /* was = what the terminal shows; 0: all sent at the next flush */
	int cx, cy, cur_on;             /* the cursor wanted */
	int tx, ty, tcur;               /* the terminal's cursor (-1: not known), shown */
	struct sc_cell pen;             /* the terminal's SGR now (fg 255: not known) */
	void (*out)(void *ctx, const char *s, int n);
	void *ctx;
	char buf[512];
	int n;
	uint32_t sent;                  /* bytes sent by flushes, all (the cost) */
};

void sc_init(struct scr *s, int cols, int rows, void (*out)(void *, const char *, int), void *ctx);
void sc_resize(struct scr *s, int cols, int rows);      /* all sent again at the next flush */
void sc_invalidate(struct scr *s);      /* the terminal's screen not as was (a program ran on it): all again */
void sc_clear(struct scr *s, int fg, int bg);
void sc_fill(struct scr *s, int x, int y, int w, int h, uint16_t ch, int fg, int bg);
int sc_put(struct scr *s, int x, int y, const char *utf8, int max, int fg, int bg, int attr);   /* columns written */
int sc_width(const char *utf8);         /* its characters (one cell each) */
void sc_cursor(struct scr *s, int x, int y, int on);
void sc_flush(struct scr *s);
#endif
