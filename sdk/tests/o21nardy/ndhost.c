/* О21.8 o21nardy: ndcore.c and ndai.c on the PC (ASan; run.sh).   ndhost --rules: positions of random games, for
 * ndrules.py;   ndhost <games>: the checks, the levels against each other (0: the checks only, for the mutants). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ndcore.h"
#ifdef AI
#include AI
#endif

static int checks, fails;
static void ok(const char *w, long got, long want)
{
	checks++;
	if (got != want) { fails++; printf("  %s: %ld, not %ld\n", w, got, want); }
}
static uint32_t rs = 2463534242u;
static uint32_t rn(uint32_t m) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (rs >> 8) % m; }
static char mem[ND_MEM];
static struct nd_game g;

static void hexes(const int8_t *n, char *s) { for (int q = 24; q >= 0; q--) *s++ = "0123456789abcdef"[n[q]]; *s = 0; }
static char (*seen)[26];
static int nseen;
static void every(struct nd_game *x)     /* every way to play it step by step */
{
	char s[26];
	if (nd_ready(x)) {
		hexes(x->p.n[x->side], s);
		for (int k = 0; k < nseen; k++) if (!strcmp(seen[k], s)) return;
		if (nseen < 3000) strcpy(seen[nseen++], s);
		return;
	}
	int any = 0;
	for (int from = 1; from < 25; from++)
		for (int d = 1; d < 7; d++)
			if (nd_step(x, from, d)) { any = 1; every(x); nd_undo(x); }
	if (!any) { printf("stuck\n"); exit(1); }
}
static int cmp(const void *a, const void *b) { return strcmp(a, b); }
static void rules(void)
{
	seen = malloc(3000 * 26);
	int lines = 0;
	for (int gm = 0; gm < 60; gm++) {
		int win;
		nd_start(&g);
		while (!nd_over(&g, &win)) {
			nd_roll(&g, (int)rn(6) + 1, (int)rn(6) + 1);
			/* doubles have many orders: fewer of them; the tight places (few ways) all */
			if (g.dice[0] != g.dice[1] || g.need < 4 || rn(40) == 0) {
				if (rn(8) == 0 || g.need < g.nleft) {
					char w[26], b[26];
					hexes(g.p.n[0], w); hexes(g.p.n[1], b);
					printf("%c %s %s %d %d |", "wb"[g.side], w, b, g.dice[0], g.dice[1]);
					nseen = 0;
					every(&g);
					qsort(seen, (size_t)nseen, 26, cmp);
					for (int k = 0; k < nseen; k++) printf(" %s", seen[k]);
					printf("\n");
					lines++;
				}
			}
			while (!nd_ready(&g)) {       /* a random turn; games of even number hold their pieces back: blocks */
				int f = gm & 1 ? (int)rn(24) + 1 : 24 - (int)rn(1 + rn(24));
				nd_step(&g, f, (int)rn(6) + 1);
			}
			nd_end(&g);
		}
	}
	free(seen);
	if (lines < 100) exit(1);
}
static int can(const char *fen, int a, int b, int from, int die)
{
	if (!nd_fen(&g, fen)) return -9;
	nd_roll(&g, a, b);
	return nd_can(&g, from, die);
}
static int whole(const char *fen, int a, int b, const char *t)
{
	if (!nd_fen(&g, fen)) return -9;
	nd_roll(&g, a, b);
	return nd_parse(&g, t);
}
static const char *thinks(const char *fen, int a, int b, uint32_t budget)
{
	static char t[ND_TEXT];
	struct nd_ask q = { budget, 0, 1, 0, mem };
	struct nd_answer r;
	nd_fen(&g, fen);
	nd_roll(&g, a, b);
	if (!nd_think(&g, &q, &r)) return "stopped";
	nd_text(&r.t, t);
	return t;
}
static void named(void)
{
	struct nd_turn t = { 2, { 24, 18 }, { 6, 1 } };
	char s[ND_TEXT];
	int win;
	nd_start(&g);
	ok("the start: white, 15 on the head", g.side == 0 && g.p.n[0][24] == 15 && g.p.n[1][24] == 15 && nd_pips(&g.p, 0) == 360, 1);
	ok("no step before the dice", nd_can(&g, 24, 6), -1);
	nd_roll(&g, 6, 1);
	ok("the head once a turn", nd_step(&g, 24, 6) && nd_can(&g, 24, 1) == -1 && nd_can(&g, 18, 1) == 17, 1);
	ok("not ready with a die left", nd_ready(&g), 0);
	ok("ready with both played", nd_step(&g, 18, 1) && nd_ready(&g), 1);
	ok("undone", nd_undo(&g) && nd_undo(&g) && !nd_undo(&g) && g.p.n[0][24] == 15 && g.nleft == 2 && g.head == 1 && g.need == 2 && g.p.occ[0] == 1u << 23, 1);
	nd_text(&t, s);
	ok("the text", strcmp(s, "24:6 18:1"), 0);
	ok("read back", nd_parse(&g, s) && g.p.n[0][17] == 1, 1);
	ok("a double in the first turn: two off the head by 6-6", whole("w/24*15/24*15", 6, 6, "24:6 24:6"), 1);
	ok("  by 4-4", whole("w/24*15/24*15", 4, 4, "24:4 20:4 24:4 20:4"), 1);
	ok("  by 3-3", whole("w/24*15/24*15", 3, 3, "24:3 24:3 21:3 21:3"), 1);
	ok("  by 5-5 one", can("w/24*15/24*15", 5, 5, 24, 5) == 19 && nd_step(&g, 24, 5) && nd_can(&g, 24, 5) == -1, 1);
	ok("  not in a later turn", can("w/24*14,20/24*15", 4, 4, 24, 4), -9);
	ok("  not in a later turn", can("w/24*14,20*1/24*15", 4, 4, 24, 4) == 20 && nd_step(&g, 24, 4) && nd_can(&g, 24, 4) == -1, 1);
	ok("onto his piece: never", can("w/24*15/24*14,10*1", 2, 3, 24, 2), -1);          /* his 10 is my 22 */
	ok("his numbers", nd_other(24) * 10000 + nd_other(12) * 100 + nd_other(1), 122413);
	/* both dice if both can be played; one only: the bigger */
	ok("both must be played", can("w/10*1,2*14/24*10,16*2,15*3", 5, 1, 10, 1) == -1 || nd_can(&g, 10, 5) >= 0, 1);
	ok("one only: the bigger", can("w/20*1/24*12,3*3", 6, 5, 20, 5) == -1 && nd_can(&g, 20, 6) == 14, 1);      /* his 3 is my 15; 20-6-5 = 9, 20-11 */
	ok("one only, the bigger barred: the smaller", can("w/20*1/2*15", 6, 5, 20, 5), 15);
	ok("none: pass", whole("w/24*15/24*13,10*1,9*1", 3, 2, "pass"), 1);
	ok("pass with a move there", whole("w/24*15/24*15", 3, 2, "pass"), 0);
	ok("half a turn", whole("w/24*15/24*15", 3, 2, "24:3"), 0);
	ok("more than a turn", whole("w/24*15/24*15", 3, 2, "24:3 21:2 19:2"), 0);
	ok("not the dice", whole("w/24*15/24*15", 3, 2, "24:3 21:1"), 0);
	ok("another writing", whole("w/24*15/24*15", 3, 2, "24:3  21:2") + whole("w/24*15/24*15", 3, 2, "24:3 21:2 ") + whole("w/24*15/24*15", 3, 2, "024:3 21:2"), 0);
	/* six in a row: 18..13 and 17..22; his piece past them or not */
	ok("the sixth, none of his past it", can("w/24*9,22*1,21*1,20*1,19*1,18*1,23*1/24*15", 6, 5, 23, 6), -1);  /* leaves 23 for 17: 22..17 */
	ok("  one of his past it", can("w/24*9,22*1,21*1,20*1,19*1,18*1,23*1/24*14,4*1", 6, 5, 23, 6), 17);        /* his 4: my 16, after 22..17 = his 10..5 */
	ok("  his piece not yet there", can("w/24*9,22*1,21*1,20*1,19*1,18*1,23*1/24*14,13*1", 6, 5, 23, 6), -1);
	ok("  his piece off", can("w/24*9,22*1,21*1,20*1,19*1,18*1,23*1/24*14", 6, 5, 23, 6), 17);
	ok("  over his head's side: no row on his way", can("w/24*9,16*1,15*1,14*1,13*1,11*1,18*1/22*1,16*14", 6, 5, 18, 6), 12);
	/* home */
	ok("off only with all at home", can("w/7*1,6*14/24*15", 6, 5, 6, 6), -1);
	ok("off by its number", can("w/6*2,3*13/24*15", 6, 3, 3, 3), 0);
	ok("off by a bigger, the farthest", can("w/4*2,3*13/24*15", 6, 5, 4, 6), 0);
	ok("  not a nearer one", can("w/4*2,3*13/24*15", 6, 5, 3, 6), -1);
	ok("a piece comes home, then off", whole("w/7*1,5*1/24*15", 1, 6, "7:1 6:6"), 1);
	nd_fen(&g, "w/3*1/24*15");
	nd_roll(&g, 6, 5);
	ok("the last off: ready with a die left", nd_step(&g, 3, 6) && nd_ready(&g), 1);
	ok("a mars", nd_over(&g, &win) * 10 + win, 20);
	nd_fen(&g, "b/5*2/2*1");
	nd_roll(&g, 3, 2);
	ok("won by one", nd_step(&g, 2, 3) && nd_over(&g, &win) * 10 + win == 11, 1);
	ok("not over", nd_fen(&g, "w/1*1/1*1") && nd_over(&g, &win) == 0, 1);
	ok("a wrong position", nd_fen(&g, "w/24*16/24*15") + nd_fen(&g, "w/24*15") + nd_fen(&g, "x/24*15/24*15") + nd_fen(&g, "w/12*1/24*15") + nd_fen(&g, "w/25*1/24*15"), 0);
}
static void brains(void)
{
	struct nd_ask q = { 0, 0, 1, 0, mem };
	struct nd_answer r;
	/* every end the computer looks at is every end there is; its turn a whole legal one */
	long ways = 0, most = 0;
	int bad = 0, win;
	seen = malloc(3000 * 26);
	for (int gm = 0; gm < 12; gm++) {
		nd_start(&g);
		for (int n = 0; !nd_over(&g, &win); n++) {
			nd_roll(&g, (int)rn(6) + 1, (int)rn(6) + 1);
			q.seed = rn(1 << 20);
			q.noise = gm & 1 ? 3000 : 0;
			if (!nd_think(&g, &q, &r)) bad++;
			if (g.dice[0] != g.dice[1]) { nseen = 0; every(&g); if (nseen != r.ways) bad++; }
			ways += r.ways;
			if (r.ways > most) most = r.ways;
			char t[ND_TEXT];
			nd_text(&r.t, t);
			if (!nd_parse(&g, t)) { bad++; break; }
			nd_end(&g);
			/* the two views of a position */
			struct nd_pos m = g.p;
			memcpy(m.n[0], g.p.n[1], 25); memcpy(m.n[1], g.p.n[0], 25);
			m.occ[0] = g.p.occ[1]; m.occ[1] = g.p.occ[0];
			if (nd_eval(&m, 1) != nd_eval(&g.p, 0)) bad++;
		}
	}
	free(seen);
	ok("the computer's turns: whole and legal, every end seen, both colours valued alike", bad, 0);
	ok("  the most ends fit", most < ND_WAYS, 1);
	printf("o21nardy: %ld ends of turns looked at, %ld at most\n", ways, most);
	ok("wins at once", strcmp(thinks("w/6*1,1*1/24*14", 6, 1, 0), "6:6 1:1") && strcmp(thinks("w/6*1,1*1/24*14", 6, 1, 0), "1:1 6:6"), 0);
	ok("pass thought", strcmp(thinks("w/24*15/24*13,10*1,9*1", 3, 2, 9000), "pass"), 0);
	nd_start(&g);
	nd_roll(&g, 5, 2);
	q = (struct nd_ask){ 9000, 0, 1, 0, mem };
	ok("one end only: nothing to look at", nd_think(&g, &q, &r) && r.ways == 1 && r.looked == 1, 1);
	q.budget = 300;
	nd_fen(&g, "w/24*9,22*1,20*1,18*1,16*2,14*1/24*9,22*1,20*1,18*1,16*2,14*1");
	nd_roll(&g, 5, 2);
	struct nd_answer one = { 0 };
	nd_think(&g, &q, &one);
	q.budget = 60000;
	ok("the replies looked at", nd_think(&g, &q, &r) && r.looked > 3000 && r.looked < 60000, 1);
	ok("a small budget: fewer", one.looked * 3 < r.looked, 1);
	volatile int stop = 1;
	q.stop = &stop;
	ok("stopped", nd_think(&g, &q, &r), 0);
	ok("  at once: no reply looked at", r.looked == (uint32_t)r.ways, 1);
	q.budget = 0;
	ok("stopped without the replies too", nd_think(&g, &q, &r), 0);
	ok("a lead is good, its loss bad", nd_eval(&(struct nd_pos){ { { [0] = 10, [1] = 5 }, { [24] = 15 } }, { 1, 1u << 23 } }, 0) > 1000 &&
	   nd_eval(&(struct nd_pos){ { { [0] = 10, [1] = 5 }, { [24] = 15 } }, { 1, 1u << 23 } }, 1) < -1000, 1);
}
static void match(int a, int b, int games)      /* pairs: the same dice, the sides changed */
{
	static const struct { uint32_t budget; int noise; } L[3] = ND_LEVELS;
	long won = 0, pts = 0, n = 0;
	for (int i = 0; i < games; i++)
		for (int sw = 0; sw < 2; sw++) {
			int win, p;
			uint32_t keep = 777u + (uint32_t)i * 7919u;
			rs = keep;
			nd_start(&g);
			while (!(p = nd_over(&g, &win))) {
				int lv = g.side == sw ? a : b;
				nd_roll(&g, (int)rn(6) + 1, (int)rn(6) + 1);
				struct nd_ask q = { L[lv].budget, L[lv].noise, (uint32_t)(i * 1000 + g.turns), 0, mem };
				struct nd_answer r;
				nd_think(&g, &q, &r);
				for (int k = 0; k < r.t.n; k++) nd_step(&g, r.t.from[k], r.t.die[k]);
				nd_end(&g);
			}
			n++;
			won += win == sw;
			pts += win == sw ? p : -p;
		}
	printf("o21nardy: level %d against %d: %ld of %ld games won, %+ld points\n", a, b, won, n, pts);
	ok("the higher level is stronger", won * 2 > n && pts > 0, 1);
}
int main(int argc, char **argv)
{
	if (argc > 1 && !strcmp(argv[1], "--rules")) { rules(); return 0; }
	int games = argc > 1 ? atoi(argv[1]) : 0;
	named();
	brains();
	if (games) { match(1, 0, games); match(2, 1, games); }
	printf("o21nardy host: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
