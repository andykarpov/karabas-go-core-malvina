/* О6.1 o6dock: the programs pinned in the Dock (OS-API 61): dock.cfg read when the desktop comes (a remark, a missing
 * file kept but not shown, the same path in other letters once); the pins first, with their files' icons, no dot;
 * a click starts one (a second click while it starts: no second copy), its dot in the same cell; the right button:
 * the program's menu above the Dock ("Новое окно", "Закреплён в Dock", "Запускать при старте" (tests/o26auto), "Закрыть все окна", the places (О42: tests/o42dock)); unpinned: out
 * of the Dock when not running, dock.cfg written with the user's other pins (the missing one too); a running
 * program pinned: in dock.cfg at the end; "Закрыть все окна": its windows asked to close, the pin stays.
 * Frames: dockcheck.py (the Dock and its menu: rows 376 .. 599, no window there). */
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
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern int32_t __mv_wm_sys_started, __mv_wm_pins_read;
extern uint32_t __mv_wm_pin_us;
extern mv_tid_t __mv_wm_sys_last;
extern hw_win_t __mv_wm_hw[8];
extern int __mv_wm_hw_pop;   /* О15.2: layer 0 is a menu / tooltip / Alt+Tab */
extern int32_t __mv_wm_clock_delta;
struct dapp { mv_tid_t proc; char name[64]; int8_t pin; };   /* as wm.c's (WM_NAME) */
extern const struct dapp *const __mv_wm_apps;
extern const int *const __mv_wm_napps;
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
static void click(int x, int y) { point(x, y, 1); point(x, y, 0); quiet(60); }
static void rclick(int x, int y) { point(x, y, 2); point(x, y, 0); quiet(60); }
static int menu_on(void) { return (__mv_wm_hw[0].ctrl & 1) && __mv_wm_hw_pop; }
static int windows_at(int x, int y)
{
	int n = 0;
	for (int k = 0; k < 7; k++) if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].x == x && __mv_wm_hw[k].y == y) n++;
	return n;
}
static int wait_windows(int x, int y, int want)
{
	for (int k = 0; k < 300; k++) { if (windows_at(x, y) == want) return 1; quiet(10); }
	return 0;
}
static int item_x(int k, int n) { return (800 - (8 + 32 * (n + 1) + 8 + 8)) / 2 + 8 + 32 * k + 16; }   /* a Dock item's middle */
#define DOCK_MID 580
#define MENU_Y 376                       /* the Dock's menu: 4 rows, a line, 3 rows (О42), 184 high, its bottom at 560 */
#define MENU_ROW(r) (MENU_Y + 4 + 24 * (r) + 12)
static int pinned(int k, const char *name, int running)   /* item k: a pin, that name, running or not */
{
	const struct dapp *a = &__mv_wm_apps[k];
	return k < *__mv_wm_napps && a->pin >= 0 && !strcmp(a->name, name) && (a->proc > 0) == running;
}
static int cfg_is(const char *want)
{
	static char b[512];
	int32_t fd = mv_open("/disk/System/Settings/dock.cfg", MV_O_RDONLY, 0);
	if (fd < 0) { say("dock.cfg: open %ld\n", (long)fd); return 0; }
	int32_t n = mv_read(fd, b, sizeof b - 1);
	mv_close(fd);
	if (n < 0) return 0;
	b[n] = 0;
	if (strcmp(b, want)) { say("dock.cfg now:\n%s", b); return 0; }
	return 1;
}
static void hex_of(const char *s, char *out)
{
	int k = 0;
	for (; *s && k < 120; s++) k += snprintf(out + k, 4, "%02X", (uint8_t)*s);
	out[k] = 0;
	if (!k) { out[0] = '-'; out[1] = 0; }
}
static void item(int flags, int id, const char *text)
{
	char h[130];
	hex_of(text, h);
	say("MENUITEM 1 %d %d 0 0 %s\n", flags, id, h);
}
#define HEAD "# the programs pinned in the Dock, in order (wm writes it)\n"

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	int64_t t = mv_clock() % 86400;
	__mv_wm_clock_delta = (int32_t)(9 * 3600 + 30 * 60 + 2 - t);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD);
	mv_font_open(0, 12, 0); mv_font_open(0, 12, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);
	say("DESKCLOCK 09:30\nDESKBAR -\n");
	item(0, 301, "Новое окно");
	item(MV_MENU_CHECKED, 302, "Закреплён в Dock");
	item(0, 304, "Запускать при старте");
	item(MV_MENU_OFF, 303, "Закрыть все окна");
	item(MV_MENU_SEP, 0, "");
	item(0, 309, "Сдвинуть влево");         /* the second of two (О42) */
	item(MV_MENU_OFF, 310, "Сдвинуть вправо");
	item(0, 311, "В начало");

	check("dock.cfg read once; 2 pins shown (not the missing file, the same path once)", __mv_wm_pins_read == 1 && *__mv_wm_napps == 2, 1);
	check("  \"Часы\" first, \"Рисовалка\" second, neither running", pinned(0, "Часы", 0) && pinned(1, "Рисовалка", 0), 1);
	say("DOCKSHOT d1 Clock.mvx,Paint.mvx 0,0 -\n");
	say("EMU SHOTS 1 d1\n");
	quiet(100);

	/* a pin clicked: started; clicked again while it starts: no second copy */
	point(item_x(0, 2), DOCK_MID, 1); point(item_x(0, 2), DOCK_MID, 0);
	point(item_x(0, 2), DOCK_MID, 1); point(item_x(0, 2), DOCK_MID, 0);
	check("\"Часы\" clicked twice: its window comes", wait_windows(400, 90, 1), 1);
	quiet(300);
	check("  one copy started, one window", __mv_wm_sys_started == 1 && windows_at(400, 90) == 1, 1);
	mv_tid_t clock = __mv_wm_apps[0].proc;
	check("  running in its own cell, still 2 items", pinned(0, "Часы", 1) && *__mv_wm_napps == 2, 1);
	point(700, 450, 0);
	say("DOCKSHOT d2 Clock.mvx,Paint.mvx 1,0 -\n");
	say("EMU SHOTS 1 d2\n");
	quiet(100);

	/* the right button on a pin not running: its menu; unpinned: out of the Dock, dock.cfg written */
	rclick(item_x(1, 2), DOCK_MID);
	check("the right button on \"Рисовалка\": a menu above the Dock (184 high, at 380, 376)",
	      menu_on() && __mv_wm_hw[0].x == 380 && __mv_wm_hw[0].y == MENU_Y && __mv_wm_hw[0].h == 184, 1);
	say("DOCKSHOT d3 Clock.mvx,Paint.mvx 1,0 1\n");
	say("EMU SHOTS 1 d3\n");
	quiet(100);
	click(440, MENU_ROW(1));
	for (int k = 0; k < 300 && *__mv_wm_napps != 1; k++) quiet(10);   /* dock.cfg read and written by the server */
	quiet(100);
	check("  \"Закреплён в Dock\" chosen: the menu closed", menu_on(), 0);
	say("cost: a pin taken off (dock.cfg read, written): %lu us\n", (unsigned long)__mv_wm_pin_us);
	check("  \"Рисовалка\" out (not running): 1 item", *__mv_wm_napps, 1);
	check("  \"Часы\" first, running", pinned(0, "Часы", 1), 1);
	check("  dock.cfg: the pins left, the missing file kept", cfg_is(HEAD "pin = /disk/Programs/Clock.mvx\npin = /disk/Programs/Missing.mvx\n"), 1);

	/* a running program pinned: at the end of dock.cfg, in its cell */
	click(16, 12);
	click(60, 23 + 48);
	click(60, 23 + 48);                     /* the sign's menu: Программы, Рисовалка */
	check("\"Рисовалка\" started from the sign's menu: its window, an item not pinned", wait_windows(120, 330, 1) && *__mv_wm_napps == 2 && __mv_wm_apps[1].pin < 0, 1);
	rclick(item_x(1, 2), DOCK_MID);
	check("  the right button on it: its menu", menu_on() && __mv_wm_hw[0].x == 380 && __mv_wm_hw[0].y == MENU_Y, 1);
	click(440, MENU_ROW(1));
	for (int k = 0; k < 300 && __mv_wm_apps[1].pin < 0; k++) quiet(10);
	quiet(100);
	check("  pinned from its menu: dock.cfg ends with it", cfg_is(HEAD "pin = /disk/Programs/Clock.mvx\npin = /disk/Programs/Missing.mvx\npin = /disk/Programs/Paint.mvx\n"), 1);
	check("  a pin now, running, still second", pinned(1, "Рисовалка", 1) && *__mv_wm_napps == 2, 1);

	/* "Закрыть все окна": the program asked, its windows gone, the pin stays */
	rclick(item_x(0, 2), DOCK_MID);
	click(440, MENU_ROW(3));
	check("\"Закрыть все окна\" of \"Часы\": its window gone", wait_windows(400, 90, 0), 1);
	for (int k = 0; k < 100 && __mv_alive(clock); k++) quiet(10);
	check("  it ended (its close button's way); the pin stays, not running", !__mv_alive(clock) && pinned(0, "Часы", 0) && *__mv_wm_napps == 2, 1);

	if (__mv_wm_sys_last > 0) {
		mv_task_kill(__mv_wm_sys_last);
		for (int k = 0; k < 300 && __mv_alive(__mv_wm_sys_last); k++) quiet(10);
	}
	say("O6DOCK END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
