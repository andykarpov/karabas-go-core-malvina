/* О21.4 o21chess: the other player of the net games of Chess.mvx in the emulator, on the PC: chesscore.c over mgnet.c
 * against fakesrv.py.   chbot BASE GAMES
 * Waits for the flag "go" = 1, joins the waiting "chess" game; then a letter a game, each next one the last's rematch:
 * made by the bot once "go" is 2, 3, ... (the game's number), or with "+" before the letter by the other side. The
 * letters: m mates by the fool's mate (black); o offers a draw with its first move; d takes the draw offered to it;
 * b sends a wrong move, then waits for the end; c claims a draw with its first move; h plays its first legal moves.
 * Prints "BOT END <letter> <the server's result> <its moves the log has>". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "mgnet.h"
#include "mghttp.h"
#include "chesscore.h"

static char base[256], ctl[300];
static struct mg_http_ctx H = { 5000, 0 };
static struct ch_game G;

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
	if (argc < 3) return 2;
	snprintf(base, sizeof base, "%s", argv[1]);
	snprintf(ctl, sizeof ctl, "%.*s/ctl?", (int)(strstr(base, "/api/") - base), base);
	static struct mn_result r;
	setvbuf(stdout, 0, _IOLBF, 0);
	wait_go(1);
	if (!mn_start(base, "") || !mn_call(MN_HELLO, "Петя", 0, 0) || !wait_res(&r) || r.st != MG_S_POLLED) return fail("hello");
	char code[16] = "";
	for (int k = 0; k < 3000 && !code[0]; k++) { snprintf(code, sizeof code, "%.12s", ask("waiting=chess")); if (!code[0]) usleep(100000); }
	if (!code[0] || !mn_call(MN_JOIN, code, 0, 0) || !wait_res(&r) || r.st != MG_S_POLLED) return fail("join");
	struct mn_status st;
	int me = 0;                             /* my colour */
	for (int gi = 1; *argv[2]; gi++) {
		int theirs = *argv[2] == '+';
		char kind = argv[2][theirs];
		argv[2] += theirs + 1;
		if (gi > 1 && theirs) {
			for (int t = 0; t < 30000; t++) { mn_status(&st); if (st.next[0]) break; if (t % 10 == 0) mn_kick(); usleep(10000); }
			if (!st.next[0] || !mn_call(MN_JOIN, st.next, 0, 0) || !wait_res(&r) || r.st != MG_S_POLLED) return fail("the rematch's join");
		} else if (gi > 1) {
			wait_go(gi);
			mn_status(&st);
			char prev[8];
			snprintf(prev, sizeof prev, "%s", st.code);
			if (!mn_new("chess", me ? "white" : "black", 0, prev) || !wait_res(&r) || !r.r.code[0]) return fail("rematch");
		}
		mn_status(&st);
		me = !strcmp(st.rules, "black") ^ st.side;
		printf("BOT game %c %s as %s\n", kind, st.code, me ? "black" : "white");
		ch_start(&G);
		mn_open(1);
		int32_t applied = 0, mine = 0;
		int offered = 0, waiting = 0, quiet = 0, drop = st.dropped;
		for (int t = 0; t < 60000; t++, usleep(10000)) {
			mn_status(&st);
			if (t % 10 == 0) mn_kick();
			if (st.dropped != drop) { drop = st.dropped; waiting = 0; printf("BOT dropped (%s)\n", st.why); }
			while (applied < mn_moves()) {
				int side;
				char x[12];
				snprintf(x, sizeof x, "%s", mn_move(applied++, &side));
				if (side == st.side) { waiting = 0; mine++; }
				struct ch_move m;
				offered = 0;
				char *q = strstr(x, " =");
				if (q) { *q = 0; offered = side != st.side; }
				if (ch_parse(&G, x, &m)) ch_make(&G, m);
				else if (side == st.side && !strcmp(x, "e2e5")) quiet = 1;
			}
			if (st.state == MG_END && applied == mn_moves() && !st.writing) break;
			if (st.state != MG_PLAY || waiting || quiet || st.writing || G.side != me || ch_state(&G)) continue;
			char x[12], w[2] = { (char)('0' + (st.side ^ 1)), 0 }, e[2] = "";
			static struct ch_move l[CH_MOVES];
			if (kind == 'd' && offered) { waiting = mn_write("draw", "-", "d"); continue; }
			if (!ch_legal(&G, l)) continue;
			struct ch_move m = l[0];
			if (kind == 'm') ch_parse(&G, mine ? "d8h4" : "e7e5", &m);
			if (kind == 'o') ch_parse(&G, "e2e4", &m);
			ch_text(m, x);
			ch_make(&G, m);
			if (ch_state(&G) == CH_MATE) { w[0] = '-'; e[0] = (char)('0' + st.side); }
			ch_unmake(&G);
			if (kind == 'o') strcat(x, " =");
			if (kind == 'b') strcpy(x, "e2e5");
			if (kind == 'c') { w[0] = '-'; e[0] = 'd'; }
			waiting = mn_write(x, w, e);
		}
		mn_status(&st);
		printf("BOT END %c %c %d\n", kind, st.res ? st.res : '?', (int)mine);
	}
	mn_stop();
	return 0;
}
