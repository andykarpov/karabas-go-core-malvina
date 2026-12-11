/* Б1.8 «Пятнашки»: the game without the screen (fifcore.h). */
#include <stdio.h>
#include <string.h>
#include "fifcore.h"

static uint32_t rnd(uint32_t *s)
{
	uint32_t x = *s ? *s : 0x2545F491u;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	return *s = x;
}
static int below(uint32_t *s, int n)    /* 0 .. n-1 without a 32-bit division (the 68000) */
{
	uint32_t m = 1;
	while (m < (uint32_t)n) m = m << 1 | 1;
	for (;;) { uint32_t v = rnd(s) & m; if (v < (uint32_t)n) return (int)v; }
}

/* the inversions of the tiles (the hole left out); n odd: even; n even: their parity differs from the hole's row
 * from the bottom (0: the bottom row) */
int ff_solvable(const uint8_t *t, int n)
{
	int inv = 0, hole = -1, k = n * n;
	for (int i = 0; i < k; i++) {
		if (!t[i]) { hole = i; continue; }
		for (int j = i + 1; j < k; j++) if (t[j] && t[j] < t[i]) inv++;
	}
	if (hole < 0) return 0;
	if (n & 1) return !(inv & 1);
	int row_up = n - 1 - hole / n;
	return (inv & 1) == (row_up & 1);
}
int ff_solved(const struct fifteen *f)
{
	int k = f->n * f->n;
	for (int i = 0; i < k - 1; i++) if (f->t[i] != i + 1) return 0;
	return 1;                               /* the last: the hole (a permutation) */
}
void ff_new(struct fifteen *f, int n, uint32_t seed)
{
	if (n < FF_MIN) n = FF_MIN;
	if (n > FF_MAX) n = FF_MAX;
	memset(f, 0, sizeof *f);
	f->n = n;
	f->seed = seed;
	int k = n * n;
	do {
		for (int i = 0; i < k; i++) f->t[i] = (uint8_t)((i + 1) % k);
		for (int i = k - 1; i > 0; i--) {         /* Fisher-Yates */
			int j = below(&f->seed, i + 1);
			uint8_t x = f->t[i]; f->t[i] = f->t[j]; f->t[j] = x;
		}
		if (!ff_solvable(f->t, n)) {              /* two tiles swapped: the other half */
			int a = f->t[0] ? 0 : 2, b = f->t[1] ? 1 : 2;
			uint8_t x = f->t[a]; f->t[a] = f->t[b]; f->t[b] = x;
		}
		for (int i = 0; i < k; i++) if (!f->t[i]) f->hole = i;
	} while (ff_solved(f));
	f->state = FF_READY;
}
int ff_set(struct fifteen *f, int n, const uint8_t *t)
{
	if (n < FF_MIN || n > FF_MAX) return 0;
	int k = n * n, seen[FF_CELLS] = { 0 };
	for (int i = 0; i < k; i++) if (t[i] >= k || seen[t[i]]++) return 0;
	if (!ff_solvable(t, n)) return 0;
	memset(f, 0, sizeof *f);
	f->n = n;
	memcpy(f->t, t, (size_t)k);
	for (int i = 0; i < k; i++) if (!t[i]) f->hole = i;
	f->state = ff_solved(f) ? FF_WON : FF_READY;
	return 1;
}
int ff_slide(struct fifteen *f, int cell)
{
	int n = f->n;
	if (f->state == FF_WON || cell < 0 || cell >= n * n || cell == f->hole) return 0;
	int hr = f->hole / n, hc = f->hole % n, r = cell / n, c = cell % n, step;
	if (r == hr) step = c < hc ? -1 : 1;
	else if (c == hc) step = r < hr ? -n : n;
	else return 0;
	int got = 0;
	while (f->hole != cell) {                     /* the hole walks to the cell, the tiles the other way */
		int nx = f->hole + step;
		f->t[f->hole] = f->t[nx];
		f->t[nx] = 0;
		f->hole = nx;
		got++;
	}
	f->moves += got;
	f->state = ff_solved(f) ? FF_WON : FF_PLAY;
	return got;
}
int ff_key(struct fifteen *f, int way)
{
	static const int8_t dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };   /* the tile on the other side of the hole */
	if (way < FF_LEFT || way > FF_DOWN) return 0;
	return ff_slide(f, f->hole + dx[way] + dy[way] * f->n) == 1;   /* past an edge: off the hole's lines or the box */
}

void ff_best_clear(struct ff_best *b) { memset(b, 0, sizeof *b); }
int ff_best_line(struct ff_best *b, const char *ln)
{
	int k;
	long m, s, d;
	if (sscanf(ln, "fifteen.best%d = %ld %ld %ld", &k, &m, &s, &d) != 4 || k < FF_MIN || k > FF_MAX || m < 1 || s < 0 || s > 5999) return 0;
	b->moves[k] = (int32_t)m; b->secs[k] = (int32_t)s; b->day[k] = (int32_t)d;
	return 1;
}
int ff_best_put(struct ff_best *b, int n, int32_t moves, int32_t secs, int32_t day)
{
	if (n < FF_MIN || n > FF_MAX || moves < 1) return 0;
	if (secs > 5999) secs = 5999;
	if (b->moves[n] && (b->moves[n] < moves || (b->moves[n] == moves && b->secs[n] <= secs))) return 0;
	b->moves[n] = moves; b->secs[n] = secs; b->day[n] = day;
	return 1;
}
