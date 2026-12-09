/* Malvina OS terminal (О5.3): the VT100 / ANSI screen model, no calls of the OS (tests/o5term/vthost.c runs it
 * on the host). Cells of a fixed line width VT_MAXC in one ring of lines: the history (up to VT_HIST lines)
 * above the screen (and, after it, the main screen's rows while the alternate one is on). The painter (apps/term/term.c) reads lines and the dirty marks, then clears them. */
#ifndef VT_H
#define VT_H
#include <stdint.h>

#define VT_MAXC 100                     /* columns stored per line (800 px / 8 = 100) */
#define VT_MAXR 40                      /* rows of the screen at most (600 px / 16 = 37) */
#define VT_HIST 500                     /* lines of history */
#define VT_LINES (VT_HIST + VT_MAXR)
#define VT_DEF 16                       /* fg / bg: the theme's own colour, not one of the 16 */

#define VT_BOLD  1
#define VT_INV   2
#define VT_UNDER 4

struct vt_cell {
	uint16_t ch;                    /* Unicode (BMP); 0x20 blank */
	uint8_t fg, bg;                 /* 0-15 the palette, VT_DEF */
	uint8_t attr;                   /* VT_* */
	uint8_t pad;
};

struct vt {
	int cols, rows;
	struct vt_cell *ring;           /* VT_LINES x VT_MAXC (the caller's memory, vt_size() bytes) */
	int top;                        /* the ring's line of screen row 0 */
	int hist;                       /* lines of history above it */
	uint32_t total;                 /* lines ever gone into the history (a line's number: total + row) */
	int cx, cy, wrap;               /* the cursor; wrap: the next character goes to the next line first */
	struct vt_cell pen;             /* fg, bg, attr of what is written */
	int st, sb;                     /* the scroll region, rows st..sb */
	int sx, sy;                     /* ESC 7 / CSI s */
	struct vt_cell spen;
	int cursor_on, autowrap;
	int alt;                        /* О9.1: the alternate screen on (? 1049 / 1047 / 47): the main one's rows kept in
	                                 * the memory's tail (VT_MAXR lines), its cursor and pen; no history while on */
	int alt_rows, acx, acy;
	struct vt_cell apen;
	/* the parser */
	int state, np, priv;
	int32_t par[16];
	uint32_t u, need;               /* UTF-8: the code point so far, bytes still to come */
	char osc[80];
	int nosc;
	/* for the painter */
	uint8_t dirty[VT_MAXR];
	int scrolled;                   /* whole-screen scrolls since the last paint (the painter copies) */
	/* the terminal's answers (DSR, DA) and the title (OSC 0 / 2) */
	void (*reply)(void *ctx, const char *s, int n);
	void (*title)(void *ctx, const char *s);
	void *ctx;
};

uint32_t vt_size(void);
void vt_init(struct vt *v, void *mem, int cols, int rows);
void vt_write(struct vt *v, const uint8_t *s, uint32_t n);
void vt_resize(struct vt *v, int cols, int rows);
/* screen row r (0..rows-1) seen `back` lines up in the history (0: the screen itself) */
const struct vt_cell *vt_line(const struct vt *v, int r, int back);
#endif
