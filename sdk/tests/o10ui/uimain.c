/* О10.3 o10ui, the first task of the OS image: windows from BASIC (basic.mvx, os/script) on the fonts' disk in Russian.
 * The programs are the approved sketches (docs/sketches/o10-basic) without their drawing (О10.4; tests/o10ui/strip.py):
 *  counter.bas: its window, the top bar's name «Счётчик» (u0), a name typed, «Нажми» three times, a row chosen (u1),
 *               Enter on it: the message (u2), the close button: the program ends, its name gone;
 *  spiral.bas:  «Пуск»: the timer (WAIT EVENT e, 40) runs the progress bar to its end (u3); another program's name;
 *               Ctrl+C while it waits for events: stopped, no error box, its window gone;
 *  money.bas:   started with a file (5 rows), an item added, the window's menu in the top bar (u4), its close: the
 *               question (u5), Esc: it stays, «Не сохранять»: it ends; again: Ctrl+C while the question waits;
 *               with a broken file: the error box over the window (u6), «Закрыть»: the program ends with 1;
 *  close.bas:   a window closed in the middle of the loop: its queued click left, its old handle an error;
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
	quiet(100);

	/* --- counter.bas */
	const char *c_av[] = { "basic", "counter.bas", 0 };
	uint64_t t0 = mv_time_us();
	run(c_av);
	int came = win_of("Счётчик", 320, 236);
	say("cost: basic counter.bas started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("counter.bas: its window «Счётчик» 320 x 236", came, 1);
	if (!came) goto end;
	settled();
	check_s("  the program's name: its window's title", name_of(app), "Счётчик");
	shot("u0", 0, 0, 400, 24);
	click(100, 56);                                                 /* the name: Ann */
	keys("225 4 4u 225u 17 17u 17 17u");
	for (int k = 0; k < 3; k++) click(182, 202);                    /* «Нажми» */
	click(100, 76 + 1 + 20 + 10);                                   /* the second row */
	shot("u1", wx, wy, ww, wh);
	int mx = wx, my = wy, mw = ww, mh = wh;
	keys("40 40u");                                                 /* Enter on it: MSGBOX "Строка", its text */
	check("  Enter on a row: the message «Строка»", win_of("Строка", 300, 104), 1);
	shot("u2", mx, my, mw, mh);
	keys("40 40u");
	check("  OK: the message gone", __mv_wm_titled("Строка"), 0);
	win_of("Счётчик", 320, 236);
	close_button();
	check("  the close button: the program ended, code 0", ended(100) && code == 0, 1);
	check("  its window gone", __mv_wm_titled("Счётчик"), 0);
	check_s("  nothing said", file("/ram/o"), "");

	uint32_t m0 = sram_free();                                      /* after the first: the libraries, fonts loaded once */
	/* --- spiral.bas: the timer; another program's name; Ctrl+C */
	const char *s_av[] = { "basic", "spiral.bas", 0 };
	run(s_av);
	check("spiral.bas: «Узоры» 520 x 360", win_of("Узоры", 520, 360), 1);
	settled();
	check_s("  its name: «Узоры» (not the last program's)", name_of(app), "Узоры");
	t0 = mv_time_us();
	click(397, 330);                                                /* «Пуск»: WAIT EVENT e, 40 steps it to 360° */
	settled();
	say("cost: 120 steps of the timer (WAIT EVENT e, 40): %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	shot("u3", wx, wy, ww, wh);
	mv_signal(app, MV_SIG_BREAK);                                   /* Ctrl+C while it waits (WAIT EVENT without a limit) */
	check("  Ctrl+C while it waits for events: ended, code 1", ended(50) && code == 1, 1);
	check("  its window gone, no error box", __mv_wm_titled("Узоры") + __mv_wm_titled("Ошибка в программе"), 0);
	const char *o = file("/ram/o");
	check("  said: «spiral.bas:N: остановлено (Ctrl+C)»", !strncmp(o, "spiral.bas:", 11) && strstr(o, ": остановлено (Ctrl+C)\n") != 0, 1);

	/* --- money.bas: a file, the menu, the question, the error box */
	const char *m_av[] = { "basic", "money.bas", "/disk/w/расходы.csv", 0 };
	run(m_av);
	check("money.bas with a file: «Расходы» 560 x 380", win_of("Расходы", 560, 380), 1);
	settled();
	mx = wx; my = wy;
	click(124, 60);                                                 /* a new item: "tea", 2 by the number's arrow */
	keys("23 23u 8 8u 4 4u");
	click(444, 54);
	click(444, 54);
	click(497, 60);                                                 /* «Добавить» */
	mv_font_t *b13 = mv_font_open(0, 13, MV_FONT_BOLD);
	int fx = 32 + (b13 ? mv_text_width(b13, "Расходы", -1) : 60) + 10;   /* the top bar: the sign, the name, «Файл» */
	point(fx + 12, 12, 1);
	point(fx + 12, 12, 0);
	quiet(200);
	shot("u4", 0, 0, 700, 500);                                     /* the clock left out */
	keys("41 41u");                                                 /* Esc: the menu closed */
	close_button();
	check("  the close button: the question «Расходы» (two windows of that title)", two("Расходы"), 1);
	shot("u5", 100, 100, 600, 400);
	keys("41 41u");                                                 /* Esc: «Отмена» - it stays */
	check("  Esc: «Отмена», it stays", __mv_alive(app) && __mv_wm_titled("Расходы") == 1, 1);
	close_button();
	two("Расходы");
	point(mx + 2 + 80 + 241, my + 50 + 138 + 64 + 13, 1);           /* «Не сохранять»: the middle one; the dialog placed by the content rect as the outer one */
	point(mx + 2 + 80 + 241, my + 50 + 138 + 64 + 13, 0);
	check("  «Не сохранять»: ended, code 0", ended(100) && code == 0, 1);

	run(m_av);                                                      /* again: Ctrl+C while ASK waits */
	check("money.bas again", win_of("Расходы", 560, 380), 1);
	settled();
	click(124, 60);
	keys("23 23u");
	click(444, 54);
	click(497, 60);
	close_button();
	check("  the question", two("Расходы"), 1);
	mv_signal(app, MV_SIG_BREAK);
	check("  Ctrl+C in ASK: ended, code 1", ended(50) && code == 1, 1);
	check("  its windows gone, no error box", __mv_wm_titled("Расходы") + __mv_wm_titled("Ошибка в программе"), 0);
	o = file("/ram/o");
	check("  said: «money.bas:N: остановлено (Ctrl+C)»", !strncmp(o, "money.bas:", 10) && strstr(o, ": остановлено (Ctrl+C)\n") != 0, 1);

	const char *b_av[] = { "basic", "money.bas", "/disk/w/плохой.csv", 0 };
	run(b_av);
	check("money.bas with a broken file: the error box", win_of("Ошибка в программе", 300, 122), 1);
	win_of("Расходы", 560, 380);
	shot("u6", wx, wy, ww, wh);
	keys("40 40u");                                                 /* «Закрыть» */
	check("  «Закрыть»: ended, code 1", ended(100) && code == 1, 1);
	check("  its windows gone", __mv_wm_titled("Расходы") + __mv_wm_titled("Ошибка в программе"), 0);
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

	mv_unlink("/ram/close.txt");
	check("memory back after the 4 programs (as after the first)", (long)m0 - (long)sram_free(), 0);
end:
	say("O10UI END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	return 0;
}
