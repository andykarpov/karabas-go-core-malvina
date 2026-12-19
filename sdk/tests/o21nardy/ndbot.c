/* О21.8 o21nardy: the other player of the net games of Nardy.mvx in the emulator, on the PC: ndcore.c over mgnet.c
 * against fakesrv.py.   ndbot BASE GAMES FEN
 * Waits for the flag "go" = 1, joins the waiting "nardy" game; then a letter a game, each next one the last's rematch:
 * made by the bot once "go" is 2, 3, ... (the game's number), or with "+" before the letter by the other side. The
 * letters: h plays the first turn it finds, to the end; b throws, then sends a turn that is not one; n sends a turn
 * without a throw; r throws twice; c claims the game with its first turn.
 * Prints "BOT END <letter> <the server's result> <its own>": the own: the winner's side by its board, - none. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "mgnet.h"
#include "mghttp.h"
#include "ndcore.h"

static char base[256], ctl[300];
static struct mg_http_ctx H = { 5000, 0 };
static struct nd_game G;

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
	for (int k = 0; k < 3000 && !code[0]; k++) { snprintf(code, sizeof code, "%.12s", ask("waiting=nardy")); if (!code[0]) usleep(100000); }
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
			if (!mn_new("nardy", me ? again[0] : again[1], 0, prev) || !wait_res(&r) || !r.r.code[0]) return fail("rematch");
		}
		mn_status(&st);
		me = (strstr(st.rules, ",black") != 0) ^ st.side;
		for (int c = 0; c < 2; c++) snprintf(again[c], sizeof again[c], "long,%s", c ? "black" : "white");
		printf("BOT game %c %s as %s\n", kind1, st.code, me ? "black" : "white");
		if (!nd_fen(&G, argv[3])) return fail("the position");
		mn_open(1);
		int32_t applied = 0;
		int waiting = 0, quiet = 0, rolls = 0, win, drop = st.dropped;
		for (int t = 0; t < 60000; t++, usleep(10000)) {
			mn_status(&st);
			if (t % 10 == 0) mn_kick();
			if (st.dropped != drop) { drop = st.dropped; waiting = 0; printf("BOT dropped (%s)\n", st.why); }
			while (applied < mn_moves()) {
				int side, a, b;
				char x[60];
				snprintf(x, sizeof x, "%s", mn_move(applied++, &side));
				if (side == st.side) waiting = 0;
				if (sscanf(x, "roll 6 %d.%d", &a, &b) == 2) { if (!G.rolled) nd_roll(&G, a, b); }
				else if (nd_parse(&G, x)) nd_end(&G);
				else if (side == st.side) quiet = 1;
			}
			if (st.state == MG_END && applied == mn_moves() && !st.writing) break;
			if (st.state != MG_PLAY || waiting || quiet || st.writing || G.side != me || nd_over(&G, &win)) continue;
			char x[ND_TEXT], own[2] = { (char)('0' + st.side), 0 }, w[2] = { (char)('0' + (st.side ^ 1)), 0 }, e[2] = "";
			if (kind1 == 'n') { waiting = mn_write("pass", w, ""); continue; }
			if (!G.rolled || (kind1 == 'r' && rolls < 2)) { waiting = mn_roll(2, 6, own); rolls += waiting; continue; }
			if (kind1 == 'r') continue;
			while (!nd_ready(&G)) {
				int f = 0, d = 0;
				for (int q = 24; q && !f; q--) for (d = 6; d; d--) if (nd_can(&G, q, d) >= 0) { f = q; break; }
				nd_step(&G, f, d);
			}
			nd_text(&G.t, x);
			if (nd_over(&G, &win)) { w[0] = '-'; e[0] = own[0]; }
			while (nd_undo(&G)) ;
			if (kind1 == 'b') strcpy(x, "24:6 24:6 24:6");
			if (kind1 == 'c') { w[0] = '-'; e[0] = own[0]; }
			waiting = mn_write(x, w, e);
		}
		mn_status(&st);
		int s0 = nd_over(&G, &win);
		printf("BOT END %c %c %c\n", kind1, st.res ? st.res : '?', !s0 ? '-' : (char)('0' + (win == me ? st.side : st.side ^ 1)));
	}
	mn_stop();
	return 0;
}
