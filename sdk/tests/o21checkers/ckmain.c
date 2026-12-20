/* О21.5 o21checkers: Checkers.mvx («Шашки», sketch docs/sketches/o21-checkers.png) in Russian on the fonts' disk, against
 * fakesrv.py and ckbot (the other player, on the PC). CHECKERS_SEED: the computer the same each run.
 *   1) the computer, Russian, white: the first frame (k1), a man picked (k2), moves by clicks and dragged (k16), «Ход
 *      назад», a draw not agreed to; «Новая игра» (k3): international, strong, black: the window alive while it thinks,
 *      taken back meanwhile; (k4) the 10 x 10 board;
 *   2) two here, English: black begins (k5); a draw offered, refused, accepted (k6);
 *   3) takes (CHECKERS_FEN): the last square at once, jump by jump (k7), two ways to one square (k8); a king (k9: the
 *      wooden set, turned); the moves copied; the solid set;
 *   4) over the net: a game to its end by the first moves (k10); the bot's rematch: it offers a draw (k11), accepted;
 *      mine: my offer taken; a wrong move: broken (k12), given up; a false end: not counted (k13); a move refused, given up;
 *   5) «Рекорды» (k14), «О программе» (k15), games.cfg; 6) --open CODE: a game read again, not counted again.
 * Frames: ckcheck.py against ref/ (cropped by CKSHOT x y w h). */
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
#define CW 660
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
	say("CKSHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static int MX, MY;
static void at(int x, int y, int b) { point(MX + x, MY + y, b); }
static void click(int x, int y) { at(x, y, 1); at(x, y, 0); quiet(60); settled(); }
static void main_win(void)              /* the title names the net opponent: the bot's */
{
	for (int k = 0; k < 300; k++) {
		if (win_once("Шашки", CW, CH) || win_once("Шашки — Петя", CW, CH)) break;
		quiet(20);
	}
	MX = wx + 1; MY = wy + 25;
}

static char dmp[1600];
static void dump_get(void)
{
	for (int k = 0; k < 40; k++) {
		int32_t fd = mv_open("/disk/checkers.dump", MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, dmp + 1, sizeof dmp - 2);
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
static int black;                       /* the board turned: black below */
static int size = 8, numbers;           /* the board's side; its squares named by numbers */
static void sq_xy(const char *s, int *x, int *y)
{
	int f, r, c = 400 / size;
	if (numbers) {
		int k = atoi(s) - 1;
		r = k / (size / 2);
		f = 2 * (k % (size / 2)) + 1 - (r & 1);
	} else { f = s[0] - 'a'; r = '8' - s[1]; }
	*x = 24 + c * (black ? size - 1 - f : f) + c / 2;
	*y = (numbers ? 48 : 44) + c * (black ? size - 1 - r : r) + c / 2;
}
static void rules(int k) { size = k == 1 ? 10 : 8; numbers = k != 0; }  /* 0 Russian, 1 international, 2 English */
static void tap(const char *s) { int x, y; sq_xy(s, &x, &y); click(x, y); }
static void away(void) { point(wx + ww / 2, wy + wh + 20, 0); }
static void frame_(const char *n) { away(); shot(n, wx, wy, ww, wh); }
static int until(const char *key, long v, int ms)
{
	for (int k = 0; k < ms / 50; k++) { if (num(key) == v) return 1; quiet(50); }
	say("until %s=%ld: not come\n%s\n", key, v, dmp);
	return 0;
}
static void go(const char *a, const char *b) { tap(a); tap(b); }
static int moves_are(const char *want)
{
	dump_get();
	const char *p = strstr(dmp, "moves=");
	size_t n = strlen(want);
	if (p && !strncmp(p + 6, want, n) && p[6 + n] == '\n') return 1;
	say("moves: %s\n", p ? p : "none");
	return 0;
}
static void btn1(void) { click(440 + 50, 44 + 354 + 12); }     /* Ход назад / Ничья? / Реванш */
static void btn2(void) { click(440 + 106 + 50, 44 + 354 + 12); }   /* Сдаться */
static void dlg_at(int x, int y) { point(wx + 1 + x, wy + 25 + y, 1); point(wx + 1 + x, wy + 25 + y, 0); quiet(60); }
static void drop(int x, int y, int down)        /* a drop-down of the dialog: its item (1 the first) */
{
	dlg_at(x, y);
	for (int k = 0; k < 100 && !__mv_wm_menu_open(); k++) quiet(20);
	while (down--) keys("81 81u");
	keys("40 40u");
	for (int k = 0; k < 100 && __mv_wm_menu_open(); k++) quiet(20);
}
static void new_game(int who, int level, int kind, int color)     /* F2, the dialog filled (0: as it is), «Играть» */
{
	keys("59 59u");
	if (!win_of("Новая игра", 400, 336)) { check("«Новая игра»", 0, 1); return; }
	dlg_at(30, 40 + 32 * who + 9);
	if (level) drop(220 + 75, 38 + 12, level);
	if (kind) { drop(160 + 100, 210 + 12, kind); rules(kind - 1); }
	if (color) drop(160 + 100, 250 + 12, color);
	dlg_at(400 - 110 + 48, 336 - 40 + 12);
	for (int k = 0; k < 100 && __mv_wm_titled("Новая игра"); k++) quiet(20);
	settled();
}
static void joined(void)                /* the invitation's dialog closed: the bot is in */
{
	for (int k = 0; k < 600 && __mv_wm_titled("Пригласить по сети"); k++) quiet(50);
	main_win();
	until("st", 1, 20000);
	settled();
}
static int play_hint(void)              /* the first legal move of the dump, by clicks */
{
	char m[90];
	dump_get();
	const char *p = strstr(dmp, "\nhint=");
	if (!p || p[6] == '-' || sscanf(p + 6, "%88s", m) != 1) return 0;
	for (char *q = strtok(m, "-:x"); q; q = strtok(0, "-:x")) tap(q);
	return 1;
}
static int start(const char *arg)
{
	static const char *av[4];
	av[0] = "Checkers.mvx"; av[1] = arg ? "--open" : 0; av[2] = arg; av[3] = 0;
	struct mv_exec x = { sizeof x, "/disk/Programs/Games/Checkers.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	mv_unlink("/disk/checkers.dump");
	app = mv_exec(&x);
	if (arg) { main_win(); }
	else if (!win_of("Шашки", CW, CH)) return 0;
	MX = wx + 1; MY = wy + 25;
	black = 0;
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
		else if (!strncmp(p, "checkers.done = ", 16)) say("CFG checkers.done = %s\n", strlen(p) == 15 + 8 * 4 ? "<code> x4" : "WRONG");
		else if (!strncmp(p, "checkers.vs.", 12) && strstr(p, " = ")) say("CFG checkers.vs.<id>%s\n", strstr(p, " = "));   /* the bot's id */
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
	mv_setenv("CHECKERS_SERVER", b);
	mv_setenv("CHECKERS_DUMP", "/disk/checkers.dump");
	mv_setenv("CHECKERS_SEED", "7");
	mv_setenv("CHECKERS_FAST", "1");
	mv_setenv("CHECKERS_NOW", "1797012084");
	const char *pre = "# own\nmines.level = 1\nnet.nick = Андрей\n";
	fd = mv_open("/disk/System/Settings/games.cfg", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, pre, (uint32_t)strlen(pre)); mv_close(fd); }


	uint64_t t0 = mv_time_us();
	int came = start(0);
	say("cost: Checkers.mvx started, drawn: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("Checkers.mvx starts: «Шашки», 660 x 488", came, 1);
	if (!came) goto end;
	/* 1) the computer */
	check("  against the computer, normal, Russian, I am white", num("phase") * 10000 + num("opp") * 1000 + num("rules") * 100 + num("level") * 10 + num("me"), 10010);
	frame_("k1");
	tap("c3");
	frame_("k2");
	tap("c5");
	check("a square the man does not reach: no move, it is let go", num("ply") * 10 + (num("sel") < 0), 1);
	go("c3", "d4");
	check("the man: moved, the computer answered", until("ply", 2, 20000) && until("can", 1, 5000), 1);
	{
		int x1, y1, x2, y2;
		sq_xy("d4", &x1, &y1); sq_xy("b6", &x2, &y2);
		at(x1, y1, 1); at(x1, y1 - 20, 1); settled(); at(x1 - 40, y2 + 10, 1); settled(); at(x2, y2, 1);
		shot("k16", wx, wy, ww, wh);    /* held over its square: nothing left behind */
		at(x2, y2, 0);
	}
	check("a man dragged, taking: moved, answered", until("ply", 4, 20000) && until("can", 1, 5000), 1);
	dump_get();
	check("  the moves as made", strstr(dmp, "moves=c3-d4 ") != 0 && strstr(dmp, " d4:b6 ") != 0, 1);
	menu_pick(6);                       /* Предложить ничью */
	check("a draw: the computer does not agree", num("phase") * 10 + num("refused"), 11);
	btn1();
	check("«Ход назад»: my move and its answer", num("ply") * 10 + num("can"), 21);
	keys("224 29 29u 224u");            /* Ctrl+Z */
	check("Ctrl+Z: the start again", num("ply"), 0);
	keys("59 59u");
	check("F2: «Новая игра», 400 x 336", win_of("Новая игра", 400, 336), 1);
	frame_("k3");
	keys("41 41u");                     /* Esc */
	for (int k = 0; k < 100 && __mv_wm_titled("Новая игра"); k++) quiet(20);
	main_win();
	new_game(0, 3, 2, 2);
	main_win();
	black = 1;
	check("international, strong, I am black: the computer begins", until("ply", 1, 20000) && num("rules") * 100 + num("level") * 10 + num("me") == 121, 1);
	busy = 1;
	go("20", "25");
	check("  it thinks, the window alive", until("think", 1, 2000), 1);
	long turned = num("flip");
	keys("9 9u");                       /* F */
	check("  the board turned meanwhile", num("flip") - turned + 10 * num("think"), 11);
	keys("9 9u");
	keys("224 29 29u 224u");
	until("think", 0, 2000);            /* its redraws share the CPU with the thinking */
	check("  my move taken back while it thinks", num("think") * 100 + num("ply") * 10 + num("can"), 11);
	busy = 0;
	go("20", "25");
	check("  moved again: answered", until("ply", 3, 40000), 1);
	say("cost: the strong computer's longest move %ld ms\n", num("ai_ms"));
	check("  no longer than 9 s", num("ai_ms") <= 9000, 1);
	say("cost: the longest redraw %ld ms, a step of a drag %ld ms\n", num("draw_ms"), num("drag_ms"));
	frame_("k4");
	btn2();
	check("«Сдаться»: lost, counted", num("phase") * 1000 + num("how") * 10 + num("winner") + num2("ai", 1) * 10000, 12200);
	if (bad) goto end;

	/* 2) two here */
	new_game(1, 0, 3, 0);
	main_win();
	black = 0;
	check("two here, English: black begins", num("rules") * 10 + num("side"), 21);
	go("11", "15"); go("22", "18");
	check("  a take is a must: another move refused", (go("9", "13"), num("ply")), 2);
	keys("41 41u");
	frame_("k5");
	go("15", "22");
	check("  the take", moves_are("11-15 22-18 15x22 "), 1);
	menu_pick(6);
	check("a draw offered by white", num("offer"), 0);
	frame_("k6");
	click(440 + 206 - 100 + 46, 72 + 242 + 12);         /* Нет */
	check("  «Нет»: the game goes on", num("offer") * 10 + num("phase"), -9);
	menu_pick(6);
	click(440 + 8 + 46, 72 + 242 + 12);                 /* Принять */
	check("  again, «Принять»: a draw by agreement", num("phase") * 1000 + num("how") * 10 + num("winner"), 2219);
	if (bad) goto end;

	/* 3) takes */
	mv_setenv("CHECKERS_FEN", "B:W23:B18,10,19,11,1");
	quit("Ctrl+W: ended");
	mv_setenv("CHECKERS_FEN", "W:W23,32:B18,10,19,11,1");
	check("started again: two here, English (kept)", start(0) && num("opp") * 10 + num("rules") == 12, 1);
	go("23", "7");
	check("two ways to one square: asked", num("ply") * 10 + (num("sel") >= 0), 1);
	frame_("k7");
	tap("16"); tap("7");
	check("  named: played", moves_are("23x16x7 "), 1);
	quit("Ctrl+W: ended");
	mv_setenv("CHECKERS_FEN", "W:Wc3,e3,g1:Bd4,f6,b8,a5");
	check("started again", start(0), 1);
	new_game(1, 0, 1, 0);
	main_win();
	tap("c3"); tap("e5");
	check("Russian: a take jump by jump", num("jumps") * 10 + num("ply"), 10);
	frame_("k8");
	keys("41 41u");
	check("  Esc: from the start", num("jumps") * 10 + (num("sel") >= 0), 1);
	tap("g7");
	check("  the last square at once", moves_are("c3:g7 "), 1);
	menu_pick(12);                      /* Деревянные */
	check("the set: wooden", num("set"), 1);
	keys("224 29 29u 224u");
	keys("82 82u"); keys("40 40u");     /* the arrows: c3 first; Enter */
	for (int k = 0; k < 4; k++) keys(k < 2 ? "82 82u" : "79 79u");
	keys("40 40u");
	check("  arrows and Enter: c3:e5", num("jumps") * 10 + num("ply"), 10);
	keys("41 41u"); keys("41 41u");
	quit("Ctrl+W: ended");
	mv_setenv("CHECKERS_FEN", "W:WKc3,h2:BKb8,a7,h6");
	check("started again", start(0) && num("set") == 1, 1);
	tap("c3");
	keys("9 9u");
	frame_("k9");
	black = 1;
	tap("h8"); go("b8", "e5");
	check("kings fly; the board turned", moves_are("c3-h8 b8-e5 "), 1);
	black = 0;
	keys("9 9u");
	tap("h8"); tap("e5");
	go("h8", "c3");
	check("  a king takes from afar", moves_are("c3-h8 b8-e5 h8:c3 "), 1);
	keys("224 6 6u 224u");
	{
		char t[80];
		int32_t n = mv_clip_get("text/plain;charset=utf-8", t, sizeof t - 1);
		t[n > 0 && n < 80 ? n : 0] = 0;
		check("Ctrl+C: the moves copied", !strcmp(t, "1. c3-h8 b8-e5 2. h8:c3"), 1);
	}
	menu_pick(13);
	check("the set: solid", num("set"), 2);
	menu_pick(11);
	quit("Ctrl+W: ended");
	mv_setenv("CHECKERS_FEN", "");
	start(0);
	if (bad) goto end;

	/* 4) over the net */
	static char cd[6][8];
	new_game(2, 0, 1, 1);
	check("«Пригласить по сети»", win_of("Пригласить по сети", 420, 254), 1);
	ctl("go=1");
	joined();
	code_get(cd[0]);
	check("the bot joined: playing, I am white", num("phase") * 100 + num("net") * 10 + num("me"), 110);
	int made = 0;
	for (int k = 0; k < 200 && num("phase") == 1; k++) {
		for (int q = 0; q < 400 && !(num("can") == 1 || num("phase") == 2); q++) quiet(30);
		if (num("phase") == 1) made += play_hint();
	}
	check("  played to its end, counted", until("phase", 2, 20000) && until("counted", 1, 10000) && made > 5 && num("how") < 20 && num("mismatch") == 0 && num("broken") == 0, 1);
	check("  the score: one game", num2("vs", 0) + num2("vs", 1) + (num("winner") < 0), 1);
	frame_("k10");
	ctl("go=2");
	check("the bot's rematch: offered", until("next", 1, 30000), 1);
	btn1();
	joined();
	black = 1;
	code_get(cd[1]);
	check("  in it: I am black", strcmp(cd[0], cd[1]) != 0 && until("ply", 1, 20000) && num("me") == 1, 1);
	check("  a draw offered with its move", num("offer"), 0);
	frame_("k11");
	click(440 + 8 + 46, 72 + 242 + 12);
	check("  «Принять»: a draw, counted", until("phase", 2, 20000) && until("counted", 1, 10000) && num("how") == 22 && num("winner") == -1, 1);
	btn1();
	joined();
	black = 0;
	check("my rematch, the bot in it: I am white", num("me") * 10 + num("phase"), 1);
	btn1();
	check("«Ничья?»: goes with my move", num("my_offer") * 10 + num("ply"), 10);
	go("c3", "d4");
	check("  the bot takes it", until("phase", 2, 20000) && until("counted", 1, 10000) && num("how") == 22, 1);
	btn1();
	joined();
	black = 1;
	check("the next: the bot's wrong move: broken, no move of mine", until("broken", 1, 20000) && num("can") == 0, 1);
	frame_("k12");
	btn2();
	check("  given up: over, not counted", until("phase", 2, 20000) && num("how") == 20 && num("counted") == 0, 1);
	btn1();
	joined();
	black = 0;
	go("c3", "d4");
	check("the next: a draw claimed with a plain move: not honest, not counted", until("phase", 2, 20000) && num("how") == 23 && num("counted") == 0 && num("mismatch") == 1, 1);
	frame_("k13");
	btn1();
	joined();
	black = 1;
	check("the last: the bot's first move", until("ply", 1, 20000) && until("can", 1, 5000), 1);
	ctl("refuse=bad");
	play_hint();
	check("  my move refused by the server: the game stops, the board as it was", until("err", 1, 20000) && num("can") * 10 + num("ply") == 1, 1);
	btn2();
	check("  given up: lost, counted", until("phase", 2, 20000) && until("counted", 1, 10000) && num("how") == 20, 1);
	long sum = num2("vs", 0) + num2("vs", 1);
	check("  the score: two games and two draws", sum, 2);
	if (bad) goto end;

	/* 5) the records, the about box, games.cfg */
	menu_pick(4);
	check("«Рекорды»: 440 x 225", win_of("Рекорды", 440, 225), 1);
	frame_("k14");
	keys("40 40u");
	for (int k = 0; k < 100 && __mv_wm_titled("Рекорды"); k++) quiet(20);
	main_win();
	keys("67 67u");                     /* F10, →: Справка */
	keys("79 79u"); keys("40 40u");
	check("«О программе»: 400 x 162", win_of("О программе", 400, 162), 1);
	frame_("k15");
	keys("40 40u");
	for (int k = 0; k < 100 && __mv_wm_titled("О программе"); k++) quiet(20);
	main_win();
	quit("Ctrl+W: ended");
	cfg_lines();
	if (bad) goto end;

	/* 6) a game of «Мои партии» opened by another program */
	start(cd[0]);
	check("--open CODE: the first net game read again", until("phase", 2, 30000) && num("how") < 20 && num("ply") > 10, 1);
	check("  not counted again", num2("vs", 0) + num2("vs", 1), sum);
	quit("Ctrl+W: ended");
	start(0);                           /* О21.10: the waits of the net, with a game here on the table */
	netwait("checkers");
	quit("Ctrl+W: ended");
end:
	if (bad && app > 0 && __mv_alive(app)) { dump_get(); say("%s\n", dmp); shot("bad", 0, 0, 800, 600); mv_task_kill(app); }
	say("O21CHECKERS END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_net_quit();
	__mv_fs_quit();
	return 0;
}
