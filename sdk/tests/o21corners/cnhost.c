/* О21.6 o21corners: the rules and the computer of Corners on the PC. cnhost <games a pair of levels> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cncore.h"

static struct cn_game g, h;
static int bad, done;
static uint32_t seed = 77;
static uint32_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed >> 8; }
static void ok(const char *w, long got, long want)
{
	done++;
	if (got == want) return;
	bad++;
	printf("  %s: %ld, not %ld\n", w, got, want);
}
static long perft(int n)                /* only moves: no end of a game looked at */
{
	struct cn_move *l = malloc(CN_MOVES * sizeof *l);
	int k = cn_legal(&g, l);
	long s = 0;
	if (n == 1) { free(l); return k; }
	while (k--) { cn_make(&g, l[k]); s += perft(n - 1); cn_unmake(&g); }
	free(l);
	return s;
}
static void perfts(void)                /* the numbers: an independent count (sets of cells, Python) */
{
	static const struct { int rules; const char *fen; long n[4]; } P[] = {
		{ CN_9, 0, { 12, 144, 2784, 53824 } }, { CN_12, 0, { 14, 196, 4412, 99597 } }, { CN_SLANT, 0, { 26, 677, 23547, 0 } },
		{ CN_9, "Wa5,c4,d4,e2,f5,b6,d7,g3,h1:Bd5,e5,c6,f3,e7,b3,g7,a8,h4", { 39, 1541, 59311, 0 } },
		{ CN_SLANT, "Wa5,c4,d4,e2,f5,b6,d7,g3,h1:Bd5,e5,c6,f3,e7,b3,g7,a8,h4", { 108, 9564, 925711, 0 } } };
	for (int i = 0; i < 5; i++) {
		if (P[i].fen) ok("the position", cn_fen(&g, P[i].rules, P[i].fen), 1); else cn_start(&g, P[i].rules);
		for (int n = 0; n < 4 && P[i].n[n]; n++) { char w[40]; snprintf(w, sizeof w, "perft %d of %d", n + 1, i); ok(w, perft(n + 1), P[i].n[n]); }
	}
}
static void games(int count)            /* each move by its text, the counts anew, all taken back */
{
	int ends[8] = { 0 };
	for (int k = 0; k < count; k++) {
		static struct cn_move l[CN_MOVES];
		int st, win, n, wrong = 0;
		cn_start(&g, k % 3);
		cn_start(&h, k % 3);
		while (!(st = cn_state(&g, &win))) {
			n = cn_legal(&g, l);
			struct cn_move m = l[rnd() % (uint32_t)n], p;
			for (int j = 0; j < 12 && k % 4; j++) {         /* most go forwards: other ends too */
				struct cn_move q = l[rnd() % (uint32_t)n];
				int a = m.to % 10 - m.to / 10 - m.from % 10 + m.from / 10, b = q.to % 10 - q.to / 10 - q.from % 10 + q.from / 10;
				if (g.side ? b < a : b > a) m = q;
			}
			char t[CN_TEXT];
			cn_text(m, t);
			if (!cn_parse(&g, t, &p) || p.from != m.from || p.to != m.to) wrong++;
			cn_make(&g, m);
			int in[2] = { 0, 0 }, home[2] = { 0, 0 };
			for (int q = 0; q < CN_CELLS; q++) {
				int z = cn_zone(g.rules, q), c = g.b[q] >> 2;
				if (!(g.b[q] & 7) || !z) continue;
				if (z == c + 1) home[c]++; else in[c]++;
			}
			if (memcmp(in, (int[2]){ g.in[0], g.in[1] }, sizeof in) || memcmp(home, (int[2]){ g.home[0], g.home[1] }, sizeof home)) wrong++;
		}
		ends[st]++;
		while (g.ply) cn_unmake(&g);
		if (memcmp(g.b, h.b, sizeof g.b) || g.lo != h.lo || g.hi != h.hi || g.val != h.val || g.side || memcmp(g.man, h.man, sizeof g.man) || memcmp(g.in, h.in, 4)) wrong++;
		ok("a random game", wrong, 0);
	}
	printf("o21corners: random games: corner %d, both %d, stayed %d, counted %d, equal %d, blocked %d\n", ends[CN_CORNER], ends[CN_BOTH], ends[CN_STAY],
	       ends[CN_COUNT], ends[CN_EQUAL], ends[CN_BLOCKED]);
}
static int win;
static int after(int rules, const char *fen, const char *moves)  /* the state after the moves: -1 a wrong one, -2 over before */
{
	char b[100], *t;
	if (!cn_fen(&g, rules, fen)) return -3;
	snprintf(b, sizeof b, "%s", moves);
	for (t = strtok(b, " "); t; t = strtok(0, " ")) {
		struct cn_move m;
		if (g.ply && cn_state(&g, &win)) return -2;
		if (!cn_parse(&g, t, &m)) return -1;
		cn_make(&g, m);
	}
	return cn_state(&g, &win);
}
static void ends(void)
{
#define W8 "Wf6,g6,h6,f7,g7,h7,f8,g8"
	ok("white fills, black far: over", after(CN_9, W8 ",h5:Ba1,d5", "h5-h4 d5-d6 h4-h5 d6-d7"), CN_PLAY);
	ok("  (one free cell left)", g.in[0], 8);
	ok("a step from the corner is not it", after(CN_9, "Wf6,g6,h6,f7,g7,h7,f8,g8,e8:Ba1,d5", "e8-d8 d5-d6"), CN_PLAY);
	ok("white fills the corner", after(CN_9, "Wf6,g6,h6,f7,g7,h7,f8,h8,g5:Ba1,d5", "g5-g4 d5-d4 f8-g8 d4-d3 g4-f4 d3-d4 f4-f5 d4-d3 f5-f6"), -1);
	ok("white fills the corner", after(CN_9, "Wf7,g8:Ba1,d5", "g8-g7"), CN_CORNER);
	ok("  white won", win, 0);
	ok("white fills, black can too: one move more", after(CN_9, "Wf7,e6:Ba1,d3", "e6-f6"), CN_PLAY);
	ok("  it does: a draw", after(CN_9, "Wf7,e6:Ba1,d3", "e6-f6 d3-c3"), CN_BOTH);
	ok("  nobody won", win, -1);
	ok("  it does not: white won", after(CN_9, "Wf7,e6:Ba1,d3", "e6-f6 d3-d4") * 10 + win, CN_CORNER * 10);
	ok("black can by jumps", after(CN_9, "Wf7,e6:Ba1,d4,d5,e5,c5", "e6-f6"), CN_CORNER);
	ok("black first: at once", after(CN_9, "Wf7,e3:Ba1,d3", "e3-e4 d3-c3") * 10 + win, CN_CORNER * 10 + 1);
	ok("4 x 3: the fourth column is the corner's", after(CN_12, "We7,d6:Ba1,h8", "d6-e6") * 10 + win, CN_CORNER * 10);
	ok("  of 3 x 3 not", after(CN_9, "We7,d6:Ba1,h8", "d6-e6"), CN_PLAY);
	ok("move 39 of white's, one at home", after(CN_9, "Wa1,d4:Bd5,h1:38", "d4-e4"), CN_PLAY);
	ok("move 40: lost", after(CN_9, "Wa1,d4:Bd5,h1:39", "d4-e4") * 10 + win, CN_STAY * 10 + 1);
	ok("  gone with it: not", after(CN_9, "Wc3,d4:Bd5,h1:39", "c3-c4"), CN_PLAY);
	ok("move 40 of black's", after(CN_9, "Wd4,e1:Bd5,h8:39", "d4-e4 d5-d6") * 10 + win, CN_STAY * 10);
	ok("the fill before the stay: white's", after(CN_9, "Wf7,e6:Bh8,c4:39", "e6-f6 h8-h7"), -2);
	ok("move 80: more in the corner", after(CN_9, "Wf7,a5:Bd5,h1:79", "a5-a6 h1-g1") * 10 + win, CN_COUNT * 10);
	ok("  black's more", after(CN_9, "Wd7,a5:Ba1,h1:79", "a5-a6 h1-g1") * 10 + win, CN_COUNT * 10 + 1);
	ok("  as many", after(CN_9, "Wd7,a5:Bd5,h1:79", "a5-a6 h1-g1") * 10 + win, CN_EQUAL * 10 - 1);
	ok("  before black's move: not yet", after(CN_9, "Wd7,a5:Bd5,h1:79", "a5-a6"), CN_PLAY);
	ok("no move left", after(CN_9, "Wa1,c2:Bb1,a2,c1,a3,h1", "c2-d2 h1-h2"), CN_PLAY);
	ok("  for black", after(CN_9, "Wg8,h7,f8,h6,e3:Bh8", "e3-e4") * 10 + win, CN_BLOCKED * 10);
	ok("a move wrong: over two, far, onto a piece, the other's, bad texts", cn_fen(&g, CN_9, "Wa1,b1,c1,h1:Be5") && 1, 1);
	struct cn_move m;
	ok("  none taken", cn_parse(&g, "a1-d1", &m) + cn_parse(&g, "a1-a3", &m) + cn_parse(&g, "a1-b1", &m) + cn_parse(&g, "e5-e4", &m) +
	   cn_parse(&g, "a1-b2", &m) + cn_parse(&g, "a1-a1", &m) + cn_parse(&g, "a1a2", &m) + cn_parse(&g, "a1-a2 ", &m) + cn_parse(&g, "", &m) + cn_parse(&g, "i1-a2", &m), 0);
	ok("  on the slant a step", cn_fen(&g, CN_SLANT, "Wa1,b1:Be5") && cn_parse(&g, "a1-b2", &m), 1);
	ok("a chain, over the other's too", cn_fen(&g, CN_9, "Wa1,a2:Ba4,b5,d5") && cn_parse(&g, "a1-e5", &m), 1);
	ok("not over itself", cn_fen(&g, CN_9, "Wb1,e1:Bc1,c8") && cn_parse(&g, "b1-d1", &m) && !cn_parse(&g, "b1-a1 ", &m) && !cn_parse(&g, "b1-f3", &m), 1);
	cn_fen(&g, CN_9, "Wa1,c1:Bh8,f8");
	cn_parse(&g, "a1-a2", &m); cn_make(&g, m);
	ok("the key knows the side to move", (cn_fen(&h, CN_9, "Wa2,c1:Bh8,f8"), h.lo != g.lo && h.hi != g.hi), 1);
	ok("bad positions", cn_fen(&g, CN_9, "Wa1") + cn_fen(&g, CN_9, "Wa1:Ba1") + cn_fen(&g, CN_9, "Wa9:Bh8") + cn_fen(&g, CN_9, "Wa1:Bh8:80") + cn_fen(&g, CN_9, "Wa1:Bh8x") + cn_fen(&g, CN_9, ""), 0);
}
static struct cn_tt tt[1 << 12];
static struct cn_answer r;
static const char *best(int rules, const char *fen, uint32_t nodes)
{
	static char t[CN_TEXT];
	struct cn_ask q = { nodes, 0, 0, tt, 12, 1, 0 };
	strcpy(t, "-");
	if (!cn_fen(&g, rules, fen)) return "bad";
	if (cn_think(&g, &q, &r)) cn_text(r.m, t);
	return t;
}
static void computer(int count)
{
	static const struct { uint32_t nodes; int noise; } L[3] = { { 150, 40 }, { 2000, 6 }, { 10000, 6 } };
	ok("fills the corner", !strcmp(best(CN_9, "Wf7,e6:Bd4,d3", 500), "e6-f6") && r.score > 28000, 1);
	ok("stops the other's draw by winning first", !strcmp(best(CN_9, "Wf7,g5:Bb2,e3", 1000), "g5-g6"), 1);
	ok("out of the corner at move 40", !strcmp(best(CN_9, "Wc3,d6:Bd4,e4:39", 500), "c3-c4") || !strcmp(best(CN_9, "Wc3,d6:Bd4,e4:39", 500), "c3-d3"), 1);
	for (int k = 0; k < 3; k++) {       /* the board turned, the colours changed */
		cn_fen(&g, k, "Wa1,g8,e5:Bf6,e7,d8,a2,c1:30");
		g.side = 1;
		cn_fen(&h, k, "Wc3,d2,e1,h7,f8:Bh8,b1,d4:30");
		ok("the value is the same for both colours", cn_eval(&g), cn_eval(&h));
	}
	cn_start(&g, CN_9);
	struct cn_ask q = { 100000, 0, 0, tt, 12, 1, 0 };
	static volatile int stop = 1;
	q.stop = &stop;
	ok("stopped", cn_think(&g, &q, &r), 0);
	q.stop = 0;
	q.nodes = 700;
	ok("the budget kept", cn_think(&g, &q, &r) && r.nodes <= 700, 1);
	ok("  the game as before", g.ply, 0);
	for (int hi = 1; hi < 3 && count; hi++) {
		int w = 0, d = 0, lo = 0, st, wn, ply = 0, e[8] = { 0 };
		for (int k = 0; k < count * 6; k++) {
			int strong = k / 3 & 1;
			cn_start(&g, k % 3);
			while (!(st = cn_state(&g, &wn))) {
				int v = g.side == strong ? hi : hi - 1;
				struct cn_ask x = { L[v].nodes, 0, L[v].noise, tt, 12, rnd() | 1, 0 };
				if (!cn_think(&g, &x, &r)) { ok("a move", 0, 1); return; }
				cn_make(&g, r.m);
			}
			e[st]++;
			ply += (int)g.ply;
			if (wn < 0) d++; else if (wn == strong) w++; else lo++;
		}
		printf("o21corners: level %d against %d: %d wins, %d losses, %d draws; a game %d moves; a corner filled %d, stayed %d, counted %d\n", hi, hi - 1, w, lo, d,
		       ply / (count * 12), e[CN_CORNER] + e[CN_BOTH], e[CN_STAY], e[CN_COUNT] + e[CN_EQUAL]);
		ok("the higher level is stronger", w > lo + count, 1);
		if (hi == 2) ok("the games end by a corner filled", e[CN_CORNER] + e[CN_BOTH] >= count * 6 - 1, 1);
	}
}
int main(int argc, char **argv)
{
	perfts();
	games(300);
	ends();
	computer(argc > 1 ? atoi(argv[1]) : 2);
	printf("o21corners host: %d checks, %d failed\n", done, bad);
	return bad != 0;
}
