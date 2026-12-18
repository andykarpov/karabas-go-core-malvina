/* О21.4 o21chess, on the PC: chesscore.c and chessai.c. The published perft counts; random games: the position kept
 * move by move = the same position read from its FEN, every move undone exactly, every legal move's text read back;
 * the game's ends; the notation; the book; the computer: mates, the budget, the stop, mirrored positions worth the
 * same, the levels' strength.   chhost [games of the levels, 0: none] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "chesscore.h"

const char *ch_book_line(int i);
static int bad, n_ok;
static void check(const char *what, long got, long want)
{
	if (got == want) { n_ok++; return; }
	printf("%-60s %ld, not %ld  FAIL\n", what, got, want);
	if (++bad > 20) exit(1);
}
static struct ch_game g, f;
static struct ch_tt tt[1 << 12];
static uint32_t rs = 12345;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs >> 4; }

static void fen_of(const struct ch_game *p, char *o, int swap)   /* swap: the colours changed, the board turned over */
{
	for (int r = 7; r >= 0; r--) {
		int e = 0;
		for (int c = 0; c < 8; c++) {
			int x = p->b[(swap ? 7 - r : r) << 4 | c];
			if (!x) { e++; continue; }
			if (e) *o++ = (char)('0' + e);
			e = 0;
			*o++ = (char)("?PNBRQK"[x & 7] + ((x & 8 ? 1 : 0) ^ swap ? 32 : 0));
		}
		if (e) *o++ = (char)('0' + e);
		if (r) *o++ = '/';
	}
	int cs = swap ? (p->castle >> 2 | p->castle << 2) & 15 : p->castle;
	*o++ = ' ';
	*o++ = p->side ^ swap ? 'b' : 'w';
	*o++ = ' ';
	for (int i = 0; i < 4; i++) if (cs >> i & 1) *o++ = "KQkq"[i];
	if (!cs) *o++ = '-';
	*o++ = ' ';
	if (p->ep == 0xFF) *o++ = '-';
	else { *o++ = (char)('a' + (p->ep & 7)); *o++ = (char)('1' + ((p->ep >> 4) ^ (swap ? 7 : 0))); }
	sprintf(o, " %d %d", p->half > 100 ? 100 : p->half, p->ply / 2 + 1);
}
static int alike(const struct ch_game *a, const struct ch_game *b)
{
	return !memcmp(a->b, b->b, sizeof a->b) && a->lo == b->lo && a->hi == b->hi && a->pk == b->pk && a->mg == b->mg && a->eg == b->eg
		&& a->side == b->side && a->castle == b->castle && a->ep == b->ep && a->men[0] == b->men[0] && a->men[1] == b->men[1]
		&& a->n[0] == b->n[0] && a->n[1] == b->n[1] && a->sq[0][0] == b->sq[0][0] && a->sq[1][0] == b->sq[1][0];
}
static int lists(const struct ch_game *p)   /* every piece in its list once, at its slot */
{
	int k = 0;
	for (int s = 0; s < 128; s++) {
		if (s & 0x88 || !p->b[s]) continue;
		int w = p->b[s] >> 3;
		if (p->slot[s] >= p->n[w] || p->sq[w][p->slot[s]] != s) return 0;
		k++;
	}
	return k == p->n[0] + p->n[1];
}
static void perfts(void)
{
	static const struct { const char *f; uint32_t n[5]; } P[] = {   /* the well-known counts (Chess Programming Wiki) */
		{ "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", { 20, 400, 8902, 197281 } },
		{ "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", { 48, 2039, 97862 } },
		{ "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", { 14, 191, 2812, 43238, 674624 } },
		{ "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", { 6, 264, 9467, 422333 } },
		{ "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", { 44, 1486, 62379 } },
		{ "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", { 46, 2079, 89890 } },
	};
	for (int i = 0; i < 6; i++) {
		check("a position read", ch_fen(&g, P[i].f), 1);
		for (int d = 1; d <= 5 && P[i].n[d - 1]; d++) check("perft", (long)ch_perft(&g, d), (long)P[i].n[d - 1]);
	}
}
static void games(int count)
{
	char fen[120], t[6];
	int ends[8] = { 0 };
	for (int k = 0; k < count; k++) {
		struct ch_move l[CH_MOVES], m;
		int s;
		ch_start(&g);
		while (!(s = ch_state(&g))) {
			int n = ch_legal(&g, l);
			fen_of(&g, fen, 0);
			if (!ch_fen(&f, fen) || !alike(&g, &f) || !lists(&g)) { check(fen, 0, 1); break; }
			int v = ch_eval(&g);
			fen_of(&g, fen, 1);
			if (!ch_fen(&f, fen) || ch_eval(&f) != v) { check("the mirrored position worth the same", ch_eval(&f), v); break; }
			m = l[rnd() % (uint32_t)n];
			for (int i = 0; i < n; i++) if (g.b[l[i].to] && rnd() % 8 == 0) m = l[i];   /* some captures: endings too */
			struct ch_move back;
			ch_text(m, t);
			if (!ch_parse(&g, t, &back) || memcmp(&back, &m, sizeof m)) check(t, 0, 1);
			f = g;
			ch_make(&g, m);
			ch_unmake(&g);
			if (!alike(&f, &g) || !lists(&g) || f.half != g.half || f.ply != g.ply) { check("a move undone", 0, 1); break; }
			ch_make(&g, m);
		}
		ends[s]++;
	}
	printf("o21chess: random games: mate %d, stalemate %d, repetition %d, 50 moves %d, material %d, long %d\n",
		ends[CH_MATE], ends[CH_STALE], ends[CH_REP3], ends[CH_FIFTY], ends[CH_MATERIAL], ends[CH_LONG]);
	check("random games end in many ways", ends[CH_MATE] && ends[CH_FIFTY] && ends[CH_MATERIAL], 1);
}
static int play(const char *fen, const char *moves)   /* the state after them; -1: one not legal */
{
	char t[6];
	struct ch_move m;
	if (fen ? !ch_fen(&g, fen) : (ch_start(&g), 0)) return -2;
	while (*moves) {
		int k = 0;
		while (*moves && *moves != ' ') { if (k < 5) t[k++] = *moves; moves++; }
		t[k] = 0;
		while (*moves == ' ') moves++;
		if (!ch_parse(&g, t, &m)) return -1;
		ch_make(&g, m);
	}
	return ch_state(&g);
}
static void ends(void)
{
	check("the scholar's mate", play(0, "e2e4 e7e5 f1c4 b8c6 d1h5 g8f6 h5f7"), CH_MATE);
	check("stalemate", play("7k/5Q2/8/8/8/8/8/K7 b - - 0 1", ""), CH_STALE);
	check("twice is not three times", play(0, "g1f3 g8f6 f3g1 f6g8"), CH_PLAY);
	check("the position three times", play(0, "g1f3 g8f6 f3g1 f6g8 g1f3 g8f6 f3g1 f6g8"), CH_REP3);
	check("  a lost castling right: another position", play("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", "h1g1 h8g8 g1h1 g8h8 h1g1 h8g8 g1h1 g8h8"), CH_PLAY);
	check("  and once more", play("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", "h1g1 h8g8 g1h1 g8h8 h1g1 h8g8 g1h1 g8h8 h1g1 h8g8 g1h1 g8h8"), CH_REP3);
	check("  a pawn to be taken in passing: another position", play("4k3/8/8/8/3p4/8/4P3/4K3 w - - 0 1", "e2e4 e8e7 e1e2 e7e8 e2e1 e8e7 e1e2 e7e8 e2e1"), CH_PLAY);
	check("  nobody to take it: the same", play("4k3/8/8/8/7p/8/4P3/4K3 w - - 0 1", "e2e4 e8e7 e1e2 e7e8 e2e1 e8e7 e1e2 e7e8 e2e1"), CH_REP3);
	check("99 half-moves", play("4k3/8/8/8/8/8/8/R3K3 w - - 99 90", ""), CH_PLAY);
	check("50 moves", play("4k3/8/8/8/8/8/8/R3K3 w - - 99 90", "a1a2"), CH_FIFTY);
	check("  a pawn's move begins the count again", play("4k3/8/8/8/8/8/P7/R3K3 w - - 99 90", "a2a3"), CH_PLAY);
	check("  a capture too", play("r3k3/8/8/8/8/8/8/R3K3 w - - 99 90", "a1a8"), CH_PLAY);
	check("  a mate on the 50th is a mate", play("7k/8/6K1/8/8/8/8/R7 w - - 99 90", "a1a8"), CH_MATE);
	static const struct { const char *f; int s; } M[] = {
		{ "4k3/8/8/8/8/8/8/4K3 w - - 0 1", CH_MATERIAL }, { "4k3/8/8/8/8/8/8/4KN2 w - - 0 1", CH_MATERIAL }, { "4kb2/8/8/8/8/8/8/4K3 w - - 0 1", CH_MATERIAL },
		{ "4kb2/8/8/8/8/8/8/2B1K3 w - - 0 1", CH_MATERIAL }, { "2b1k3/8/8/8/8/8/8/2B1K3 w - - 0 1", CH_PLAY }, { "4k3/8/8/8/8/8/8/2N1KN2 w - - 0 1", CH_PLAY },
		{ "4k3/7p/8/8/8/8/8/4K3 w - - 0 1", CH_PLAY }, { "4k3/8/8/8/8/8/8/R3K3 w - - 0 1", CH_PLAY }, { "4kn2/8/8/8/8/8/8/4KN2 w - - 0 1", CH_PLAY },
		{ "4k3/8/8/8/8/8/8/Q3K3 w - - 0 1", CH_PLAY } };
	for (int i = 0; i < 10; i++) check(M[i].f, play(M[i].f, ""), M[i].s);
	static const char *const X[] = { "", "8/8/8/8/8/8/8/8 w - - 0 1", "4k3/8/8/8/8/8/8/4K2 w - - 0 1", "4k3/8/8/8/8/8/8/4K4 w - - 0 1", "4k3/8/8/8/8/8/4K3 w - - 0 1",
		"4k3/8/8/8/8/8/8/3KK3 w - - 0 1", "4k2P/8/8/8/8/8/8/4K3 w - - 0 1", "4k3/8/8/8/8/8/8/4K3 x - - 0 1", "4k3/8/8/8/8/8/8/4R1K1 w - - 0 1",
		"4k3/8/8/QQQQQQQQ/QQQQQQQQ/8/8/4K3 b - - 0 1", "4z3/8/8/8/8/8/8/4K3 w - - 0 1" };
	for (int i = 0; i < 11; i++) check(X[i], ch_fen(&g, X[i]), 0);
	static const char *const N[] = { "e2e5", "e7e5", "e2", "", "e2e4q", "e1g1", "z9z9", "e2e4e2e4" };
	for (int i = 0; i < 8; i++) check(N[i], play(0, *N[i] ? N[i] : "0"), -1);
}
static void notation(void)
{
	static const struct ch_names RU = { { 0, 0, "К", "С", "Л", "Ф", "Кр" }, ":", "+", "×" }, EN = { { 0, 0, "N", "B", "R", "Q", "K" }, "x", "+", "#" };
	static const struct { const char *f, *m, *ru, *en; } S[] = {
		{ "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "g1f3", "Кf3", "Nf3" },
		{ "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "e2e4", "e4", "e4" },
		{ "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", "e1g1", "O-O", "O-O" },
		{ "r3k2r/8/8/8/8/8/8/R3K2R b KQkq - 0 1", "e8c8", "O-O-O", "O-O-O" },
		{ "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", "a1a8", "Л:a8+", "Rxa8+" },
		{ "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1", "e1e2", "Крe2", "Ke2" },
		{ "4k3/8/8/8/8/5N2/8/1N2K3 w - - 0 1", "b1d2", "Кbd2", "Nbd2" },
		{ "4k3/8/8/1N6/8/8/8/1N2K3 w - - 0 1", "b1c3", "К1c3", "N1c3" },
		{ "4k3/8/8/1N3N2/8/8/8/1N2K3 w - - 0 1", "b5d4", "Кbd4", "Nbd4" },
		{ "1k6/8/8/8/4Q2Q/8/8/K6Q w - - 0 1", "h4e1", "Фh4e1", "Qh4e1" },
		{ "4k3/8/8/8/1b6/2N5/8/4K1N1 w - - 0 1", "g1e2", "Кe2", "Ne2" },   /* the other is pinned */
		{ "4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1", "e5d6", "ed6", "ed6" },
		{ "3r3k/4P3/6K1/8/8/8/8/8 w - - 0 1", "e7d8q", "ed8Ф×", "ed8Q#" },
		{ "7k/4P3/6K1/8/8/8/8/8 w - - 0 1", "e7e8n", "e8К", "e8N" },
	};
	char o[32], want[32];
	for (int i = 0; i < 14; i++) {
		struct ch_move m;
		ch_fen(&g, S[i].f);
		if (!ch_parse(&g, S[i].m, &m)) { check(S[i].m, 0, 1); continue; }
		const char *c = strstr(S[i].ru, "ed") ? ":" : 0;   /* a pawn's capture has the sign too */
		ch_san(&g, m, &RU, o, sizeof o);
		if (c) snprintf(want, sizeof want, "e:%s", S[i].ru + 1); else snprintf(want, sizeof want, "%s", S[i].ru);
		if (strcmp(o, want)) { printf("notation: %s, not %s\n", o, want); check(S[i].m, 0, 1); } else n_ok++;
		ch_san(&g, m, &EN, o, sizeof o);
		if (c) snprintf(want, sizeof want, "ex%s", S[i].en + 1); else snprintf(want, sizeof want, "%s", S[i].en);
		if (strcmp(o, want)) { printf("notation: %s, not %s\n", o, want); check(S[i].m, 0, 1); } else n_ok++;
	}
	struct ch_move m;
	ch_fen(&g, S[0].f);
	ch_parse(&g, "g1f3", &m);
	check("a short buffer", ch_san(&g, m, &EN, o, 3), 2);
}
static const char *best(const char *fen, uint32_t budget, struct ch_answer *r)
{
	static char s[6];
	struct ch_ask a = { budget, 0, 0, 0, tt, 12, 1, 0 };
	memset(tt, 0, sizeof tt);
	ch_fen(&g, fen);
	if (!ch_think(&g, &a, r)) return "-";
	ch_text(r->m, s);
	return s;
}
static void computer(int count)
{
	static const struct { const char *f, *m; } P[] = {
		{ "6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1", "a1a8" },
		{ "r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 0 1", "h5f7" },
		{ "5k2/6pp/p1qN4/1p1p4/3P4/2PKP2Q/PP3r2/3R4 b - - 0 1", "c6c4" },
		{ "r1bq2rk/pp3pbp/2p1p1pQ/7P/3P4/2PB1N2/PP3PPR/2KR4 w - - 0 1", "h6h7" },
		{ "2rr3k/pp3pp1/1nnqbN1p/3pN3/2pP4/2P3Q1/PPB4P/R4RK1 w - - 0 1", "g3g6" },
		{ "rnbqkb1r/pppp1ppp/8/4P3/6n1/7P/PPPNPPP1/R1BQKBNR b KQkq - 0 1", "g4e3" },
		{ "4k3/8/8/8/8/8/4q3/4K2R w K - 0 1", "e1e2" },
	};
	struct ch_answer r;
	for (int i = 0; i < 7; i++) {
		const char *s = best(P[i].f, 60000, &r);
		if (strcmp(s, P[i].m)) { printf("the computer: %s, not %s\n", s, P[i].m); check(P[i].f, 0, 1); } else n_ok++;
	}
	best(P[2].f, 60000, &r);
	check("a mate in two: its length in the score", r.score, 29000 - 3);
	best(P[5].f, 777, &r);
	check("the budget kept", r.nodes <= 777, 1);
	struct ch_game *before = malloc(sizeof *before);
	volatile int stop = 1;
	ch_fen(&g, P[4].f);
	*before = g;
	struct ch_ask a = { 0, 0, 0, 0, tt, 12, 1, &stop };
	check("stopped: no move", ch_think(&g, &a, &r), 0);
	check("  the position as it was", alike(before, &g) && lists(&g) && g.ply == 0, 1);
	free(before);
	check("no move in a mate", (play(0, "f2f3 e7e5 g2g4 d8h4"), a.stop = 0, a.nodes = 100, ch_think(&g, &a, &r)), 0);
	int lines = 0;
	for (const char *l; (l = ch_book_line(lines)); lines++) check(l, play(0, l), CH_PLAY);
	int firsts = 0, seen[128] = { 0 };
	for (uint32_t k = 1; k < 60; k++) {
		struct ch_ask q = { 300, 0, 0, 1, 0, 0, k * 7919, 0 };
		ch_start(&g);
		check("the book's first move", ch_think(&g, &q, &r) && r.book, 1);
		firsts += !seen[r.m.from + r.m.to]++;
	}
	check("the book opens in different ways", firsts >= 3, 1);
	struct ch_ask q = { 300, 0, 0, 1, 0, 0, 5, 0 };
	play(0, "a2a4 a7a5");
	check("off the book: it thinks", ch_think(&g, &q, &r) && !r.book && r.nodes > 100, 1);
	ch_fen(&g, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBN1 w Qkq - 0 30");
	check("  a position set up: no book", ch_think(&g, &q, &r) && !r.book, 1);

	static const struct { uint32_t nodes; int noise; } L[3] = { { 300, 90 }, { 2500, 0 }, { 12000, 0 } };
	for (int x = 0; x < 2 && count; x++) {   /* the levels: each beats the one below */
		int won[2] = { 0, 0 }, draws = 0;
		for (int k = 0; k < count; k++) {
			int s;
			ch_start(&g);
			while (!(s = ch_state(&g))) {
				int v = x + ((g.side ^ k) & 1);
				struct ch_ask z = { L[v].nodes, 0, L[v].noise, 1, tt, 12, (uint32_t)(k * 77 + g.ply + 3), 0 };
				if (!ch_think(&g, &z, &r)) { check("a move", 0, 1); return; }
				ch_make(&g, r.m);
			}
			if (s == CH_MATE) won[(g.side ^ k ^ 1) & 1]++; else draws++;
		}
		printf("o21chess: level %d against %d: %d wins, %d losses, %d draws\n", x + 1, x, won[1], won[0], draws);
		check("the higher level is stronger", won[1] > won[0] + count / 4, 1);
	}
}
int main(int argc, char **argv)
{
	int count = argc > 1 ? atoi(argv[1]) : 8;
	perfts();
	games(150);
	ends();
	notation();
	computer(count);
	printf("o21chess host: %d checks, %d failed\n", n_ok + bad, bad);
	return bad != 0;
}
