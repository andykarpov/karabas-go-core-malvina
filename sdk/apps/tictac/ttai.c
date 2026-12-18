/* Malvina OS (О21.9): noughts and crosses — the computer (ttcore.h): iterative deepening, alpha-beta, a table of
 * positions; fields as bits. Plain and vanishing: only the ends have a value; nine fields: the open lines of every field
 * and of the fields themselves. No division, no multiplication in the search but by small tables. */
#include <string.h>
#include "ttcore.h"

#define MATE 30000
#define INF 32000
#define PLY 60
static const uint8_t LINE[8][3] = { { 0, 1, 2 }, { 3, 4, 5 }, { 6, 7, 8 }, { 0, 3, 6 }, { 1, 4, 7 }, { 2, 5, 8 }, { 0, 4, 8 }, { 2, 4, 6 } };
static const uint16_t P3[9] = { 1, 3, 9, 27, 81, 243, 729, 2187, 6561 };
static const uint8_t WT[9] = { 3, 2, 3, 2, 4, 2, 3, 2, 3 };      /* a square's weight: a field's too */
static uint8_t wins[512];               /* these squares hold a three */
static int8_t fv[19683];                /* a field by its base 3 code: the crosses' lines less the noughts'; 127 not looked at */
static uint32_t key[2][TT_CELLS][2];
static uint8_t F[TT_CELLS], Q[TT_CELLS];        /* a move's field, square */

static struct pos {
	uint16_t bit[9][2], code[9];
	uint16_t won[2], shut;              /* fields: a side's; closed */
	int16_t sum, meta;                  /* the fields' value, the fields' own lines (the crosses' view) */
	int8_t next;
	uint8_t side;
	uint32_t lo, hi;
} P;
static uint8_t hist[TT_LONG_AT + 4];
static int n, kind;                     /* moves made; the rules */
static struct tt_tt *T;
static uint32_t tmask, nodes, budget;
static const volatile int *halt;
static int over;
static uint8_t cand[PLY + 1][TT_CELLS];
static int16_t nudge[TT_CELLS];

static void tables(void)
{
	static int made;
	if (made) return;
	made = 1;
	for (int b = 0; b < 512; b++)
		for (int k = 0; k < 8; k++) { int l = 1 << LINE[k][0] | 1 << LINE[k][1] | 1 << LINE[k][2]; if ((b & l) == l) wins[b] = 1; }
	memset(fv, 127, sizeof fv);
	uint32_t s = 0x2545F491;
	for (int i = 0; i < TT_CELLS * 4; i++) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; key[i & 1][i >> 2][i >> 1 & 1] = s; }
	for (int m = 0; m < TT_CELLS; m++) { F[m] = (uint8_t)(m / 9); Q[m] = (uint8_t)(m % 9); }
}
static int field(int f)                 /* an open field's value */
{
	int c = P.code[f];
	if (fv[c] != 127) return fv[c];
	int v = 0, x = P.bit[f][0], o = P.bit[f][1];
	static const int8_t by[4] = { 0, 1, 6, 0 };
	for (int k = 0; k < 8; k++) {
		int a = 0, z = 0;
		for (int i = 0; i < 3; i++) { a += x >> LINE[k][i] & 1; z += o >> LINE[k][i] & 1; }
		if (!z) v += by[a]; else if (!a) v -= by[z];
	}
	if (x & 16) v += 2;
	if (o & 16) v -= 2;
	return fv[c] = (int8_t)v;
}
static void meta(void)                  /* a field was closed: the lines of fields */
{
	static const int16_t by[4] = { 0, 60, 260, 0 };
	int v = 0, none = P.shut & ~(P.won[0] | P.won[1]);
	for (int f = 0; f < 9; f++) { if (P.won[0] >> f & 1) v += 10 * WT[f]; else if (P.won[1] >> f & 1) v -= 10 * WT[f]; }
	for (int k = 0; k < 8; k++) {
		int a = 0, z = 0, d = 0;
		for (int i = 0; i < 3; i++) { int f = LINE[k][i]; a += P.won[0] >> f & 1; z += P.won[1] >> f & 1; d += none >> f & 1; }
		if (d) continue;
		if (!z) v += by[a]; else if (!a) v -= by[z];
	}
	P.meta = (int16_t)v;
}
enum { ON, WON, DRAWN };
static int put(int m)                   /* the side's move: WON, it won by it */
{
	int s = P.side, f = F[m], q = Q[m];
	hist[n++] = (uint8_t)m;
	P.side ^= 1;
	if (kind == TT_NINE) {
		int w = WT[f], v = field(f);
		P.bit[f][s] |= (uint16_t)(1 << q);
		P.code[f] = (uint16_t)(P.code[f] + (s ? P3[q] + P3[q] : P3[q]));
		P.lo ^= key[s][m][0];
		P.hi ^= key[s][m][1];
		if (wins[P.bit[f][s]]) {
			P.won[s] |= (uint16_t)(1 << f);
			P.shut |= (uint16_t)(1 << f);
			P.sum = (int16_t)(P.sum - w * v);
			if (wins[P.won[s]]) return WON;
			meta();
		} else if ((P.bit[f][0] | P.bit[f][1]) == 511) {
			P.shut |= (uint16_t)(1 << f);
			P.sum = (int16_t)(P.sum - w * v);
			meta();
		} else P.sum = (int16_t)(P.sum + w * (field(f) - v));
		P.next = (int8_t)(P.shut >> q & 1 ? -1 : q);
		return P.shut == 511 ? DRAWN : ON;
	}
	if (kind == TT_VANISH && n > 6) P.bit[0][s] &= (uint16_t)~(1 << hist[n - 7]);
	P.bit[0][s] |= (uint16_t)(1 << q);
	if (wins[P.bit[0][s]]) return WON;
	if (kind == TT_VANISH) return n >= TT_LONG_AT ? DRAWN : ON;
	return (P.bit[0][0] | P.bit[0][1]) == 511 ? DRAWN : ON;
}
struct keep { uint16_t bit[2], code, won[2], shut; int16_t sum, meta; int8_t next; uint32_t lo, hi; };
static inline void hold(struct keep *k, int f)
{
	k->bit[0] = P.bit[f][0]; k->bit[1] = P.bit[f][1]; k->code = P.code[f];
	k->won[0] = P.won[0]; k->won[1] = P.won[1]; k->shut = P.shut;
	k->sum = P.sum; k->meta = P.meta; k->next = P.next; k->lo = P.lo; k->hi = P.hi;
}
static inline void back(const struct keep *k, int f)
{
	P.bit[f][0] = k->bit[0]; P.bit[f][1] = k->bit[1]; P.code[f] = k->code;
	P.won[0] = k->won[0]; P.won[1] = k->won[1]; P.shut = k->shut;
	P.sum = k->sum; P.meta = k->meta; P.next = k->next; P.lo = k->lo; P.hi = k->hi;
	P.side ^= 1;
	n--;
}
static int value(void)                  /* the side to move's view */
{
	if (kind != TT_NINE) return 0;
	int v = P.sum + P.meta;
	if (P.side) v = -v;
	return P.next < 0 ? v + 15 : v;
}
static int gen(uint8_t *m)              /* the moves, those that close or save a field first */
{
	int16_t v[TT_CELLS];
	int k = 0, s = P.side;
	for (int f = 0; f < (kind == TT_NINE ? 9 : 1); f++) {
		if (kind == TT_NINE && (P.next < 0 ? P.shut >> f & 1 : f != P.next)) continue;
		int a = P.bit[f][s], z = P.bit[f][s ^ 1], busy = a | z, at = f * 9;
		for (int q = 0; q < 9; q++) {
			if (busy >> q & 1) continue;
			int x = WT[q], b = 1 << q, i = k++;
			if (wins[a | b]) x += 64;
			else if (wins[z | b]) x += 32;
			if (kind == TT_NINE && P.shut >> q & 1) x -= 8;         /* the other goes anywhere */
			for (; i && v[i - 1] < x; i--) { v[i] = v[i - 1]; m[i] = m[i - 1]; }
			v[i] = (int16_t)x;
			m[i] = (uint8_t)(at + q);
		}
	}
	return k;
}
static void key_of(uint32_t *lo, uint32_t *hi)
{
	if (kind == TT_NINE) { *lo = P.lo ^ (uint32_t)(P.next + 1) * 0x10001u; *hi = P.hi ^ (uint32_t)P.side << 31; return; }
	uint32_t k = 0;
	if (kind == TT_PLAIN) k = (uint32_t)P.bit[0][0] << 9 | P.bit[0][1];
	else for (int i = n > 6 ? n - 6 : 0; i < n; i++) k = k << 4 | (uint32_t)(hist[i] + 1);  /* by age: the mover's and the other's in turn */
	*hi = k;
	*lo = k ^ k >> 5 ^ k >> 11 ^ k >> 17;
}
static int search(int depth, int a, int z, int ply)
{
	if (++nodes >= budget) over = 1;
	else if (!(nodes & 63) && halt && *halt) over = 1;
	if (over) return 0;
	if (depth <= 0 || ply >= PLY) return value();
	struct tt_tt *t = 0;
	uint32_t lo = 0, hi = 0;
	int hint = -1;
	if (T) {
		key_of(&lo, &hi);
		t = &T[lo & tmask];
		if (t->kind && t->lo == lo && t->hi == hi) {
			hint = t->move;
			if (ply && t->depth >= depth) {
				int v = t->score;
				if (v > MATE - 2000) v -= ply * 8;
				else if (v < -MATE + 2000) v += ply * 8;
				if (t->kind == 1 || (t->kind == 2 && v >= z) || (t->kind == 3 && v <= a)) return v;
			}
		}
	}
	uint8_t *m = cand[ply];
	int k = gen(m), a0 = a, best = -INF, bm = 0;
	if (hint >= 0) for (int i = 1; i < k; i++) if (m[i] == hint) { memmove(m + 1, m, (size_t)i); m[0] = (uint8_t)hint; break; }
	for (int i = 0; i < k; i++) {
		int q = m[i], v, add = ply ? 0 : nudge[q];
		struct keep was;
		hold(&was, F[q]);
		int st = put(q);
		if (st == WON) v = MATE - ply * 8;
		else if (st == DRAWN) v = 0;
		else if (best == -INF) v = -search(depth - 1, -z + add, -a + add, ply + 1);
		else {
			v = -search(depth - 1, -a - 1 + add, -a + add, ply + 1);
			if (v + add > a && v + add < z && !over) v = -search(depth - 1, -z + add, -a + add, ply + 1);
		}
		back(&was, F[q]);
		if (over) return 0;
		v += add;
		if (v > best) { best = v; bm = q; }
		if (v > a) a = v;
		if (a >= z) break;
	}
	if (t) {
		int v = best;
		if (v > MATE - 2000) v += ply * 8;
		else if (v < -MATE + 2000) v -= ply * 8;
		*t = (struct tt_tt){ lo, hi, (int16_t)v, (uint8_t)bm, (uint8_t)depth, (uint8_t)(best >= z ? 2 : best > a0 ? 1 : 3), { 0, 0, 0 } };
	}
	if (!ply) cand[PLY][0] = (uint8_t)bm;
	return best;
}
static uint32_t rnd(uint32_t *s)
{
	if (!*s) *s = 0x1234567;
	*s ^= *s << 13;
	*s ^= *s >> 17;
	*s ^= *s << 5;
	return *s >> 8;
}
int tt_think(const struct tt_game *g, const struct tt_ask *q, struct tt_answer *r)
{
	uint32_t rng = q->rng;
	int win;
	memset(r, 0, sizeof *r);
	if (tt_state(g, &win)) return 0;
	tables();
	memset(&P, 0, sizeof P);
	P.next = -1;
	n = 0;
	kind = g->rules;
	for (int32_t i = 0; i < g->ply; i++) put(g->log[i]);
	for (int i = 0; i < TT_CELLS; i++) nudge[i] = q->noise ? (int16_t)(rnd(&rng) % (uint32_t)(q->noise + 1)) : 0;
	if (!n && kind != TT_VANISH) {      /* the first move: any of the nine is as good; the nine fields: in the middle one */
		r->m = (kind == TT_NINE ? 36 : 0) + (int)(rnd(&rng) % 9);
		return 1;
	}
	nodes = 0;
	halt = q->stop;
	over = 0;
	budget = q->nodes ? q->nodes : 0xFFFFFFFFu;
	T = q->bits ? q->tt : 0;
	tmask = T ? ((uint32_t)1 << q->bits) - 1 : 0;
	if (T) for (uint32_t i = 0; i <= tmask; i++) T[i].kind = 0;
	int left = (kind == TT_PLAIN ? 9 : kind == TT_NINE ? TT_CELLS : TT_LONG_AT) - n, max = q->depth && q->depth < PLY ? q->depth : PLY - 1;
	if (max > left) max = left;
	gen(cand[0]);
	r->m = cand[0][0];
	for (int d = 1; d <= max; d++) {
		int v = search(d, -INF, INF, 0);
		if (over) break;
		r->m = cand[PLY][0];
		r->depth = d;
		r->score = v;
		if ((v < 0 ? -v : v) >= MATE - 2000) break;
		if (nodes > budget - (budget >> 2)) break;      /* the next depth would not end */
	}
	if (halt && *halt) return 0;
	r->nodes = nodes;
	return 1;
}
