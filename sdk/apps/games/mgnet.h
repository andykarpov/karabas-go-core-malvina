/* Malvina OS (О21): the game's net task. One MG1 session (mgsess.h) lives in a task of its own (a thread on the PC),
 * so the window never waits for the network: the window posts a call (hello, new, peek, join, list, bye, note) or a
 * move to write, and reads back the call's result, the game's status and its log of moves (append-only: every move
 * the server has, mine too, in order; a game is a function of it). The task polls by mg_wait_ms (mn_open: the window
 * shown, polls often), sends the write again until the server answers, and drops it on "stale" / "turn" / ... (the
 * window sees it in the status, looks at the log again and writes anew if it still owes a move). One per program
 * (mghttp's buffers). The texts from the server are untrusted: the log keeps them as mg1.c cleaned them. */
#ifndef MGNET_H
#define MGNET_H
#include "mg1.h"
#include "mgsess.h"

#define MN_LOG 1024                     /* moves of a game kept */
#define MN_ARENA 32768                  /* their texts' bytes */
#define MN_ITEMS 64                     /* lines of "list" */

enum { MN_HELLO = 1, MN_NEW, MN_PEEK, MN_JOIN, MN_LIST, MN_BYE, MN_NOTE, MN_DROP };

struct mn_result {                      /* a call's outcome */
	int op, st;                         /* MN_*, MG_S_* */
	struct mg_reply r;                  /* the reply (items: n_items of items) */
	struct mg_item items[MN_ITEMS];
};
struct mn_status {                      /* the game now (copied out whole) */
	char code[8];
	int side, state, turn;              /* MG_WAIT..MG_END; turn -1 either */
	char res;
	char game[16], rules[44];
	char opp[MG_NICK + 1], opp_id[9];
	char note[MG_NOTE + 1];
	char next[8];                       /* the ended game's rematch made by either side ("" none yet) */
	int net;                            /* replies missed in a row (0: fine) */
	int writing;                        /* a move waits to be taken */
	int dropped;                        /* writes dropped so far (the window compares) */
	char why[16];                       /* the last drop's */
	int32_t moves;                      /* the log's length */
	int opened;                         /* the game over and its log read again from the start: the draws of both
	                                     * sides open (mn_move gives their cards; the opponent's moves can be checked) */
};

/* the task started for base (MG_BASE or a test's server) with the player's token ("" none yet) */
int mn_start(const char *base, const char *token);
void mn_stop(void);
/* a call (one at a time: 0 if one runs): a / b by op — HELLO nick; NEW game, rules (x: the deck; prev: b2);
 * PEEK / JOIN code; NOTE text; DROP code: another game than the task's left (removed from the list). NEW / JOIN make it the task's game (its log from the start) */
int mn_call(int op, const char *a, const char *b, int x);
int mn_result(struct mn_result *out);   /* 1: the call ended, its outcome in out (once) */
int mn_busy(void);                      /* a call runs */
/* the call given up (the window does not wait for it): 1: it ends without a result, a game it made is removed from the
 * server, the task's game stays as it was; 0: too late, its result comes at once (mn_result) */
int mn_abort(void);
const char *mn_token(void);             /* after HELLO */
/* a move of this side: w / e for the server (sh_wire); 0 if one waits */
int mn_write(const char *move, const char *w, const char *e);
/* cards of the server's deck to this side (pub: seen by both, the trump): "draw N a.b.c" in the log, "draw N" for the
 * opponent until the end; 0 if a write waits */
int mn_draw(int cnt, int pub, const char *w, const char *e);
/* cnt dice of f faces thrown by the server: "roll F a.b" in the log, seen by both; 0 if a write waits */
int mn_roll(int cnt, int f, const char *w);
/* NEW with a rematch: prev the ended game (the opponent's rematch joined if it made one first); a call as mn_call */
int mn_new(const char *game, const char *rules, int deck, const char *prev);
void mn_status(struct mn_status *st);
int32_t mn_moves(void);                 /* the log's length */
const char *mn_move(int32_t i, int *side);   /* move i (< mn_moves()) */
void mn_open(int open);                 /* the window shown: poll often */
void mn_kick(void);                     /* poll now */
void mn_leave(void);                    /* no game (the task stops polling it) */
#endif
