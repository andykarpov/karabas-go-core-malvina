/* О21.2 o21ships: the other player of a net game of Ships.mvx in the emulator, on the PC: shipcore.c over mgnet.c
 * against fakesrv.py. join: waits for a waiting "ships" game (fakesrv's /ctl?waiting=ships) and joins it; invite: makes
 * one ("classic,again") and prints its code. Then: a random fleet (the seed), the note, the hash; answers, shoots
 * (sh_ai level 1) and opens till the game ends; "resign" in the log ends it too. Prints a line per move it writes and
 * "BOT END <winner> <how> <check of the other>" at the end.
 *   shipbot BASE join SEED [go]   (go: joins once fakesrv's flag "go" is 1)
 *   shipbot BASE invite SEED [OUT] (OUT: a file the code is written to) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "mgnet.h"
#include "mghttp.h"
#include "shipcore.h"

static char base[256], ctl[256];
static struct mg_http_ctx H = { 5000, 0 };

static int wait_res(struct mn_result *r)
{
	for (int k = 0; k < 1000; k++) { if (mn_result(r)) return 1; usleep(10000); }
	return 0;
}
int main(int argc, char **argv)
{
	if (argc < 4) return 2;
	snprintf(base, sizeof base, "%s", argv[1]);
	snprintf(ctl, sizeof ctl, "%.*s/ctl?waiting=ships", (int)(strstr(base, "/api/") - base), base);
	int invite = !strcmp(argv[2], "invite");
	uint32_t rng;
	sh_rand_seed(&rng, (uint32_t)strtoul(argv[3], 0, 10));
	static struct mn_result r;
	setvbuf(stdout, 0, _IOLBF, 0);
	if (!mn_start(base, "") || !mn_call(MN_HELLO, invite ? "Маша" : "Петя", 0, 0) || !wait_res(&r) || r.st != MG_S_POLLED) { printf("BOT hello failed\n"); return 1; }
	if (invite) {
		if (!mn_call(MN_NEW, "ships", "classic,again", 0) || !wait_res(&r) || !r.r.code[0]) { printf("BOT new failed\n"); return 1; }
		printf("BOT code %s\n", r.r.code);
		if (argc > 4) { FILE *f = fopen(argv[4], "w"); if (f) { fprintf(f, "%s\n", r.r.code); fclose(f); } }
	} else {
		char code[64] = "", fl[300], body0[16];
		snprintf(fl, sizeof fl, "%.*s/ctl?flag=go", (int)(strstr(base, "/api/") - base), base);
		while (argc > 4 && !strcmp(argv[4], "go") && !(mg_http(&H, fl, body0, sizeof body0 - 1) > 0 && body0[0] == '1')) usleep(100000);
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
	static struct sh_game G;
	static struct sh_fleet f;
	struct mn_status st;
	mn_status(&st);
	int me = st.side;
	sh_new(&G, SH_AGAIN, me);
	sh_random(&f, SH_AGAIN, &rng);
	char salt[SH_SALT + 1], note[SH_NOTE];
	for (int i = 0; i < SH_SALT; i++) salt[i] = "0123456789abcdef"[sh_rand(&rng) & 15];
	salt[SH_SALT] = 0;
	sh_note(note, &f, salt);
	sh_mine(&G, note);
	if (!mn_call(MN_NOTE, note, 0, 0) || !wait_res(&r) || r.st != MG_S_POLLED) { printf("BOT note failed\n"); return 1; }
	mn_open(1);
	int32_t applied = 0, seen_drop = 0, waiting = 0;
	for (int t = 0; t < 60000; t++) {     /* 10 min */
		mn_status(&st);
		if (st.dropped != seen_drop) { seen_drop = st.dropped; waiting = 0; printf("BOT dropped (%s)\n", st.why); }
		int32_t n = mn_moves();
		while (applied < n) {
			int side;
			const char *m = mn_move(applied++, &side);
			int e = sh_move(&G, side, m, (int)strlen(m));
			if (side == me) waiting = 0;
			if (e) printf("BOT bad move %d: %s (%d)\n", side, m, e);
		}
		if (G.state == SH_END && sh_owes(&G, me) != SH_O_OPEN && ((G.opened[0] && G.opened[1]) || G.how)) break;
		if (st.state == MG_END && G.state != SH_END) { printf("BOT the server ended it\n"); break; }
		if (!waiting && !st.writing && st.state == MG_PLAY && !G.bad) {
			int o = sh_owes(&G, me);
			char t1[96], w[2], e[2];
			int ok = 0;
			if (o == SH_O_SHOOT) {
				int c = sh_ai(&G, me, 1, &rng);
				snprintf(t1, sizeof t1, "shot %d %d", c % SH_N, c / SH_N);
				ok = 1;
			} else if (o != SH_O_NONE) ok = sh_reply(&G, me, t1, sizeof t1) > 0;
			if (ok && sh_wire(&G, me, t1, w, e) && mn_write(t1, w, e)) { waiting = 1; printf("BOT %s\n", t1); }
		}
		if (t % 10 == 0) mn_kick();          /* the test's opponent: polls often */
		usleep(10000);
	}
	printf("BOT END %d %d %d\n", G.winner, G.how, G.check[1 - me]);
	mn_stop();
	return 0;
}
