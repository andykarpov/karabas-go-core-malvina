/* О21.2 o21ships: Ships.mvx («Морской бой», sketch docs/sketches/o21-games.png B, C, F, A, D, E) in Russian on the
 * fonts' disk with the net task and the emulator's ESP8266 (simnet), against tests/o21games/fakesrv.py on the PC
 * (FAKESRV_SEED: the codes the same) and shipbot (the other player of the net game, built from shipcore.c and
 * mgnet.c: it joins when this test says "go"). SHIPS_SEED 3: the fleets known here (shipcore.c built in);
 * SHIPS_FAST: no pause before the computer's shot; SHIPS_NOW: the time «Мои партии» show; SHIPS_DUMP: the state after every change.
 *   1) the computer: the four-decker dragged from the list (s1: in hand over the sea), «Случайно», «Готово»; a miss, the
 *      computer's shots; every ship of the computer's fleet hit (s2: half of it), won (s3);
 *   2) F2: «Новая игра» (s4); «Человек за этим компьютером»: the curtain (s5), both fleets, a shot;
 *   3) F2: «По сети — пригласить»: its code (s6); the bot joins; «Случайно», «Готово»: the note, the hash; a miss, the
 *      bot's shots answered; its fleet hit: won, its fleet opened and checked: honest (s7);
 *   4) F5: «Мои партии» (s8); Ctrl+W: games.cfg (the token as <token>).
 * Frames: shipcheck.py against ref/ (cropped by SHIPSHOT x y w h). */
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
#include "../../apps/ships/shipcore.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_net_start(void);
mv_err_t __mv_net_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
int __mv_wm_titled(const char *t);
int __mv_wm_title_rect(const char *t, int32_t r[4]);
static int bad;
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
static mv_tid_t app;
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
	say("SHIPSHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
/* the main window's content point */
static int MX, MY;
static void at(int x, int y, int b) { point(MX + x, MY + y, b); }
static void settled(void);
static void click(int x, int y) { at(x, y, 1); at(x, y, 0); quiet(60); settled(); }
static int win_of(const char *t, int w, int h);
static void main_win(void)              /* the title names the net opponent: the bots' */
{
	for (int k = 0; k < 300; k++) {
		if (win_once("Морской бой", 598, 444) || win_once("Морской бой — Петя", 598, 444) || win_once("Морской бой — Маша", 598, 444)) break;
		quiet(20);
	}
	MX = wx + 1; MY = wy + 25;
}

static char dmp[2400];
static void dump_get(void)
{
	for (int k = 0; k < 40; k++) {
		int32_t fd = mv_open("/disk/ships.dump", MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, dmp + 1, sizeof dmp - 2);
		if (fd >= 0) mv_close(fd);
		dmp[0] = ' ';
		dmp[n > 0 ? n + 1 : 1] = 0;
		if (strstr(dmp, "fleet=")) return;
		quiet(25);
	}
}
static long num2(const char *key, int second)
{
	char k[24];
	snprintf(k, sizeof k, " %s=", key);
	dump_get();
	const char *p = strstr(dmp, k);
	long a = -999, b = -999;
	if (p) sscanf(p + strlen(k), "%ld,%ld", &a, &b);
	return second ? b : a;
}
static long num(const char *key) { return num2(key, 0); }
static int wait_num(const char *key, long v, int ms) { for (int k = 0; k < ms / 50 && num(key) != v; k++) quiet(50); return num(key) == v; }
static int fleet_is(const struct sh_fleet *f)
{
	char t[SH_FLEETTXT];
	sh_fleet_text(f, t);
	dump_get();
	const char *p = strstr(dmp, "fleet=");
	if (!p || strncmp(p + 6, t, strlen(t))) say("  fleet: %.48s, shipcore's %s\n", p ? p + 6 : "-", t);
	return p && !strncmp(p + 6, t, strlen(t));
}

/* the control port of fakesrv: a GET through the emulator's ESP8266 */
static uint32_t srv_ip, srv_port;
static char ctl_body[400];
static const char *ctl(const char *q)    /* the reply's body */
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
static void dump_code(char out[8])
{
	dump_get();
	const char *p = strstr(dmp, " code=");
	out[0] = 0;
	if (p) sscanf(p + 6, "%7s", out);
}
static void new_game_as(int radio)      /* F2, a radio of «Новая игра», Играть */
{
	keys("59 59u");
	win_of("Новая игра", 400, 326);
	int y = wy + 25 + 40 + 32 * radio + 9;
	point(wx + 1 + 30, y, 1); point(wx + 1 + 30, y, 0);
	point(wx + 1 + 400 - 110 + 48, wy + 25 + 326 - 40 + 12, 1); point(wx + 1 + 400 - 110 + 48, wy + 25 + 326 - 40 + 12, 0);
}
static void paste_code(const char *c)   /* into the join dialog's field: the clipboard, Ctrl+V */
{
	mv_clip_put("text/plain;charset=utf-8", c, (uint32_t)strlen(c));
	point(wx + 1 + 120, wy + 25 + 54, 1); point(wx + 1 + 120, wy + 25 + 54, 0);
	keys("224 25 25u 224u");
}
static int e_up(void) { struct mv_net_status s = { .size = sizeof s }; mv_net_status(&s); return (s.modules & 1) && (s.joined & 1); }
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
		say("CFG %s\n", strncmp(p, "net.token = ", 12) ? p : strlen(p) == 44 ? "net.token = <token>" : "net.token = WRONG");
	}
}
/* a shot at the opponent's sea, waited for: its answer in the dump */
static void fire(int cell, int net)
{
	long before = num("shots");
	click(320 + cell % 10 * 22 + 11, 90 + cell / 10 * 22 + 11);
	for (int k = 0; k < (net ? 600 : 100) && (num("shots") == before || num("inflight") || num("pend") >= 0); k++) quiet(50);
}
/* the pointer over the opponent's sea and back to the cell: the sight goes with it, the window is not drawn anew (the frame
 * after it shows what the steps left) */
static void sight(int back_to)
{
	settled();
	long d = num("draws");
	for (int c = 0; c < 100; c += 13) at(320 + c % 10 * 22 + 11, 90 + c / 10 * 22 + 11, 0);
	settled();
	check("the pointer over the sea: the sight under it", num("hover"), 91);
	at(320 + back_to % 10 * 22 + 11, 90 + back_to / 10 * 22 + 11, 0);
	settled();
	check("  the window not drawn anew", num("draws") - d, 0);
	say("cost: the sight moved, at most %ld ms\n", num("hover_ms"));
}

#define NW_INVITE new_game_as(2)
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
	ctl("clock=1797012084");                            /* 2026-12-11 18:01:24 */
	mv_clock_set(1797012084);
	snprintf(b, sizeof b, "http://127.0.0.1:%lu/api/malvina/game/", port);
	mv_setenv("SHIPS_SERVER", b);
	mv_setenv("SHIPS_DUMP", "/disk/ships.dump");
	mv_setenv("SHIPS_SEED", "3");
	mv_setenv("SHIPS_FAST", "1");
	mv_setenv("SHIPS_NOW", "1797012084");   /* «обновлено 18:01» whatever the host's speed */
	const char *pre = "# own\nmines.level = 1\n";
	fd = mv_open("/disk/System/Settings/games.cfg", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, pre, (uint32_t)strlen(pre)); mv_close(fd); }

	const char *av[] = { "Ships.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Ships.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	uint64_t t0 = mv_time_us();
	app = mv_exec(&x);
	int came = win_of("Морской бой", 598, 444);
	say("cost: Ships.mvx started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("Ships.mvx starts: «Морской бой», 598 x 444", came, 1);
	if (!came) goto end;
	MX = wx + 1; MY = wy + 25;
	settled();
	check("  placing against the computer, normal, a hit shoots again", num("phase") * 1000 + num("opp") * 100 + num("level") * 10 + num("rules"), 1012);

	/* 1) the computer */
	uint32_t rng;
	sh_rand_seed(&rng, 3);
	static struct sh_fleet mine, ai, bot;
	at(324 + 20, 82 + 9, 0);
	at(324 + 20, 82 + 9, 1);                            /* the four-decker from the list */
	settled();
	long placed = num("draws");
	at(40 + 2 * 22 + 11, 90 + 3 * 22 + 11, 1);          /* over (2, 3) */
	at(40 + 4 * 22 + 11, 90 + 5 * 22 + 11, 1);          /* over (4, 5): in hand */
	settled();
	check("a ship carried over the sea: the window not drawn anew", num("draws") - placed, 0);
	shot("s1", wx, wy, ww, wh);
	at(40 + 4 * 22 + 11, 90 + 5 * 22 + 11, 0);
	settled();
	dump_get();
	check("the four-decker dragged to (4, 5), across", strstr(dmp, "fleet=45h") != 0, 1);
	click(324 + 60, 214 + 12);                          /* Случайно */
	sh_random(&mine, SH_AGAIN, &rng);
	check("«Случайно»: the fleet as shipcore's", fleet_is(&mine), 1);
	click(324 + 120, 250 + 12);                         /* Готово */
	sh_random(&ai, SH_AGAIN, &rng);
	check("«Готово»: playing", wait_num("phase", 2, 3000) && num("state") == SH_PLAY, 1);
	int miss = 0;
	while (sh_ship_at(&ai, miss) >= 0) miss++;
	fire(miss, 0);
	for (int k = 0; k < 100 && num("turn") != 0; k++) quiet(50);
	check("a miss: the computer shot till its miss, my turn again", num("shots") == 1 && num2("shots", 1) >= 1 && num("turn") == 0, 1);
	int fired = 0, fired_at = 0;
	for (int s = 0; s < SH_SHIPS; s++) {
		for (int i = 0; i < sh_len[s]; i++) {
			int c = (ai.s[s].r + (ai.s[s].v ? i : 0)) * SH_N + ai.s[s].c + (ai.s[s].v ? 0 : i);
			fire(c, 0);
			fired_at = c;
			fired++;
		}
		if (s == 3) { check("half the fleet: 4 ships killed, still my turn", num("killed") * 10 + num("turn"), 40); sight(fired_at); shot("s2", wx, wy, ww, wh); }
	}
	check("every ship hit: won, 21 shots", num("phase") * 1000 + num("winner") * 100 + num("shots"), 4021);
	point(wx + ww / 2, wy + wh + 20, 0);
	shot("s3", wx, wy, ww, wh);

	/* 2) F2: the dialog; a person here */
	keys("59 59u");
	check("F2: «Новая игра», 400 x 326", win_of("Новая игра", 400, 326), 1);
	shot("s4", wx, wy, ww, wh);
	point(wx + 1 + 30, wy + 25 + 40 + 32 + 9, 1); point(wx + 1 + 30, wy + 25 + 40 + 32 + 9, 0);
	point(wx + 1 + 400 - 110 + 48, wy + 25 + 326 - 40 + 12, 1); point(wx + 1 + 400 - 110 + 48, wy + 25 + 326 - 40 + 12, 0);
	for (int k = 0; k < 100 && __mv_wm_titled("Новая игра"); k++) quiet(20);
	main_win();
	check("«Человек за этим компьютером»: the curtain", wait_num("phase", 3, 3000) && num("opp") == 1, 1);
	shot("s5", wx, wy, ww, wh);
	keys("44 44u");
	check("  Space: Player 1 places", num("phase") * 10 + num("placing"), 10);
	click(324 + 60, 214 + 12); click(324 + 120, 250 + 12);
	check("  placed: the curtain for Player 2", num("phase"), 3);
	keys("44 44u");
	check("  Space: Player 2 places", num("phase") * 10 + num("placing"), 11);
	click(324 + 60, 214 + 12); click(324 + 120, 250 + 12);
	check("  placed: the curtain, playing", num("phase") * 10 + num("state"), 30 + SH_PLAY);
	keys("44 44u");
	check("  Space: Player 1's turn, its sea", num("phase") * 10 + num("view"), 20);
	fire(0, 0);
	check("  a shot", num("shots"), 1);
	for (int c = 1; c < 100 && num("phase") == 2; c++) fire(c, 0);
	check("  shots till a miss: the curtain", num("phase"), 3);
	long parts = num("parts");
	at(320 + 5 * 22 + 11, 90 + 5 * 22 + 11, 0);         /* the sight was on the cell shot at: no sea over the curtain */
	settled();
	check("  the pointer moved: no sea drawn over it", num("parts") - parts, 0);

	/* 3) F2: invite over the net; the bot joins; won */
	keys("59 59u");
	win_of("Новая игра", 400, 326);
	point(wx + 1 + 30, wy + 25 + 40 + 64 + 9, 1); point(wx + 1 + 30, wy + 25 + 40 + 64 + 9, 0);
	point(wx + 1 + 400 - 110 + 48, wy + 25 + 326 - 40 + 12, 1); point(wx + 1 + 400 - 110 + 48, wy + 25 + 326 - 40 + 12, 0);
	check("«Пригласить по сети»: its code, 420 x 254", win_of("Пригласить по сети", 420, 254), 1);
	wait_num("opp", 2, 20000);
	check("  the game made on the server: placing, waiting", num("phase") * 10 + num("opp") + (strstr(dmp, "code=") && !strstr(dmp, "code= ")) * 100, 100 + 10 + 2);
	shot("s6", wx, wy, ww, wh);
	ctl("go=1");                                        /* the first bot joins */
	int gone = 0;
	for (int k = 0; k < 600 && !(gone = !__mv_wm_titled("Пригласить по сети")); k++) quiet(50);
	check("  the bot joined: the dialog closed", gone, 1);
	main_win();
	click(324 + 60, 214 + 12);
	click(324 + 120, 250 + 12);
	sh_rand_seed(&rng, 5);
	sh_random(&bot, SH_AGAIN, &rng);
	for (int k = 0; k < 600 && !(num("state") == SH_PLAY && num("turn") == 0 && num("inflight") == 0); k++) quiet(50);
	check("«Готово»: the note, both hashes: playing, my turn", num("phase") * 10 + num("state"), 20 + SH_PLAY);
	miss = 0;
	while (sh_ship_at(&bot, miss) >= 0) miss++;
	fire(miss, 1);
	for (int k = 0; k < 600 && !(num("turn") == 0 && num("pend") < 0 && num("inflight") == 0 && num2("shots", 1) >= 1); k++) quiet(50);
	check("a miss: the bot shot, answered here; my turn again", num("turn") == 0 && num2("shots", 1) >= 1, 1);
	for (int s = 0; s < SH_SHIPS; s++)
		for (int i = 0; i < sh_len[s]; i++) fire((bot.s[s].r + (bot.s[s].v ? i : 0)) * SH_N + bot.s[s].c + (bot.s[s].v ? 0 : i), 1);
	for (int k = 0; k < 600 && num2("check", 1) != SH_V_OK; k++) quiet(50);
	check("every ship of the bot hit: won, its fleet opened: honest", num("phase") * 1000 + num("winner") * 100 + num2("check", 1), 4000 + SH_V_OK);
	for (int k = 0; k < 600 && num("inflight"); k++) quiet(50);   /* my open taken */
	point(wx + ww / 2, wy + wh + 20, 0);
	shot("s7", wx, wy, ww, wh);

	/* 4) «Мои партии» */
	mv_clock_set(1797012084);
	keys("62 62u");
	check("F5: «Мои партии», 680 x 400", win_of("Мои партии", 680, 400), 1);
	shot("s8", wx, wy, ww, wh);
	keys("41 41u");
	for (int k = 0; k < 100 && __mv_wm_titled("Мои партии"); k++) quiet(20);
	check("  Esc: closed", __mv_wm_titled("Мои партии"), 0);
	keys("224 26 26u 224u");                            /* Ctrl+W */
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
	check("Ctrl+W: the program ended", __mv_alive(app), 0);
	cfg_lines();
	check("  the other game's line kept, ships.* and net.* written",
	      strstr(cfgtext, "mines.level = 1") && strstr(cfgtext, "ships.level = 1") && strstr(cfgtext, "net.token = "), 1);
	(void)fired;
	char code1[8] = "CUU-LYF", code2[8] = "";

	/* 5) again: a wrong code, cancelled: the computer's game goes on */
	app = mv_exec(&x);
	check("started again: placing against the computer", win_of("Морской бой", 598, 444) && (settled(), num("opp") * 10 + num("phase")) == 1, 1);
	main_win();
	new_game_as(3);
	check("«По сети — войти по коду»: its dialog, 400 x 190", win_of("Войти по коду", 400, 190), 1);
	paste_code("ZZZ-ZZZ");
	keys("41 41u");                                     /* Esc */
	for (int k = 0; k < 100 && __mv_wm_titled("Войти по коду"); k++) quiet(20);
	main_win();
	check("  no such game, Esc: still the computer's game, placing", num("opp") * 10 + num("phase"), 1);
	click(324 + 60, 214 + 12);
	for (int k = 6; k < SH_SHIPS; k++) {                /* a click turns a ship: one of one cell stays a right one */
		dump_get();
		const char *p = strstr(dmp, "fleet=");
		if (p) click(40 + 22 * (p[6 + 4 * k] - '0') + 11, 90 + 22 * (p[7 + 4 * k] - '0') + 11);
	}
	click(324 + 120, 250 + 12);
	check("  «Случайно», the ships of one cell clicked, «Готово»: playing", num("phase"), 2);
	sh_rand_seed(&rng, 3);
	sh_random(&mine, SH_AGAIN, &rng);
	sh_random(&ai, SH_AGAIN, &rng);
	for (miss = 0; sh_ship_at(&ai, miss) >= 0; miss++) { }
	fire(miss, 0);
	for (int k = 0; k < 100 && num("turn") != 0; k++) quiet(50);
	check("  a miss: the computer shoots (opp not left at a net value)", num2("shots", 1) >= 1 && num("turn") == 0, 1);

	/* 6) the bot invites; its code pasted, checked on the server; joined; the bot aims: lost */
	ctl("go=2");
	const char *wc = "";
	for (int k = 0; k < 200 && strlen(wc = ctl("waiting=ships")) < 6; k++) quiet(50);
	char bc[8];
	snprintf(bc, sizeof bc, "%.3s-%.3s", wc, wc + 3);
	check("the bot's game waits", strlen(wc) >= 6, 1);
	new_game_as(3);
	win_of("Войти по коду", 400, 190);
	paste_code(bc);
	quiet(500);
	settled();
	shot("s9", wx, wy, ww, wh);
	keys("40 40u");                                     /* Enter: Войти */
	for (int k = 0; k < 200 && __mv_wm_titled("Войти по коду"); k++) quiet(50);
	main_win();
	check("  joined: placing, the second side", wait_num("phase", 1, 5000) && num("opp") == 3 && num("view") == 1, 1);
	dump_code(code2);
	click(324 + 60, 214 + 12); click(324 + 120, 250 + 12);
	for (int k = 0; k < 2400 && !(num("phase") == 4 && num2("check", 0) == SH_V_OK); k++) quiet(50);   /* 20 answers: ~1 s each */
	check("the bot hit every ship: lost, its fleet opened: honest", num("phase") * 1000 + num("winner") * 100 + num2("check", 0), 4000 + SH_V_OK);
	check("  20 shots of the bot (side 0), none of mine", num("shots") * 100 + num2("shots", 1), 2000);
	keys("224 26 26u 224u");
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
	check("  Ctrl+W: ended", __mv_alive(app), 0);

	/* 7) again: «Мои партии», the lost game opened: the fleet from the note on the server */
	app = mv_exec(&x);
	main_win();
	settled();
	mv_clock_set(1797012084);
	keys("62 62u");
	check("F5: «Мои партии»", win_of("Мои партии", 680, 400), 1);
	int row = strcmp(code2, code1) < 0 ? 0 : 1;         /* both ended at the same time: by the code */
	point(wx + 1 + 200, wy + 25 + 44 + 22 + 10 + 20 * row, 1); point(wx + 1 + 200, wy + 25 + 44 + 22 + 10 + 20 * row, 0);
	point(wx + 1 + 680 - 116 + 50, wy + 25 + 400 - 46 + 12, 1); point(wx + 1 + 680 - 116 + 50, wy + 25 + 400 - 46 + 12, 0);
	for (int k = 0; k < 200 && __mv_wm_titled("Мои партии"); k++) quiet(50);
	main_win();
	char c3[8];
	for (int k = 0; k < 200 && num("phase") != 4; k++) quiet(50);
	dump_code(c3);
	check("«Открыть»: that game, over, lost, the second side, its fleet as placed", !strcmp(c3, code2) && num("phase") * 100 + num("winner") * 10 + num("view") == 401 && num2("check", 0) == SH_V_OK, 1);
	point(wx + ww / 2, wy + wh + 20, 0);
	shot("s10", wx, wy, ww, wh);

	/* 8) a code of another game (Durak, another player's): told, not joined (Enter does nothing) */
	const char *dc = ctl("mkgame=durak&r=podkidnoy,36");
	char dcode[8];
	snprintf(dcode, sizeof dcode, "%.7s", dc);         /* "K7Q-42M" */
	check("a Durak game on the server", strlen(dc) >= 7 && dc[3] == '-', 1);
	main_win();
	new_game_as(3);
	check("«По сети — войти по коду» again", win_of("Войти по коду", 400, 190), 1);
	paste_code(dcode);
	quiet(500);
	keys("40 40u");                                     /* Enter: no join */
	quiet(300);
	check("  the Durak code: the dialog stays", __mv_wm_titled("Войти по коду") != 0, 1);
	keys("41 41u");
	for (int k = 0; k < 100 && __mv_wm_titled("Войти по коду"); k++) quiet(20);
	main_win();
	settled();
	check("  Esc: still the reopened game", num("opp") * 10 + num("phase"), 44);
	keys("224 26 26u 224u");
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
	check("  Ctrl+W: ended", __mv_alive(app), 0);
	{	/* О21.10: the waits of the net, with a game here on the table */
		static const char *nv[2];
		nv[0] = "Ships.mvx";
		struct mv_exec nx = { sizeof nx, "/disk/Programs/Ships.mvx", nv, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
		mv_unlink("/disk/ships.dump");
		app = mv_exec(&nx);
		main_win();
		settled();
		netwait("ships");
		keys("224 26 26u 224u");
		for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
		check("  Ctrl+W: ended", __mv_alive(app), 0);
	}
end:
	say("O21SHIPS END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_net_quit();
	__mv_fs_quit();
	return 0;
}
