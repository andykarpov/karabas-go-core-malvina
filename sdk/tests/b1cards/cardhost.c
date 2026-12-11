/* Б1.8: the Solitaire's core (apps/cards/cardcore.c) on the PC. Exit 1 if any check is wrong. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cardcore.h"

static int n, bad;
static void check(const char *what, long got, long want)
{
	n++;
	int ok = got == want;
	if (!ok) bad++;
	printf("%-72s %8ld %8ld  %s\n", what, got, want, ok ? "ok" : "WRONG");
}

static int card(const char *s)          /* "As" "Th" "Kd" "2c" */
{
	static const char R[] = "A23456789TJQK", S[] = "shdc";
	return (int)(strchr(S, s[1]) - S) * 13 + (int)(strchr(R, s[0]) - R);
}
static void set(struct cards *g, int pile, int down, const char *cards)   /* "As Kh": the bottom first */
{
	struct cc_pile *p = &g->p[pile];
	p->n = 0;
	for (const char *s = cards; *s; s += s[2] ? 3 : 2) p->c[p->n++] = (uint8_t)card(s);
	p->down = (uint8_t)down;
}
static void empty(struct cards *g)
{
	for (int k = 0; k < CC_PILES; k++) g->p[k].n = g->p[k].down = 0;
	g->state = CC_PLAY;
	g->fan = 0;
}
static int sound(const struct cards *g)  /* 52 different cards; the homes in order; the face-up runs legal */
{
	int seen[52] = { 0 }, total = 0;
	for (int k = 0; k < CC_PILES; k++)
		for (int i = 0; i < g->p[k].n; i++) { if (seen[g->p[k].c[i]]++) return 0; total++; }
	if (total != 52 || g->p[CC_STOCK].down != g->p[CC_STOCK].n || g->p[CC_WASTE].down) return 0;
	for (int h = 0; h < 4; h++)
		for (int i = 0; i < g->p[CC_HOME + h].n; i++) if (g->p[CC_HOME + h].c[i] != h * 13 + i) return 0;
	for (int c = CC_COL; c < CC_PILES; c++) {
		const struct cc_pile *p = &g->p[c];
		if (p->down > p->n || (p->n && p->down == p->n)) return 0;
		for (int i = p->down + 1; i < p->n; i++) {
			int a = p->c[i - 1], b = p->c[i];
			if (CC_RANK(a) != CC_RANK(b) + 1 || CC_RED(a) == CC_RED(b)) return 0;
		}
	}
	return 1;
}
static int same(const struct cards *a, const struct cards *b)   /* the piles alike (not the bytes past their tops) */
{
	for (int k = 0; k < CC_PILES; k++)
		if (a->p[k].n != b->p[k].n || a->p[k].down != b->p[k].down || memcmp(a->p[k].c, b->p[k].c, a->p[k].n)) return 0;
	return 1;
}
static int legal(const struct cards *g, int m[][3], int max)   /* every legal move: from, n, to */
{
	int k = 0;
	for (int f = CC_WASTE; f < CC_PILES; f++)
		for (int c = 1; c <= cc_up(g, f); c++)
			for (int t = CC_HOME; t < CC_PILES; t++)
				if (cc_can(g, f, c, t) && k < max) { m[k][0] = f; m[k][1] = c; m[k][2] = t; k++; }
	return k;
}

int main(void)
{
	static struct cards g, g0, h;
	uint8_t ord[52];

	/* the deal */
	cc_new(&g, 1, 77);
	int shape = 1;
	for (int c = 0; c < 7; c++) if (g.p[CC_COL + c].n != c + 1 || g.p[CC_COL + c].down != c) shape = 0;
	check("dealt: column k has k + 1 cards, k face down", shape, 1);
	check("  the stock 24, face down; the waste, the homes empty", g.p[CC_STOCK].n * 100 + g.p[CC_STOCK].down
	      + g.p[CC_WASTE].n + g.p[2].n + g.p[3].n + g.p[4].n + g.p[5].n, 2424);
	check("  52 different cards", sound(&g), 1);
	check("  ready, draw 1, no moves", g.state * 100 + g.draw * 10 + g.moves, CC_READY * 100 + 10);
	cc_new(&h, 3, 77);
	check("the same seed: the same deal (draw 3)", same(&g, &h) && h.draw == 3, 1);
	cc_new(&h, 1, 78);
	check("another seed: another deal", !same(&g, &h), 1);
	int pos[52] = { 0 };                    /* every card everywhere over 2000 deals: the shuffle not stuck */
	static int where[52][52];
	for (uint32_t s = 1; s <= 2000; s++) {
		cc_new(&h, 1, s * 2654435761u);
		int i = 0;
		for (int c = 0; c < 7; c++) for (int k = 0; k < h.p[CC_COL + c].n; k++) where[h.p[CC_COL + c].c[k]][i++] = 1;
		for (int k = 0; k < h.p[CC_STOCK].n; k++) where[h.p[CC_STOCK].c[k]][i++] = 1;
	}
	int spread = 1;
	for (int c = 0; c < 52; c++) for (int i = 0; i < 52; i++) if (!where[c][i]) spread = 0;
	(void)pos;
	check("2000 deals: every card in every place", spread, 1);
	for (int k = 0; k < 52; k++) ord[k] = (uint8_t)k;
	cc_new_order(&h, 1, ord);
	check("the deck as given: row by row (column 6: 6 12 17 21 24 26 27)", h.p[CC_COL + 6].c[0] == 6 && h.p[CC_COL + 6].c[1] == 12
	      && h.p[CC_COL + 6].c[6] == 27 && h.p[CC_COL + 1].c[1] == 7 && h.p[CC_COL].c[0] == 0, 1);
	check("  the stock: card 28 on top, 51 at the bottom", cc_top(&h, CC_STOCK) * 100 + h.p[CC_STOCK].c[0], 2851);

	/* the rules */
	empty(&h);
	set(&h, CC_COL, 1, "2s Kc");
	set(&h, CC_COL + 1, 0, "Qh Jc Td");
	set(&h, CC_COL + 2, 0, "");
	set(&h, CC_WASTE, 0, "Ah 2h");
	set(&h, CC_STOCK, 0, "");
	check("a red queen with her run onto a black king", cc_can(&h, CC_COL + 1, 3, CC_COL), 1);
	check("  the jack and the ten onto the king: no (a rank short)", cc_can(&h, CC_COL + 1, 2, CC_COL), 0);
	check("  a king onto the empty column", cc_can(&h, CC_COL, 1, CC_COL + 2), 1);
	check("  a queen onto the empty column: no", cc_can(&h, CC_COL + 1, 3, CC_COL + 2), 0);
	check("  more than the face-up cards: no", cc_can(&h, CC_COL, 2, CC_COL + 2), 0);
	set(&h, CC_COL + 5, 1, "Ks Qh");
	check("  a face-down king with its queen onto the empty column: no", cc_can(&h, CC_COL + 5, 2, CC_COL + 2), 0);
	set(&h, CC_COL + 5, 0, "");
	check("  the waste's 2♥ home before its ace: no", cc_can(&h, CC_WASTE, 1, CC_HOME + 1), 0);
	check("  two of the waste at once: no", cc_can(&h, CC_WASTE, 2, CC_COL), 0);
	check("  onto the stock or the waste: no", cc_can(&h, CC_COL, 1, CC_STOCK) + cc_can(&h, CC_COL, 1, CC_WASTE), 0);
	check("  onto itself: no", cc_can(&h, CC_COL + 1, 1, CC_COL + 1), 0);
	set(&h, CC_COL + 3, 0, "Jh");
	check("  a red jack onto a red queen: no", cc_can(&h, CC_COL + 3, 1, CC_COL + 1), 0);
	check("  home of 2♥: none (its ace not there)", cc_home_of(&h, CC_WASTE), -1);
	h.p[CC_WASTE].n = 1;                    /* Ah on top */
	check("  home of A♥: ♥ (3)", cc_home_of(&h, CC_WASTE), CC_HOME + 1);
	check("  A♥ into the ♠ home: no", cc_can(&h, CC_WASTE, 1, CC_HOME), 0);
	h.fan = 1;
	check("A♥ home", cc_move(&h, CC_WASTE, 1, CC_HOME + 1) * 10 + h.p[CC_HOME + 1].n, 11);
	h.p[CC_WASTE].n = 0;
	check("the king off its 2♠: moved, the 2♠ turned", cc_move(&h, CC_COL, 1, CC_COL + 2) * 10 + h.p[CC_COL].down, 10);
	check("  undo: the king back, the 2♠ face down again", cc_undo(&h) * 100 + h.p[CC_COL].n * 10 + h.p[CC_COL].down, 121);
	check("  undo: A♥ back on the waste", cc_undo(&h) * 10 + h.p[CC_WASTE].n, 11);
	check("  nothing more to undo", cc_undo(&h), 0);
	set(&h, CC_HOME + 1, 0, "Ah");
	set(&h, CC_COL + 4, 0, "Kh");
	check("from a home back to a column (2♥ needs a black 3): A♥ nowhere", cc_can(&h, CC_HOME + 1, 1, CC_COL + 4), 0);
	check("  the home's top has no home", cc_home_of(&h, CC_HOME + 1), -1);

	/* the stock */
	cc_new(&g, 1, 5);
	g0 = g;
	g0.hist = 0;
	int top = cc_top(&g, CC_STOCK);
	check("draw 1: one card dealt, face up", cc_deal(&g) * 1000 + g.p[CC_WASTE].n * 100 + g.p[CC_STOCK].n, 1123);
	check("  it is the stock's top; fan 1; a move", cc_top(&g, CC_WASTE) == top && g.fan == 1 && g.moves == 1 && g.state == CC_PLAY, 1);
	while (g.p[CC_STOCK].n) cc_deal(&g);
	check("the stock out: 24 on the waste, the last dealt on top", g.p[CC_WASTE].n * 100 + cc_top(&g, CC_WASTE), 2400 + g0.p[CC_STOCK].c[0]);
	check("  clicked again: the waste back, the stock as it was", cc_deal(&g) && g.p[CC_STOCK].n == 24 && !memcmp(g.p[CC_STOCK].c, g0.p[CC_STOCK].c, 24) && !g.p[CC_WASTE].n && !g.fan, 1);
	check("  both empty: nothing", (g.p[CC_STOCK].n = 0, cc_deal(&g)), 0);
	cc_new(&g, 3, 5);
	cc_deal(&g);
	check("draw 3: three dealt, the third on top, fan 3", g.p[CC_WASTE].n * 100 + g.fan * 10 + (cc_top(&g, CC_WASTE) == g0.p[CC_STOCK].c[21]), 331);
	for (int k = 0; k < 7; k++) cc_deal(&g);
	check("  the 8th deal: 24 dealt", g.p[CC_WASTE].n, 24);
	empty(&h);
	h.draw = 3;
	set(&h, CC_STOCK, 0, "Ac 2c");
	h.p[CC_STOCK].down = 2;
	set(&h, CC_WASTE, 0, "9d");
	h.fan = 1;
	set(&h, CC_COL, 0, "Kd");               /* the rest anywhere: only the stock's count matters */
	cc_deal(&h);
	check("draw 3 of 2 left: 2 dealt, fan 2", h.p[CC_WASTE].n * 10 + h.fan, 32);
	check("  A♣ home: the fan 1", cc_move(&h, CC_WASTE, 1, CC_HOME + 3) * 10 + h.fan, 11);
	check("  undo: the fan 2 again", cc_undo(&h) * 10 + h.fan, 12);
	check("  undo the deal: the stock's 2, the fan 1", cc_undo(&h) * 100 + h.p[CC_STOCK].n * 10 + h.fan, 121);
	cc_free(&h);

	/* random games: every legal move kept the deck sound; all undone: the deal again */
	int ok_sound = 1, ok_back = 1, ok_moves = 1, deep = 0, ok_won = 1;
	static int m[600][3];
	srand(7);
	for (uint32_t s = 1; s <= 300; s++) {
		cc_new(&g, s & 1 ? 1 : 3, s * 2246822519u);
		g0 = g;
		for (int step = 0; step < 400 && g.state != CC_WON; step++) {
			int k = legal(&g, m, 600);
			int r = rand() % (k + 2);
			if (r >= k) cc_deal(&g);
			else cc_move(&g, m[r][0], m[r][1], m[r][2]);
			if (!sound(&g)) ok_sound = 0;
			if (g.moves != g.nh) ok_moves = 0;
		}
		if (g.nh > deep) deep = g.nh;
		while (cc_undo(&g)) {}
		if (!same(&g, &g0) || g.moves || g.fan != g0.fan) ok_back = 0;
		if (cc_won(&g)) ok_won = 0;
	}
	cc_free(&g);
	check("300 random games: the deck sound after every move", ok_sound, 1);
	check("  the moves = the history", ok_moves, 1);
	check("  every move undone: the deal as it was", ok_back, 1);
	check("  the history grew past 256", deep > 256, 1);
	check("  undone: not won", ok_won, 1);

	{                                     /* nothing hidden, a card in the stock or the waste: not ready */
		struct cards a;
		cc_new(&a, 1, 5);
		for (int c = CC_COL; c < CC_PILES; c++) a.p[c].down = 0;
		a.state = CC_PLAY;
		int st = cc_auto_ready(&a);
		cc_deal(&a);
		a.p[CC_STOCK].n = 0;
		int wa = cc_auto_ready(&a);
		check("nothing hidden but the stock or the waste: not ready", st + wa, 0);
		cc_free(&a);
	}

	/* an easy deck: A..6 in the stock, 7..K in the columns, each column rising downwards: won by going home */
	{
		static const char *stock[24] = { "As", "Ah", "Ad", "Ac", "2s", "2h", "2d", "2c", "3s", "3h", "3d", "3c",
		                                 "4s", "4h", "4d", "4c", "5s", "5h", "5d", "5c", "6s", "6h", "6d", "6c" };
		int up[28], k = 0;                   /* 7♠ 7♥ … K♣ */
		for (int r = 6; r <= 12; r++) for (int su = 0; su < 4; su++) up[k++] = su * 13 + r;
		int col[7][7], cn[7] = { 0 };        /* column c: k + 1 cards; the lowest on top */
		k = 27;
		for (int c = 0; c < 7; c++) for (int i = 0; i <= c; i++) col[c][i] = up[k--];
		int i = 0;
		for (int r = 0; r < 7; r++) for (int c = r; c < 7; c++) ord[i++] = (uint8_t)col[c][cn[c]++];
		for (int j = 0; j < 24; j++) ord[28 + j] = (uint8_t)card(stock[j]);
		cc_new_order(&g, 1, ord);
		check("the easy deck: 52 different cards", sound(&g), 1);
		int homes = 0;
		for (int j = 0; j < 24; j++) { cc_deal(&g); homes += cc_move(&g, CC_WASTE, 1, cc_home_of(&g, CC_WASTE)); }
		check("  its 24 stock cards home one by one", homes, 24);
		int ready_at = -1, steps = 0;
		for (; steps < 60 && g.state != CC_WON; steps++) {
			if (cc_auto_ready(&g)) { ready_at = steps; break; }
			for (int c = CC_COL; c < CC_PILES; c++) if (cc_home_of(&g, c) >= 0) { cc_move(&g, c, 1, cc_home_of(&g, c)); break; }
		}
		check("  the columns' tops home until nothing hidden: ready to finish", ready_at > 0, 1);
		check("  not ready while cards are hidden (one step before)", (cc_undo(&g), cc_auto_ready(&g)), 0);
		while (g.state != CC_WON && (cc_auto_ready(&g) ? cc_auto_step(&g) : cc_move(&g, CC_COL, 1, cc_home_of(&g, CC_COL)) || cc_auto_step(&g))) {}
		check("  finished by itself: won", g.state * 100 + cc_won(&g), CC_WON * 100 + 1);
		check("  won: no deal, no move", cc_deal(&g) + cc_auto_step(&g) + cc_move(&g, CC_HOME, 1, CC_COL), 0);
		check("  undo: playing again", cc_undo(&g) * 10 + g.state, 10 + CC_PLAY);
		cc_free(&g);
	}

	/* the spacing */
	empty(&h);
	set(&h, CC_COL, 3, "9h 2c 3d Kc Qh Jc");
	int dn, up;
	cc_spacing(&h, CC_COL, 108, 350, &dn, &up);
	check("a short column: 8 and 24", dn * 100 + up, 824);
	set(&h, CC_COL, 6, "2h 3c 4d 5s 6c 7d Kc Qh Js Td 9c 8h 7s 6h 5c 4h 3s 2d As");
	cc_spacing(&h, CC_COL, 108, 350, &dn, &up);
	check("6 down and K..A in 350 px: up 16, all inside", up * 1000 + (6 * dn + 12 * up + 108 <= 350), 16001);
	set(&h, CC_COL, 6, "2h 3c 4d 5s 6c 7d Kc Qh Js Td 9c 8h 7s 6h 5c 4h");
	cc_spacing(&h, CC_COL, 108, 250, &dn, &up);
	check("6 down and K..4 in 250 px: up 12, the face-down closer, inside", up == 12 && dn < 8 && 6 * dn + 9 * up + 108 <= 250, 1);

	/* the records */
	struct cc_best b;
	cc_best_clear(&b);
	check("records: a line read", cc_best_line(&b, "cards.best1 = 271 20261211") * 1000 + b.secs[1], 1271);
	check("  another game's: no", cc_best_line(&b, "mines.best1 = 10 20261211"), 0);
	check("  a wrong mode or time: no", cc_best_line(&b, "cards.best2 = 10 1") + cc_best_line(&b, "cards.best0 = 0 1") + cc_best_line(&b, "cards.best0 = 6000 1"), 0);
	check("  draw 3, worse: kept", cc_best_put(&b, 3, 300, 20261212) * 1000 + b.secs[1], 271);
	check("  draw 3, the same: kept", cc_best_put(&b, 3, 271, 20261212) * 100000000 + b.day[1], 20261211);
	check("  draw 3, better: taken", cc_best_put(&b, 3, 200, 20261212) * 1000 + b.secs[1], 1200);
	check("  draw 1, the first: taken there", cc_best_put(&b, 1, 500, 20261212) * 1000 + b.secs[0], 1500);
	check("  zero: no", cc_best_put(&b, 1, 0, 1), 0);

	printf("cardhost: %d checks ok, %d wrong\n", n - bad, bad);
	return bad != 0;
}
