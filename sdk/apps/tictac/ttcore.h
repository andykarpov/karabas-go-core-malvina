/* Malvina OS (О21.9): noughts and crosses (крестики-нолики) — the rules, no OS: ttcore.c; the computer: ttai.c. Built on
 * the PC too (tests/o21tictac). Crosses begin. Three kinds: plain 3 x 3, three in a row win, a full field is a draw;
 * vanishing: a side has three marks at most, its fourth takes its oldest away, a hundred moves are a draw; nine fields:
 * the square of a move names the field of the answer (one closed: any open field), three in a row close a field for a
 * side, three fields in a row win, no move left is a draw.
 * A move: field * 9 + square, both from the left top (the field 0 but in the nine). */
#ifndef TTCORE_H
#define TTCORE_H
#include <stdint.h>

enum { TT_PLAIN, TT_VANISH, TT_NINE };
#define TT_CELLS 81
#define TT_LONG_AT 100                  /* vanishing: so many moves of both are a draw */
#define TT_TEXT 4                       /* bytes of a move's text */

struct tt_game {
	uint8_t b[TT_CELLS];                /* 0 empty, 1 a cross, 2 a nought */
	uint8_t won[9];                     /* nine: the field's side + 1, 3 full and nobody's */
	uint8_t rules, side, pad;           /* side: to move, 0 crosses */
	int32_t ply, base;                  /* base: the moves of a position set up, not taken back */
	uint8_t log[TT_LONG_AT + 4];
};
enum { TT_PLAY, TT_THREE, TT_FULL, TT_LONG };

void tt_start(struct tt_game *g, int rules);
int tt_fen(struct tt_game *g, int rules, const char *fen);      /* "b2,a3,c1": made already; 1 good (not over) */
int tt_field(const struct tt_game *g);                          /* nine: the field to play in, -1 any open one */
int tt_open(const struct tt_game *g, int f);                    /* nine: the side to move may play in the field */
int tt_legal(const struct tt_game *g, int m);
void tt_make(struct tt_game *g, int m);
void tt_unmake(struct tt_game *g);
int tt_fade(const struct tt_game *g);                           /* vanishing: the mark the next move takes away, -1 */
int tt_state(const struct tt_game *g, int *win);                /* win: the side, -1 a draw */
int tt_line(const struct tt_game *g, uint8_t out[9]);           /* the winning squares (nine: fields), how many */
void tt_text(int rules, int m, char *out);                      /* "b2" */
int tt_parse(const struct tt_game *g, const char *s);           /* a legal move, -1 */

/* the computer: easy, normal, strong: the depth by the kinds (0: the nodes decide), the noise by the kinds, nodes */
#define TT_LEVELS { { { 1, 1, 1 }, { 9, 9, 60 }, 400 }, { { 2, 3, 3 }, { 9, 9, 12 }, 3000 }, { { 0, 0, 0 }, { 3, 3, 2 }, 25000 } }
struct tt_level { uint8_t depth[3], noise[3]; uint32_t nodes; };
struct tt_tt { uint32_t lo, hi; int16_t score; uint8_t move, depth, kind, pad[3]; };
struct tt_ask { uint32_t nodes; int depth, noise; struct tt_tt *tt; int bits; uint32_t rng; const volatile int *stop; };
struct tt_answer { int m, score, depth; uint32_t nodes; };
int tt_think(const struct tt_game *g, const struct tt_ask *q, struct tt_answer *r);    /* 0: no move, or stopped; one at a time */
#endif
