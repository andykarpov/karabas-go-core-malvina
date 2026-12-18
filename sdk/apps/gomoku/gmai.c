/* Malvina OS (О21.7): gomoku — the computer (gmcore.h). For every empty point and line the eight points around it are
 * kept as a 16-bit code; a table (filled as it is asked) says what a stone there would make: a five, an open four, ...
 * of each colour. A stone changes 32 codes, no line is walked. On these: iterative deepening, alpha-beta over the few
 * best points, forced answers not counted into the depth; a win by fours looked for first. One search at a time. */
#include <string.h>
#include "gmcore.h"

#define INF 30000
#define MATE 29000                      /* minus the plies to it */
#define PLY 40
#define WIDE 10                         /* the points looked at in a position */
#define FORCED 24

/* what a stone makes on a line */
enum { S_NONE, S_TWO, S_OPEN2, S_THREE, S_OPEN3, S_FOUR, S_OPEN4, S_FIVE, S_N };
static const uint8_t BEFORE[S_N] = { 0, 0, 0, S_TWO, S_OPEN2, S_THREE, S_OPEN3, 0 };     /* one stone short of it */
static const int16_t ORDER[S_N] = { 0, 8, 30, 40, 180, 220, 1600, 6000 };    /* a point's worth for the choice of moves */
static const int16_t WORTH[S_N] = { 0, 2, 6, 14, 36, 70, 250, 500 };         /* the same for the position's value */
static const int8_t DIR[4] = { 1, 16, 17, 15 };

static uint8_t shape[65536];            /* low 4 bits black's, high white's; bit 3 of either: not known yet */
static struct sum { int16_t ord[2]; uint32_t tot, cnt, pad; } ADD[128]; /* what such a byte adds: to a point's ord, to the sums */
static int shown = -1;                  /* the rules it is of */
static uint8_t b[GM_CELLS];
static uint16_t code[4][GM_CELLS];
static uint8_t sh[4][GM_CELLS];
static struct at { int16_t ord[2]; } at[GM_CELLS];      /* a point's worth for either colour; a stone's: 0 */
static struct now { uint32_t tot, cnt; } now;   /* sums over the points: WORTH (black's low half, white's high); bytes: black's open fours, white's, black's fives, white's */
#define TOT(c) ((int32_t)((c) ? now.tot >> 16 : now.tot & 0xFFFF))
#define OPEN4S(c) (now.cnt & ((c) ? 0xFF00u : 0xFFu))
#define FIVES(c) (now.cnt & ((c) ? 0xFF000000u : 0xFF0000u))
static struct was { uint16_t *code; uint8_t *sh; struct at *at; struct at o; uint16_t c; uint8_t s, full; } log_[(PLY + 4) * 36], *lp = log_; /* to take a stone back: what it changed */
static struct now nows[PLY + 4], *np = nows;
static uint16_t BIT[2][2][4];           /* a colour's stone in the code: behind, ahead; 1 .. 4 points off */
static uint32_t key[2][GM_CELLS][2], lo, hi;
static int rules, stones;
static uint8_t rows[20], cols[20];      /* stones a row, a column (from 2): the points near stones only are looked at */

static uint32_t nodes, budget;
static const volatile int *halt;
static int over, nroot;
static struct gm_tt *T;
static uint32_t tmask;
static uint8_t rootm[GM_MAX];
static int16_t nudge[GM_CELLS];
static uint8_t cand[PLY + 2][FORCED];

static int make_shape(uint32_t k, int c)        /* the window's shape for colour c: its own table over the window with one stone more */
{
	int own = c + 1, n = 1, i, best = 0, f5 = 0, s = c ? 4 : 0, exact = rules == GM_EXACT || (rules == GM_RENJU && !c);
	for (i = 0; i < 8 && (int)(k >> i & 3) == own; i += 2) n++;
	for (i = 8; i < 16 && (int)(k >> i & 3) == own; i += 2) n++;
	if (n == 5 || (n > 5 && !exact)) best = S_FIVE;
	else if (n < 5)
		for (i = 0; i < 16; i += 2) {
			if (k >> i & 3) continue;
			uint32_t k2 = k | (uint32_t)own << i;
			int t = shape[k2] >> s & 15;
			if (t & 8) t = make_shape(k2, c);
			if (t == S_FIVE) f5++;
			else if (BEFORE[t] > best) best = BEFORE[t];
		}
	if (best != S_FIVE && f5) best = f5 > 1 ? S_OPEN4 : S_FOUR;
	shape[k] = (uint8_t)((shape[k] & (c ? 15 : 0xF0)) | best << s);
	return best;
}
static int shape_of(uint32_t k)
{
	if (shape[k] & 8) make_shape(k, 0);
	if (shape[k] & 0x80) make_shape(k, 1);
	return shape[k];
}
static void put(int q, int c)           /* a stone: the codes of the points that see it, what changes by them */
{
	struct was *l = lp;
	struct now n = now;
	*np++ = now;
	l->at = at + q;                     /* the point itself: no worth any more */
	l->o = at[q];
	l++->full = 2;
	at[q].ord[0] = at[q].ord[1] = 0;
	for (int k = 0; k < 4; k++) { const struct sum *a = ADD + sh[k][q]; n.tot -= a->tot; n.cnt -= a->cnt; }
	b[q] = (uint8_t)(c + 1);
	rows[(q >> 4) + 1]++;
	cols[(q & 15) + 1]++;
	stones++;
	for (int k = 0; k < 4; k++) {
		int d = DIR[k];
		for (int s = 0; s < 2; s++, d = -d) {
			const uint8_t *bp = b + q;
			uint16_t *cp = code[k] + q;
			uint8_t *hp = sh[k] + q;
			struct at *ap = at + q;
			const uint16_t *bit = BIT[c][s], *end = bit + 4;
			do {
				bp += d; cp += d; hp += d; ap += d;
				if (*bp == 4) break;
				l->code = cp;
				l->c = *cp;
				l->full = 0;
				uint16_t x = *cp ^= *bit;
				if (!*bp) {
					uint8_t t = shape[x], o = *hp;
					if (t & 0x88) t = (uint8_t)shape_of(x);
					if (t != o) {
						const struct sum *a = ADD + t, *z = ADD + o;
						l->full = 1;
						l->sh = hp; l->s = o; l->at = ap; l->o = *ap;
						*hp = t;
						ap->ord[0] = (int16_t)(ap->ord[0] + a->ord[0] - z->ord[0]);
						ap->ord[1] = (int16_t)(ap->ord[1] + a->ord[1] - z->ord[1]);
						n.tot += a->tot - z->tot;
						n.cnt += a->cnt - z->cnt;
					}
				}
				l++;
			} while (++bit < end);
		}
	}
	now = n;
	lp = l;
	lo ^= key[c][q][0];
	hi ^= key[c][q][1];
}
static void take(int q, int c)          /* the last stone put, back */
{
	struct was *l = lp;
	for (;;) {                          /* (a stone changes a point once at most) */
		l--;
		if (l->full == 2) break;
		*l->code = l->c;
		if (l->full) { *l->sh = l->s; *l->at = l->o; }
	}
	*l->at = l->o;
	lp = l;
	now = *--np;
	b[q] = 0;
	rows[(q >> 4) + 1]--;
	cols[(q & 15) + 1]--;
	stones--;
	lo ^= key[c][q][0];
	hi ^= key[c][q][1];
}
static void setup(const struct gm_game *g)
{
	if (!key[0][0][0]) {
		uint32_t s = 0x2545F491;
		for (int i = 0; i < 4 * GM_CELLS; i++) {
			s ^= s << 13; s ^= s >> 17; s ^= s << 5;
			key[i & 1][i >> 2][i >> 1 & 1] = s;
		}
		for (int t = 0; t < 128; t++) {
			int x = t & 15, y = t >> 4;
			if (x >= S_N) continue;
			ADD[t] = (struct sum){ { ORDER[x], ORDER[y] }, (uint32_t)WORTH[y] << 16 | (uint32_t)WORTH[x],
				(uint32_t)(x == S_OPEN4) | (uint32_t)(y == S_OPEN4) << 8 | (uint32_t)(x == S_FIVE) << 16 | (uint32_t)(y == S_FIVE) << 24, 0 };
		}
		for (int c = 0; c < 2; c++) for (int i = 0; i < 4; i++) { BIT[c][0][i] = (uint16_t)((c + 1) << 2 * i); BIT[c][1][i] = (uint16_t)((c + 1) << (8 + 2 * i)); }
	}
	if (shown != g->rules) { shown = g->rules; memset(shape, 0xFF, sizeof shape); }
	rules = g->rules;
	memcpy(b, g->b, sizeof b);
	memset(at, 0, sizeof at);
	memset(rows, 0, sizeof rows);
	memset(cols, 0, sizeof cols);
	now.tot = now.cnt = 0;
	lp = log_;
	np = nows;
	lo = hi = 0;
	stones = 0;
	for (int q = 17; q < 256; q++) {
		if (b[q] == 4) continue;
		if (b[q]) { int c = b[q] - 1; lo ^= key[c][q][0]; hi ^= key[c][q][1]; rows[(q >> 4) + 1]++; cols[(q & 15) + 1]++; stones++; }
		for (int k = 0; k < 4; k++) {
			uint32_t x = 0;
			for (int s = 0; s < 2; s++) {
				int d = s ? DIR[k] : -DIR[k], i = 0, p = q + d;
				for (; i < 8 && b[p] != 4; i += 2, p += d) x |= (uint32_t)b[p] << (8 * s + i);
				for (; i < 8; i += 2) x |= (uint32_t)3 << (8 * s + i);
			}
			code[k][q] = (uint16_t)x;
			if (b[q]) continue;
			const struct sum *a = ADD + (sh[k][q] = (uint8_t)shape_of(x));
			at[q].ord[0] = (int16_t)(at[q].ord[0] + a->ord[0]);
			at[q].ord[1] = (int16_t)(at[q].ord[1] + a->ord[1]);
			now.tot += a->tot;
			now.cnt += a->cnt;
		}
	}
}
static int value(int s)                 /* the side to move's view */
{
	int v = (int)(TOT(s) + (TOT(s) >> 2) + (TOT(s) >> 3) - TOT(s ^ 1));
	return v > 20000 ? 20000 : v < -20000 ? -20000 : v;
}
int gm_eval(const struct gm_game *g) { setup(g); return value(g->side); }

static int black_may(int q, int s) { return rules != GM_RENJU || s || !gm_ban(b, q); }
static int has(int q, int s, int a, int z)      /* a stone of s at q makes such a shape on a line */
{
	for (int k = 0; k < 4; k++) { int t = s ? sh[k][q] >> 4 : sh[k][q] & 15; if (t == a || t == z) return 1; }
	return 0;
}
static int r0, r1, f0, f1;              /* the points two from a stone or nearer are inside */
static void near(void)
{
	for (r0 = 1; r0 < GM_N && !(rows[r0 - 1] | rows[r0] | rows[r0 + 1] | rows[r0 + 2] | rows[r0 + 3]); r0++) ;
	for (r1 = GM_N; r1 > r0 && !(rows[r1 - 1] | rows[r1] | rows[r1 + 1] | rows[r1 + 2] | rows[r1 + 3]); r1--) ;
	for (f0 = 1; f0 < GM_N && !(cols[f0 - 1] | cols[f0] | cols[f0 + 1] | cols[f0 + 2] | cols[f0 + 3]); f0++) ;
	for (f1 = GM_N; f1 > f0 && !(cols[f1 - 1] | cols[f1] | cols[f1 + 1] | cols[f1 + 2] | cols[f1 + 3]); f1--) ;
}
static int five_points(int c, uint8_t *out)     /* where colour c makes its five: up to 2 of them */
{
	int n = 0;
	near();
	for (int r = r0 * 16; r <= r1 * 16; r += 16) {
		const int16_t *o = &at[r + f0].ord[c];
		for (int q = r + f0; q <= r + f1; q++, o += 2)
			if (*o >= ORDER[S_FIVE] && has(q, c, S_FIVE, S_FIVE)) {         /* (a sixth stone out of the window: there was a five already) */
				out[n++] = (uint8_t)q;
				if (n == 2) return n;
			}
	}
	return n;
}
static int best_of(int s, uint8_t *out, int room, int threat)   /* the best points for the side s, the best first; threat: those that make or stop a four only */
{
	int16_t v[FORCED], low = 0;
	int n = 0;
	near();
	for (int r = r0 * 16; r <= r1 * 16; r += 16) {
		const struct at *p = at + r + f0;
		for (int q = r + f0; q <= r + f1; q++, p++) {
			int16_t x = p->ord[s], y = p->ord[s ^ 1];
			if (threat && x < ORDER[S_FOUR] && y < ORDER[S_FOUR]) continue;
			x = (int16_t)(x + y - (y >> 3));
			if (x <= low) continue;
			int i = n < room ? n++ : n - 1;
			for (; i && v[i - 1] < x; i--) { v[i] = v[i - 1]; out[i] = out[i - 1]; }
			v[i] = x;
			out[i] = (uint8_t)q;
			if (n == room) low = v[n - 1];
		}
	}
	return n;
}
static int tick(void)
{
	if (++nodes >= budget) over = 1;
	else if (!(nodes & 63) && halt && *halt) over = 1;
	return over;
}
static int fours(int s, int depth, int ply, int *first)     /* a win by fours alone: 1, its first move */
{
	uint8_t pt[2], m[FORCED];
	if (tick() || ply > PLY - 4) return 0;
	if (FIVES(s) && five_points(s, pt)) { *first = pt[0]; return 1; }
	int must = 0;
	if (FIVES(s ^ 1)) {               /* the other threatens five: only a four made there */
		int k = five_points(s ^ 1, pt);
		if (k > 1) return 0;
		if (k) must = pt[0];
	}
	if (!depth) return 0;
	int n = 0;
	if (must) { if (has(must, s, S_FOUR, S_OPEN4)) m[n++] = (uint8_t)must; }
	else {
		near();
		for (int r = r0 * 16; r <= r1 * 16; r += 16)
			for (int q = r + f0; q <= r + f1 && n < FORCED; q++)
				if (at[q].ord[s] >= ORDER[S_FOUR] && has(q, s, S_FOUR, S_OPEN4)) m[n++] = (uint8_t)q;
	}
	for (int i = 0; i < n && !over; i++) {
		int q = m[i], win = 0, dummy;
		if (!black_may(q, s)) continue;
		put(q, s);
		int k = five_points(s, pt);
		if (k > 1 || (k && !black_may(pt[0], s ^ 1))) win = 1;
		else if (k) {
			int d = pt[0];
			if (!(FIVES(s ^ 1) && gm_wins(b, rules, d, s ^ 1))) {
				put(d, s ^ 1);
				win = fours(s, depth - 1, ply + 2, &dummy);
				take(d, s ^ 1);
			}
		}
		take(q, s);
		if (win && !over) { *first = q; return 1; }
	}
	return 0;
}
static int search(int s, int depth, int a, int z, int ply)
{
	uint8_t *m = cand[ply], pt[2];
	int n = 0, forced = 0, o = s ^ 1;
	if (tick()) return 0;
	if (FIVES(s) && five_points(s, pt)) {
		if (!ply) rootm[0] = pt[0];
		return MATE - ply - 1;
	}
	if (stones >= GM_MAX) return 0;
	if (FIVES(o) && (n = five_points(o, pt))) {
		if (!black_may(pt[0], s) || (n > 1 && ply)) return -MATE + ply + 2;
		m[0] = pt[0];
		n = forced = 1;
	} else {
		if (ply && OPEN4S(s) && rules == GM_FREE) return MATE - ply - 3;
		if (depth <= 0) return value(s);
	}
	if (ply >= PLY) return value(s);
	struct gm_tt *t = 0;
	int hint = 0;
	if (T) {
		t = &T[(lo ^ (uint32_t)s) & tmask];
		if (t->kind && t->hi == (hi ^ (uint32_t)s << 31)) {
			hint = t->move;
			if (ply && t->depth >= depth) {
				int v = t->score;
				if (v > MATE - 300) v -= ply;
				else if (v < -MATE + 300) v += ply;
				if (t->kind == 1 || (t->kind == 2 && v >= z) || (t->kind == 3 && v <= a)) return v;
			}
		}
	}
	if (!forced) {
		int threat = OPEN4S(o) > 0;
		if (!ply) { n = nroot; m = rootm; }
		else if (!(n = best_of(s, m, threat ? FORCED : WIDE, threat))) {
			/* nothing near: a full corner of the board; any point */
			for (int q = 17; q < 256 && !n; q++) if (!b[q] && black_may(q, s)) m[n++] = (uint8_t)q;
			if (!n) return 0;
		}
	}
	if (hint && ply) for (int i = 1; i < n; i++) if (m[i] == hint) { memmove(m + 1, m, (size_t)i); m[0] = (uint8_t)hint; break; }
	int a0 = a, best = -INF, bm = 0;
	for (int i = 0; i < n; i++) {
		int q = m[i], v, add = ply ? 0 : nudge[q];
		if (!forced && !black_may(q, s)) continue;
		put(q, s);
		if (best == -INF) v = -search(o, depth - !forced, -z + add, -a + add, ply + 1);
		else {
			v = -search(o, depth - !forced, -a - 1 + add, -a + add, ply + 1);
			if (v + add > a && v + add < z && !over) v = -search(o, depth - !forced, -z + add, -a + add, ply + 1);
		}
		take(q, s);
		if (over) return 0;
		v += add;
		if (v > best) {
			best = v;
			bm = q;
			if (!ply) { memmove(rootm + 1, rootm, (size_t)i); rootm[0] = (uint8_t)q; }
		}
		if (v > a) a = v;
		if (a >= z) break;
	}
	if (best == -INF) return value(s);      /* (renju: every point looked at is forbidden) */
	if (t && (!t->kind || t->hi != (hi ^ (uint32_t)s << 31) || depth >= t->depth)) {
		int v = best;
		if (v > MATE - 300) v += ply;
		else if (v < -MATE + 300) v -= ply;
		*t = (struct gm_tt){ hi ^ (uint32_t)s << 31, (int16_t)v, (uint8_t)bm, (uint8_t)(depth < 0 ? 0 : depth), (uint8_t)(best >= z ? 2 : best > a0 ? 1 : 3), { 0, 0, 0 } };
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
int gm_think(struct gm_game *g, const struct gm_ask *q, struct gm_answer *r)
{
	uint32_t rng = q->rng;
	int win, s = g->side, first;
	memset(r, 0, sizeof *r);
	if (gm_state(g, &win)) return 0;
	setup(g);
	nodes = 0;
	halt = q->stop;
	over = 0;
	if (!stones) { r->m = gm_cell(7, 7); return 1; }
	budget = q->nodes ? q->nodes : 0xFFFFFFFFu;
	if (q->fours) {
		uint32_t all = budget;
		budget = all >> 2;
		if (fours(s, q->fours, 0, &first)) { r->m = first; r->score = MATE - 9; r->nodes = nodes; return 1; }
		if (halt && *halt) return 0;
		over = 0;
		budget = all;
	}
	for (int i = 0; i < GM_CELLS; i++) nudge[i] = q->noise ? (int16_t)((rnd(&rng) >> 8) % (uint32_t)(q->noise + 1)) : 0;
	T = q->bits ? q->tt : 0;
	tmask = T ? ((uint32_t)1 << q->bits) - 1 : 0;
	if (T) for (uint32_t i = 0; i <= tmask; i++) T[i].kind = 0;
	nroot = best_of(s, rootm, FORCED, 0);
	int k = 0;
	for (int i = 0; i < nroot; i++) if (black_may(rootm[i], s)) rootm[k++] = rootm[i];
	nroot = k;
	for (int p = 17; p < 256 && !nroot; p++) if (!b[p] && black_may(p, s)) rootm[nroot++] = (uint8_t)p;
	int max = q->depth && q->depth < PLY ? q->depth : PLY - 1;
	for (int d = 1; d <= max; d++) {
		int v = search(s, d, -INF, INF, 0);
		if (over) break;
		r->depth = d;
		r->score = v;
		if (nroot == 1 || (v < 0 ? -v : v) >= MATE - 300) break;
		if (nodes > budget - (budget >> 2)) break;      /* the next depth would not end */
	}
	if (halt && *halt) return 0;
	r->m = rootm[0];
	r->nodes = nodes;
	return 1;
}
