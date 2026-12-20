/* О7.4 o7vol: the volume in wm's top bar (OS-API 67 E, sketch o7-media.png E, «без звука» variant Б of 2026-12-09)
 * on the fonts' disk with snd running and sound.cfg "master = 192, midi = 60": the speaker left of the keymap; the
 * wheel over it +5 % (heard at once, written 1 s after the last notch); a press opens the popover (80 %); «Без звука»
 * (at once, written; the icon crossed out; the level kept); the slider pressed at 50 % (unmuted, written at once) and
 * dragged to 25 %, written on the release; Esc closes; opened again, a press outside closes; ↑ in it +5 %, written on
 * the close; the icon off by mv_snd_set (as «Настройки»): gone; snd ended: gone. Frames: the bar's right part with the
 * popover against ref/ (volcheck.py). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "snd.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_snd_start(void);
mv_err_t __mv_snd_quit(void);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern int32_t __mv_wm_clock_delta;
int __mv_wm_menu_open(void);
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
static void shot(const char *name)
{
	quiet(200);
	say("VOLSHOT %s\n", name);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static struct mv_snd_cfg got(void) { struct mv_snd_cfg c = { .size = sizeof c }; mv_snd_get(&c); return c; }
static char cfg[160];
static const char *cfg_now(void)
{
	memset(cfg, 0, sizeof cfg);
	int32_t fd = mv_open("/disk/System/Settings/sound.cfg", MV_O_RDONLY, 0);
	if (fd >= 0) { mv_read(fd, cfg, sizeof cfg - 1); mv_close(fd); }
	return cfg;
}
static void cfg_is(const char *what, const char *want) { check(what, !strcmp(cfg_now(), want), 1); }
#define ICON 695, 12                    /* the speaker (SW - 118 .. SW - 92) */
#define PX (800 - 156)                  /* the popover */
#define PY 24
#define KNOB(p) (PY + 155 - (p) * 112 / 100)

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	check("the snd task starts (sound.cfg: master 192, midi 60)", __mv_snd_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	__mv_wm_clock_delta = (int32_t)(20 * 86400 + 18 * 3600 + 60 - mv_clock() % 86400);   /* 18:01 on the bar */
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0); mv_font_open(0, 12, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(300);
	shot("v1");                             /* the speaker */

	point(ICON, 0, 1);                      /* the wheel up over it */
	quiet(100);
	check("the wheel +1 over the icon: 80 % at once (204)", (long)got().master, 204);
	cfg_is("  sound.cfg not yet", "master = 192\nmidi = 60\n");
	quiet(1300);
	cfg_is("  written 1 s after", "master = 204\nmute = 0\nmidi = 60\nbeep = 1\nicon = 1\nthru = 1\n");

	click(ICON);
	check("a press on the icon: the popover", __mv_wm_menu_open(), 4);
	shot("v2");                             /* 80 % */
	click(PX + 30, PY + 214 - 26);          /* «Без звука» */
	struct mv_snd_cfg c = got();
	check("«Без звука»: muted at once, the level kept", c.mute && c.master == 204, 1);
	cfg_is("  written at once", "master = 204\nmute = 1\nmidi = 60\nbeep = 1\nicon = 1\nthru = 1\n");
	shot("v3");                             /* «без звука», crossed out */
	point(PX + 51, KNOB(50), 1, 0);         /* the slider pressed at 50 % */
	c = got();
	check("the slider pressed at 50 %: unmuted, 128", !c.mute && c.master == 128, 1);
	cfg_is("  the unmute written at once", "master = 128\nmute = 0\nmidi = 60\nbeep = 1\nicon = 1\nthru = 1\n");
	point(PX + 51, KNOB(25), 1, 0);         /* dragged to 25 % */
	check("  dragged to 25 %: 64 at once", (long)got().master, 64);
	cfg_is("  not written while held", "master = 128\nmute = 0\nmidi = 60\nbeep = 1\nicon = 1\nthru = 1\n");
	point(PX + 51, KNOB(25), 0, 0);
	cfg_is("  written on the release", "master = 64\nmute = 0\nmidi = 60\nbeep = 1\nicon = 1\nthru = 1\n");
	check("  still open", __mv_wm_menu_open(), 4);
	shot("v4");                             /* 25 % */
	say("EMU KEYS 41 41u\n");               /* Esc */
	quiet(200);
	check("Esc: closed", __mv_wm_menu_open(), 0);
	click(ICON);
	say("EMU KEYS 82 82u\n");               /* ↑: 30 % */
	quiet(200);
	check("opened again, ↑: 30 % (76)", (long)got().master, 76);
	click(400, 300);
	check("a press outside: closed", __mv_wm_menu_open(), 0);
	cfg_is("  written on the close", "master = 76\nmute = 0\nmidi = 60\nbeep = 1\nicon = 1\nthru = 1\n");
	click(ICON);
	click(ICON);
	check("its icon again: closed", __mv_wm_menu_open(), 0);

	c = got();
	c.icon = 0;                             /* as «Настройки» */
	check("the icon off elsewhere", mv_snd_set(&c), 0);
	quiet(200);
	shot("v5");                             /* no speaker */
	click(ICON);
	check("  no icon: a press there opens nothing", __mv_wm_menu_open(), 0);
	c.icon = 1;
	mv_snd_set(&c);
	quiet(200);
	click(ICON);
	check("  on again: it opens", __mv_wm_menu_open(), 4);
	check("snd ends", __mv_snd_quit(), 0);
	quiet(200);
	check("  snd gone: the popover closed", __mv_wm_menu_open(), 0);
	shot("v6");                             /* no speaker */
	__mv_wm_quit(0);
	say("O7VOL END %d WRONG\n", bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
