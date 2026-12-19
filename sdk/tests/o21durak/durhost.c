/* О21.3 o21durak: durcore.c on the PC. The rules on fixed decks; games of the computer against itself on every
 * rules variant (every move legal, every card in one place, the game ends); each game seen from both sides as over
 * the net (the opponent's draws only counts) comes to the same end, and the opened log checks as honest; lies (a card
 * not in the hand, a false lowest trump) caught; the levels' strength.   durhost [games] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "durcore.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define MAXLOG 600
static char logt[MAXLOG][200];
static int logs[MAXLOG], nlog;

static int conserved(const struct du_game *g)      /* every card in one place, the hands' counts right */
{
	int in[2] = { 0, 0 }, table = 0, unseen = 0;
	for (int c = 0; c < g->d; c++) {
		if (g->where[c] == DU_W_HAND0) in[0]++;
		if (g->where[c] == DU_W_HAND1) in[1]++;
		if (g->where[c] == DU_W_TABLE) table++;
		if (g->where[c] == DU_W_UNSEEN) unseen++;
	}
	int t = 0;
	for (int i = 0; i < g->nt; i++) t += (g->ta[i] >= 0) + (g->tb[i] >= 0);
	if (g->me < 0) return in[0] == g->n[0] && in[1] == g->n[1] && table == t && unseen == g->stock;
	int o = 1 - g->me;
	return in[g->me] == g->n[g->me] && in[o] + g->unseen[o] == g->n[o] && table == t && unseen == g->stock + g->unseen[o];
}

/* a game here (every card known): the computer at lv0 / lv1; the log kept; the winner (-1 a draw, -2 broken) */
static int play(int rules, int lv0, int lv1, uint32_t seed)
{
	static struct du_game g;
	struct du_deck k;
	uint32_t rng = seed;
	du_new(&g, rules, -1);
	du_deck_new(&k, g.d, &rng);
	nlog = 0;
	while (g.state != DU_END) {
		int s = du_turn(&g), o = du_owes(&g, s), pub;
		char t[200] = "";
		if (o == DU_O_DRAW) du_deck_draw(&k, du_draw_need(&g, &pub), t, sizeof t);
		else if (o == DU_O_TRUMP || o == DU_O_LOW) du_reply(&g, s, t, sizeof t);
		else du_ai(&g, s, s ? lv1 : lv0, &rng, t, sizeof t);
		char wt[200], w[2], e[2];       /* the server's w, e as the mover gets them before (a draw: its count only) */
		snprintf(wt, sizeof wt, "%s", t);
		if (!strncmp(wt, "draw ", 5)) { char *sp = strchr(wt + 5, ' '); if (sp) *sp = 0; }
		int wired = du_wire(&g, s, wt, w, e);
		if (nlog >= MAXLOG || du_move(&g, s, t) != DU_OK || !conserved(&g)) { printf("bad move %d of side %d: %s\n", nlog, s, t); return -2; }
		int tn = du_turn(&g);
		if (!wired || w[0] != (tn < 0 ? '-' : '0' + tn) || (g.state == DU_END) != (e[0] != 0) ||
		    (e[0] && e[0] != (g.winner < 0 ? 'd' : '0' + g.winner))) { printf("wire %d of side %d: %s -> %s %s\n", nlog, s, t, w, e); return -2; }
		snprintf(logt[nlog], sizeof logt[nlog], "%s", t);
		logs[nlog++] = s;
	}
	return g.winner;
}

/* the log as side v sees it over the net: the other's draws as counts (the trump's open) */
static int seen_by(int rules, int v, struct du_game *g, int lie_at, const char *lie)
{
	du_new(g, rules, v);
	for (int i = 0; i < nlog; i++) {
		char t[200];
		snprintf(t, sizeof t, "%.199s", i == lie_at ? lie : logt[i]);
		if (logs[i] != v && !strncmp(t, "draw ", 5) && !(i == 2)) { char *sp = strchr(t + 5, ' '); if (sp) *sp = 0; }
		int r = du_move(g, logs[i], t);
		if (r != DU_OK) return i;
		if (!conserved(g)) return 1000 + i;
	}
	return -1;
}

static int mv(struct du_game *g, int side, const char *t) { return du_move(g, side, t); }
static int probe(const struct du_game *g, int side, const char *t)     /* a move tried on a copy (a bad one breaks it) */
{
	struct du_game c = *g;
	return du_move(&c, side, t);
}

int main(int argc, char **argv)
{
	int games = argc > 1 ? atoi(argv[1]) : 200, lgames = argc > 2 ? atoi(argv[2]) : 200;
	struct du_game g, h;

	/* the cards: 36: 9 a suit, 6..A; trumps beat the plain */
	du_new(&g, 0, -1);
	CHECK(g.d == 36 && g.per == 9 && du_rank(&g, 8) == 8 && du_suit(&g, 9) == 1, "36 cards");
	du_new(&g, DU_52, -1);
	CHECK(g.d == 52 && g.per == 13, "52 cards");

	/* a fixed game, 36 cards: side 0: 0..5 (♠6..♠J), side 1: 9..14 (♣6..♣J), the trump 18 (♦6) */
	du_new(&g, 0, -1);
	CHECK(du_turn(&g) == 0 && du_owes(&g, 0) == DU_O_DRAW && du_draw_need(&g, 0) == 6, "side 0 draws 6 first");
	CHECK(mv(&g, 1, "draw 6 9.10.11.12.13.14") == DU_E_TURN, "  not side 1's turn");
	du_new(&g, 0, -1);
	CHECK(mv(&g, 0, "draw 6 0.1.2.3.4.5") == DU_OK && mv(&g, 1, "draw 6 9.10.11.12.13.14") == DU_OK, "the deal");
	int pub;
	CHECK(du_draw_need(&g, &pub) == 1 && pub && mv(&g, 0, "draw 1 18") == DU_OK && g.tsuit == 2 && g.stock == 23, "the trump ♦6, 23 left");
	char t[64];
	CHECK(du_owes(&g, 1) == DU_O_LOW && du_reply(&g, 1, t, sizeof t) && !strcmp(t, "low -"), "side 1: no trump: %s", t);
	h = g;
	CHECK(mv(&h, 1, "low 19") == DU_E_RULE && h.bad, "  a false claim (not in the hand) breaks the game here");
	CHECK(mv(&g, 1, "low -") == DU_OK && mv(&g, 0, "low -") == DU_OK && g.att == 0, "no trumps: side 0 attacks");
	CHECK(g.limit == 6 && du_owes(&g, 0) == DU_O_ATTACK, "  the limit: 6");
	CHECK(probe(&g, 0, "a 0.1") == DU_E_RULE, "  two ranks at once: no");
	CHECK(mv(&g, 0, "a 0") == DU_OK && du_turn(&g) == 1 && du_cover_of(&g, 9) == -1 && du_cover_of(&g, 10) == -1, "♠6: ♣ cards do not beat it");
	CHECK(probe(&g, 1, "b 9") == DU_E_RULE && mv(&g, 1, "take") == DU_OK && du_owes(&g, 0) == DU_O_ADD, "  take: the attacker may add");
	CHECK(probe(&g, 0, "add 1") == DU_E_RULE, "  only the ranks on the table");
	CHECK(mv(&g, 0, "add") == DU_OK && g.n[1] == 7 && g.where[0] == DU_W_HAND1 && g.state == DU_REFILL && du_turn(&g) == 0, "add nothing: side 1 has 7; side 0 draws first");
	CHECK(du_draw_need(&g, 0) == 1 && mv(&g, 0, "draw 1 27") == DU_OK && g.state == DU_PLAY && g.att == 0, "  1 card; side 1 has 7: no draw; side 0 attacks again");
	char w[2], e[2];
	CHECK(du_wire(&g, 0, "a 27", w, e) && !strcmp(w, "1") && !e[0], "the server's turn after an attack: the defender's (%s)", w);
	CHECK(du_beats(&g, 27, 28) && !du_beats(&g, 28, 27) && du_beats(&g, 28, 18) && !du_beats(&g, 18, 28), "♥7 over ♥6, not under; the trump ♦6 over ♥7, not under");
	CHECK(mv(&g, 0, "a 27") == DU_OK && du_cover_of(&g, 28) == 0 && du_cover_of(&g, 19) == 0 && du_cover_of(&g, 10) == -1, "♥6 attacks: ♥7 and the trump ♦7 cover it, ♣7 not");

	/* transfer: переводной */
	du_new(&g, DU_TRANSFER, -1);
	mv(&g, 0, "draw 6 0.1.2.3.4.5"); mv(&g, 1, "draw 6 9.10.11.12.13.14"); mv(&g, 0, "draw 1 18");
	mv(&g, 1, "low -"); mv(&g, 0, "low -");
	CHECK(mv(&g, 0, "a 0") == DU_OK && du_can(&g, 1, 9) && mv(&g, 1, "t 9") == DU_OK && g.att == 1 && g.def == 0 && g.nt == 2, "♣6 passes ♠6 on: side 0 defends two");
	CHECK(probe(&g, 0, "t 1") == DU_E_RULE, "  only the same rank passes");
	h = g;
	h.me = 0;
	CHECK(mv(&h, 1, "a 3") == DU_E_TURN, "  side 0's turn now");
	du_new(&g, DU_TRANSFER, -1);
	mv(&g, 0, "draw 6 0.9.1.10.2.11"); mv(&g, 1, "draw 6 3.12.4.13.27.28"); mv(&g, 0, "draw 1 18");
	mv(&g, 1, "low -"); mv(&g, 0, "low -");
	CHECK(mv(&g, 0, "a 0") == DU_OK && mv(&g, 1, "b 3") == DU_OK && mv(&g, 0, "a 9") == DU_OK, "♠6 covered by ♠9, ♣6 thrown in");
	CHECK(probe(&g, 1, "t 27") == DU_E_RULE && !du_can(&g, 1, 27), "  a cover made: no transfer with ♥6 now");

	CHECK(du_wire(&g, 0, "resign", w, e) && !strcmp(e, "1"), "resign: the other wins (%s)", e);
	CHECK(!du_wire(&g, 0, "a 3", w, e), "  a bad move: no wire");

	/* the limits: no more than the bout's limit, no more uncovered than the defender's cards */
	du_new(&g, 0, -1);
	mv(&g, 0, "draw 6 0.9.18.1.10.19"); mv(&g, 1, "draw 6 2.3.4.5.6.7"); mv(&g, 0, "draw 1 35");
	mv(&g, 1, "low -"); mv(&g, 0, "low -");
	CHECK(mv(&g, 0, "a 0") == DU_OK && mv(&g, 1, "take") == DU_OK, "♠6, taken");
	h = g; h.limit = 2;
	CHECK(probe(&h, 0, "add 9.18") == DU_E_RULE && probe(&h, 0, "add 9") == DU_OK, "  the limit 2: one more, not two");
	h = g; h.n[1] = 2;
	CHECK(probe(&h, 0, "add 9.18") == DU_E_RULE, "  2 cards in the taker's hand: 1 + 2 uncovered too many");
	h = g;
	CHECK(du_can(&h, 0, 9) && !du_can(&h, 0, 1), "  du_can: a 6 may follow, a 7 not");
	CHECK(mv(&g, 0, "add 9.18") == DU_OK && g.n[1] == 9 && g.n[0] == 3 && du_owes(&g, 0) == DU_O_DRAW && du_draw_need(&g, 0) == 3, "both added: it has 9; side 0 draws 3");

	/* the claims: the lower trump attacks */
	du_new(&g, 0, -1);
	mv(&g, 0, "draw 6 0.1.2.3.4.20"); mv(&g, 1, "draw 6 9.10.11.12.13.19"); mv(&g, 0, "draw 1 18");
	CHECK(mv(&g, 1, "low 19") == DU_OK && mv(&g, 0, "low 20") == DU_OK && g.att == 1, "♦7 under ♦8: side 1 attacks");

	/* over the net: side 0 sees 1's draws as counts; 1's play of a card 0 holds breaks the game */
	du_new(&g, 0, 0);
	CHECK(mv(&g, 0, "draw 6") == DU_E_TEXT && !g.bad, "my draw comes with its cards (refused, not broken)");
	mv(&g, 0, "draw 6 0.1.2.3.4.5");
	CHECK(mv(&g, 1, "draw 6") == DU_OK && g.unseen[1] == 6, "the opponent's: 6 unseen");
	mv(&g, 0, "draw 1 18");
	CHECK(mv(&g, 1, "low 22") == DU_OK && g.where[22] == DU_W_HAND1 && g.unseen[1] == 5, "its claim shown: ♦J in its hand");
	mv(&g, 0, "low -");
	h = g;
	CHECK(g.att == 1 && mv(&h, 1, "a 3") == DU_E_CARD && h.bad, "it attacks with my ♠9: broken");
	h = g;
	CHECK(mv(&h, 1, "a 18") == DU_E_CARD, "  with the trump under the deck: broken");
	h = g; h.unseen[1] = 0;
	CHECK(probe(&h, 1, "a 30") == DU_E_CARD, "  an unseen card from a hand with none unseen: broken");
	CHECK(mv(&g, 1, "a 30") == DU_OK && g.unseen[1] == 4, "  with an unseen card: fine (checked at the end)");

	/* fuzz: texts of any kind into a game at every state: no crash, no broken bookkeeping */
	uint32_t fz = 99;
	int fz_bad = 0;
	for (int i = 0; i < 3000; i++) {
		if (i % 30 == 0) play(i & 3 ? DU_TRANSFER : 0, 1, 1, 400 + (uint32_t)i);
		struct du_game f;
		du_new(&f, i & 3 ? DU_TRANSFER : 0, (int)(fz % 3) - 1);
		int upto = (int)(du_rand(&fz) % (uint32_t)(nlog + 1));
		for (int q = 0; q < upto; q++) du_move(&f, logs[q], logt[q]);
		char tx[48];
		static const char *ops[] = { "a ", "b ", "t ", "add ", "draw ", "low ", "take", "done", "trump", "" };
		int p = snprintf(tx, sizeof tx, "%s", ops[du_rand(&fz) % 10]);
		while (p < 40 && (du_rand(&fz) & 3)) tx[p++] = "0123456789.. -x"[du_rand(&fz) % 15];
		tx[p] = 0;
		du_move(&f, (int)(du_rand(&fz) & 1), tx);
		if (!conserved(&f) && !f.bad) fz_bad++;
	}
	CHECK(!fz_bad, "fuzz: %d games with their cards lost", fz_bad);

	/* self-play: every variant, every level pair */
	int bad = 0, net_bad = 0, check_bad = 0, ended = 0, wins[3][3] = { { 0 } }, played[3][3] = { { 0 } };
	static const int rv[4] = { 0, DU_TRANSFER, DU_52, DU_TRANSFER | DU_52 };
	uint32_t seed = 12345;
	for (int i = 0; i < games; i++) {
		int rules = rv[i % 4], a = (i / 4) % 3, b = (i / 12) % 3;
		int w = play(rules, a, b, du_rand(&seed));
		if (w == -2) { bad++; continue; }
		ended++;
		played[a][b]++;
		if (w == 0) wins[a][b]++;
		for (int v = 0; v < 2; v++) {           /* both sides over the net: the same end */
			struct du_game nv;
			if (seen_by(rules, v, &nv, -1, "") >= 0 || nv.winner != w || nv.state != DU_END) net_bad++;
		}
		const char *lp[MAXLOG];
		for (int j = 0; j < nlog; j++) lp[j] = logt[j];
		du_new(&g, rules, 0);
		g.state = DU_END; g.winner = w; g.how = 0;
		if (!du_check(&g, lp, logs, nlog) || g.check[0] != DU_V_OK || g.check[1] != DU_V_OK) check_bad++;
	}
	CHECK(!bad && ended == games, "%d games of the computer: %d with a bad move", games, bad);
	CHECK(!net_bad, "every game the same seen from either side over the net: %d not", net_bad);
	CHECK(!check_bad, "every opened log honest: %d not", check_bad);

	/* lies at the end: a card it never drew; a false «no trump» */
	int lies = 0, caught = 0, lowlies = 0, lowcaught = 0;
	for (int i = 0; i < 40; i++) {
		int rules = rv[i % 4];
		if (play(rules, 1, 1, 777 + (uint32_t)i) == -2) continue;
		/* side 1's first card on the table changed for one side 1 never had and nobody saw by then */
		for (int j = 0; j < nlog; j++) {
			if (logs[j] != 1 || logt[j][0] != 'a' || logt[j][1] != ' ') continue;
			struct du_game sv;
			du_new(&sv, rules, -1);
			for (int q = 0; q < j; q++) du_move(&sv, logs[q], logt[q]);
			int fake = -1;
			for (int c = 0; c < sv.d && fake < 0; c++) if (sv.where[c] == DU_W_UNSEEN) fake = c;
			if (fake < 0) break;
			char lie[200];
			snprintf(lie, sizeof lie, "a %d", fake);
			struct du_game nv;
			int r = seen_by(rules, 0, &nv, j, lie);     /* side 0 over the net: the lie fits what it sees */
			lies++;
			const char *lp[MAXLOG];
			char keep[200];
			snprintf(keep, sizeof keep, "%s", logt[j]);
			snprintf(logt[j], sizeof logt[j], "%s", lie);
			for (int q = 0; q < nlog; q++) lp[q] = logt[q];
			du_new(&g, rules, 0);
			du_check(&g, lp, logs, j + 1);
			if ((r < 0 || r >= j) && g.check[1] == DU_V_LIE && g.check[0] == DU_V_OK) caught++;
			snprintf(logt[j], sizeof logt[j], "%s", keep);
			break;
		}
		/* side 1 claims no trump while it has one */
		struct du_game sv;
		du_new(&sv, rules, -1);
		for (int q = 0; q < 3; q++) du_move(&sv, logs[q], logt[q]);
		if (strcmp(logt[3], "low -")) {
			lowlies++;
			char keep[200];
			snprintf(keep, sizeof keep, "%s", logt[3]);
			snprintf(logt[3], sizeof logt[3], "low -");
			const char *lp[MAXLOG];
			for (int q = 0; q < nlog; q++) lp[q] = logt[q];
			du_new(&g, rules, 0);
			du_check(&g, lp, logs, 5);
			if (g.check[1] == DU_V_LIE) lowcaught++;
			snprintf(logt[3], sizeof logt[3], "%s", keep);
		}
	}
	CHECK(lies > 20 && caught == lies, "a card side 1 never had: caught at the end %d of %d", caught, lies);
	CHECK(lowlies > 10 && lowcaught == lowlies, "a false «no trump»: caught %d of %d", lowcaught, lowlies);

	/* the levels: wins of the row's level against the column's (side 0 vs side 1 and back) */
	int n2 = lgames;
	int lw[3][3] = { { 0 } }, ln[3][3] = { { 0 } };
	for (int i = 0; i < n2; i++)
		for (int a = 0; a < 3; a++)
			for (int b = a + 1; b < 3; b++) {
				int sw = i & 1, w = play(rv[(i / 2) % 4], sw ? b : a, sw ? a : b, 5000 + (uint32_t)i * 7 + (uint32_t)a * 3 + (uint32_t)b);
				if (w == -2) continue;
				ln[a][b]++;
				if (w == (sw ? 1 : 0)) lw[a][b]++;
				else if (w >= 0) lw[b][a]++;
			}
	printf("o21durak: wins (row against column): easy-normal %d:%d, easy-strong %d:%d, normal-strong %d:%d of %d\n",
	       lw[0][1], lw[1][0], lw[0][2], lw[2][0], lw[1][2], lw[2][1], ln[0][1]);
	CHECK(lw[1][0] > lw[0][1] * 2, "normal beats easy");
	CHECK(lw[2][0] > lw[0][2] * 2, "strong beats easy");
	CHECK(lw[2][1] > lw[1][2], "strong beats normal");
	(void)wins; (void)played;
	printf("o21durak host: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
