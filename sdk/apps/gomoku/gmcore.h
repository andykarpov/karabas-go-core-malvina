/* Malvina OS (О21.7): gomoku (гомоку) — the rules, no OS: gmcore.c; the computer: gmai.c. Built on the PC too
 * (tests/o21gomoku). 15 x 15, black begins; five own stones in a row win. Three kinds: five or more; five exactly (six
 * are nothing); renju: black wins by five exactly and may not make two open threes, two fours or six (unless the same
 * stone makes five), white has no such limits and wins by six too. A full board, or no point black may take: a draw. */
#ifndef GMCORE_H
#define GMCORE_H
#include <stdint.h>

enum { GM_FREE, GM_EXACT, GM_RENJU };
#define GM_N 15
#define GM_CELLS 288                    /* the board in a frame, 16 a row: a point is under 256, one step past it under 273 */
#define GM_MAX 225
#define GM_TEXT 4                       /* bytes of a move's text */

struct gm_game {
	uint8_t b[GM_CELLS];                /* 0 empty, 1 black, 2 white, 4 the frame */
	uint8_t rules, side, pad[2];        /* side: to move, 0 black */
	int32_t ply, base;                  /* base: stones before the start (a position set up) */
	uint8_t log[GM_MAX + 1];
};
enum { GM_PLAY, GM_FIVE, GM_FULL, GM_NONE };
enum { GM_OK, GM_THREES, GM_FOURS, GM_SIX };    /* gm_ban: why black may not */

void gm_start(struct gm_game *g, int rules);
int gm_fen(struct gm_game *g, int rules, const char *fen);      /* "h8,i9,g7": played already, not taken back; 1 good */
int gm_legal(struct gm_game *g, int q);
void gm_make(struct gm_game *g, int q);
void gm_unmake(struct gm_game *g);
int gm_state(struct gm_game *g, int *win);                      /* win: the colour, -1 a draw */
int gm_line(const struct gm_game *g, uint8_t *out);             /* the last stone's winning row(s): how many points */
int gm_wins(const uint8_t *b, int rules, int q, int c);         /* a stone of colour c at q (there or not yet) makes its five */
int gm_ban(uint8_t *b, int q);                                  /* renju, black at the empty q: GM_OK or why not (b as before after) */
int gm_cell(int f, int r);                                      /* column from the left, row from the top */
void gm_text(int q, char *out);                                 /* "h8" */
int gm_parse(struct gm_game *g, const char *s);                 /* the point of a legal move, -1 */

/* the computer */
#define GM_LEVELS { { 60, 120, 0 }, { 700, 20, 0 }, { 7500, 6, 8 } }     /* easy, normal, strong: nodes, noise, fours */
struct gm_tt { uint32_t hi; int16_t score; uint8_t move, depth, kind, pad[3]; };
struct gm_ask { uint32_t nodes; int depth, noise, fours; struct gm_tt *tt; int bits; uint32_t rng; const volatile int *stop; };
struct gm_answer { int m, score, depth; uint32_t nodes; };      /* fours: looks for a win by fours first, so many deep */
int gm_think(struct gm_game *g, const struct gm_ask *q, struct gm_answer *r);   /* 0: no move, or stopped; one at a time */
int gm_eval(const struct gm_game *g);                           /* the side to move's view */
#endif
