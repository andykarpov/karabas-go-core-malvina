/* О21.9 o21tictac: TicTac.mvx («Крестики-нолики», sketch docs/sketches/o21-tictac.png) in Russian on the fonts' disk,
 * against fakesrv.py and ttbot (the other player, on the PC). TICTAC_SEED: the computer the same each run.
 *   1) the computer, 3 x 3: the first frame (g1), moves, the mark under the pointer (g2), «Ход назад»; «Новая игра» (g3);
 *      nine fields, strong, noughts: the window alive while it thinks (g4), taken back meanwhile, given up (g5);
 *   2) two here: a draw offered (g6), refused, accepted; a full field: a draw (g7);
 *   3) TICTAC_FEN: the vanishing marks (g8), one gone (g9), taken back, a win (g10); nine fields (g11), a wrong field (g12),
 *      the keyboard, its end (g13); copied;
 *   4) over the net: won (g14); the bot's rematch: it offers a draw, accepted; mine: my offer taken; a wrong move:
 *      broken (g15), given up; a false end: not counted (g16); a move refused, given up;
 *   5) «Рекорды» (g17), «О программе» (its frame: o31about), games.cfg; 6) --open CODE: a game read again, not counted again.
 * Frames: ttcheck.py against ref/ (cropped by TTSHOT x y w h). */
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
	say("TTSHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static int MX, MY;
static void at(int x, int y, int b) { point(MX + x, MY + y, b); }
static void click(int x, int y) { at(x, y, 1); at(x, y, 0); quiet(60); settled(); }
static void main_win(void)              /* the title names the net opponent: the bot's */
{
	for (int k = 0; k < 300; k++) {
		if (win_once("Крестики-нолики", CW, CH) || win_once("Крестики-нолики — Петя", CW, CH)) break;
		quiet(20);
	}
	MX = wx + 1; MY = wy + 25;
}

static char dmp[1600];
static void dump_get(void)
{
	for (int k = 0; k < 40; k++) {
		int32_t fd = mv_open("/disk/tictac.dump", MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, dmp + 1, sizeof dmp - 2);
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
static int nine;                        /* the squares of nine fields */
static void sq_xy(const char *s, int *x, int *y)
{
	int f = s[0] - 'a', r = (nine ? 9 : 3) - (s[1] - '0');
	*x = 24 + (nine ? 11 + f / 3 * 132 + f % 3 * 38 + 19 : 80 + f * 120);
	*y = 44 + (nine ? 11 + r / 3 * 132 + r % 3 * 38 + 19 : 80 + r * 120);
}
static void over(const char *s) { int x, y; sq_xy(s, &x, &y); at(x, y, 0); quiet(60); settled(); }
static void tap(const char *s) { int x, y; sq_xy(s, &x, &y); click(x, y); }
static const char *free_(void)          /* a free square where the mover may go: the dump's moves and field looked at */
{
	static char t[4];
	dump_get();
	const char *p = strstr(dmp, "moves="), *q = strstr(dmp, " field=");
	int f = q ? atoi(q + 7) : -1;
	if (f < 0) f = 0;
	for (int k = 8; k >= 0; k--) {
		t[0] = (char)('a' + (nine ? f % 3 * 3 : 0) + k % 3);
		t[1] = (char)('0' + (nine ? 9 - f / 3 * 3 : 3) - k / 3);
		t[2] = 0;
		if (p && !strstr(p, t)) return t;
	}
	return "a1";
}
static void away(void) { point(wx + ww / 2, wy + wh + 20, 0); }
static void frame_(const char *n) { away(); shot(n, wx, wy, ww, wh); }
static int until(const char *key, long v, int ms)
{
	for (int k = 0; k < ms / 50; k++) { if (num(key) == v) return 1; quiet(50); }
	say("until %s=%ld: not come\n%s\n", key, v, dmp);
	return 0;
}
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
	if (kind) { drop(160 + 100, 210 + 12, kind); }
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
static int start(const char *arg)
{
	static const char *av[4];
	av[0] = "TicTac.mvx"; av[1] = arg ? "--open" : 0; av[2] = arg; av[3] = 0;
	struct mv_exec x = { sizeof x, "/disk/Programs/Games/TicTac.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	mv_unlink("/disk/tictac.dump");
	app = mv_exec(&x);
	if (arg) { main_win(); }
	else if (!win_of("Крестики-нолики", CW, CH)) return 0;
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
		else if (!strncmp(p, "tictac.done = ", 14)) say("CFG tictac.done = %s\n", strlen(p) == 13 + 8 * 4 ? "<code> x4" : "WRONG");
		else if (!strncmp(p, "tictac.vs.", 10) && strstr(p, " = ")) say("CFG tictac.vs.<id>%s\n", strstr(p, " = "));   /* the bot's id */
		else say("CFG %s\n", p);
	}
}

#include "../o21games/netwait.h"

/* the frames of the waits (w1 .. w13): a window that moves is never still, so no settled() here */
static void wshot(const char *name, const char *title)
{
	quiet(250);
	win_once(title, ww, wh);
	say("TTSHOT %s %d %d %d %d\n", name, wx, wy, ww, wh);
	say("EMU SHOTS 1 %s\n", name);
	quiet(120);
}
static void wkeys(const char *s) { say("EMU KEYS %s\n", s); quiet(150); }
static void wclick(int x, int y) { point(wx + 1 + x, wy + 25 + y, 1); point(wx + 1 + x, wy + 25 + y, 0); }
/* О45: the look changed under an open dialog: all of it anew in the dark theme, then light again */
static void dark(int on) { struct mv_look l = { sizeof l, (uint32_t)on, 0, MV_DOCK_BOTTOM, 0 }; check(on ? "the dark theme under the dialog" : "  light again", mv_look_set(&l), 0); quiet(1000); }
static void dshot(const char *name, const char *title) { dark(1); wshot(name, title); dark(0); }
static void net_frames(void)
{
	static const char *const inv = "Пригласить по сети", *const jn = "Войти по коду", *const my = "Мои партии";
	char c[8];
	int w0 = nw_waits("tictac");
	/* the invitation: the link, the game, a slow server, a refusal */
	start(0);
	ctl("hold=hello");
	nw_open(1);
	win_of(inv, 420, 254);
	check("the hello held", nw_held(), 1);
	wshot("w1", inv);
	ctl("hold=new");
	quiet(300);
	check("  then the game", nw_held(), 1);
	wshot("w2", inv);
	quiet(5500);
	wshot("w3", inv);
	dshot("d1", inv);
	wkeys("41 41u");
	nw_closed(inv);
	ctl("hold=");
	tap("b2");                              /* a game on the table: a refusal leaves it */
	int begun = until("ply", 2, 15000);
	ctl("deny=new.many");
	nw_open(1);
	win_of(inv, 420, 254);
	quiet(1500);
	wshot("w4", inv);
	wkeys("41 41u");
	nw_closed(inv);
	quiet(300);
	check("refused: the game on the table goes on", begun && num("ply") == 2 && num("net") == 0, 1);
	ctl("deny=");
	quit("Ctrl+W: ended");
	/* no answer, again, the code, the game cancelled */
	start(0);
	{
		keys("67 67u"); keys("81 81u");
		uint64_t t0 = mv_time_us();
		say("EMU KEYS 40 40u\n");
		until("net", 1, 10000);
		say("cost: a game made: %lu ms from the menu's Enter to its code (the hello and the new)\n", (unsigned long)((mv_time_us() - t0) / 1000));
		win_of(inv, 420, 254);
		wclick(200 + 50, 254 - 40 + 12);
		nw_closed(inv);
		until("net", 0, 5000);
	}
	quit("Ctrl+W: ended");
	start(0);
	ctl("lose=hello");
	nw_open(1);
	win_of(inv, 420, 254);
	quiet(1500);
	wshot("w5", inv);
	ctl("lose=");
	wkeys("40 40u");
	check("no answer, «Повторить»: the game is made in the same window", until("net", 1, 10000) && num("st") == 0 && __mv_wm_titled(inv) && nw_waits("tictac") == w0 + 1, 1);
	ctl("hold=bye");
	wclick(200 + 50, 254 - 40 + 12);
	nw_held();
	wshot("w6", inv);
	ctl("hold=");
	check("  «Отменить»: closed, the game gone from the server, one with the computer here", nw_closed(inv) && until("net", 0, 5000) && nw_waits("tictac") == w0, 1);
	quit("Ctrl+W: ended");
	/* the join */
	start(0);
	ctl("hold=hello");
	snprintf(c, sizeof c, "%.7s", ctl("mkgame=tictac&r=3x3,cross"));
	nw_open(2);
	win_of(jn, 400, 190);
	nw_held();
	wshot("w7", jn);
	ctl("lose=peek");
	mv_clip_put("text/plain;charset=utf-8", c, (uint32_t)strlen(c));
	wkeys("224 25 25u 224u");
	ctl("hold=peek");
	quiet(300);
	check("the code typed while the server is reached: asked then", nw_held(), 1);
	wshot("w8", jn);
	ctl("hold=");
	quiet(1500);
	wshot("w9", jn);
	ctl("lose=");
	ctl("hold=join");
	wkeys("40 40u");                    /* Повторить: the code asked again */
	quiet(1500);
	wkeys("40 40u");                    /* Войти */
	check("  «Повторить», then «Войти»", nw_held(), 1);
	wshot("w10", jn);
	dshot("d2", jn);
	wkeys("41 41u");
	check("  Esc: closed, the game here stays", nw_closed(jn) && num("net") == 0 && num("phase") == 1, 1);
	ctl("hold=");
	quiet(500);
	/* my games */
	ctl("hold=list");
	nw_open(3);
	win_of(my, 680, 400);
	nw_held();
	wshot("w11", my);
	ctl("hold=bye");
	quiet(1500);
	wclick(176 + 70, 400 - 46 + 12);
	nw_held();
	wshot("w12", my);
	ctl("hold=join");
	quiet(1500);
	dshot("d3", my);
	wclick(680 - 116 + 50, 400 - 46 + 12);
	win_of(my, 340, 130);
	check("«Открыть»: its window", nw_held(), 1);
	wshot("w13", my);
	dshot("d4", my);
	wkeys("41 41u");
	check("  Esc: closed, the game here stays", nw_closed(my) && num("net") == 0 && num("phase") == 1, 1);
	ctl("hold=");
	main_win();
	quit("Ctrl+W: ended");
}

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
	mv_setenv("TICTAC_SERVER", b);
	mv_setenv("TICTAC_DUMP", "/disk/tictac.dump");
	mv_setenv("TICTAC_SEED", "7");
	mv_setenv("TICTAC_FAST", "1");
	mv_setenv("TICTAC_NOW", "1797012084");
	const char *pre = "# own\nmines.level = 1\nnet.nick = Андрей\n";
	fd = mv_open("/disk/System/Settings/games.cfg", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, pre, (uint32_t)strlen(pre)); mv_close(fd); }


	uint64_t t0 = mv_time_us();
	int came = start(0);
	say("cost: TicTac.mvx started, drawn: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("TicTac.mvx starts: «Крестики-нолики», 660 x 488", came, 1);
	if (!came) goto end;
	/* 1) the computer */
	check("  against the computer, normal, 3 x 3, crosses are mine", num("phase") * 10000 + num("opp") * 1000 + num("rules") * 100 + num("level") * 10 + num("me"), 10010);
	frame_("g1");
	tap("b2");
	check("a cross put: the computer answered", until("ply", 2, 20000) && until("can", 1, 5000), 1);
	tap("b2");
	check("a click on a mark: no move", num("ply"), 2);
	over("a1"); over("a3"); over("c3"); over("b3"); over("c1"); over("a2");
	over(free_());
	check("the pointer over a free square: the mark to come", num("hover") >= 0, 1);
	shot("g2", wx, wy, ww, wh);             /* nothing left on the squares it passed */
	away();
	check("  off the board: none", num("hover"), -1);
	tap(free_());
	check("the next move, answered", until("ply", 4, 20000), 1);
	btn1();
	check("«Ход назад»: my move and its answer", num("ply") * 10 + num("can"), 21);
	keys("224 29 29u 224u");            /* Ctrl+Z */
	check("Ctrl+Z: the start again", num("ply"), 0);
	keys("59 59u");
	check("F2: «Новая игра», 400 x 336", win_of("Новая игра", 400, 336), 1);
	frame_("g3");
	keys("41 41u");                     /* Esc */
	for (int k = 0; k < 100 && __mv_wm_titled("Новая игра"); k++) quiet(20);
	main_win();
	new_game(0, 3, 3, 2);
	main_win();
	nine = 1;
	check("nine fields, strong, noughts are mine: the computer begins", until("ply", 1, 20000) && num("rules") * 100 + num("level") * 10 + num("me") == 221, 1);
	busy = 1;
	tap(free_());
	check("  it thinks, the window alive", until("think", 1, 2000), 1);
	over(free_());                      /* a square free to the computer */
	check("  the pointer followed, no mark to come", num("hover") * 10 + num("think"), 801);
	shot("g4", wx, wy, ww, wh);
	keys("224 29 29u 224u");
	check("  my move taken back while it thinks", num("think") * 100 + num("ply") * 10 + num("can"), 11);
	busy = 0;
	tap(free_());
	check("  moved again: answered", until("ply", 3, 40000) && until("can", 1, 5000), 1);
	tap(free_());
	check("  once more", until("ply", 5, 40000) && until("can", 1, 5000), 1);
	say("cost: the strong computer's longest move %ld ms\n", num("ai_ms"));
	check("  no longer than 8 s", num("ai_ms") <= 8000, 1);
	btn2();
	check("«Сдаться»: lost, counted", num("phase") * 1000 + num("how") * 10 + num("winner") + num2("ai", 1) * 10000, 12200);
	frame_("g5");
	if (bad) goto end;

	/* 2) two here */
	new_game(1, 0, 1, 0);
	main_win();
	nine = 0;
	check("two here, 3 x 3: crosses begin", num("rules") * 10 + num("side"), 0);
	tap("a3"); tap("c1"); tap("c3");
	check("  the corners", moves_are("a3 c1 c3 "), 1);
	menu_pick(6);
	check("a draw offered by the noughts", num("offer"), 1);
	frame_("g6");
	click(440 + 206 - 100 + 46, 72 + 242 + 12);         /* Нет */
	wshot("w0", "Крестики-нолики");     /* its buttons gone with it */
	check("  «Нет»: the game goes on", num("offer") * 10 + num("phase"), -9);
	menu_pick(6);
	click(440 + 8 + 46, 72 + 242 + 12);                 /* Принять */
	check("  again, «Принять»: a draw by agreement", num("phase") * 1000 + num("how") * 10 + num("winner"), 2219);
	quit("Ctrl+W: ended");
	mv_setenv("TICTAC_FEN", "b2,a3,a2,c2,b3,b1,a1,c3");
	check("started again: two here (kept)", start(0) && num("opp") == 1, 1);
	new_game(1, 0, 1, 0);
	main_win();
	tap("c1");
	check("a full field: a draw", num("phase") * 1000 + num("how") * 10 + num("winner"), 2019);
	frame_("g7");
	quit("Ctrl+W: ended");

	/* 3) the other rules (TICTAC_FEN) */
	mv_setenv("TICTAC_FEN", "b2,a2,c2,c1,a3,b3");
	start(0);
	new_game(1, 0, 2, 0);
	main_win();
	tap("b2");
	check("vanishing: the square of the mark that goes is not free", num("ply") * 10 + num("why"), 60);
	frame_("g8");
	tap("a1");
	check("  the fourth cross", num("ply") * 10 + num("phase"), 71);
	tap("b2");
	check("  the first one's square is free now", num("ply") * 10 + num("phase"), 81);
	frame_("g9");
	btn1();
	btn1();
	check("  taken back, twice", num("ply"), 6);
	tap("a1"); tap("b2"); tap("a2");
	check("  three in a row of the last three", num("phase") * 1000 + num("how") * 10 + num("winner"), 2010);
	frame_("g10");
	quit("Ctrl+W: ended");
	mv_setenv("TICTAC_FEN", "a4,a2,c4,h1,d2,b4,d1,c1,i2,i4,g2,c6,i8,h4,d3,a7,a3,a9,a8,a5,b5,d6,b7,g4,a1,c2,h2,e4,a6,b8");
	start(0);
	new_game(1, 0, 3, 0);
	main_win();
	nine = 1;
	check("nine fields: the answer goes into the middle one", num("field") * 100 + num("ply"), 430);
	over("f4");
	shot("g11", wx, wy, ww, wh);
	tap("h8");
	check("  a click in another: no move, told why", num("ply") * 10 + num("why"), 301);
	frame_("g12");
	keys("82 82u");                     /* the arrows: the last move first; Right and Down to the field; Enter */
	check("  the keyboard's square: the last move's", num("cur"), 4);
	keys("79 79u 79 79u 79 79u"); keys("81 81u 81 81u 81 81u"); keys("40 40u");
	check("  into the middle field by the arrows", num("cur") * 100 + num("ply"), 4031);
	btn1();
	check("  taken back; not the moves before the start", num("ply") * 10 + (btn1(), num("ply")), 330);
	quit("Ctrl+W: ended");
	mv_setenv("TICTAC_FEN", "e5,f5,h6,d8,c6,g9,b9,f9,h8,d5,a5,b4,d2,b5,d6,a9,b7,f2,i6,i7,h3,e9,d9,b8,f4,g3,c7,h1,e1,e2,g6,a7,a3,a8,b6,e7,f1,g2");
	start(0);
	new_game(1, 0, 3, 0);
	main_win();
	tap("a6");
	check("three fields in a row: won", num("phase") * 1000 + num("how") * 10 + num("winner"), 2010);
	frame_("g13");
	keys("224 6 6u 224u");
	{
		static char t[600];
		int32_t n = mv_clip_get("text/plain;charset=utf-8", t, sizeof t - 1);
		t[n > 0 && n < 600 ? n : 0] = 0;
		check("Ctrl+C: the moves copied", !strncmp(t, "1. e5 f5 2. h6 ", 12) && strstr(t, " a6 1-0") != 0, 1);
	}
	say("cost: the longest redraw %ld ms, the mark under the pointer moved %ld ms\n", num("draw_ms"), num("hover_ms"));
	quit("Ctrl+W: ended");
	nine = 0;
	mv_setenv("TICTAC_FEN", 0);
	start(0);
	if (bad) goto end;

	/* 4) over the net */
	static char cd[2][8];
	new_game(2, 0, 1, 1);
	check("«Пригласить по сети»", win_of("Пригласить по сети", 420, 254), 1);
	ctl("go=1");
	joined();
	code_get(cd[0]);
	check("the bot joined: playing, crosses are mine", num("phase") * 100 + num("net") * 10 + num("me"), 110);
	static const char *const mine[3] = { "b2", "c3", "a1" };
	for (int k = 0; k < 3 && num("phase") == 1; k++) { until("ply", 2 * k, 20000); until("can", 1, 5000); tap(mine[k]); }
	check("  three in a row: won, counted", until("phase", 2, 20000) && until("counted", 1, 10000) && num("how") * 10 + num("winner") == 10 && num("mismatch") == 0 && num("broken") == 0, 1);
	check("  the score: one game", num2("vs", 0) * 10 + num2("vs", 1), 10);
	frame_("g14");
	ctl("go=2");
	check("the bot's rematch: offered", until("next", 1, 30000), 1);
	btn1();
	joined();
	code_get(cd[1]);
	check("  in it: noughts are mine", strcmp(cd[0], cd[1]) != 0 && until("ply", 1, 20000) && num("me") == 1, 1);
	check("  a draw offered with its move", num("offer"), 0);
	click(440 + 8 + 46, 72 + 242 + 12);
	check("  «Принять»: a draw, counted", until("phase", 2, 20000) && until("counted", 1, 10000) && num("how") == 22 && num("winner") == -1, 1);
	btn1();
	joined();
	check("my rematch, the bot in it: crosses are mine", num("me") * 10 + num("phase"), 1);
	btn1();
	check("«Ничья?»: goes with my move", num("my_offer") * 10 + num("ply"), 10);
	tap("b2");
	check("  the bot takes it", until("phase", 2, 20000) && until("counted", 1, 10000) && num("how") == 22, 1);
	btn1();
	joined();
	check("the next: the bot's wrong move: broken, no move of mine", until("broken", 1, 20000) && num("can") == 0, 1);
	frame_("g15");
	btn2();
	check("  given up: over, not counted", until("phase", 2, 20000) && num("how") == 20 && num("counted") == 0, 1);
	btn1();
	joined();
	tap("b2");
	check("the next: a draw claimed with a plain move: not honest, not counted", until("phase", 2, 20000) && num("how") == 23 && num("counted") == 0 && num("mismatch") == 1, 1);
	frame_("g16");
	btn1();
	joined();
	check("the last: the bot's first move", until("ply", 1, 20000) && until("can", 1, 5000), 1);
	ctl("refuse=bad");
	tap("b2");
	check("  my move refused by the server: the game stops, the board as it was", until("err", 1, 20000) && num("can") * 10 + num("ply") == 1, 1);
	btn2();
	check("  given up: lost, counted", until("phase", 2, 20000) && until("counted", 1, 10000) && num("how") == 20, 1);
	long sum = num2("vs", 0) * 10 + num2("vs", 1);
	check("  the score: a game each and two draws", sum, 11);
	if (bad) goto end;

	/* 5) the records, the about box, games.cfg */
	menu_pick(4);
	check("«Рекорды»: 440 x 225", win_of("Рекорды", 440, 225), 1);
	frame_("g17");
	keys("40 40u");
	for (int k = 0; k < 100 && __mv_wm_titled("Рекорды"); k++) quiet(20);
	main_win();
	keys("67 67u");                     /* F10, →: Справка */
	keys("79 79u"); keys("40 40u");
	check("«О программе»: 338 x 206", win_of("О программе", 338, 206), 1);
	keys("40 40u");
	for (int k = 0; k < 100 && __mv_wm_titled("О программе"); k++) quiet(20);
	main_win();
	quit("Ctrl+W: ended");
	cfg_lines();
	if (bad) goto end;

	/* 6) a game of «Мои партии» opened by another program */
	start(cd[0]);
	check("--open CODE: the first net game read again", until("phase", 2, 30000) && num("how") == 1 && num("ply") == 5, 1);
	check("  not counted again", num2("vs", 0) * 10 + num2("vs", 1), sum);
	quit("Ctrl+W: ended");
	start(0);                           /* О21.10: the waits of the net, with a game here on the table */
	netwait("tictac");
	quit("Ctrl+W: ended");
	start(cd[0]);                       /* the same with a net game there */
	until("phase", 2, 30000);
	settled();
	netwait("tictac");
	quit("Ctrl+W: ended");
	net_frames();
end:
	if (bad && app > 0 && __mv_alive(app)) { dump_get(); say("%s\n", dmp); shot("bad", 0, 0, 800, 600); mv_task_kill(app); }
	say("O21TICTAC END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_net_quit();
	__mv_fs_quit();
	return 0;
}
