/* Malvina OS (О21.6): corners (уголки) — the rules, no OS: cncore.c; the computer: cnai.c. Built on the PC too
 * (tests/o21corners). 8 x 8; white in the corner of a1, black of h8, white begins. A move: a step to the next cell, or
 * jumps over any pieces (own or not) each onto the empty cell behind, as many as wanted; nothing is taken. Who fills
 * the other's corner first wins; white first: black has one move more, it fills too: a draw. A piece still in its own
 * corner after its side's move 40 loses; after 80 moves each the more pieces in the other's corner win.
 * Nothing static changes after the first cn_start: each task plays its own struct. */
#ifndef CNCORE_H
#define CNCORE_H
#include <stdint.h>

enum { CN_9, CN_12, CN_SLANT };         /* 3 x 3; 4 wide, 3 high; 3 x 3 and the moves on the slant too */
#define CN_HOME 40                      /* after this move no piece in the own corner */
#define CN_LAST 80                      /* moves of a game, each side */
#define CN_MAX (2 * CN_LAST + 2)
#define CN_MOVES 400                    /* moves of a position */
#define CN_TEXT 8                       /* bytes of a move's text */
#define CN_CELLS 100                    /* the board in a frame, 10 a row, row 8 first */

enum { CN_W = 1, CN_B = 5 };            /* a cell: 0 empty, 8 the frame; >> 2 the colour (0 white) */
struct cn_move { uint8_t from, to; };
struct cn_undo { uint8_t from, to, in[2], home[2]; uint32_t lo, hi; int16_t val, pad; };
struct cn_game {
	uint8_t b[CN_CELLS], at[CN_CELLS];  /* at: a piece's number in its side's list */
	uint8_t man[2][12], men[2];
	uint8_t in[2], home[2];             /* pieces in the other's corner, in the own */
	uint8_t rules, side, stamp, pad;
	uint8_t seen[CN_CELLS];
	int16_t val, pad2;                  /* the pieces' places, white's view */
	uint32_t lo, hi;                    /* the position's key */
	int32_t ply, base;                  /* base: plies before the start (a position set up) */
	struct cn_undo u[CN_MAX];
};
/* cn_state: still played; a corner filled; both; a piece stayed at home; 80 moves: more in the corner, as many; no move */
enum { CN_PLAY, CN_CORNER, CN_BOTH, CN_STAY, CN_COUNT, CN_EQUAL, CN_BLOCKED };

void cn_start(struct cn_game *g, int rules);
int cn_fen(struct cn_game *g, int rules, const char *fen);      /* "Wa1,b2:Bh8,g7:30": 30 moves each made, white to move; 1 good */
int cn_legal(struct cn_game *g, struct cn_move *out);
void cn_make(struct cn_game *g, struct cn_move m);
void cn_unmake(struct cn_game *g);
int cn_state(struct cn_game *g, int *win);                      /* win: the colour, -1 a draw */
int cn_zone(int rules, int cell);                               /* 1 in white's corner, 2 in black's, 0 */
int cn_cell(int f, int r);                                      /* column from the left, row from the top (white below) */
void cn_text(struct cn_move m, char *out);                      /* "a3-a5" */
int cn_parse(struct cn_game *g, const char *s, struct cn_move *m);      /* 1: a legal move and no other */

/* the computer */
struct cn_tt { uint32_t hi; int16_t score; uint8_t from, to, depth, kind, old, pad; };
struct cn_ask { uint32_t nodes; int depth, noise; struct cn_tt *tt; int bits; uint32_t rng; const volatile int *stop; };
struct cn_answer { struct cn_move m; int score, depth; uint32_t nodes; };
int cn_think(struct cn_game *g, const struct cn_ask *q, struct cn_answer *r);   /* 0: no move, or stopped; one at a time */
int cn_eval(const struct cn_game *g);                           /* the side to move's view, a step about 20 */
#endif
