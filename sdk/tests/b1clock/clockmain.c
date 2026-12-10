/* Б1.3 b1clock: Clock.mvx («Часы», sketch docs/sketches/b13-clock.png) on the fonts' disk in Russian; the emulator's
 * clock from 2026-12-10 10:09:30 (--rtc; run.sh's locale.cfg: ru, the zone +03:00, the board's clock local). clock.cfg put in
 * first: the timer set to 0:00:03, the sound Колокольчик.
 *  k1: Часы, analog; Ctrl+2: k2 digital; Ctrl+S: no seconds (k3); F2 the stopwatch: Space, 3 laps by Enter, Space:
 *  k4; F3 the timer's setting (k5); Старт: k6 running (the ring); the end: «Время вышло» (k7), the sound plays;
 *  «Ещё 1 мин»: running 1:00 again; Пауза (k8); Сброс: the setting again; the close button: ended, clock.cfg written
 *  (CLOCKCFG lines against ref/clock.cfg); started again: the timer's tab (k10), F1: digital (k11); Старт, close:
 *  «Таймер идёт. Закрыть?» - Отмена (Esc) keeps it, Enter (Закрыть) ends it.
 * Frames: clockcheck.py against ref/ (cropped by CLOCKSHOT x y w h). */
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
#include "os/mvx2info.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_snd_start(void);
mv_err_t __mv_snd_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
int __mv_wm_titled(const char *t);
int __mv_wm_title_rect(const char *t, int32_t r[4]);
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
static int win_once(const char *t, int w, int h)
{
	int32_t r[4];
	if (!__mv_wm_title_rect(t, r) || r[2] != w + 2 || r[3] != h + 26) return 0;
	wx = r[0]; wy = r[1]; ww = r[2]; wh = r[3];
	return 1;
}
static int win_of(const char *t, int w, int h)  /* the window titled t, its content w x h, within 3 s, staying 100 ms */
{
	for (int k = 0; k < 300; k++) {
		if (win_once(t, w, h)) {
			int x = wx, y = wy;
			quiet(100);
			if (win_once(t, w, h) && wx == x && wy == y) return 1;
		}
		quiet(10);
	}
	return 0;
}
static int mx, my;                      /* the clock's window */
static void click(int x, int y) { point(mx + 1 + x, my + 25 + y, 1); point(mx + 1 + x, my + 25 + y, 0); quiet(250); }
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(400); }
static void shot(const char *name, int x, int y, int w, int h)
{
	point(790, 590, 0);
	quiet(300);
	say("CLOCKSHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static int titled(const char *t, int n)   /* n windows of that title within 3 s */
{
	for (int k = 0; k < 300; k++) { if (__mv_wm_titled(t) == n) return 1; quiet(10); }
	return 0;
}
static void at_second(int s)             /* the clock's second s just begun (the frame: not the program's speed) */
{
	for (int k = 0; k < 700 && mv_clock() % 60 != s; k++) quiet(20);
	quiet(500);                         /* the Clock looks at most every 200 ms */
}
static void put(const char *p, const char *s)
{
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, s, (uint32_t)strlen(s)); mv_close(fd); }
}
#define CW 338
#define CH 414
#define TOP 47

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	check("the snd task starts", __mv_snd_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);
	put("/disk/System/Settings/clock.cfg", "timer = 0 0 3\nsound = 1\n");

	const char *av[] = { "Clock.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Clock.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	uint64_t t0 = mv_time_us();
	mv_tid_t app = mv_exec(&x);
	int came = win_of("Часы", CW, CH);
	say("cost: Clock.mvx started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("Clock.mvx starts: 338 x 414, titled Часы", came, 1);
	if (!came) goto end;
	mx = wx; my = wy;
	char nm[64] = "";
	check("  its name in the language (the top bar): Часы", mvx2_local_name("/disk/Programs/Clock.mvx", nm, sizeof nm) && !strcmp(nm, "Часы"), 1);
	at_second(40);
	shot("k1", mx, my, ww, wh);             /* 10:09:40 */
	keys("224 31 31u 224u");                /* Ctrl+2: digital */
	at_second(42);
	shot("k2", mx, my, ww, wh);
	keys("224 22 22u 224u");                /* Ctrl+S: no seconds */
	shot("k3", mx, my, ww, wh);
	keys("224 22 22u 224u");                /* seconds back */

	keys("59 59u");                         /* F2: the stopwatch */
	keys("44 44u");                         /* Space: started */
	quiet(1500);
	keys("40 40u");                         /* Enter: lap 1 */
	quiet(700);
	keys("40 40u");
	quiet(1100);
	keys("40 40u");
	keys("44 44u");                         /* Space: stopped */
	shot("k4", mx, my, ww, wh);

	keys("60 60u");                         /* F3: the timer */
	shot("k5", mx, my, ww, wh);
	click(CW / 2, CH - 46 + 12);            /* Старт (0:00:03) */
	quiet(500);
	shot("k6", mx, my, ww, wh);
	check("the timer's end: «Время вышло» over it (2 windows titled Часы)", titled("Часы", 2), 1);
	quiet(400);
	int dx = 240, dy = 217;                 /* 318 x 124: wm centres it (the title is the clock's too: not found by it) */
	shot("k7", dx, dy, 320, 150);
	point(dx + 1 + 318 - 112 - 124 + 50, dy + 25 + 124 - 38 + 12, 1);   /* Ещё 1 мин */
	point(dx + 1 + 318 - 112 - 124 + 50, dy + 25 + 124 - 38 + 12, 0);
	check("«Ещё 1 мин»: the window gone", titled("Часы", 1), 1);
	quiet(300);
	click(CW / 2 + 66, TOP + 280 + 12);     /* Пауза */
	shot("k8", mx, my, ww, wh);
	click(CW / 2 - 66, TOP + 280 + 12);     /* Сброс */
	shot("k9", mx, my, ww, wh);

	point(mx + ww - 1 - 12, my + 12, 1);    /* the window's close button */
	point(mx + ww - 1 - 12, my + 12, 0);
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
	check("the close button (the timer idle): the program ended", __mv_alive(app), 0);
	static char t[600];
	int32_t fd = mv_open("/disk/System/Settings/clock.cfg", MV_O_RDONLY, 0), n = 0;
	check("  clock.cfg written", fd >= 0, 1);
	if (fd >= 0) { n = mv_read(fd, t, sizeof t - 1); mv_close(fd); }
	t[n > 0 ? n : 0] = 0;
	for (char *p = t, *e; *p; p = e + 1) {
		if (!(e = strchr(p, '\n'))) break;
		*e = 0;
		say("CLOCKCFG %s\n", p);
	}

	app = mv_exec(&x);                      /* again: clock.cfg read (digital, the timer's tab) */
	check("started again", win_of("Часы", CW, CH), 1);
	mx = wx; my = wy;
	quiet(600);
	shot("k10", mx, my, ww, wh);            /* the timer's tab, as it ended */
	keys("58 58u");                         /* F1: the clock, digital (clock.cfg) */
	at_second(50);
	shot("k11", mx, my, ww, wh);
	keys("60 60u");                         /* F3 */
	click(CW / 2, CH - 46 + 12);            /* Старт */
	quiet(300);
	point(mx + ww - 1 - 12, my + 12, 1);
	point(mx + ww - 1 - 12, my + 12, 0);
	check("closed with the timer running: asked (2 windows titled Часы)", titled("Часы", 2), 1);
	keys("41 41u");                         /* Esc: Отмена */
	check("  Отмена: still there", titled("Часы", 1) && __mv_alive(app), 1);
	point(mx + ww - 1 - 12, my + 12, 1);
	point(mx + ww - 1 - 12, my + 12, 0);
	titled("Часы", 2);
	keys("40 40u");                         /* Enter: Закрыть */
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
	check("  Закрыть: ended", __mv_alive(app), 0);
end:
	say("B1CLOCK END %d WRONG\n", bad);
	__mv_wm_quit(0);
	check("snd ends", __mv_snd_quit(), 0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
