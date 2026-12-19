/* О21.8 o21nardy: Nardy.mvx («Длинные нарды», sketch docs/sketches/o21-nardy.png) in Russian on the fonts' disk, against
 * fakesrv.py and ndbot (the other player, on the PC). NARDY_SEED, NARDY_DICE: the same throws each run.
 *   1) the computer: the first frame (g1), the dice, a piece picked (g2), a step undone, the head once, its turn (g3);
 *      «Новая игра» (g4); strong, I am black, from NARDY_FEN: the window alive while it thinks (g5), given up meanwhile;
 *   2) two here (NARDY_FEN): nothing can go (g6); off the board, the wooden set (g7), the keyboard; a mars (g8); copied;
 *   3) over the net: won (g9); the bot's rematch: its throw and mine (g10), given up; a wrong turn (g11), a turn without a
 *      throw, two throws: broken; the game claimed: not honest (g12); a turn refused (g13), given up;
 *   4) «Рекорды» (g14), «О программе» (g15), games.cfg; 5) --open CODE: a game read again, not counted again.
 * Frames: ndcheck.py against ref/ (cropped by NDSHOT x y w h). */
#include <stdarg.h>
#include <stdlib.h>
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
#define CW 778
#define CH 488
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
static int busy;                        /* the computer thinks on purpose: its time is the program's, no waiting for it */
static void settled(void)
{
	if (busy) { quiet(250); return; }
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
	say("NDSHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static int MX, MY;
static void at(int x, int y, int b) { point(MX + x, MY + y, b); }
static void click(int x, int y) { at(x, y, 1); at(x, y, 0); quiet(60); settled(); }
static void main_win(void)              /* the title names the net opponent: the bot's */
{
	for (int k = 0; k < 300; k++) {
		if (win_once("Длинные нарды", CW, CH) || win_once("Длинные нарды — Петя", CW, CH)) break;
		quiet(20);
	}
	MX = wx + 1; MY = wy + 25;
}

static char dmp[1600];
static void dump_get(void)
{
	for (int k = 0; k < 40; k++) {
		int32_t fd = mv_open("/disk/nardy.dump", MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, dmp + 1, sizeof dmp - 2);
		if (fd >= 0) mv_close(fd);
		dmp[0] = ' ';
		dmp[n > 0 ? n + 1 : 1] = 0;
		if (strstr(dmp, "end=1")) return;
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

static void menu_pick(int down)          /* F10, ↓ down times, Enter */
{
	keys("67 67u");
	for (int k = 0; k < down; k++) keys("81 81u");      /* (a line of EMU KEYS holds 8 keys at most) */
	keys("40 40u");
}
static void code_get(char c[8])
{
	dump_get();
	const char *p = strstr(dmp, " code=");
	snprintf(c, 8, "%.7s", p ? p + 6 : "");
}
static void pt_xy(int p, int *x, int *y)        /* the view's point; 0 the edge */
{
	int k = p > 12 ? p - 13 : 12 - p;
	*x = 18 + (p ? ((k < 6 ? 426 : 3410) + 427 * (k % 6) + 213) * 520 / 6400 : 503);
	*y = 52 + (p > 12 ? 70 : 330);
}
static void tap(int p) { int x, y; pt_xy(p, &x, &y); click(x, y); }
static void move(int from, int to) { tap(from); tap(to); }
static void away(void) { point(wx + ww / 2, wy + wh + 20, 0); }
static void frame_(const char *n) { away(); shot(n, wx, wy, ww, wh); }
static int until(const char *key, long v, int ms)
{
	for (int k = 0; k < ms / 50; k++) { if (num(key) == v) return 1; quiet(50); }
	say("until %s=%ld: not come\n%s\n", key, v, dmp);
	return 0;
}
static int line_is(const char *key, const char *want)   /* last= / now= a turn, white= / black= the pieces */
{
	char k[16];
	dump_get();
	snprintf(k, sizeof k, "\n%s=", key);
	const char *p = strstr(dmp, k);
	size_t n = strlen(want);
	if (p && !strncmp(p + strlen(k), want, n) && (p[strlen(k) + n] == ';' || p[strlen(k) + n] == '\n')) return 1;
	say("%s: %s\n", key, p ? p : "none");
	return 0;
}
static void btn1(void) { click(554 + 50, 44 + 354 + 12); }         /* Отменить / Реванш */
static void btn2(void) { click(554 + 106 + 50, 44 + 354 + 12); }   /* Бросить / Готово */
static void dlg_at(int x, int y) { point(wx + 1 + x, wy + 25 + y, 1); point(wx + 1 + x, wy + 25 + y, 0); quiet(60); }
static void drop(int x, int y, int down)        /* a drop-down of the dialog: its item (1 the first) */
{
	dlg_at(x, y);
	for (int k = 0; k < 100 && !__mv_wm_menu_open(); k++) quiet(20);
	while (down--) keys("81 81u");
	keys("40 40u");
	for (int k = 0; k < 100 && __mv_wm_menu_open(); k++) quiet(20);
}
static void new_game(int who, int level, int color)     /* F2, the dialog filled (0: as it is), «Играть» */
{
	keys("59 59u");
	if (!win_of("Новая игра", 400, 296)) { check("«Новая игра»", 0, 1); return; }
	dlg_at(30, 40 + 32 * who + 9);
	if (level) drop(220 + 75, 38 + 12, level);
	if (color) drop(160 + 100, 210 + 12, color);
	dlg_at(400 - 110 + 48, 296 - 40 + 12);
	for (int k = 0; k < 100 && __mv_wm_titled("Новая игра"); k++) quiet(20);
	settled();
}
static void joined(void)                /* the invitation's dialog closed: the bot is in */
{
	for (int k = 0; k < 600 && __mv_wm_titled("Пригласить по сети"); k++) quiet(50);
	main_win();
	for (int k = 0; k < 400 && num("st") < 1; k++) quiet(50);     /* (2 already: claimed at once) */
	settled();
}
static int start(const char *arg)
{
	static const char *av[4];
	av[0] = "Nardy.mvx"; av[1] = arg ? "--open" : 0; av[2] = arg; av[3] = 0;
	struct mv_exec x = { sizeof x, "/disk/Programs/Games/Nardy.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	mv_unlink("/disk/nardy.dump");
	app = mv_exec(&x);
	if (arg) { main_win(); }
	else if (!win_of("Длинные нарды", CW, CH)) return 0;
	MX = wx + 1; MY = wy + 25;
	settled();
	return 1;
}
static void quit(const char *what)
{
	keys("224 26 26u 224u");            /* Ctrl+W */
	for (int k = 0; k < 500 && __mv_alive(app); k++) quiet(10);
	check(what, __mv_alive(app), 0);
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
		else if (!strncmp(p, "nardy.done = ", 13)) say("CFG nardy.done = %s\n", strlen(p) == 12 + 8 * 3 ? "<code> x3" : "WRONG");
		else if (!strncmp(p, "nardy.vs.", 9) && strstr(p, " = ")) say("CFG nardy.vs.<id>%s\n", strstr(p, " = "));   /* the bot's id */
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
	mv_setenv("NARDY_SERVER", b);
	mv_setenv("NARDY_DUMP", "/disk/nardy.dump");
	mv_setenv("NARDY_SEED", "7");
	mv_setenv("NARDY_FAST", "1");
	mv_setenv("NARDY_DICE", "5.2.6.6.3.1.4.2");
	mv_setenv("NARDY_NOW", "1797012084");
	const char *pre = "# own\nmines.level = 1\nnet.nick = Андрей\n";
	fd = mv_open("/disk/System/Settings/games.cfg", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, pre, (uint32_t)strlen(pre)); mv_close(fd); }


	uint64_t t0 = mv_time_us();
	int came = start(0);
	say("cost: Nardy.mvx started, drawn: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("Nardy.mvx starts: «Длинные нарды», 778 x 488", came, 1);
	if (!came) goto end;
	/* 1) the computer */
	check("  against the computer, normal, I am white, the dice not thrown", num("phase") * 10000 + num("opp") * 1000 + num("level") * 100 + num("me") * 10 + num("rolled"), 10100);
	frame_("g1");
	tap(24);
	check("a click before the dice: nothing", num("sel") * 10 + num("rolled"), 0);
	btn2();
	check("«Бросить»: 5-2, two steps to make", num("rolled") * 1000 + num("d1") * 100 + num("d2") * 10 + num("need"), 1522);
	btn2();
	check("  «Готово» not yet", num("turns") * 10 + num("rolled"), 1);
	tap(24);
	check("the head picked", num("sel"), 24);
	frame_("g2");
	tap(20);
	check("  a point no die reaches: nothing", num("nt") * 100 + num("sel"), 0);
	move(24, 19);
	check("  a step by 5: the same piece goes on", num("nt") * 100 + num("sel"), 119);
	btn1();
	check("«Отменить»: back", num("nt") * 10 + num("need"), 2);
	move(24, 22);
	tap(24);
	check("  the head a second time: no, told why", num("why") * 10 + num("nt"), 21);
	keys("42 42u");
	check("  Backspace: back", num("nt"), 0);
	move(24, 22); tap(17);
	check("  2 and 5 by one piece", line_is("now", "24:2 22:5") && num("need") == 0, 1);
	btn2();
	check("«Готово»: the computer threw 6-6 and answered", until("turns", 2, 20000) && until("can", 1, 5000) && line_is("last", "24:6 24:6"), 1);
	frame_("g3");
	keys("40 40u");
	check("Enter: thrown, 3-1", num("rolled") * 100 + num("d1") * 10 + num("d2"), 131);
	keys("59 59u");
	check("F2: «Новая игра», 400 x 296", win_of("Новая игра", 400, 296), 1);
	frame_("g4");
	keys("41 41u");                     /* Esc */
	for (int k = 0; k < 100 && __mv_wm_titled("Новая игра"); k++) quiet(20);
	main_win();
	check("  Esc: the game as it was", num("turns") * 10 + num("rolled"), 21);
	quit("Ctrl+W: ended");
	mv_setenv("NARDY_FEN", "w/24*7,23*1,22*1,20*2,19*1,16*1,13*1,8*1/24*7,23*1,22*1,21*1,18*1,17*2,13*1,9*1");
	mv_setenv("NARDY_DICE", "1.1.3.3.3.3");
	start(0);
	busy = 1;
	new_game(0, 3, 2);
	main_win();
	check("strong, I am black: it throws and thinks, the window alive", until("think", 1, 3000) && num("level") * 10 + num("me") == 21, 1);
	tap(24);
	check("  a click meanwhile: nothing", num("sel") * 10 + num("think"), 1);
	shot("g5", wx, wy, ww, wh);
	menu_pick(5);
	busy = 0;
	check("  given up while it thinks: lost, counted", num("phase") * 10000 + num("how") * 100 + num("winner") * 10 + num("think") + num2("ai", 1) * 100000, 122000);
	btn1();
	check("«Ещё раз»: its turn made", until("turns", 1, 20000) && until("can", 1, 5000), 1);
	say("cost: the strong computer's turn %ld ms\n", num("ai_ms"));
	check("  no longer than 8 s", num("ai_ms") <= 8000, 1);
	if (bad) goto end;

	/* 2) two here */
	quit("Ctrl+W: ended");
	mv_setenv("NARDY_FEN", "w/24*15/24*13,10*1,9*1");
	mv_setenv("NARDY_DICE", "3.2.3.2.6.5");
	start(0);
	new_game(1, 0, 0);
	main_win();
	btn2();
	check("two here: nothing can go", num("opp") * 100 + num("rolled") * 10 + num("need"), 110);
	frame_("g6");
	btn2();
	check("  «Готово»: the turn passed", line_is("last", "pass") && num("side") == 1, 1);
	btn2();
	tap(4);                             /* black by white's numbers: its 24 the 12th, its 16 the 4th */
	move(12, 6);
	check("black moves by white's numbers", line_is("now", "24:6") && num("nt") == 1, 1);
	tap(1);
	check("  and on", line_is("now", "24:6 18:5"), 1);
	quit("Ctrl+W: ended");
	mv_setenv("NARDY_FEN", "w/6*7,5*1,3*2,1*1/6*3,4*6,2*2,1*1");
	mv_setenv("NARDY_DICE", "6.2.4.4");
	start(0);
	new_game(1, 0, 0);
	main_win();
	menu_pick(9);
	check("the set: wooden", num("set"), 2);
	btn2();
	tap(6);
	frame_("g7");
	tap(0);
	check("a piece off by 6", line_is("now", "6:6") && line_is("white", "0000000000000000006102015"), 1);
	keys("82 82u"); keys("79 79u 79 79u 79 79u"); keys("80 80u"); keys("81 81u");
	check("  the arrows: 24 first, the edge of the row, down", num("cur"), 2);
	keys("80 80u"); keys("44 44u");
	check("  Space on 3: picked", num("sel"), 3);
	keys("79 79u 79 79u"); keys("44 44u");
	check("  and on 1: gone", line_is("now", "6:6 3:2"), 1);
	keys("224 29 29u 224u");
	check("  Ctrl+Z", num("nt"), 1);
	quit("Ctrl+W: ended");
	mv_setenv("NARDY_FEN", "b/6*7,5*1/24*15");
	start(0);
	new_game(1, 0, 0);
	main_win();
	menu_pick(5);
	check("given up with none off, the other bearing off: two points", num("how") * 100 + num("winner") * 10 + num("pts"), 2002);
	quit("Ctrl+W: ended");
	mv_setenv("NARDY_FEN", "w/5*1,2*1/24*9,3*6");
	mv_setenv("NARDY_DICE", "6.2");
	start(0);
	new_game(1, 0, 0);
	main_win();
	menu_pick(8);
	btn2();
	move(5, 0); tap(2); tap(0);
	check("the last two off: ready", num("need") * 10 + num("phase"), 1);
	btn2();
	check("  a mars: two points", num("phase") * 1000 + num("how") * 100 + num("winner") * 10 + num("pts"), 2102);
	frame_("g8");
	keys("224 6 6u 224u");
	{
		char t[100];
		int32_t n = mv_clip_get("text/plain;charset=utf-8", t, sizeof t - 1);
		t[n > 0 && n < 100 ? n : 0] = 0;
		check("Ctrl+C: the turns copied", !strcmp(t, "1. белые 6-2: 5/сб. 2/сб.\n"), 1);
	}
	menu_pick(6);
	check("the set: classic", num("set"), 0);
	say("cost: the longest redraw %ld ms\n", num("draw_ms"));
	quit("Ctrl+W: ended");
	mv_setenv("NARDY_FEN", "w/6*2,1*1/3*2,1*1");
	mv_setenv("NARDY_DICE", 0);
	start(0);
	if (bad) goto end;

	/* 3) over the net */
	static char cd[2][8];
	new_game(2, 0, 1);
	check("«Пригласить по сети»", win_of("Пригласить по сети", 420, 254), 1);
	ctl("dice=5.4.2.1.6.6&go=1");
	joined();
	code_get(cd[0]);
	check("the bot joined: playing, I am white", num("phase") * 100 + num("net") * 10 + num("me"), 110);
	until("can", 1, 5000);
	btn2();
	check("the server's dice: 5-4", until("rolled", 1, 20000) && until("can", 1, 5000) && num("d1") * 10 + num("d2") == 54, 1);
	move(6, 1); move(6, 2); btn2();
	check("  my turn sent, the bot's made", until("turns", 2, 20000) && until("can", 1, 5000), 1);
	btn2();
	until("rolled", 1, 20000); until("can", 1, 5000);
	move(2, 0); move(1, 0); move(1, 0); btn2();
	check("  the last off: won, counted", until("phase", 2, 20000) && until("counted", 1, 10000) && num("how") * 100 + num("winner") * 10 + num("pts") == 101 && num("mismatch") == 0 && num("broken") == 0, 1);
	check("  the score: one game, a point", num2("vs", 0) * 10 + num2("vs", 1), 10);
	frame_("g9");
	ctl("dice=2.1.5.2&go=2");
	check("the bot's rematch: offered", until("next", 1, 30000), 1);
	btn1();
	joined();
	code_get(cd[1]);
	check("  in it: I am black, the bot's turn seen", strcmp(cd[0], cd[1]) != 0 && until("turns", 1, 20000) && num("me") == 1, 1);
	until("can", 1, 5000);
	btn2();
	check("  my dice", until("rolled", 1, 20000) && until("can", 1, 5000), 1);
	frame_("g10");
	menu_pick(5);
	check("  given up: lost a point, counted", until("phase", 2, 20000) && until("counted", 1, 10000) && num("how") * 100 + num("winner") * 10 + num("pts") == 2001, 1);
	ctl("dice=1.2.2.1");
	btn1();
	joined();
	until("can", 1, 5000);
	btn2();
	until("rolled", 1, 20000); until("can", 1, 5000);
	move(6, 5); move(6, 4); btn2();
	check("my rematch: the bot's wrong turn: broken, no move of mine", until("broken", 1, 20000) && num("me") * 10 + num("can") == 0, 1);
	frame_("g11");
	menu_pick(5);
	check("  given up: over, not counted", until("phase", 2, 20000) && num("how") == 20 && num("counted") == 0, 1);
	btn1();
	joined();
	check("the next: a turn without a throw: broken", until("broken", 1, 20000) && num("turns") * 10 + num("me") == 1, 1);
	menu_pick(5);
	until("phase", 2, 20000);
	ctl("dice=1.2.6.6.5.5");
	btn1();
	joined();
	until("can", 1, 5000);
	btn2();
	until("rolled", 1, 20000); until("can", 1, 5000);
	move(6, 5); move(6, 4); btn2();
	check("the next: two throws in a turn: broken", until("broken", 1, 20000) && num("turns") * 10 + num("me") == 10, 1);
	menu_pick(5);
	until("phase", 2, 20000);
	ctl("dice=2.1");
	btn1();
	joined();
	check("the next: the game claimed with a plain turn: not honest, not counted", until("phase", 2, 20000) && num("how") == 23 && num("counted") == 0 && num("mismatch") == 1, 1);
	frame_("g12");
	ctl("dice=1.2");
	btn1();
	joined();
	until("can", 1, 5000);
	btn2();
	until("rolled", 1, 20000); until("can", 1, 5000);
	move(6, 5); move(6, 4);
	ctl("refuse=bad");
	btn2();
	check("the last: my turn refused by the server: the game stops", until("err", 1, 20000) && num("can") * 10 + num("turns") == 0, 1);
	frame_("g13");
	menu_pick(5);
	check("  given up: lost, counted", until("phase", 2, 20000) && until("counted", 1, 10000) && num("how") == 20, 1);
	long sum = num2("vs", 0) * 10 + num2("vs", 1);
	check("  the score: one won, two lost", sum, 12);
	if (bad) goto end;

	/* 4) the records, the about box, games.cfg */
	menu_pick(4);
	check("«Рекорды»: 440 x 225", win_of("Рекорды", 440, 225), 1);
	frame_("g14");
	keys("40 40u");
	for (int k = 0; k < 100 && __mv_wm_titled("Рекорды"); k++) quiet(20);
	main_win();
	keys("67 67u");                     /* F10, →: Справка */
	keys("79 79u"); keys("40 40u");
	check("«О программе»: 400 x 162", win_of("О программе", 400, 162), 1);
	frame_("g15");
	keys("40 40u");
	for (int k = 0; k < 100 && __mv_wm_titled("О программе"); k++) quiet(20);
	main_win();
	quit("Ctrl+W: ended");
	cfg_lines();
	if (bad) goto end;

	/* 5) a game of «Мои партии» opened by another program */
	start(cd[0]);
	check("--open CODE: the first net game read again", until("phase", 2, 30000) && num("how") == 1 && num("turns") == 3, 1);
	check("  not counted again", num2("vs", 0) * 10 + num2("vs", 1), sum);
	quit("Ctrl+W: ended");
	start(0);                           /* О21.10: the waits of the net, with a game here on the table */
	netwait("nardy");
	quit("Ctrl+W: ended");
end:
	if (bad && app > 0 && __mv_alive(app)) { dump_get(); say("%s\n", dmp); shot("bad", 0, 0, 800, 600); mv_task_kill(app); }
	say("O21NARDY END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_net_quit();
	__mv_fs_quit();
	return 0;
}
