/* Malvina OS: Notepad's view of the text (Б1.2): the lines of edcore.h cut into rows of the window's width (word wrap,
 * monospaced: columns), the moves by rows, the view's top, a click's place; the search's count and replace. No calls of
 * the OS (built on the PC too: tests/b1note/notehost.c).
 * A row: bytes [s, nc_next(s)) of a line; columns from the row's start (a tab to the next multiple of 8). Wrap off:
 * cols NC_NOWRAP, a line one row, `left` its first column shown. The cursor at a row's end that is the next row's start
 * is shown at the next row's start. */
#ifndef NOTECORE_H
#define NOTECORE_H
#include <stdint.h>
#include "edcore.h"

#define NC_NOWRAP 0x3FFFFFFF
struct nview {
	int32_t cols;                   /* a row's columns (NC_NOWRAP: no wrap) */
	int32_t tl, tr;                 /* the top: line, its row */
	int32_t left;                   /* no wrap: the first column shown */
	int32_t want;                   /* the column Up / Down keep, -1: the cursor's */
};

int32_t nc_next(const struct ed *e, int32_t y, int32_t s, int32_t cols);   /* the next row's start (the line's length: none) */
int32_t nc_rows(const struct ed *e, int32_t y, int32_t cols);              /* rows of line y, 1 at least */
int32_t nc_row(const struct ed *e, int32_t y, int32_t x, int32_t cols, int32_t *start);   /* the row of byte x, its start */
int32_t nc_start(const struct ed *e, int32_t y, int32_t r, int32_t cols);  /* row r's start (past the last: the last's) */
int32_t nc_col(const struct ed *e, int32_t y, int32_t s, int32_t x);       /* the column of x in the row starting at s */
int32_t nc_x_at(const struct ed *e, int32_t y, int32_t r, int32_t col, int32_t cols);   /* the byte at a row's column (a row
                                                                                * not the last: before its end) */
/* keys.h's keys by rows: Up / Down / PgUp / PgDn / Home / End (Shift: selecting); 1 taken, 0 edcore's (the rest) */
int nc_key(struct ed *e, struct nview *v, uint32_t k, int32_t h);
void nc_show(const struct ed *e, struct nview *v, int32_t h, int32_t vcols);   /* the top moved: the cursor in h rows, vcols columns */
void nc_scroll(const struct ed *e, struct nview *v, int32_t d);   /* the top by d rows (the wheel) */
void nc_hit(const struct ed *e, const struct nview *v, int32_t row, int32_t col, int32_t *y, int32_t *x);   /* a view's row, column */

int32_t nc_next_match(const struct ed *e, int32_t y, int32_t x, const char *w, int fold, int32_t *end);   /* the first match
                                                                * of w on line y from x: its start, *end; -1 none */
int32_t nc_count(const struct ed *e, const char *w, int fold, int32_t *at);   /* matches of w; *at: the selection's (1..), 0 */
int nc_replace(struct ed *e, const char *w, const char *r, int fold);   /* the selection is w: replaced (one step); then the next
                                                                        * found: 1 found, 0 none, -1 no memory */
int32_t nc_replace_all(struct ed *e, const char *w, const char *r, int fold);   /* all, one undo step: their count, -1 no memory */
#endif
