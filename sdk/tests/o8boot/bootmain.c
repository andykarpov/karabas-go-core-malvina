/* О8.5 o8boot: the start with the boot screen, run by the boot ROM (--rom loader.rom; AUTORUN.MVX = this): the
 * loader showed /System/Boot.mvp and handed it over (MVX_F_BOOTPIC); the kernel kept its video memory (b1: still the
 * ROM's bar at 60 % and «Загрузка системы…» after fs started); wm took it as the desktop (b2: the same, no pointer;
 * K_BOOTPIC answers -1 now: taken); the steps (b3 «Sound…» 75 %, b4 «Desktop…» 90 %: the strip under the step
 * clean); the desktop on: /System/Wallpaper.mvp under the top bar and the Dock (b5). Without the files (the same
 * program, a disk without them): the old start - no boot screen, the steps do nothing, the gradient (n2, n5).
 * Frames: whole screens against ref/ (bootcheck.py). */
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
int32_t __mv_bootpic_take(void);
extern int32_t __mv_wm_clock_delta;
extern char __mv_wm_boot_ver[48];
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
static void shot(const char *name)
{
	quiet(200);
	say("BOOTSHOT %s\n", name);
	say("EMU SHOTS 1 %s\n", name);
	quiet(300);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	struct mv_stat st = { sizeof st };
	int pic = mv_stat("/disk/System/Boot.mvp", &st) == 0;
	say("o8boot: %s\n", pic ? "with the pictures" : "without the pictures");
	if (pic) shot("b1");                    /* the ROM's screen, the kernel running under it */
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(100);
	shot(pic ? "b2" : "n2");
	check("the boot screen: taken by wm (K_BOOTPIC: -1)", __mv_bootpic_take(), -1);
	check("step 1 (sound)", __mv_wm_boot(WM_BOOT_SOUND), 0);
	{                                       /* О55: the version, from the first step on; its pixels: bootcheck.py */
		struct mv_os_info oi = { .size = sizeof oi };
		char v[48];
		mv_os_info(&oi);
		if (oi.patch) snprintf(v, sizeof v, "Версия %d.%d.%d", (int)(oi.version >> 8), (int)(oi.version & 255), (int)oi.patch);
		else snprintf(v, sizeof v, "Версия %d.%d", (int)(oi.version >> 8), (int)(oi.version & 255));
		check(pic ? "  the version's line: the kernel's number" : "  no boot screen: no version", strcmp(__mv_wm_boot_ver, pic ? v : ""), 0);
	}
	if (pic) shot("b3");
	check("step 2 (desktop)", __mv_wm_boot(WM_BOOT_DESKTOP), 0);
	if (pic) shot("b4");
	check("a step past the last: refused", __mv_wm_boot(3), pic ? MV_EINVAL : 0);
	__mv_wm_clock_delta = (int32_t)(20 * 86400 + 18 * 3600 + 60 - mv_clock() % 86400);   /* 18:01 on the bar */
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(300);
	shot(pic ? "b5" : "n5");
	check("a step after the desktop: nothing", __mv_wm_boot(WM_BOOT_SOUND), 0);
	quiet(100);
	__mv_wm_quit(0);
	__mv_fs_quit();
	say("O8BOOT END %d WRONG\n", bad);
	return 0;
}
