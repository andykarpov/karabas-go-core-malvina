/* Malvina OS (О21.4): chess — the rules and the computer, no OS calls (built on the PC too: tests/o21chess).
 * The board is 0x88: a square is rank * 16 + file, a1 = 0, h8 = 0x77. A piece: CH_P..CH_K, black ones + 8.
 * A game is its list of moves (coordinate text, "e7e8q"); the same stack serves the search, so one struct ch_game
 * is used by one task at a time (the window gives the engine's task a copy). No 64-bit numbers, no division in the
 * search: a 68000 at 25 MHz. */
#ifndef CHESSCORE_H
#define CHESSCORE_H
#include <stdint.h>

#define CH_MAX 1000                     /* half-moves of a game (a draw then) */
#define CH_PLY 40                       /* the search's depth at most, quiescence included */
#define CH_MOVES 220                    /* moves of a position at most (218) */

enum { CH_NONE, CH_P, CH_N, CH_B, CH_R, CH_Q, CH_K };
#define CH_BLACK 8
enum { CH_F_EP = 1, CH_F_CASTLE = 2, CH_F_DOUBLE = 4 };
enum { CH_PLAY, CH_MATE, CH_STALE, CH_REP3, CH_FIFTY, CH_MATERIAL, CH_LONG };   /* ch_state */

struct ch_move { uint8_t from, to, prom, fl; };        /* prom: CH_N..CH_Q or 0 */
struct ch_undo { struct ch_move m; uint32_t lo, hi; uint8_t cap, castle, ep, half; };
struct ch_game {
	uint8_t b[128];                     /* the pieces */
	uint8_t slot[128];                  /* a piece's place in sq[] */
	uint8_t sq[2][16];                  /* the squares of each side's pieces, the king first */
	uint8_t n[2];
	uint8_t side, castle, ep, half;     /* to move (0 white); rights 1 K 2 Q 4 k 8 q; ep: the square passed, 0xFF;
	                                     * half: half-moves without a capture or a pawn's move */
	uint8_t men[2];                     /* knights..queens of each side, weighted 1 1 2 4 (the phase) */
	int16_t mg, eg;                     /* material and places, white's view: middle game, ending */
	uint32_t lo, hi, pk;                /* the position's key, the pawns' key */
	int32_t ply;                        /* half-moves made since the start position */
	int32_t first;                      /* the start position's number of half-moves (a FEN's) */
	struct ch_undo u[CH_MAX + CH_PLY + 2];
};

void ch_init(void);                     /* the tables, once */
void ch_start(struct ch_game *g);
int ch_fen(struct ch_game *g, const char *fen);        /* 0: not a position */
int ch_legal(struct ch_game *g, struct ch_move *out);  /* the legal moves (CH_MOVES of room) */
int ch_attacked(const struct ch_game *g, int sq, int by);
int ch_check(const struct ch_game *g);                 /* the side to move is in check */
void ch_make(struct ch_game *g, struct ch_move m);     /* a legal move */
void ch_unmake(struct ch_game *g);
int ch_state(struct ch_game *g);                       /* CH_PLAY or why the game is over */
uint32_t ch_perft(struct ch_game *g, int depth);

int ch_text(struct ch_move m, char out[6]);            /* "e7e8q" */
int ch_parse(struct ch_game *g, const char *t, struct ch_move *m);   /* a legal move, or 0 */
struct ch_names { const char *pc[7]; const char *cap, *check, *mate; };   /* pc[CH_N]..pc[CH_K] */
int ch_san(struct ch_game *g, struct ch_move m, const struct ch_names *nm, char *out, int size);   /* "Nbd2", "O-O" */

/* the computer. nodes: the budget (the same move on every machine); noise: up to so many centipawns added to each
 * root move (the easy level); tt: 2^bits entries of 12 bytes, or 0; stop: polled, not 0 = give up */
struct ch_tt { uint32_t hi; int16_t score; uint8_t from, to, prom, depth, kind, pad; };
struct ch_ask {
	uint32_t nodes; int depth, noise, book;
	struct ch_tt *tt; int bits;
	uint32_t rng;
	const volatile int *stop;
};
struct ch_answer { struct ch_move m; int score, depth, book; uint32_t nodes; };   /* score: the mover's view */
int ch_think(struct ch_game *g, const struct ch_ask *a, struct ch_answer *r);     /* 0: no move, or stopped */
int ch_eval(struct ch_game *g);                        /* the mover's view (tests) */
#endif
