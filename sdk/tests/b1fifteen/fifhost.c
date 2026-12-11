/* Б1.8 b1fifteen: fifcore.c on the PC (gcc + ASan): solvability against a search of every 3 x 3 order, the shuffle,
 * the slides, the arrows, the end, the records. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fifcore.h"

static int bad, good;
static void check(const char *what, long got, long want)
{
	if (got == want) { good++; return; }
	printf("%-70s %8ld %8ld  WRONG\n", what, got, want);
	bad++;
}

/* 3 x 3: an order's number among 9! (Lehmer code) */
static int code9(const uint8_t *t)
{
	static const int f[9] = { 40320, 5040, 720, 120, 24, 6, 2, 1, 1 };
	int c = 0;
	for (int i = 0; i < 9; i++) {
		int less = 0;
		for (int j = i + 1; j < 9; j++) less += t[j] < t[i];
		c += less * f[i];
	}
	return c;
}
static void decode9(int c, uint8_t *t)
{
	static const int f[9] = { 40320, 5040, 720, 120, 24, 6, 2, 1, 1 };
	int used[9] = { 0 };
	for (int i = 0; i < 9; i++) {
		int k = c / f[i];
		c %= f[i];
		for (int v = 0; v < 9; v++) if (!used[v] && !k--) { t[i] = (uint8_t)v; used[v] = 1; break; }
	}
}

int main(void)
{
	struct fifteen f;

	/* 1) every 3 x 3 order: reachable from the solved one (a search by single moves) = ff_solvable */
	{
		uint8_t *seen = calloc(362880, 1);
		int *q = malloc(362880 * sizeof *q), qh = 0, qt = 0;
		uint8_t s[9] = { 1, 2, 3, 4, 5, 6, 7, 8, 0 };
		int c0 = code9(s);
		seen[c0] = 1; q[qt++] = c0;
		while (qh < qt) {
			uint8_t t[9];
			decode9(q[qh++], t);
			int h = 0;
			while (t[h]) h++;
			static const int dr[4] = { -1, 1, 0, 0 }, dc[4] = { 0, 0, -1, 1 };
			for (int k = 0; k < 4; k++) {
				int r = h / 3 + dr[k], c = h % 3 + dc[k];
				if (r < 0 || r > 2 || c < 0 || c > 2) continue;
				uint8_t u[9];
				memcpy(u, t, 9);
				u[h] = u[r * 3 + c]; u[r * 3 + c] = 0;
				int cu = code9(u);
				if (!seen[cu]) { seen[cu] = 1; q[qt++] = cu; }
			}
		}
		int agree = 1;
		for (int c = 0; c < 362880 && agree; c++) {
			uint8_t t[9];
			decode9(c, t);
			if (ff_solvable(t, 3) != seen[c]) { agree = 0; printf("  order %d: solvable %d, reached %d\n", c, ff_solvable(t, 3), seen[c]); }
		}
		check("3 x 3: half of the orders reached", qt, 181440);
		check("  ff_solvable = reached, for all 362880", agree, 1);
		free(seen); free(q);
	}

	/* 2) 4 x 4 and 5 x 5: random walks from the solved order stay solvable; two tiles swapped: not */
	for (int n = 4; n <= 5; n++) {
		int ok = 1, swapped_no = 1;
		uint32_t s = 7;
		for (int g = 0; g < 300; g++) {
			uint8_t t[25];
			for (int i = 0; i < n * n; i++) t[i] = (uint8_t)((i + 1) % (n * n));
			ff_set(&f, n, t);
			for (int k = 0; k < 400; k++) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; ff_key(&f, (int)(s % 4)); }
			if (!ff_solvable(f.t, n)) ok = 0;
			memcpy(t, f.t, (size_t)(n * n));
			int a = t[0] ? 0 : 2, b = t[1] ? 1 : 2;
			uint8_t x = t[a]; t[a] = t[b]; t[b] = x;
			if (ff_solvable(t, n)) swapped_no = 0;
		}
		check(n == 4 ? "4 x 4: walked orders solvable" : "5 x 5: walked orders solvable", ok, 1);
		check("  two tiles swapped: not", swapped_no, 1);
	}

	/* 3) the shuffle: solvable, not solved, a permutation, all positions taken, the seed's own */
	for (int n = 3; n <= 5; n++) {
		int ok = 1, perm = 1, hole_at[25] = { 0 }, diff = 0;
		for (uint32_t seed = 1; seed <= 3000; seed++) {
			ff_new(&f, n, seed);
			int seen[25] = { 0 };
			for (int i = 0; i < n * n; i++) if (f.t[i] >= n * n || seen[f.t[i]]++) perm = 0;
			if (!ff_solvable(f.t, n) || ff_solved(&f) || f.state != FF_READY || f.moves || f.t[f.hole]) ok = 0;
			hole_at[f.hole]++;
			struct fifteen g;
			ff_new(&g, n, seed + 1);
			diff += memcmp(f.t, g.t, 25) != 0;
		}
		int every = 1;
		for (int i = 0; i < n * n; i++) if (!hole_at[i]) every = 0;
		check("shuffled: solvable, not solved, ready", ok, 1);
		check("  a permutation", perm, 1);
		check("  the hole in every cell over 3000 games", every, 1);
		check("  other seeds: other orders", diff > 2990, 1);
	}
	{                                       /* a solved draw comes ~ once in 181440 (3 x 3): shuffled again */
		int solved = 0;
		for (uint32_t seed = 1; seed <= 2000000; seed++) { ff_new(&f, 3, seed); solved += ff_solved(&f); }
		check("3 x 3: 2000000 shuffles, none solved", solved, 0);
	}
	ff_new(&f, 9, 1);
	check("n clamped: 9 -> 5", f.n, 5);
	ff_new(&f, 1, 1);
	check("n clamped: 1 -> 3", f.n, 3);
	{
		struct fifteen a, b;
		ff_new(&a, 4, 42); ff_new(&b, 4, 42);
		check("the same seed: the same order", memcmp(a.t, b.t, sizeof a.t), 0);
	}

	/* 4) ff_set */
	{
		uint8_t t[9] = { 1, 2, 3, 4, 5, 6, 7, 0, 8 };
		check("ff_set: a right order", ff_set(&f, 3, t), 1);
		check("  ready, the hole at 7", f.state * 10 + f.hole, FF_READY * 10 + 7);
		uint8_t u[9] = { 2, 1, 3, 4, 5, 6, 7, 8, 0 };
		check("ff_set: unsolvable: no", ff_set(&f, 3, u), 0);
		uint8_t d[9] = { 1, 1, 3, 4, 5, 6, 7, 8, 0 };
		check("ff_set: a tile twice: no", ff_set(&f, 3, d), 0);
		uint8_t big[9] = { 1, 2, 3, 4, 5, 6, 7, 9, 0 };
		check("ff_set: a tile too big: no", ff_set(&f, 3, big), 0);
		check("ff_set: n 6: no", ff_set(&f, 6, t), 0);
		uint8_t nh[9] = { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
		check("solvable: no hole: no", ff_solvable(nh, 3), 0);
		uint8_t s[9] = { 1, 2, 3, 4, 5, 6, 7, 8, 0 };
		check("ff_set: solved: won", ff_set(&f, 3, s) && f.state == FF_WON, 1);
	}

	/* 5) slides: 4 x 4, the hole at 10 (row 2, column 2) */
	{
		uint8_t t[16] = { 1, 2, 3, 4, 5, 6, 12, 7, 9, 10, 0, 8, 13, 14, 11, 15 };   /* the sketch F */
		ff_set(&f, 4, t);
		check("sketch F order: solvable", ff_solvable(t, 4), 1);
		check("a corner off the hole's lines: nothing", ff_slide(&f, 0), 0);
		check("  the hole itself: nothing", ff_slide(&f, 10), 0);
		check("  out of the box: nothing", ff_slide(&f, 16) + ff_slide(&f, -1), 0);
		check("the tile above (12): 1 shifted, playing", ff_slide(&f, 6) * 10 + f.state, 10 + FF_PLAY);
		check("  12 in the hole's place, the hole at 6", f.t[10] * 100 + f.hole * 10 + f.t[6], 1260);
		check("  a move", f.moves, 1);
		check("the row's left end (5, two away): 2 shifted", ff_slide(&f, 4), 2);
		check("  5 6 to the right, the hole at 4", f.t[5] * 100 + f.t[6] * 10 + f.hole, 5 * 100 + 6 * 10 + 4);
		check("  moves 3", f.moves, 3);
		check("the column's bottom (13, two down): 2 shifted", ff_slide(&f, 12), 2);
		check("  9 13 up, the hole at 12", f.t[4] * 100 + f.t[8] + f.hole * 1000, 12 * 1000 + 9 * 100 + 13);
		check("  moves 5", f.moves, 5);
	}

	/* 6) the arrows: the tile goes the arrow's way into the hole */
	{
		uint8_t t[9] = { 1, 2, 3, 4, 0, 5, 7, 8, 6 };
		ff_set(&f, 3, t);
		check("←: the right one (5) left", ff_key(&f, FF_LEFT) && f.t[4] == 5 && f.hole == 5, 1);
		check("  ← at the right edge: nothing", ff_key(&f, FF_LEFT), 0);
		check("↑: the one below (6) up: solved", ff_key(&f, FF_UP) && f.state == FF_WON, 1);
		check("  won: no slide, no key", ff_slide(&f, 7) + ff_key(&f, FF_DOWN) + ff_key(&f, FF_RIGHT), 0);
		check("  moves 2", f.moves, 2);
		uint8_t s[9] = { 1, 2, 3, 4, 5, 6, 7, 0, 8 };
		ff_set(&f, 3, s);
		check("→: the left one (7) right", ff_key(&f, FF_RIGHT) && f.t[7] == 7 && f.hole == 6, 1);
		check("  → at the left edge: nothing", ff_key(&f, FF_RIGHT), 0);
		check("↓: the one above (4) down", ff_key(&f, FF_DOWN) && f.t[6] == 4 && f.hole == 3, 1);
		ff_key(&f, FF_DOWN);
		check("  ↓ at the top: nothing", ff_key(&f, FF_DOWN), 0);
		check("  ↑ at the bottom: nothing", (ff_key(&f, FF_UP), ff_key(&f, FF_UP), ff_key(&f, FF_UP)), 0);
		check("ways 9, 4, -1: nothing", ff_key(&f, 9) + ff_key(&f, 4) + ff_key(&f, -1), 0);
		check("home: a tile in its place; the hole never", ff_home(&f, 1) * 10 + ff_home(&f, f.hole), 10);
	}

	/* 7) a whole game: 40 arrows from the solved order, then the opposite ones back: won on the last, not before */
	{
		uint8_t t[16] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 0 };
		static const int back[4] = { FF_RIGHT, FF_LEFT, FF_DOWN, FF_UP };
		int way[40], nw = 0;
		uint32_t r = 99;
		ff_set(&f, 4, t);
		f.state = FF_PLAY;
		while (nw < 40) {
			r ^= r << 13; r ^= r >> 17; r ^= r << 5;
			int k = (int)(r % 4);
			if (nw && k == back[way[nw - 1]]) continue;   /* no going straight back */
			if (ff_key(&f, k)) way[nw++] = k;
			if (f.state == FF_WON) { f.state = FF_PLAY; }
		}
		int early = 0;
		for (int k = nw - 1; k >= 0; k--) {
			if (f.state == FF_WON) early = 1;
			ff_key(&f, back[way[k]]);
		}
		check("40 arrows back: won", f.state == FF_WON && ff_solved(&f), 1);
		check("  not won before the last (nor stopped)", early, 0);
		check("  moves 80", f.moves, 80);
	}

	/* 8) the records */
	{
		struct ff_best b;
		ff_best_clear(&b);
		check("records: the first", ff_best_put(&b, 4, 58, 100, 20261211), 1);
		check("  more moves: no", ff_best_put(&b, 4, 60, 50, 20261212), 0);
		check("  the same moves, slower: no; the same time: no", ff_best_put(&b, 4, 58, 120, 1) + ff_best_put(&b, 4, 58, 100, 1), 0);
		check("  the same moves, faster: yes", ff_best_put(&b, 4, 58, 90, 20261213), 1);
		check("  fewer moves, slower: yes", ff_best_put(&b, 4, 40, 300, 20261214) && b.moves[4] == 40 && b.secs[4] == 300 && b.day[4] == 20261214, 1);
		check("  another size apart", ff_best_put(&b, 3, 21, 18, 20261211) && b.moves[4] == 40, 1);
		check("  sizes 2, 6, no moves: no", ff_best_put(&b, 2, 5, 5, 1) + ff_best_put(&b, 6, 5, 5, 1) + ff_best_put(&b, 5, 0, 5, 1), 0);
		check("  over 99:59: kept 5999", ff_best_put(&b, 5, 300, 9000, 1) && b.secs[5] == 5999, 1);
		ff_best_clear(&b);
		check("line: taken", ff_best_line(&b, "fifteen.best4 = 58 100 20261211") && b.moves[4] == 58 && b.secs[4] == 100 && b.day[4] == 20261211, 1);
		check("  size 6, 2: no", ff_best_line(&b, "fifteen.best6 = 5 5 1") + ff_best_line(&b, "fifteen.best2 = 5 5 1"), 0);
		check("  moves 0, secs -1 / 6000: no", ff_best_line(&b, "fifteen.best3 = 0 5 1") + ff_best_line(&b, "fifteen.best3 = 5 -1 1") + ff_best_line(&b, "fifteen.best3 = 5 6000 1"), 0);
		check("  a short line, another game's: no", ff_best_line(&b, "fifteen.best3 = 5 5") + ff_best_line(&b, "mines.best0 = 41 20261209"), 0);
	}
	printf("fifhost: %d checks ok, %d wrong\n", good, bad);
	return bad != 0;
}
