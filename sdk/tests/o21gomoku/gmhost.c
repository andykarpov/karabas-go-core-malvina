/* О21.7 o21gomoku: the rules and the computer of Gomoku on the PC. gmhost <games a pair of levels> | gmhost --rules:
 * positions for gmrules.py. gmai.c is built in (AI: its path): its tables are looked at. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include AI

static struct gm_game g, h;
static int bad, done;
static uint32_t seed = 77;
static uint32_t any(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed >> 8; }
static void ok(const char *w, long got, long want)
{
	done++;
	if (got == want) return;
	bad++;
	printf("  %s: %ld, not %ld\n", w, got, want);
}
static void positions(void)             /* stones thick in a part of the board, the edges too */
{
	for (int k = 0; k < 500; k++) {
		int x0 = (int)(any() % 8), y0 = (int)(any() % 8), dense = 2 + (int)(any() % 4);
		gm_start(&g, GM_RENJU);
		for (int i = 0; i < 64; i++) {
			int q = gm_cell(x0 + i % 8, y0 + i / 8), r = (int)(any() % 10);
			if (r < dense) g.b[q] = 1; else if (r == 9 || (r == 8 && k % 2)) g.b[q] = 2;
		}
		struct gm_game was = g;
		char a[226], s[226];
		for (int i = 0; i < 225; i++) {
			int q = gm_cell(i % 15, i / 15);
			a[i] = ".xo"[g.b[q]];
			s[i] = g.b[q] ? '.' : (char)(64 + gm_ban(g.b, q) + 4 * gm_wins(g.b, GM_RENJU, q, 0) + 8 * gm_wins(g.b, GM_RENJU, q, 1) + 16 * gm_wins(g.b, GM_EXACT, q, 1));
		}
		a[225] = s[225] = 0;
		if (memcmp(&was, &g, sizeof g)) strcpy(s, "changed");
		printf("%s %s\n", a, s);
	}
}
struct snap { uint16_t code[4][GM_CELLS]; struct at at[GM_CELLS]; struct now now; uint32_t lo, hi; int stones; };
static int kept(int n)                  /* the computer's tables: n stones put = made anew; taken back = as before */
{
	static struct snap s[4];
	struct gm_game p = g;
	for (int i = 0; i < n; i++) gm_unmake(&p);
	memset(s, 0, sizeof s);
	for (int k = 0; k < 4; k++) {
		if (!k || k == 3) setup(k ? &g : &p);
		if (k == 1) for (int32_t i = p.ply; i < g.ply; i++) put(g.log[i], (int)(i & 1));
		if (k == 2) for (int32_t i = g.ply; i-- > p.ply;) take(g.log[i], (int)(i & 1));
		memcpy(s[k].code, code, sizeof code);
		memcpy(s[k].at, at, sizeof at);
		s[k].now = now; s[k].lo = lo; s[k].hi = hi; s[k].stones = stones;
		for (int q = 0; q < GM_CELLS; q++) if (b[q]) for (int d = 0; d < 4; d++) s[k].code[d][q] = 0;   /* (a stone's own code is not looked at) */
	}
	return !memcmp(s, s + 2, sizeof *s) && !memcmp(s + 1, s + 3, sizeof *s);
}
static void games(int count)            /* random moves near the others: the texts, the ends, all taken back; the computer's tables kept = made anew */
{
	int ends[4] = { 0 }, banned = 0;
	for (int k = 0; k < count; k++) {
		int st, win, wrong = 0;
		gm_start(&g, k % 3);
		gm_start(&h, k % 3);
		while (!(st = gm_state(&g, &win))) {
			int q, n = 0;
			for (;;) {
				q = gm_cell((int)(any() % 15), (int)(any() % 15));
				if (n++ < 400 && g.ply && !((g.b[q - 1] | g.b[q + 1] | g.b[q - 16] | g.b[q + 16]) & 3)) continue;
				if (gm_legal(&g, q)) break;
				if (!g.b[q]) banned++;
			}
			char t[GM_TEXT];
			gm_text(q, t);
			if (gm_parse(&g, t) != q) wrong++;
			gm_make(&g, q);
			if (g.ply % 9 == 0 && !kept(9)) wrong++;
		}
		ends[st]++;
		if (st == GM_FIVE) {
			uint8_t l[GM_CELLS];
			int n = gm_line(&g, l), five = 0;
			for (int i = 0; i < n; i++) five += g.b[l[i]] == (g.side ^ 1) + 1;
			if (n < 5 || five != n || win != (g.side ^ 1)) wrong++;
			for (int i = 0; i < n; i++) for (int j = 0; j < i; j++) if (l[i] == l[j]) wrong++;
		}
		while (g.ply) gm_unmake(&g);
		if (memcmp(g.b, h.b, sizeof g.b) || g.side) wrong++;
		ok("a random game", wrong, 0);
	}
	printf("o21gomoku: random games: five %d, full %d, nowhere to go %d; %d forbidden points met\n", ends[GM_FIVE], ends[GM_FULL], ends[GM_NONE], banned);
}
static int win;
static int after(int r, const char *fen, const char *m)  /* the state after the move: -1 a wrong one, -3 a wrong position */
{
	if (!gm_fen(&g, r, fen)) return -3;
	int q = gm_parse(&g, m);
	if (q < 0) return -1;
	gm_make(&g, q);
	return gm_state(&g, &win);
}
static void full(int r, int left)       /* a board without a five, left points short */
{
	gm_start(&g, r);
	uint8_t q[2][GM_MAX];
	int n[2] = { 0, 0 };
	for (int y = 0; y < 15; y++) for (int x = 0; x < 15; x++) {
		int c = (x + 2 * y) % 4 > 1;
		q[c][n[c]++] = (uint8_t)gm_cell(x, y);
	}
	int a = 0, z = 0, big = n[1] > n[0];
	while (g.ply < GM_MAX - left) gm_make(&g, g.side ? (z < n[!big] ? q[!big][z++] : q[big][a++]) : a < n[big] ? q[big][a++] : q[!big][z++]);
}
static void ends(void)
{
#define FOUR "a1,h1,b1,h3,c1,h5,d1,h7"
	ok("four in a row: not over", after(GM_FREE, "a1,h1,b1,h3,c1,h5", "d1"), GM_PLAY);
	ok("five: over", after(GM_FREE, FOUR, "e1") * 10 + win, GM_FIVE * 10);
	ok("  by white", after(GM_FREE, "o15," FOUR, "e1") * 10 + win, GM_FIVE * 10 + 1);
	ok("a column", after(GM_FREE, "o15,h1,o14,h3,o13,h5,o12,h7", "o11"), GM_FIVE);
	ok("the slants", after(GM_FREE, "a1,h1,b2,h3,c3,h5,d4,h7", "e5") * 10 + after(GM_FREE, "o1,h1,n2,h3,m3,h5,l4,h7", "k5"), GM_FIVE * 11);
	ok("not over the edge", after(GM_FREE, "o5,h1,n5,h3,m5,h8,a4,h7", "b4"), GM_PLAY);
#define SIX "a1,h1,b1,h3,c1,h5,e1,h7,f1,h9"
	ok("six: wins by the first rules", after(GM_FREE, SIX, "d1"), GM_FIVE);
	{ uint8_t l[GM_CELLS]; ok("  all six marked", gm_line(&g, l), 6); }
	ok("  not by the second", after(GM_EXACT, SIX, "d1"), GM_PLAY);
	{ uint8_t l[GM_CELLS]; ok("  nothing marked", gm_line(&g, l), 0); }
	ok("  in renju black may not", after(GM_RENJU, SIX, "d1"), -1);
	ok("  white may and wins", after(GM_RENJU, "o15,a1,h1,b1,h3,c1,h5,e1,h7,f1,h9", "d1") * 10 + win, GM_FIVE * 10 + 1);
	ok("five and six at once: renju's black wins", after(GM_RENJU, "a1,h1,b1,h3,c1,h5,e1,h7,f1,i9,d2,j9,d3,k2,d4,k3,d5,k5", "d1") * 10 + win, GM_FIVE * 10);
	ok("two threes", (gm_fen(&g, GM_RENJU, "h8,a1,i8,a3,j9,a5,j10,a7"), gm_ban(g.b, gm_cell(9, 7))), GM_THREES);
	ok("  one blocked: allowed", (gm_fen(&g, GM_RENJU, "h8,a1,i8,a3,j9,a5,j10,j11"), gm_ban(g.b, gm_cell(9, 7))), GM_OK);
	ok("  white may", (gm_fen(&g, GM_RENJU, "a1,h8,a3,i8,a5,j9,a7,j10,c15"), gm_legal(&g, gm_cell(9, 7))), 1);
	ok("two fours", (gm_fen(&g, GM_RENJU, "g8,a1,h8,a3,i8,a5,j9,a7,j10,a9,j11,a11"), gm_ban(g.b, gm_cell(9, 7))), GM_FOURS);
	ok("  in one line", (gm_fen(&g, GM_RENJU, "e8,a1,g8,a3,h8,a5,k8,a7"), gm_ban(g.b, gm_cell(8, 7))), GM_FOURS);
	ok("a four and a three: allowed", (gm_fen(&g, GM_RENJU, "g8,f8,h8,a3,i8,a5,j9,a7,j10,a9"), gm_ban(g.b, gm_cell(9, 7))), GM_OK);
	for (int k = 0; k < 2; k++) {
		full(k ? GM_EXACT : GM_FREE, 1);
		ok("a point left: not over", gm_state(&g, &win), GM_PLAY);
		full(k ? GM_EXACT : GM_FREE, 0);
		ok("a full board: a draw", gm_state(&g, &win) * 10 + win, GM_FULL * 10 - 1);
	}
	full(GM_FREE, 1);                       /* the last point: six for black (of the board's stones one more put there) */
	{
		int last = 17;
		while (g.b[last]) last++;
		int f = (last & 15) < 8 ? 1 : -1;
		for (int i = 1; i < 6; i++) g.b[last + i * f] = 1;
		g.rules = GM_RENJU;
		g.side = 0;
		g.log[g.ply - 1] = (uint8_t)(last + 7 * f);
		ok("renju: the only point left is forbidden: a draw", gm_state(&g, &win) * 10 + win, GM_NONE * 10 - 1);
	}
	gm_start(&g, GM_FREE);
	ok("wrong texts", gm_parse(&g, "") + gm_parse(&g, "h") + gm_parse(&g, "h0") + gm_parse(&g, "h16") + gm_parse(&g, "p1") + gm_parse(&g, "H8") + gm_parse(&g, "h8 ") + gm_parse(&g, "h08") + gm_parse(&g, "h115"), -9);
	ok("  good ones", gm_parse(&g, "a1") * 1000 + gm_parse(&g, "o15"), gm_cell(0, 14) * 1000 + gm_cell(14, 0));
	ok("  a stone there", after(GM_FREE, "h8", "h8"), -1);
	ok("wrong positions", gm_fen(&g, 0, "") + gm_fen(&g, 0, "h8,h8") + gm_fen(&g, 0, "h8;i8") + gm_fen(&g, 0, "h8,") + gm_fen(&g, 0, "h8,q1"), 0);
}
static struct gm_tt tt[1 << 12];
static struct gm_answer r;
static const char *best(int rl, const char *fen, uint32_t n, int deep)
{
	static char t[GM_TEXT + 1];
	struct gm_ask q = { n, 0, 0, deep, tt, 12, 1, 0 };
	strcpy(t, "-");
	if (!gm_fen(&g, rl, fen)) return "bad";
	if (gm_think(&g, &q, &r)) gm_text(r.m, t);
	return t;
}
static const struct { uint32_t nodes; int noise, fours; } L[3] = GM_LEVELS;
static void computer(int count)
{
	ok("the centre first", (gm_start(&g, 0), gm_think(&g, &(struct gm_ask){ 100, 0, 0, 0, tt, 12, 1, 0 }, &r), r.m), gm_cell(7, 7));
	ok("makes its five", !strcmp(best(GM_FREE, FOUR, 100, 0), "e1"), 1);
	ok("  before it stops the other's", !strcmp(best(GM_FREE, "a1,h1,b1,h2,c1,h3,d1,h4", 100, 0), "e1"), 1);
	ok("stops a five", !strcmp(best(GM_FREE, "o15," "a1,h3,b1,h5,c1,i7,d1", 100, 0), "e1"), 1);
	ok("stops an open three", strchr("eim", *best(GM_FREE, "f8,a1,g8,c3,h8", 600, 0)) != 0, 1);
	ok("an open four wins", (best(GM_FREE, "f8,a1,g8,c3,h8,e12", 600, 0), r.score > 28000), 1);
	ok("a win by fours", (best(GM_FREE, "h8,g8,i8,a1,j8,a3,k9,a5,k10,a7,k11,k12", 2000, 8), r.score > 28000 && r.m == gm_cell(10, 7) && !r.depth), 1);
	ok("  not before the other's five is stopped", !strcmp(best(GM_FREE, "h8,a1,i8,b1,j8,c1,k9,d1,k10,g8,k11,o15", 2000, 8), "e1"), 1);
	ok("  exactly five: not six", strcmp(best(GM_EXACT, SIX, 300, 0), "d1") != 0, 1);
	ok("  white in renju makes six", !strcmp(best(GM_RENJU, "o15,a1,h1,b1,h3,c1,h5,e1,h7,f1,h9", 300, 0), "d1"), 1);
	ok("renju: black does not go where it may not", (best(GM_RENJU, "h8,a1,i8,a3,j9,a5,j10,a7", 1000, 4), gm_legal(&g, r.m)), 1);
	ok("renju: white wins where black may not stop it", !strcmp(best(GM_RENJU, "h8,h6,i8,g5,j9,f4,j10,a15,e3", 800, 6), "i7") && r.score > 28000, 1);
	gm_fen(&g, GM_FREE, "h8,i9,g7,f6,h9,h7,g8");
	gm_start(&h, GM_FREE);
	for (int q = 17; q < 256; q++) if (g.b[q] == 1 || g.b[q] == 2) h.b[q] = g.b[q] ^ 3;
	g.side = 0;
	h.side = 1;
	ok("the value is the same for both colours", gm_eval(&g), gm_eval(&h));
	gm_fen(&g, GM_FREE, "h8,i9,g7,f6");
	struct gm_ask q = { 100000, 0, 0, 6, tt, 12, 1, 0 };
	static volatile int stop = 1;
	q.stop = &stop;
	ok("stopped", gm_think(&g, &q, &r), 0);
	q.stop = 0;
	q.nodes = 700;
	ok("the budget kept", gm_think(&g, &q, &r) && r.nodes <= 700, 1);
	ok("  the game as before", g.ply, 0);
	for (int hi_ = 1; hi_ < 3 && count; hi_++) {
		int w = 0, d = 0, lost = 0, st, wn, ply = 0;
		for (int k = 0; k < count * 6; k++) {
			int strong = k / 3 & 1;
			gm_start(&g, k % 3);
			static int op[3][3];            /* an opening of its own, played by both sides */
			if (!strong) for (int i = 0; i < 3; i++) do op[k % 3][i] = gm_cell(5 + (int)(any() % 5), 5 + (int)(any() % 5));
				while ((i && op[k % 3][i] == op[k % 3][0]) || (i > 1 && op[k % 3][i] == op[k % 3][1]));
			for (int i = 0; i < 3; i++) gm_make(&g, op[k % 3][i]);
			while (!(st = gm_state(&g, &wn))) {
				int v = g.side == strong ? hi_ : hi_ - 1;
				struct gm_ask x = { L[v].nodes, 0, L[v].noise, L[v].fours, tt, 12, any() | 1, 0 };
				if (!gm_think(&g, &x, &r) || !gm_legal(&g, r.m)) { ok("a move", 0, 1); return; }
				gm_make(&g, r.m);
			}
			ply += (int)g.ply;
			if (wn < 0) d++; else if (wn == strong) w++; else lost++;
		}
		printf("o21gomoku: level %d against %d: %d wins, %d losses, %d draws; a game %d moves\n", hi_, hi_ - 1, w, lost, d, ply / (count * 12));
		ok("the higher level is stronger", w > lost + count, 1);
	}
}
int main(int argc, char **argv)
{
	if (argc > 1 && !strcmp(argv[1], "--rules")) { positions(); return 0; }
	games(150);
	ends();
	computer(argc > 1 ? atoi(argv[1]) : 2);
	printf("o21gomoku host: %d checks, %d failed\n", done, bad);
	return bad != 0;
}
