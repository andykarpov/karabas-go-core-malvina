/* О13 o13shots: the frames of the book (docs/book/img/<lang>/NAME.png), the first task of the board's image
 * (tests/o6demo/mk_o6_img.sh; run.sh: Russian as it is, English without locale.cfg): the system starts as on the
 * board (c, fs, wm, snd, the desktop with the Dock), the clock fixed; then one program at a time, started as the
 * desktop starts it, a frame, killed. Each program's window is checked to appear (a frame of the bare desktop
 * would pass a look). Not a pixel test: the book's pictures, made again by `make bookshots`. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "locale.h"
#include "libs.h"
#include "wmsrv.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
int32_t __mv_snd_start(void);
int32_t __mv_net_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern hw_win_t __mv_wm_hw[8];
extern int32_t __mv_wm_clock_delta;
int __mv_wm_menu_open(void);

static int bad;
static void say(const char *f, ...)
{
	char b[300];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-60s %6ld %6ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static void point(int x, int y, int buttons)
{
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
static void click(int x, int y) { point(x, y, 1); point(x, y, 0); quiet(250); }
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(300); }
/* a line typed on the US layout, key by key (HID usage codes; as tests/o9mc) */
static void type(const char *s)
{
	static const char plain[] = "abcdefghijklmnopqrstuvwxyz1234567890\n\033\b\t -=[]\\\001;'`,./";
	static const char shift[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\n\033\b\t _+{}|\001:\"~<>?";
	for (; *s; s++) {
		const char *p = strchr(plain, *s);
		int sh = 0;
		if (!p) { p = strchr(shift, *s); sh = 1; }
		if (!p) continue;
		int k = 4 + (int)(p - (sh ? shift : plain));
		if (sh) say("EMU KEYS 225 %d %du 225u\n", k, k);
		else say("EMU KEYS %d %du\n", k, k);
		quiet(30);
	}
}
static mv_tid_t app;
static int anim;                        /* the program animates (a timer): never idle, a second instead */
static void settled(void)               /* the program idle: its time grows by < 2 ms a 100 ms for 300 ms */
{
	if (anim) { quiet(1000); return; }
	uint64_t us = 0;
	int still = 0;
	for (int k = 0; k < 300 && still < 3; k++) {
		quiet(100);
		uint64_t t;
		if (mv_proc_cpu(app, &t)) return;
		still = us && t - us < 2000 ? still + 1 : 0;
		us = t;
	}
}
static int base_set;                    /* the layers shown with no program (the bar, the Dock, the icons) */
static void shot(const char *name)
{
	point(790, 590, 0);                     /* the cursor out of the way */
	settled();
	quiet(200);
	/* the crop (run.sh): the program's layers (windows, menus) and a margin for their shadows; none - the whole screen */
	int x0 = 800, y0 = 600, x1 = 0, y1 = 0;
	for (int k = 0; k < 8; k++) {
		const hw_win_t *w = &__mv_wm_hw[k];
		if (!(w->ctrl & 1) || (base_set >> k & 1)) continue;
		if (w->x < x0) x0 = w->x;
		if (w->y < y0) y0 = w->y;
		if (w->x + w->w > x1) x1 = w->x + w->w;
		if (w->y + w->h > y1) y1 = w->y + w->h;
	}
	if (x1 > x0) say("BOOKCROP %s %d %d %d %d\n", name, x0 - 20, y0 - 20, x1 + 20, y1 + 24);
	say("BOOKSHOT %s\n", name);
	say("EMU SHOTS 1 %s\n", name);
	quiet(300);
}
static int windows(void)                /* the layers shown (the desktop's own: the bar, the Dock - counted too) */
{
	int n = 0;
	for (int k = 0; k < 8; k++) n += __mv_wm_hw[k].ctrl & 1;
	return n;
}
static int base;                        /* windows() with no program */
static const char *cwd = "/disk";
static mv_tid_t start(const char *path, const char *a1, const char *a2, const char *a3)
{
	const char *av[] = { path, a1, a2, a3, 0 };
	struct mv_exec x = { sizeof x, path, av, 0, cwd, { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	int k = 0;
	while (k++ < 1500 && windows() <= base) quiet(10);
	check(path, windows() > base, 1);
	quiet(500);
	settled();
	return app;
}
static void stop(void)
{
	mv_task_kill(app);
	for (int k = 0; k < 500 && (__mv_alive(app) || windows() > base); k++) quiet(10);
	quiet(300);
}
static int win_at(int w, int h, int *x, int *y)   /* a window by its size (with its frame): its content's corner */
{
	for (int k = 0; k < 7; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == w && __mv_wm_hw[k].h == h) { *x = __mv_wm_hw[k].x + 1; *y = __mv_wm_hw[k].y + 25; return 1; }
	return 0;
}
static int new_win(int *x, int *y)     /* the program's first window: its content's corner */
{
	for (int k = 0; k < 8; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && !(base_set >> k & 1)) { *x = __mv_wm_hw[k].x + 1; *y = __mv_wm_hw[k].y + 25; return 1; }
	return 0;
}
static void one(const char *name, const char *path, const char *a1, const char *a2, const char *a3)
{
	start(path, a1, a2, a3);
	shot(name);
	stop();
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	long c = __mv_lib_preload("c");
	check("c", c >= 0, 1);
	check("the fs task starts", __mv_fs_start(), 0);
	check("the wm task starts", __mv_wm_start(), 0);
	check("the snd task starts", __mv_snd_start() >= 0, 1);
	check("the net task starts", __mv_net_start() >= 0, 1);   /* Settings' page Network (no module: «not on this board») */
	mv_clock_set((int64_t)20803 * 86400 + 10 * 3600 + 30 * 60);   /* 2026-12-16 10:30 */
	__mv_wm_clock_delta = 0;
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(1500);
	base = windows();
	for (int k = 0; k < 8; k++) base_set |= (__mv_wm_hw[k].ctrl & 1) << k;
	say("BOOKLANG %s\n", mv_lang());
	shot("desktop");

	click(16, 10);                          /* the sign's menu: the programs */
	for (int k = 0; k < 100 && __mv_wm_menu_open() <= 0; k++) quiet(50);   /* О29: put off while wm's task reads them */
	check("the sign's menu", __mv_wm_menu_open() > 0, 1);
	shot("menu");
	keys("41 41u");

	one("files", "/disk/Programs/Files.mvx", "/disk/Documents", 0, 0);
	cwd = "/disk/Documents";                /* the image's root has the system's own files */
	start("/disk/Programs/Terminal.mvx", 0, 0, 0);
	quiet(1000);
	type("ls -l\n");
	quiet(500);
	type("cat readme.txt | wc -l\n");
	quiet(800);
	shot("terminal");
	stop();
	one("commander", "/disk/Programs/Commander.mvx", 0, 0, 0);
	cwd = "/disk";
	one("edit", "/disk/Programs/Terminal.mvx", "/disk/System/Bin/edit.mvx", "/disk/Documents/readme.txt", 0);
	one("notepad", "/disk/Programs/Notepad.mvx", "/disk/Documents/notes.txt", 0, 0);
	start("/disk/Programs/Settings.mvx", 0, 0, 0);   /* its pages: the list on the left, 24 px a row */
	shot("settings");
	int sx = 0, sy = 0;
	int rh = win_at(660, 440, &sx, &sy) ? 24 : 19;       /* 19: the small font (О27) */
	check("Settings' window", rh == 24 || win_at(660, 436, &sx, &sy), 1);
	static const char *const pages[] = { "settings-look", "settings-time", "settings-sound", "settings-net", "settings-startup", "settings-about" };
	for (int k = 0; k < 6; k++) {
		click(sx + 80, sy + 4 + rh / 2 + rh * (k + 1));
		shot(pages[k]);
	}
	stop();
	one("monitor", "/disk/Programs/Monitor.mvx", 0, 0, 0);
	one("calculator", "/disk/Programs/Calculator.mvx", 0, 0, 0);
	one("clock", "/disk/Programs/Clock.mvx", 0, 0, 0);
	one("paint", "/disk/Programs/Paint.mvx", 0, 0, 0);
	one("charmap", "/disk/Programs/CharMap.mvx", 0, 0, 0);
	one("devices", "/disk/Programs/Devices.mvx", 0, 0, 0);
	one("view", "/disk/Programs/View.mvx", "/disk/Documents/Pictures/screen.png", 0, 0);
	one("play", "/disk/Programs/Play.mvx", "/disk/Documents/Sounds/crushing-enemies.mod", 0, 0);
	one("mines", "/disk/Programs/Games/Mines.mvx", 0, 0, 0);
	one("solitaire", "/disk/Programs/Games/Solitaire.mvx", 0, 0, 0);
	one("fifteen", "/disk/Programs/Games/Fifteen.mvx", 0, 0, 0);
	one("apps", "/disk/System/Apps.mvx", 0, 0, 0);
	one("power", "/disk/System/Power.mvx", 0, 0, 0);

	/* chapter 3: scripts (the examples of /disk/Documents/BASIC and /Lua) */
	cwd = "/disk/Documents/BASIC";
	start("/disk/Programs/Terminal.mvx", 0, 0, 0);
	quiet(1000);
	type("basic\n");
	quiet(1500);
	type("PRINT 7 / 2, 7 \\ 2, 2 ^ 10\n");
	quiet(500);
	type("FOR i = 1 TO 6: PRINT i * i; \" \";: NEXT: PRINT\n");
	quiet(500);
	type("EXIT\n");
	quiet(800);
	type("basic words.bas ../readme.txt\n");
	quiet(3000);
	shot("basic");
	stop();
	int wx = 0, wy = 0;
	start("/disk/System/Bin/basic.mvx", "/disk/Documents/BASIC/counter.bas", 0, 0);
	check("counter.bas's window", new_win(&wx, &wy), 1);
	for (int k = 0; k < 3; k++) click(wx + 144 + 38, wy + 188 + 14);   /* «Нажми» three times */
	shot("counter-bas");
	stop();
	anim = 1;
	start("/disk/System/Bin/basic.mvx", "/disk/Documents/BASIC/spiral.bas", 0, 0);
	check("spiral.bas's window", new_win(&wx, &wy), 1);
	click(wx + 362 + 35, wy + 316 + 14);    /* «Пуск» */
	quiet(4000);
	shot("spiral-bas");
	stop();
	anim = 0;
	cwd = "/disk/Documents";
	start("/disk/Programs/Terminal.mvx", 0, 0, 0);
	quiet(1000);
	type("cat hello.lua\n");
	quiet(500);
	type("lua hello.lua\n");
	quiet(1500);
	type("lua\n");
	quiet(1500);
	type("print(2^10, math.pi)\n");
	quiet(500);
	type("t = {3, 1, 2}; table.sort(t); print(table.concat(t, \", \"))\n");
	quiet(800);
	shot("lua");
	stop();

	say("O13SHOTS END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
