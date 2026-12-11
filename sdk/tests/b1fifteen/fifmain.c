/* Б1.8 b1fifteen: Fifteen.mvx («Пятнашки», sketch docs/sketches/b18-games.png F, G) on the fonts' disk in Russian,
 * a games.cfg of another game's line. The game is played here too (fifcore.c built in): every dump = this copy's.
 * FIFTEEN_ORDER the sketch F order (4 x 4), FIFTEEN_SEED, FIFTEEN_TIME_CAP 7, FIFTEEN_NOW 2026-12-11.
 *   the sketch F order (f1); a click on 12 (one tile), on 5 (two in a row), on a tile off the hole's lines and on a
 *   gap: nothing; the arrows (f2); «3 × 3»: a new game, the window smaller (f3); «5 × 5» (f4); Ctrl+W: games.cfg
 *   (size 5); again with a 3 x 3 order two moves from solved: ← ← after the cap: solved, a record (f5); the menu over it
 *   (f6); «Рекорды…» (f7); «Новая» clicked: a new game; Ctrl+W: games.cfg (CFG lines: ref/games.cfg).
 * Frames: fifcheck.py against ref/ (cropped by FIFSHOT x y w h). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"
#include "../../apps/fifteen/fifcore.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
int __mv_wm_titled(const char *t);
int __mv_wm_title_rect(const char *t, int32_t r[4]);
int __mv_wm_menu_open(void);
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
	for (int k = 0; k < 300; k++) {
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
	say("FIFSHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static void away(void) { point(wx + ww / 2, wy + wh + 30 < 600 ? wy + wh + 30 : 599, 0); }
static void menu_pick(int down)
{
	keys("67 67u");
	char b[200];
	int n = 0;
	for (int k = 0; k < down; k++) n += snprintf(b + n, sizeof b - (size_t)n, "81 81u ");
	snprintf(b + n, sizeof b - (size_t)n, "40 40u");
	keys(b);
}

/* the dump: "n=4 state=0 moves=0 time=0 record=0 sound=1 tiles=1,2,..." */
static char dmp[400];
static void dump_get(void)
{
	for (int k = 0; k < 40; k++) {
		int32_t fd = mv_open("/disk/fif.dump", MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, dmp + 1, sizeof dmp - 2);
		if (fd >= 0) mv_close(fd);
		dmp[0] = ' ';
		dmp[n > 0 ? n + 1 : 1] = 0;
		if (n > 0 && dmp[n] == '\n') return;
		quiet(25);
	}
}
static long num(const char *key)
{
	char k[24];
	snprintf(k, sizeof k, " %s=", key);
	dump_get();
	const char *p = strstr(dmp, k);
	long v = -999;
	if (p) sscanf(p + strlen(k), "%ld", &v);
	return v;
}
static struct fifteen K;                /* the game, played here too */
static int same(void)
{
	char want[120];
	int n = snprintf(want, sizeof want, "tiles=");
	for (int i = 0; i < K.n * K.n; i++) n += snprintf(want + n, sizeof want - (size_t)n, "%s%d", i ? "," : "", K.t[i]);
	dump_get();
	const char *p = strstr(dmp, "tiles=");
	if (!p || strncmp(p, want, (size_t)n) || num("moves") != K.moves || num("n") != K.n) { say("  want %s moves %ld, got %s", want, (long)K.moves, dmp + 1); return 0; }
	return 1;
}
static void wait_moves(long m) { for (int k = 0; k < 60 && num("moves") != m; k++) quiet(50); }

/* the box's places (as fifteen.c) */
static int ts_of(int n) { return n == 3 ? 88 : n == 4 ? 72 : 60; }
static void click_at(int x, int y) { point(x, y, 1); point(x, y, 0); quiet(100); }
static void click_cell(int i)
{
	int ts = ts_of(K.n), c = i % K.n, r = i / K.n;
	click_at(wx + 1 + 15 + 4 + c * (ts + 4) + ts / 2, wy + 25 + 44 + 4 + r * (ts + 4) + ts / 2);
}
static int cw_of(int n) { int ts = ts_of(n); return n * ts + (n + 1) * 4 + 30; }
static int ch_of(int n) { int ts = ts_of(n); return 44 + n * ts + (n + 1) * 4 + 16 + 24; }
static char cfgtext[1000];
static void cfg_lines(int print)
{
	int32_t fd = mv_open("/disk/System/Settings/games.cfg", MV_O_RDONLY, 0), n = 0;
	if (fd >= 0) { n = mv_read(fd, cfgtext, sizeof cfgtext - 1); mv_close(fd); }
	cfgtext[n > 0 ? n : 0] = 0;
	static char t[1000];
	memcpy(t, cfgtext, sizeof t);
	for (char *p = t, *e; print && *p; p = e + 1) {
		if (!(e = strchr(p, '\n'))) break;
		*e = 0;
		say("CFG %s\n", p);
	}
}
static void close_app(void)
{
	keys("224 26 26u 224u");                            /* Ctrl+W */
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);

	mv_setenv("FIFTEEN_DUMP", "/disk/fif.dump");
	mv_setenv("FIFTEEN_SEED", "5");
	mv_setenv("FIFTEEN_TIME_CAP", "7");
	mv_setenv("FIFTEEN_NOW", "1797012084");
	static const uint8_t F4[16] = { 1, 2, 3, 4, 5, 6, 12, 7, 9, 10, 0, 8, 13, 14, 11, 15 };   /* the sketch F */
	char hex[60];
	for (int i = 0; i < 16; i++) snprintf(hex + 2 * i, 3, "%02x", F4[i]);
	mv_setenv("FIFTEEN_ORDER", hex);
	const char *pre = "mines.level = 1\n";
	int32_t fd = mv_open("/disk/System/Settings/games.cfg", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, pre, (uint32_t)strlen(pre)); mv_close(fd); }

	const char *av[] = { "Fifteen.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Fifteen.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	uint64_t t0 = mv_time_us();
	app = mv_exec(&x);
	int came = win_of("Пятнашки", cw_of(4), ch_of(4));
	say("cost: Fifteen.mvx started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("Fifteen.mvx starts: «Пятнашки», 4 x 4 (338 x 392)", came, 1);
	if (!came) goto end;
	ff_set(&K, 4, F4);
	check("  the sketch F order, ready", same() && num("state") == FF_READY, 1);
	away();
	shot("f1", wx, wy, ww, wh);

	/* 1) the mouse */
	click_cell(6);                                      /* 12: down into the hole */
	ff_slide(&K, 6);
	wait_moves(1);
	check("a click on 12: down, a move, playing", same() && num("state") == FF_PLAY, 1);
	click_cell(4);                                      /* 5: 5 and 6 to the right */
	ff_slide(&K, 4);
	wait_moves(3);
	check("a click on 5: two tiles shifted (3 moves)", same(), 1);
	click_cell(15);                                     /* off the hole's row and column */
	quiet(200);
	check("  a tile off the hole's lines: nothing", same(), 1);
	{
		int ts = ts_of(4);
		click_at(wx + 1 + 15 + 4 + ts + 2, wy + 25 + 44 + 4 + ts / 2);   /* the gap between 0 and 1: nothing */
		quiet(200);
		check("  a gap between tiles: nothing", same(), 1);
	}
	/* 2) the arrows */
	keys("79 79u");                                     /* →: the left of the hole (none: the hole at 4) */
	quiet(200);
	check("→ at the left edge: nothing", same(), 1);
	keys("82 82u");                                     /* ↑: the one below up */
	ff_key(&K, FF_UP);
	wait_moves(4);
	check("↑: the one below up", same(), 1);
	keys("80 80u");                                     /* ←: the right one left */
	ff_key(&K, FF_LEFT);
	wait_moves(5);
	check("←: the right one left", same(), 1);
	keys("81 81u");                                     /* ↓ */
	ff_key(&K, FF_DOWN);
	wait_moves(6);
	check("↓: the one above down", same(), 1);
	away();
	shot("f2", wx, wy, ww, wh);

	/* 3) the sizes */
	menu_pick(1);                                       /* Новая, 3 × 3 */
	check("«3 × 3»: a new game, the window 310 x 364", win_of("Пятнашки", cw_of(3), ch_of(3)) && num("n") == 3 && num("moves") == 0, 1);
	away();
	shot("f3", wx, wy, ww, wh);
	menu_pick(3);                                       /* Новая, 3, 4, 5 */
	check("«5 × 5»: a new game, the window 354 x 408", win_of("Пятнашки", cw_of(5), ch_of(5)) && num("n") == 5 && num("moves") == 0, 1);
	away();
	shot("f4", wx, wy, ww, wh);
	close_app();
	check("Ctrl+W: the program ended", __mv_alive(app), 0);
	cfg_lines(0);
	check("  games.cfg: the other game's line kept, size 5, no record", strstr(cfgtext, "mines.level = 1\n") && strstr(cfgtext, "fifteen.size = 5\n")
	      && !strstr(cfgtext, "fifteen.best"), 1);

	/* 4) two moves from solved */
	static const uint8_t F3[9] = { 1, 2, 3, 4, 5, 6, 0, 7, 8 };
	for (int i = 0; i < 9; i++) snprintf(hex + 2 * i, 3, "%02x", F3[i]);
	mv_setenv("FIFTEEN_ORDER", hex);
	app = mv_exec(&x);
	ff_set(&K, 3, F3);
	check("again: 3 x 3 by the order (not the saved 5)", win_of("Пятнашки", cw_of(3), ch_of(3)) && (settled(), same()), 1);
	keys("80 80u");
	ff_key(&K, FF_LEFT);
	wait_moves(1);
	check("←: 7 home", same() && num("state") == FF_PLAY, 1);
	quiet(8000);                                        /* past the cap: 0:07 */
	keys("80 80u");
	ff_key(&K, FF_LEFT);
	for (int k = 0; k < 60 && num("state") != FF_WON; k++) quiet(50);
	check("←: solved, 2 moves, 0:07, a record", same() && num("state") == FF_WON && num("time") == 7 && num("record") == 1, 1);
	keys("80 80u");
	quiet(200);
	check("  solved: the arrows move nothing", same(), 1);
	cfg_lines(0);
	check("  games.cfg written at the win: 3 x 3, 2 moves, 7 s", strstr(cfgtext, "fifteen.best3 = 2 7 20261211\n") != 0, 1);
	away();
	shot("f5", wx, wy, ww, wh);
	keys("67 67u");
	check("F10: the menu", __mv_wm_menu_open(), 1);
	shot("f6", 0, 0, wx + ww + 40 < 800 ? wx + ww + 40 : 800, wy + wh);
	keys("41 41u");
	menu_pick(4);                                       /* Новая, 3, 4, 5, Рекорды */
	check("«Рекорды…»: its dialog", win_of("Рекорды", 360, 142), 1);
	shot("f7", wx, wy, ww, wh);
	keys("40 40u");
	for (int k = 0; k < 100 && __mv_wm_titled("Рекорды"); k++) quiet(20);
	check("  Enter: closed", __mv_wm_titled("Рекорды"), 0);
	win_of("Пятнашки", cw_of(3), ch_of(3));
	click_at(wx + 1 + cw_of(3) - 16 - 38, wy + 25 + 8 + 12);   /* «Новая» */
	for (int k = 0; k < 60 && num("state") != FF_READY; k++) quiet(50);
	ff_new(&K, 3, 5);
	check("«Новая»: a new game by the seed, ready", num("state") == FF_READY && num("moves") == 0 && same(), 1);
	close_app();
	check("Ctrl+W: ended", __mv_alive(app), 0);
	cfg_lines(1);
end:
	say("B1FIFTEEN END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	return 0;
}
