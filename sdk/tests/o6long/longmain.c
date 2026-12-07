/* О6.4 o6long (a look first, no references yet): many programs at once - the Dock, the sign's Programs submenu,
 * Alt+Tab - with NPROG copies of Clock on o6apps' disk (tests/o6long/run.sh adds them). */
#ifndef NPROG
#define NPROG 16
#endif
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
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern hw_win_t __mv_wm_hw[8];
extern int32_t __mv_wm_clock_delta;
const char *__mv_wm_bar_name(void);
const char *__mv_wm_text(uint32_t id, const char *def);
int __mv_wm_titled(const char *t);
int __mv_wm_menu_open(void);
static int bad;
static void say(const char *f, ...)
{
	char b[600];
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
static void click(int x, int y) { point(x, y, 1); point(x, y, 0); quiet(250); }
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(300); }
static void shot(const char *name) { quiet(300); say("EMU SHOTS 1 %s\n", name); quiet(300); }
static mv_tid_t start(const char *path)
{
	const char *av[] = { path, 0 };
	struct mv_exec x = { sizeof x, path, av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&x);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	__mv_wm_clock_delta = 0;
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(200);
	char p[64];
	int n = 0;
	for (int k = 1; k <= NPROG; k++) {
		snprintf(p, sizeof p, "/disk/Programs/Clock%d.mvx", k);
		mv_tid_t t = start(p);
		if (t > 0) n++;
		else say("%s: %ld\n", p, (long)t);
		quiet(150);
	}
	check("the programs started", n, NPROG);
	quiet(1500);
	point(790, 300, 0);
	shot("l1");                             /* the Dock with them all */
	click(16, 10);
	check("the sign's menu", __mv_wm_menu_open(), 3);
	click(60, 71);                          /* Programs >: its submenu */
	quiet(500);
	shot("l2");
	keys("41 41u");
	say("EMU KEYS 226\n"); quiet(100);
	say("EMU KEYS 43 43u\n"); quiet(400);
	shot("l3");                             /* Alt+Tab */
	say("EMU KEYS 226u\n"); quiet(300);
	quiet(1500);                            /* the shots taken before the end */
	say("O6LONG END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
