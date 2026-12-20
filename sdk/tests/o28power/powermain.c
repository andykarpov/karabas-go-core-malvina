/* О28 o28power (OS-API 96): switching off, restarts, the safe mode: one machine that starts several times from the boot ROM.
 * This is AUTORUN.MVX: /disk/phase.txt says which start it is, /disk/run.txt which run (run.sh). The frames: powercheck.py. */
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
#include "libs.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
int32_t __mv_state_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern uint32_t __mv_wm_refuse_us;
int __mv_wm_title_rect(const char *t, int32_t r[4]);
int __mv_wm_titled(const char *t);
static int bad, phase;
static char run;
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
	say("%c%d %-72s %10ld %10ld  %s\n", run, phase, what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static void point(int x, int y, int b)
{
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], b);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
static void click(int x, int y) { point(x, y, 1); point(x, y, 0); quiet(150); }
static void key(int k) { say("EMU KEYS %d %du\n", k, k); quiet(150); }
static int32_t W[4];
static int win(const char *t) { for (int k = 0; k < 900; k++) { if (__mv_wm_title_rect(t, W)) { quiet(150); return 1; } quiet(10); } return 0; }
static int gone(const char *t, int ms) { int32_t r[4]; for (int k = 0; k < ms; k += 10) { if (!__mv_wm_title_rect(t, r)) return 1; quiet(10); } return 0; }
static void wclick(int x, int y) { click((int)W[0] + 1 + x, (int)W[1] + W[3] - 1 - y); }   /* y from the window's bottom */
static void shot(const char *n)
{
	point(790, 300, 0);
	quiet(250);
	say("POWSHOT %s\nEMU SHOTS 1 %s\n", n, n);
	quiet(200);
}
static char *text(const char *p)
{
	static char b[400];
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	b[n > 0 ? n : 0] = 0;
	return fd < 0 ? 0 : b;
}
static int has(const char *p, const char *s) { const char *t = text(p); return t && strstr(t, s) != 0; }
static void put(const char *p, const char *s)
{
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, s, strlen(s)); mv_close(fd); } else say("cannot write %s: %ld  WRONG\n", p, (long)fd);
}
static void next(void) { char t[2] = { (char)('1' + phase), 0 }; put("/disk/phase.txt", t); }
static mv_tid_t stub(const char *how)
{
	const char *av[] = { "Stub", how, 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Stub.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	mv_tid_t p = mv_exec(&x);
	if (p <= 0 || !win(how)) say("the stub %s: %ld  WRONG\n", how, (long)p);
	return p;
}
static void power(void)                 /* "Switch off…", the last item of the menu at the sign */
{
	click(12, 12);
	quiet(500);
	if (phase == 0 && run == 'A') { static int once; if (!once++) shot("menu"); }
	say("EMU KEYS 82 82u\n");               /* up: the last one */
	quiet(150);
	key(0x28);
}
static long flags(void) { struct mv_os_info oi = { .size = sizeof oi }; mv_os_info(&oi); return (long)oi.boot_flags; }
static const char *lang(void) { static struct mv_locale_cfg c; c.size = sizeof c; mv_locale_get(&c); return c.lang; }
static long dark(void) { struct mv_look l = { .size = sizeof l }; mv_look(&l); return (long)l.dark; }
#define SET "/disk/System/Settings/"
#define OLD "/sd2/malvina/Settings.old/"

/* ---- the run A: a card, the look dark, a program of the catalogue over the image's, one opened at the start */
static int32_t writer(void *arg)        /* a2: writes, neither synced nor closed */
{
	(void)arg;
	static char b[700];
	memset(b, 'w', sizeof b);
	int32_t fd = mv_open("/disk/bg.txt", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	for (;;) { mv_write(fd, b, sizeof b); quiet(5); }
	return 0;
}
static void a0(void)
{
	check("an ordinary start", flags(), 0);
	check("the card's program over the image's", has("/disk/Programs/over.txt", "card"), 1);
	check("the look from look.cfg", dark(), 1);
	check("the program of autostart.cfg is open", win("quick"), 1);
	/* the calls */
	struct mv_closing c = { .size = sizeof c };
	check("mv_shutdown: no such way", mv_shutdown(3), MV_EINVAL);
	check("mv_close_all: no such thing to do", mv_close_all(3, 0), MV_EINVAL);
	check("mv_close_all: nobody follows it", mv_close_all(MV_CLOSE_POLL, &c), MV_EINVAL);
	check("the old stub's", stub("old") > 0, 1);
	check("asked: both are there, not the caller", mv_close_all(MV_CLOSE_START, &c), 2);
	for (int k = 0; k < 100 && mv_close_all(MV_CLOSE_POLL, &c) > 0; k++) quiet(20);
	check("the dialog that was open first, then its window: all closed", mv_close_all(MV_CLOSE_POLL, &c), 0);
	check("none of them is named", c.proc, 0);
	/* yes, and the program works on (writes its file) longer than 2 s: not refused */
	mv_tid_t p = stub("slow");
	mv_close_all(MV_CLOSE_START, &c);
	win("slow question");
	mv_close_all(MV_CLOSE_POLL, &c);
	check("its question is seen", c.state, MV_CLOSING_ASKS);
	key(0x1C);                              /* y */
	long refused = 0, n = 1;
	for (int k = 0; k < 60 && n > 0; k++) { quiet(100); n = mv_close_all(MV_CLOSE_POLL, &c); refused |= n > 0 && c.state == MV_CLOSING_REFUSED; }
	check("busy after the answer: never refused", refused, 0);
	check("and then closed", n, 0);
	mv_close_all(MV_CLOSE_STOP, 0);
	p = stub("ask");
	mv_close_all(MV_CLOSE_START, &c);
	for (int k = 0; k < 100 && c.state != MV_CLOSING_ASKS; k++) { quiet(20); mv_close_all(MV_CLOSE_POLL, &c); }
	check("the question is seen", c.state, MV_CLOSING_ASKS);
	check("whose it is", c.proc == p && !strcmp(c.name, "ask"), 1);
	win("ask question");
	key(0x11);                              /* n */
	quiet(300);
	check("without the question a moment is given", (mv_close_all(MV_CLOSE_POLL, &c), (long)c.state), MV_CLOSING_WAIT);
	quiet(2000);
	check("the program stays: refused", (mv_close_all(MV_CLOSE_POLL, &c), (long)c.state), MV_CLOSING_REFUSED);
	mv_close_all(MV_CLOSE_STOP, 0);
	mv_close_all(MV_CLOSE_STOP, 0);
	check("not followed any more", mv_close_all(MV_CLOSE_POLL, &c), MV_EINVAL);
	/* an install cut short: an ordinary start finishes it, a safe one does not */
	mv_mkdir("/sd2/malvina/Packages/cut.new", 0755);
	put("/sd2/malvina/Packages/cut.new/0", "new");
	put("/sd2/malvina/Packages/cut.do", "ver 1\nshow 1.0\nos 0.1\nfile Programs/cut.txt\n");
	/* the same by the hand */
	stub("quick");
	power();
	check("the question", win("Выключение"), 1);
	shot("ask");
	key(0x29);                              /* Esc */
	check("cancelled", gone("Выключение", 1000), 1);
	check("nobody was asked", __mv_wm_titled("quick") + __mv_wm_titled("ask"), 2);
	power();
	win("Выключение");
	key(0x28);                              /* Enter: off */
	check("the program's question", win("ask question"), 1);
	quiet(1000);
	check("the window that waits", win("Выключение"), 1);
	shot("waits");
	check("the other has closed", __mv_wm_titled("quick"), 0);
	key(0x11);                              /* n: the question has the keyboard */
	quiet(2500);                            /* the box goes when the state changes, then a new one: no gap taken */
	check("its No cancels the switching off", gone("Выключение", 2000), 1);
	check("and the program is there", __mv_wm_titled("ask"), 1);
	/* the safe mode by the check box */
	power();
	win("Выключение");
	wclick(64, 78);
	wclick(330, 25);
	win("ask question");
	next();
	key(0x1C);                              /* y */
	quiet(5000);
	check("restarted", 0, 1);
}
static void a1(void)
{
	check("the safe mode", flags(), MV_BOOT_SAFE);
	check("the cut install is not finished in safe mode", text("/sd2/malvina/Packages/cut.do") != 0 && text("/sd2/malvina/Programs/cut.txt") == 0, 1);
	check("the image's program, not the card's", has("/disk/Programs/over.txt", "image"), 1);
	check("the look by default", dark(), 0);
	check("the language as chosen", !strcmp(lang(), "ru"), 1);
	struct mv_locale_cfg lc = { .size = sizeof lc };
	check("the keyboards: English and the language's", (mv_locale_get(&lc), __builtin_popcount(lc.keymaps)), 2);
	check("the key that switches them: the usual", lc.keysw, MV_KEYSW_CTRL_SHIFT);
	lc.keysw = MV_KEYSW_CAPS;
	check("another key for the keyboards: taken", mv_locale_set(&lc), 0);
	check("but not written", has(SET "locale.cfg", "caps"), 0);
	check("its window", win("Безопасный режим"), 1);
	quiet(500);
	check("no program at the start", __mv_wm_titled("quick"), 0);
	shot("safe");
	struct mv_look l = { sizeof l, 1, 0, MV_DOCK_LEFT, 0 };
	mv_look_set(&l);
	quiet(300);
	check("another look is not written", has(SET "look.cfg", "left"), 0);
	win("Безопасный режим");
	shot("safedark");
	wclick(425, 25);                        /* grey: nothing */
	check("not without a choice", win("Безопасный режим"), 1);
	power();
	check("«Выключить…» with the window open", win("Выключение"), 1);
	key(0x29);
	check("cancelled", gone("Выключение", 1000), 1);
	win("Безопасный режим");
	wclick(64, 306 - 146);
	wclick(64, 306 - 192);
	next();
	wclick(425, 25);
	quiet(6000);
	check("restarted", 0, 1);
}
static void a2(void)
{
	check("an ordinary start again", flags(), 0);
	check("the settings as in the image", has(SET "look.cfg", "light"), 1);
	check("the old ones are kept", has(OLD "look.cfg", "dark"), 1);
	check("the language too", !strcmp(lang(), "ru"), 1);
	check("the network", has("/disk/System/esp32.net", "mine"), 1);
	check("the games' player", has(SET "games.cfg", "player"), 1);
	check("the catalogue's program has gone", has("/disk/Programs/over.txt", "image"), 1);
	check("its list too", text("/sd2/malvina/Packages/over.pkg") == 0, 1);
	check("an install that was cut", text("/sd2/malvina/Packages/cut.do") == 0 && text("/sd2/malvina/Packages/cut.new/0") == 0, 1);
	check("and it was not finished at this start", text("/sd2/malvina/Packages/cut.pkg") == 0 && text("/disk/Programs/cut.txt") == 0, 1);
	check("the user's file", has("/sd2/malvina/Documents/d.txt", "doc"), 1);
	struct mv_look l = { sizeof l, 0, 1, MV_DOCK_BOTTOM, 0 };
	mv_look_set(&l);                        /* the small font in the frame */
	stub("hung");
	power();
	win("Выключение");
	key(0x28);
	quiet(6500);
	check("the program that does not answer", win("Выключение"), 1);
	shot("hung");
	wclick(90, 25);                         /* the left one */
	check("cancelled", gone("Выключение", 1000), 1);
	check("the program goes on", __mv_wm_titled("hung"), 1);
	/* a file still written by a task without a window, all the time: never 300 ms idle, so only the end's sync writes it */
	struct mv_spawn sp = { sizeof sp, writer, 0, 4096, MV_PRI_NORMAL, { 0 }, "writer" };
	mv_task_spawn(&sp);
	power();
	win("Выключение");
	key(0x28);
	quiet(6500);
	win("Выключение");
	next();
	say("POWER OFF COMES\n");
	wclick(330, 25);                        /* the program closed by force */
	quiet(9000);
	check("switched off", 0, 1);
}
static void a3(void)
{
	check("started by a key", flags(), 0);
	struct mv_stat st = { .size = sizeof st };
	long n = mv_stat("/disk/bg.txt", &st) ? -1 : (long)st.bytes;
	say("bg.txt: %ld bytes\n", n);
	check("the writer's file on the disk, whole", n >= 7000 && n % 700 == 0, 1);
}

/* ---- the run B: no card, the system in English, F8 in the boot ROM */
static void b0(void)
{
	check("F8: the safe mode", flags(), MV_BOOT_SAFE);
	check("its window", win("Safe mode"), 1);
	shot("safe-en");
	wclick(64, 306 - 146);
	next();
	wclick(425, 25);
	quiet(6000);
	check("restarted", 0, 1);
}
static void b1(void)
{
	check("an ordinary start", flags(), 0);
	check("the old settings beside", has("/disk/System/Settings.old/look.cfg", "dark"), 1);
	check("the look by default", dark(), 0);
	check("no look.cfg", text(SET "look.cfg") == 0, 1);
	check("the player", has(SET "games.cfg", "player"), 1);
	struct mv_locale_cfg lc = { .size = sizeof lc };
	mv_locale_get(&lc);
	check("the language's file kept: its key for the keyboards", lc.keysw, MV_KEYSW_CAPS);
	next();
	mv_shutdown(MV_DOWN_RESTART);
	check("restarted by the call", 0, 1);
}
static void b2(void) { check("after the call: an ordinary start", flags(), 0); }

/* ---- the run C: a card taken out under a file */
static void c0(void)
{
	int32_t fd = mv_open("/sd2/open.txt", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	check("a file on the card", fd >= 0, 1);
	mv_write(fd, "x", 1);
	say("EMU MEDIA sd2 eject\n");
	quiet(1500);
	mv_stat("/sd2/open.txt", &(struct mv_stat){ .size = sizeof(struct mv_stat) });
	check("mv_shutdown: an error, the system goes on", mv_shutdown(MV_DOWN_OFF), MV_ESTALE);
	power();
	win("Выключение");
	wclick(330, 25);                        /* restart */
	quiet(1000);
	check("the error's window", win("Перезагрузка"), 1);
	shot("disk");
	key(0x28);                              /* again */
	quiet(500);
	check("it is there again", win("Перезагрузка"), 1);
	next();
	wclick(290, 25);                        /* anyway */
	quiet(6000);
	check("restarted", 0, 1);
}
static void c1(void) { check("restarted all the same", flags(), 0); }

int32_t k_init_task(void *arg)
{
	(void)arg;
	__mv_lib_preload("c");
	__mv_fs_start();
	__mv_state_start();
	__mv_wm_start();
	__mv_wm_desktop(1);
	const char *t = text("/disk/run.txt");
	run = t ? t[0] : '?';
	t = text("/disk/phase.txt");
	phase = t ? t[0] - '0' : 0;
	say("POWER START %c%d\n", run, phase);
	__mv_wm_autostart();
	static void (*const a[])(void) = { a0, a1, a2, a3 }, (*const b[])(void) = { b0, b1, b2 }, (*const c[])(void) = { c0, c1 };
	(run == 'A' ? a : run == 'B' ? b : c)[phase]();
	say("O28POWER END %c%d %d WRONG\n", run, phase, bad);
	__mv_wm_quit(1);
	__mv_fs_quit();
	return 0;
}
