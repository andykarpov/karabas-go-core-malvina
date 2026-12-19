/* О21 o21games: the MG1 client (apps/games/mg1.c, mgsess.c, mghttp.c) on the PC against fakesrv.py: two players,
 * a game by code, a lost reply (the write sent again is not a second move), turns, a stale write, a private draw,
 * the list; the parser against garbage.   mgtest http://127.0.0.1:PORT/api/malvina/game/ */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mg1.h"
#include "mgsess.h"
#include "mghttp.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static struct mg_http_ctx H = { 5000, 0 };
static char base[256], ctl[256];
static struct mg_sess A, B, C, D, X;
static struct mg_item it[8];

static void control(const char *q)
{
	char url[300], body[64];
	snprintf(url, sizeof url, "%s?%s", ctl, q);
	if (mg_http(&H, url, body, sizeof body - 1) < 0) { printf("FAIL: no fake server\n"); exit(1); }
}

static void take(struct mg_sess *s)    /* every event of the last reply taken, as a game would */
{
	for (int i = 0; i < s->r.nev; i++) mg_took(s, s->r.ev[i].i);
}

static void parser(void)
{
	static struct mg_reply r;
	const char *g = "<html><body>502 Bad Gateway</body></html>\n";
	CHECK(mg_parse(g, (int)strlen(g), &r) == MG_BAD, "garbage: %d", r.status);
	const char *mc = "MC1 ok\nsay hi\n";
	CHECK(mg_parse(mc, (int)strlen(mc), &r) == MG_BAD, "another protocol: %d", r.status);
	const char *l = "MG1 limit\ntime 5\n";
	CHECK(mg_parse(l, (int)strlen(l), &r) == MG_LIMIT && r.time == 5, "limit");
	const char *e = "MG1 err stale\ntime 7\ncode k7q-42m\nn 3\nev 3 x 9 bad\n";
	CHECK(mg_parse(e, (int)strlen(e), &r) == MG_BAD, "a bad number: not MG1");
	const char *e2 = "MG1 err stale\ntime 7\ncode k7q-42m\nn 3\nev 2 1 9 shot\x1b[2J 3 4\x07\nzzz unknown\nopp 0123abcd Ма\xd1ша\n";
	CHECK(mg_parse(e2, (int)strlen(e2), &r) == MG_ERR && !strcmp(r.why, "stale"), "err stale: %d %s", r.status, r.why);
	CHECK(!strcmp(r.code, "K7Q-42M") && r.n == 3 && r.nev == 1 && r.ev[0].i == 2 && r.ev[0].side == 1, "fields");
	CHECK(!strcmp(r.ev[0].x, "shot[2J 3 4"), "control bytes kept: %s", r.ev[0].x);
	CHECK(!strcmp(r.opp_id, "0123abcd") && !strcmp(r.opp, "Маша"), "a broken UTF-8 byte kept: %s", r.opp);
	static char big[40000];
	int n = sprintf(big, "MG1 ok\ntime 1\n");
	for (int i = 0; i < 100; i++) n += sprintf(big + n, "ev %d 0 1 %0300d\n", i, 7);
	CHECK(mg_parse(big, n, &r) == MG_OK && r.nev == MG_MAXEV && (int)strlen(r.ev[0].x) == MG_EVX, "100 long events: %d", r.nev);
	char c[8];
	CHECK(mg_code(c, "k7q-42m") && !strcmp(c, "K7Q-42M") && !mg_code(c, "K7Q-42O") && !mg_code(c, "K7Q-42") && !mg_code(c, "K7Q-42MM"), "codes");
	char nk[MG_NICK + 1];
	mg_nick(nk, "  \x1b[31mАндрей Карпов Длинный  ");
	CHECK(!strcmp(nk, "[31mАндрей Карпо"), "nick (16 characters): %s", nk);
	mg_nick(nk, "");
	CHECK(!strcmp(nk, "player"), "empty nick");
	char url[MG_URL];
	CHECK(mg_url(url, sizeof url, "http://h/g/", "move", "t", "ab", "m", "shot 3 4&x=1", "n", "Ян", (char *)0) &&
	      !strcmp(url, "http://h/g/move?v=1&t=ab&m=shot%203%204%26x%3D1&n=%D0%AF%D0%BD"), "url: %s", url);
	CHECK(!mg_url(url, 40, "http://h/g/", "move", "m", "0123456789012345678901234567890123456789", (char *)0), "a long URL: refused");
}

int main(int argc, char **argv)
{
	if (argc < 2) return 2;
	snprintf(base, sizeof base, "%s", argv[1]);
	snprintf(ctl, sizeof ctl, "%.*s/ctl", (int)(strstr(base, "/api/") - base), base);
	parser();

	mg_init(&A, mg_http, &H, base);
	mg_init(&B, mg_http, &H, base);
	CHECK(mg_hello(&A, "Андрей") == MG_S_POLLED && strlen(A.token) == 32, "hello A");
	CHECK(mg_hello(&B, "Петя") == MG_S_POLLED && strlen(B.token) == 32 && strcmp(A.token, B.token), "hello B");
	char tok[33];
	strcpy(tok, A.token);
	CHECK(mg_hello(&A, "Андрей К") == MG_S_POLLED && !strcmp(A.token, tok) && !strcmp(A.r.nick, "Андрей К"), "a known token kept");
	CHECK(mg_wait_ms(&A) == -1, "no game: no polls");

	CHECK(mg_new(&A, "ships", "again", 0, 0) == MG_S_POLLED && A.code[0] && A.side == 0 && A.r.state == MG_WAIT, "new");
	CHECK(mg_wait_ms(&A) == 5000, "waiting for an opponent: 5 s (%d)", mg_wait_ms(&A));
	char typed[16];
	snprintf(typed, sizeof typed, "%.3s%.3s", A.code, A.code + 4);  /* typed without '-' */
	CHECK(mg_peek(&B, typed) == MG_S_POLLED && !strcmp(B.r.by, "Андрей К") && !strcmp(B.r.game, "ships") && !B.code[0], "peek");
	CHECK(mg_join(&B, typed) == MG_S_POLLED && !strcmp(B.code, A.code) && B.side == 1 && !strcmp(B.r.opp, "Андрей К"), "join");
	CHECK(mg_step(&A) == MG_S_POLLED && A.r.state == MG_PLAY && !strcmp(A.r.opp, "Петя") && A.r.opp_id[0], "A sees B");

	/* both place: either may move */
	CHECK(mg_write(&A, "move", "hash aa", 0, 0, 0, "-", ""), "write A");
	CHECK(!mg_write(&A, "move", "hash bb", 0, 0, 0, "", ""), "a second write while one waits: refused");
	CHECK(mg_wait_ms(&A) == 0, "a write: at once");
	CHECK(mg_step(&A) == MG_S_SENT && A.r.n == 1 && A.r.nev == 1 && !strcmp(A.r.ev[0].x, "hash aa"), "A sent");
	take(&A);

	/* B's reply is lost: sent again, one event */
	CHECK(mg_step(&B) == MG_S_POLLED && B.r.nev == 1, "B polls");
	take(&B);
	CHECK(mg_write(&B, "move", "hash bb", 0, 0, 0, "0", ""), "write B");
	control("drop=1");
	CHECK(mg_step(&B) == MG_S_NET && B.pend, "the reply lost: kept");
	CHECK(mg_wait_ms(&B) == 1000, "backoff 1 s: %d", mg_wait_ms(&B));
	CHECK(mg_step(&B) == MG_S_SENT && !B.pend && B.r.n == 2 && B.r.turn == 0, "sent again: one event (n %d)", (int)B.r.n);
	take(&B);

	/* turns */
	CHECK(mg_write(&B, "move", "shot 1 1", 0, 0, 0, "0", ""), "write B out of turn");
	CHECK(mg_step(&B) == MG_S_REFUSED && !strcmp(B.r.why, "turn"), "out of turn: %s", B.r.why);
	CHECK(mg_step(&A) == MG_S_POLLED && A.r.nev == 1 && A.r.ev[0].i == 1 && A.r.turn == 0, "A gets B's");
	CHECK(mg_wait_ms(&A) == 15000, "A to move: 15 s");
	CHECK(!mg_write(&A, "move", "shot 3 4", 0, 0, 0, "1", ""), "events not taken: no write");
	take(&A);
	CHECK(mg_write(&A, "move", "shot 3 4", 0, 0, 0, "1", ""), "write A");
	CHECK(mg_step(&A) == MG_S_SENT && A.r.turn == 1, "A shot");
	take(&A);
	A.open = 1;
	CHECK(mg_wait_ms(&A) == 2500, "the opponent to move, the window open: 2.5 s");
	A.open = 0;
	CHECK(mg_wait_ms(&A) == 30000, "closed: 30 s");
	/* other replies leave the game's state: a list, a peek, a limited poll */
	CHECK(mg_list(&A, it, 8) == MG_S_POLLED && mg_peek(&A, "ZZZ-ZZZ") == MG_S_ERR, "a list, a peek");
	CHECK(mg_wait_ms(&A) == 30000 && A.n == 3 && A.state == MG_PLAY && A.turn == 1, "the game's state kept: %d %d", mg_wait_ms(&A), (int)A.n);
	control("limit=1");
	CHECK(mg_step(&A) == MG_S_LIMIT && A.n == 3 && A.state == MG_PLAY, "a limited poll: the state kept");
	CHECK(mg_wait_ms(&A) == 2000, "a limited poll: later (%d)", mg_wait_ms(&A));
	CHECK(mg_step(&A) == MG_S_POLLED && mg_wait_ms(&A) == 30000, "then as before");

	/* a stale write: B's known is 2, the log 3 */
	CHECK(mg_write(&B, "move", "miss", 0, 0, 0, "0", ""), "write B (stale)");
	CHECK(mg_step(&B) == MG_S_STALE && B.r.nev == 1 && !strcmp(B.r.ev[0].x, "shot 3 4") && !B.pend, "stale: the events");
	take(&B);
	CHECK(mg_write(&B, "move", "miss", 0, 0, 0, "0", ""), "B again");
	control("limit=1");
	CHECK(mg_step(&B) == MG_S_LIMIT && B.pend, "over the limit: kept");
	CHECK(mg_wait_ms(&B) == 1000, "over the limit: not at once (%d)", mg_wait_ms(&B));
	CHECK(mg_step(&B) == MG_S_SENT && B.r.n == 4 && B.r.nev == 1 && B.r.ev[0].i == 3, "B again, after the limit: at its number (n %d)", (int)B.r.n);
	take(&B);

	/* giving up is allowed out of turn */
	CHECK(mg_write(&B, "move", "resign", 0, 0, 0, "", "0") && mg_step(&B) == MG_S_SENT && B.r.state == MG_END && B.r.res == '0', "resign");
	take(&B);
	CHECK(mg_wait_ms(&B) == -1, "the end: no polls");

	/* a card game: private draws */
	mg_init(&C, mg_http, &H, base);
	mg_init(&D, mg_http, &H, base);
	memcpy(C.token, A.token, 33);
	memcpy(D.token, B.token, 33);
	CHECK(mg_new(&C, "durak", "36", 36, 0) == MG_S_POLLED && C.r.deck == 36 && C.r.deck_n == 36, "a deck");
	CHECK(mg_join(&D, C.code) == MG_S_POLLED, "D joins");
	CHECK(mg_write(&C, "draw", 0, 6, 0, 0, "1", "") && mg_step(&C) == MG_S_SENT, "C draws 6");
	int dots = 0;
	for (const char *p = C.r.ev[0].x; *p; p++) dots += *p == '.';
	CHECK(!strncmp(C.r.ev[0].x, "draw 6 ", 7) && dots == 5 && C.r.deck == 30, "C sees its cards: %s", C.r.ev[0].x);
	take(&C);
	CHECK(mg_step(&D) == MG_S_POLLED && D.r.nev == 1 && !strcmp(D.r.ev[0].x, "draw 6"), "D sees a count: %s", D.r.ev[0].x);
	take(&D);
	CHECK(mg_write(&D, "draw", 0, 1, 0, 1, "0", "") && mg_step(&D) == MG_S_SENT && D.r.ev[0].x[7], "the trump, open");
	take(&D);
	CHECK(mg_step(&C) == MG_S_POLLED && C.r.nev == 1 && !strcmp(C.r.ev[0].x, D.r.ev[0].x), "C sees the trump");
	take(&C);
	CHECK(mg_write(&C, "roll", 0, 2, 6, 0, "", "") && mg_step(&C) == MG_S_SENT && !strncmp(C.r.ev[0].x, "roll 6 ", 7) && strlen(C.r.ev[0].x) == 10, "dice");
	take(&C);
	CHECK(mg_note(&C, "layout 1.2.3 salt 9") == MG_S_POLLED && !strcmp(C.r.note, "layout 1.2.3 salt 9"), "a note");
	CHECK(mg_step(&D) == MG_S_POLLED && !D.r.note[0], "not the other's note");

	/* the list */
	CHECK(mg_list(&A, it, 8) == MG_S_POLLED && A.r.nitems == 2, "list: %d", A.r.nitems);
	int du = !strcmp(it[0].game, "durak") ? 0 : 1, sh = 1 - du;     /* the same second: either first */
	CHECK(!strcmp(it[du].game, "durak") && it[du].state == MG_PLAY && !strcmp(it[sh].game, "ships") && it[sh].state == MG_END &&
	      it[sh].res == '0' && !strcmp(it[sh].opp, "Петя") && it[sh].side == 0 && strlen(it[sh].opp_id) == 8, "list items");
	CHECK(mg_bye(&A) == MG_S_POLLED && !A.code[0], "bye");
	CHECK(mg_list(&A, it, 8) == MG_S_POLLED && A.r.nitems == 1, "list after bye: %d", A.r.nitems);

	/* 7 days without a move: the side to move loses (the server's clock moved) */
	CHECK(mg_write(&C, "move", "attack 6", 0, 0, 0, "1", "") && mg_step(&C) == MG_S_SENT && C.turn == 1, "C attacks");
	take(&C);
	char clk[40];
	snprintf(clk, sizeof clk, "clock=%ld", (long)C.r.time + 7 * 86400);
	control(clk);
	CHECK(mg_step(&C) == MG_S_POLLED && C.state == MG_END && C.res == '0' && C.r.nev == 1 && C.r.ev[0].side == 1 &&
	      !strcmp(C.r.ev[0].x, "timeout"), "D silent 7 days: lost (%d %c)", C.state, C.res);
	CHECK(mg_wait_ms(&C) == -1, "the end: no polls");
	control("clock=0");

	/* errors */
	CHECK(mg_join(&D, "ZZZ-ZZZ") == MG_S_ERR && !strcmp(D.r.why, "nogame") && !strcmp(D.code, C.code), "no game: the old one kept");
	mg_init(&X, mg_http, &H, "http://127.0.0.1:1/api/malvina/game/");
	memcpy(X.token, A.token, 33);
	CHECK(mg_list(&X, it, 8) == MG_S_NET, "no server");
	printf("o21games mgtest: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
