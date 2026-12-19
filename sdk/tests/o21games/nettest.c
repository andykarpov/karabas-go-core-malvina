/* О21 o21games: mgnet.c (the net task) on the PC against fakesrv.py: this process plays A through the task, a child
 * process plays B with a session of its own (mghttp's buffers: one per process). The log in order, a lost reply's
 * write not doubled, a stale write dropped and seen, the status.   nettest http://127.0.0.1:PORT/api/malvina/game/ */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "mgnet.h"
#include "mghttp.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static char base[256], ctl[256];
static struct mg_http_ctx H = { 5000, 0 };

static void control(const char *q)
{
	char url[300], body[64];
	snprintf(url, sizeof url, "%s?%s", ctl, q);
	mg_http(&H, url, body, sizeof body - 1);
}
static int ask(const char *q)           /* the number the control port answers */
{
	char url[300], body[64];
	snprintf(url, sizeof url, "%s?%s", ctl, q);
	int n = mg_http(&H, url, body, sizeof body - 1);
	body[n > 0 ? n : 0] = 0;
	return atoi(body);
}
static int waits(const char *g)         /* how many games of that kind wait on the server */
{
	char url[300], body[256];
	snprintf(url, sizeof url, "%s?waiting=%s", ctl, g);
	int n = mg_http(&H, url, body, sizeof body - 1), c = 0;
	for (int k = 0; k < n; k++) c += body[k] == '\n';
	return c;
}
static int idle(void) { for (int k = 0; k < 500 && mn_busy(); k++) usleep(10000); return !mn_busy(); }
static int held(void) { for (int k = 0; k < 300; k++) { if (ask("held=1")) return 1; usleep(10000); } return 0; }
static int wait_res(struct mn_result *r)
{
	for (int k = 0; k < 500; k++) { if (mn_result(r)) return 1; usleep(10000); }
	return 0;
}
static int wait_for(int32_t moves, int state)  /* the log grown to moves (and the state) */
{
	struct mn_status st;
	for (int k = 0; k < 600; k++) {
		mn_status(&st);
		if (st.moves >= moves && (state < 0 || st.state == state)) return 1;
		if (k % 10 == 0) mn_kick();
		usleep(10000);
	}
	return 0;
}

/* B: a plain session in the child; its steps come one by one from the pipe */
static void child(int rd, const char *code)
{
	static struct mg_sess B;
	mg_init(&B, mg_http, &H, base);
	mg_hello(&B, "Петя");
	mg_join(&B, code);
	char c;
	while (read(rd, &c, 1) == 1) {
		for (int k = 0; k < 20 && mg_step(&B) != MG_S_NONE; k++) {
			for (int i = 0; i < B.r.nev; i++) mg_took(&B, B.r.ev[i].i);
			if (!B.r.more) break;
		}
		if (c == 'h') mg_write(&B, "move", "hash bb", 0, 0, 0, "0", "");
		if (c == 'm') mg_write(&B, "move", "res m", 0, 0, 0, "1", "");
		if (c == 's') mg_write(&B, "move", "shot 2 2", 0, 0, 0, "0", "");
		if (c == 'd') mg_write(&B, "draw", 0, 6, 0, 0, "0", "");
		if (c == 'x') mg_write(&B, "move", "resign", 0, 0, 0, "", "0");
		if (c == 'r') { char o[8]; snprintf(o, sizeof o, "%s", B.code); mg_new(&B, "durak", "podkidnoy,36", 36, o); }
		if (c == 'q') break;
		for (int k = 0; k < 5 && B.pend; k++) mg_step(&B);
	}
	_exit(0);
}

int main(int argc, char **argv)
{
	if (argc < 2) return 2;
	snprintf(base, sizeof base, "%s", argv[1]);
	snprintf(ctl, sizeof ctl, "%.*s/ctl", (int)(strstr(base, "/api/") - base), base);
	struct mn_result r;
	struct mn_status st;
	CHECK(mn_start(base, ""), "the task");
	CHECK(mn_call(MN_HELLO, "Андрей", 0, 0) && !mn_call(MN_LIST, 0, 0, 0), "a call; a second one waits");
	CHECK(wait_res(&r) && r.op == MN_HELLO && r.st == MG_S_POLLED && strlen(mn_token()) == 32, "hello: %d", r.st);
	CHECK(mn_call(MN_NEW, "ships", "classic,again", 0) && wait_res(&r) && r.st == MG_S_POLLED && r.r.code[0], "new");
	mn_status(&st);
	CHECK(!strcmp(st.code, r.r.code) && st.state == MG_WAIT && st.side == 0 && !strcmp(st.game, "ships"), "the status: %s %d", st.code, st.state);
	CHECK(mn_call(MN_NOTE, "ships1 x", 0, 0) && wait_res(&r) && r.st == MG_S_POLLED, "the note");
	int p[2];
	if (pipe(p)) return 2;
	pid_t kid = fork();
	if (!kid) { close(p[1]); child(p[0], st.code); }
	close(p[0]);
	mn_open(1);
	CHECK(wait_for(0, MG_PLAY), "B joined");
	mn_status(&st);
	CHECK(!strcmp(st.opp, "Петя") && strlen(st.opp_id) == 8 && !strcmp(st.note, "ships1 x"), "the opponent: %s; the note", st.opp);
	CHECK(mn_write("hash aa", "-", "") && !mn_write("hash zz", "-", ""), "a write; a second one waits");
	CHECK(wait_for(1, -1), "mine in the log");
	int side;
	CHECK(!strcmp(mn_move(0, &side), "hash aa") && side == 0, "move 0");
	if (write(p[1], "h", 1) != 1) return 2;
	CHECK(wait_for(2, -1), "B's in the log");
	CHECK(!strcmp(mn_move(1, &side), "hash bb") && side == 1, "move 1: %s", mn_move(1, &side));
	/* a lost reply: the write sent again, one move */
	control("drop=1");
	CHECK(mn_write("shot 1 1", "1", ""), "a shot");
	CHECK(wait_for(3, -1), "the shot in");
	mn_status(&st);
	usleep(300000);
	mn_kick();
	usleep(300000);
	CHECK(mn_moves() == 3 && !strcmp(mn_move(2, &side), "shot 1 1") && !st.writing, "once: %d moves", (int)mn_moves());
	/* stale: B answers and shoots; A writes before it has seen them: dropped, the log shows why */
	if (write(p[1], "m", 1) != 1 || write(p[1], "s", 1) != 1) return 2;
	usleep(600000);
	mn_status(&st);
	int d0 = st.dropped;
	CHECK(mn_write("shot 5 5", "1", ""), "a write over B's moves");
	for (int k = 0; k < 300; k++) { mn_status(&st); if (st.dropped > d0 || st.moves >= 6) break; if (k % 10 == 0) mn_kick(); usleep(10000); }
	CHECK(wait_for(5, -1) && !strcmp(mn_move(3, 0), "res m") && !strcmp(mn_move(4, 0), "shot 2 2"), "B's answer and shot");
	mn_status(&st);
	CHECK(st.dropped == d0 + 1 && (!strcmp(st.why, "stale") || !strcmp(st.why, "turn")) && st.moves == 5, "dropped: %d %s %d", st.dropped - d0, st.why, (int)st.moves);
	CHECK(!st.writing && mn_write("shot 5 5", "1", ""), "written again after the drop");
	CHECK(wait_for(6, -1) && !strcmp(mn_move(5, &side), "shot 5 5") && side == 0, "in the log");
	if (write(p[1], "q", 1) != 1) return 2;
	waitpid(kid, 0, 0);
	CHECK(mn_call(MN_LIST, 0, 0, 0) && wait_res(&r) && r.st == MG_S_POLLED && r.r.nitems == 1 && !strcmp(r.items[0].game, "ships"), "list");

	/* a deck (Durak): B's draw hidden from A until the end, then the log read again: open; the trump public */
	CHECK(mn_new("durak", "podkidnoy,36", 36, 0) && wait_res(&r) && r.st == MG_S_POLLED && r.r.code[0], "new with a deck");
	mn_status(&st);
	if (pipe(p)) return 2;
	kid = fork();
	if (!kid) { close(p[1]); child(p[0], st.code); }
	close(p[0]);
	CHECK(wait_for(0, MG_PLAY), "B joined the deck's game");
	CHECK(mn_draw(6, 0, "1", "") && !mn_draw(1, 0, "1", ""), "my 6 cards; a second draw waits");
	CHECK(wait_for(1, -1), "my draw in the log");
	const char *dm = mn_move(0, &side);
	int nd = 0;
	for (const char *q = dm ? dm + 7 : ""; *q; q++) nd += *q == '.';
	CHECK(dm && !strncmp(dm, "draw 6 ", 7) && nd == 5 && side == 0, "my cards seen by me: %s", dm ? dm : "-");
	if (write(p[1], "d", 1) != 1) return 2;
	CHECK(wait_for(2, -1) && !strcmp(mn_move(1, &side), "draw 6") && side == 1, "B's draw: its count only: %s", mn_move(1, 0));
	CHECK(mn_draw(1, 1, "1", ""), "the trump, public");
	CHECK(wait_for(3, -1) && !strncmp(mn_move(2, 0), "draw 1 ", 7), "public: %s", mn_move(2, 0));
	mn_status(&st);
	CHECK(!st.opened, "not opened in play");
	CHECK(mn_write("resign", "", "1"), "I give up");
	for (int k = 0; k < 400; k++) { mn_status(&st); if (st.opened) break; usleep(10000); }
	const char *bm = mn_move(1, 0);
	nd = 0;
	for (const char *q = bm && strlen(bm) > 7 ? bm + 7 : ""; *q; q++) nd += *q == '.';
	CHECK(st.opened && st.state == MG_END && bm && !strncmp(bm, "draw 6 ", 7) && nd == 5 && mn_moves() == 4, "the end: B's cards open: %s", bm ? bm : "-");
	CHECK(!strcmp(mn_move(0, 0), dm) && !strncmp(mn_move(2, 0), "draw 1 ", 7), "the rest as it was");
	char old[8];
	snprintf(old, sizeof old, "%s", st.code);
	CHECK(mn_new("durak", "podkidnoy,36", 36, old) && wait_res(&r) && r.st == MG_S_POLLED && r.r.code[0] && strcmp(r.r.code, old), "a rematch (prev)");
	mn_status(&st);
	CHECK(!st.opened && mn_moves() == 0 && st.state == MG_WAIT, "the new game's log empty");
	if (write(p[1], "r", 1) != 1) return 2;
	CHECK(wait_for(0, MG_PLAY), "B's rematch: into mine (the server links them)");
	/* B ends it (resigns): seen and the log read again with no kick from here */
	CHECK(mn_draw(6, 0, "0", "") && wait_for(1, -1), "my draw in the rematch");
	int a = 0, b = 0;
	CHECK(mn_roll(2, 6, "1") && !mn_roll(2, 6, "1") && wait_for(2, -1) && sscanf(mn_move(1, &side), "roll 6 %d.%d", &a, &b) == 2 && side == 0 &&
	      a >= 1 && a <= 6 && b >= 1 && b <= 6, "two dice of the server: %s", mn_move(1, 0));
	if (write(p[1], "x", 1) != 1) return 2;
	for (int k = 0; k < 400; k++) { mn_status(&st); if (st.opened) break; usleep(10000); }
	CHECK(st.state == MG_END && st.res == '0' && st.opened == 1 && mn_moves() == 3, "B gave up: over, read again by itself (%d %c %d)", st.state, st.res ? st.res : '-', st.opened);
	char old2[8];
	snprintf(old2, sizeof old2, "%s", st.code);
	if (write(p[1], "r", 1) != 1) return 2;          /* B asks for a rematch of this one: its next seen here */
	for (int k = 0; k < 800; k++) { mn_status(&st); if (st.next[0]) break; usleep(10000); }
	CHECK(st.next[0] && strcmp(st.next, old2), "B's rematch seen in the ended game (polled while open): %s", st.next);
	if (write(p[1], "q", 1) != 1) return 2;
	waitpid(kid, 0, 0);
	/* О21.10: a call given up by the window; a call that failed: the task's game stays as it is */
	char now[8];
	mn_status(&st);
	snprintf(now, sizeof now, "%s", st.code);
	int32_t mv = mn_moves();
	control("hold=new");
	CHECK(mn_new("chess", "white", 0, 0) && held() && waits("chess") == 1, "a game made, its reply held");
	CHECK(mn_abort() && mn_busy(), "given up");
	control("hold=");
	CHECK(idle() && !mn_result(&r), "ended with no result");
	mn_status(&st);
	CHECK(waits("chess") == 0, "the game made for nobody is gone");
	CHECK(!strcmp(st.code, now) && mn_moves() == mv && st.state == MG_END, "the task's game as it was: %s", st.code);
	CHECK(mn_new("chess", "white", 0, 0) && mn_abort() && idle() && !mn_result(&r) && waits("chess") == 0, "given up at once");
	control("deny=new.many");
	CHECK(mn_new("chess", "white", 0, 0) && wait_res(&r) && r.st == MG_S_ERR && !strcmp(r.r.why, "many"), "refused: %s", r.r.why);
	control("deny=");
	control("lose=join");
	CHECK(mn_call(MN_JOIN, "222-222", 0, 0) && wait_res(&r) && r.st == MG_S_NET, "no answer");
	control("lose=");
	mn_status(&st);
	CHECK(!strcmp(st.code, now) && mn_moves() == mv, "the task's game still: %s", st.code);
	CHECK(mn_call(MN_JOIN, now, 0, 0) && wait_res(&r) && r.st == MG_S_POLLED && !strcmp(r.r.code, now), "a call after the given up ones");
	CHECK(!mn_abort(), "its end is not given up");
	mn_status(&st);
	CHECK(!strcmp(st.code, now), "stays: %s", st.code);
	CHECK(mn_new("chess", "white", 0, 0) && wait_res(&r) && r.st == MG_S_POLLED && waits("chess") == 1, "a game of chess");
	char ch[8];
	snprintf(ch, sizeof ch, "%s", r.r.code);
	CHECK(mn_call(MN_JOIN, now, 0, 0) && wait_res(&r) && r.st == MG_S_POLLED, "back");
	CHECK(mn_call(MN_DROP, ch, 0, 0) && wait_res(&r) && r.st == MG_S_POLLED && waits("chess") == 0, "another game dropped");
	mn_status(&st);
	CHECK(!strcmp(st.code, now), "this one stays: %s", st.code);
	mn_leave();
	usleep(200000);
	mn_status(&st);
	CHECK(!st.code[0] && mn_moves() == 0, "left");
	mn_stop();
	printf("o21games nettest: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
