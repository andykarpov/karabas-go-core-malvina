/* О21.3 o21durak: the other player of a net game of Durak.mvx in the emulator, on the PC: durcore.c over mgnet.c
 * against fakesrv.py. join: waits for a waiting "durak" game (fakesrv's /ctl?waiting=durak) and joins it; invite:
 * makes one (RULES) and prints its code. Then plays: its owed draws, claims and the trump, its moves by du_ai (LEVEL),
 * till the game ends; at the end the whole log is read again (every card open) and checked (du_check). Prints a line per
 * move it writes and "BOT END <winner> <how> <check of the other>".
 *   durbot BASE join|invite SEED LEVEL [GO [RULES]]
 * GO: starts once fakesrv's flag "go" is GO (0: at once). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "mgnet.h"
#include "mghttp.h"
#include "durcore.h"

static char base[256], ctl[256];
static struct mg_http_ctx H = { 5000, 0 };

static int wait_res(struct mn_result *r)
{
	for (int k = 0; k < 1000; k++) { if (mn_result(r)) return 1; usleep(10000); }
	return 0;
}
static const char *rules_text(int r)
{
	static const char *t[4] = { "podkidnoy,36", "perevodnoy,36", "podkidnoy,52", "perevodnoy,52" };
	return t[r & 3];
}
int main(int argc, char **argv)
{
	if (argc < 5) return 2;
	snprintf(base, sizeof base, "%s", argv[1]);
	int root = (int)(strstr(base, "/api/") - base);
	snprintf(ctl, sizeof ctl, "%.*s/ctl?waiting=durak", root, base);
	char fl[300], body0[16];
	snprintf(fl, sizeof fl, "%.*s/ctl?flag=go", root, base);
	const char *go = argc > 5 ? argv[5] : "0";
	int level = atoi(argv[4]), rules = argc > 6 ? atoi(argv[6]) : 0;
	while (strcmp(go, "0")) {             /* the test says when */
		int n = mg_http(&H, fl, body0, sizeof body0 - 1);
		if (n > 0) { body0[n] = 0; char *nl = strchr(body0, '\n'); if (nl) *nl = 0; if (!strcmp(body0, go)) break; }
		usleep(100000);
	}
	int invite = !strcmp(argv[2], "invite");
	uint32_t rng = (uint32_t)strtoul(argv[3], 0, 10) | 1;
	static struct mn_result r;
	setvbuf(stdout, 0, _IOLBF, 0);
	if (!mn_start(base, "") || !mn_call(MN_HELLO, invite ? "Маша" : "Петя", 0, 0) || !wait_res(&r) || r.st != MG_S_POLLED) { printf("BOT hello failed\n"); return 1; }
	if (invite) {
		if (!mn_new("durak", rules_text(rules), rules & DU_52 ? 52 : 36, 0) || !wait_res(&r) || !r.r.code[0]) { printf("BOT new failed\n"); return 1; }
		printf("BOT code %s\n", r.r.code);
	} else {
		char code[64] = "";
		for (int k = 0; k < 6000 && !code[0]; k++) {   /* 10 min at most */
			if (k) usleep(100000);
			char body[256];
			int n = mg_http(&H, ctl, body, sizeof body - 1);
			if (n <= 0) continue;
			body[n] = 0;
			char *nl = strchr(body, '\n');
			if (nl && nl - body < 12) { *nl = 0; snprintf(code, sizeof code, "%.12s", body); }
		}
		if (!code[0] || !mn_call(MN_JOIN, code, 0, 0) || !wait_res(&r) || r.st != MG_S_POLLED) { printf("BOT join failed\n"); return 1; }
		printf("BOT joined %s\n", code);
	}
	static struct du_game G;
	struct mn_status st;
	mn_status(&st);
	int me = st.side;
	for (int i = 0; i < 4; i++) if (!strcmp(st.rules, rules_text(i))) rules = i;
	du_new(&G, rules, me);
	mn_open(1);
	int32_t applied = 0, seen_drop = 0, waiting = 0, checked = 0;
	for (int t = 0; t < 60000; t++) {     /* 10 min */
		mn_status(&st);
		if (st.dropped != seen_drop) { seen_drop = st.dropped; waiting = 0; printf("BOT dropped (%s)\n", st.why); }
		int32_t n = mn_moves();
		while (applied < n) {
			int side;
			const char *m = mn_move(applied++, &side);
			int e = du_move(&G, side, m);
			if (side == me) waiting = 0;
			if (e) { printf("BOT bad move %d: %s (%d)\n", side, m, e); printf("BOT END bad\n"); mn_stop(); return 1; }
		}
		if (G.state == DU_END && st.opened && applied == mn_moves() && !checked) {
			static const char *lp[MN_LOG];
			static int sd[MN_LOG];
			for (int32_t i = 0; i < n && i < MN_LOG; i++) lp[i] = mn_move(i, &sd[i]);
			du_check(&G, lp, sd, (int)n);
			checked = 1;
			break;
		}
		if (st.state == MG_END && G.state != DU_END && applied == mn_moves() && st.opened) { printf("BOT the server ended it\n"); break; }
		if (!waiting && !st.writing && st.state == MG_PLAY && !G.bad && G.state != DU_END && du_turn(&G) == me) {
			int o = du_owes(&G, me), pub = 0, ok = 0;
			char t1[200], w[2], e[2];
			if (o == DU_O_DRAW) {
				int k = du_draw_need(&G, &pub);
				snprintf(t1, sizeof t1, "draw %d", k);
				ok = du_wire(&G, me, t1, w, e) && mn_draw(k, pub, w, e);
			} else {
				ok = o == DU_O_LOW || o == DU_O_TRUMP ? du_reply(&G, me, t1, sizeof t1) > 0 : du_ai(&G, me, level, &rng, t1, sizeof t1) > 0;
				ok = ok && du_wire(&G, me, t1, w, e) && mn_write(t1, w, e);
			}
			if (ok) { waiting = 1; printf("BOT %s\n", t1); }
		}
		if (t % 10 == 0) mn_kick();          /* the test's opponent: polls often */
		usleep(10000);
	}
	printf("BOT END %d %d %d\n", G.winner, G.how, G.check[1 - me]);
	mn_stop();
	return 0;
}
