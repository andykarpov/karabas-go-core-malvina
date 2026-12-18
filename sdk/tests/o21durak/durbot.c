/* О21.3 o21durak: the other player of a net game of Durak.mvx in the emulator, on the PC: durcore.c over mgnet.c
 * against fakesrv.py. join: waits for a waiting "durak" game (fakesrv's /ctl?waiting=durak) and joins it; invite:
 * makes one (RULES) and prints its code. Then plays: its owed draws, claims and the trump, its moves by du_ai (LEVEL),
 * till the game ends; at the end the whole log is read again (every card open) and checked (du_check). Prints a line per
 * move it writes and "BOT END <winner> <how> <check of the other>".
 *   durbot BASE join|invite SEED LEVEL [GO [RULES [GAMES]]]
 * GO: starts once fakesrv's flag "go" is GO (0: at once). GAMES: a letter a game, played one after another (each next
 * one the rematch of the last, made by the bot once the last is checked and the flag "go" is GO + its number): h honest; l a liar: at its first attack it
 * swaps a card of its hand for one it has not seen, attacks with that one and gives up at its next move (the end's
 * check must find the lie); b a breaker: at its first attack it plays the open trump under the deck (the other side's
 * core must stop the game at once), waits
 * for the other side to give up. "+" before a letter: the other side makes that rematch, the bot joins it. Default "h". */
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
static void wait_go(const char *fl, const char *go)   /* the test says when: fakesrv's flag "go" */
{
	char body[16];
	while (strcmp(go, "0")) {
		int n = mg_http(&H, fl, body, sizeof body - 1);
		if (n > 0) { body[n] = 0; char *nl = strchr(body, '\n'); if (nl) *nl = 0; if (!strcmp(body, go)) break; }
		usleep(100000);
	}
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
	char fl[300];
	snprintf(fl, sizeof fl, "%.*s/ctl?flag=go", root, base);
	const char *go = argc > 5 ? argv[5] : "0";
	int level = atoi(argv[4]), rules = argc > 6 ? atoi(argv[6]) : 0;
	wait_go(fl, go);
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
	const char *games = argc > 7 ? argv[7] : "h";
	static struct du_game G;
	struct mn_status st;
	for (int gi = 0; *games; gi++) {
		int theirs = *games == '+';
		char kind = games[theirs];
		games += theirs + 1;
		if (gi && theirs) {                 /* the other side's rematch: waited for, joined */
			for (int t = 0; t < 30000; t++) { mn_status(&st); if (st.next[0]) break; if (t % 10 == 0) mn_kick(); usleep(10000); }
			if (!st.next[0] || !mn_call(MN_JOIN, st.next, 0, 0) || !wait_res(&r) || r.st != MG_S_POLLED) { printf("BOT join of the rematch failed\n"); return 1; }
			printf("BOT joined the rematch %s\n", r.r.code);
		} else if (gi) {                           /* the rematch of the last game (once the flag "go" is GO + gi): the opponent joins it */
			char prev[8], g2[16];
			snprintf(g2, sizeof g2, "%d", (atoi(go) & 0xFFFF) + gi);
			wait_go(fl, g2);
			mn_status(&st);
			snprintf(prev, sizeof prev, "%s", st.code);
			if (!mn_new("durak", rules_text(rules), rules & DU_52 ? 52 : 36, prev) || !wait_res(&r) || !r.r.code[0]) { printf("BOT rematch failed\n"); return 1; }
			printf("BOT rematch %s\n", r.r.code);
		}
		mn_status(&st);
		int me = st.side;
		for (int i = 0; i < 4; i++) if (!strcmp(st.rules, rules_text(i))) rules = i;
		du_new(&G, rules, me);
		mn_open(1);
		int32_t applied = 0, seen_drop = st.dropped, waiting = 0, checked = 0, lied = 0, broke = 0;
		for (int t = 0; t < 60000; t++) {     /* 10 min */
			mn_status(&st);
			if (st.state == MG_WAIT) { if (t % 10 == 0) mn_kick(); usleep(10000); continue; }
			if (st.dropped != seen_drop) { seen_drop = st.dropped; waiting = 0; printf("BOT dropped (%s)\n", st.why); }
			int32_t n = mn_moves();
			while (applied < n) {
				int side;
				const char *m = mn_move(applied++, &side);
				int e = du_move(&G, side, m);
				if (side == me) waiting = 0;
				if (e && kind == 'b' && side == me) { printf("BOT END broke\n"); broke = 1; }
				else if (e && !broke) { printf("BOT bad move %d: %s (%d)\n", side, m, e); printf("BOT END bad\n"); mn_stop(); return 1; }
			}
			if (broke) {                        /* till the other side gives up */
				if (st.state == MG_END) break;
				if (t % 10 == 0) mn_kick();
				usleep(10000);
				continue;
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
				} else if (lied && o != DU_O_LOW && o != DU_O_TRUMP) {
					snprintf(t1, sizeof t1, "resign");
					ok = du_wire(&G, me, t1, w, e) && mn_write(t1, w, e);
				} else if (kind != 'h' && o == DU_O_ATTACK && !lied) {
					uint8_t h[DU_MAX];
					int k = du_cards(&G, me, h);
					if (kind == 'b') {              /* the open trump: the other side knows it is not here */
						snprintf(t1, sizeof t1, "a %d", h[0]);
						ok = du_wire(&G, me, t1, w, e);
						snprintf(t1, sizeof t1, "a %d", G.trump);
						ok = ok && mn_write(t1, w, e);
					} else {                        /* a card not seen here, in place of the hand's last */
						int x = -1;
						for (int c = G.d - 1; c >= 0 && x < 0; c--) if (G.where[c] == DU_W_UNSEEN) x = c;
						if (x >= 0 && k) {
							G.where[h[k - 1]] = DU_W_UNSEEN;
							G.where[x] = (uint8_t)(me ? DU_W_HAND1 : DU_W_HAND0);
							snprintf(t1, sizeof t1, "a %d", x);
							ok = du_wire(&G, me, t1, w, e) && mn_write(t1, w, e);
						}
					}
					lied = ok;
				} else {
					ok = o == DU_O_LOW || o == DU_O_TRUMP ? du_reply(&G, me, t1, sizeof t1) > 0 : du_ai(&G, me, level, &rng, t1, sizeof t1) > 0;
					ok = ok && du_wire(&G, me, t1, w, e) && mn_write(t1, w, e);
				}
				if (ok) { waiting = 1; printf("BOT %s\n", t1); }
			}
			if (t % 10 == 0) mn_kick();          /* the test's opponent: polls often */
			usleep(10000);
		}
		if (!broke) printf("BOT END %d %d %d\n", G.winner, G.how, G.check[1 - me]);
	}
	mn_stop();
	return 0;
}
