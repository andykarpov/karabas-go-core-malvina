/* Б1.8 «Косынка»: the game (cardcore.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cardcore.h"
#ifndef CC_REALLOC                      /* the kernel tests (tests/b1cards) give their own: no libc heap there */
#define CC_REALLOC realloc
#define CC_FREE free
#else
void *CC_REALLOC(void *p, size_t n);
void CC_FREE(void *p);
#endif

static uint32_t rnd(struct cards *g)
{
	uint32_t x = g->seed;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	return g->seed = x;
}
static uint32_t below(struct cards *g, uint32_t k)    /* 0 .. k-1 without a divide: the top bits scaled */
{
	return (uint32_t)(((uint64_t)(rnd(g) >> 8) * k) >> 24);
}

void cc_new_order(struct cards *g, int draw, const uint8_t order[52])
{
	struct cc_move *h = g->hist;
	int32_t cap = g->cap;
	uint32_t seed = g->seed;
	memset(g, 0, sizeof *g);
	g->hist = h; g->cap = cap; g->seed = seed;   /* the history's memory kept for the next game */
	g->draw = draw == 3 ? 3 : 1;
	int i = 0;
	for (int r = 0; r < 7; r++)                   /* row by row, as dealt by hand */
		for (int c = r; c < 7; c++) g->p[CC_COL + c].c[g->p[CC_COL + c].n++] = order[i++];
	for (int c = 0; c < 7; c++) g->p[CC_COL + c].down = (uint8_t)c;
	for (int k = 51; k >= 28; k--) g->p[CC_STOCK].c[g->p[CC_STOCK].n++] = order[k];   /* order[28] on top */
	g->p[CC_STOCK].down = g->p[CC_STOCK].n;
	g->state = CC_READY;
}

void cc_new(struct cards *g, int draw, uint32_t seed)
{
	uint8_t d[52];
	g->seed = seed ? seed : 0x2545F491u;
	for (int k = 0; k < 52; k++) d[k] = (uint8_t)k;
	for (int k = 51; k > 0; k--) {
		int j = (int)below(g, (uint32_t)k + 1);
		uint8_t t = d[k]; d[k] = d[j]; d[j] = t;
	}
	cc_new_order(g, draw, d);
}

void cc_free(struct cards *g) { CC_FREE(g->hist); g->hist = 0; g->cap = g->nh = 0; }

int cc_up(const struct cards *g, int pile)
{
	const struct cc_pile *p = &g->p[pile];
	return pile == CC_STOCK ? 0 : p->n - p->down;
}
int cc_top(const struct cards *g, int pile) { const struct cc_pile *p = &g->p[pile]; return p->n ? p->c[p->n - 1] : -1; }

int cc_can(const struct cards *g, int from, int n, int to)
{
	if (from < 0 || from >= CC_PILES || to < CC_HOME || to >= CC_PILES || from == to || n < 1) return 0;   /* the stock: no face-up cards (cc_up) */
	const struct cc_pile *f = &g->p[from], *t = &g->p[to];
	if (n > cc_up(g, from) || (from < CC_COL && n != 1)) return 0;
	int b = f->c[f->n - n];
	if (to < CC_COL) return n == 1 && CC_SUIT(b) == to - CC_HOME && CC_RANK(b) == t->n;
	if (!t->n) return CC_RANK(b) == 12;
	int top = t->c[t->n - 1];
	return CC_RANK(b) + 1 == CC_RANK(top) && CC_RED(b) != CC_RED(top);
}

static int record(struct cards *g, int kind, int from, int to, int n, int turned, int fan)
{
	if (g->nh == g->cap) {
		int32_t cap = g->cap ? g->cap * 2 : 256;
		struct cc_move *h = CC_REALLOC(g->hist, (size_t)cap * sizeof *h);
		if (!h) return 0;
		g->hist = h; g->cap = cap;
	}
	g->hist[g->nh++] = (struct cc_move){ (uint8_t)kind, (uint8_t)from, (uint8_t)to, (uint8_t)n, (uint8_t)turned, (uint8_t)fan };
	g->moves++;
	if (g->state == CC_READY) g->state = CC_PLAY;
	return 1;
}
static void shift(struct cards *g, int from, int n, int to)   /* n top cards of from onto to, in order */
{
	struct cc_pile *f = &g->p[from], *t = &g->p[to];
	memcpy(t->c + t->n, f->c + f->n - n, (size_t)n);
	t->n = (uint8_t)(t->n + n);
	f->n = (uint8_t)(f->n - n);
}
static void one_by_one(struct cards *g, int from, int n, int to)   /* n cards, each from the top: the order reversed */
{
	for (int k = 0; k < n; k++) g->p[to].c[g->p[to].n++] = g->p[from].c[--g->p[from].n];
}

int cc_won(const struct cards *g) { return g->p[2].n + g->p[3].n + g->p[4].n + g->p[5].n == 52; }

int cc_move(struct cards *g, int from, int n, int to)
{
	if (g->state == CC_WON || !cc_can(g, from, n, to)) return 0;
	struct cc_pile *f = &g->p[from];
	int turned = from >= CC_COL && f->n - n > 0 && f->down == f->n - n;
	if (!record(g, CC_M_MOVE, from, to, n, turned, g->fan)) return 0;
	shift(g, from, n, to);
	if (turned) f->down--;
	if (from == CC_WASTE && g->fan > 1) g->fan--;
	if (cc_won(g)) g->state = CC_WON;
	return 1;
}

int cc_deal(struct cards *g)
{
	struct cc_pile *s = &g->p[CC_STOCK], *w = &g->p[CC_WASTE];
	if (g->state == CC_WON) return 0;
	if (s->n) {
		int k = s->n < g->draw ? s->n : g->draw;
		if (!record(g, CC_M_DEAL, CC_STOCK, CC_WASTE, k, 0, g->fan)) return 0;
		one_by_one(g, CC_STOCK, k, CC_WASTE);
		s->down = s->n;
		g->fan = (uint8_t)k;
		return 1;
	}
	if (!w->n) return 0;
	if (!record(g, CC_M_RECYCLE, CC_WASTE, CC_STOCK, w->n, 0, g->fan)) return 0;
	one_by_one(g, CC_WASTE, w->n, CC_STOCK);
	s->down = s->n;
	g->fan = 0;
	return 1;
}

int cc_undo(struct cards *g)
{
	if (!g->nh) return 0;
	struct cc_move h = g->hist[--g->nh];
	if (h.kind == CC_M_MOVE) {
		if (h.turned) g->p[h.from].down++;
		shift(g, h.to, h.n, h.from);
	} else if (h.kind == CC_M_DEAL) one_by_one(g, CC_WASTE, h.n, CC_STOCK);
	else one_by_one(g, CC_STOCK, h.n, CC_WASTE);
	g->p[CC_STOCK].down = g->p[CC_STOCK].n;
	g->fan = h.fan;
	g->moves--;
	if (g->state == CC_WON) g->state = CC_PLAY;
	return 1;
}

int cc_home_of(const struct cards *g, int from)
{
	int t = from >= 0 && from < CC_PILES ? cc_top(g, from) : -1;
	if (t < 0 || from < CC_WASTE) return -1;          /* a home: its own (cc_can: from == to) */
	return cc_can(g, from, 1, CC_HOME + CC_SUIT(t)) ? CC_HOME + CC_SUIT(t) : -1;
}

int cc_auto_ready(const struct cards *g)
{
	if (g->state != CC_PLAY || g->p[CC_STOCK].n || g->p[CC_WASTE].n) return 0;
	for (int c = CC_COL; c < CC_PILES; c++) if (g->p[c].down) return 0;
	return 1;
}

int cc_auto_step(struct cards *g)
{
	int best = -1, rank = 99;
	for (int p = CC_WASTE; p < CC_PILES; p++) {
		if (p >= CC_HOME && p < CC_COL) continue;
		int t = cc_top(g, p);
		if (t >= 0 && CC_RANK(t) < rank && cc_home_of(g, p) >= 0) { rank = CC_RANK(t); best = p; }
	}
	return best >= 0 && cc_move(g, best, 1, cc_home_of(g, best));
}

void cc_spacing(const struct cards *g, int col, int card_h, int h, int *dn, int *up)
{
	const struct cc_pile *p = &g->p[col];
	int d = p->down, u = p->n - p->down;
	*dn = 8; *up = 24;
	if (u < 2 || d * 8 + (u - 1) * 24 + card_h <= h) return;
	*up = (h - card_h - d * 8) / (u - 1);
	if (*up >= 12) return;
	*up = 12;                               /* the face-down ones closer too */
	*dn = d ? (h - card_h - (u - 1) * 12) / d : 8;
	if (*dn < 2) *dn = 2;
}

void cc_best_clear(struct cc_best *b) { memset(b, 0, sizeof *b); }
int cc_best_line(struct cc_best *b, const char *ln)
{
	int k;
	long s, d;
	if (sscanf(ln, "cards.best%d = %ld %ld", &k, &s, &d) != 3 || k < 0 || k > 1 || s <= 0 || s > 5999) return 0;
	b->secs[k] = (int32_t)s;
	b->day[k] = (int32_t)d;
	return 1;
}
int cc_best_put(struct cc_best *b, int draw, int32_t secs, int32_t day)
{
	int k = draw == 3;
	if (secs <= 0 || (b->secs[k] && b->secs[k] <= secs)) return 0;
	b->secs[k] = secs;
	b->day[k] = day;
	return 1;
}
