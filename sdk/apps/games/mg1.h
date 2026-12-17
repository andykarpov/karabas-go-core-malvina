/* Malvina OS (О21): the client side of MG1, the game server of karabas.uk (karabas-go-api /api/malvina/game/, its
 * docs/API.md): the request's URL and the reply parsed. No OS calls, no network: built on the PC too (o21games).
 * The reply is untrusted HTTP: every field bounded, texts cleaned to printable UTF-8, unknown lines skipped. */
#ifndef MG1_H
#define MG1_H
#include <stdint.h>

#define MG_BASE "http://karabas.uk/api/malvina/game/"
#define MG_MOVE 200                     /* bytes of a move (the server's MaxMove) */
#define MG_EVX 240                      /* an event's text: a move, or a draw of up to 36 cards */
#define MG_MAXEV 64                     /* events in one reply (the server's PollEvents) */
#define MG_NICK 48                      /* bytes: 16 runes of 2 + 1 */
#define MG_NOTE 400
#define MG_URL 1024

enum { MG_OK, MG_ERR, MG_LIMIT, MG_BAD };       /* the reply's first line; MG_BAD: not MG1 (garbage, a proxy's page) */
enum { MG_WAIT, MG_PLAY, MG_END };

struct mg_ev {
	int32_t i;                      /* its place in the game's log */
	int side;
	int64_t t;                      /* the server's unix time */
	char x[MG_EVX + 1];
};

struct mg_item {                        /* a line of "list" */
	char code[8];                   /* K7Q-42M */
	char game[16];
	int state;                      /* MG_* */
	char res;                       /* MG_END: '0', '1', 'd' */
	int mine;                       /* 1: it waits for this player */
	int64_t last;
	int side;
	char opp_id[9];                 /* "" none yet */
	char opp[MG_NICK + 1];
};

struct mg_reply {
	int status;                     /* MG_OK .. MG_BAD */
	char why[16];                   /* MG_ERR: "stale", "turn", "nogame", ... */
	int64_t time;
	char token[33], nick[MG_NICK + 1];      /* hello */
	char by[MG_NICK + 1];                   /* peek */
	int game_in;                    /* the game's lines were there */
	char code[8], game[16], rules[44];
	int state, side, turn;          /* turn -1: either */
	char opp_id[9], opp[MG_NICK + 1];       /* "" no opponent yet */
	char res;                       /* 0 none, '0', '1', 'd' */
	char next[8];                   /* a rematch's code, "" none */
	int deck, deck_n;               /* cards left, of; 0 0 no deck */
	char note[MG_NOTE + 1];
	int64_t last;
	int32_t n;                      /* events in the log */
	int more;                       /* more events than came: ask again from the next */
	int nev;
	struct mg_ev ev[MG_MAXEV];
	struct mg_item *items;          /* list: the caller's array (NULL: not kept) */
	int max_items, nitems;
};

/* the URL: base + op + "?v=1" + "&key=value" pairs (NULL ends them), values percent-encoded. 0 if it does not fit */
int mg_url(char *out, int size, const char *base, const char *op, ...);
/* the reply (body, len bytes, need not end in 0) into r; returns r->status */
int mg_parse(const char *body, int len, struct mg_reply *r);
/* "K7Q-42M" / "k7q42m" -> "K7Q-42M"; 0 not a code */
int mg_code(char out[8], const char *in);
/* a nick for the server: trimmed, at most 16 characters; "" -> "player" */
void mg_nick(char out[MG_NICK + 1], const char *in);
#endif
