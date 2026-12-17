/* Malvina OS (О21): one game over MG1 as one player sees it (mg1.h): what it knows of the game's log, one write
 * at a time (a move, a draw, a roll) sent again with the same number until the server answers (a lost reply is not a
 * second move: the server sees the same request), the polls and how often. The transport is the caller's (a function:
 * mg_http in mghttp.c on Malvina and the PC). One task owns a session: every call on it (mg_write, mg_took, mg_list,
 * mg_step, ...) from the game's net task only; the window loop talks to that task (its own queue), never to the
 * session. mg_http keeps static buffers: one request at a time per program. The game's state (n, state, turn, res)
 * is kept in the session, from the replies about its game only (a list, a peek, an error or a limit leave it).
 * No OS calls here: built on the PC too (o21games). */
#ifndef MGSESS_H
#define MGSESS_H
#include "mg1.h"

typedef int (*mg_get_fn)(void *ctx, const char *url, char *body, int max);     /* bytes, -1 no reply */

#define MG_BODY 16384                   /* a reply's bytes, at most (64 events of ~240) */

enum {                                  /* mg_step / mg_call */
	MG_S_NONE,                      /* nothing done (nothing to send, no game) */
	MG_S_POLLED,                    /* a poll answered: s->r has the game, events from s->known */
	MG_S_SENT,                      /* the write was taken (s->r: the events from its number, it among them) */
	MG_S_STALE,                     /* the write was dropped: the log has events this side did not know (s->r) */
	MG_S_REFUSED,                   /* the write was dropped: not its turn, the game over, bad, ... (s->r.why) */
	MG_S_NET,                       /* no reply (the network, the server): the write is kept, sent again later */
	MG_S_LIMIT,                     /* "MG1 limit": the write is kept, later */
	MG_S_ERR,                       /* a call refused (s->r.why: "nogame", "taken", "token", ...) */
};

struct mg_sess {
	mg_get_fn get;
	void *ctx;
	char base[128];                 /* MG_BASE, or the test's server */
	char token[33];
	char code[8];                   /* the game, "" none */
	int side;
	int32_t known;                  /* events the game has taken (mg_took) */
	int open;                       /* its window is open: polls often */
	int pend;                       /* a write waits / is in flight */
	char pop[8], parg[MG_MOVE + 1], pw[2], pe[2];
	int pcnt, pf, ppub;
	int32_t pk;
	int fails;                      /* replies missed or limited in a row (the backoff) */
	int32_t n;                      /* the game's log: its length, as the last reply about it said */
	int state, turn;                /* MG_WAIT .. MG_END; the side to move, -1 either */
	char res;                       /* MG_END: '0', '1', 'd' */
	int more;                       /* more events wait on the server */
	char body[MG_BODY + 1];
	struct mg_reply r;              /* the last reply */
};

void mg_init(struct mg_sess *s, mg_get_fn get, void *ctx, const char *base);
/* the calls that wait for their reply (from the net task): */
int mg_hello(struct mg_sess *s, const char *nick);      /* s->token kept or got; MG_S_POLLED / MG_S_ERR / NET / LIMIT */
int mg_new(struct mg_sess *s, const char *game, const char *rules, int deck, const char *prev);
int mg_join(struct mg_sess *s, const char *code);
int mg_peek(struct mg_sess *s, const char *code);       /* s->r: game, rules, state, by; the session's game unchanged */
int mg_list(struct mg_sess *s, struct mg_item *items, int max);   /* s->r.nitems */
int mg_bye(struct mg_sess *s);
int mg_note(struct mg_sess *s, const char *text);
/* a write to send at the next mg_step: op "move" (arg the move) / "draw" (cnt, pub) / "roll" (cnt, f); w the side to
 * move next ("0", "1", "-", "" unchanged), e the end ("0" / "1" the winner, "d", ""). 0: refused (one already waits,
 * or the game has events this side did not take yet: take them first) */
int mg_write(struct mg_sess *s, const char *op, const char *arg, int cnt, int f, int pub, const char *w, const char *e);
/* the game's events up to i taken: known = i + 1 */
void mg_took(struct mg_sess *s, int32_t i);
/* send the write, else poll from known */
int mg_step(struct mg_sess *s);
/* how long until the next mg_step (ms): a write waiting — at once / the backoff; the opponent to move — 2.5 s with the
 * window open, else 30 s; this side to move — 15 s (the opponent may give up); waiting for an opponent — 5 s; the
 * game over — -1 (no more) */
int mg_wait_ms(const struct mg_sess *s);
#endif
