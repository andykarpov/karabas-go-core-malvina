/* Malvina OS (О21.6): corners — the computer (cncore.h): iterative deepening, alpha-beta with a table of positions; the
 * moves that go farthest first. One search at a time. */
#include <string.h>
#include "cncore.h"

#define INF 30000
#define MATE 29000                      /* minus the plies to it */
#define PLY 24
#define ROOM 2400                       /* every ply's moves on one stack */

static struct cn_move pool[ROOM];
static int16_t val[ROOM];
static int32_t top;
static struct cn_move killer[PLY + 1][2];
static uint32_t nodes, budget;
static const volatile int *halt;
static int over, nroot;
static struct cn_tt *T;
static uint32_t tmask;
static struct cn_move rootm[CN_MOVES];  /* the best so far first */
static int16_t nudge[CN_CELLS];
static uint8_t zone[CN_CELLS];          /* cn_zone of the cells */
static int8_t col[CN_CELLS], row[CN_CELLS], ahead[CN_CELLS];    /* ahead: cells from a1, for the moves' order */

static int rest(const struct cn_game *g, int c) /* the last few: each to the nearest free cell of the corner */
{
	int out = g->men[c] - g->in[c], s = 0, z = 2 - c, n = 0, pc = c ? CN_B : CN_W, x0 = c ? 1 : 6 - (g->rules == CN_12), y0 = c ? 6 : 1;
	uint8_t fr[12];
	if (!out || out > 4) return 0;
	for (int y = y0 * 10; y < y0 * 10 + 30; y += 10) for (int x = x0; x < x0 + 3 + (g->rules == CN_12); x++) if (g->b[y + x] != pc) fr[n++] = (uint8_t)(y + x);
	for (int i = 0; i < g->men[c]; i++) {
		int q = g->man[c][i], best = 99;
		if (zone[q] == z) continue;
		for (int k = 0; k < n; k++) {
			int dx = col[q] - col[fr[k]], dy = row[q] - row[fr[k]], d;
			if (dx < 0) dx = -dx;
			if (dy < 0) dy = -dy;
			d = g->rules == CN_SLANT ? (dx > dy ? dx : dy) : dx + dy;
			if (d < best) best = d;
		}
		s += best;
	}
	return 10 * s;
}
static int shown = -1;                  /* the rules the tables are of */
static void tables(int rules)
{
	if (shown == rules) return;
	shown = rules;
	for (int i = 0; i < CN_CELLS; i++) {
		zone[i] = (uint8_t)cn_zone(rules, i);
		col[i] = (int8_t)(i % 10);
		row[i] = (int8_t)(i / 10);
		ahead[i] = (int8_t)(col[i] - row[i]);
	}
}
static int value(const struct cn_game *g)
{
	int v = g->val, n = (int)(g->base + g->ply) / 2;
	v += rest(g, 1) - rest(g, 0);
	if (n > 14) v += (n - 14) * 8 * (g->home[1] - g->home[0]);      /* out of the own corner in time */
	return (g->side ? -v : v) + 8;
}
int cn_eval(const struct cn_game *g) { tables(g->rules); return value(g); }
static int search(struct cn_game *g, int depth, int a, int b, int ply)
{
	if (++nodes >= budget) over = 1;
	else if (!(nodes & 63) && halt && *halt) over = 1;
	if (over) return 0;
	if (ply) {
		int win, st = cn_state(g, &win);
		if (st) return win < 0 ? 0 : win == g->side ? MATE - ply : -MATE + ply;
	}
	if (depth <= 0 || ply >= PLY || top > ROOM - CN_MOVES) return value(g);
	struct cn_tt *t = 0;
	int hint = 0;
	if (T) {
		t = &T[g->lo & tmask];
		if (t->kind && t->hi == g->hi) {
			hint = 1;
			if (ply && t->depth >= depth) {
				int s = t->score;
				if (s > MATE - 200) s -= ply;
				else if (s < -MATE + 200) s += ply;
				if (t->kind == 1 || (t->kind == 2 && s >= b) || (t->kind == 3 && s <= a)) return s;
			}
		}
	}
	int at = top, n, c = g->side;
	struct cn_move *m = pool + at;
	if (ply) n = cn_legal(g, m);
	else memcpy(m, rootm, (size_t)(n = nroot) * sizeof *m);
	top += n;
	for (int i = 0; i < n; i++) {
		int f = m[i].from, q = m[i].to, v;
		if (!ply) v = 4000 - i;
		else if (hint && f == t->from && q == t->to) v = 20000;
		else {
			v = ahead[q] - ahead[f];        /* how far it goes */
			v = 1000 + 16 * (c ? -v : v);
			if (zone[q] == 2 - c && zone[f] != 2 - c) v += 24;
			if ((killer[ply][0].from == f && killer[ply][0].to == q) || (killer[ply][1].from == f && killer[ply][1].to == q)) v += 60;
		}
		val[at + i] = (int16_t)v;
	}
	int a0 = a, best = -INF, bi = 0;
	for (int i = 0; i < n; i++) {
		int k = 0, v, add;
		for (int j = 1; j < n; j++) if (val[at + j] > val[at + k]) k = j;      /* the best left */
		if (i > 12 && ply && depth <= 2 && val[at + k] < 1000 && best > -MATE + 200) break;     /* backwards, far from the end of the search: not looked at */
		val[at + k] = -1;
		add = ply ? 0 : nudge[(m[k].to * 7 + m[k].from) % CN_CELLS];
		cn_make(g, m[k]);
		if (!i) v = -search(g, depth - 1, -b + add, -a + add, ply + 1);
		else {
			int red = i > 6 && depth >= 3;
			v = -search(g, depth - 1 - red, -a - 1 + add, -a + add, ply + 1);
			if (v + add > a && !over && (red || v + add < b)) v = -search(g, depth - 1, -b + add, -a + add, ply + 1);
		}
		cn_unmake(g);
		if (over) break;
		v += add;
		if (v > best) {
			best = v;
			bi = k;
			if (!ply) {
				int j = 0;
				struct cn_move x = m[k];
				while (j < nroot - 1 && (rootm[j].from != x.from || rootm[j].to != x.to)) j++;
				memmove(rootm + 1, rootm, (size_t)j * sizeof x);
				rootm[0] = x;
			}
		}
		if (v > a) a = v;
		if (a >= b) {
			if (killer[ply][0].from != m[k].from || killer[ply][0].to != m[k].to) {
				killer[ply][1] = killer[ply][0];
				killer[ply][0] = m[k];
			}
			break;
		}
	}
	top = at;
	if (over) return 0;
	if (t && (!t->kind || t->hi != g->hi || depth >= t->depth || t->old)) {
		int s = best;
		if (s > MATE - 200) s += ply;
		else if (s < -MATE + 200) s -= ply;
		*t = (struct cn_tt){ g->hi, (int16_t)s, m[bi].from, m[bi].to, (uint8_t)depth, (uint8_t)(best >= b ? 2 : best > a0 ? 1 : 3), 0, 0 };
	}
	return best;
}
static uint32_t rnd(uint32_t *s)
{
	if (!*s) *s = 0x1234567;
	*s ^= *s << 13;
	*s ^= *s >> 17;
	*s ^= *s << 5;
	return *s;
}
int cn_think(struct cn_game *g, const struct cn_ask *q, struct cn_answer *r)
{
	uint32_t rng = q->rng;
	int win;
	memset(r, 0, sizeof *r);
	tables(g->rules);
	nroot = g->base + g->ply >= 2 * CN_LAST || cn_state(g, &win) ? 0 : cn_legal(g, rootm);
	if (!nroot) return 0;
	memset(killer, 0, sizeof killer);
	for (int i = 0; i < CN_CELLS; i++) nudge[i] = q->noise ? (int16_t)((rnd(&rng) >> 8) % (uint32_t)(q->noise + 1)) : 0;
	T = q->bits ? q->tt : 0;
	tmask = T ? ((uint32_t)1 << q->bits) - 1 : 0;
	if (T) for (uint32_t i = 0; i <= tmask; i++) T[i].kind = 0;     /* (a position's worth goes with the move's number) */
	nodes = 0;
	budget = q->nodes ? q->nodes : 0xFFFFFFFFu;
	halt = q->stop;
	over = 0;
	top = 0;
	int max = q->depth && q->depth < PLY ? q->depth : PLY - 1;
	for (int d = 1; d <= max; d++) {
		int v = search(g, d, -INF, INF, 0);
		if (over) break;
		r->depth = d;
		r->score = v;
		if (nroot == 1 || (v < 0 ? -v : v) >= MATE - d) break;
		if (nodes > budget - (budget >> 2)) break;      /* the next depth would not end */
	}
	if (halt && *halt) return 0;
	r->m = rootm[0];
	r->nodes = nodes;
	return 1;
}
