/* Б1.3 «Часы»: what does not draw a window (built on the PC too: tests/b1clock/clockhost.c). Times in microseconds;
 * "now" is always an argument (mv_time_us in the program, any number in the tests). */
#ifndef CLOCKCORE_H
#define CLOCKCORE_H
#include <stdint.h>

/* ---------------------------------------------------------------- the stopwatch */
#define SW_LAPS 99
struct sw {
	int running;
	int64_t since;                  /* running: when it last started */
	int64_t acc;                    /* the time before that */
	int32_t n;                      /* laps taken */
	int64_t lap[SW_LAPS];           /* their lengths (lap[0] the first) */
	int64_t laps_sum;
};
void sw_reset(struct sw *s);
void sw_toggle(struct sw *s, int64_t now);      /* start / stop */
int64_t sw_time(const struct sw *s, int64_t now);
int64_t sw_lap_now(const struct sw *s, int64_t now);   /* the lap under way */
int sw_lap(struct sw *s, int64_t now);          /* 0, -1: not running or full */
int32_t sw_best(const struct sw *s);            /* the shortest lap's index, -1: fewer than 2 laps */
int32_t sw_worst(const struct sw *s);

/* ---------------------------------------------------------------- the timer */
enum { TM_IDLE, TM_RUN, TM_PAUSE, TM_DONE };
#define TM_MAX (24LL * 3600 * 1000000 - 1000000)   /* 23:59:59 */
struct tmr {
	int state;
	int64_t total;                  /* as set */
	int64_t end;                    /* TM_RUN: when it ends */
	int64_t left;                   /* TM_PAUSE: what is left */
};
void tm_reset(struct tmr *t);
int tm_start(struct tmr *t, int64_t total, int64_t now);   /* 0, -1: total 0 or over TM_MAX */
void tm_pause(struct tmr *t, int64_t now);      /* TM_RUN <-> TM_PAUSE */
int64_t tm_left(const struct tmr *t, int64_t now);
int tm_tick(struct tmr *t, int64_t now);        /* 1: it has just ended (TM_DONE) */
void tm_more(struct tmr *t, int64_t add, int64_t now);     /* «Ещё 1 мин»: running again for add */

/* ---------------------------------------------------------------- texts */
int clk_fmt_sw(char *b, int64_t us, char dec);  /* 01:23,4 / 1:01:23,4 (tenths cut) */
int clk_fmt_left(char *b, int64_t us);          /* the seconds up: 04:12 / 1:04:12 */
int clk_fmt_hm(char *b, int32_t h, int32_t m, int32_t s, int secs, int h24, int *pm);   /* 10:09[:42]; 12 h: 1..12, *pm */
void clk_civil(int64_t t, int32_t *y, int32_t *mo, int32_t *d, int32_t *wd, int32_t *h, int32_t *mi, int32_t *s);   /* t: s since 1970 (local); wd 0 Monday */

/* ---------------------------------------------------------------- the hands */
/* an angle in 1/3600 of a turn, clockwise from 12 */
static inline int32_t ang_sec(int32_t s) { return s * 60; }
static inline int32_t ang_min(int32_t m, int32_t s) { return m * 60 + s; }
static inline int32_t ang_hour(int32_t h, int32_t m) { return ((h % 12) * 60 + m) * 5; }
void clk_sincos(int32_t a, int32_t *sn, int32_t *cs);    /* x 16384 */
/* a tapered hand into an RGB565 picture (w x h, stride in pixels) around (cx, cy) (1/256 pixel): from tail behind the
 * centre to len, width w0 at the tail .. w1 at the tip (all 1/256 pixel), smoothed edges */
void clk_hand(uint16_t *pix, int32_t stride, int32_t w, int32_t h, int32_t cx, int32_t cy, int32_t a, int32_t len, int32_t tail,
              int32_t w0, int32_t w1, uint16_t col);
uint16_t clk_mix(uint16_t d, uint16_t c, int32_t cov);   /* cov 0..256 of c over d (RGB565) */
#endif
