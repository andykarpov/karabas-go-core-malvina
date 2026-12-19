/* О21.2 o21ships: shipcore.c on the PC (ASan): SHA-256, the fleets, games of the computer against itself (each
 * level, both rules), a game over the net as two machines see one log (hashes, answers, the fleets opened and
 * checked), a lie found at the end, the opponent's bad moves refused, a game replayed from its log, fuzz. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "shipcore.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void hex(const uint8_t *d, char *o) { for (int i = 0; i < 32; i++) sprintf(o + 2 * i, "%02x", d[i]); }
static void sha(void)
{
	static const char *in[] = { "", "abc", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq" };
	static const char *want[] = { "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
		"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
		"248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1" };
	char h[65];
	uint8_t d[32];
	for (int i = 0; i < 3; i++) { sh_sha256(in[i], (uint32_t)strlen(in[i]), d); hex(d, h); CHECK(!strcmp(h, want[i]), "sha256 %d: %s", i, h); }
	static char a[1000];                /* a million 'a' */
	memset(a, 'a', sizeof a);
	(void)a;
	static char m[1000000];
	memset(m, 'a', sizeof m);
	sh_sha256(m, sizeof m, d); hex(d, h);
	CHECK(!strcmp(h, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"), "sha256 1M: %s", h);
	sh_sha256(m, 64, d); hex(d, h);
	CHECK(!strcmp(h, "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb"), "sha256 64: %s", h);
	sh_sha256(m, 55, d); hex(d, h);
	CHECK(!strcmp(h, "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318"), "sha256 55: %s", h);
	sh_sha256(m, 56, d); hex(d, h);
	CHECK(!strcmp(h, "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a"), "sha256 56: %s", h);
}

static void fleets(void)
{
	uint32_t rng;
	struct sh_fleet f, p;
	char t[SH_FLEETTXT];
	int bad = 0, touch = 0;
	for (int rules = 0; rules < 2; rules++)
		for (int s = 1; s <= 500; s++) {
			sh_rand_seed(&rng, (uint32_t)s * 7919u);
			if (!sh_random(&f, rules, &rng) || !sh_valid(&f, rules)) bad++;
			sh_fleet_text(&f, t);
			if (strlen(t) != 39 || !sh_fleet_parse(&p, t, 39) || memcmp(&p, &f, sizeof f)) bad++;
			if (rules && !sh_valid(&f, 0)) touch++;      /* with the corners allowed, some do touch */
		}
	CHECK(!bad, "random fleets: %d bad", bad);
	CHECK(touch > 10, "corners allowed: touching fleets %d", touch);
	/* by hand: two ships touching by a corner, then by a side */
	sh_fleet_clear(&f);
	f.s[0] = (struct sh_ship){ 0, 0, 0, 1 };            /* 4: a1..d1 */
	CHECK(sh_fits(&f, 6, 4, 1, 0, SH_CORNERS) && !sh_fits(&f, 6, 4, 1, 0, 0), "a corner: by the rules");
	CHECK(!sh_fits(&f, 6, 4, 0, 0, SH_CORNERS) && !sh_fits(&f, 6, 3, 0, 0, SH_CORNERS), "a side, the same cell: never");
	CHECK(!sh_fits(&f, 0, 7, 0, 0, 0) && !sh_fits(&f, 0, 0, 7, 1, 0) && sh_fits(&f, 0, 6, 0, 0, 0), "the edge");
	CHECK(!sh_fleet_parse(&p, "03h.25v", 7), "short text");
	sh_fleet_text(&f, t);
	t[2] = 'x';
	CHECK(!sh_fleet_parse(&p, t, 39), "a bad direction");
	sh_rand_seed(&rng, 5);
	sh_random(&f, 0, &rng);
	f.s[9].v = 1;
	CHECK(!sh_valid(&f, 0), "a vertical single: not valid (one text per fleet)");
}

/* the computer against itself here: shots to win, the turns by the rules */
static int play_local(int rules, int l0, int l1, uint32_t seed, int *shots)
{
	static struct sh_game g;
	uint32_t rng;
	sh_rand_seed(&rng, seed);
	sh_new(&g, rules, -1);
	sh_random(&g.fleet[0], rules, &rng);
	sh_random(&g.fleet[1], rules, &rng);
	if (!sh_start(&g)) return -2;
	char t[100];
	for (int k = 0; k < 1000 && g.state == SH_PLAY; k++) {
		int s = g.turn;
		if (sh_owes(&g, s) != SH_O_SHOOT) return -3;
		int c = sh_ai(&g, s, s ? l1 : l0, &rng);
		if (c < 0) return -4;
		snprintf(t, sizeof t, "shot %d %d", c % SH_N, c / SH_N);
		if (sh_move(&g, s, t, (int)strlen(t)) != SH_OK) return -5;
		int a = 1 - s;
		if (sh_owes(&g, a) != SH_O_ANSWER || !sh_reply(&g, a, t, sizeof t)) return -6;
		int was = g.turn;
		if (sh_move(&g, a, t, (int)strlen(t)) != SH_OK) return -7;
		int res = g.last_res;
		if (g.state == SH_PLAY && g.turn != (res != SH_R_MISS && (rules & SH_AGAIN) ? was : a)) return -8;
	}
	if (g.state != SH_END || g.how != 0 || g.killed[g.winner] != SH_SHIPS) return -9;
	*shots = g.nshots[g.winner];
	for (int i = 0; i < SH_CELLS; i++)             /* every ship cell of the loser sunk, every sunk cell a ship's */
		if ((g.sea[g.winner][i] == SH_SUNK) != (sh_ship_at(&g.fleet[1 - g.winner], i) >= 0)) return -10;
	return g.winner;
}
static int solo(int rules, int lv, uint32_t seed)    /* the shots one level needs to kill a fleet (the other never shoots) */
{
	static struct sh_game g;
	uint32_t rng;
	char t[100];
	sh_rand_seed(&rng, seed);
	sh_new(&g, rules, -1);
	sh_random(&g.fleet[0], rules, &rng);
	sh_random(&g.fleet[1], rules, &rng);
	sh_start(&g);
	while (g.state == SH_PLAY && g.nshots[1] < SH_CELLS) {
		g.turn = 1;
		int c = sh_ai(&g, 1, lv, &rng);
		snprintf(t, sizeof t, "shot %d %d", c % SH_N, c / SH_N);
		if (sh_move(&g, 1, t, (int)strlen(t)) || !sh_reply(&g, 0, t, sizeof t) || sh_move(&g, 0, t, (int)strlen(t))) return -1;
	}
	return g.killed[1] == SH_SHIPS ? g.nshots[1] : -1;
}
static void local_games(void)
{
	double avg[3];
	for (int lv = 0; lv < 3; lv++) {
		long sum = 0;
		int n = 0, err = 0;
		for (int s = 1; s <= 150; s++) {
			int shots = 0, r = play_local(s % 2 ? SH_AGAIN : SH_AGAIN | SH_CORNERS, lv, lv, (uint32_t)(s * 101 + lv), &shots);
			if (r < 0) { if (!err) printf("level %d seed %d: %d\n", lv, s, r); err++; }
			int k = solo(s % 2 ? 0 : SH_CORNERS, lv, (uint32_t)(s * 7 + 3));
			if (k < 0) err++;
			else { sum += k; n++; }
		}
		CHECK(!err, "level %d: %d games went wrong", lv, err);
		avg[lv] = n ? (double)sum / n : 0;
	}
	printf("shots to win: easy %.1f, normal %.1f, strong %.1f\n", avg[0], avg[1], avg[2]);
	CHECK(avg[0] > avg[1] + 8 && avg[1] > avg[2] + 1 && avg[2] < 62, "the levels: %.1f %.1f %.1f", avg[0], avg[1], avg[2]);
	int w[2] = { 0, 0 }, sh;
	for (int s = 1; s <= 100; s++) { int r = play_local(0, 0, 2, (uint32_t)s * 31u, &sh); if (r >= 0) w[r]++; }
	CHECK(w[1] > 70, "strong beats easy: %d of 100", w[1]);
	int shots = 0;
	CHECK(play_local(0, 1, 1, 77, &shots) >= 0, "no shooting again (rules 0)");
	/* the first shot: strong at the most likely cells (never the edge), normal anywhere */
	static struct sh_game g;
	sh_new(&g, 0, -1);
	int edge[3] = { 0, 0, 0 };
	for (int lv = 0; lv < 3; lv++)
		for (uint32_t s = 1; s <= 200; s++) {
			uint32_t rng;
			sh_rand_seed(&rng, s);
			int c = sh_ai(&g, 1, lv, &rng), x = c % SH_N, y = c / SH_N;
			edge[lv] += x == 0 || y == 0 || x == SH_N - 1 || y == SH_N - 1;
		}
	CHECK(edge[2] == 0 && edge[1] > 40 && edge[0] > 40, "the first shot at the edge: %d %d %d", edge[0], edge[1], edge[2]);
}

/* ---------------------------------------------------------------- over the net: one log, two machines */
struct ev { int side; char t[201]; };
static struct ev logv[600];
static int nlog;
static struct sh_game M[2];
static char note[2][SH_NOTE];
static const char *salt[2] = { "0123456789abcdef", "fedcba9876543210" };
static int lie_side = -1, lie_at = -1;   /* the side answering "miss" to its shot lie_at */

static int lying;                        /* the move posted is a lie: the liar's own machine takes it too */
static void post(int side, const char *t)  /* a move into the log, seen by both (each checks it) */
{
	logv[nlog].side = side;
	snprintf(logv[nlog].t, sizeof logv[nlog].t, "%s", t);
	nlog++;
	for (int m = 0; m < 2; m++) {
		int liar = lying && m == side;
		if (liar) M[m].known[side] = 0;
		sh_move(&M[m], side, t, (int)strlen(t));
		if (liar) M[m].known[side] = 1;
	}
}
static int net_game(int rules, uint32_t seed, int lv)
{
	uint32_t rng;
	sh_rand_seed(&rng, seed);
	nlog = 0;
	for (int m = 0; m < 2; m++) {
		struct sh_fleet f;
		sh_new(&M[m], rules, m);
		sh_random(&f, rules, &rng);
		sh_note(note[m], &f, salt[m]);
		if (!sh_mine(&M[m], note[m]) || !sh_start(&M[m])) return -1;
	}
	char t[201], w[2], e[2];
	int answers = 0;
	for (int k = 0; k < 2000; k++) {
		int moved = 0;
		for (int m = 0; m < 2; m++) {
			int o = sh_owes(&M[m], m);
			if (o == SH_O_NONE) continue;
			lying = 0;
			if (o == SH_O_SHOOT) {
				int c = sh_ai(&M[m], m, lv, &rng);
				if (c < 0) return 1;            /* nothing left to shoot at: a lie kept a ship alive */
				snprintf(t, sizeof t, "shot %d %d", c % SH_N, c / SH_N);
			} else if (!sh_reply(&M[m], m, t, sizeof t)) return -2;
			if (o == SH_O_ANSWER && m == lie_side && answers++ >= lie_at && t[4] != 'm' && !strstr(t, "open")) {
				strcpy(t, "res m");
				lying = 1;
				lie_side = -2;              /* once */
			}
			if (!lying && !sh_wire(&M[m], m, t, w, e)) return -3;
			post(m, t);
			moved = 1;
			break;
		}
		if (!moved) break;
	}
	return 0;
}
static void net(void)
{
	CHECK(net_game(SH_AGAIN, 11, 2) == 0, "a net game");
	CHECK(M[0].state == SH_END && M[1].state == SH_END && M[0].winner == M[1].winner && M[0].how == 0, "ended, the same winner");
	CHECK(M[0].opened[0] && M[0].opened[1] && M[1].opened[0] && M[1].opened[1], "both opened");
	CHECK(M[0].check[1] == SH_V_OK && M[1].check[0] == SH_V_OK && !M[0].bad && !M[1].bad, "both checked: %d %d", M[0].check[1], M[1].check[0]);
	CHECK(!strcmp(logv[0].t + 5, M[1].hash[0]) && strlen(logv[0].t) == 69, "the hash first");
	CHECK(!strncmp(logv[nlog - 1].t, "open ", 5) && logv[nlog - 1].side == M[0].winner, "the winner opens last: %s", logv[nlog - 1].t);
	CHECK(strstr(logv[nlog - 2].t, "res k open ") == logv[nlog - 2].t && logv[nlog - 2].side != M[0].winner, "the loser's last kill opens its fleet");
	for (int i = 0; i < nlog; i++) if (strlen(logv[i].t) > 200) { CHECK(0, "a move over 200: %d", i); break; }
	/* the server's w / e for each kind */
	char w[2], e[2];
	static struct sh_game g;
	sh_new(&g, SH_AGAIN, 0);
	sh_mine(&g, note[0]);
	char t[100];
	sh_reply(&g, 0, t, sizeof t);
	CHECK(sh_owes(&g, 0) == SH_O_HASH && sh_wire(&g, 0, t, w, e) && !strcmp(w, "-") && !e[0], "the first hash: w -");
	sh_move(&g, 1, logv[0].side == 1 ? logv[0].t : logv[1].t, 69);
	CHECK(sh_wire(&g, 0, t, w, e) && !strcmp(w, "0"), "the second hash: w 0 (%s)", w);
	sh_move(&g, 0, t, (int)strlen(t));
	CHECK(g.state == SH_PLAY && sh_owes(&g, 0) == SH_O_SHOOT && sh_wire(&g, 0, "shot 3 4", w, e) && !strcmp(w, "1"), "a shot: w the other");
	CHECK(!sh_wire(&g, 1, "shot 3 4", w, e), "out of turn: refused");
	CHECK(sh_wire(&g, 1, "resign", w, e) && !w[0] && !strcmp(e, "0"), "resign: e the other");
	/* a lie: side 1 says "miss" once where it was hit: found at the end */
	int caught = 0, won = 0;
	for (int s = 0; s < 20; s++) {      /* the liar never wins unseen: its win shows a cheat, or the game cannot end */
		lie_side = 1; lie_at = 3 + s % 9;
		int r = net_game(0, 100 + (uint32_t)s, 1);
		if (M[0].state == SH_END && M[0].winner == 1) { won++; if (M[0].opened[1] && M[0].check[1] == SH_V_CHEAT) caught++; }
		else if (r == 1 || M[0].state != SH_END) caught++;
	}
	lie_side = -1;
	CHECK(caught == 20 && won > 3, "a lie: found %d of 20 (the liar won %d)", caught, won);
}

static void bad_moves(void)
{
	static struct sh_game g;
	uint32_t rng;
	struct sh_fleet f;
	sh_rand_seed(&rng, 9);
	sh_random(&f, 0, &rng);
	char n0[SH_NOTE], h1[65], t[100];
	sh_note(n0, &f, salt[0]);
#define FRESH() do { sh_new(&g, 0, 0); sh_mine(&g, n0); sh_start(&g); sh_reply(&g, 0, t, sizeof t); sh_move(&g, 0, t, 69); \
	snprintf(t, sizeof t, "hash %s", h1); sh_move(&g, 1, t, 69); } while (0)
	memset(h1, 'a', 64); h1[64] = 0;
	FRESH();
	CHECK(g.state == SH_PLAY && !g.bad, "both hashes: play");
	CHECK(sh_move(&g, 1, "shot 1 1", 8) == SH_E_TURN && g.bad == SH_E_TURN, "the other shoots out of turn: broken");
	FRESH();
	CHECK(sh_move(&g, 0, "shot 1 1", 8) == SH_OK && sh_move(&g, 0, "res m", 5) == SH_E_TURN && !g.bad, "mine: refused, not broken");
	CHECK(sh_move(&g, 1, "res q", 5) == SH_E_TEXT, "a bad answer");
	FRESH();
	sh_move(&g, 0, "shot 1 1", 8);
	sh_move(&g, 1, "res m", 5);
	CHECK(sh_move(&g, 1, "shot 2 2", 8) == SH_OK && sh_move(&g, 1, "shot 2 3", 8) == SH_E_TURN, "two shots without an answer");
	FRESH();
	sh_move(&g, 0, "shot 1 1", 8);
	sh_move(&g, 1, "res m", 5);
	sh_move(&g, 1, "shot 2 2", 8);
	sh_reply(&g, 0, t, sizeof t);
	sh_move(&g, 0, t, (int)strlen(t));
	CHECK(!g.bad && g.turn == (t[4] == 'm' ? 0 : 0), "my answer");
	/* impossible answers: five hits in a row, a kill of a length killed already */
	FRESH();
	int bad = 0, back = 0;
	for (int c = 0; c < 5 && !bad; c++) {   /* the other answers "hit" along row 0; it shoots row 9..7 back */
		snprintf(t, sizeof t, "shot %d 0", c);
		if (sh_move(&g, 0, t, 8)) bad = 100;
		int r = sh_move(&g, 1, "res h", 5);
		if (r) bad = c + 1;
		else if (g.turn != 1) bad = 99;
		else {
			snprintf(t, sizeof t, "shot %d %d", back % 10, 9 - back / 10);
			back++;
			sh_move(&g, 1, t, 8);
			sh_reply(&g, 0, t, sizeof t);
			if (sh_move(&g, 0, t, (int)strlen(t)) || g.turn != 0) bad = 98;
		}
	}
	CHECK(bad == 4, "a 4th hit in a row: refused (%d)", bad);
	FRESH();
	back = 0;
#define BACK() do { snprintf(t, sizeof t, "shot %d %d", back % 10, 9 - back / 10); back++; sh_move(&g, 1, t, 8); 	sh_reply(&g, 0, t, sizeof t); sh_move(&g, 0, t, (int)strlen(t)); } while (0)
	sh_move(&g, 0, "shot 0 0", 8); sh_move(&g, 1, "res k", 5);
	BACK();
	CHECK(g.turn == 0 && sh_move(&g, 0, "shot 1 1", 8) == SH_E_CELL && !g.bad, "mine at a cell by a killed ship: refused");
	sh_move(&g, 0, "shot 5 5", 8);
	CHECK(sh_move(&g, 1, "res h", 5) == SH_OK, "a hit");
	BACK();
	sh_move(&g, 0, "shot 6 5", 8);
	CHECK(sh_move(&g, 1, "res k", 5) == SH_OK && g.klen[0][2] == 1, "a two killed");
	/* singles: four kills of 1, a fifth one impossible */
	FRESH();
	int cells[5] = { 0, 22, 44, 66, 88 }, r5 = 0;
	back = 0;
	for (int i = 0; i < 5; i++) {
		snprintf(t, sizeof t, "shot %d %d", cells[i] % 10, cells[i] / 10);
		sh_move(&g, 0, t, 8);
		r5 = sh_move(&g, 1, "res k", 5);
		if (r5) break;
		BACK();
	}
	CHECK(r5 == SH_E_CELL, "a fifth single: refused (%d)", r5);
	FRESH();
	CHECK(sh_move(&g, 1, "open 03h.25v", 12) == SH_E_OPEN, "open before the end");
	FRESH();
	g.killed[0] = 9;                    /* the 10th kill over the net: the fleet must come with it */
	sh_move(&g, 0, "shot 4 4", 8);
	CHECK(sh_move(&g, 1, "res k", 5) == SH_E_OPEN && g.bad == SH_E_OPEN, "the last kill without the fleet: broken");
	FRESH();
	CHECK(sh_move(&g, 1, "hash abc", 8) == SH_E_HASH, "a hash in play");
	sh_new(&g, 0, 0);
	sh_mine(&g, n0);
	snprintf(t, sizeof t, "hash %s", h1);
	CHECK(sh_move(&g, 1, t, 69) == SH_OK && sh_move(&g, 1, t, 69) == SH_E_HASH && g.bad, "a second hash");
	sh_new(&g, 0, 0);
	sh_mine(&g, n0);
	CHECK(sh_move(&g, 0, "hash 0000000000000000000000000000000000000000000000000000000000000000", 69) == SH_E_HASH && !g.bad, "not my fleet's hash: refused");
	CHECK(sh_move(&g, 1, "hash 00000000000000000000000000000000000000000000000000000000000000", 67) == SH_E_HASH, "a short hash");
	FRESH();
	CHECK(sh_move(&g, 1, "resign", 6) == SH_OK && g.state == SH_END && g.winner == 0 && g.how == 1, "the other resigns: mine");
	FRESH();
	CHECK(sh_move(&g, 1, "timeout", 7) == SH_OK && g.state == SH_END && g.winner == 0 && g.how == 2, "timeout: the other lost");
	CHECK(sh_move(&g, 1, "resign", 6) == SH_E_OVER, "over");
	sh_new(&g, 0, 0);
	CHECK(sh_move(&g, 0, "timeout", 7) == SH_OK && g.winner == -1, "timeout before any move: nobody");
	CHECK(!sh_mine(&g, "ships1 00h.00h.00h.00h.00h.00h.00h.00h.00h.00h 0123456789abcdef"), "a note of a bad fleet");
	CHECK(!sh_mine(&g, "ships1 x"), "a broken note");
	/* fuzz: random bytes, then random plausible moves, from both sides */
	uint32_t z;
	sh_rand_seed(&z, 4242);
	for (int it = 0; it < 20000; it++) {
		if (it % 200 == 0) FRESH();
		char b[210];
		int len = (int)(sh_rand(&z) % 80) + 1;
		if (sh_rand(&z) % 2) {
			static const char *w[] = { "shot ", "res ", "open ", "hash ", "resign", "timeout", "res k open " };
			int k = snprintf(b, sizeof b, "%s", w[sh_rand(&z) % 7]);
			for (int i = k; i < len + k && i < 200; i++) b[i] = "0123456789 .hvkmaf"[sh_rand(&z) % 18];
			len = len + k > 200 ? 200 : len + k;
		} else for (int i = 0; i < len; i++) b[i] = (char)(sh_rand(&z) & 0xFF);
		sh_move(&g, (int)(sh_rand(&z) % 3), b, len);
		sh_owes(&g, 0); sh_reply(&g, 0, t, sizeof t);
	}
	CHECK(1, "fuzz");
}

static void replay(void)                /* a log replayed from the start: the same game (resume after a power off) */
{
	net_game(SH_AGAIN | SH_CORNERS, 55, 2);
	static struct sh_game r;
	sh_new(&r, SH_AGAIN | SH_CORNERS, 1);
	CHECK(sh_mine(&r, note[1]) && sh_start(&r), "the note");
	for (int i = 0; i < nlog; i++) sh_move(&r, logv[i].side, logv[i].t, (int)strlen(logv[i].t));
	CHECK(!memcmp(&r, &M[1], sizeof r), "replayed: the same");
	CHECK(r.check[0] == SH_V_OK && r.state == SH_END, "checked again");
	/* the same log, side 0's opened salt changed: its fleet no more the hashed one */
	sh_new(&r, SH_AGAIN | SH_CORNERS, 1);
	sh_mine(&r, note[1]);
	sh_start(&r);
	for (int i = 0; i < nlog; i++) {
		char t[201];
		snprintf(t, sizeof t, "%s", logv[i].t);
		if (logv[i].side == 0 && strstr(t, "open ")) t[strlen(t) - 1] = t[strlen(t) - 1] == '0' ? '1' : '0';
		sh_move(&r, logv[i].side, t, (int)strlen(t));
	}
	CHECK(r.opened[0] && r.check[0] == SH_V_CHEAT, "another salt: a cheat (%d)", r.check[0]);
}

int main(void)
{
	sha();
	fleets();
	local_games();
	net();
	bad_moves();
	replay();
	printf("o21ships host: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
