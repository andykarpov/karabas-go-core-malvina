/* Malvina OS (О21.3): «Дурак» — the game itself, no OS calls (built on the PC too: tests/o21durak). Two players,
 * подкидной or переводной, 36 or 52 cards. A game is its log of moves (docs/PLAN.md О21.3): every machine applies the
 * same moves; over the net the opponent's draws are only counts until the end, when the server opens them and the
 * whole log is played again with every card (du_check). A card: the server's number 0..d-1: its suit c / (d/4), its
 * rank c % (d/4) from the lowest (6 or 2) to the ace. */
#ifndef DURCORE_H
#define DURCORE_H
#include <stdint.h>

#define DU_MAX 52
#define DU_HAND 6                       /* cards a hand is filled to */
#define DU_TABLE 6                      /* attacks of one bout at most */

enum { DU_TRANSFER = 1, DU_52 = 2 };    /* the rules' bits: переводной, 52 cards */
enum { DU_DEAL, DU_LOW, DU_PLAY, DU_REFILL, DU_END };       /* the state */
enum { DU_P_ATTACK, DU_P_DEFEND, DU_P_THROW, DU_P_ADD };    /* in DU_PLAY: who does what */
enum { DU_W_UNSEEN, DU_W_HAND0, DU_W_HAND1, DU_W_TABLE, DU_W_OUT, DU_W_TRUMP };   /* where a card is, as known here */
enum { DU_OK, DU_E_SIDE, DU_E_TEXT, DU_E_TURN, DU_E_CARD, DU_E_RULE, DU_E_OVER };
enum { DU_O_NONE, DU_O_DRAW, DU_O_TRUMP, DU_O_LOW, DU_O_ATTACK, DU_O_DEFEND, DU_O_THROW, DU_O_ADD };
enum { DU_V_NONE, DU_V_OK, DU_V_LIE };  /* the end's check of a side */

struct du_game {
	int rules, d, per;                  /* the deck: d cards, per a suit */
	int me;                             /* this machine's side; -1: every card known (here, the end's check) */
	int state, phase, step;             /* step: DU_DEAL draws made (0..3), DU_LOW claims made (0..2) */
	int trump, tsuit, trump_taken;      /* the face-up card under the deck, its suit (-1 before the deal) */
	int stock;                          /* cards the server's deck has (the trump not counted) */
	uint8_t where[DU_MAX];              /* DU_W_* */
	int n[2], unseen[2];                /* cards in a hand; of them not known here (the opponent's draws) */
	int low[2];                         /* the claimed lowest trump: -2 not yet, -1 none */
	int att, def;
	int8_t ta[DU_TABLE], tb[DU_TABLE];  /* the bout: its attacks, their covers (-1 none) */
	int nt, limit, beaten;              /* attacks on the table, at most this bout, a cover made (no transfer) */
	int refill[2], nref;                /* who draws after the bout, in order: refill[0..nref) */
	int winner, how;                    /* DU_END: 0 / 1, -1 a draw; how: 0 the cards, 1 resign, 2 timeout */
	int bad;                            /* the opponent's move made no sense: DU_E_* (the game broken) */
	int moves, bouts;
	int check[2];                       /* du_check: DU_V_* */
};

int du_rank(const struct du_game *g, int c);           /* 0 the lowest */
int du_suit(const struct du_game *g, int c);
int du_beats(const struct du_game *g, int a, int b);   /* b covers a */
void du_new(struct du_game *g, int rules, int me);
int du_move(struct du_game *g, int side, const char *t);   /* a move of the log: DU_OK, or DU_E_* (the opponent's: g->bad) */
int du_turn(const struct du_game *g);                  /* the side to write next, -1 none */
int du_owes(const struct du_game *g, int side);        /* DU_O_* */
int du_draw_need(const struct du_game *g, int *pub);   /* DU_O_DRAW: the cards to draw (pub: the trump's, open) */
int du_reply(const struct du_game *g, int side, char *out, int size);   /* the text of an owed low / trump, 0 none */
int du_wire(const struct du_game *g, int side, const char *t, char w[2], char e[2]);   /* the server's w, e; 0 bad */
int du_can(const struct du_game *g, int side, int c);  /* the card may go to the table now (attack, throw, cover, transfer) */
int du_cover_of(const struct du_game *g, int c);       /* DU_P_DEFEND: the first uncovered attack c covers, -1 */
int du_cards(const struct du_game *g, int side, uint8_t *out);   /* the known cards of a hand, by suit and rank */
int du_check(struct du_game *g, const char *const *log, const int *sides, int n);   /* the end: every card open */
/* the computer: the text of its move (level 0 easy, 1 normal, 2 strong) for an owed attack / defence / throw / add */
int du_ai(const struct du_game *g, int side, int level, uint32_t *rng, char *out, int size);
/* the local game's deck (with the computer): shuffled here; a draw's text */
struct du_deck { uint8_t c[DU_MAX]; int n, top; };
void du_deck_new(struct du_deck *k, int d, uint32_t *rng);
int du_deck_draw(struct du_deck *k, int cnt, char *out, int size);   /* "draw N a.b.c", 0: empty */
uint32_t du_rand(uint32_t *rng);
#endif
