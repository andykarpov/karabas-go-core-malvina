/* О21.9 o21tictac: the rules and the computer of noughts and crosses on the PC. tthost <games a pair of levels> |
 * tthost --rules: positions for ttrules.py. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ttcore.h"

static struct tt_game g, h;
static int bad, done, win;
static uint32_t seed = 77;
static uint32_t any(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed >> 8; }
static void ok(const char *w, long got, long want)
{
	done++;
	if (got == want) return;
	bad++;
	printf("  %s: %ld, not %ld\n", w, got, want);
}
static void positions(void)
{
	for (int k = 0; k < 240; k++) {
		tt_start(&g, k % 3);
		for (;;) {
			char t[TT_TEXT], s[4] = "";
			int st = tt_state(&g, &win), c = 0, m;
			/* (vanishing games: the long ones are looked at by their ends only) */
			if (st || g.rules != TT_VANISH || g.ply < 14 || g.ply > 96) {
				printf("%d ", g.rules);
				for (int i = 0; i < g.ply; i++) { tt_text(g.rules, g.log[i], t); printf("%s%s", i ? "," : "", t); }
				printf("%s ", g.ply ? "" : "-");
				for (m = 0; m < TT_CELLS; m++) if (tt_legal(&g, m)) { tt_text(g.rules, m, t); printf("%s%s", c++ ? "," : "", t); }
				if (tt_fade(&g) >= 0) tt_text(g.rules, tt_fade(&g), s);
				printf("%s %d %d %s\n", c ? "" : "-", st, win, s[0] ? s : "-");
			}
			if (st) break;
			int tries = 0;                  /* those of vanishing keep from a three: so some last to the end */
			do {
				m = (int)(any() % TT_CELLS);
				if (!tt_legal(&g, m)) continue;
				tt_make(&g, m);
				st = tt_state(&g, &win);
				tt_unmake(&g);
				if (st != TT_THREE || g.rules != TT_VANISH || k % 6 == 1 || tries > 200) break;
			} while (++tries);
			tt_make(&g, m);
		}
	}
}
static void games(void)                 /* random moves: the texts, all taken back */
{
	int wrong = 0;
	for (int k = 0; k < 300; k++) {
		tt_start(&g, k % 3);
		static struct tt_game was[TT_LONG_AT + 1];
		while (!tt_state(&g, &win)) {
			int m;
			char t[TT_TEXT];
			do m = (int)(any() % TT_CELLS); while (!tt_legal(&g, m));
			tt_text(g.rules, m, t);
			if (tt_parse(&g, t) != m) wrong++;
			was[g.ply] = g;
			tt_make(&g, m);
		}
		while (g.ply) {
			tt_unmake(&g);
			h = was[g.ply];
			if (memcmp(g.b, h.b, sizeof g.b) || memcmp(g.won, h.won, sizeof g.won) || g.side != h.side || tt_field(&g) != tt_field(&h)) wrong++;
		}
	}
	ok("random games: the texts, the moves taken back", wrong, 0);
}
static int after(int r, const char *fen, const char *m)  /* the state after the move: -1 a wrong one, -3 a wrong position */
{
	if (!tt_fen(&g, r, fen)) return -3;
	int q = tt_parse(&g, m);
	if (q < 0) return -1;
	tt_make(&g, q);
	return tt_state(&g, &win);
}
static void named(void)
{
	uint8_t l[9];
	ok("a row", after(TT_PLAIN, "a1,a2,b1,b2", "c1") * 10 + win, TT_THREE * 10);
	ok("  by the noughts", after(TT_PLAIN, "a3,a1,c3,b1,b2", "c1") * 10 + win, TT_THREE * 10 + 1);
	ok("two lines at once: five squares", (after(TT_PLAIN, "a3,b1,b3,b2,c1,a1,c2,a2", "c3"), tt_line(&g, l)), 5);
	ok("a full field: a draw", after(TT_PLAIN, "b2,a3,a2,c2,b3,b1,a1,c3", "c1") * 10 + win, TT_FULL * 10 - 1);
	ok("a taken square", after(TT_PLAIN, "b2", "b2"), -1);
	ok("vanishing: nothing goes before the fourth", (tt_fen(&g, TT_VANISH, "b2,a2,c2,c1,a3"), tt_fade(&g)), -1);
	ok("  then the oldest", (tt_fen(&g, TT_VANISH, "b2,a2,c2,c1,a3,b3"), tt_fade(&g)), 4);
	ok("  its square not yet free", after(TT_VANISH, "b2,a2,c2,c1,a3,b3", "b2"), -1);
	ok("  three with the one that goes: no win", after(TT_VANISH, "b2,a2,c3,c1,a3,b3", "a1"), TT_PLAY);
	ok("  three of the new: a win", after(TT_VANISH, "b2,a3,a1,c3,b1,a2", "c1") * 10 + win, TT_THREE * 10);
	ok("nine: the first anywhere", (tt_start(&g, TT_NINE), tt_field(&g)), -1);
	ok("  the square names the field", (tt_fen(&g, TT_NINE, "e4"), tt_field(&g)), 7);
	ok("  not another", after(TT_NINE, "e4", "a1"), -1);
	ok("  in it", after(TT_NINE, "e4", "d1"), TT_PLAY);
	ok("wrong texts", tt_parse(&g, "") + tt_parse(&g, "a") + tt_parse(&g, "a0") + tt_parse(&g, "j1") + tt_parse(&g, "A1") + tt_parse(&g, "a1 "), -6);
	tt_start(&g, TT_PLAIN);
	ok("  of 3 x 3", tt_parse(&g, "d1") + tt_parse(&g, "a4"), -2);
	ok("wrong positions", tt_fen(&g, 0, "") + tt_fen(&g, 0, "b2,b2") + tt_fen(&g, 0, "b2;a1") + tt_fen(&g, 0, "b2,") + tt_fen(&g, 0, "a1,a2,b1,b2,c1"), 0);
}
static struct tt_tt tt[1 << 12];
static struct tt_answer r;
static const struct tt_level L[3] = TT_LEVELS;
static int thinks(int v)                /* the level's move in g */
{
	struct tt_ask q = { L[v].nodes, L[v].depth[g.rules], L[v].noise[g.rules], tt, 12, any() | 1, 0 };
	if (!tt_think(&g, &q, &r) || !tt_legal(&g, r.m)) { ok("a legal move", 0, 1); return -1; }
	return r.m;
}
static int lost, met;
static void all(int me)                 /* plain: the strong one against every answer */
{
	if (tt_state(&g, &win)) { met++; lost += win == (me ^ 1); return; }
	if (g.side == me) {
		int m = thinks(2);
		if (m < 0) { lost++; return; }
		tt_make(&g, m);
		all(me);
		tt_unmake(&g);
		return;
	}
	for (int m = 0; m < 9; m++) if (tt_legal(&g, m)) { tt_make(&g, m); all(me); tt_unmake(&g); }
}
static const char *best(int rl, const char *fen, int v)
{
	static char t[TT_TEXT];
	if (!tt_fen(&g, rl, fen)) return "bad";
	tt_text(rl, thinks(v), t);
	return t;
}
static int brute(int depth, int ply)     /* the value by the rules alone: 30000 - 8 a ply for a win, 0 else */
{
	int best = -32000;
	for (int m = 0; m < TT_CELLS; m++) {
		if (!tt_legal(&g, m)) continue;
		tt_make(&g, m);
		int st = tt_state(&g, &win), v = st == TT_THREE ? 30000 - ply * 8 : st || depth < 2 ? 0 : -brute(depth - 1, ply + 1);
		tt_unmake(&g);
		if (v > best) best = v;
	}
	return best;
}
static void exact(void)                 /* random positions: the computer's value is that of every line looked at */
{
	static const int deep[3] = { 9, 6, 3 };
	int wrong = 0, won = 0, lost_ = 0;
	for (int k = 0; k < 450; k++) {
		int kind = k % 3, moves = kind == TT_NINE ? 25 + (int)(any() % 25) : kind == TT_PLAIN ? 2 + (int)(any() % 5) : 5 + (int)(any() % (k % 2 ? 4 : 92));
		do {
			tt_start(&g, kind);
			while (g.ply < moves && !tt_state(&g, &win)) {
				int m;
				do m = (int)(any() % TT_CELLS); while (!tt_legal(&g, m));
				tt_make(&g, m);
				if (kind == TT_VANISH && tt_state(&g, &win) == TT_THREE && any() % 20) tt_unmake(&g);
			}
		} while (tt_state(&g, &win));
		struct tt_ask q = { 0, deep[kind], 0, tt, 12, 1, 0 };
		if (!tt_think(&g, &q, &r)) { wrong++; continue; }
		int v = brute(deep[kind], 0), s = r.score;
		if (kind == TT_NINE && s < 28000 && s > -28000) s = 0;
		if (s != v) wrong++;
		won += v > 0;
		lost_ += v < 0;
		if (v > 0) { tt_make(&g, r.m); if (v == 30000 && tt_state(&g, &win) != TT_THREE) wrong++; }
	}
	ok("random positions: the value as by every line looked at", wrong, 0);
	ok("  wins and losses among them", won > 50 && lost_ > 20, 1);
}
static void leader(void)                /* nine fields: who holds two fields more stands better, whoever is to move */
{
	int wrong = 0, seen[2] = { 0, 0 };
	for (int k = 0; k < 3000; k++) {
		int moves = 20 + (int)(any() % 20), own[2] = { 0, 0 };
		tt_start(&g, TT_NINE);
		while (g.ply < moves && !tt_state(&g, &win)) {
			int m;
			do m = (int)(any() % TT_CELLS); while (!tt_legal(&g, m));
			tt_make(&g, m);
		}
		if (tt_state(&g, &win)) continue;
		for (int f = 0; f < 9; f++) if (g.won[f] == 1 || g.won[f] == 2) own[g.won[f] - 1]++;
		int d = own[g.side] - own[g.side ^ 1];
		struct tt_ask q = { 0, 2, 0, tt, 12, 1, 0 };
		if ((d < 2 && d > -2) || !tt_think(&g, &q, &r)) continue;
		seen[g.side]++;
		if ((r.score > 0) != (d > 0)) wrong++;
	}
	ok("nine: two fields more are better, for both sides", wrong * 20 < seen[0] + seen[1] && seen[0] > 20 && seen[1] > 20, 1);
	if (wrong) printf("o21tictac: nine: %d of %d such positions valued otherwise\n", wrong, seen[0] + seen[1]);
}
static void computer(int count)
{
	exact();
	leader();
	ok("easy: makes its three", !strcmp(best(TT_PLAIN, "a1,a2,b1,b2", 0), "c1"), 1);
	ok("normal: stops the other's", !strcmp(best(TT_PLAIN, "a1,b2,b1", 1), "c1"), 1);
	ok("  makes its own first", !strcmp(best(TT_PLAIN, "a1,a2,b1,b2", 1), "c1"), 1);
	ok("strong: a fork seen", strchr("ab", *best(TT_PLAIN, "a1,b2,c3", 2)) && strcmp(best(TT_PLAIN, "a1,b2,c3", 2), "a3"), 1);
	for (int me = 0; me < 2; me++) { tt_start(&g, TT_PLAIN); all(me); }
	ok("plain: the strong one never loses", lost, 0);
	printf("o21tictac: plain: the strong one against every answer: %d games\n", met);
	tt_fen(&g, TT_NINE, "e5,d6,c8,i6");
	struct tt_ask q = { 100000, 0, 0, tt, 12, 1, 0 };
	static volatile int stop = 1;
	h = g;
	q.stop = &stop;
	ok("stopped", tt_think(&g, &q, &r), 0);
	q.stop = 0;
	q.nodes = 700;
	ok("the budget kept", tt_think(&g, &q, &r) && r.nodes <= 700, 1);
	ok("  the game as before", memcmp(&g, &h, sizeof g), 0);
	for (int k = 0; k < 3 && count; k++)
		for (int hi = 1; hi < 3; hi++) {
			int w = 0, d = 0, l = 0, ply = 0, first = 0;
			for (int i = 0; i < count * 2; i++) {
				tt_start(&g, k);
				while (!tt_state(&g, &win)) { int m = thinks(g.side == (i & 1) ? hi : hi - 1); if (m < 0) return; tt_make(&g, m); }
				ply += (int)g.ply;
				first += win == 0;
				if (win < 0) d++; else if (win == (i & 1)) w++; else l++;
			}
			printf("o21tictac: rules %d: level %d against %d: %d wins, %d losses, %d draws (crosses won %d); a game %d moves\n", k, hi, hi - 1, w, l, d, first, ply / (count * 2));
			ok("the higher level is stronger", w > l, 1);
		}
}
int main(int argc, char **argv)
{
	if (argc > 1 && !strcmp(argv[1], "--rules")) { positions(); return 0; }
	games();
	named();
	computer(argc > 1 ? atoi(argv[1]) : 4);
	printf("o21tictac host: %d checks, %d failed\n", done, bad);
	return bad != 0;
}
