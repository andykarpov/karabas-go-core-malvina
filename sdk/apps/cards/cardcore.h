/* Б1.8 «Косынка»: the game, plain C (cards.c the window; tests/b1cards on the PC too).
 * A card: suit * 13 + rank; suits 0 ♠ 1 ♥ 2 ♦ 3 ♣ (1, 2 red), ranks 0 ace .. 12 king. The piles: 0 the stock (face
 * down), 1 the waste (face up), 2..5 the homes (♠ ♥ ♦ ♣, from the ace up), 6..12 the seven columns (down: face-down
 * cards at the bottom, the rest face up). Undo: without a limit (the history grows). */
#ifndef CARDCORE_H
#define CARDCORE_H
#include <stdint.h>

#define CC_STOCK 0
#define CC_WASTE 1
#define CC_HOME  2                      /* 2..5 */
#define CC_COL   6                      /* 6..12 */
#define CC_PILES 13
#define CC_SUIT(c) ((c) / 13)
#define CC_RANK(c) ((c) % 13)
#define CC_RED(c) (CC_SUIT(c) == 1 || CC_SUIT(c) == 2)

enum { CC_READY, CC_PLAY, CC_WON };
enum { CC_M_MOVE, CC_M_DEAL, CC_M_RECYCLE };

struct cc_pile { uint8_t n, down, c[52]; };
struct cc_move { uint8_t kind, from, to, n, turned, fan; };   /* undone from the end */
struct cards {
	struct cc_pile p[CC_PILES];
	uint8_t draw;                   /* 1 or 3 */
	uint8_t fan;                    /* the waste's top cards shown fanned (1..3) */
	uint8_t state;
	uint32_t seed;
	int32_t moves;                  /* the moves made (an undo takes one back) */
	struct cc_move *hist;
	int32_t nh, cap;
};

void cc_new(struct cards *g, int draw, uint32_t seed);   /* shuffled, dealt: 1..7 cards a column, the tops up */
void cc_new_order(struct cards *g, int draw, const uint8_t order[52]);   /* the deck as given (the tests) */
void cc_free(struct cards *g);                          /* the history */
int cc_up(const struct cards *g, int pile);             /* face-up cards */
int cc_top(const struct cards *g, int pile);            /* the top card, -1: empty */
int cc_can(const struct cards *g, int from, int n, int to);   /* n cards from the top of from onto to: 1 */
int cc_move(struct cards *g, int from, int n, int to);  /* made (the column's new top turned): 1 */
int cc_deal(struct cards *g);                           /* the stock clicked: dealt or the waste back: 1 */
int cc_undo(struct cards *g);                           /* the last move taken back: 1 */
int cc_home_of(const struct cards *g, int from);        /* the home the top of from goes to, -1: none */
int cc_auto_ready(const struct cards *g);               /* nothing hidden, the stock and the waste empty */
int cc_auto_step(struct cards *g);                      /* the lowest card that can go home went: 1 */
int cc_won(const struct cards *g);

/* a column's spacing: face-down cards dn px apart, face-up up px (8 / 24), less while it is taller than h */
void cc_spacing(const struct cards *g, int col, int card_h, int h, int *dn, int *up);

/* the records: the best time (s) and its day (YYYYMMDD) per draw (0: one, 1: three); "cards.best1 = 271 20261211" */
struct cc_best { int32_t secs[2], day[2]; };
void cc_best_clear(struct cc_best *b);
int cc_best_line(struct cc_best *b, const char *ln);    /* taken: 1 */
int cc_best_put(struct cc_best *b, int draw, int32_t secs, int32_t day);   /* better or the first: 1 */
#endif
