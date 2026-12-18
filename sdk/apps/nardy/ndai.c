/* Malvina OS (О21.8): the computer's turn in long backgammon (ndcore.h). Every different end of the turn is found
 * (level by level, a step a level) and valued by tables learnt by the program playing itself (ndnet.h, made by
 * tests/o21nardy/ndtrain.c); the strong one also answers each of the best ends with the other's best turn for all 21
 * throws. Whole numbers only. */
#include <string.h>
#include "ndcore.h"
#include "ndnet.h"

/* the tables by the stage of the game: how many pips both sides have left */
static int stage(const struct nd_pos *p)
{
	int s = nd_pips(p, 0) + nd_pips(p, 1);
	return s > 400 ? 0 : s > 200 ? 1 : 2;
}
static const uint8_t BITS[64] = {
	0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4, 1, 2, 2, 3, 2, 3, 3, 4, 2, 3, 3, 4, 3, 4, 4, 5,
	1, 2, 2, 3, 2, 3, 3, 4, 2, 3, 3, 4, 3, 4, 4, 5, 2, 3, 3, 4, 3, 4, 4, 5, 3, 4, 4, 5, 4, 5, 5, 6,
};
static int32_t half(const struct nd_pos *p, int c, const struct nd_net *w)      /* one side's sum */
{
	const int8_t *n = p->n[c], *o = p->n[c ^ 1];
	int32_t s = w->off[n[0]] + w->head[n[24]];
	for (int q = 1; q < 25; q++) {
		int k = n[q];
		if (!k) continue;
		if (k > 3) { s += (int32_t)w->more[q] * (k - 3); k = 3; }
		s += w->pt[q][k];
	}
	/* how many of each six points in a row on the other's way are taken, by how many of his are still before them */
	uint32_t r = (p->occ[c] & 0xFFF) << 12 | p->occ[c] >> 12;
	int behind = 0;
	for (int q = 24; q > 6; q--) {      /* the six: q - 6 .. q - 1 */
		behind += o[q];
		s += w->six[behind > 8 ? 3 : behind > 3 ? 2 : behind > 0][BITS[r >> (q - 7) & 63]];
	}
	return s;
}
int32_t nd_eval(const struct nd_pos *p, int c)
{
	const struct nd_net *w = &NET[stage(p)];
	return half(p, c, w) - half(p, c ^ 1, w) + w->tempo;
}
/* 1024 * tanh(x / 1024): what an average needs */
static int32_t curve(int32_t x)
{
	int s = x < 0;
	if (s) x = -x;
	if (x > 4095) x = 4095;
	int k = (int)(x >> 7), f = (int)(x & 127);
	x = TANH[k] + ((TANH[k + 1] - TANH[k]) * f >> 7);
	return s ? -x : x;
}

struct item { int8_t n[25]; int8_t head, used, ns; uint8_t from[4], die[4]; uint32_t h, occ; };   /* ND_ITEM bytes at most */
typedef char item_fits[sizeof(struct item) <= ND_ITEM ? 1 : -1];
#define HASH 4096
static const uint32_t ZN[25] = {          /* a position's number: the sum over its pieces */
	0x7B0859A1u, 0x164C87EBu, 0x2C8429C7u, 0x444994F3u, 0x74CE2F17u, 0x63532C13u,
	0x3D69BB1u, 0x6076679u, 0x6DD5789Du, 0x73011AE7u, 0x517DA021u, 0x3259D323u,
	0x5464EA4Du, 0x4B611D21u, 0x72456E37u, 0x60530B3Du, 0x4650BA63u, 0x9469E67u,
	0x7953E1u, 0x52500563u, 0x4E14799u, 0x16FA27F3u, 0x56C649F1u, 0x49627F2Du,
	0x6130233Fu,
};

/* the different ends of c's turn with these dice: into mem, their first; the count */
static int ends(const struct nd_pos *p, int c, int a, int b, int head, void *mem, struct item **out)
{
	struct item *L[3] = { mem, (struct item *)mem + ND_WAYS, (struct item *)mem + 2 * ND_WAYS };
	uint16_t *tab = (uint16_t *)((char *)mem + 3 * ND_WAYS * sizeof(struct item));
	struct nd_pos q = *p;
	int steps = a == b ? 4 : 2, n = 1, at = 0;
	memset(L[0], 0, sizeof(struct item));
	memcpy(L[0]->n, p->n[c], 25);
	L[0]->occ = p->occ[c];
	L[0]->head = (int8_t)head;
	for (int k = 0; k < steps; k++) {
		struct item *f = L[at], *t = L[(at + 1) % 3];
		int m = 0;
		memset(tab, 0, HASH * sizeof *tab);
		for (int i = 0; i < n; i++, f++) {
			memcpy(q.n[c], f->n, 25);
			q.occ[c] = f->occ;
			for (int d = 0; d < (a == b ? 1 : 2); d++) {
				if (f->used >> d & 1) continue;
				int die = d ? b : a;
				for (int from = 24; from; from--) {
					if (!f->n[from] || !nd_legal(&q, c, from, die, f->head)) continue;
					int to = from > die ? from - die : 0, used = a == b ? 0 : f->used | 1 << d;
					uint32_t h = f->h + ZN[to] - ZN[from], x = (h >> 9 ^ h ^ (uint32_t)used * 977u) & (HASH - 1);
					while (tab[x]) {
						struct item *y = &t[tab[x] - 1];
						if (y->h == h && y->used == used) break;
						x = (x + 1) & (HASH - 1);
					}
					if (tab[x] || m == ND_WAYS) continue;
					struct item *y = &t[m++];
					tab[x] = (uint16_t)m;
					*y = *f;
					y->from[k] = (uint8_t)from;
					y->die[k] = (uint8_t)die;
					y->ns = (int8_t)(k + 1);
					y->used = (int8_t)used;
					y->h = h;
					y->head = (int8_t)(f->head - (from == 24));
					if (!--y->n[from]) y->occ &= ~(1u << (from - 1));
					y->n[to]++;
					if (to) y->occ |= 1u << (to - 1);
				}
			}
		}
		if (!m) break;
		n = m;
		at = (at + 1) % 3;
	}
	if (a != b && L[at]->ns == 1) {     /* one die only: the bigger, if it goes at all */
		int big = a > b ? a : b, m = 0;
		for (int i = 0; i < n; i++) if (L[at][i].die[0] == big) L[at][m++] = L[at][i];
		if (m) n = m;
	}
	*out = L[at];
	return n;
}
static void put(struct nd_pos *p, int c, const struct item *i) { memcpy(p->n[c], i->n, 25); p->occ[c] = i->occ; }

/* what c's end is worth when the other answers each throw by its best turn: -1024 .. 1024; 0 in *ok: stopped */
static int32_t answered(struct nd_pos *p, int c, const struct nd_ask *q, uint32_t *looked, int *ok)
{
	int32_t sum = 0;
	struct nd_pos was = *p;
	int o = c ^ 1;
	if (p->n[c][0] == 15) return p->n[o][0] ? 512 : 1024;
	for (int a = 1; a < 7; a++)
		for (int b = a; b < 7; b++) {
			struct item *e;
			int head = p->n[o][24] == 15 && a == b && (a == 3 || a == 4 || a == 6) ? 2 : 1;
			if (q->stop && *q->stop) { *ok = 0; return 0; }
			int n = ends(p, o, a, b, head, q->mem, &e);
			int32_t best = -0x7FFFFFFF;
			for (int i = 0; i < n; i++) {
				put(p, o, &e[i]);
				int32_t v = p->n[o][0] == 15 ? (p->n[c][0] ? 562 : 0x7FFF) : nd_eval(p, o);
				if (v > best) best = v;
			}
			*p = was;
			*looked += (uint32_t)n;
			sum -= curve(best) * (a == b ? 1 : 2);
		}
	return sum / 36;
}
int nd_think(const struct nd_game *g, const struct nd_ask *q, struct nd_answer *r)
{
	enum { TOP = 8 };
	struct item *e, top[TOP];
	int32_t val[TOP];
	struct nd_pos p = g->p;
	int c = g->side, nt = 0;
	uint32_t rng = q->seed | 1;
	int n = ends(&p, c, g->dice[0], g->dice[1], g->head, q->mem, &e);
	memset(r, 0, sizeof *r);
	r->ways = n;
	for (int i = 0; i < n; i++) {
		put(&p, c, &e[i]);
		int32_t v = e[i].n[0] == 15 ? 0x7FFFFF : nd_eval(&p, c);
		if (q->noise) {
			rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
			v += (int32_t)((rng >> 8) % (uint32_t)(2 * q->noise + 1)) - q->noise;
		}
		if (nt == TOP && v <= val[TOP - 1]) continue;
		int k = nt < TOP ? nt++ : TOP - 1;
		for (; k && val[k - 1] < v; k--) { val[k] = val[k - 1]; top[k] = top[k - 1]; }
		val[k] = v;
		top[k] = e[i];
	}
	r->looked = (uint32_t)n;
	int b = 0;
	if (q->budget && nt > 1 && val[0] < 0x7FFFFF) {
		int32_t bv = -0x7FFFFFFF;
		for (int k = 0; k < nt && r->looked < q->budget; k++) {
			int ok = 1;
			if (val[k] < val[0] - 400) break;
			put(&p, c, &top[k]);
			int32_t v = answered(&p, c, q, &r->looked, &ok);
			if (!ok) return 0;
			if (v > bv) { bv = v; b = k; }
		}
		r->score = bv;
	} else r->score = curve(val[0]);
	r->t.n = (uint8_t)top[b].ns;
	memcpy(r->t.from, top[b].from, 4);
	memcpy(r->t.die, top[b].die, 4);
	return !(q->stop && *q->stop);
}
