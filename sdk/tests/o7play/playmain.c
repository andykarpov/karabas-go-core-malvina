/* О7.4 o7play: Play.mvx («Проигрыватель», sketch o7-media.png A..C) on the fonts' disk in Russian with /disk/Snd of
 * playcheck.py: a.wav, b.wav, c.mod, d.mid, e.wav (24 bit), z.mod (not a module), notes.txt. Started as Files starts it
 * (argv[1] = Snd/a.wav, relative): played to its end (stopped at 0:00); PgDn b.wav, the Stop button, →: 0:05 stopped;
 * Space: played from there, Space Space: paused, on; PgDn c.mod (the window taller) to its end, →
 * Space: from 0:05 to its end; PgDn d.mid to its
 * end; PgDn e.wav («не играется»); PgDn z.mod; two voices taken here, a.wav opened again (MV_EV_OPEN): «Звук занят»;
 * Ctrl+W. The sound (--wav) and the MIDI out (--midi): playcheck.py; the frames: playcheck.py draws the window. */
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
static void point(int x, int y, int buttons, int wheel)
{
	say("EMU MOUSE %d %d %d %d\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons, wheel);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
#define PLAY_W (418 + 2)                /* the window with its frame: a WAV 170 high, MOD / MIDI 242 */
static int cx, cy, ch;
static int play_at(void)
{
	for (int k = 0; k < 7; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == PLAY_W && (__mv_wm_hw[k].h == 170 + 26 || __mv_wm_hw[k].h == 242 + 26)) {
			cx = __mv_wm_hw[k].x + 1; cy = __mv_wm_hw[k].y + 25; ch = __mv_wm_hw[k].h - 26;
			return 1;
		}
	return 0;
}
static mv_tid_t app;
static long settled(void)               /* the player idle (its time not growing for 300 ms): ms it took */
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
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(150); }
static int titled(const char *t)
{
	for (int k = 0; k < 300; k++) { if (__mv_wm_titled(t)) return 1; quiet(10); }
	return 0;
}
static void shot_now(const char *name)  /* while playing (never idle): at once */
{
	point(790, 590, 0, 0);
	play_at();
	say("PLAYSHOT %s %d %d %d\n", name, cx, cy, ch);
	say("EMU SHOTS 1 %s\n", name);
}
static void shot(const char *name, const char *file, int state, int focus)   /* the window idle: its frame, what playcheck draws */
{
	point(790, 590, 0, 0);
	settled();
	play_at();
	say("PLAYSHOT %s %d %d %d %s %d %d\n", name, cx, cy, ch, file, state, focus);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	check("the snd task starts", __mv_snd_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0);
	mv_font_open(0, 11, 0); mv_font_open(0, 11, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);
	struct mv_mem_info m0 = { .size = sizeof m0 }, m1 = m0;
	mv_mem_info(&m0);

	const char *av[] = { "Play.mvx", "Snd/a.wav", 0 };   /* relative, from the folder /disk (as the shell gives it: О7.5) */
	struct mv_exec x = { sizeof x, "/disk/Programs/Play.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	uint64_t t0 = mv_time_us();
	app = mv_exec(&x);
	int came = 0;
	for (int k = 0; k < 1500 && !(came = play_at()); k++) quiet(10);
	say("cost: Play.mvx started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("Play.mvx starts: its window 418 x 170", came && ch == 170, 1);
	if (!came) goto end;
	check("  titled Проигрыватель — a.wav", titled("Проигрыватель — a.wav"), 1);
	quiet(2500);                            /* 1.2 s: played to its end */
	shot("p1", "a.wav", 0, 0);              /* stopped at 0:00 */

	keys("78 78u");                         /* PgDn: b.wav */
	check("PgDn: Проигрыватель — b.wav", titled("Проигрыватель — b.wav"), 1);
	quiet(300);
	play_at();
	point(cx + 123, cy + ch - 37, 1, 0);    /* the Stop button (106 + 17, 120 + 13) */
	point(cx + 123, cy + ch - 37, 0, 0);
	keys("79 79u");                         /* →: 0:05 */
	shot("p2", "b.wav", 0, 3);              /* stopped at 0:05, the focus on Stop */
	keys("44 44u");                         /* Space: played from 0:05 */
	quiet(1000);
	keys("44 44u");                         /* paused */
	quiet(500);
	keys("44 44u");
	quiet(500);
	keys("78 78u");                         /* PgDn: c.mod */
	check("PgDn: Проигрыватель — c.mod", titled("Проигрыватель — c.mod"), 1);
	for (int k = 0; k < 300 && !(play_at() && ch == 242); k++) quiet(10);
	check("  the window 242 high", ch, 242);
	quiet(2000);
	shot_now("p8");                         /* playing: the levels, the pattern and row */
	quiet(5000);                            /* 5.8 s: played to its end */
	shot("p3", "c.mod", 0, 3);
	keys("79 79u");                         /* →: 0:05 (skipped, not mixed), Space: its last 0.8 s */
	keys("44 44u");
	quiet(1800);

	keys("78 78u");                         /* PgDn: d.mid */
	check("PgDn: Проигрыватель — d.mid", titled("Проигрыватель — d.mid"), 1);
	quiet(1000);
	shot_now("p9");                         /* playing: the channels' activity */
	quiet(2500);                            /* ~2.2 s */
	shot("p4", "d.mid", 0, 3);
	keys("78 78u");                         /* PgDn: e.wav, 24 bit */
	check("PgDn: Проигрыватель — e.wav", titled("Проигрыватель — e.wav"), 1);
	for (int k = 0; k < 300 && !(play_at() && ch == 170); k++) quiet(10);
	shot("p5", "e.wav", 0, -1);             /* «не играется»: the buttons off, the focus gone */
	keys("78 78u");                         /* PgDn: z.mod */
	check("PgDn: Проигрыватель — z.mod", titled("Проигрыватель — z.mod"), 1);
	for (int k = 0; k < 300 && !(play_at() && ch == 170); k++) quiet(10);
	check("  not played: the window 170 high", ch, 170);
	shot("p6", "z.mod", 0, -1);
	struct mv_stream_new sn = { sizeof sn, 48000, 2, MV_SND_S16, 0, 0 };
	mv_stream_t *v1 = mv_snd_open(&sn), *v2 = mv_snd_open(&sn);
	check("two voices taken here", v1 && v2, 1);
	check("a.wav opened again (MV_EV_OPEN)", mv_app_open("/disk/Programs/Play.mvx", "/disk/Snd/a.wav") >= 0, 1);
	check("  Проигрыватель — a.wav", titled("Проигрыватель — a.wav"), 1);
	shot("p7", "a.wav", 0, -1);             /* «Звук занят» */
	if (v1) mv_snd_close(v1);
	if (v2) mv_snd_close(v2);
	keys("224 26 26u 224u");                /* Ctrl+W */
	for (int k = 0; k < 300 && play_at(); k++) quiet(10);
	check("Ctrl+W: the window gone", play_at(), 0);
	quiet(500);
	check("  the program ended", __mv_alive(app), 0);
	mv_mem_info(&m1);
	check("  the video memory back", (long)m1.vram_free, (long)m0.vram_free);
	{                                       /* alpha 2026-12-09: a MOD from Files: the window at its height at once */
		const char *am[] = { "Play.mvx", "Snd/c.mod", 0 };
		x.argv = am;
		app = mv_exec(&x);
		int first = -1, changes = 0;
		for (int k = 0; k < 1500; k++) {
			if (play_at()) {
				if (first < 0) first = (int)ch;
				else if ((int)ch != first) { changes++; first = (int)ch; }
			}
			if (first >= 0 && k > 300) break;   /* 1.5 s after it came: resized by now if it ever is */
			mv_sleep_us(5000);
		}
		check("Play.mvx Snd/c.mod: its window came 242 high", first, 242);
		check("  its height never changed", changes, 0);
		keys("224 26 26u 224u");
		for (int k = 0; k < 300 && play_at(); k++) quiet(10);
		quiet(500);
		check("  the program ended", __mv_alive(app), 0);
	}
end:
	__mv_wm_quit(0);
	check("snd ends", __mv_snd_quit(), 0);
	say("O7PLAY END %d WRONG\n", bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
