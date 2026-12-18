/* Malvina OS (О21.4): chess — what chesscore.c and chessai.c share. */
#ifndef CHESSINT_H
#define CHESSINT_H
#include "chesscore.h"

enum { A_N = 1, A_B = 2, A_R = 4, A_K = 8, A_WP = 16, A_BP = 32 };
struct ch_cell { uint32_t lo, hi; int16_t mg, eg; uint32_t pad; };   /* 16 bytes: the index is a shift */
extern struct ch_cell ch_t[15 * 128];   /* [piece << 7 | square]: the key's part, the value (black's negative) */
extern uint8_t ch_att[240];             /* [119 + to - from]: which pieces reach it */
extern int8_t ch_step[240];
extern const int16_t ch_val[7];
int ch_gen(const struct ch_game *g, struct ch_move *out, int caps);
int ch_ok(const struct ch_game *g, struct ch_move m, int was);
void ch_null(struct ch_game *g);
void ch_unnull(struct ch_game *g);
int ch_same(const struct ch_game *g);
int ch_dead(const struct ch_game *g);
#endif
