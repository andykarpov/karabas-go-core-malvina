/* Malvina OS (О21.5): checkers — the rules, no OS: ckcore.c; the computer: ckai.c. Built on the PC too (tests/o21checkers).
 * Three kinds of rules. Russian: 8 x 8, men take backwards too, kings fly, a man that reaches the last row while taking
 * goes on as a king, any take may be chosen. International: 10 x 10, the same but the most pieces must be taken and a man
 * is crowned only where its move ends. English: 8 x 8, black begins, men take forwards only, kings go one square, the
 * last row ends a take. Everywhere: taking is a must, to the end; the taken pieces leave after the move and no one is
 * jumped twice. The tables are of one kind of rules at a time (ck_start / ck_fen set them), and
 * the functions share statics: one task at a time (the window asks nothing while the computer thinks). */
#ifndef CKCORE_H
#define CKCORE_H
#include <stdint.h>

enum { CK_RU, CK_INT, CK_EN };
#define CK_MAX 600                      /* plies of a game */
#define CK_MOVES 200                    /* moves of a position */
#define CK_CAP 20                       /* pieces taken by one move */
#define CK_TEXT 80                      /* bytes of a move's text */
#define CK_CELLS 144                    /* the board in a frame: 12 a row, a dark square's neighbours at +-11, +-13 */

enum { CK_WM = 1, CK_WK, CK_BM = 5, CK_BK };            /* a cell: 0 empty; >> 2 the colour (0 white) */
struct ck_move { uint8_t from, to, n, king; uint8_t cap[CK_CAP], via[CK_CAP]; };   /* cells; n taken; king: crowned; via: where each jump ends */
struct ck_undo { uint8_t from, to, pc, n; uint8_t cap[CK_CAP]; uint32_t kings, lo, hi; uint8_t half, few, cls, pad; int16_t val, pad2; };
struct ck_game {
	uint8_t b[CK_CELLS];
	uint8_t rules, n, side, cls;        /* n: 8 or 10; side: to move, 0 white; cls: a lone king against few (international) */
	uint8_t half, few;                  /* plies: kings only and no take; of the same cls */
	uint8_t men[2], kings[2];
	uint8_t begins, pad;                /* the side of ply 0 */
	int16_t val, pad2;                  /* the pieces' worth and places, white's view */
	uint32_t lo, hi;                    /* the position's key */
	int32_t ply;
	struct ck_undo u[CK_MAX];
};
enum { CK_PLAY, CK_TAKEN, CK_BLOCKED, CK_REP3, CK_KINGS, CK_FEW, CK_LONG };     /* ck_state: 1, 2: the side to move lost; then draws */

void ck_start(struct ck_game *g, int rules);
int ck_fen(struct ck_game *g, int rules, const char *fen);      /* "W:WK31,32,35-40:B1-10", "B:Wc3,Kd2:Ba7": 1 good */
int ck_legal(struct ck_game *g, struct ck_move *out, int all);  /* all: every path of a take, else one of the same end and taken */
int ck_takes(const struct ck_game *g, int side);                /* it can take */
void ck_make(struct ck_game *g, const struct ck_move *m);
void ck_unmake(struct ck_game *g);
int ck_state(struct ck_game *g);
int ck_same_move(const struct ck_move *a, const struct ck_move *b);     /* the same board after them */
void ck_name(const struct ck_game *g, int cell, char out[4]);   /* "c3", "32" */
int ck_cell(const struct ck_game *g, int f, int r);             /* column from the left, row from the top (white below) */
/* a move of this position: "c3-d4", "c3:e5:g7", "32-28", "28x19"; full: every jump, else only from and to if that tells it */
int ck_text(struct ck_game *g, const struct ck_move *m, int full, char *out, int size);
int ck_parse(struct ck_game *g, const char *s, struct ck_move *m);      /* 1: a legal move and no other */

/* the computer */
struct ck_tt { uint32_t hi; int16_t score; uint8_t from, to, n, depth, kind, old; };
struct ck_ask { uint32_t nodes; int depth, noise; struct ck_tt *tt; int bits; uint32_t rng; const volatile int *stop; };
struct ck_answer { struct ck_move m; int score, depth; uint32_t nodes; };
int ck_think(struct ck_game *g, const struct ck_ask *q, struct ck_answer *r);   /* 0: no move, or stopped; one at a time */
int ck_eval(const struct ck_game *g);                           /* the side to move's view, a man 100 */
#endif
