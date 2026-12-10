/* Б1.1 b1calc: Calculator.mvx («Калькулятор», sketch docs/sketches/b11-calc.png) on the fonts' disk in Russian, no
 * calc.cfg: standard 260 x 388; 1 2 5 * 8 = by the keyboard (c1); Ctrl+2 scientific 546 x 324: 2 ^ 1 0 =, 3 0 and the
 * mouse on sin (c2); Ctrl+3 programmer 566 x 396: F F & 3 C = (c3), the mouse on bit 0 (c4); Ctrl+1, Ctrl+H: the
 * history beside (c5); the close button: the program ends, calc.cfg written. Frames: calccheck.py against ref/ (cropped
 * by CALCSHOT x y w h); the settings file printed (CALCCFG lines) against ref/calc.cfg. */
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
extern hw_win_t __mv_wm_hw[8];
int __mv_wm_titled(const char *t);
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
static int win_of(int w, int h)         /* the window of the content w x h within 3 s */
{
	for (int t = 0; t < 300; t++) {
		for (int k = 0; k < 7; k++)
			if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == w + 2 && __mv_wm_hw[k].h == h + 26) {
				wx = __mv_wm_hw[k].x; wy = __mv_wm_hw[k].y; ww = __mv_wm_hw[k].w; wh = __mv_wm_hw[k].h;
				return 1;
			}
		quiet(10);
	}
	return 0;
}
static void click(int x, int y) { point(wx + 1 + x, wy + 25 + y, 1); point(wx + 1 + x, wy + 25 + y, 0); quiet(150); }
static mv_tid_t app;
static void settled(void)               /* the Calculator idle (its time not growing for 300 ms) */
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
	point(790, 590, 0);
	settled();
	say("CALCSHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static int titled(const char *t)
{
	for (int k = 0; k < 300; k++) { if (__mv_wm_titled(t)) return 1; quiet(10); }
	return 0;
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

	const char *av[] = { "Calculator.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Calculator.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	uint64_t t0 = mv_time_us();
	app = mv_exec(&x);
	int came = 0;
	for (int k = 0; k < 10 && !(came = win_of(260, 388)); k++) ;
	say("cost: Calculator.mvx started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("Calculator.mvx starts: standard, 260 x 388", came, 1);
	if (!came) goto end;
	check("  titled Калькулятор", titled("Калькулятор"), 1);
	settled();
	keys("30 30u 31 31u 34 34u");                                   /* 1 2 5 * 8 = (the window's queue: 16 events) */
	keys("225 37 37u 225u 37 37u");
	keys("46 46u");
	shot("c1", wx, wy, ww, wh);

	keys("224 31 31u 224u");                                        /* Ctrl+2 */
	check("Ctrl+2: scientific, 546 x 324", win_of(546, 324), 1);
	check("  titled Калькулятор — инженерный", titled("Калькулятор — инженерный"), 1);
	settled();
	keys("31 31u 225 35 35u 225u");                                 /* 2 ^ 1 0 = */
	keys("30 30u 39 39u 46 46u");
	keys("32 32u 39 39u");                                          /* 3 0 */
	click(8 + 27, 160 + 18);                                        /* sin */
	shot("c2", wx, wy, ww, wh);

	keys("224 32 32u 224u");                                        /* Ctrl+3 */
	check("Ctrl+3: programmer, 566 x 396", win_of(566, 396), 1);
	settled();
	keys("9 9u 9 9u 225 36 36u 225u");                              /* F F & 3 C = (HEX: the first base) */
	keys("32 32u 6 6u 46 46u");
	shot("c3", wx, wy, ww, wh);
	click(310 + 7 * 30 + 4 + 13, 156 + 3 * 52 + 16 + 13);          /* bit 0 */
	shot("c4", wx, wy, ww, wh);

	keys("224 30 30u 224u");                                        /* Ctrl+1 */
	check("Ctrl+1: standard again", win_of(260, 388), 1);
	keys("224 11 11u 224u");                                        /* Ctrl+H */
	int mx = wx, my = wy, mw = ww, mh = wh;
	check("Ctrl+H: the history, 200 x 388", win_of(200, 388), 1);
	check("  beside the window, 10 px right, at its top", wx == mx + mw + 10 && wy == my, 1);
	shot("c5", mx, my, wx + ww - mx, mh);

	point(mx + mw - 1 - 12, my + 12, 1);                            /* the window's close button */
	point(mx + mw - 1 - 12, my + 12, 0);
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
	check("the close button: the program ended", __mv_alive(app), 0);
	check("  its windows gone", win_of(260, 388) || win_of(200, 388), 0);
	static char t[2000];
	int32_t fd = mv_open("/disk/System/Settings/calc.cfg", MV_O_RDONLY, 0), n = 0;
	check("  calc.cfg written", fd >= 0, 1);
	if (fd >= 0) { n = mv_read(fd, t, sizeof t - 1); mv_close(fd); }
	t[n > 0 ? n : 0] = 0;
	for (char *p = t, *e; *p; p = e + 1) {
		if (!(e = strchr(p, '\n'))) break;
		*e = 0;
		say("CALCCFG %s\n", p);
	}
end:
	say("B1CALC END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
