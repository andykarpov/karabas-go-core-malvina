/* О7.3 o7view: View.mvx («Просмотр», sketches o7-media.png D, o7-view.png) on the fonts' disk in Russian with
 * /disk/Pics of viewcheck.py: a.png 900 x 501, b.bmp 700 x 450 (bottom up), c.jpg 200 x 120, z.png (not a picture), notes.txt.
 * Started as Files starts it (argv[1] = /disk/Pics/a.png): by the window (62 %); 1: 100 % with the bars; ↓ ↓ Shift+→:
 * scrolled; −: 67 %; − −: 33 %; → b.bmp (by the window: its rows come bottom up, reduced at the end); End: z.png
 * («Не картинка»); ← c.jpg; Home a.png and at once →:
 * a's load stopped, b.bmp; Ctrl+W. Frames: viewcheck.py draws the window from the pictures and compares them.
 * A load is over when its loader task ended (the picture's surface is the process's, correction 66). The video memory
 * with b.bmp shown the same twice: the pictures left are freed. */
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
#define VIEW_W (560 + 2)                /* the window with its frame */
#define VIEW_H (376 + 26)
static int cx, cy;
static int view_at(void)
{
	for (int k = 0; k < 7; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == VIEW_W && __mv_wm_hw[k].h == VIEW_H) { cx = __mv_wm_hw[k].x + 1; cy = __mv_wm_hw[k].y + 25; return 1; }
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
static void shot(const char *name)      /* when View's window task is idle (a zoom may run after the load) */
{
	point(790, 590, 0);
	settled();
	say("VIEWSHOT %s %d %d\n", name, cx, cy);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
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

	const char *av[] = { "View.mvx", "Pics/a.png", 0 };   /* relative, from the folder /disk (as the shell gives it: О7.5) */
	struct mv_exec x = { sizeof x, "/disk/Programs/View.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	uint64_t t0 = mv_time_us();
	app = mv_exec(&x);
	int came = 0;
	for (int k = 0; k < 1500 && !(came = view_at()); k++) quiet(10);
	say("cost: View.mvx started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("View.mvx starts: its window 560 x 376", came, 1);
	if (!came) goto end;
	check("  titled Просмотр — a.png", titled("Просмотр — a.png"), 1);
	long ms = loaded();
	say("cost: a.png 900 x 501 loaded and shown by the window: %ld ms\n", ms);
	check("  a.png loaded", ms >= 0, 1);
	check("  its loader ended", tasks_of_app(), 1);
	settled();
	shot("v1");
	keys("30 30u");                         /* 1: 100 % */
	shot("v2");
	keys("81 81u");                         /* ↓ ↓ Shift+→ */
	keys("81 81u");
	keys("225 79 79u 225u");
	shot("v3");
	keys("46 46u");                         /* =: over 100 % none */
	ms = keys("45 45u");                    /* −: 67 % */
	say("cost: 900 x 501 zoomed to 67 %% (by the window's task): %ld ms\n", ms);
	shot("v4");
	keys("45 45u");                         /* − −: 50, 33 % (sums of 9: divided, not shifted) */
	keys("45 45u");
	shot("v9");
	keys("79 79u");                         /* →: b.bmp */
	check("→: Просмотр — b.bmp", titled("Просмотр — b.bmp"), 1);
	check("  b.bmp loaded", loaded() >= 0, 1);
	shot("v5");
	struct mv_mem_info mb = { .size = sizeof mb };
	mv_mem_info(&mb);
	keys("77 77u");                         /* End: z.png, not a picture */
	check("End: Просмотр — z.png", titled("Просмотр — z.png"), 1);
	loaded();
	shot("v6");
	keys("80 80u");                         /* ←: c.jpg */
	check("←: Просмотр — c.jpg", titled("Просмотр — c.jpg"), 1);
	check("  c.jpg loaded", loaded() >= 0, 1);
	shot("v7");
	say("EMU KEYS 74 74u 79 79u\n");        /* Home and at once →: a's load stopped */
	quiet(150);
	check("Home, →: Просмотр — b.bmp", titled("Просмотр — b.bmp"), 1);
	t0 = mv_time_us();
	ms = loaded();
	say("cost: a.png's load stopped, b.bmp shown: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("  b.bmp loaded (a.png's load stopped: not waited out)", ms >= 0 && ms < 8000, 1);
	check("  a.png's loader ended, b.bmp's too", tasks_of_app(), 1);
	mv_mem_info(&m1);
	check("  the video memory as at b.bmp before (a, z, c freed)", (long)m1.vram_free, (long)mb.vram_free);
	shot("v8");
	keys("224 26 26u 224u");                /* Ctrl+W */
	for (int k = 0; k < 300 && view_at(); k++) quiet(10);
	check("Ctrl+W: the window gone", view_at(), 0);
	quiet(300);
	check("  the program ended", __mv_alive(app), 0);
	mv_mem_info(&m1);
	check("  the video memory back", (long)m1.vram_free, (long)m0.vram_free);
end:
	say("O7VIEW END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
