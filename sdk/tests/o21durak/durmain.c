/* О21.3 o21durak: Durak.mvx («Дурак», sketch docs/sketches/o21-games.png G, H) in Russian on the fonts' disk with
 * the net task and the emulator's ESP8266 (simnet), against tests/o21games/fakesrv.py on the PC and durbot (the other
 * player of the net game, durcore.c and mgnet.c: it joins when this test says "go"). DURAK_SEED 7: the local deals the
 * same; DURAK_FAST: no pause before the computer's move; DURAK_DUMP: the state after every change (its "can=": the
 * cards that may go now, "btn=": the button's owed move): the test plays by it, the cards clicked where they lie.
 *   1) the computer (normal): the first frame (d1); played: the first defence with a card to cover (d2); then every
 *      attack taken till the hand has 14 cards (d3: the big hand), then played to the end (d4);
 *   2) F2: «Новая игра» (d5);
 *   3) «По сети — пригласить»: the bot joins; played (d6: my first turn); to the end: the log read again, the bot's
 *      cards checked: honest (d7);
 *   4) the bot's rematch: «Принять реванш» (d8); it lies (a card it never drew) and gives up: «Нечестная партия», not
 *      counted (d9); its next rematch: it plays the open trump: the game broken (d10);
 *   5) F10 «Рекорды…» (d11), «Сбросить…» (d13: asked), reset; 6) переводной against the computer: a defence that may pass on (d12: «перевести»), a card
 *      that may also cover dragged there passes it on; 7) the strong computer to the end: its longest move; Ctrl+W: games.cfg (the token as <token>).
 * Frames: durcheck.py against ref/ (cropped by DURSHOT x y w h). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "net.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_net_start(void);
mv_err_t __mv_net_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
int __mv_wm_titled(const char *t);
int __mv_wm_menu_open(void);
int __mv_wm_title_rect(const char *t, int32_t r[4]);
static int bad;
static mv_tid_t app;
static void say(const char *f, ...)
{
	char b[400];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-72s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static void point(int x, int y, int buttons)
{
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
#define CW 678
#define CH 508
static int wx, wy, ww, wh;
static int win_once(const char *t, int w, int h)
{
	int32_t r[4];
	if (!__mv_wm_title_rect(t, r) || r[2] != w + 2 || r[3] != h + 26) return 0;
	wx = r[0]; wy = r[1]; ww = r[2]; wh = r[3];
	return 1;
}
static int win_of(const char *t, int w, int h)
{
	for (int k = 0; k < 600; k++) {
		if (win_once(t, w, h)) {
			int x = wx, y = wy;
			quiet(100);
			if (win_once(t, w, h) && wx == x && wy == y) return 1;
		}
		quiet(10);
	}
	return 0;
}
static void settled(void)
{
	uint64_t us = ~0ull;
	int still = 0;
	for (int k = 0; k < 100 && still < 3; k++) {
		quiet(100);
		struct mv_task_info ti = { .size = sizeof ti };
		if (mv_task_info(app, &ti)) return;
		still = ti.cpu_us == us ? still + 1 : 0;
		us = ti.cpu_us;
	}
}
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(150); settled(); }
static void shot(const char *name, int x, int y, int w, int h)
{
	settled();
	say("DURSHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static int MX, MY;
static void at(int x, int y, int b) { point(MX + x, MY + y, b); }
static void click(int x, int y) { at(x, y, 1); at(x, y, 0); quiet(60); settled(); }
static void main_win(void)              /* the title names the net opponent: the bot's */
{
	for (int k = 0; k < 300; k++) {
		if (win_once("Дурак", CW, CH) || win_once("Дурак — Петя", CW, CH) || win_once("Дурак — Маша", CW, CH)) break;
		quiet(20);
	}
	MX = wx + 1; MY = wy + 25;
}

static char dmp[1600];
static void dump_get(void)
{
	for (int k = 0; k < 40; k++) {
		int32_t fd = mv_open("/disk/durak.dump", MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, dmp + 1, sizeof dmp - 2);
		if (fd >= 0) mv_close(fd);
		dmp[0] = ' ';
		dmp[n > 0 ? n + 1 : 1] = 0;
		if (strstr(dmp, "score=")) return;
		quiet(25);
	}
}
static long num2(const char *key, int second)
{
	char k[24];
	snprintf(k, sizeof k, "%s=", key);
	dump_get();
	const char *p = dmp;
	while ((p = strstr(p, k)) && p[-1] != ' ' && p[-1] != '\n') p++;
	long a = -999, b = -999;
	if (p) sscanf(p + strlen(k), "%ld,%ld", &a, &b);
	return second ? b : a;
}
static long num(const char *key) { return num2(key, 0); }
static int list(const char *key, int *out, int max)   /* "hand=3.17.30": the cards */
{
	dump_get();
	char k[16];
	snprintf(k, sizeof k, "\n%s=", key);
	const char *p = strstr(dmp, k);
	int n = 0;
	if (!p) return 0;
	p += strlen(k);
	while (n < max && *p >= '0' && *p <= '9') {
		out[n++] = atoi(p);
		while (*p >= '0' && *p <= '9') p++;
		if (*p == '.') p++;
	}
	return n;
}

/* the hand's places, as durak.c draws them */
#define HANDY 356
#define HANDW (CW - 2 * 130)
#define HANDW2 (CW - 14 - 130)
static int hand_step(int n) { int st = 44; if (n > 1 && (n - 1) * st > HANDW2 - 72) st = (HANDW2 - 72) / (n - 1); return st; }
static int hand_x(int i, int n)
{
	int st = hand_step(n), wd = (n - 1) * st + 72;
	return (wd <= HANDW ? CW / 2 - wd / 2 : 14) + i * st;
}
static void wait_mine(int net)          /* till it is my turn with something to do, or the end */
{
	for (int k = 0; k < (net ? 1200 : 200); k++) {
		if (num("phase") != 1 || (num("btn") >= 0 && !num("inflight"))) return;
		quiet(50);
	}
	dump_get();
	struct mv_task_info a = { .size = sizeof a }, b = { .size = sizeof b };
	int ea = mv_task_info(app, &a);
	quiet(1000);
	int eb = mv_task_info(app, &b);
	say("STUCK: alive %d, info %d %d, cpu %lu -> %lu us\n%s\n", __mv_alive(app), ea, eb, (unsigned long)a.cpu_us, (unsigned long)b.cpu_us, dmp);
	shot("stuck", wx, wy, ww, wh);
}
static void menu_pick(int down)          /* F10, ↓ down times, Enter */
{
	keys("67 67u");
	for (int k = 0; k < down; k++) keys("81 81u");      /* (a line of EMU KEYS holds 8 keys at most) */
	keys("40 40u");
}
static int moves_made;
static int step(int take_all, int net)  /* one move of mine by the dump: 0 the game is over */
{
	wait_mine(net);
	if (num("phase") != 1) return 0;
	int h[64], c[64], nh = list("hand", h, 64), nc = list("can", c, 64), o = (int)num("btn");
	long ap = num("applied"), n0 = num2("n", 0), n1 = num2("n", 1), nt = num("nt");
	if (o < 0) return 1;
	if (net) say("STEP btn=%d can=%d hand=%d n=%ld,%ld nt=%ld applied=%ld\n", o, nc, nh, n0, n1, nt, ap);
	if (nc && !(take_all && o == 5) && o != 7) {      /* a card (5 DU_O_DEFEND, 7 DU_O_ADD: none added) */
		int i = 0;
		while (i < nh && h[i] != c[0]) i++;
		int st = hand_step(nh), wdt = st < 72 ? st : 72;
		click(hand_x(i, nh) + wdt / 2, HANDY + 60);
	} else click(CW - 120 + 52, CH - 24 - 46 + 12);  /* the button: Беру / Бито / Бери */
	moves_made++;
	for (int k = 0; k < (net ? 600 : 100); k++) {    /* the move taken */
		if (num("applied") != ap || num2("n", 0) != n0 || num2("n", 1) != n1 || num("nt") != nt || num("phase") != 1) break;
		quiet(50);
	}
	return 1;
}
static void carry(int card)             /* a card carried about the table and put back: drawn anew when taken and when put, no more */
{
	int h[64], nh = list("hand", h, 64), i = 0;
	while (i < nh && h[i] != card) i++;
	int st = hand_step(nh), x = hand_x(i, nh) + (st < 72 ? st : 72) / 2, y = HANDY + 60;
	settled();
	long d = num("draws"), n0 = num2("n", 0), nt = num("nt");
	at(x, y, 1);
	for (int k = 0; k < 12; k++) at(CW - 60 - k * 40, 100 + k * 30, 1);       /* (over the button too) */
	at(330, 260, 1);
	settled();
	say("EMU SHOTS 1 carry\n");
	quiet(400);
	at(x, y, 1);
	at(x, y, 0);
	settled();
	check("a card carried and put back: two redraws", num("draws") - d, 2);
	check("  not played", num2("n", 0) == n0 && num("nt") == nt, 1);
	say("cost: a step of the carried card, at most %ld ms\n", num("drag_ms"));
}
static void play_net(void)
{
	for (int k = 0; k < 600; k++) {
		wait_mine(1);
		if (num("phase") != 1) break;
		if (!step(0, 1)) break;
	}
}
static void rematch(void)               /* the end's first button; then its game dealt */
{
	char was[16];
	dump_get();
	const char *p = strstr(dmp, "code=");
	snprintf(was, sizeof was, "%.12s", p ? p : "");
	click(CW / 2 - 160 + 20 + 65, 180 + 40 + 130 - 42 + 12);
	main_win();
	for (int k = 0; k < 1200; k++) {
		dump_get();
		p = strstr(dmp, "code=");
		if (p && strncmp(p, was, 12) && num("state") == 2) break;
		quiet(50);
	}
}
static void code_get(char c[8])
{
	dump_get();
	const char *p = strstr(dmp, " code=");
	snprintf(c, 8, "%.7s", p ? p + 6 : "");
}
static void open_row(const char *const *all, int n, const char *c)   /* «Мои партии» open: the row of c (one time: by the code), «Открыть» */
{
	int row = 0;
	for (int i = 0; i < n; i++) row += strcmp(all[i], c) < 0;
	point(wx + 1 + 200, wy + 25 + 44 + 22 + 10 + 20 * row, 1); point(wx + 1 + 200, wy + 25 + 44 + 22 + 10 + 20 * row, 0);
	point(wx + 1 + 680 - 116 + 50, wy + 25 + 400 - 46 + 12, 1); point(wx + 1 + 680 - 116 + 50, wy + 25 + 400 - 46 + 12, 0);
	for (int k = 0; k < 200 && __mv_wm_titled("Мои партии"); k++) quiet(50);
}
static int e_up(void) { struct mv_net_status s = { .size = sizeof s }; mv_net_status(&s); return (s.modules & 1) && (s.joined & 1); }
static uint32_t srv_ip, srv_port;
static char ctl_body[400];
static const char *ctl(const char *q)    /* fakesrv's control port: the reply's body */
{
	static char r[1200];
	int got = 0;
	ctl_body[0] = 0;
	int32_t s = mv_net_socket(MV_NET_TCP);
	if (s < 0) return ctl_body;
	if (!mv_net_connect(s, srv_ip, srv_port)) {
		char b[200];
		int n = snprintf(b, sizeof b, "GET /ctl?%s HTTP/1.0\r\nHost: 127.0.0.1\r\n\r\n", q);
		mv_write(s, b, (uint32_t)n);
		int32_t k;
		while (got < (int)sizeof r - 1 && (k = mv_read(s, r + got, (uint32_t)(sizeof r - 1 - (size_t)got))) > 0) got += k;
	}
	mv_close(s);
	r[got] = 0;
	const char *p = strstr(r, "\r\n\r\n");
	if (p) snprintf(ctl_body, sizeof ctl_body, "%s", p + 4);
	return ctl_body;
}
static char cfgtext[1200];
static void cfg_lines(void)
{
	int32_t fd = mv_open("/disk/System/Settings/games.cfg", MV_O_RDONLY, 0), n = 0;
	check("  games.cfg written", fd >= 0, 1);
	if (fd >= 0) { n = mv_read(fd, cfgtext, sizeof cfgtext - 1); mv_close(fd); }
	cfgtext[n > 0 ? n : 0] = 0;
	static char t[1200];
	memcpy(t, cfgtext, sizeof t);
	for (char *p = t, *e; *p; p = e + 1) {
		if (!(e = strchr(p, '\n'))) break;
		*e = 0;
		if (!strncmp(p, "net.token = ", 12)) say("CFG net.token = %s\n", strlen(p) == 44 ? "<token>" : "WRONG");
		else if (!strncmp(p, "durak.done = ", 13)) say("CFG durak.done = %s\n", strlen(p) == 28 ? "<code> <code>" : "WRONG");
		else if (!strncmp(p, "durak.vs.", 9) && strstr(p, " = ")) say("CFG durak.vs.<id>%s\n", strstr(p, " = "));   /* the bot's id */
		else say("CFG %s\n", p);
	}
}

#include "../o21games/netwait.h"

int32_t k_init_task(void *arg)
{
	(void)arg;
	char b[200];
	check("the fs task starts", __mv_fs_start(), 0);
	unsigned long port = 0;
	int32_t fd = mv_open("/disk/ports.txt", MV_O_RDONLY, 0);
	if (fd >= 0) { int32_t n = mv_read(fd, b, sizeof b - 1); mv_close(fd); b[n > 0 ? n : 0] = 0; sscanf(b, "%lu", &port); }
	check("ports.txt", port != 0, 1);
	check("the net task starts", __mv_net_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	int up = 0;
	for (int k = 0; k < 1000 && !(up = e_up()); k++) quiet(20);
	check("ESP8266 joined (simnet)", up, 1);
	check("127.0.0.1", mv_net_resolve("127.0.0.1", &srv_ip), 0);
	srv_port = (uint32_t)port;
	ctl("clock=1797012084");
	mv_clock_set(1797012084);
	snprintf(b, sizeof b, "http://127.0.0.1:%lu/api/malvina/game/", port);
	mv_setenv("DURAK_SERVER", b);
	mv_setenv("SHIPS_SERVER", b);
	mv_setenv("SHIPS_FAST", "1");
	mv_setenv("DURAK_DUMP", "/disk/durak.dump");
	mv_setenv("DURAK_SEED", "7");
	mv_setenv("DURAK_FAST", "1");
	mv_setenv("DURAK_NOW", "1797012084");
	const char *pre = "# own\nmines.level = 1\nnet.nick = Андрей\n";
	fd = mv_open("/disk/System/Settings/games.cfg", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, pre, (uint32_t)strlen(pre)); mv_close(fd); }

	const char *av[] = { "Durak.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Games/Durak.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	uint64_t t0 = mv_time_us();
	app = mv_exec(&x);
	int came = win_of("Дурак", CW, CH);
	say("cost: Durak.mvx started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("Durak.mvx starts: «Дурак», 678 x 508", came, 1);
	if (!came) goto end;
	MX = wx + 1; MY = wy + 25;
	settled();
	check("  playing against the computer, normal, podkidnoy 36", num("phase") * 1000 + num("opp") * 100 + num("level") * 10 + num("rules"), 1010);
	check("  dealt: 6 and 6, 23 in the stock", num2("n", 0) * 10000 + num2("n", 1) * 100 + num("stock"), 60623);
	point(wx + ww / 2, wy + wh + 20, 0);
	shot("d1", wx, wy, ww, wh);

	/* 1) the computer: the first defence, the big hand, the end */
	int shot2 = 0, shot3 = 0, k = 0;
	for (; k < 400; k++) {
		wait_mine(0);
		if (num("phase") != 1) break;
		int c[64];
		if (!shot2 && num("btn") == 5 && list("can", c, 64) > 0) { carry(c[0]); point(wx + ww / 2, wy + wh + 20, 0); shot("d2", wx, wy, ww, wh); shot2 = 1; }
		int h[64], nh = list("hand", h, 64);
		if (shot2 && !shot3 && nh >= 14 && num("btn") >= 0) { point(wx + ww / 2, wy + wh + 20, 0); shot("d3", wx, wy, ww, wh); shot3 = 1; }
		if (!step(shot2 && !shot3, 0)) break;
	}
	check("the first defence and the big hand seen", shot2 * 10 + shot3, 11);
	check("the game against the computer ended", num("phase"), 2);
	{
		long s[6] = { 0 };
		dump_get();
		const char *p = strstr(dmp, "score=");
		if (p) sscanf(p + 6, "%ld,%ld,%ld,%ld,%ld,%ld", &s[0], &s[1], &s[2], &s[3], &s[4], &s[5]);
		check("  counted once, in the normal level's score", num("counted") * 100 + s[2] * 10 + s[3], 100 + (num("winner") == 0 ? 10 : 1));
	}
	say("cost: the computer's longest move %ld ms\n", num("ai_ms"));
	point(wx + ww / 2, wy + wh + 20, 0);
	shot("d4", wx, wy, ww, wh);

	if (bad) goto end;                                  /* (a mutant: no waiting on what cannot come) */
	/* 2) F2: «Новая игра» */
	keys("59 59u");
	check("F2: «Новая игра», 400 x 304", win_of("Новая игра", 400, 304), 1);
	shot("d5", wx, wy, ww, wh);

	if (bad) goto end;                                  /* (a mutant: no waiting on what cannot come) */
	/* 3) over the net: invite; the bot joins; played to the end */
	point(wx + 1 + 30, wy + 25 + 40 + 32 + 9, 1); point(wx + 1 + 30, wy + 25 + 40 + 32 + 9, 0);
	point(wx + 1 + 400 - 110 + 48, wy + 25 + 304 - 40 + 12, 1); point(wx + 1 + 400 - 110 + 48, wy + 25 + 304 - 40 + 12, 0);
	check("«Пригласить по сети»: its code, 420 x 254", win_of("Пригласить по сети", 420, 254), 1);
	ctl("go=1");
	int gone = 0;
	for (int k2 = 0; k2 < 600 && !(gone = !__mv_wm_titled("Пригласить по сети")); k2++) quiet(50);
	check("  the bot joined: the dialog closed", gone, 1);
	main_win();
	for (int k2 = 0; k2 < 1200 && !(num("state") == 2 && num("btn") >= 0); k2++) { if (num("phase") != 1) break; quiet(50); }
	check("  dealt over the net: playing, 6 cards each", num("phase") * 100 + num("opp") * 10 + num2("n", 0), 116);
	int shot6 = 0;
	for (k = 0; k < 600; k++) {
		wait_mine(1);
		if (num("phase") != 1) break;
		if (!shot6 && num("btn") >= 0) { point(wx + ww / 2, wy + wh + 20, 0); shot("d6", wx, wy, ww, wh); shot6 = 1; }
		if (!step(0, 1)) break;
	}
	for (int k2 = 0; k2 < 600 && num2("check", 1 - (int)num("me")) == 0; k2++) quiet(50);
	check("the net game over, the log read again: the bot's cards checked, honest",
	      num("phase") * 100 + num2("check", 1 - (int)num("me")) * 10 + num("mismatch") + num("err"), 210);
	check("  counted once", num("counted"), 1);
	for (int k2 = 0; k2 < 600 && num("inflight"); k2++) quiet(50);
	point(wx + ww / 2, wy + wh + 20, 0);
	shot("d7", wx, wy, ww, wh);

	if (bad) goto end;                                  /* (a mutant: no waiting on what cannot come) */
	/* 4) the bot's rematch (K): accepted; it lies and gives up (L); its next rematch: it breaks the game (N) */
	static char cd[4][8];                                /* the net games' codes */
	code_get(cd[0]);
	ctl("go=2");                                         /* the bot's rematch now (not before d7) */
	long vw = num2("vs", 0), vl = num2("vs", 1);
	check("  the score with the bot: one game", vw + vl, 1);
	for (int k2 = 0; k2 < 600 && num("next") != 1; k2++) quiet(50);
	check("the bot offers a rematch: seen", num("next"), 1);
	point(wx + ww / 2, wy + wh + 20, 0);
	shot("d8", wx, wy, ww, wh);
	rematch();
	check("  «Принять реванш»: in its game, playing", num("phase") * 10 + num("state"), 12);
	code_get(cd[1]);
	play_net();
	for (int k2 = 0; k2 < 600 && num2("check", 1 - (int)num("me")) == 0; k2++) quiet(50);
	check("the liar's game over: given up, its cards checked: a lie", num("phase") * 100 + num("how") * 10 + num2("check", 1 - (int)num("me")), 212);
	check("  not counted: the score with the bot as before", num2("vs", 0) * 100 + num2("vs", 1), vw * 100 + vl);
	point(wx + ww / 2, wy + wh + 20, 0);
	shot("d9", wx, wy, ww, wh);
	ctl("go=3");
	for (int k2 = 0; k2 < 600 && num("next") != 1; k2++) quiet(50);
	check("the bot offers a rematch again", num("next"), 1);
	rematch();
	for (int k2 = 0; k2 < 1200 && !num("bad"); k2++) { if (num("btn") >= 0 && !num("inflight")) step(0, 1); else quiet(50); }
	check("the breaker's open trump: the game broken, no move of mine", (num("bad") != 0) * 10 + (num("btn") < 0), 11);
	point(wx + ww / 2, wy + wh + 20, 0);
	shot("d10", wx, wy, ww, wh);

	if (bad) goto end;                                  /* (a mutant: no waiting on what cannot come) */
	/* 5) «Рекорды…»: the normal level, the bot (the liar's game not counted) */
	menu_pick(4);
	int rx = wx, ry = wy, rw = ww, rh = wh;
	check("«Рекорды…»: its dialog, 420 x 261", win_of("Рекорды", 420, 261), 1);
	shot("d11", wx, wy, ww, wh);
	point(wx + 1 + 80, wy + 25 + 261 - 40 + 12, 1); point(wx + 1 + 80, wy + 25 + 261 - 40 + 12, 0);   /* «Сбросить…» */
	check("  «Сбросить…»: asked, 400 x 120", win_of("Сбросить рекорды", 400, 120), 1);
	shot("d13", wx, wy, ww, wh);
	point(wx + 1 + 290 + 48, wy + 25 + 80 + 12, 1); point(wx + 1 + 290 + 48, wy + 25 + 80 + 12, 0);    /* «Сбросить» */
	for (int k2 = 0; k2 < 100 && __mv_wm_titled("Сбросить рекорды"); k2++) quiet(20);
	check("  reset: «Рекорды» again", win_of("Рекорды", 420, 261), 1);
	keys("40 40u");                                     /* Enter: Закрыть */
	for (int k2 = 0; k2 < 100 && __mv_wm_titled("Рекорды"); k2++) quiet(20);
	check("  Enter: closed", __mv_wm_titled("Рекорды"), 0);
	settled();
	{
		long s[6] = { 1, 1, 1, 1, 1, 1 };
		dump_get();
		const char *p = strstr(dmp, "score=");
		if (p) sscanf(p + 6, "%ld,%ld,%ld,%ld,%ld,%ld", &s[0], &s[1], &s[2], &s[3], &s[4], &s[5]);
		check("  every score 0, the bot's too", s[0] + s[1] + s[2] + s[3] + s[4] + s[5] + num2("vs", 0) + num2("vs", 1), 0);
	}
	wx = rx; wy = ry; ww = rw; wh = rh;

	if (bad) goto end;                                  /* (a mutant: no waiting on what cannot come) */
	/* 5b) the broken game given up; my own rematch, the bot joins; a move refused by the server: the game stops; given up */
	code_get(cd[2]);
	menu_pick(9);                                       /* Сдаться */
	for (int k2 = 0; k2 < 600 && !(num("phase") == 2 && num2("check", 1 - (int)num("me"))); k2++) quiet(50);
	check("the broken game given up: over, the breaker's log no honest one", num("phase") * 100 + num("how") * 10 + num2("check", 1 - (int)num("me")), 212);
	check("  not counted", num2("vs", 0) + num2("vs", 1), 0);
	check("  no rematch offered by the bot", num("next"), 0);
	rematch();
	for (int k2 = 0; k2 < 200 && __mv_wm_titled("Пригласить по сети"); k2++) quiet(50);
	main_win();
	code_get(cd[3]);
	check("«Реванш»: mine, the bot joined, the code dialog closed", num("phase") * 100 + num("state") * 10 + (__mv_wm_titled("Пригласить по сети") != 0), 120);
	for (int k2 = 0; k2 < 1200 && !(num("state") == 2 && num("btn") >= 0); k2++) quiet(50);
	ctl("refuse=bad");
	step(0, 1);
	for (int k2 = 0; k2 < 200 && !num("err"); k2++) quiet(50);
	check("a move refused by the server (bad): the game stops, no move of mine", num("err") * 100 + (num("btn") < 0) * 10 + num("inflight"), 110);
	point(wx + ww / 2, wy + wh + 20, 0);
	shot("d14", wx, wy, ww, wh);
	menu_pick(9);
	for (int k2 = 0; k2 < 600 && !(num("phase") == 2 && num2("check", 1 - (int)num("me"))); k2++) quiet(50);
	check("  given up: over, the bot honest", num("phase") * 100 + num("how") * 10 + num2("check", 1 - (int)num("me")), 211);
	check("  counted: 0 : 1", num2("vs", 0) * 10 + num2("vs", 1), 1);

	if (bad) goto end;
	/* 6) переводной against the computer: the place «перевести» (M); a card dropped there passes the attack on */
	menu_pick(6);                                       /* Переводной */
	keys("59 59u");
	check("F2: «Новая игра»", win_of("Новая игра", 400, 304), 1);
	point(wx + 1 + 30, wy + 25 + 40 + 9, 1); point(wx + 1 + 30, wy + 25 + 40 + 9, 0);
	point(wx + 1 + 220 + 75, wy + 25 + 38 + 12, 1); point(wx + 1 + 220 + 75, wy + 25 + 38 + 12, 0);   /* the level: Сильный */
	for (int k2 = 0; k2 < 100 && !__mv_wm_menu_open(); k2++) quiet(20);
	keys("81 81u 81 81u 81 81u 40 40u");               /* (the popup: none lit, then Лёгкий, Обычный, Сильный) */
	point(wx + 1 + 400 - 110 + 48, wy + 25 + 304 - 40 + 12, 1); point(wx + 1 + 400 - 110 + 48, wy + 25 + 304 - 40 + 12, 0);
	for (int k2 = 0; k2 < 100 && __mv_wm_titled("Новая игра"); k2++) quiet(20);
	main_win();
	settled();
	check("  against the computer, strong, perevodnoy 36", num("phase") * 1000 + num("opp") * 100 + num("level") * 10 + num("rules") + num("net") * 100, 1021);
	int tr = -1, shot15 = 0;
	for (k = 0; k < 400; k++) {
		wait_mine(0);
		if (num("phase") != 1) {
			click(CW / 2 - 160 + 20 + 65, 180 + 40 + 130 - 42 + 12);        /* «Ещё раз» */
			if (!shot15 && num("phase") == 1 && num("att") == 0 && num("nt") == 0) { point(wx + ww / 2, wy + wh + 20, 0); shot("d15", wx, wy, ww, wh); shot15 = 1; }   /* mine to begin, nothing redraws it: the end's buttons gone */
			continue;
		}
		if ((tr = (int)num("tc")) >= 0 && num("btn") == 5) break;   /* a card that covers and passes on: the drop decides */
		step(0, 0);
	}
	check("  a defence with a card that may cover and pass on", tr >= 0, 1);
	if (tr >= 0) {
		point(wx + ww / 2, wy + wh + 20, 0);
		shot("d12", wx, wy, ww, wh);
		int h[64], nh = list("hand", h, 64), i = 0;
		while (i < nh && h[i] != tr) i++;
		long nt = num("nt");
		int st = hand_step(nh), wdt = st < 72 ? st : 72, px = 200 + (int)nt * 120 + 18 + 36;
		at(hand_x(i, nh) + wdt / 2, HANDY + 60, 1);
		at(hand_x(i, nh) + wdt / 2, HANDY - 40, 1);
		at(px, 180 + 54, 1);
		at(px, 180 + 54, 0);
		quiet(60);
		settled();
		check("  dropped on «перевести»: passed on, the computer defends", (num("nt") - nt) * 100 + num("att") * 10 + (num("tr") < 0), 101);
	}
	/* 7) the strong computer to the end: its longest move (the search at the end of the deck) */
	for (k = 0; k < 400; k++) if (!step(0, 0)) break;
	check("  the strong game ended", num("phase"), 2);
	say("cost: the strong computer's longest move (the end's search included) %ld ms\n", num("ai_ms"));
	check("  no move of its longer than 1.5 s (nor hung: the search's stack)", num("ai_ms") <= 1500, 1);
	if (bad) goto end;
	/* 8) «Мои партии»: the first game opened again: checked again, not counted again */
	const char *all[4] = { cd[0], cd[1], cd[2], cd[3] };
	char c9[8];
	mv_clock_set(1797012084);
	keys("62 62u");
	check("F5: «Мои партии», 680 x 400", win_of("Мои партии", 680, 400), 1);
	open_row(all, 4, cd[0]);
	main_win();
	for (int k2 = 0; k2 < 600 && !(num("phase") == 2 && num("net") && num2("check", 1 - (int)num("me"))); k2++) quiet(50);
	code_get(c9);
	check("«Открыть»: the first game, over, honest", !strcmp(c9, cd[0]) && num("phase") == 2 && num("how") == 0 && num2("check", 1 - (int)num("me")) == 1, 1);
	check("  its rematch played long ago: no offer", num("next"), 0);
	check("  not counted again: 0 : 1", num2("vs", 0) * 10 + num2("vs", 1), 1);
	keys("224 26 26u 224u");                            /* Ctrl+W */
	for (int k2 = 0; k2 < 300 && __mv_alive(app); k2++) quiet(10);
	check("Ctrl+W: the program ended", __mv_alive(app), 0);
	cfg_lines();
	check("  after the reset one net game counted; durak.done kept",
	      strstr(cfgtext, "durak.vs.") && strstr(cfgtext, " = 0 1 Петя") && strstr(cfgtext, "durak.done = ") && !strstr(cfgtext, "durak.done = \n"), 1);
	check("  the other game's line kept, durak.* and net.* written",
	      strstr(cfgtext, "mines.level = 1") && strstr(cfgtext, "durak.level = 2") && strstr(cfgtext, "net.token = "), 1);

	if (bad) goto end;
	/* 9) the same list in Ships.mvx: a Durak game's «Открыть» starts Durak.mvx with it (--open) */
	const char *av2[] = { "Ships.mvx", 0 };
	struct mv_exec x2 = { sizeof x2, "/disk/Programs/Games/Ships.mvx", av2, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x2);
	check("Ships.mvx starts: «Морской бой»", win_of("Морской бой", 598, 444), 1);
	settled();
	mv_clock_set(1797012084);
	keys("62 62u");
	check("  F5: «Мои партии»", win_of("Мои партии", 680, 400), 1);
	open_row(all, 4, cd[3]);
	check("  «Открыть»: the Durak's window", win_of("Дурак — Петя", CW, CH), 1);
	for (int k2 = 0; k2 < 600; k2++) { code_get(c9); if (!strcmp(c9, cd[3]) && num("phase") == 2 && num2("check", 1 - (int)num("me"))) break; quiet(50); }
	check("  that game, over, honest, not counted again", !strcmp(c9, cd[3]) && num("phase") == 2 && num2("check", 1 - (int)num("me")) == 1 && num2("vs", 0) * 10 + num2("vs", 1) == 1, 1);
	quiet(500);
	keys("224 26 26u 224u");
	for (int k2 = 0; k2 < 300 && __mv_wm_titled("Дурак — Петя"); k2++) quiet(20);
	check("  Ctrl+W: the Durak closed, Ships stays", (__mv_wm_titled("Дурак — Петя") != 0) * 10 + (__mv_wm_titled("Морской бой") != 0), 1);
	keys("224 26 26u 224u");
	for (int k2 = 0; k2 < 300 && __mv_alive(app); k2++) quiet(10);
	check("  Ctrl+W: Ships ended", __mv_alive(app), 0);
	say("moves made: %d\n", moves_made);
	{	/* О21.10: the waits of the net, with a game here on the table */
		static const char *nv[2];
		nv[0] = "Durak.mvx";
		struct mv_exec nx = { sizeof nx, "/disk/Programs/Games/Durak.mvx", nv, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
		mv_unlink("/disk/durak.dump");
		app = mv_exec(&nx);
		main_win();
		settled();
		netwait("durak");
		keys("224 26 26u 224u");
		for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
		check("  Ctrl+W: ended", __mv_alive(app), 0);
	}
end:
	if (bad && app > 0 && __mv_alive(app)) mv_task_kill(app);   /* (a mutant: the machine stops at once) */
	say("O21DURAK END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_net_quit();
	__mv_fs_quit();
	return 0;
}
