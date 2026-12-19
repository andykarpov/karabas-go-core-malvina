/* Malvina OS (О21.8): long backgammon, the rules (ndcore.h). */
#include <stdio.h>
#include <string.h>
#include "ndcore.h"

static uint32_t turned(uint32_t m) { return (m & 0xFFF) << 12 | m >> 12; }      /* the same points by the other's numbers */

void nd_start(struct nd_game *g)
{
	nd_fen(g, "w/24*15/24*15");
}
int nd_fen(struct nd_game *g, const char *t)
{
	memset(g, 0, sizeof *g);
	if ((*t != 'w' && *t != 'b') || t[1] != '/') return 0;
	g->side = *t == 'b';
	t++;
	for (int c = 0; c < 2; c++) {
		int sum = 0, p, n, k;
		if (*t++ != '/') return 0;
		while (*t && *t != '/') {
			if (sscanf(t, "%d*%d%n", &p, &n, &k) != 2 || p < 1 || p > 24 || n < 1 || n > 15 || g->p.n[c][p]) return 0;
			g->p.n[c][p] = (int8_t)n;
			g->p.occ[c] |= 1u << (p - 1);
			sum += n;
			t += k;
			if (*t == ',') t++;
		}
		if (sum > 15) return 0;
		g->p.n[c][0] = (int8_t)(15 - sum);
	}
	return !*t && !(turned(g->p.occ[0]) & g->p.occ[1]);
}

int nd_legal(const struct nd_pos *p, int c, int from, int die, int head)
{
	uint32_t occ = p->occ[c];
	int to = from - die;
	if (!p->n[c][from] || (from == 24 && !head)) return 0;
	if (to <= 0) {                      /* off: all at home; by a bigger number only the farthest */
		if (occ >> 6) return 0;
		return !to || !(occ >> from);
	}
	uint32_t his = p->occ[c ^ 1];
	if (turned(his) >> (to - 1) & 1) return 0;
	/* six in a row on the other's way: only with one of his pieces already past it */
	occ |= 1u << (to - 1);
	if (p->n[c][from] == 1) occ &= ~(1u << (from - 1));
	uint32_t r = turned(occ);
	r &= r >> 1;
	r &= r >> 2 & r >> 4;               /* bit q - 1: q .. q + 5 all taken */
	if (!r || p->n[c ^ 1][0]) return 1;
	uint32_t first = his & -his;        /* his piece farthest on its way */
	return !(r & (first - 1));
}
void nd_move(struct nd_pos *p, int c, int from, int die)
{
	int to = from > die ? from - die : 0;
	if (!--p->n[c][from]) p->occ[c] &= ~(1u << (from - 1));
	p->n[c][to]++;
	if (to) p->occ[c] |= 1u << (to - 1);
}

/* the most steps these dice give from here; want: that many are enough */
static int most(const struct nd_pos *p, int c, const int8_t *left, int n, int head, int want)
{
	int best = 0;
	for (int k = 0; k < n && best < want; k++) {
		if (k && left[k] == left[k - 1]) continue;
		for (int from = 24; from && best < want; from--) {
			if (!nd_legal(p, c, from, left[k], head)) continue;
			if (best < 1) best = 1;
			if (n == 1 || want == 1) break;
			struct nd_pos q = *p;
			int8_t l[4];
			int m = 0;
			for (int j = 0; j < n; j++) if (j != k) l[m++] = left[j];
			nd_move(&q, c, from, left[k]);
			int r = 1 + most(&q, c, l, m, head - (from == 24), want - 1);
			if (r > best) best = r;
		}
	}
	return best;
}
void nd_roll(struct nd_game *g, int a, int b)
{
	int c = g->side;
	g->rolled = 1;
	g->dice[0] = (int8_t)a;
	g->dice[1] = (int8_t)b;
	g->t.n = 0;
	g->nleft = a == b ? 4 : 2;
	for (int k = 0; k < g->nleft; k++) g->left[k] = (int8_t)(k & 1 ? b : a);
	g->head = g->p.n[c][24] == 15 && a == b && (a == 3 || a == 4 || a == 6) ? 2 : 1;      /* the side's first turn */
	g->need = (int8_t)most(&g->p, c, g->left, g->nleft, g->head, g->nleft);
}
static int any(const struct nd_pos *p, int c, int die, int head)
{
	for (int from = 24; from; from--) if (nd_legal(p, c, from, die, head)) return 1;
	return 0;
}
int nd_can(const struct nd_game *g, int from, int die)
{
	int k = 0, c = g->side, m = 0;
	if (!g->rolled || !g->need || from < 1 || from > 24) return -1;
	while (k < g->nleft && g->left[k] != die) k++;
	if (k == g->nleft || !nd_legal(&g->p, c, from, die, g->head)) return -1;
	if (g->need == 1) {                 /* one of two different dice: the bigger, if it goes at all */
		if (g->nleft == 2 && g->left[0] != g->left[1]) {
			int big = g->left[0] > g->left[1] ? g->left[0] : g->left[1];
			if (die != big && any(&g->p, c, big, g->head)) return -1;
		}
	} else {
		struct nd_pos q = g->p;
		int8_t l[4];
		for (int j = 0; j < g->nleft; j++) if (j != k) l[m++] = g->left[j];
		nd_move(&q, c, from, die);
		if (most(&q, c, l, m, g->head - (from == 24), g->need - 1) < g->need - 1) return -1;
	}
	return from > die ? from - die : 0;
}
int nd_step(struct nd_game *g, int from, int die)
{
	if (nd_can(g, from, die) < 0) return 0;
	int i = g->t.n, k = 0;
	g->was[i] = g->p;
	g->washead[i] = g->head;
	memcpy(g->wasleft[i], g->left, 4);
	g->t.from[i] = (uint8_t)from;
	g->t.die[i] = (uint8_t)die;
	g->t.n++;
	while (g->left[k] != die) k++;
	for (g->nleft--; k < g->nleft; k++) g->left[k] = g->left[k + 1];
	if (from == 24) g->head--;
	nd_move(&g->p, g->side, from, die);
	g->need--;
	return 1;
}
int nd_undo(struct nd_game *g)
{
	if (!g->t.n) return 0;
	int i = --g->t.n;
	g->p = g->was[i];
	g->head = g->washead[i];
	memcpy(g->left, g->wasleft[i], 4);
	g->nleft++;
	g->need++;
	return 1;
}
int nd_ready(const struct nd_game *g) { return g->rolled && !g->need; }
void nd_end(struct nd_game *g)
{
	g->side ^= 1;
	g->rolled = g->need = g->nleft = 0;
	g->t.n = 0;
	g->turns++;
}
int nd_over(const struct nd_game *g, int *win)
{
	for (int c = 0; c < 2; c++)
		if (g->p.n[c][0] == 15) { *win = c; return g->p.n[c ^ 1][0] ? 1 : 2; }
	return 0;
}
int nd_pips(const struct nd_pos *p, int c)
{
	int s = 0;
	for (int q = 1; q < 25; q++) s += q * p->n[c][q];
	return s;
}
void nd_text(const struct nd_turn *t, char *s)
{
	if (!t->n) { strcpy(s, "pass"); return; }
	for (int k = 0; k < t->n; k++) s += sprintf(s, "%s%d:%d", k ? " " : "", t->from[k], t->die[k]);
}
int nd_parse(struct nd_game *g, const char *s)
{
	char t[ND_TEXT];
	const char *p = s;
	int k;
	if (!g->rolled || g->t.n) return 0;
	if (strcmp(s, "pass"))
		for (;;) {
			int from, die;
			if (sscanf(p, "%2d:%1d%n", &from, &die, &k) != 2 || !nd_step(g, from, die)) goto no;
			p += k;
			if (!*p) break;
			p++;
		}
	nd_text(&g->t, t);                  /* one writing of a turn only */
	if (nd_ready(g) && !strcmp(t, s)) return 1;
no:
	while (nd_undo(g)) ;
	return 0;
}
