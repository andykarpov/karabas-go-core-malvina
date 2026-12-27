/* О31 o31about: the window "About" of every program of the catalogue (os/include/about.h), opened by its own menu - F10, the
 * last menu, its last line - as the user does; each window's frame against ref/ (aboutcheck.py). Then in one of them: the look
 * changed under it, all the ways to close, no memory lost; and in English. The programs: about.lst (run.sh, from packages/). */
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
int __mv_wm_title_rect(const char *t, int32_t r[4]);
static int bad;
static void say(const char *f, ...)
{
	char b[600];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	for (const char *s = b; *s; s++) *(volatile uint16_t *)0xE00018 = (uint16_t)(0x4500 | (uint8_t)*s);    /* the emulator's console, while a program (О64) has /dev/usb too */
}
static void check(const char *what, long got, long want)
{
	say("%-72s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static void key(int k) { say("EMU KEYS %d %du\n", k, k); quiet(120); }
static void click(int x, int y)
{
	for (int b = 1; b >= 0; b--) {
		say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], b);
		for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
		quiet(60);
	}
}
static int layers(void) { int n = 0; for (int k = 0; k < 8; k++) n += __mv_wm_hw[k].ctrl & 1; return n; }
static const char *title = "О программе";
static int32_t W[4];
static int on(void) { for (int k = 0; k < 150; k++) { if (__mv_wm_title_rect(title, W)) { quiet(150); return 1; } quiet(10); } return 0; }
static int off(void) { for (int k = 0; k < 150; k++) { if (!__mv_wm_title_rect(title, W)) { quiet(60); return 1; } quiet(10); } return 0; }
static mv_tid_t app;
static int base;
static void start(const char *path)
{
	struct mv_exec x = { sizeof x, path, 0, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	base = layers();
	app = mv_exec(&x);
	for (int k = 0; k < 800 && layers() <= base; k++) quiet(10);
	quiet(500);
}
static void stop(void)
{
	mv_task_kill(app);
	for (int k = 0; k < 500 && (__mv_alive(app) || layers() > base); k++) quiet(10);
	quiet(100);
}
static int about(void)                  /* F10, to the left: the last menu; up: its last line */
{
	for (int k = 0; k < 3; k++) {
		key(67); key(80); key(82); key(40);
		if (on()) return 1;             /* no: its menu comes after its pictures (the cards) */
		key(41);
		quiet(500);
	}
	return 0;
}
static void shot(const char *n)
{
	for (int k = 0; k < 150 && layers() < base + 2; k++) quiet(10);        /* told by its title, not on the screen yet: a program still busy with its start (nardy) */
	say("ABOUTSHOT %s %d %d %d %d\nEMU SHOTS 1 %s\n", n, (int)W[0], (int)W[1], (int)W[2], (int)W[3], n);
	quiet(120);
}
static void look(int dark, int small)
{
	struct mv_look l = { .size = sizeof l };
	mv_look(&l);
	l.dark = (uint32_t)dark;
	l.small = (uint32_t)small;
	mv_look_set(&l);
	quiet(300);
}
static long sram(void) { struct mv_mem_info m = { .size = sizeof m }; mv_mem_info(&m); return (long)m.sram_free; }
static long vram(void) { struct mv_mem_info m = { .size = sizeof m }; mv_mem_info(&m); return (long)m.vram_free; }

int32_t k_init_task(void *arg)
{
	static char lst[2048];
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(200);
	int32_t fd = mv_open("/disk/about.lst", MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, lst, sizeof lst - 1);
	if (fd >= 0) mv_close(fd);
	lst[n > 0 ? n : 0] = 0;
	const char *chess = 0, *play = 0;
	for (char *p = lst, *e; (e = strchr(p, '\n')) != 0; p = e + 1) {       /* "chess /disk/Programs/Games/Chess.mvx" */
		*e = 0;
		char *f = strchr(p, ' ');
		if (!f) continue;
		*f++ = 0;
		if (!strcmp(p, "chess")) chess = f;
		if (!strcmp(p, "play")) play = f;
		start(f);
		int ok = about();
		check(p, ok, 1);
		if (ok) shot(p);
		else { say("EMU SHOTS 1 bad_%s\n", p); quiet(200); }
		key(41);
		if (ok) check("  Esc: gone", off(), 1);
		check("  the program lives", __mv_alive(app) != 0, 1);
		stop();
	}
	if (!chess || !play) { check("chess and play in the list", 0, 1); goto end; }

	start(chess);
	check("again, the first time", about(), 1);
	key(40);
	check("  Enter: gone", off(), 1);
	quiet(100);                             /* the wm frees a closed window's surfaces a frame later (free_later) */
	long s0 = sram(), v0 = vram();
	about();
	click((int)W[0] + (int)W[2] - 14, (int)W[1] + 12);
	check("  the cross: gone", off(), 1);
	about();
	click((int)W[0] + (int)W[2] - 50, (int)W[1] + (int)W[3] - 26);
	check("  OK by the mouse: gone", off(), 1);
	for (int k = 0; k < 3; k++) { about(); key(41); off(); }
	quiet(100);
	check("  5 windows: no memory lost", s0 - sram() <= 0, 1);
	check("  nor the video memory", v0 - vram() <= 0, 1);
	about();
	look(1, 0);
	check("the dark theme under it: there", on(), 1);
	shot("chess_dark");
	look(1, 1);
	check("the small font under it: there", on(), 1);
	shot("chess_small");
	key(41);
	check("  Esc: gone", off(), 1);
	stop();

	struct mv_locale_cfg c = { .size = sizeof c };
	mv_locale_get(&c);
	strcpy(c.lang, "en");
	check("English", mv_locale_set(&c), 0);
	title = "About";
	start(play);
	check("play in English", about(), 1);
	shot("play_en");
	key(41);
	stop();
end:
	say("O31ABOUT END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
