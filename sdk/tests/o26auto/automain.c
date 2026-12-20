/* О26 o26auto: the programs opened at the start (autostart.cfg, os/wm/autostart.h): the system's start (wm's
 * __mv_wm_autostart: in the file's order, a missing file passed over, one path twice once), «Запускать при старте» in the Dock's
 * menu, the page «Автозапуск» of Settings.mvx (Добавить, Убрать, Выше, Ниже, what the Dock's menu changed meanwhile). The
 * file's bytes are checked after each step; the frames: autocheck.py against ref/. The settings are on the card here, and
 * one program (Extra.mvx) is only there. */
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

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
int32_t __mv_state_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern hw_win_t __mv_wm_hw[8];
extern int __mv_wm_hw_pop;
int __mv_wm_title_rect(const char *t, int32_t r[4]);
struct dapp { mv_tid_t proc; char name[64]; int8_t pin; };   /* as wm.c's (WM_NAME) */
extern const struct dapp *const __mv_wm_apps;
extern const int *const __mv_wm_napps;
static int bad;
static void say(const char *f, ...)
{
	char b[900];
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
static void point(int x, int y, int b)
{
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], b);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
static void click(int x, int y) { point(x, y, 1); point(x, y, 0); quiet(200); }
static void rclick(int x, int y) { point(x, y, 2); point(x, y, 0); quiet(100); }
static int32_t W[4];
static int win(const char *t) { for (int k = 0; k < 400; k++) { if (__mv_wm_title_rect(t, W)) { quiet(100); return 1; } quiet(10); } return 0; }
static int gone(const char *t) { int32_t r[4]; for (int k = 0; k < 300; k++) { if (!__mv_wm_title_rect(t, r)) return 1; quiet(10); } return 0; }
static void wclick(int x, int y) { click((int)W[0] + 1 + x, (int)W[1] + 25 + y); }
static void shot_at(const char *n, int x, int y, int w, int h)
{
	point(790, 300, 0);
	quiet(200);
	say("AUTOSHOT %s %d %d %d %d\nEMU SHOTS 1 %s\n", n, x, y, w, h, n);
	quiet(200);
}
static void shot(const char *n) { shot_at(n, (int)W[0], (int)W[1], (int)W[2], (int)W[3]); }

#define CFG "/disk/System/Settings/autostart.cfg"
#define HEAD "# the programs opened at the start, in order (Settings, the Dock's menu)\n"
#define R(n) "run = /disk/Programs/" n ".mvx\n"
static void is(const char *what, const char *want)   /* the file: HEAD and want */
{
	static char b[1200];
	int32_t fd = mv_open(CFG, MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	b[n > 0 ? n : 0] = 0;
	int ok = !strncmp(b, HEAD, sizeof HEAD - 1) && !strcmp(b + sizeof HEAD - 1, want);
	check(what, ok, 1);
	if (!ok) say("autostart.cfg now:\n%s", b);
}
static void put(const char *t)
{
	int32_t fd = mv_open(CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	mv_write(fd, t, (uint32_t)strlen(t));
	mv_close(fd);
}
static int dock_of(const char *name) { for (int k = 0; k < *__mv_wm_napps; k++) if (!strcmp(__mv_wm_apps[k].name, name)) return k; return -1; }
static void dock_menu(const char *name)
{
	int k = dock_of(name), n = *__mv_wm_napps;
	if (k < 0) { check(name, 0, 1); return; }
	rclick((800 - (8 + 32 * (n + 1) + 8 + 8)) / 2 + 8 + 32 * k + 16, 580);
	if (!(__mv_wm_hw[0].ctrl & 1) || !__mv_wm_hw_pop) check("  the Dock's menu", 0, 1);
}
static void dock_auto(const char *name)  /* its third row */
{
	dock_menu(name);
	click(__mv_wm_hw[0].x + 60, __mv_wm_hw[0].y + 4 + 24 * 2 + 12);
	quiet(300);
}
#define PX 190                          /* the page (settings.c) */
#define PY 50
#define ROWS(r) wclick(PX + 100, PY + 23 + 20 * (r) + 10)
enum { ADD = 0, DEL = 34, UP = 82, DOWN = 116 };
#define BTN(b) wclick(PX + 322 + 58, PY + (b) + 12)

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	check("the settings on the card", __mv_state_start(), 1);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(200);
	check("the desktop alone starts nothing", *__mv_wm_napps, 0);

	/* the start */
	check("a missing file, the same path twice: 2 started", __mv_wm_autostart(), 2);
	int32_t a[4], b[4];
	check("  both windows there when it returns", __mv_wm_title_rect("Часы", a) && __mv_wm_title_rect("Рисовалка", b), 1);
	quiet(100);
	check("  in the file's order", dock_of("Рисовалка") * 10 + dock_of("Часы"), 10);

	/* the Dock's menu */
	dock_menu("Рисовалка");
	shot_at("dock_on", __mv_wm_hw[0].x, __mv_wm_hw[0].y, __mv_wm_hw[0].w, __mv_wm_hw[0].h);
	click(__mv_wm_hw[0].x + 60, __mv_wm_hw[0].y + 4 + 24 * 2 + 12);
	quiet(300);
	is("taken out in the Dock: the others stay, the missing one too", R("Missing") R("Clock"));
	dock_menu("Рисовалка");
	shot_at("dock_off", __mv_wm_hw[0].x, __mv_wm_hw[0].y, __mv_wm_hw[0].w, __mv_wm_hw[0].h);
	click(__mv_wm_hw[0].x + 60, __mv_wm_hw[0].y + 4 + 24 * 2 + 12);
	quiet(300);
	is("put in: the last", R("Missing") R("Clock") R("Paint"));

	/* the page */
	const char *av[] = { "Settings.mvx", "3", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Settings.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	mv_tid_t app = mv_exec(&x);
	check("Settings.mvx 3: the page «Автозапуск»", win("Настройки — Автозапуск"), 1);
	quiet(300);
	shot("list");
	ROWS(0); BTN(UP);
	is("the first one up: nothing", R("Missing") R("Clock") R("Paint"));
	BTN(DOWN);
	is("down: the second", R("Clock") R("Missing") R("Paint"));
	BTN(DOWN);
	is("  it stays chosen: the last", R("Clock") R("Paint") R("Missing"));
	BTN(DOWN);
	is("  the last one down: nothing", R("Clock") R("Paint") R("Missing"));
	BTN(UP);
	is("up", R("Clock") R("Missing") R("Paint"));
	BTN(DEL);
	is("«Убрать»: the missing one", R("Clock") R("Paint"));
	BTN(DEL);
	is("  the next one was chosen", R("Clock"));

	/* the Dock's menu meanwhile: the page shows it when it has the focus again */
	dock_auto("Рисовалка");
	dock_auto("Часы");
	is("the Dock: Paint in, Clock out", R("Paint"));
	quiet(1200);                            /* the page looks once a second */
	shot("again");

	/* «Добавить…» */
	int32_t s[4];
	memcpy(s, W, sizeof s);
	BTN(ADD);
	check("«Добавить…»: the dialog", win("Добавить в автозапуск"), 1);
	quiet(200);
	shot("add");
	wclick(100, 15 + 20 + 10);     /* Настройки, Рисовалка (Extra.mvx), Часы */
	wclick(338 - 14 - 55, 304 - 38 + 12);
	check("  chosen: closed", gone("Добавить в автозапуск"), 1);
	quiet(200);
	is("  the card's program under its name in the menus", R("Paint") R("Extra"));
	memcpy(W, s, sizeof s);
	shot("added");
	BTN(ADD);
	check("again", win("Добавить в автозапуск"), 1);
	say("EMU KEYS 41 41u\n");               /* Esc */
	check("  Esc: closed", gone("Добавить в автозапуск"), 1);
	is("  nothing added", R("Paint") R("Extra"));
	memcpy(W, s, sizeof s);
	BTN(DEL); BTN(DEL);
	is("both taken out", "");
	shot("none");
	check("nothing in the list: nothing started", __mv_wm_autostart(), 0);

	/* full: 16 */
	char t[900] = HEAD;
	for (int k = 0; k < 18; k++) snprintf(t + strlen(t), sizeof t - strlen(t), "run = /disk/Programs/P%02d.mvx\n", k);
	put(t);
	char want[900] = "";
	for (int k = 0; k < 18; k++) snprintf(want + strlen(want), sizeof want - strlen(want), "run = /disk/Programs/P%02d.mvx\n", k);
	dock_auto("Часы");
	is("a full list: the Dock adds nothing, the file as it was", want);
	quiet(1200);
	shot("full");

	say("EMU KEYS 224 26 26u 224u\n");      /* Ctrl+W */
	check("Ctrl+W: gone", gone("Настройки — Автозапуск"), 1);
	quiet(300);
	check("  the program ended", __mv_alive(app), 0);
	mv_unlink(CFG);
	check("no file: nothing started", __mv_wm_autostart(), 0);
	for (int k = *__mv_wm_napps - 1; k >= 0; k--) mv_task_kill(__mv_wm_apps[k].proc);
	quiet(300);
	say("O26AUTO END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
