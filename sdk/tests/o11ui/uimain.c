/* О11.4 o11ui, the first task of the OS image: windows from Lua (lua.mvx, require "mv": the library script) on the
 * fonts' disk in Russian. The programs are the sketches (docs/sketches/o11-lua), snake.lua with its food fixed
 * (math.randomseed first, mkimg.sh):
 *  counter.lua: its window, the top bar's name «Счётчик» (l0), a name typed, «громко» on, «Нажми» three times (a beep
 *               each), a row chosen (l1), Enter on it: on_enter's message (l2), «Выход»: win:close() ends mv.run,
 *               the program ends, code 0, nothing said, its name gone;
 *  snake.lua:   the timer steps the snake (mv.every), DOWN to the focused canvas (on_key), the window grown by its
 *               corner: the canvas grows (wide, tall: field.w, field.h), stopped by Ctrl+C in mv.run: code 1,
 *               «interrupted!», no window left; again: F2 from the menu (on_menu «Заново»), Ctrl+Q «Выход» ends it;
 *  events.lua:  the loop (mv.wait) and the handlers of the elements on the machine (o11lang's on the PC): what it
 *               got, into /ram/ev.txt;
 * memory back after all (as after the first: the libraries, fonts loaded once);
 * О11.5 term --run (Files' way to open .lua / .bas): the Terminal hidden until the program writes: win.lua, win.bas
 *               (windows, silent: no Terminal ever shown, the term ends with them), none.lua (silent, code 0: none),
 *               hi.lua (asks, shown while it waits: a line typed), err.lua (error), code3.lua (silent, os.exit(3): its code said, l4): shown, Enter
 *               closes it. Frames: tests/o10ui/check.py's way (check.py here) against ref/. */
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

#define LUA "/disk/System/Bin/lua.mvx"
#define TERM "/disk/System/Bin/term.mvx"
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
/* a program that never rests (a timer): the keys, a frame, without waiting for its quiet - the frame at a time */
static void keys_now(const char *s) { say("EMU KEYS %s\n", s); quiet(150); }
static void shot_now(const char *name, int x, int y, int w, int h)
{
	point(790, 590, 0);
	say("UISHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static int term_shown(void)             /* the Terminal's window shown (wx ... its outer) */
{
	int32_t r[4];
	if (!__mv_wm_title_rect("Терминал", r) && !__mv_wm_title_rect("Terminal", r)) return 0;
	wx = r[0]; wy = r[1]; ww = r[2]; wh = r[3];
	return 1;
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
static mv_tid_t run(const char *const *av)      /* lua with its output and errors into /ram/o */
{
	mv_unlink("/ram/o");
	int32_t f = mv_open("/ram/o", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	struct mv_exec x = { sizeof x, LUA, av, 0, "/disk/w", { -1, f, f }, 0, MV_PRI_NORMAL, { 0 } };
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
static const char *name_of(mv_tid_t p)
{
	const struct dapp *a = __mv_wm_apps;
	for (int k = 0; k < *__mv_wm_napps; k++) if (a[k].proc == p) return a[k].name;
	return "";
}
static int has_name(const char *n)      /* a program of this name in the Dock */
{
	const struct dapp *a = __mv_wm_apps;
	for (int k = 0; k < *__mv_wm_napps; k++) if (!strcmp(a[k].name, n) && __mv_alive(a[k].proc)) return 1;
	return 0;
}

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
	int32_t only = mv_open("/disk/w/term.only", MV_O_RDONLY, 0);   /* run.sh's mutants of term.c: О11.5 alone */
	if (only >= 0) { mv_close(only); goto term; }

	/* --- counter.lua */
	const char *c_av[] = { "lua", "counter.lua", 0 };
	uint64_t t0 = mv_time_us();
	run(c_av);
	int came = win_of("Счётчик", 320, 236);
	say("cost: lua counter.lua started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("counter.lua: its window «Счётчик» 320 x 236", came, 1);
	if (!came) goto end;
	settled();
	check_s("  the program's name: its window's title", name_of(app), "Счётчик");
	shot("l0", 0, 0, 400, 24);
	click(100, 56);                                                 /* the name: Ann */
	keys("225 4 4u 225u 17 17u 17 17u");
	click(230, 54);                                                 /* «громко» */
	for (int k = 0; k < 3; k++) click(182, 202);                    /* «Нажми»: on_press, a beep of 50 ms each */
	click(100, 76 + 1 + 20 + 10);                                   /* the second row */
	shot("l1", wx, wy, ww, wh);
	int mx = wx, my = wy, mw = ww, mh = wh;
	keys("40 40u");                                                 /* Enter on it: on_enter, mv.msgbox */
	check("  Enter on a row: on_enter's message «Строка»", win_of("Строка", 300, 104), 1);
	shot("l2", mx, my, mw, mh);
	keys("40 40u");
	check("  OK: the message gone", __mv_wm_titled("Строка"), 0);
	win_of("Счётчик", 320, 236);
	click(228 + 38, 188 + 12);                                      /* «Выход»: win:close() */
	check("  «Выход»: mv.run ended, the program too, code 0", ended(100) && code == 0, 1);
	check("  its window gone", __mv_wm_titled("Счётчик"), 0);
	check("  its name gone", has_name("Счётчик"), 0);
	check_s("  nothing said", file("/ram/o"), "");

	uint32_t m0 = sram_free();                                      /* after the first: the libraries, fonts loaded once */
	/* --- snake.lua: the timer, the keys, the window grown, Ctrl+C in mv.run */
	const char *s_av[] = { "lua", "snake.lua", 0 };
	run(s_av);
	check("snake.lua: «Змейка» 400 x 300", win_of("Змейка", 400, 300), 1);
	uint64_t c0 = 0, c1 = 0;
	mv_proc_cpu(app, &c0);
	quiet(1000);                                                    /* the snake steps right, 120 ms a step */
	mv_proc_cpu(app, &c1);
	say("cost: snake.lua's steps (mv.every 120 ms: cls 400 x 300, 2 boxes, shown): %lu ms of the CPU in 1 s\n", (unsigned long)((c1 - c0) / 1000));
	keys_now("81 81u");                                             /* DOWN */
	quiet(600);
	point(wx + ww - 1 + 2, wy + wh - 1 + 2, 0);                     /* the corner: + 100, + 60 */
	point(wx + ww - 1 + 2, wy + wh - 1 + 2, 1);
	point(wx + ww - 1 + 2 + 100, wy + wh - 1 + 2 + 60, 1);
	point(wx + ww - 1 + 2 + 100, wy + wh - 1 + 2 + 60, 0);
	check("  its corner dragged: 500 x 360", win_of("Змейка", 500, 360), 1);
	quiet(500);
	shot_now("l3", wx, wy, ww, wh);                                 /* it has gone down, the canvas grown */
	mv_signal(app, MV_SIG_BREAK);
	check("  Ctrl+C in mv.run: ended, code 1", ended(50) && code == 1, 1);
	check("  its window gone", __mv_wm_titled("Змейка"), 0);
	const char *o = file("/ram/o");
	check("  said: «lua: snake.lua:N: interrupted!»", !strncmp(o, "lua: snake.lua:", 15) && strstr(o, "interrupted!") != 0, 1);
	if (strncmp(o, "lua: snake.lua:", 15)) say("   said '%s'\n", o);

	run(s_av);                                                      /* again: F2 (the menu's «Заново»), Ctrl+Q «Выход» */
	check("snake.lua again", win_of("Змейка", 400, 300), 1);
	quiet(500);
	keys_now("59 59u");
	quiet(300);
	keys_now("224 20 20u 224u");
	check("  Ctrl+Q: on_menu «Выход», win:close(): ended, code 0", ended(100) && code == 0, 1);
	check_s("  nothing said", file("/ram/o"), "");

	/* --- events.lua: the handlers and the loop on the machine */
	const char *e_av[] = { "lua", "events.lua", 0 };
	run(e_av);
	check("events.lua: «События» 300 x 200", win_of("События", 300, 200), 1);
	settled();
	click(10, 10);                                                  /* the check box: on_change(true) */
	click(40, 60);                                                  /* the list's 2nd row: on_change(2) */
	click(150, 20);                                                 /* the button: on_press: mv.quit() */
	settled();
	click(150, 20);                                                 /* the loop: mv.wait: "pressed" */
	settled();                                                      /* the loop's second: the close button */
	point(wx + ww - 1 - 12, wy + 12, 1);
	point(wx + ww - 1 - 12, wy + 12, 0);
	check("  the close in the loop: \"closed\", the program closes it: code 0", ended(100) && code == 0, 1);
	check_s("  what it got", file("/ram/ev.txt"),
	        "check true\nlist 2 б\nquit\nwait pressed true\nwait closed true\n");
	check_s("  nothing said", file("/ram/o"), "");
	mv_unlink("/ram/ev.txt");

	check("memory back after the programs (as after the first)", (long)m0 - (long)sram_free(), 0);

term:
	/* --- О11.5: term --run (as Files open a .lua / .bas): the Terminal hidden until the program writes */
	struct { const char *file, *win; int words; long code; } tr[] = {
		{ "win.lua", "Окно Lua", 0, 0 }, { "win.bas", "Окно Бейсика", 0, 0 }, { "none.lua", 0, 0, 0 },
		{ "hi.lua", 0, 1, 0 }, { "err.lua", 0, 1, 0 }, { "code3.lua", 0, 1, 0 },
	};
	for (unsigned k = 0; k < sizeof tr / sizeof tr[0]; k++) {
		const char *av[] = { "term", "--run", tr[k].file, 0 };
		struct mv_exec x = { sizeof x, TERM, av, 0, "/disk/w", { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
		app = mv_exec(&x);
		say("%s:\n", tr[k].file);
		int seen = 0;
		if (tr[k].win) {
			check("  its window", win_of(tr[k].win, 200, 100), 1);
			settled();
			seen = term_shown();
			point(wx + ww - 1 - 12, wy + 12, 1);                  /* closed: the program ends, silent */
			point(wx + ww - 1 - 12, wy + 12, 0);
		}
		for (int t = 0; t < 300 && !(seen |= term_shown()) && __mv_alive(app); t++) quiet(10);
		check("  the Terminal shown", seen, tr[k].words);
		if (tr[k].words && !strcmp(tr[k].file, "hi.lua")) {   /* shown at its question, it waits: a line typed */
			quiet(300);
			keys("27 27u 40 40u");
		}
		if (tr[k].words) {
			settled();                                              /* shown at the first word: its line under the end */
			quiet(300);
			if (!strcmp(tr[k].file, "code3.lua")) shot("l4", wx, wy, ww, wh);
			keys("40 40u");                                         /* Enter closes it */
		}
		check("  the terminal ends, code 0", ended(100) && code == 0, 1);
		check("  no Terminal shown after", term_shown(), 0);
	}
end:
	say("O11UI END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_snd_quit();
	__mv_fs_quit();
	return 0;
}
