/* О21.5 o21checkers: ckcore.c and ckai.c on the PC: the numbers of moves known for the three kinds of rules, random games
 * taken back move by move, the rules' corners, the notation, the computer's levels.   ckhost [games of the levels] */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ckcore.h"

static int bad, n_ok;
static struct ck_game g, h;
static void ok(const char *w, long got, long want)
{
	if (got == want) { n_ok++; return; }
	bad++;
	printf("WRONG %s: %ld, not %ld\n", w, got, want);
}
static uint32_t ck_perft(struct ck_game *p, int depth)
{
	struct ck_move l[CK_MOVES];
	int n = ck_legal(p, l, 0);
	if (depth <= 1) return (uint32_t)n;
	uint32_t s = 0;
	for (int i = 0; i < n; i++) {
		ck_make(p, &l[i]);
		s += ck_perft(p, depth - 1);
		ck_unmake(p);
	}
	return s;
}
static void perfts(void)
{
	static const struct { int rules; const char *fen; uint32_t n[9]; } P[] = {
		{ CK_RU, 0, { 7, 49, 302, 1469, 7482, 37986, 190146, 929899, 4570586 } },
		{ CK_INT, 0, { 9, 81, 658, 4265, 27117, 167140, 1049442 } },
		{ CK_EN, 0, { 7, 49, 302, 1469, 7361, 36768, 179740, 845931 } },
		{ CK_INT, "W:W25,27,28,30,32,33,34,35,37,38:B12,13,14,16,18,19,21,23,24,26", { 6, 12, 30, 73, 215, 590, 1944, 6269, 22369 } },
		{ CK_INT, "B:W6,9,10,11,20,21,22,23,30,K31,33,37,41,42,43,44,46:BK17,K24", { 14, 55, 1168, 5432, 87195 } },
	};
	for (int i = 0; i < (int)(sizeof P / sizeof *P); i++) {
		if (P[i].fen) ok("a position read", ck_fen(&g, P[i].rules, P[i].fen), 1); else ck_start(&g, P[i].rules);
		for (int d = 0; d < 9 && P[i].n[d]; d++) {
			char t[60];
			snprintf(t, sizeof t, "perft: position %d, depth %d", i, d + 1);
			ok(t, (long)ck_perft(&g, d + 1), (long)P[i].n[d]);
		}
	}
}
static uint32_t seed = 12345;
static uint32_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed >> 8; }
static void games(int count)            /* each move by its text; all taken back: the start again */
{
	static struct ck_move l[CK_MOVES], a[CK_MOVES];
	int ends[8] = { 0 }, crowned = 0, longest = 0;
	for (int k = 0; k < count; k++) {
		int st;
		ck_start(&g, k % 3);
		h = g;
		while (!(st = ck_state(&g))) {
			int n = ck_legal(&g, l, 0), na = ck_legal(&g, a, 1), miss = 0;
			struct ck_move m = l[rnd() % (uint32_t)n], p;
			char t[CK_TEXT], s[CK_TEXT];
			for (int i = 0; i < na; i++) { int j = 0; while (j < n && !ck_same_move(&l[j], &a[i])) j++; miss |= j == n; }
			ck_text(&g, &m, 1, t, sizeof t);
			ck_text(&g, &m, 0, s, sizeof s);
			if (miss || na < n || !ck_parse(&g, t, &p) || !ck_same_move(&m, &p) || !ck_parse(&g, s, &p) || !ck_same_move(&m, &p)) { ok(t, 0, 1); return; }
			if ((m.n != 0) != ck_takes(&g, g.side)) { ok("ck_takes", 0, 1); return; }
			crowned += m.king;
			if (m.n > longest) longest = m.n;
			ck_make(&g, &m);
			int men[2] = { 0 }, kings[2] = { 0 };
			for (int c = 0; c < CK_CELLS; c++) if (g.b[c] && g.b[c] < 8) { if ((g.b[c] & 3) == CK_WK) kings[g.b[c] >> 2]++; else men[g.b[c] >> 2]++; }
			if (men[0] != g.men[0] || men[1] != g.men[1] || kings[0] != g.kings[0] || kings[1] != g.kings[1]) { ok("the pieces' count", 0, 1); return; }
			char f[400];
			int q = snprintf(f, sizeof f, "%c:", g.side ? 'B' : 'W');
			for (int w = 0; w < 2; w++) {
				q += snprintf(f + q, sizeof f - (size_t)q, "%s%c", w ? ":" : "", w ? 'B' : 'W');
				for (int c = 0, z = 0; c < CK_CELLS; c++) if (g.b[c] && g.b[c] < 8 && g.b[c] >> 2 == w) { char nm[4]; ck_name(&g, c, nm); q += snprintf(f + q, sizeof f - (size_t)q, "%s%s%s", z++ ? "," : "", (g.b[c] & 3) == CK_WK ? "K" : "", nm); }
			}
			static struct ck_game e;
			if (!ck_fen(&e, g.rules, f) || memcmp(e.b, g.b, sizeof e.b) || e.lo != g.lo || e.hi != g.hi || e.val != g.val) { ok(f, 0, 1); return; }
		}
		ends[st]++;
		while (g.ply) ck_unmake(&g);
		ok("taken back to the start", !memcmp(&g, &h, offsetof(struct ck_game, u)), 1);
	}
	printf("o21checkers: random games: taken %d, blocked %d, repetition %d, kings only %d, few pieces %d, long %d; crowned %d, the longest take %d\n",
		ends[1], ends[2], ends[3], ends[4], ends[5], ends[6], crowned, longest);
	ok("every usual end seen", ends[1] > 0 && ends[2] > 0 && ends[3] > 0 && crowned > 0, 1);
}
static void moves(const char *what, int rules, const char *fen, const char *want)   /* all the moves' short texts, in the board's order */
{
	static struct ck_move l[CK_MOVES];
	char t[600] = "", s[CK_TEXT];
	ok(what, ck_fen(&g, rules, fen), 1);
	int n = ck_legal(&g, l, 0);
	for (int i = 0; i < n; i++) { ck_text(&g, &l[i], 0, s, sizeof s); strcat(t, i ? " " : ""); strcat(t, s); }
	if (strcmp(t, want)) printf("  %s: %s\n", what, t);
	ok(what, strcmp(t, want), 0);
}
static int play(const char *t)
{
	char b[400];
	snprintf(b, sizeof b, "%s", t);
	for (char *p = strtok(b, " "); p; p = strtok(0, " ")) {
		struct ck_move m;
		if (!ck_parse(&g, p, &m)) { printf("  not a move: %s\n", p); return -1; }
		ck_make(&g, &m);
	}
	return ck_state(&g);
}
static void corners(void)
{
	moves("a man takes backwards", CK_RU, "W:Wc5:Bd4", "c5:e3");
	moves("the same in English: not", CK_EN, "W:Wc5:Bd4", "14-9 14-10");
	moves("crowned in passing, on as a king", CK_RU, "W:Wb6:Bc7,f6", "b6:g5 b6:h4");
	moves("international: not crowned in passing", CK_INT, "W:W12:B8,9,22", "12x14");
	moves("English: the last row ends the take", CK_EN, "W:W9:B6,7", "9x2");
	moves("a king must land where it goes on taking", CK_RU, "W:WKa1:Bc3,f4", "a1:g3 a1:h2");
	moves("the most must be taken", CK_INT, "W:WK46,32:B28,19,10", "32x5");
	moves("not so in Russian", CK_RU, "W:Wa3,f2:Bb4,d6,e3", "a3:e7 f2:d4");
	moves("English kings go one square", CK_EN, "W:WK18:B1", "18-14 18-15 18-22 18-23");
	moves("two ways between the same squares", CK_EN, "W:W23:B18,10,19,11", "23x14x7 23x16x7");
	struct ck_move m;
	ok("  named by both ends only: which?", ck_parse(&g, "23x7", &m), 0);
	ok("  by its way", ck_parse(&g, "23x16x7", &m) && m.cap[0] == ck_cell(&g, 5, 4), 1);
	ck_start(&g, CK_RU);
	ok("no such move", ck_parse(&g, "c3-c4", &m) + ck_parse(&g, "c3-e5", &m) + ck_parse(&g, "c3:d4", &m) + ck_parse(&g, "b6-a5", &m) + ck_parse(&g, "", &m) + ck_parse(&g, "c3-", &m) + ck_parse(&g, "c3-d4x", &m) + ck_parse(&g, "99-98", &m), 0);
	ok("white begins", g.side, 0);
	ck_fen(&g, CK_RU, "W:Wc3:Ba7");
	ck_fen(&h, CK_RU, "B:Wc3:Ba7");
	ok("the key knows the side to move", g.lo != h.lo && g.hi != h.hi, 1);
	ck_start(&g, CK_EN);
	ok("English: black begins", g.side * 10 + g.begins, 11);
	ok("no pieces left", (ck_fen(&g, CK_RU, "W:Wc3:Bd4"), play("c3:e5")), CK_TAKEN);
	ok("no move left", (ck_fen(&g, CK_RU, "W:Wb6,c5,b4:Ba7"), play("b4-a5")), CK_BLOCKED);
	ok("the position three times", (ck_fen(&g, CK_RU, "W:WKa1,a3:BKb8,h8"), play("a1-b2 b8-c7 b2-a1 c7-b8 a1-b2 b8-c7 b2-a1 c7-b8")), CK_REP3);
	ok("  twice: not yet", (ck_fen(&g, CK_RU, "W:WKa1,a3:BKb8,h8"), play("a1-b2 b8-c7 b2-a1 c7-b8")), CK_PLAY);
	ck_fen(&g, CK_RU, "W:WKa1,a3:BKb8,h8");
	g.half = 29;
	ok("15 moves of kings only", play("a1-b2"), CK_KINGS);
	ck_fen(&g, CK_RU, "W:WKa1,a3:BKb8,h8");
	g.half = 29;
	ok("  a man's move counts anew", play("a3-b4"), CK_PLAY);
	ck_fen(&g, CK_INT, "W:WK46,K47:BK5");
	ok("international: the few counted", g.cls, 2);
	g.few = 9;
	ok("  five moves each with two against one", play("47-41"), CK_FEW);
	ck_fen(&g, CK_INT, "W:WK46,K47,40:BK5");
	ok("  three against one: 16", g.cls, 1);
	g.few = 10;
	ok("  not yet", play("47-41"), CK_PLAY);
	g.few = 31;
	ck_unmake(&g);
	g.few = 31;
	ok("  now, a man's move counted too", play("40-35"), CK_FEW);
	ok("bad positions", ck_fen(&g, CK_RU, "X:Wc3:Ba7") + ck_fen(&g, CK_RU, "W:Wc4:Ba7") + ck_fen(&g, CK_RU, "W:Wb8:Ba7") + ck_fen(&g, CK_RU, "W:Wc3:Bc3") + ck_fen(&g, CK_INT, "W:Wc3:B1") + ck_fen(&g, CK_INT, "W:W51:B1"), 0);
}
static struct ck_tt tt[1 << 12];
static int best(int rules, const char *fen, uint32_t nodes, const char *want)
{
	struct ck_ask q = { nodes, 0, 0, tt, 12, 1, 0 };
	struct ck_answer r;
	char t[CK_TEXT] = "-";
	ck_fen(&g, rules, fen);
	memset(tt, 0, sizeof tt);
	if (ck_think(&g, &q, &r)) ck_text(&g, &r.m, 0, t, sizeof t);
	if (strcmp(t, want)) printf("  %s: %s (score %d, depth %d)\n", fen, t, r.score, r.depth);
	return !strcmp(t, want);
}
static void computer(int count)
{
	static const struct { uint32_t nodes; int noise; } L[3] = { { 200, 60 }, { 1500, 4 }, { 10000, 4 } };
	ok("takes the piece given", best(CK_EN, "W:W22,30,31:B17,1,2,3", 1000, "22x13"), 1);
	ok("crowns and not walks by", best(CK_RU, "W:Wd6,a1:Ba5,h2", 2000, "d6-e7") | best(CK_RU, "W:Wd6,a1:Ba5,h2", 2000, "d6-c7"), 1);
	ck_fen(&g, CK_RU, "W:Wc3:Be5,a5");
	struct ck_ask one = { 1000, 1, 0, 0, 0, 1, 0 };
	struct ck_answer lost;
	ok("one ply deep: the take that answers is seen", ck_think(&g, &one, &lost) && lost.depth == 1 && lost.score < -20000, 1);
	ck_fen(&g, CK_RU, "W:Wc3,d2,e1:Bb6,a7,h8");
	int a = ck_eval(&g);
	ck_fen(&g, CK_RU, "B:Wg3,h2,a1:Bf6,e7,d8");
	ok("the value is the same for both colours", ck_eval(&g), a);
	ck_start(&g, CK_RU);
	struct ck_ask q = { 100000, 0, 0, tt, 12, 1, 0 };
	struct ck_answer r;
	static volatile int stop = 1;
	q.stop = &stop;
	ok("stopped", ck_think(&g, &q, &r), 0);
	q.stop = 0;
	q.nodes = 700;
	ok("the budget kept", ck_think(&g, &q, &r) && r.nodes <= 700, 1);
	ok("  the game as before", g.ply, 0);
	for (int hi = 1; hi < 3 && count; hi++) {
		int w = 0, d = 0, lo = 0;
		for (int k = 0; k < count * 3; k++) {
			int strong = k / 3 & 1, st;
			ck_start(&g, k % 3);
			while (!(st = ck_state(&g))) {
				int v = g.side == strong ? hi : hi - 1;
				struct ck_ask x = { L[v].nodes, 0, L[v].noise, tt, 12, rnd() | 1, 0 };
				memset(tt, 0, sizeof tt);
				if (!ck_think(&g, &x, &r)) { ok("a move", 0, 1); return; }
				ck_make(&g, &r.m);
			}
			if (st > CK_BLOCKED) d++; else if (g.side == strong) lo++; else w++;
		}
		printf("o21checkers: level %d against %d: %d wins, %d losses, %d draws\n", hi, hi - 1, w, lo, d);
		ok("the higher level is stronger", w > lo + count / 2, 1);
	}
}
int main(int argc, char **argv)
{
	perfts();
	games(300);
	corners();
	computer(argc > 1 ? atoi(argv[1]) : 4);
	printf("o21checkers host: %d checks, %d failed\n", n_ok + bad, bad);
	return bad != 0;
}
