/* О21.6 o21corners: the other player of the net games of Corners.mvx in the emulator, on the PC: cncore.c over
 * mgnet.c against fakesrv.py.   cnbot BASE GAMES FEN (the position every game starts from: CORNERS_FEN of the test)
 * Waits for the flag "go" = 1, joins the waiting "corners" game; then a letter a game, each next one the last's rematch:
 * made by the bot once "go" is 2, 3, ... (the game's number), or with "+" before the letter by the other side. The
 * letters: h plays its first legal moves to the end; o offers a draw with its first move; d takes the draw offered to it;
 * b sends a wrong move, then waits for the end; c claims a draw with its first move.
 * Prints "BOT END <letter> <the server's result> <its own>": the own: the winner's side by its board, d a draw, - none. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "mgnet.h"
#include "mghttp.h"
#include "cncore.h"

static char base[256], ctl[300];
static struct mg_http_ctx H = { 5000, 0 };
static struct cn_game G;

static int wait_res(struct mn_result *r)
{
	for (int k = 0; k < 1000; k++) { if (mn_result(r)) return 1; usleep(10000); }
	return 0;
}
static const char *ask(const char *q)
{
	static char body[256];
	char url[400];
	snprintf(url, sizeof url, "%s%s", ctl, q);
	int n = mg_http(&H, url, body, sizeof body - 1);
	body[n > 0 ? n : 0] = 0;
	char *nl = strchr(body, '\n');
	if (nl) *nl = 0;
	return body;
}
static void wait_go(int go) { while (atoi(ask("flag=go")) < go) usleep(100000); }
static int fail(const char *w) { printf("BOT %s failed\n", w); return 1; }

int main(int argc, char **argv)
{
	if (argc < 4) return 2;
	snprintf(base, sizeof base, "%s", argv[1]);
	snprintf(ctl, sizeof ctl, "%.*s/ctl?", (int)(strstr(base, "/api/") - base), base);
	static struct mn_result r;
	setvbuf(stdout, 0, _IOLBF, 0);
	wait_go(1);
	if (!mn_start(base, "") || !mn_call(MN_HELLO, "Петя", 0, 0) || !wait_res(&r) || r.st != MG_S_POLLED) return fail("hello");
	char code[16] = "";
	for (int k = 0; k < 3000 && !code[0]; k++) { snprintf(code, sizeof code, "%.12s", ask("waiting=corners")); if (!code[0]) usleep(100000); }
	if (!code[0] || !mn_call(MN_JOIN, code, 0, 0) || !wait_res(&r) || r.st != MG_S_POLLED) return fail("join");
	struct mn_status st;
	int me = 0;                             /* my colour */
	static char again[2][40];
	for (int gi = 1; *argv[2]; gi++) {
		int theirs = *argv[2] == '+';
		char kind1 = argv[2][theirs];
		argv[2] += theirs + 1;
		if (gi > 1 && theirs) {
			for (int t = 0; t < 30000; t++) { mn_status(&st); if (st.next[0]) break; if (t % 10 == 0) mn_kick(); usleep(10000); }
			if (!st.next[0] || !mn_call(MN_JOIN, st.next, 0, 0) || !wait_res(&r) || r.st != MG_S_POLLED) return fail("the rematch's join");
		} else if (gi > 1) {
			wait_go(gi);
			mn_status(&st);
			char prev[8];
			snprintf(prev, sizeof prev, "%s", st.code);
			if (!mn_new("corners", me ? again[0] : again[1], 0, prev) || !wait_res(&r) || !r.r.code[0]) return fail("rematch");
		}
		mn_status(&st);
		int kind = st.rules[0] == '3' ? CN_9 : st.rules[0] == '4' ? CN_12 : CN_SLANT, win;
		me = (strstr(st.rules, ",black") != 0) ^ st.side;
		for (int c = 0; c < 2; c++) snprintf(again[c], sizeof again[c], "%.*s,%s", (int)strcspn(st.rules, ","), st.rules, c ? "black" : "white");
		printf("BOT game %c %s as %s\n", kind1, st.code, me ? "black" : "white");
		if (!cn_fen(&G, kind, argv[3])) return fail("the position");
		mn_open(1);
		int32_t applied = 0;
		int offered = 0, waiting = 0, quiet = 0, drop = st.dropped;
		for (int t = 0; t < 60000; t++, usleep(10000)) {
			mn_status(&st);
			if (t % 10 == 0) mn_kick();
			if (st.dropped != drop) { drop = st.dropped; waiting = 0; printf("BOT dropped (%s)\n", st.why); }
			while (applied < mn_moves()) {
				int side;
				char x[CN_TEXT + 4];
				snprintf(x, sizeof x, "%s", mn_move(applied++, &side));
				if (side == st.side) waiting = 0;
				struct cn_move m;
				offered = 0;
				char *q = strstr(x, " =");
				if (q) { *q = 0; offered = side != st.side; }
				if (cn_parse(&G, x, &m)) cn_make(&G, m);
				else if (side == st.side && !strcmp(x, "a1-a2")) quiet = 1;
			}
			if (st.state == MG_END && applied == mn_moves() && !st.writing) break;
			if (st.state != MG_PLAY || waiting || quiet || st.writing || G.side != me || cn_state(&G, &win)) continue;
			char x[CN_TEXT + 4], w[2] = { (char)('0' + (st.side ^ 1)), 0 }, e[2] = "";
			static struct cn_move l[CN_MOVES];
			if (kind1 == 'd' && offered) { waiting = mn_write("draw", "-", "d"); continue; }
			int n = cn_legal(&G, l);
			if (!n) continue;
			struct cn_move m = l[0];
			cn_text(m, x);
			cn_make(&G, m);
			if (cn_state(&G, &win)) { w[0] = '-'; e[0] = win < 0 ? 'd' : (char)('0' + (win == me ? st.side : st.side ^ 1)); }
			cn_unmake(&G);
			if (kind1 == 'o') strcat(x, " =");
			if (kind1 == 'b') strcpy(x, "a1-a2");
			if (kind1 == 'c') { w[0] = '-'; e[0] = 'd'; }
			waiting = mn_write(x, w, e);
		}
		mn_status(&st);
		int s0 = cn_state(&G, &win);
		printf("BOT END %c %c %c\n", kind1, st.res ? st.res : '?', !s0 ? '-' : win < 0 ? 'd' : (char)('0' + (win == me ? st.side : st.side ^ 1)));
	}
	mn_stop();
	return 0;
}
