/* Б1.8 b1mines: Mines.mvx («Сапёр», sketch docs/sketches/b18-games.png A-C) on the fonts' disk in Russian; a games.cfg
 * of another game's line, an own size too tall (24 x 25, 90: kept as 24 x 20) and its record (6:02). MINES_SEED 7: the fields known here
 * (minecore.c built in, the same seeds); MINES_TIME_CAP 7: the clock stops at 0:07 (the frames as the references);
 * MINES_NOW: 2026-12-11; MINES_DUMP: the state after every change.
 *   Новичок 300 x 306: the first click (the area), a flag by the right button, the mouse over a cell (m1); the clock
 *   ticks; a wrong flag, a mine opened: lost (m2); F2: a new one; the keyboard: the arrows, F, Space; the mouse over
 *   all the safe cells: won at 0:07, a record (m3); a chord by the middle button; F10: the menu (m4); «Рекорды…» (m5);
 *   «Свой размер…» (m6): Играть: 24 x 20 of 20 px cells, 508 x 490 (m7); «Профи»: 30 x 16, 748 x 474, on the screen;
 *   «Звук» off; Ctrl+W: games.cfg (CFG lines: ref/games.cfg, the other game's line kept); again: «Профи».
 * Frames: minecheck.py against ref/ (cropped by MINESHOT x y w h). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"
#include "../../apps/mines/minecore.h"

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
static int wx, wy, ww, wh;              /* the window found: outer */
static int win_once(const char *t, int w, int h)
{
	int32_t r[4];
	if (!__mv_wm_title_rect(t, r) || r[2] != w + 2 || r[3] != h + 26) return 0;
	wx = r[0]; wy = r[1]; ww = r[2]; wh = r[3];
	return 1;
}
static int win_of(const char *t, int w, int h)  /* the window titled t, its content w x h, within 3 s, staying 100 ms */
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
static void settled(void)               /* the program idle (its time not growing for 300 ms) */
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
	say("MINESHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}

/* the dump: "level=… size=c,r,n state=… opened=… left=… time=… record=… sound=… cell=…\n" and the rows */
static char dmp[MC_CELLS + 400];
static void dump_get(void)
{
	for (int k = 0; k < 40; k++) {
		int32_t fd = mv_open("/disk/mines.dump", MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, dmp + 1, sizeof dmp - 2);
		if (fd >= 0) mv_close(fd);
		dmp[0] = ' ';
		dmp[n > 0 ? n + 1 : 1] = 0;
		if (strstr(dmp, " cell=")) return;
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
static const char *row(int r)           /* the dump's row r */
{
	static char b[MC_COLS_MAX + 1];
	dump_get();
	const char *p = strchr(dmp, '\n');
	for (int k = 0; p && k < r; k++) p = strchr(p + 1, '\n');
	b[0] = 0;
	if (!p) return b;
	int n = 0;
	for (p++; *p && *p != '\n' && n < MC_COLS_MAX; p++) b[n++] = *p;
	b[n] = 0;
	return b;
}
static int dump_cell(int c, int r) { return row(r)[c]; }

/* the window's cells */
static int fcols, fcell, ffx;
static void field(int cols, int cell, int cw) { fcols = cols; fcell = cell; ffx = (cw - cols * cell) / 2; }
static int cx(int c) { return wx + 1 + ffx + c * fcell + fcell / 2; }
static int cy(int r) { return wy + 25 + 52 + r * fcell + fcell / 2; }
static void press(int c, int r, int b) { point(cx(c), cy(r), b); point(cx(c), cy(r), 0); quiet(60); }
static void wait_state(int s) { for (int k = 0; k < 100 && num("state") != s; k++) quiet(50); }
static void menu_pick(int down)          /* F10, ↓ down times, Enter */
{
	keys("67 67u");
	char b[200];
	int n = 0;
	for (int k = 0; k < down; k++) n += snprintf(b + n, sizeof b - (size_t)n, "81 81u ");
	snprintf(b + n, sizeof b - (size_t)n, "40 40u");
	keys(b);
}
static char cfgtext[1000];
static void cfg_lines(void)
{
	int32_t fd = mv_open("/disk/System/Settings/games.cfg", MV_O_RDONLY, 0), n = 0;
	check("  games.cfg written", fd >= 0, 1);
	if (fd >= 0) { n = mv_read(fd, cfgtext, sizeof cfgtext - 1); mv_close(fd); }
	cfgtext[n > 0 ? n : 0] = 0;
	static char t[1000];
	memcpy(t, cfgtext, sizeof t);
	for (char *p = t, *e; *p; p = e + 1) {
		if (!(e = strchr(p, '\n'))) break;
		*e = 0;
		say("CFG %s\n", p);
	}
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
	mv_setenv("MINES_DUMP", "/disk/mines.dump");
	mv_setenv("MINES_SEED", "7");
	mv_setenv("MINES_TIME_CAP", "7");
	mv_setenv("MINES_NOW", "1797012084");           /* 2026-12-11 18:01:24 */
	const char *pre = "# own\ncards.best0 = 100 20261201\nmines.own = 24 25 90\nmines.best3 = 362 20261210 24 20 90\n";
	int32_t fd = mv_open("/disk/System/Settings/games.cfg", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, pre, (uint32_t)strlen(pre)); mv_close(fd); }

	const char *av[] = { "Mines.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Mines.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	uint64_t t0 = mv_time_us();
	app = mv_exec(&x);
	int came = win_of("Сапёр", 300, 306);
	say("cost: Mines.mvx started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("Mines.mvx starts: Новичок, 300 x 306", came, 1);
	if (!came) goto end;
	settled();
	check("  ready: level 0, 9 x 9 of 10, nothing open, cells 24", num("level") * 1000 + num("state") * 100 + num("opened") + num("cell") * 10000,
	      240000 + MC_READY * 100);
	field(9, 24, 300);

	/* 1) the first click: the field as here (seed 7), its area; a flag by the right button */
	static struct mines F;
	mc_new(&F, 9, 9, 10, 7);
	mc_open(&F, 4, 4);
	press(4, 4, 1);
	wait_state(MC_PLAY);
	check("the first click (4, 4): playing, the area as minecore's", num("state") * 1000 + num("opened"), MC_PLAY * 1000 + F.opened);
	int same = 1;
	for (int r = 0; r < 9; r++)
		for (int c = 0; c < 9; c++) {
			int v = mc_at(&F, c, r), d = dump_cell(c, r);
			if ((v & MC_OPEN) ? d != '0' + (v & MC_NUM) : d != '.') same = 0;
		}
	check("  every cell as minecore's", same, 1);
	int mc0 = -1, mr0 = -1, sc = -1, sr = -1;           /* a closed mine, a closed safe cell */
	for (int i = 0; i < 81; i++) {
		if ((F.cell[i] & MC_MINE) && mc0 < 0) { mc0 = i % 9; mr0 = i / 9; }
		if (!(F.cell[i] & (MC_MINE | MC_OPEN)) && sc < 0) { sc = i % 9; sr = i / 9; }
	}
	int m2c = -1, m2r = -1;
	for (int i = 80; i >= 0 && m2c < 0; i--) if ((F.cell[i] & MC_MINE) && i != mr0 * 9 + mc0) { m2c = i % 9; m2r = i / 9; }
	press(mc0, mr0, 2);
	check("the right button on a mine: a flag, 9 left", num("left") * 10 + (dump_cell(mc0, mr0) == 'F'), 91);
	point(cx(sc), cy(sr), 0);                           /* the mouse over a closed cell: lit */
	quiet(2300);
	check("the clock ticks: 2 s or more", num("time") >= 2, 1);
	quiet(5000);
	check("  stops at the cap (7)", num("time"), 7);
	shot("m1", wx, wy, ww, wh);

	/* 2) a wrong flag, a mine opened: lost */
	press(sc, sr, 2);
	press(m2c, m2r, 1);
	wait_state(MC_LOST);
	check("a mine opened: lost", num("state"), MC_LOST);
	int all = 1;
	for (int i = 0; i < 81; i++)
		if ((F.cell[i] & MC_MINE) && i != mr0 * 9 + mc0 && dump_cell(i % 9, i / 9) != '*') all = 0;
	check("  every mine shown (*), the right flag kept, the wrong one crossed",
	      all && dump_cell(mc0, mr0) == 'F' && dump_cell(sc, sr) == 'X', 1);
	press(4, 0, 1);
	check("  lost: a click does nothing", num("opened"), F.opened);
	point(wx + ww / 2, wy + wh + 30, 0);
	shot("m2", wx, wy, ww, wh);

	/* 3) F2: a new game (the next seed); the keyboard; won */
	keys("59 59u");
	check("F2: a new game, ready, 10 left", num("state") * 100 + num("left") + num("opened") * 1000, MC_READY * 100 + 10);
	static struct mines G;
	mc_new(&G, 9, 9, 10, 7 + 0x9E3779B9u);
	mc_open(&G, 4, 4);
	keys("79 79u 80 80u 44 44u");                       /* → ←: the frame at the middle; Space: opened */
	check("the keyboard: → ← Space at the middle: the game's area", num("state") * 1000 + num("opened"), MC_PLAY * 1000 + G.opened);
	int gc = -1, gr = -1;
	for (int i = 0; i < 81 && gc < 0; i++) if ((G.cell[i] & MC_MINE) && i / 9 == 4) { gc = i % 9; gr = 4; }
	if (gc < 0) for (int i = 0; i < 81 && gc < 0; i++) if (G.cell[i] & MC_MINE) { gc = i % 9; gr = i / 9; }
	char b[200];
	int n = 0;                                          /* the frame to the mine: ↑ ↓ ← → from the middle */
	for (int k = 4; k < gr; k++) n += snprintf(b + n, sizeof b - (size_t)n, "81 81u ");
	for (int k = 4; k > gr; k--) n += snprintf(b + n, sizeof b - (size_t)n, "82 82u ");
	for (int k = 4; k < gc; k++) n += snprintf(b + n, sizeof b - (size_t)n, "79 79u ");
	for (int k = 4; k > gc; k--) n += snprintf(b + n, sizeof b - (size_t)n, "80 80u ");
	snprintf(b + n, sizeof b - (size_t)n, "9 9u");      /* F */
	keys(b);
	mc_flag(&G, gc, gr);
	check("  the arrows to a mine, F: flagged", dump_cell(gc, gr) == 'F' && num("left") == 9, 1);
	for (int i = 0; i < 81; i++)                        /* the middle button on a closed cell: nothing */
		if (!(G.cell[i] & (MC_MINE | MC_OPEN | MC_FLAG))) {
			press(i % 9, i / 9, 4);
			check("the middle button on a closed cell: nothing opened", num("opened") * 10 + (dump_cell(i % 9, i / 9) == '.'), G.opened * 10 + 1);
			break;
		}
	int chord_done = 0;                                 /* the middle button on a number with its mines flagged */
	for (int i = 0; i < 81 && !chord_done; i++) {
		int c = i % 9, r = i / 9, v = G.cell[i];
		if (!(v & MC_OPEN) || !(v & MC_NUM)) continue;
		int ok = 1, closed = 0;
		for (int dr = -1; dr <= 1; dr++)
			for (int dc = -1; dc <= 1; dc++) {
				int xx = c + dc, yy = r + dr;
				if ((!dc && !dr) || xx < 0 || xx > 8 || yy < 0 || yy > 8) continue;
				int w = G.cell[yy * 9 + xx];
				if ((w & MC_MINE) && !(xx == gc && yy == gr)) ok = 0;
				if (!(w & (MC_OPEN | MC_MINE))) closed++;
			}
		if (!ok || !closed || abs(c - gc) > 1 || abs(r - gr) > 1) continue;
		int before = (int)num("opened");
		press(c, r, 4);
		mc_chord(&G, c, r);
		check("the middle button on a number, its mine flagged: the rest opened", num("opened") > before && num("opened") == G.opened, 1);
		chord_done = 1;
	}
	if (!chord_done) say("  (no number by the flag with closed cells: no chord)\n");
	int last = -1;                                      /* every safe cell but the last: by the mouse */
	for (int i = 80; i >= 0 && last < 0; i--) if (!(G.cell[i] & (MC_MINE | MC_OPEN))) last = i;
	for (int i = 0; i < 81; i++) {
		if ((G.cell[i] & (MC_MINE | MC_OPEN)) || i == last) continue;
		press(i % 9, i / 9, 1);
		mc_open(&G, i % 9, i / 9);
	}
	check("  all but the last safe cell: still playing, as minecore's", num("state") * 1000 + num("opened"), MC_PLAY * 1000 + G.opened);
	quiet(7500);                                        /* the clock at its cap */
	if (last >= 0 && !(G.cell[last] & MC_OPEN)) press(last % 9, last / 9, 1);
	wait_state(MC_WON);
	check("every safe cell open: won, 0:07, a record, 0 left", num("state") * 1000 + num("time") * 10 + num("record") + num("left") * 100, MC_WON * 1000 + 71);
	point(wx + ww / 2, wy + wh + 30, 0);
	shot("m3", wx, wy, ww, wh);

	/* 4) the menu, the records, the own size */
	keys("67 67u");
	check("F10: the menu open", __mv_wm_menu_open(), 1);
	shot("m4", 0, 0, wx + ww, wy + wh);                             /* the bar's «Игра» and the window */
	keys("41 41u");
	menu_pick(5);                                       /* Рекорды… */
	int mx = wx, my = wy, mw = ww, mh = wh;
	check("«Рекорды…»: its dialog, 328 x 164", win_of("Рекорды", 328, 164), 1);
	shot("m5", wx, wy, ww, wh);
	keys("40 40u");                                     /* Enter: Закрыть */
	for (int k = 0; k < 100 && __mv_wm_titled("Рекорды"); k++) quiet(20);
	check("  Enter: closed", __mv_wm_titled("Рекорды"), 0);
	wx = mx; wy = my; ww = mw; wh = mh;
	menu_pick(4);                                       /* Свой размер… */
	check("«Свой размер…»: its dialog, 298 x 174", win_of("Свой размер", 298, 174), 1);
	shot("m6", wx, wy, ww, wh);
	keys("40 40u");                                     /* Enter: Играть */
	check("Играть: 24 x 20 (25 kept to 20), 508 x 490", win_of("Сапёр", 508, 490), 1);
	check("  level «Свой», 90 mines, cells 20", num("level") * 100000 + num("cell") * 1000 + num("left"), MC_CUSTOM * 100000 + 20090);
	field(24, 20, 508);
	press(12, 10, 1);
	wait_state(MC_PLAY);
	static struct mines H;
	mc_new(&H, 24, 20, 90, 7 + 2 * 0x9E3779B9u);
	mc_open(&H, 12, 10);
	check("  the first click: the area as minecore's", num("opened"), H.opened);
	check("  on the screen", wx >= 0 && wy >= 0 && wx + ww <= 800 && wy + wh <= 600, 1);
	point(wx + ww / 2, wy + wh + 60 < 600 ? wy + wh + 60 : 599, 0);
	shot("m7", wx, wy, ww, wh);
	menu_pick(3);                                       /* Профи */
	check("«Профи»: 30 x 16, 748 x 474, on the screen", win_of("Сапёр", 748, 474) && wx >= 0 && wx + ww <= 800 && wy + wh <= 600, 1);
	check("  level 2, 99 mines, cells 24", num("level") * 100000 + num("cell") * 1000 + num("left"), 2 * 100000 + 24099);
	menu_pick(6);                                       /* Звук */
	check("«Звук»: off", num("sound"), 0);

	keys("224 26 26u 224u");                            /* Ctrl+W */
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
	check("Ctrl+W: the program ended", __mv_alive(app), 0);
	cfg_lines();
	check("  the other game's line kept, the record of Новичок: 7 s, 2026-12-11",
	      strstr(cfgtext, "cards.best0 = 100 20261201") && strstr(cfgtext, "mines.best0 = 7 20261211"), 1);

	app = mv_exec(&x);                                  /* again: games.cfg read */
	check("started again: «Профи», 748 x 474", win_of("Сапёр", 748, 474), 1);
	check("  sound off", num("sound"), 0);
	settled();
	keys("224 26 26u 224u");
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
	check("  Ctrl+W: ended", __mv_alive(app), 0);
end:
	say("B1MINES END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	return 0;
}
