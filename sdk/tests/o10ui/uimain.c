/* О10.3 o10ui, the first task of the OS image: windows from BASIC (basic.mvx, os/script) on the fonts' disk in Russian.
 * The programs are the approved sketches (docs/sketches/o10-basic), with their drawing since О10.4:
 *  sound.bas:   (first: its sounds the first in the emulator's --wav) BEEP waits, PLAY a WAV, a MIDI, a MOD, PLAY STOP
 *               (tests/o10ui/sndcheck.py reads the sound and the MIDI bytes);
 *  counter.bas: its window, the top bar's name «Counter» (u0), a name typed, «Press» three times, a row chosen (u1),
 *               Enter on it: the message (u2), the close button: the program ends, its name gone;
 *  spiral.bas:  «Start»: the timer (WAIT EVENT e, 40) runs the progress bar to its end (u3); another program's name;
 *               Ctrl+C while it waits for events: stopped, no error box, its window gone;
 *  money.bas:   started with a file (5 rows), an item added, the window's menu in the top bar (u4), its close: the
 *               question (u5), Esc: it stays, the tab «Totals»: the chart (u8), «Don't save»: it ends; again: Ctrl+C
 *               while the question waits;
 *               with a broken file: the error box over the window (u6), «Закрыть»: the program ends with 1;
 *  close.bas:   a window closed in the middle of the loop: its queued click left, its old handle an error;
 *  draw.bas:    strokes by the mouse, the keys 2 and + (its canvas has the focus), a colour from the palette (u9), the
 *               window grown by its corner: the picture kept, the new place white, a stroke there (u10), Ctrl+Q;
 *  save.bas:    SAVEIMAGE a PNG (read here: its size, its pixels), IMAGE it into another canvas, a missing file; a
 *               canvas on a tab shown, the other tab, back: it is there (u11);
 *  the test's own shown window: mv_app_name (OS-API 84) - the Dock, the top bar (u7), the cut to a whole letter,
 *               MV_EINVAL over 255 bytes, NULL: the name before;
 * memory back after all (as after the first: the libraries, fonts loaded once). Frames: tests/o10ui/check.py against ref/ (cropped by UISHOT x y w h). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
int32_t __mv_snd_start(void);
mv_err_t __mv_snd_quit(void);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
int __mv_wm_titled(const char *t);
int __mv_wm_title_rect(const char *t, int32_t r[4]);
struct dapp { mv_tid_t proc; char name[64]; int8_t pin; };   /* wm.c's Dock items */
extern const void *const __mv_wm_apps;
extern const int *const __mv_wm_napps;

#define BAS "/disk/System/Bin/basic.mvx"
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
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-72s %s\n", what, ok ? "ok" : "WRONG");
	if (!ok) { say("   got  '%s'\n", got); say("   want '%s'\n", want); bad++; }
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
static int win_of(const char *t, int w, int h)  /* the shown window titled t, its content w x h, within 10 s */
{
	for (int k = 0; k < 1000; k++) {
		if (win_once(t, w, h)) { quiet(100); return win_once(t, w, h); }
		quiet(10);
	}
	return 0;
}
static mv_tid_t app;
static void settled(void)               /* the program idle: its time grows by < 2 ms a 100 ms for 300 ms */
{
	uint64_t us = 0;
	int still = 0;
	for (int k = 0; k < 300 && still < 3; k++) {
		quiet(100);
		uint64_t t;
		if (mv_proc_cpu(app, &t)) return;
		still = us && t - us < 2000 ? still + 1 : 0;
		us = t;
	}
}
static void click(int x, int y) { point(wx + 1 + x, wy + 25 + y, 1); point(wx + 1 + x, wy + 25 + y, 0); quiet(150); settled(); }
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(150); settled(); }
static void shot(const char *name, int x, int y, int w, int h)
{
	point(790, 590, 0);
	settled();
	say("UISHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static uint32_t sram_free(void)
{
	int32_t p[2];
	if (mv_pipe(p) == 0) { mv_close(p[0]); mv_close(p[1]); }
	struct mv_mem_info m = { sizeof m };
	mv_mem_info(&m);
	return m.sram_free;
}
static int32_t code;
static mv_tid_t run(const char *const *av)      /* basic with its output and errors into /ram/o */
{
	mv_unlink("/ram/o");
	int32_t f = mv_open("/ram/o", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	struct mv_exec x = { sizeof x, BAS, av, 0, "/disk/w", { -1, f, f }, 0, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	mv_close(f);
	return app;
}
static int ended(int tenths)            /* the program ended within: its code in `code` */
{
	code = -1000;
	for (int k = 0; k < tenths; k++) if (mv_proc_wait(app, &code, 100000) == app) return 1;
	mv_task_kill(app);
	mv_proc_wait(app, &code, 1000000);
	code = -1000;
	return 0;
}
static char txt[4000];
static const char *file(const char *path)
{
	int32_t f = mv_open(path, MV_O_RDONLY, 0), n = f >= 0 ? mv_read(f, txt, sizeof txt - 1) : 0;
	if (f >= 0) mv_close(f);
	txt[n > 0 ? n : 0] = 0;
	return txt;
}
static const char *name_of(mv_tid_t p)  /* the program's name in the Dock (as in the top bar, Alt+Tab) */
{
	const struct dapp *a = __mv_wm_apps;
	for (int k = 0; k < *__mv_wm_napps; k++) if (a[k].proc == p) return a[k].name;
	return "";
}
static int two(const char *t)           /* a dialog of the same title over the window: two of them within 5 s */
{
	for (int k = 0; k < 500; k++) { if (__mv_wm_titled(t) == 2) { quiet(150); settled(); return 1; } quiet(10); }
	return 0;
}
static void close_button(void) { point(wx + ww - 1 - 12, wy + 12, 1); point(wx + ww - 1 - 12, wy + 12, 0); quiet(150); }

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	check("the snd task starts", __mv_snd_start(), 0);
	quiet(100);

	/* --- sound.bas (О10.4): the sound itself in tests/o10ui/sndcheck.py */
	const char *n_av[] = { "basic", "sound.bas", 0 };
	run(n_av);
	say("SNDMARK start %lu\n", (unsigned long)(mv_time_us() / 1000));
	check("sound.bas: BEEP, PLAY, PLAY STOP: ended, code 0", ended(100) && code == 0, 1);
	check_s("  said: «конец»", file("/ram/o"), "конец\n");

	/* --- counter.bas */
	const char *c_av[] = { "basic", "counter.bas", 0 };
	uint64_t t0 = mv_time_us();
	run(c_av);
	int came = win_of("Counter", 320, 236);
	say("cost: basic counter.bas started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("counter.bas: its window «Counter» 320 x 236", came, 1);
	if (!came) goto end;
	settled();
	check_s("  the program's name: its window's title", name_of(app), "Counter");
	shot("u0", 0, 0, 400, 24);
	click(100, 56);                                                 /* the name: Ann */
	keys("225 4 4u 225u 17 17u 17 17u");
	for (int k = 0; k < 3; k++) click(182, 202);                    /* «Press» */
	click(100, 76 + 1 + 20 + 10);                                   /* the second row */
	shot("u1", wx, wy, ww, wh);
	int mx = wx, my = wy, mw = ww, mh = wh;
	keys("40 40u");                                                 /* Enter on it: MSGBOX "Row", its text */
	check("  Enter on a row: the message «Row»", win_of("Row", 300, 104), 1);
	shot("u2", mx, my, mw, mh);
	keys("40 40u");
	check("  OK: the message gone", __mv_wm_titled("Row"), 0);
	win_of("Counter", 320, 236);
	close_button();
	check("  the close button: the program ended, code 0", ended(100) && code == 0, 1);
	check("  its window gone", __mv_wm_titled("Counter"), 0);
	check_s("  nothing said", file("/ram/o"), "");

	uint32_t m0 = sram_free();                                      /* after the first: the libraries, fonts loaded once */
	/* --- spiral.bas: the timer; another program's name; Ctrl+C */
	const char *s_av[] = { "basic", "spiral.bas", 0 };
	run(s_av);
	check("spiral.bas: «Patterns» 520 x 360", win_of("Patterns", 520, 360), 1);
	settled();
	check_s("  its name: «Patterns» (not the last program's)", name_of(app), "Patterns");
	t0 = mv_time_us();
	click(397, 330);                                                /* «Start»: WAIT EVENT e, 40 steps it to 360° */
	settled();
	say("cost: 120 steps of the timer (WAIT EVENT e, 40): %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	shot("u3", wx, wy, ww, wh);
	mv_signal(app, MV_SIG_BREAK);                                   /* Ctrl+C while it waits (WAIT EVENT without a limit) */
	check("  Ctrl+C while it waits for events: ended, code 1", ended(50) && code == 1, 1);
	check("  its window gone, no error box", __mv_wm_titled("Patterns") + __mv_wm_titled("Ошибка в программе"), 0);
	const char *o = file("/ram/o");
	check("  said: «spiral.bas:N: остановлено (Ctrl+C)»", !strncmp(o, "spiral.bas:", 11) && strstr(o, ": остановлено (Ctrl+C)\n") != 0, 1);

	/* --- money.bas: a file, the menu, the question, the error box */
	const char *m_av[] = { "basic", "money.bas", "/disk/w/expenses.csv", 0 };
	run(m_av);
	check("money.bas with a file: «Expenses» 560 x 380", win_of("Expenses", 560, 380), 1);
	settled();
	mx = wx; my = wy;
	click(124, 60);                                                 /* a new item: "tea", 2 by the number's arrow */
	keys("23 23u 8 8u 4 4u");
	click(444, 54);
	click(444, 54);
	click(497, 60);                                                 /* «Add» */
	mv_font_t *b13 = mv_font_open(0, 13, MV_FONT_BOLD);
	int fx = 32 + (b13 ? mv_text_width(b13, "Expenses", -1) : 60) + 10;   /* the top bar: the sign, the name, «File» */
	point(fx + 12, 12, 1);
	point(fx + 12, 12, 0);
	quiet(200);
	shot("u4", 0, 0, 700, 500);                                     /* the clock left out */
	keys("41 41u");                                                 /* Esc: the menu closed */
	close_button();
	check("  the close button: the question «Expenses» (two windows of that title)", two("Expenses"), 1);
	shot("u5", 100, 100, 600, 400);
	keys("41 41u");                                                 /* Esc: «Cancel» - it stays */
	check("  Esc: «Cancel», it stays", __mv_alive(app) && __mv_wm_titled("Expenses") == 1, 1);
	win_of("Expenses", 560, 380);
	click(12 + (b13 ? mv_text_width(b13, "List", -1) : 50) + 24 + 2 + 12, 10 + 14);   /* the tab «Totals»: the chart */
	shot("u8", wx, wy, ww, wh);
	close_button();
	two("Expenses");
	point(mx + 2 + 80 + 241, my + 50 + 138 + 64 + 13, 1);           /* «Don't save»: the middle one; the dialog placed by the content rect as the outer one */
	point(mx + 2 + 80 + 241, my + 50 + 138 + 64 + 13, 0);
	check("  «Don't save»: ended, code 0", ended(100) && code == 0, 1);

	run(m_av);                                                      /* again: Ctrl+C while ASK waits */
	check("money.bas again", win_of("Expenses", 560, 380), 1);
	settled();
	click(124, 60);
	keys("23 23u");
	click(444, 54);
	click(497, 60);
	close_button();
	check("  the question", two("Expenses"), 1);
	mv_signal(app, MV_SIG_BREAK);
	check("  Ctrl+C in ASK: ended, code 1", ended(50) && code == 1, 1);
	check("  its windows gone, no error box", __mv_wm_titled("Expenses") + __mv_wm_titled("Ошибка в программе"), 0);
	o = file("/ram/o");
	check("  said: «money.bas:N: остановлено (Ctrl+C)»", !strncmp(o, "money.bas:", 10) && strstr(o, ": остановлено (Ctrl+C)\n") != 0, 1);

	const char *b_av[] = { "basic", "money.bas", "/disk/w/плохой.csv", 0 };
	run(b_av);
	check("money.bas with a broken file: the error box", win_of("Ошибка в программе", 300, 122), 1);
	win_of("Expenses", 560, 380);
	shot("u6", wx, wy, ww, wh);
	keys("40 40u");                                                 /* «Закрыть» */
	check("  «Закрыть»: ended, code 1", ended(100) && code == 1, 1);
	check("  its windows gone", __mv_wm_titled("Expenses") + __mv_wm_titled("Ошибка в программе"), 0);
	o = file("/ram/o");
	check("  said too: «money.bas:N: индекс 3 вне массива»", !strncmp(o, "money.bas:", 10) && strstr(o, ": индекс 3 вне массива\n") != 0, 1);

	/* --- close.bas: a window closed in the middle of the loop */
	const char *k_av[] = { "basic", "close.bas", 0 };
	run(k_av);
	check("close.bas: «Первое» 400 x 200, «Второе» 200 x 100", win_of("Первое", 400, 200) && win_of("Второе", 200, 100), 1);
	settled();
	int bx = wx, by = wy;
	click(100, 30);                                                 /* the second's button */
	win_of("Первое", 400, 200);
	int ax = wx, ay = wy;
	point(ax + 1 + 96, ay + 25 + 30, 1);                            /* the first's: it sleeps 1 s, then closes the second */
	point(ax + 1 + 96, ay + 25 + 30, 0);
	point(bx + 1 + 100, by + 25 + 30, 1);                           /* meanwhile the second's again: queued */
	point(bx + 1 + 100, by + 25 + 30, 0);
	quiet(1500);
	settled();
	check("  the second closed", __mv_wm_titled("Второе"), 0);
	win_of("Первое", 400, 200);
	close_button();
	check("  the first's close: ended, code 0", ended(100) && code == 0, 1);
	check_s("  its queued click left, the old handle an error", file("/ram/close.txt"),
	        "второе: нажато 1\nвторое закрыто\nстарая ручка: нет такого окна или элемента\nконец 1\n");
	check_s("  nothing said", file("/ram/o"), "");

	/* --- OS-API 84 directly: a shown window's program renames itself (the Dock, the top bar), the cut, the reset */
	struct mv_win_new nw = { sizeof nw, "Тест", 300, 200, 200, 100, MV_WIN_DECOR | MV_WIN_HIDDEN, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *tw = mv_win_open(&nw);
	check("a window of the test itself", tw != 0, 1);
	if (tw) {
		mv_fill(mv_win_surface(tw), 0, 0xFFFF);
		mv_win_update(tw, 0);
		mv_win_show(tw, 2);
		quiet(300);
		mv_tid_t me = mv_task_self();
		char was[64];
		strcpy(was, name_of(me));
		check("  its name before: in the Dock, not empty", was[0] != 0, 1);
		check("  mv_app_name(«Имя теста»)", mv_app_name("Имя теста"), 0);
		quiet(300);
		check_s("  the Dock's name", name_of(me), "Имя теста");
		shot("u7", 0, 0, 400, 24);
		char l[300];
		memset(l, 0, sizeof l);
		for (int k = 0; k < 40; k++) memcpy(l + 2 * k, "Я", 2);               /* 80 bytes of 2-byte letters */
		check("  a name of 80 bytes", mv_app_name(l), 0);
		check("  cut to 62 (a whole letter within 63)", (long)strlen(name_of(me)), 62);
		memset(l, 'a', 256);
		l[256] = 0;
		check("  a name over 255 bytes: MV_EINVAL", mv_app_name(l), MV_EINVAL);
		check("  mv_app_name(NULL)", mv_app_name(0), 0);
		quiet(300);
		check_s("  the name before again", name_of(me), was);
		mv_win_close(tw);
		quiet(200);
	}

	/* --- draw.bas (О10.4): the mouse and the keys in a canvas, the window grown */
	const char *d_av[] = { "basic", "draw.bas", 0 };
	run(d_av);
	check("draw.bas: «Drawing» 600 x 420", win_of("Drawing", 600, 420), 1);
	settled();
	int px = wx + 1 + 12, py = wy + 25 + 12;                        /* the picture's top left */
	point(px + 40, py + 60, 0);
	point(px + 40, py + 60, 1);                                     /* a stroke: black, 2 */
	for (int k = 1; k <= 8; k++) point(px + 40 + k * 25, py + 60 + k * 10, 1);
	point(px + 240, py + 140, 0);
	settled();
	keys("31 31u");                                                 /* 2: red */
	keys("225 46 46u 46 46u 46 46u 225u");                          /* + three times: 5 */
	point(px + 60, py + 250, 1);
	for (int k = 1; k <= 10; k++) point(px + 60 + k * 30, py + 250 - (k * (10 - k)) * 4, 1);
	point(px + 360, py + 250, 0);
	settled();
	click(12 + 3 * 30 + 15, 384 + 12);                              /* the palette: blue */
	point(px + 450, py + 30, 1);
	for (int k = 1; k <= 6; k++) point(px + 450 + k * 15, py + 30 + k * 40, 1);
	point(px + 540, py + 270, 0);
	shot("u9", wx, wy, ww, wh);
	point(wx + ww - 1 + 2, wy + wh - 1 + 2, 0);                     /* the corner: + 80, + 40 */
	point(wx + ww - 1 + 2, wy + wh - 1 + 2, 1);
	point(wx + ww - 1 + 2 + 80, wy + wh - 1 + 2 + 40, 1);
	point(wx + ww - 1 + 2 + 80, wy + wh - 1 + 2 + 40, 0);
	quiet(200);
	check("  its corner dragged: 680 x 460", win_of("Drawing", 680, 460), 1);
	settled();
	point(px + 500, py + 360, 1);                                   /* a stroke into the new place */
	for (int k = 1; k <= 5; k++) point(px + 500 + k * 25, py + 360 + k * 5, 1);
	point(px + 625, py + 385, 0);
	shot("u10", wx, wy, ww, wh);
	keys("224 20 20u 224u");                                        /* Ctrl+Q: the menu's «Quit» */
	check("  Ctrl+Q: ended, code 0", ended(100) && code == 0, 1);
	check_s("  nothing said", file("/ram/o"), "");

	/* --- save.bas (О10.4): SAVEIMAGE, IMAGE */
	const char *v_av[] = { "basic", "save.bas", 0 };
	run(v_av);
	check("save.bas: «Сохранить» 160 x 100", win_of("Сохранить", 160, 100), 1);
	settled();
	click(10, 44 + 14);                                             /* the tab «А», then «Б» again: its canvas back */
	click((b13 ? mv_text_width(b13, "А", -1) : 10) + 24 + 2 + 8, 44 + 14);
	shot("u11", wx, wy, ww, wh);
	close_button();
	check("  its close: ended, code 0", ended(100) && code == 0, 1);
	check_s("  a missing file: an error", file("/ram/o"), "нет: файл не читается или не пишется\n");
	mv_surface_t *sv = mv_image_load("/ram/s.png", MV_FMT_RGB565);
	struct mv_surface_info si = { sizeof si, 0, 0, 0, 0, 0 };
	check("  /ram/s.png read", sv && mv_surface_info(sv, &si) == 0, 1);
	if (sv) {
		check("  its size: the canvas's, 40 x 30", (long)(si.w * 100 + si.h), 4030);
		const uint8_t *p = mv_surface_lock(sv);
		uint16_t c0 = *(const uint16_t *)p, c1 = *(const uint16_t *)(p + 8 * si.stride + 15 * 2), c2 = *(const uint16_t *)(p + 29 * si.stride + 39 * 2);
		mv_surface_unlock(sv);
		check("  its pixel 0, 0: red", c0, 0xF800);
		check("  15, 8: blue (the box)", c1, 0x001F);
		check("  39, 29: green (the last)", c2, 0x07E0);
		mv_surface_free(sv);
	}
	mv_unlink("/ram/s.png");

	mv_unlink("/ram/close.txt");
	check("memory back after the programs (as after the first)", (long)m0 - (long)sram_free(), 0);
end:
	say("O10UI END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_snd_quit();
	__mv_fs_quit();
	return 0;
}
