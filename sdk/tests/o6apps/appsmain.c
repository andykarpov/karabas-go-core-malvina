/* О6.1 o6apps: "Все программы…" (OS-API 61; sketch o6-launch.png B): the sign's item now on (Apps.mvx on the
 * disk), chosen: the window "Программы" in the middle with the programs of /disk/Programs in a grid (not the
 * file that is not MVX2), the first selected; arrows move the selection (down to the third row: scrolled),
 * Ctrl+2 / Ctrl+1 the icons 32 / 48; a double click on a program starts it and the window closes, its
 * process ends; open again, Esc: closed; four programs: no scroll bar. Frames: appscheck.py (the window's content). */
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
extern int32_t __mv_wm_sys_started;
extern mv_tid_t __mv_wm_sys_last;
extern hw_win_t __mv_wm_hw[8];
extern int32_t __mv_wm_clock_delta;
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
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(150); }
static int window_at(int x, int y)
{
	for (int k = 0; k < 7; k++) if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].x == x && __mv_wm_hw[k].y == y) return 1;
	return 0;
}
static int apps_at(int *x, int *y)      /* the window "Программы": 456 x 330 with its frame */
{
	for (int k = 0; k < 7; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == 456 && __mv_wm_hw[k].h == 330) { *x = __mv_wm_hw[k].x; *y = __mv_wm_hw[k].y; return 1; }
	return 0;
}
static int wait_apps(int want, int *x, int *y)
{
	for (int k = 0; k < 1500; k++) { if (apps_at(x, y) == want) return 1; quiet(10); }
	return 0;
}
static int ended(mv_tid_t p)
{
	for (int k = 0; k < 300 && __mv_alive(p); k++) quiet(10);
	return !__mv_alive(p);
}
static void shot(const char *name, int x, int y, int size, int value, int top, int n)
{
	point(790, 300, 0);                     /* the pointer away (no hover) */
	say("APPSHOT %s %d %d %d %d %d %d\n", name, x + 1, y + 1 + 24, size, value, top, n);
	say("EMU SHOTS 1 %s\n", name);
	quiet(100);
}
static void cost(mv_tid_t p, const char *k, const char *what)   /* keys sent; p's CPU time till it waits */
{
	struct mv_task_info ti = { sizeof ti };
	mv_task_info(p, &ti);
	uint64_t c0 = ti.cpu_us, c1 = c0, t0 = mv_time_us(), t1 = t0;
	say("EMU KEYS %s\n", k);
	for (int n = 0, still = 0; n < 400 && still < 5; n++) {
		quiet(20);
		mv_task_info(p, &ti);
		if (ti.cpu_us != c1) { c1 = ti.cpu_us; t1 = mv_time_us(); still = 0; } else still++;
	}
	say("cost: %s: CPU %lu ms, done after %lu ms\n", what, (unsigned long)((c1 - c0) / 1000), (unsigned long)((t1 - t0) / 1000));
}
static void open_apps(void)
{
	click(16, 12);
	extern int __mv_wm_menu_open(void);
	for (int k = 0; k < 300 && __mv_wm_menu_open() <= 0; k++) quiet(10);   /* О29: put off while wm's task reads the programs */
	click(60, 23 + 72);                     /* "Все программы…" */
}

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

	int x = 0, y = 0;
	open_apps();
	uint64_t t0 = mv_time_us();
	int came = wait_apps(1, &x, &y);
	say("cost: Apps.mvx started, its window came (10 programs): %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("\"Все программы…\" (on: Apps.mvx on the disk) chosen: its window comes", came, 1);
	mv_tid_t apps = __mv_wm_sys_last;
	check("  in the middle (172 of 800)", x, 172);
	quiet(300);
	shot("a1", x, y, 48, 0, 0, 10);

	keys("79 79u");                         /* right: 1 */
	keys("81 81u");                         /* down: 5 */
	keys("81 81u");                         /* down: 9, the third row: scrolled by one */
	shot("a2", x, y, 48, 9, 1, 10);
	cost(apps, "224 31 31u 224u", "Ctrl+2, the icons 32 of 10 programs made and drawn");   /* 32, all in two rows */
	shot("a3", x, y, 32, 9, 0, 10);
	cost(apps, "224 30 30u 224u", "Ctrl+1, the grid drawn again with the icons 48");   /* 48 again, the selection kept in sight */
	keys("74 74u");                         /* Home: the first */
	shot("a4", x, y, 48, 0, 0, 10);

	/* a double click on "Рисовалка" (second; with the scroll bar the columns from 7) */
	int cx = x + 1 + 7 + 106 + 53, cy = y + 25 + 15 + 44;
	int s0 = __mv_wm_sys_started;
	point(cx, cy, 1); point(cx, cy, 0); point(cx, cy, 1); point(cx, cy, 0);
	int ok = 0;
	for (int k = 0; k < 300 && !ok; k++) { quiet(10); ok = window_at(120, 330); }
	check("a double click on \"Рисовалка\": its window comes", ok, 1);
	check("  the window \"Программы\" gone, Apps ended", wait_apps(0, &x, &y) && ended(apps), 1);
	check("  started by Apps, not the server", __mv_wm_sys_started, s0);
	mv_tid_t paint = -1;
	{
		struct mv_task_info ti = { sizeof ti };
		for (mv_tid_t p = 1; p < 4096; p++)
			if (p != apps && __mv_alive(p) && mv_task_info(p, &ti) == 0 && !strcmp(ti.name, "Рисовалка")) paint = p;
	}

	open_apps();
	check("opened again", wait_apps(1, &x, &y), 1);
	apps = __mv_wm_sys_last;
	quiet(200);
	keys("41 41u");
	check("  Esc: the window gone, Apps ended", wait_apps(0, &x, &y) && ended(apps), 1);

	/* four programs (the copies of Clock deleted): no scroll bar, the columns from 15 */
	static const char *const copies[] = { "Clock1", "Clock2", "Clock3", "Clock4", "Clock5", "Games/Clock6" };   /* Б1.9: the sixth in Games */
	int gone = 0;
	static uint8_t buf[4096];
	say("EMU MEDIA sd2 swap\n");            /* О23.4: the six copied onto the card, and the Paint that stays */
	quiet(1500);
	mv_mkdir("/sd2/malvina", 0755); mv_mkdir("/sd2/malvina/Programs", 0755); mv_mkdir("/sd2/malvina/Programs/Games", 0755);
	for (int k = 0; k < 7; k++) {
		char p[64], q[64];
		snprintf(p, sizeof p, "/disk/Programs/%s.mvx", k < 6 ? copies[k] : "Paint");
		snprintf(q, sizeof q, "/sd2/malvina/Programs/%s.mvx", k < 6 ? copies[k] : "PAINT");
		int32_t in = mv_open(p, MV_O_RDONLY, 0), out = mv_open(q, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644), n;
		while (in >= 0 && out >= 0 && (n = mv_read(in, buf, sizeof buf)) > 0) mv_write(out, buf, (uint32_t)n);
		mv_close(in); mv_close(out);
	}
	say("EMU MEDIA sd2 eject\n");
	quiet(1500);
	for (int k = 0; k < 6; k++) {
		char p[48];
		snprintf(p, sizeof p, "/disk/Programs/%s.mvx", copies[k]);
		gone += mv_unlink(p) == 0;
	}
	check("the 6 copies of Clock deleted", gone, 6);
	open_apps();
	check("  opened again: its window", wait_apps(1, &x, &y), 1);
	apps = __mv_wm_sys_last;
	quiet(300);
	shot("a5", x, y, 48, 0, 0, 4);
	keys("41 41u");
	check("  Esc: closed", wait_apps(0, &x, &y) && ended(apps), 1);

	say("EMU MEDIA sd2 insert\n");
	quiet(1500);
	open_apps();
	check("the card in: its six with the four, Paint once: its window", wait_apps(1, &x, &y), 1);
	apps = __mv_wm_sys_last;
	quiet(600);
	shot("a6", x, y, 48, 0, 0, 10);
	keys("41 41u");
	check("  Esc: closed", wait_apps(0, &x, &y) && ended(apps), 1);

	if (paint > 0) { mv_task_kill(paint); ended(paint); }
	say("O6APPS END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
