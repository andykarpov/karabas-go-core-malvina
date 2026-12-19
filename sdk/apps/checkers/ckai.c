/* Malvina OS (О21.5): checkers — the computer (ckcore.h): iterative deepening, alpha-beta with a table of positions;
 * takes are never cut off at the depth's end, a forced move costs no depth. One search at a time. */
#include <string.h>
#include "ckcore.h"

#define INF 30000
#define MATE 29000                      /* minus the plies to it */
#define PLY 60
#define ROOM 1600                       /* every ply's moves on one stack */

static struct ck_move pool[ROOM];
static int16_t val[ROOM];
static int32_t top;
static struct { uint8_t from, to; } killer[PLY + 1][2];
static uint8_t hist[2][CK_CELLS][CK_CELLS];     /* quiet moves that cut */
static uint32_t nodes, budget;
static const volatile int *halt;
static int over, nroot;
static struct ck_tt *T;
static uint32_t tmask;
static struct ck_move rootm[CK_MOVES];  /* the best so far first */
static int16_t nudge[CK_CELLS];

int ck_eval(const struct ck_game *g)
{
	int v = g->side ? -g->val : g->val, me = g->side;
	int a = g->men[me] + g->kings[me], b = g->men[me ^ 1] + g->kings[me ^ 1];
	if (v > 60) v += (g->n == 10 ? 40 : 24) - a - b;        /* ahead: change pieces off */
	else if (v < -60) v -= (g->n == 10 ? 40 : 24) - a - b;
	if (g->rules != CK_EN && ((a == 1 && g->kings[me] && b < 4) || (b == 1 && g->kings[me ^ 1] && a < 4))) v >>= 2;   /* a flying king alone: a draw most often */
	return v + 4;
}
static int tick(void)
{
	if (++nodes >= budget) over = 1;
	else if (!(nodes & 63) && halt && *halt) over = 1;
	return over;
}
static int search(struct ck_game *g, int depth, int a, int b, int ply)
{
	if (ply && g->half >= 4) {              /* seen before: as good as a draw */
		for (int32_t i = g->ply - 2; i >= 0 && i >= g->ply - g->half; i -= 2)
			if (g->u[i].lo == g->lo && g->u[i].hi == g->hi) { nodes++; return 0; }
		if (g->half >= (g->rules == CK_RU ? 30 : g->rules == CK_INT ? 50 : 80)) { nodes++; return 0; }
	}
	if (ply && g->cls && g->few >= (g->cls == 1 ? 32 : 10)) { nodes++; return 0; }
	if (tick()) return 0;
	if (ply >= PLY || top > ROOM - CK_MOVES || g->ply >= CK_MAX) return ck_eval(g);
	if (depth <= 0 && !ck_takes(g, g->side) && (depth < -2 || !ck_takes(g, g->side ^ 1))) {
		if (!g->men[g->side] && !g->kings[g->side]) return -MATE + ply;
		return ck_eval(g);
	}
	struct ck_tt *t = 0;
	int hint = 0;
	if (T && depth > 0) {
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
	int at = top, n;
	struct ck_move *m = pool + at;
	if (ply) n = ck_legal(g, m, 0);
	else memcpy(m, rootm, (size_t)(n = nroot) * sizeof *m);
	if (!n) return -MATE + ply;
	top += n;
	for (int i = 0; i < n; i++) {
		int v;
		if (!ply) v = 1000 - i;
		else if (hint && m[i].from == t->from && m[i].to == t->to && m[i].n == t->n) v = 20000;
		else if (m[i].n) v = 10000 + m[i].n;
		else if (m[i].king) v = 9500;
		else if (killer[ply][0].from == m[i].from && killer[ply][0].to == m[i].to) v = 9000;
		else if (killer[ply][1].from == m[i].from && killer[ply][1].to == m[i].to) v = 8900;
		else v = 1000 + hist[g->side][m[i].from][m[i].to];
		val[at + i] = (int16_t)v;
	}
	int a0 = a, best = -INF, bi = 0, d = n == 1 && ply < PLY / 2 ? depth : depth - 1;
	for (int i = 0; i < n; i++) {
		int k = 0, v, add;
		for (int j = 1; j < n; j++) if (val[at + j] > val[at + k]) k = j;      /* the best left */
		val[at + k] = -1;
		add = ply ? 0 : nudge[m[k].to ^ (m[k].from & 15)];
		int red = i > 3 && depth >= 4 && !m[k].n && !m[k].king;
		ck_make(g, &m[k]);
		if (!i) v = -search(g, d, -b + add, -a + add, ply + 1);
		else {
			v = -search(g, d - red, -a - 1 + add, -a + add, ply + 1);
			if (v + add > a && !over && (red || v + add < b)) v = -search(g, d, -b + add, -a + add, ply + 1);
		}
		ck_unmake(g);
		if (over) break;
		v += add;
		if (v > best) {
			best = v;
			bi = k;
			if (!ply) {
				int j = 0;
				struct ck_move x = m[k];
				while (j < nroot - 1 && !ck_same_move(&rootm[j], &x)) j++;
				memmove(rootm + 1, rootm, (size_t)j * sizeof x);
				rootm[0] = x;
			}
		}
		if (v > a) a = v;
		if (a >= b) {
			if (!m[k].n) {
				if (killer[ply][0].from != m[k].from || killer[ply][0].to != m[k].to) {
					killer[ply][1] = killer[ply][0];
					killer[ply][0].from = m[k].from;
					killer[ply][0].to = m[k].to;
				}
				uint8_t *h = &hist[g->side][m[k].from][m[k].to];
				int x = *h + (depth > 0 ? depth * depth : 0);
				*h = (uint8_t)(x > 250 ? 250 : x);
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
		*t = (struct ck_tt){ g->hi, (int16_t)s, m[bi].from, m[bi].to, m[bi].n, (uint8_t)depth, (uint8_t)(best >= b ? 2 : best > a0 ? 1 : 3), 0 };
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
int ck_think(struct ck_game *g, const struct ck_ask *q, struct ck_answer *r)
{
	uint32_t rng = q->rng;
	memset(r, 0, sizeof *r);
	nroot = g->ply >= CK_MAX ? 0 : ck_legal(g, rootm, 0);
	if (!nroot) return 0;
	memset(killer, 0, sizeof killer);
	memset(hist, 0, sizeof hist);
	for (int i = 0; i < CK_CELLS; i++) nudge[i] = q->noise ? (int16_t)((rnd(&rng) >> 8) % (uint32_t)(q->noise + 1)) : 0;
	T = q->bits ? q->tt : 0;
	tmask = T ? ((uint32_t)1 << q->bits) - 1 : 0;
	if (T) for (uint32_t i = 0; i <= tmask; i++) { T[i].old = 1; if (q->noise) T[i].kind = 0; }
	nodes = 0;
	budget = q->nodes ? q->nodes : 0xFFFFFFFFu;
	halt = q->stop;
	over = 0;
	top = 0;
	int max = q->depth && q->depth < PLY / 2 ? q->depth : PLY / 2;
	for (int d = 1; d <= max; d++) {
		int v = search(g, d, -INF, INF, 0);
		if (over) break;
		r->depth = d;
		r->score = v;
		if (nroot == 1 && d >= 4) break;
		if ((v < 0 ? -v : v) >= MATE - d) break;
		if (nodes > budget - (budget >> 2)) break;      /* the next depth would not end */
	}
	if (halt && *halt) return 0;
	r->m = rootm[0];
	r->nodes = nodes;
	return 1;
}
