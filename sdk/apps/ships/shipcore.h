/* Malvina OS (О21.2): «Морской бой», the game without the screen (built on the PC too: tests/o21ships). The sea
 * is 10 x 10, the fleet 4, 3, 3, 2, 2, 2, 1, 1, 1, 1; the ships do not touch (SH_CORNERS: they may touch by the
 * corners); a hit shoots again (SH_AGAIN). A game is its log of moves, the same for every opponent: "shot c r",
 * "res m" (miss) / "res h" (hit) / "res k" (killed); the last kill also opens the loser's fleet
 * ("res k open <fleet> <salt>"), the winner then opens its own ("open <fleet> <salt>"); "resign", "timeout" (the
 * server: 7 days without a move). Over the net each side first posts "hash <sha256 of 'ships1 <fleet> <salt>'>" and
 * keeps its fleet secret till the end; then both fleets are checked against the hashes and every answer given.
 * A fleet as text: the ships in that order, "<col><row><h|v>" each, '.' between ("03h.25v.…"). */
#ifndef SHIPCORE_H
#define SHIPCORE_H
#include <stdint.h>

#define SH_N 10                         /* the sea's side */
#define SH_CELLS (SH_N * SH_N)
#define SH_SHIPS 10
#define SH_DECKS 20                     /* the fleet's cells */
#define SH_CORNERS 1                    /* rules: the ships may touch by the corners */
#define SH_AGAIN 2                      /* rules: a hit shoots again */
#define SH_FLEETTXT 48                  /* "03h.25v.…" + 0 */
#define SH_SALT 16                      /* hex digits */
#define SH_NOTE (8 + SH_FLEETTXT + SH_SALT)     /* "ships1 <fleet> <salt>" */

extern const int sh_len[SH_SHIPS];      /* 4, 3, 3, 2, 2, 2, 1, 1, 1, 1 */

struct sh_ship { int8_t c, r, v, on; };   /* the bow (top / left), vertical, placed */
struct sh_fleet { struct sh_ship s[SH_SHIPS]; };

/* what a side knows of the sea it shoots at */
enum { SH_UNK, SH_MISS, SH_AUTO, SH_HIT, SH_SUNK };     /* AUTO: no ship there (around a killed one), not shot */
enum { SH_R_MISS, SH_R_HIT, SH_R_KILL };

enum { SH_PLACE, SH_PLAY, SH_END };     /* a game's state (SH_PLACE: over the net till both hashes are posted) */
enum { SH_V_NONE, SH_V_OK, SH_V_CHEAT };   /* a fleet checked at the end */
enum { SH_O_NONE, SH_O_SHOOT, SH_O_ANSWER, SH_O_OPEN, SH_O_HASH };
enum {                                  /* sh_move: what was wrong with a move (the opponent's, over the net: untrusted) */
	SH_OK, SH_E_TEXT, SH_E_SIDE, SH_E_TURN, SH_E_CELL, SH_E_AGAIN, SH_E_HASH, SH_E_NOSHOT, SH_E_OPEN, SH_E_OVER
};

struct sh_game {
	int rules, state, me;               /* me: the side of this machine (-1: both, here) */
	struct sh_fleet fleet[2];
	int known[2];                       /* the fleet is known (mine; the other's at the end) */
	char hash[2][65];                   /* over the net: the posted hashes ("" none) */
	char salt[2][SH_SALT + 1];
	uint8_t sea[2][SH_CELLS];           /* sea[s]: what side s knows of the other's sea (SH_UNK..SH_SUNK) */
	uint8_t hurt[2][SH_CELLS];          /* hurt[s]: the cells of s's own sea shot at (0/1) */
	int16_t shot_at[2][SH_CELLS];       /* side s's shots in order: the cell; res_of: the answer given */
	int8_t res_of[2][SH_CELLS];
	int nshots[2], killed[2];           /* killed[s]: the other's ships s has killed */
	int turn;                           /* the side to shoot (or to answer: pend >= 0) */
	int pend;                           /* a shot not answered yet: its cell, -1 none */
	int last_res, last_cell;            /* the last answer and its cell (-1: none yet) */
	int winner;                         /* SH_END: 0 / 1, -1 none (timeout of nobody) */
	int how;                            /* SH_END: 0 the fleet killed, 1 resigned, 2 timeout */
	int opened[2];                      /* the side opened its fleet at the end */
	int check[2];                       /* SH_V_*: side s's fleet and answers checked */
	int bad;                            /* the opponent's move that broke the game (SH_E_*), 0 none */
	int moves;                          /* the log's moves applied */
	int8_t klen[2][5];                  /* klen[s][len]: the other's ships of len s has killed */
};

void sh_rand_seed(uint32_t *rng, uint32_t seed);
uint32_t sh_rand(uint32_t *rng);

/* the fleet */
void sh_fleet_clear(struct sh_fleet *f);
int sh_ship_at(const struct sh_fleet *f, int cell);         /* the ship on the cell, -1 none */
int sh_fits(const struct sh_fleet *f, int k, int c, int r, int v, int rules);   /* ship k may stand there (the others as placed) */
int sh_valid(const struct sh_fleet *f, int rules);         /* every ship placed, none touching */
int sh_random(struct sh_fleet *f, int rules, uint32_t *rng);  /* 1 placed */
void sh_fleet_text(const struct sh_fleet *f, char out[SH_FLEETTXT]);
int sh_fleet_parse(struct sh_fleet *f, const char *t, int n);  /* 1: n bytes of t are a fleet's text (not checked by rules) */

/* "ships1 <fleet> <salt>" and its SHA-256 in hex */
void sh_note(char out[SH_NOTE], const struct sh_fleet *f, const char *salt);
void sh_hash(char out[65], const struct sh_fleet *f, const char *salt);

/* a game */
void sh_new(struct sh_game *g, int rules, int me);
int sh_start(struct sh_game *g);                           /* the fleets placed (here both, over the net mine): play */
int sh_mine(struct sh_game *g, const char *note);          /* over the net: my fleet and salt from my note ("ships1 …"); 0 not one */
int sh_result(const struct sh_fleet *f, const uint8_t *hurt, int cell);   /* the answer to a shot at f */
int sh_move(struct sh_game *g, int side, const char *t, int n);   /* one move of the log; SH_OK or SH_E_* (the game broken) */
int sh_owes(const struct sh_game *g, int side);           /* SH_O_*: what side has to do now */
int sh_reply(const struct sh_game *g, int side, char *out, int size);   /* the text of an owed hash / answer / open, 0 none */
int sh_wire(const struct sh_game *g, int side, const char *t, char w[2], char e[2]);  /* the server's w and e for a move: 0 a bad move */
int sh_left(const struct sh_game *g, int side, int len);   /* ships of len that side has not killed yet */

/* the computer's shot: level 0 easy, 1 normal, 2 strong */
int sh_ai(const struct sh_game *g, int side, int level, uint32_t *rng);

/* SHA-256 */
void sh_sha256(const void *data, uint32_t n, uint8_t out[32]);
#endif
