/* О6.3 o6en: the system in English, its built-in language (no locale.cfg; the user 2026-12-07): Settings' three pages,
 * Files with its File menu and the context menu of the empty place, Programs (Apps.mvx), the sign's menu, the desktop.
 * The texts checked by the windows' titles and wm's; the frames en_*.png are for a look (tests/o6en/run.sh). */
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
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = got && !strcmp(got, want);
	say("%-60s %s / %s  %s\n", what, got ? got : "(none)", want, ok ? "ok" : "WRONG");
	if (!ok) bad++;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static void point(int x, int y, int buttons)
{
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
static void click(int x, int y) { point(x, y, 1); point(x, y, 0); quiet(250); }
static void rclick(int x, int y) { point(x, y, 2); point(x, y, 0); quiet(250); }
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(300); }
static void shot(const char *name) { quiet(300); say("EMU SHOTS 1 %s\n", name); quiet(300); }
static int wait_title(const char *t) { for (int k = 0; k < 1500; k++) { if (__mv_wm_titled(t)) return 1; quiet(10); } return 0; }
static int gone_title(const char *t) { for (int k = 0; k < 500; k++) { if (!__mv_wm_titled(t)) return 1; quiet(10); } return 0; }
static mv_tid_t start(const char *path)
{
	const char *av[] = { path, 0 };
	struct mv_exec x = { sizeof x, path, av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&x);
}
static int win_at(int w, int h, int *x, int *y)   /* a window by its size (with its frame): its content's corner */
{
	for (int k = 0; k < 7; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == w && __mv_wm_hw[k].h == h) { *x = __mv_wm_hw[k].x + 1; *y = __mv_wm_hw[k].y + 25; return 1; }
	return 0;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	mv_unlink("/disk/System/Settings/locale.cfg");
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	int64_t clk0 = mv_clock();
	uint64_t us0 = mv_time_us();
	mv_clock_set((int64_t)20794 * 86400 + 15 * 3600 + 42 * 60);   /* 2026-12-07 15:42 */
	__mv_wm_clock_delta = 0;
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 18, MV_FONT_BOLD); mv_font_open(0, 12, 0);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(200);
	check_s("no locale.cfg: lang en", mv_lang(), "en");
	check_s("wm: no catalog in English (its built-in texts)", __mv_wm_text(1, "?"), "?");
	shot("en_desk");

	/* Settings */
	mv_tid_t s = start("/disk/Programs/Settings.mvx");
	check("Settings: Settings — Language and keyboard", wait_title("Settings — Language & keyboard"), 1);
	int x, y;
	check("  its window", win_at(660, 440, &x, &y), 1);
	quiet(400);
	check_s("  the bar: Settings", __mv_wm_bar_name(), "Settings");
	point(790, 590, 0);
	shot("en_set1");
	click(x + 80, y + 16 + 24);
	check("  Date and time", wait_title("Settings — Date and time"), 1);
	point(790, 590, 0);
	shot("en_set2");
	click(x + 80, y + 16 + 72);
	check("  About", wait_title("Settings — About"), 1);
	point(790, 590, 0);
	shot("en_set3");
	keys("224 26 26u 224u");
	check("  Ctrl+W: gone", gone_title("Settings — About"), 1);
	quiet(300);
	check("  ended", __mv_alive(s), 0);

	/* Files */
	mv_tid_t f = start("/disk/Programs/Files.mvx");
	check("Files: Files — /disk", wait_title("Files — /disk"), 1);
	quiet(600);
	point(790, 590, 0);
	shot("en_files");
	keys("67 67u");                         /* F10: the bar's first menu, File */
	check("  F10: its File menu", __mv_wm_menu_open(), 1);
	shot("en_files_menu");
	keys("41 41u");
	int fx, fy;
	check("  its window", win_at(700, 476, &fx, &fy), 1);
	rclick(fx + 500, fy + 400);             /* a file: Open, Open with, Cut... */
	check("  the right button on a file: a menu", __mv_wm_menu_open(), 2);
	shot("en_files_ctx");
	keys("41 41u");
	click(fx + 80, fy + 183);               /* PLACES: Documents (3 files): room below them */
	check("  Documents", wait_title("Files — /disk/Documents"), 1);
	rclick(fx + 500, fy + 300);
	check("  the right button on the empty place: a menu", __mv_wm_menu_open(), 2);
	shot("en_files_ctx2");
	keys("41 41u");
	keys("224 26 26u 224u");
	check("  Ctrl+W: gone", gone_title("Files — /disk/Documents"), 1);
	quiet(300);
	check("  ended", __mv_alive(f), 0);

	/* the sign's menu, Programs */
	click(16, 10);
	check("the sign's menu", __mv_wm_menu_open(), 3);
	shot("en_sign");
	keys("41 41u");
	mv_tid_t a = start("/disk/System/Apps.mvx");
	check("Programs", wait_title("Programs"), 1);
	quiet(400);
	point(790, 590, 0);
	shot("en_apps");
	keys("41 41u");
	check("  Esc: gone", gone_title("Programs"), 1);
	quiet(300);
	check("  ended", __mv_alive(a), 0);

	mv_clock_set(clk0 + (int64_t)((mv_time_us() - us0) / 1000000));
	say("O6EN END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
