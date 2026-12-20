/* О7.4 o7set: «Настройки» — Звук (OS-API 67, sketch o7-media.png F) on the fonts' disk in Russian with snd running
 * and /disk/System/Settings/sound.cfg "master = 207, midi = 60". Started on its 3rd row (argv "3": Звук): the
 * controls from the kernel (81 %: rounded, 60 %, both checks on); the master slider clicked at its middle (50 %: heard at once,
 * written 300 ms after); the synth's at 80 %; «Системные звуки» off, «Значок…» off (at once); «Проверить звук» (a
 * tone of its own: playcheck... setsndcheck.py checks it on --wav at master 128); the settings changed elsewhere
 * (mv_snd_set: 64, muted, as the top bar would): the page follows; Ctrl+W. Frames against references (setsndcheck.py). */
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
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern hw_win_t __mv_wm_hw[8];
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
static int cx, cy;
static void click(int x, int y) { point(cx + x, cy + y, 1); point(cx + x, cy + y, 0); quiet(250); }
#define SET_W 660
#define SET_H 440
static int set_at(void)
{
	for (int k = 0; k < 7; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == SET_W && __mv_wm_hw[k].h == SET_H) { cx = __mv_wm_hw[k].x + 1; cy = __mv_wm_hw[k].y + 25; return 1; }
	return 0;
}
static mv_tid_t app;
static void settled(void)               /* Settings idle (its time not growing for 300 ms) */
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
static void shot(const char *name)
{
	point(790, 590, 0);
	settled();
	say("SETSHOT %s %d %d\n", name, cx, cy);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static struct mv_snd_cfg got(void) { struct mv_snd_cfg c = { .size = sizeof c }; mv_snd_get(&c); return c; }
static int cfg_is(const char *want)
{
	char t[160] = { 0 };
	int32_t fd = mv_open("/disk/System/Settings/sound.cfg", MV_O_RDONLY, 0);
	if (fd >= 0) { mv_read(fd, t, sizeof t - 1); mv_close(fd); }
	return !strcmp(t, want);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	check("the snd task starts (sound.cfg: master 207, midi 60)", __mv_snd_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 18, MV_FONT_BOLD); mv_font_open(0, 12, 0);
	mv_font_open(0, 11, 0); mv_font_open(0, 11, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);
	struct mv_snd_cfg c = got();
	check("snd: master 207, midi 60, beep 1, icon 1", c.master == 207 && c.midi == 60 && c.beep && c.icon && !c.mute, 1);

	const char *av[] = { "Settings.mvx", "3", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Settings.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	int came = 0;
	for (int k = 0; k < 1500 && !(came = set_at()); k++) quiet(10);
	check("Settings.mvx 3: its window", came, 1);
	if (!came) goto end;
	shot("s1");                             /* 81 %, 60 %, both on */

	click(400 + 9 + 81, 68 + 9);            /* the master slider's middle: 50 % */
	c = got();
	check("master 50 %: 128 at once", (long)c.master, 128);
	quiet(500);
	check("  sound.cfg written after (master 128)", cfg_is("master = 128\nmute = 0\nmidi = 60\nbeep = 1\nicon = 1\nthru = 1\n"), 1);
	click(400 + 9 + 130, 108 + 9);          /* the synth's: 80 % */
	quiet(500);
	c = got();
	check("the synth 80 %", (long)c.midi, 80);
	click(197, 158);                        /* «Системные звуки» off */
	c = got();
	check("beep 0 at once, icon still 1", !c.beep && c.icon, 1);
	click(197, 194);                        /* «Значок…» off */
	c = got();
	check("beep 0, icon 0 at once", !c.beep && !c.icon, 1);
	check("  sound.cfg", cfg_is("master = 128\nmute = 0\nmidi = 80\nbeep = 0\nicon = 0\nthru = 1\n"), 1);
	shot("s2");
	say("TONE\n");
	click(197, 230);                        /* О25: «Играть с MIDI-клавиатуры» off, on */
	check("thru 0 at once, beep and icon as they were", cfg_is("master = 128\nmute = 0\nmidi = 80\nbeep = 0\nicon = 0\nthru = 0\n"), 1);
	click(197, 230);
	check("thru 1 again", cfg_is("master = 128\nmute = 0\nmidi = 80\nbeep = 0\nicon = 0\nthru = 1\n"), 1);
	click(265, 280);                        /* «Проверить звук»: 0.4 s */
	quiet(800);
	struct mv_snd_cfg m = got();
	m.master = 64; m.mute = 1;              /* as the top bar would */
	check("elsewhere: 64, muted", mv_snd_set(&m), 0);
	quiet(600);
	shot("s3");                             /* the page follows: 25 %, «без звука» */
	click(400 + 9 + 121, 68 + 9);           /* muted, the master slider moved (75 %): unmuted at once (user 2026-12-09) */
	c = got();
	check("muted, the slider moved: unmuted, 192, at once", !c.mute && c.master == 192, 1);
	check("  sound.cfg at once", cfg_is("master = 192\nmute = 0\nmidi = 80\nbeep = 0\nicon = 0\nthru = 1\n"), 1);
	say("EMU KEYS 224 26 26u 224u\n");      /* Ctrl+W */
	for (int k = 0; k < 300 && set_at(); k++) quiet(10);
	check("Ctrl+W: the window gone", set_at(), 0);
	quiet(300);
	check("  the program ended", __mv_alive(app), 0);
	check("  the settings as they were (Settings wrote nothing more)", cfg_is("master = 192\nmute = 0\nmidi = 80\nbeep = 0\nicon = 0\nthru = 1\n"), 1);
end:
	__mv_wm_quit(0);
	check("snd ends", __mv_snd_quit(), 0);
	say("O7SET END %d WRONG\n", bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
