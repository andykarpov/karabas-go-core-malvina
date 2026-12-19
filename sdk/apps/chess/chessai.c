/* Malvina OS (О21.4): chess — the computer (chesscore.h): iterative deepening, alpha-beta with a table of positions, the
 * null move, late moves shallower, captures to the end; a small opening book of our own. One search at a time. */
#include <string.h>
#include "chesscore.h"
#include "chessint.h"

#define INF 30000
#define MATE 29000                      /* minus the plies to it */
#define ROOM (CH_PLY * 48 + CH_MOVES)   /* every ply's moves on one stack (a full one: the search goes no deeper) */

struct cand { struct ch_move m; int16_t v; };
static struct cand list[ROOM];
static int32_t top;
static struct ch_move killer[CH_PLY + 1][2];
static uint8_t hist[2][8][128];         /* quiet moves that cut, by piece and target */
static uint32_t nodes, budget;
static const volatile int *halt;
static int over;
static struct ch_tt *T;
static uint32_t tmask;
static struct ch_move best0;            /* the root's best so far */
static int bestv;
static int16_t nudge[CH_MOVES];
static struct ch_move rootm[CH_MOVES];
static int nroot;

/* ---------------------------------------------------------------- the value of a position */
struct pawns { uint32_t key; int16_t mg, eg; uint8_t f[2]; uint8_t ok, pad; };
static struct pawns ptab[256];

static const uint8_t PASSED[8] = { 0, 4, 8, 18, 36, 64, 100, 0 };
static const struct pawns *pawns(const struct ch_game *g)
{
	struct pawns *p = &ptab[g->pk & 255];
	if (p->ok && p->key == g->pk) return p;
	uint8_t lo[2][10], hi[2][10], cnt[2][10];   /* by file + 1: the rearmost, the foremost (own view), how many */
	memset(lo, 9, sizeof lo);
	memset(hi, 0, sizeof hi);
	memset(cnt, 0, sizeof cnt);
	for (int w = 0; w < 2; w++)
		for (int i = 1; i < g->n[w]; i++) {
			int s = g->sq[w][i];
			if ((g->b[s] & 7) != CH_P) continue;
			int f = (s & 7) + 1, r = w ? 7 - (s >> 4) : s >> 4;
			if (r < lo[w][f]) lo[w][f] = (uint8_t)r;
			if (r > hi[w][f]) hi[w][f] = (uint8_t)r;
			cnt[w][f]++;
		}
	int mg = 0, eg = 0;
	for (int w = 0; w < 2; w++) {
		int m = 0, e = 0, files = 0;
		for (int f = 1; f <= 8; f++) {
			if (!cnt[w][f]) continue;
			files |= 1 << (f - 1);
			if (cnt[w][f] > 1) { m -= 10; e -= 18; }
			if (!cnt[w][f - 1] && !cnt[w][f + 1]) { m -= 12; e -= 12; }
			int r = hi[w][f], free = 1;   /* the foe's rearmost pawns are 7 - lo in our view */
			for (int k = f - 1; k <= f + 1; k++) if (cnt[w ^ 1][k] && 7 - lo[w ^ 1][k] > r) free = 0;
			if (free) {
				m += PASSED[r] >> 1;
				e += PASSED[r];
				if (cnt[w][f - 1] || cnt[w][f + 1]) e += PASSED[r] >> 2;
			}
		}
		p->f[w] = (uint8_t)files;
		mg += w ? -m : m;
		eg += w ? -e : e;
	}
	p->key = g->pk;
	p->mg = (int16_t)mg;
	p->eg = (int16_t)eg;
	p->ok = 1;
	return p;
}
static int edge(int s)                  /* how far from the middle: 0..6 */
{
	int f = s & 7, r = s >> 4;
	return (f < 4 ? 3 - f : f - 4) + (r < 4 ? 3 - r : r - 4);
}
static int apart(int a, int b)
{
	int f = (a & 7) - (b & 7), r = (a >> 4) - (b >> 4);
	return (f < 0 ? -f : f) + (r < 0 ? -r : r);
}
int ch_eval(struct ch_game *g)
{
	const struct pawns *p = pawns(g);
	int mg = g->mg + p->mg, eg = g->eg + p->eg, nofoe = g->pk == 0;
	for (int w = 0; w < 2; w++) {
		int m = 0, e = 0, nb = 0, me = p->f[w], foe = p->f[w ^ 1];
		for (int i = 1; i < g->n[w]; i++) {
			int s = g->sq[w][i], t = g->b[s] & 7;
			if (t == CH_B) nb++;
			else if (t == CH_R) {
				int bit = 1 << (s & 7);
				if (!(me & bit)) { m += foe & bit ? 10 : 22; e += 8; }
			}
		}
		if (nb > 1) { m += 24; e += 40; }
		if (g->men[w ^ 1] > 4) {        /* the king's pawns: a file without one is open to the foe */
			int f = g->sq[w][0] & 7, k = (7 << f >> 1) & 0xFF, gone = k & ~me;
			while (gone) { m -= foe & gone & -gone ? 12 : 20; gone &= gone - 1; }
		}
		if (nofoe && g->n[w ^ 1] == 1 && g->men[w]) {   /* a bare king: to the edge, our king near */
			int a = g->sq[w][0], b = g->sq[w ^ 1][0];
			e += edge(b) * 12 + (14 - apart(a, b)) * 6;
		}
		mg += w ? -m : m;
		eg += w ? -e : e;
	}
	int ph = g->men[0] + g->men[1];     /* 24 at the start */
	if (ph > 24) ph = 24;
	ph += ph >> 2;                      /* 0..30 */
	if (g->side) { mg = -mg; eg = -eg; }   /* before the shifts: both sides round alike */
	int v = ((int32_t)(int16_t)mg * (int16_t)ph + (int32_t)(int16_t)eg * (int16_t)(30 - ph)) >> 5;
	v += v >> 4;                        /* / 30, near enough */
	return v + 8;
}

/* ---------------------------------------------------------------- the search */
static int same(struct ch_move a, struct ch_move b) { return a.from == b.from && a.to == b.to && a.prom == b.prom; }
static int tick(void)
{
	if (++nodes >= budget) over = 1;
	else if (!(nodes & 63) && halt && *halt) over = 1;
	return over;
}
static int pawn_guards(const struct ch_game *g, int s, int by)   /* a pawn of by defends s */
{
	int d = by ? 16 : -16, p = CH_P | by << 3;
	return (!((s + d + 1) & 0x88) && g->b[s + d + 1] == p) || (!((s + d - 1) & 0x88) && g->b[s + d - 1] == p);
}
/* the moves of a ply onto the list with their order; tm: the table's move */
static int moves(struct ch_game *g, int ply, int caps, struct ch_move tm)
{
	static struct ch_move l[CH_MOVES];
	int n = ch_gen(g, l, caps);
	struct cand *c = list + top;
	for (int i = 0; i < n; i++, c++) {
		struct ch_move m = l[i];
		int p = g->b[m.from] & 7, x = m.fl & CH_F_EP ? CH_P : g->b[m.to] & 7, v;
		if (same(m, tm)) v = 20000;
		else if (x || m.prom) {
			v = 10000 + ch_val[x] + ch_val[m.prom] - p * 8;
			if (m.prom && m.prom != CH_Q) v = 10;
			else if (x && x < p && pawn_guards(g, m.to, g->side ^ 1)) v = 200 + ch_val[x] - ch_val[p];
		}
		else if (same(m, killer[ply][0])) v = 9000;
		else if (same(m, killer[ply][1])) v = 8900;
		else v = 1000 + hist[g->side][p][m.to];
		c->m = m;
		c->v = (int16_t)v;
	}
	return n;
}
static struct ch_move pick(struct cand *c, struct cand *e)   /* the best left, to the front */
{
	struct cand *b = c;
	for (struct cand *k = c + 1; k < e; k++) if (k->v > b->v) b = k;
	struct cand x = *b;
	*b = *c;
	*c = x;
	return x.m;
}
static const struct ch_move NOMOVE;

static int quiet(struct ch_game *g, int a, int b, int ply)
{
	if (tick()) return 0;
	int v = ch_eval(g);
	if (v >= b || ply >= CH_PLY || top > ROOM - CH_MOVES) return v;
	int base = v;
	if (v > a) a = v;
	int n = moves(g, ply, 1, NOMOVE);
	struct cand *c = list + top, *e = c + n;
	top += n;
	for (; c < e; c++) {
		struct ch_move m = pick(c, e);
		if (c->v < 1000) break;         /* loses the piece to a pawn, an under-promotion */
		int x = m.fl & CH_F_EP ? CH_P : g->b[m.to] & 7;
		if (!m.prom && base + ch_val[x] + 120 <= a) continue;
		ch_make(g, m);
		if (!ch_ok(g, m, 1)) { ch_unmake(g); continue; }
		int w = -quiet(g, -b, -a, ply + 1);
		ch_unmake(g);
		if (over) break;
		if (w > v) v = w;
		if (w > a) a = w;
		if (a >= b) break;
	}
	top -= n;
	return v;
}
static int search(struct ch_game *g, int depth, int a, int b, int ply, int null)
{
	int chk = ch_check(g);
	if (ply && (g->half >= 4 || ch_dead(g)) && (ch_same(g) || ch_dead(g) || (g->half >= 100 && !chk))) { nodes++; return 0; }
	if (chk) depth++;
	if (depth <= 0 || ply >= CH_PLY - 8 || top > ROOM - CH_MOVES) return quiet(g, a, b, ply);
	if (tick()) return 0;
	struct ch_move tm = NOMOVE;
	struct ch_tt *t = 0;
	if (T) {
		t = &T[g->lo & tmask];
		if (t->kind && t->hi == g->hi) {
			tm = (struct ch_move){ t->from, t->to, t->prom, 0 };
			if (ply && t->depth >= depth) {
				int s = t->score;
				if (s > MATE - 200) s -= ply;
				else if (s < -MATE + 200) s += ply;
				if (t->kind == 1 || (t->kind == 2 && s >= b) || (t->kind == 3 && s <= a)) return s;
			}
		}
	}
	if (null && !chk && depth >= 3 && g->men[g->side] && b < MATE - 200 && ch_eval(g) >= b) {
		ch_null(g);
		int v = -search(g, depth - 3, -b, -b + 1, ply + 1, 0);
		ch_unnull(g);
		if (over) return 0;
		if (v >= b) return v > MATE - 200 ? b : v;
	}
	int a0 = a, best = -INF, legal = 0, n;
	struct ch_move bm = NOMOVE;
	n = moves(g, ply, 0, tm);
	struct cand *c = list + top, *e = c + n;
	if (!ply) {                         /* the root: the legal ones, in the order of the last depth */
		for (int i = 0; i < nroot; i++) { c[i].m = rootm[i]; c[i].v = (int16_t)(1000 - i); }
		e = c + (n = nroot);
	}
	top += n;
	for (int i = 0; c < e; c++, i++) {
		struct ch_move m = pick(c, e);
		int calm = !g->b[m.to] && !m.prom && !(m.fl & CH_F_EP), v, add = ply ? 0 : nudge[(m.from ^ m.to * 3) & 127];
		ch_make(g, m);
		if (!ch_ok(g, m, chk)) { ch_unmake(g); continue; }
		legal++;
		int d = depth - 1, red = legal > 4 && depth >= 3 && calm && !chk && c->v < 8900 ? (legal > 12 && depth > 4 ? 2 : 1) : 0;
		if (legal == 1) v = -search(g, d, -b + add, -a + add, ply + 1, 1);
		else {
			v = -search(g, d - red, -a - 1 + add, -a + add, ply + 1, 1);
			if (v + add > a && !over && (red || v + add < b)) v = -search(g, d, -b + add, -a + add, ply + 1, 1);
		}
		ch_unmake(g);
		if (over) break;
		v += add;
		if (v > best) {
			best = v;
			bm = m;
			if (!ply) {
				best0 = m;
				bestv = v;
				int k = 0;
				while (k < nroot - 1 && !same(rootm[k], m)) k++;
				for (; k > 0; k--) rootm[k] = rootm[k - 1];
				rootm[0] = m;
			}
		}
		if (v > a) a = v;
		if (a >= b) {
			if (calm) {
				if (!same(killer[ply][0], m)) { killer[ply][1] = killer[ply][0]; killer[ply][0] = m; }
				uint8_t *h = &hist[g->side][g->b[m.from] & 7][m.to];
				int x = *h + depth * depth;
				*h = (uint8_t)(x > 250 ? 250 : x);
			}
			break;
		}
	}
	top -= n;
	if (over) return 0;
	if (!legal) return chk ? -MATE + ply : 0;
	if (t && (t->kind == 0 || t->hi != g->hi || depth >= t->depth || t->pad)) {
		int s = best;
		if (s > MATE - 200) s += ply;
		else if (s < -MATE + 200) s -= ply;
		*t = (struct ch_tt){ g->hi, (int16_t)s, bm.from, bm.to, bm.prom, (uint8_t)depth, (uint8_t)(best >= b ? 2 : best > a0 ? 1 : 3), 0 };
	}
	return best;
}

/* ---------------------------------------------------------------- the book: lines from the start position */
static const char *const BOOK[] = {
	"e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f8e7 f1e1 b7b5 a4b3 d7d6 c2c3 e8g8",
	"e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 c2c3 g8f6 d2d3 d7d6 e1g1 e8g8",
	"e2e4 e7e5 g1f3 b8c6 f1c4 g8f6 d2d3 f8e7 e1g1 e8g8",
	"e2e4 e7e5 g1f3 b8c6 d2d4 e5d4 f3d4 g8f6 d4c6 b7c6 f1d3 d7d5",
	"e2e4 e7e5 g1f3 g8f6 f3e5 d7d6 e5f3 f6e4 d2d4 d6d5 f1d3 f8d6",
	"e2e4 e7e5 b1c3 g8f6 f1c4 b8c6 d2d3 f8b4",
	"e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6 f1e2 e7e5 d4b3 f8e7",
	"e2e4 c7c5 g1f3 b8c6 d2d4 c5d4 f3d4 g8f6 b1c3 d7d6 f1e2 e7e6",
	"e2e4 c7c5 g1f3 e7e6 d2d4 c5d4 f3d4 b8c6 b1c3 d8c7 f1e2 a7a6",
	"e2e4 c7c5 b1c3 b8c6 g2g3 g7g6 f1g2 f8g7 d2d3 d7d6",
	"e2e4 e7e6 d2d4 d7d5 b1c3 g8f6 c1g5 f8e7 e4e5 f6d7 g5e7 d8e7",
	"e2e4 e7e6 d2d4 d7d5 b1d2 c7c5 e4d5 e6d5 g1f3 b8c6 f1b5 f8d6",
	"e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5 e4g3 f5g6 g1f3 b8d7",
	"e2e4 c7c6 d2d4 d7d5 e4d5 c6d5 f1d3 b8c6 c2c3 g8f6",
	"e2e4 d7d5 e4d5 d8d5 b1c3 d5a5 d2d4 g8f6 g1f3 c8f5",
	"e2e4 d7d6 d2d4 g8f6 b1c3 g7g6 g1f3 f8g7 f1e2 e8g8 e1g1",
	"d2d4 d7d5 c2c4 e7e6 b1c3 g8f6 c1g5 f8e7 e2e3 e8g8 g1f3 b8d7",
	"d2d4 d7d5 c2c4 c7c6 g1f3 g8f6 b1c3 d5c4 a2a4 c8f5 e2e3 e7e6 f1c4",
	"d2d4 d7d5 c2c4 d5c4 g1f3 g8f6 e2e3 e7e6 f1c4 c7c5 e1g1 a7a6",
	"d2d4 d7d5 g1f3 g8f6 c1f4 e7e6 e2e3 f8d6 f4g3 e8g8",
	"d2d4 g8f6 c2c4 e7e6 b1c3 f8b4 e2e3 e8g8 f1d3 d7d5 g1f3 c7c5",
	"d2d4 g8f6 c2c4 e7e6 g1f3 b7b6 g2g3 c8b7 f1g2 f8e7 e1g1 e8g8",
	"d2d4 g8f6 c2c4 g7g6 b1c3 f8g7 e2e4 d7d6 g1f3 e8g8 f1e2 e7e5",
	"d2d4 g8f6 c2c4 g7g6 b1c3 d7d5 c4d5 f6d5 e2e4 d5c3 b2c3 f8g7",
	"d2d4 f7f5 g2g3 g8f6 f1g2 e7e6 g1f3 f8e7 e1g1 e8g8",
	"c2c4 e7e5 b1c3 g8f6 g1f3 b8c6 g2g3 d7d5 c4d5 f6d5",
	"c2c4 g8f6 b1c3 e7e6 e2e4 d7d5 e4e5 f6e4",
	"c2c4 c7c5 g1f3 g8f6 b1c3 b8c6 g2g3 g7g6 f1g2 f8g7",
	"g1f3 d7d5 g2g3 g8f6 f1g2 e7e6 e1g1 f8e7 d2d3 e8g8",
	"g1f3 g8f6 c2c4 g7g6 g2g3 f8g7 f1g2 e8g8 e1g1 d7d6",
};
#define NBOOK (int)(sizeof BOOK / sizeof *BOOK)
const char *ch_book_line(int i) { return i < NBOOK ? BOOK[i] : 0; }   /* (tests) */

static uint32_t rnd(uint32_t *s)
{
	if (!*s) *s = 0x1234567;
	*s ^= *s << 13;
	*s ^= *s >> 17;
	*s ^= *s << 5;
	return *s;
}
static int book(struct ch_game *g, uint32_t *rng, struct ch_move *m)
{
	char s[6];
	int n = 0;
	if (g->first || g->ply > 15) return 0;
	for (int i = 0; i < NBOOK; i++) {
		const char *p = BOOK[i];
		int k = 0;
		for (; k < g->ply && *p; k++) {
			int l = ch_text(g->u[k].m, s);
			if (strncmp(p, s, (size_t)l) || (p[l] && p[l] != ' ')) break;
			p += l;
			while (*p == ' ') p++;
		}
		if (k < g->ply || !*p) continue;
		memcpy(s, p, 4);
		s[4] = 0;
		if ((rnd(rng) >> 8) % (uint32_t)++n) continue;   /* each line as likely as another */
		if (!ch_parse(g, s, m)) n--;
	}
	return n > 0;
}

int ch_think(struct ch_game *g, const struct ch_ask *q, struct ch_answer *r)
{
	uint32_t rng = q->rng;
	memset(r, 0, sizeof *r);
	if (q->book && book(g, &rng, &r->m)) { r->book = 1; return 1; }
	nroot = ch_legal(g, rootm);
	if (!nroot || g->ply >= CH_MAX) return 0;
	memset(killer, 0, sizeof killer);
	memset(hist, 0, sizeof hist);
	memset(nudge, 0, sizeof nudge);
	if (q->noise) for (int i = 0; i < 128; i++) nudge[i] = (int16_t)((rnd(&rng) >> 8) % (uint32_t)(q->noise + 1));
	T = q->bits ? q->tt : 0;
	tmask = T ? ((uint32_t)1 << q->bits) - 1 : 0;
	if (T) for (uint32_t i = 0; i <= tmask; i++) T[i].pad = 1;   /* an older search's: give way to any depth */
	if (T && q->noise) for (uint32_t i = 0; i <= tmask; i++) T[i].kind = 0;
	nodes = 0;
	budget = q->nodes ? q->nodes : 0xFFFFFFFFu;
	halt = q->stop;
	over = 0;
	top = 0;
	best0 = rootm[0];
	bestv = 0;
	int max = q->depth && q->depth < CH_PLY - 8 ? q->depth : CH_PLY - 9;
	for (int d = 1; d <= max; d++) {
		int v = search(g, d, -INF, INF, 0, 0);
		if (over) break;
		r->depth = d;
		r->score = v;
		if (v > MATE - 200 || v < -MATE + 200) { if ((v < 0 ? -v : v) >= MATE - d) break; }
		if (nroot == 1 && d >= 4) break;
		if (nodes > budget - (budget >> 2)) break;   /* the next depth would not end */
	}
	if (halt && *halt) return 0;
	if (!r->depth) r->score = bestv;
	r->m = best0;
	r->nodes = nodes;
	return 1;
}
