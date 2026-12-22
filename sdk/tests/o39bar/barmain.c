/* О39 o39bar: the top bar's keymap and clock by the mouse (sketch o39-bar.png), in Russian, the dark theme, keymaps EN RU UA
 * there (EN RU on), the clock fixed by the emulator's --rtc (2026-12-22 18:01:15, local): a click on the keymap - the next one on (RU, EN); the right button - the menu of those on (the current ticked; frame k2), a choice there selects it, Esc closes it;
 * «Настройки клавиатуры…» - Settings started with "kbd". A click on the clock - the popover (frame c1: December 2026,
 * the 22nd lit); ▶ - January 2027 (frame c2, ▶ lit), the wheel up / ← / PgUp - a month back, → / PgDn on, Home and
 * «Сегодня» - this month; Esc, the clock again, a press outside: closed. The right button on the clock: a menu (frame c3):
 * «Календарь» opens the popover, «Настройки даты и времени…» - Settings' page "time" (the open Settings: MV_EV_OPEN). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "locale.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern const char *__mv_wm_sys_arg;
extern mv_tid_t __mv_wm_sys_last, __mv_wm_app_sent;
int __mv_wm_menu_open(void);
uint32_t __mv_wm_cal_month(void);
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
static void point(int x, int y, int buttons, int wheel)
{
	say("EMU MOUSE %d %d %d %d\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons, wheel);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(60);
}
static void click(int x, int y) { point(x, y, 1, 0); point(x, y, 0, 0); quiet(100); }
static void rclick(int x, int y) { point(x, y, 2, 0); point(x, y, 0, 0); quiet(100); }
static void key(int k) { say("EMU KEYS %d %du\n", k, k); quiet(150); }
static void shot(const char *name)
{
	quiet(200);
	say("BARSHOT %s\n", name);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
#define KM 720, 12                      /* the keymap (SW - 96 .. SW - 64) */
#define CLK 770, 12                     /* the clock */
#define PX (800 - 236 - 4)              /* the popover */
#define PY 24
#define MONTH __mv_wm_cal_month()

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0); mv_font_open(0, 12, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(300);
	check("keymaps: EN RU UA", mv_keymap_count(), 3);
	check("  EN at the start", mv_keymap_current(), 0);

	click(KM);
	check("a click on the keymap: the next one (RU)", mv_keymap_current(), 1);
	shot("k1");
	click(KM);
	check("  once more: EN again (UA is off)", mv_keymap_current(), 0);
	rclick(KM);
	check("the right button on it: its menu", __mv_wm_menu_open(), 3);
	shot("k2");
	click(640, 63);                         /* «RU  русская (ЙЦУКЕН)» */
	check("  RU chosen there", mv_keymap_current(), 1);
	check("  closed", __mv_wm_menu_open(), 0);
	rclick(KM);
	key(41);                                /* Esc */
	check("  Esc closes it", __mv_wm_menu_open(), 0);
	check("  the keymap kept", mv_keymap_current(), 1);
	rclick(KM);
	click(640, 119);                        /* «Настройки клавиатуры…» */
	quiet(300);
	check("  «Настройки клавиатуры…»: Settings with \"kbd\"", __mv_wm_sys_arg && !strcmp(__mv_wm_sys_arg, "kbd"), 1);
	mv_tid_t st = __mv_wm_sys_last;	quiet(1500);                            /* its window */

	click(CLK);
	check("a click on the clock: the popover", __mv_wm_menu_open(), 5);
	check("  December 2026", (long)MONTH, 202612);
	shot("c1");
	click(PX + 218, PY + 90);               /* ▶ */
	check("▶: January 2027", (long)MONTH, 202701);
	shot("c2");
	point(PX + 100, PY + 180, 0, 1);        /* the wheel up over it */
	check("the wheel up: December", (long)MONTH, 202612);
	click(PX + 18, PY + 90);                /* ◀ */
	check("◀: November", (long)MONTH, 202611);
	key(0x4F);
	key(0x4E);
	check("→, PgDn: January", (long)MONTH, 202701);
	key(0x50);
	key(0x4B);
	check("←, PgUp: November", (long)MONTH, 202611);
	key(0x4A);
	check("Home: this month", (long)MONTH, 202612);
	key(0x4B);
	click(PX + 118, PY + 272);              /* «Сегодня» */
	check("«Сегодня»: this month", (long)MONTH, 202612);
	key(41);
	check("Esc: closed", __mv_wm_menu_open(), 0);
	click(CLK);
	click(CLK);
	check("the clock again: closed", __mv_wm_menu_open(), 0);
	click(CLK);
	click(300, 400);
	check("a press outside: closed", __mv_wm_menu_open(), 0);

	rclick(CLK);
	check("the right button on the clock: its menu", __mv_wm_menu_open(), 3);
	shot("c3");
	click(700, 39);                         /* «Календарь» */
	check("  «Календарь»: the popover", __mv_wm_menu_open(), 5);
	key(41);
	rclick(CLK);
	__mv_wm_app_sent = 0;
	click(700, 71);                         /* «Настройки даты и времени…» */
	quiet(300);
	check("  «Настройки даты и времени…»: sent to the open Settings", __mv_wm_app_sent == st && st > 0, 1);
	quiet(800);
	shot("s1");                             /* Settings on «Дата и время» */
	check("Settings ended", mv_task_kill(st), 0);
	quiet(300);
	__mv_wm_quit(0);
	say("O39BAR END %d WRONG\n", bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
