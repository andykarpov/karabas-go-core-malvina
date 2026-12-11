/* Б1.3 «Часы»: the stopwatch, the timer, the texts, the hands (clockcore.h). No OS calls: built on the PC too. */
#include <string.h>
#include "clockcore.h"

static const uint16_t SIN_Q[901] = {    /* sin 0.0 .. 90.0 degrees, x 16384 (tools/mkclockart.py) */
#include "clocksin.h"
};

/* ---------------------------------------------------------------- the stopwatch */
void sw_reset(struct sw *s) { memset(s, 0, sizeof *s); }
void sw_toggle(struct sw *s, int64_t now)
{
	if (s->running) { s->acc += now - s->since; s->running = 0; }
	else { s->since = now; s->running = 1; }
}
int64_t sw_time(const struct sw *s, int64_t now) { return s->acc + (s->running ? now - s->since : 0); }
int64_t sw_lap_now(const struct sw *s, int64_t now) { return sw_time(s, now) - s->laps_sum; }
int sw_lap(struct sw *s, int64_t now)
{
	if (!s->running || s->n >= SW_LAPS) return -1;
	int64_t l = sw_lap_now(s, now);
	s->lap[s->n++] = l;
	s->laps_sum += l;
	return 0;
}
static int32_t sw_pick(const struct sw *s, int worst)
{
	if (s->n < 2) return -1;
	int32_t k = 0;
	for (int32_t i = 1; i < s->n; i++)
		if (worst ? s->lap[i] > s->lap[k] : s->lap[i] < s->lap[k]) k = i;
	return k;
}
int32_t sw_best(const struct sw *s) { return sw_pick(s, 0); }
int32_t sw_worst(const struct sw *s) { return sw_pick(s, 1); }

/* ---------------------------------------------------------------- the timer */
void tm_reset(struct tmr *t) { memset(t, 0, sizeof *t); }
int tm_start(struct tmr *t, int64_t total, int64_t now)
{
	if (total <= 0 || total > TM_MAX) return -1;
	t->total = total;
	t->end = now + total;
	t->left = total;
	t->state = TM_RUN;
	return 0;
}
void tm_pause(struct tmr *t, int64_t now)
{
	if (t->state == TM_RUN) { t->left = t->end - now; if (t->left < 0) t->left = 0; t->state = TM_PAUSE; }
	else if (t->state == TM_PAUSE) { t->end = now + t->left; t->state = TM_RUN; }
}
int64_t tm_left(const struct tmr *t, int64_t now)
{
	int64_t l = t->state == TM_RUN ? t->end - now : t->state == TM_PAUSE ? t->left : t->state == TM_DONE ? 0 : t->total;
	return l < 0 ? 0 : l;
}
int tm_tick(struct tmr *t, int64_t now)
{
	if (t->state != TM_RUN || now < t->end) return 0;
	t->state = TM_DONE;
	return 1;
}
void tm_more(struct tmr *t, int64_t add, int64_t now)
{
	t->total = add;
	t->end = now + add;
	t->state = TM_RUN;
}

/* ---------------------------------------------------------------- texts */
static char *two(char *o, int32_t v) { *o++ = (char)('0' + v / 10 % 10); *o++ = (char)('0' + v % 10); return o; }
static char *num(char *o, int32_t v)
{
	char t[12];
	int n = 0;
	do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
	while (n) *o++ = t[--n];
	return o;
}
int clk_fmt_sw(char *b, int64_t us, char dec)
{
	if (us < 0) us = 0;
	int32_t tenth = (int32_t)(us / 100000), s = tenth / 10, h = s / 3600;
	char *o = b;
	if (h) { o = num(o, h); *o++ = ':'; }
	o = two(o, s / 60 % 60);
	*o++ = ':';
	o = two(o, s % 60);
	*o++ = dec;
	*o++ = (char)('0' + tenth % 10);
	*o = 0;
	return (int)(o - b);
}
int clk_fmt_left(char *b, int64_t us)
{
	if (us < 0) us = 0;
	int32_t s = (int32_t)((us + 999999) / 1000000), h = s / 3600;
	char *o = b;
	if (h) { o = num(o, h); *o++ = ':'; }
	o = two(o, s / 60 % 60);
	*o++ = ':';
	o = two(o, s % 60);
	*o = 0;
	return (int)(o - b);
}
int clk_fmt_hm(char *b, int32_t h, int32_t m, int32_t s, int secs, int h24, int *pm)
{
	char *o = b;
	if (pm) *pm = h >= 12;
	if (!h24) { h %= 12; if (!h) h = 12; o = num(o, h); }
	else o = two(o, h);
	*o++ = ':';
	o = two(o, m);
	if (secs) { *o++ = ':'; o = two(o, s); }
	*o = 0;
	return (int)(o - b);
}
void clk_civil(int64_t t, int32_t *y, int32_t *mo, int32_t *d, int32_t *wd, int32_t *h, int32_t *mi, int32_t *s)
{
	int64_t days = t >= 0 ? t / 86400 : -((-t + 86399) / 86400);
	int32_t sec = (int32_t)(t - days * 86400);
	*h = sec / 3600; *mi = sec / 60 % 60; *s = sec % 60;
	*wd = (int32_t)(((days % 7) + 7 + 3) % 7);   /* 1970-01-01: Thursday (3) */
	int64_t z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097;   /* civil_from_days (H. Hinnant) */
	int32_t doe = (int32_t)(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	int32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
	*d = doy - (153 * mp + 2) / 5 + 1;
	*mo = mp < 10 ? mp + 3 : mp - 9;
	*y = (int32_t)(yoe + era * 400) + (*mo <= 2);
}

/* ---------------------------------------------------------------- the hands */
void clk_sincos(int32_t a, int32_t *sn, int32_t *cs)
{
	a %= 3600;
	if (a < 0) a += 3600;
	int32_t q = a / 900, r = a % 900;
	int32_t s0 = SIN_Q[r], c0 = SIN_Q[900 - r];
	switch (q) {
	case 0: *sn = s0; *cs = c0; break;
	case 1: *sn = c0; *cs = -s0; break;
	case 2: *sn = -s0; *cs = -c0; break;
	default: *sn = -c0; *cs = s0; break;
	}
}
uint16_t clk_mix(uint16_t d, uint16_t c, int32_t cov)
{
	if (cov <= 0) return d;
	if (cov >= 256) return c;
	int32_t r = (d >> 11) + ((((c >> 11) - (d >> 11)) * cov) >> 8);
	int32_t g = (d >> 5 & 63) + ((((c >> 5 & 63) - (d >> 5 & 63)) * cov) >> 8);
	int32_t b = (d & 31) + ((((c & 31) - (d & 31)) * cov) >> 8);
	return (uint16_t)(r << 11 | g << 5 | b);
}
/* the x range of a row where lo <= v0 + x * dv <= hi (v in the same units): [*a, *b) narrowed */
static void span(int32_t v0, int32_t dv, int32_t lo, int32_t hi, int32_t *a, int32_t *b)
{
	if (dv == 0) { if (v0 < lo || v0 > hi) *b = *a; return; }
	int32_t x0, x1;
	if (dv > 0) { x0 = (lo - v0) / dv - 1; x1 = (hi - v0) / dv + 2; }
	else { x0 = (hi - v0) / dv - 1; x1 = (lo - v0) / dv + 2; }
	if (x0 > *a) *a = x0;
	if (x1 < *b) *b = x1;
}
void clk_hand(uint16_t *pix, int32_t stride, int32_t w, int32_t h, int32_t cx, int32_t cy, int32_t a, int32_t len, int32_t tail,
              int32_t w0, int32_t w1, uint16_t col)
{
	int32_t sn, cs;
	clk_sincos(a, &sn, &cs);
	/* along the hand d = (sn, -cs), across it n = (cs, sn) (x 16384); a pixel's centre p (1/256) from the centre:
	 * t = p.d, u = p.n (x 16384 / 256 = >> 6: 1/256 pixel x 64) */
	int32_t dtx = sn >> 6, dty = -cs >> 6, dux = cs >> 6, duy = sn >> 6;   /* 1/256 pixel a whole pixel's step */
	int32_t hw = (w0 > w1 ? w0 : w1) / 2 + 256;
	int32_t L = len + tail;
	int32_t K = L > 0 ? ((w1 - w0) << 15) / L : 0;   /* the half width's growth a 1/256 along, x 2^16 */
	int32_t r = (len > tail ? len : tail) + hw;
	int32_t y0 = (cy - r) >> 8, y1 = ((cy + r) >> 8) + 1;
	if (y0 < 0) y0 = 0;
	if (y1 > h) y1 = h;
	int32_t px0 = 128 - cx;                 /* the centre of pixel x = 0, from the hand's centre */
	int32_t kst = K * dtx;                  /* the half width's step a pixel (x 2^16) */
	for (int32_t y = y0; y < y1; y++) {
		int32_t py = (y << 8) + 128 - cy;
		int32_t t0 = (px0 * dtx + py * dty) >> 8, u0 = (px0 * dux + py * duy) >> 8;   /* 1/256 pixel, at x = 0 */
		int32_t xa = 0, xb = w;
		span(t0, dtx, -tail - 256, len + 256, &xa, &xb);
		span(u0, dux, -hw, hw, &xa, &xb);      /* only narrows [0, w): the picture's edges kept */
		if (xa >= xb) continue;
		uint16_t *row = pix + y * stride;
		int32_t t = t0 + xa * dtx, u = u0 + xa * dux;   /* then adds only */
		int32_t half = (w0 << 15) + K * (t + tail);
		for (int32_t x = xa; x < xb; x++, t += dtx, u += dux, half += kst) {
			int32_t au = u < 0 ? -u : u;
			int32_t cov = (half >> 16) + 128 - au;   /* 1/256: the edge smoothed over a pixel */
			int32_t ce = t + tail + 128, c2 = len + 128 - t;
			if (ce < cov) cov = ce;
			if (c2 < cov) cov = c2;
			if (cov <= 0) continue;
			row[x] = clk_mix(row[x], col, cov);
		}
	}
}
