/* Б1.8 «Пятнашки»: the game without the screen (built on the PC too: tests/b1fifteen/fifhost.c).
 * An n x n box (3, 4, 5) of tiles 1 .. n*n-1 and a hole; a tile in the hole's row or column slides it and the tiles
 * between towards the hole (a move per tile shifted). Solved: 1 .. n*n-1 in order, the hole last. */
#ifndef FIFCORE_H
#define FIFCORE_H
#include <stdint.h>

#define FF_MIN 3
#define FF_MAX 5
#define FF_CELLS (FF_MAX * FF_MAX)
enum { FF_READY, FF_PLAY, FF_WON };
enum { FF_LEFT, FF_RIGHT, FF_UP, FF_DOWN };     /* the way a tile goes (an arrow key) */

struct fifteen {
	int n;
	int hole;                       /* its cell */
	int state;                      /* FF_* */
	int32_t moves;
	uint32_t seed;                  /* xorshift32 */
	uint8_t t[FF_CELLS];            /* a cell's tile, 0: the hole */
};

int ff_solvable(const uint8_t *t, int n);       /* this order can be put right by moves */
void ff_new(struct fifteen *f, int n, uint32_t seed);   /* a solvable, not solved order (n clamped to 3..5) */
int ff_set(struct fifteen *f, int n, const uint8_t *t); /* a given order (a test): 1 if solvable and right */
int ff_slide(struct fifteen *f, int cell);      /* the tile there and those between to the hole: tiles shifted */
int ff_key(struct fifteen *f, int way);         /* the tile beside the hole moved the way FF_*: 1 */
int ff_solved(const struct fifteen *f);
static inline int ff_home(const struct fifteen *f, int i) { return f->t[i] && f->t[i] == i + 1; }

/* the records: per size, the fewest moves (the time for the same moves) and its day; games.cfg
 * "fifteen.best4 = 58 100 20261211" (moves, seconds, YYYYMMDD) */
struct ff_best { int32_t moves[FF_MAX + 1], secs[FF_MAX + 1], day[FF_MAX + 1]; };
void ff_best_clear(struct ff_best *b);
int ff_best_line(struct ff_best *b, const char *ln);    /* a line of games.cfg taken: 1 */
int ff_best_put(struct ff_best *b, int n, int32_t moves, int32_t secs, int32_t day);   /* better (or the first): 1 */
#endif
