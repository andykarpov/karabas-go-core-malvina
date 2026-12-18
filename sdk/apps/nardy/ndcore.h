/* Malvina OS (О21.8): the rules of long backgammon («Длинные нарды»; docs/PLAN.md О21.8 has them in words), no OS calls
 * (tests/o21nardy on the PC). Each side numbers the points its own way: 24 the head, then down to 1..6 home, 0 off; a
 * side's point p is the other's nd_other(p). A turn: nd_roll, then nd_step for each die (only steps that belong to a
 * turn using as many dice as can be used), nd_undo back, nd_ready, nd_end. */
#ifndef NDCORE_H
#define NDCORE_H
#include <stdint.h>

#define ND_TEXT 40                      /* a turn's text: "24:6 18:6 12:6 6:6", "pass" */

struct nd_pos {
	int8_t n[2][25];                    /* 0 white 1 black; by the side's own numbers */
	uint32_t occ[2];                    /* bit p - 1: a piece on p */
};
struct nd_turn { uint8_t n, from[4], die[4]; };  /* the steps of a turn */
struct nd_game {
	struct nd_pos p;
	int8_t side, rolled;                /* whose turn; the dice thrown */
	int8_t dice[2];
	int8_t nleft, left[4];              /* the dice not used yet */
	int8_t head;                        /* pieces that may still leave the head this turn */
	int8_t need;                        /* steps that must still be made */
	int32_t turns;                      /* turns ended */
	struct nd_turn t;                   /* the steps made */
	struct nd_pos was[4];               /* before each (nd_undo) */
	int8_t washead[4], wasleft[4][4];
};

#define nd_other(p) (((p) + 11) % 24 + 1)

void nd_start(struct nd_game *g);
int nd_fen(struct nd_game *g, const char *t);   /* "w/24*10,20*2/24*15": the side to move, white, black; those not named are off; 0: wrong */
void nd_roll(struct nd_game *g, int a, int b);
int nd_can(const struct nd_game *g, int from, int die);   /* a step of this turn: the point it ends on, -1 not one */
int nd_step(struct nd_game *g, int from, int die);        /* made: 1 */
int nd_undo(struct nd_game *g);
int nd_ready(const struct nd_game *g);  /* nothing more can be played: nd_end may follow */
void nd_end(struct nd_game *g);
int nd_over(const struct nd_game *g, int *win);   /* the winner's points: 1, 2 a mars; 0 not over */
int nd_pips(const struct nd_pos *p, int c);
void nd_text(const struct nd_turn *t, char *s);
int nd_parse(struct nd_game *g, const char *s);   /* a whole turn by its text, made (not ended): 1; not a legal whole turn: 0, as it was */
/* for the computer: a step on a bare position, the head's allowance kept by the caller */
int nd_legal(const struct nd_pos *p, int c, int from, int die, int head);
void nd_move(struct nd_pos *p, int c, int from, int die);

/* ---------------------------------------------------------------- the computer (ndai.c) */
struct nd_ask {
	uint32_t budget;                    /* positions looked at for the replies (0: none looked for) */
	int noise;                          /* added by chance to each turn's value, in 1 / 1024 */
	uint32_t seed;
	const volatile int *stop;
	void *mem;                          /* ND_MEM bytes */
};
struct nd_answer { struct nd_turn t; int32_t score; uint32_t looked; int ways; };
#define ND_WAYS 1500                    /* different ends of a turn kept */
#define ND_ITEM 52
#define ND_MEM (3 * ND_WAYS * ND_ITEM + 4096 * 2)
/* easy, normal, strong */
#define ND_LEVELS { { 0, 150 }, { 0, 0 }, { 9000, 0 } }
int nd_think(const struct nd_game *g, const struct nd_ask *q, struct nd_answer *r);   /* the dice thrown, no step made; 0: stopped */
int32_t nd_eval(const struct nd_pos *p, int c);   /* c's chances, the other to throw: 1024 = 1 before the curve */
#endif
