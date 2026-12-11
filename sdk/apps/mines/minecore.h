/* Б1.8 «Сапёр»: the game without the screen (built on the PC too: tests/b1mines/minehost.c).
 * A field of cols x rows cells, n mines laid at the first opening (none in the 3 x 3 around it, or at least not on it
 * when the field has no room); a cell: closed, flagged or open; an open cell's number: the mines around it. */
#ifndef MINECORE_H
#define MINECORE_H
#include <stdint.h>

#define MC_COLS_MIN 9
#define MC_COLS_MAX 30
#define MC_ROWS_MIN 9
#define MC_ROWS_MAX 20
#define MC_MINES_MIN 10
#define MC_CELLS (MC_COLS_MAX * MC_ROWS_MAX)

#define MC_MINE 0x80
#define MC_OPEN 0x40
#define MC_FLAG 0x20
#define MC_NUM  0x0F

enum { MC_READY, MC_PLAY, MC_LOST, MC_WON };
enum { MC_EASY, MC_MEDIUM, MC_HARD, MC_CUSTOM, MC_LEVELS };

struct mines {
	int cols, rows, n;
	int state;                      /* MC_* */
	int opened, flags;
	int hit;                        /* the mine opened (MC_LOST), -1 */
	uint32_t seed;                  /* xorshift32 */
	uint8_t cell[MC_CELLS];
};

int mc_mines_max(int cols, int rows);                   /* (cols - 1) x (rows - 1) */
void mc_level(int level, int *cols, int *rows, int *n); /* 9 x 9 / 10, 16 x 16 / 40, 30 x 16 / 99 */
void mc_new(struct mines *m, int cols, int rows, int n, uint32_t seed);   /* clamped to the limits */
int mc_open(struct mines *m, int c, int r);     /* cells opened (0: nothing); a mine: MC_LOST */
int mc_flag(struct mines *m, int c, int r);     /* a closed cell's flag toggled: 1 */
int mc_chord(struct mines *m, int c, int r);    /* an open number with as many flags around: the rest opened */
int mc_left(const struct mines *m);             /* n - flags (may go below 0) */
static inline int mc_at(const struct mines *m, int c, int r) { return m->cell[r * m->cols + c]; }

/* the records: the best time (s) and its day (YYYYMMDD) per level; "mines.best0 = 41 20261209" lines of games.cfg; the
 * own size's: of that size ("mines.best3 = 362 20261211 24 20 90"), another size's result taking its place */
struct mc_best { int32_t secs[MC_LEVELS]; int32_t day[MC_LEVELS]; int16_t cols, rows, n; };
void mc_best_clear(struct mc_best *b);
int mc_best_line(struct mc_best *b, const char *ln);    /* a line of games.cfg taken: 1 */
int mc_best_put(struct mc_best *b, int level, int32_t secs, int32_t day, const struct mines *m);   /* better (or the first): 1 */
int mc_time(char *out, int size, int32_t secs);         /* "m:ss", 99:59 at most */
int32_t mc_day(int64_t secs);                           /* seconds from 1970 (local) -> YYYYMMDD */
#endif
