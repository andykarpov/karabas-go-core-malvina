/* О67 o67zx: View.mvx with the ZX Spectrum's pictures of gen.py show in /disk/Pics: a.scr (doubled, the window grown to it), 100 %, back to
 * 200 %, over it none; → b.bsc, c.hrg, d.grf, e.mg1 (320 x 240 doubled), f.mg1 (not a picture); the memory back at the end. */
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
static int cx, cy, cw_, ch_;
static int view_at(void)                /* the content of the only wide window that is not the desktop's */
{
	for (int k = 0; k < 7; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w >= 562 && __mv_wm_hw[k].w < 800 && __mv_wm_hw[k].h >= 402) {
			cx = __mv_wm_hw[k].x + 1; cy = __mv_wm_hw[k].y + 25; cw_ = __mv_wm_hw[k].w - 2; ch_ = __mv_wm_hw[k].h - 26;
			return 1;
		}
	return 0;
}
static mv_tid_t app;
static int tasks_of_app(void)
{
	uint32_t ids[64];
	int32_t n = mv_task_list(ids, 64), c = 0;
	for (int32_t k = 0; k < n && k < 64; k++) {
		struct mv_task_info ti = { .size = sizeof ti };
		if (mv_task_info((mv_tid_t)ids[k], &ti) == 0 && ti.process == app && ti.state != MV_TASK_DONE) c++;
	}
	return c;
}
static long settled(void)               /* View's window task idle (its time not growing for 300 ms): ms it took */
{
	uint64_t t0 = mv_time_us(), us = ~0ull;
	int still = 0;
	for (int k = 0; k < 600 && still < 3; k++) {
		quiet(100);
		struct mv_task_info ti = { .size = sizeof ti };
		if (mv_task_info(app, &ti)) return -1;
		still = ti.cpu_us == us ? still + 1 : 0;
		us = ti.cpu_us;
	}
	return still >= 3 ? (long)((mv_time_us() - t0) / 1000) - 300 : -1;
}
static long keys(const char *s) { say("EMU KEYS %s\n", s); quiet(150); return settled(); }
static int titled(const char *t)        /* the title within 3 s */
{
	for (int k = 0; k < 300; k++) { if (__mv_wm_titled(t)) return 1; quiet(10); }
	return 0;
}
static long loaded(void)                /* the load over: ms it took (from now), -1: not in 60 s (polled each 100 ms:
                                         * mv_task_info counts the stacks' use, not cheap) */
{
	uint64_t t0 = mv_time_us();
	int seen = 0;
	for (int k = 0; k < 600; k++) {
		int n = tasks_of_app();
		long ms = (long)((mv_time_us() - t0) / 1000);
		if (n == 2) seen = 1;
		else if (n == 1 && (seen || ms > 1500)) { quiet(300); return ms; }
		quiet(100);
	}
	return -1;
}
static void shot(const char *name, int w, int h)        /* the window idle, its content w x h, on the screen */
{
	point(790, 590, 0);
	settled();
	check(name, view_at() && cw_ == w && ch_ == h && cx >= 1 && cy >= 25 && cy + ch_ < 600, 1);
	say("O65SHOT %s %d %d %d %d\n", name, cx - 1, cy - 25, cw_ + 2, ch_ + 26);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static void next(const char *title)
{
	keys("79 79u");
	check(title, titled(title), 1);
	check("  loaded", loaded() >= 0, 1);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0);
	mv_font_open(0, 11, 0); mv_font_open(0, 11, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);
	struct mv_mem_info m0 = { .size = sizeof m0 }, m1 = m0;
	mv_mem_info(&m0);
	const char *av[] = { "View.mvx", "/disk/Pics/a.scr", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/View.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	int came = 0;
	for (int k = 0; k < 1500 && !(came = view_at()); k++) quiet(10);
	check("View.mvx starts", came, 1);
	if (!came) goto end;
	check("Просмотр — a.scr", titled("Просмотр — a.scr"), 1);
	long ms = loaded();
	say("cost: a.scr loaded and shown: %ld ms\n", ms);
	check("  loaded", ms >= 0, 1);
	shot("s1", 560, 410);
	keys("30 30u");                         /* 1: 100 %, 256 x 192 */
	shot("s2", 560, 410);
	keys("46 46u");                         /* =: 200 % */
	keys("46 46u");                         /* no more */
	shot("s3", 560, 410);
	next("Просмотр — b.bsc");
	shot("s4", 560, 410);
	next("Просмотр — c.hrg");
	keys("46 46u");                         /* =: not doubled, over 100 % none */
	shot("s5", 560, 410);
	next("Просмотр — d.grf");
	shot("s6", 560, 419);
	next("Просмотр — e.mg1");
	shot("s7", 640, 506);
	next("Просмотр — f.mg1");
	shot("s8", 640, 506);
	say("EMU KEYS 74 74u 79 79u\n");        /* Home and at once →: a load stopped */
	quiet(150);
	check("Home, →: b.bsc", titled("Просмотр — b.bsc"), 1);
	loaded();
	check("  the loaders ended", tasks_of_app(), 1);
	keys("224 26 26u 224u");                /* Ctrl+W */
	for (int k = 0; k < 300 && view_at(); k++) quiet(10);
	quiet(300);
	check("Ctrl+W: the program ended", __mv_alive(app), 0);
	mv_mem_info(&m1);
	check("  the video memory back", (long)m1.vram_free, (long)m0.vram_free);
end:
	say("O67ZX END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
