/* О6.2 o6files: Files.mvx (OS-API 61; sketch o6-files.png A, B) on an image of known files (mkimg.py), started as the
 * desktop starts it: /disk in a table (folders first, by name; Latin, then Cyrillic, ё after е), Enter on a folder,
 * Alt+← back with it selected, the size column's title clicked, Ctrl+2 / Ctrl+1, Ctrl+H (hidden files), a path
 * typed into the field, a folder of 300 (its cost), End, Backspace up, the trash not made yet, a bad path, a card
 * in SD2 / opened / taken out (back to /disk), Ctrl+W. Frames: filescheck.py draws the window from the image's
 * list and the run's FILESHOT lines. */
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
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern hw_win_t __mv_wm_hw[8];
extern int32_t __mv_wm_clock_delta;
extern volatile uint32_t __mv_fs_media;
static int bad;
static void say(const char *f, ...)
{
	char b[600];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-72s %s  %s\n", what, got, ok ? "ok" : "WRONG");
	if (!ok) bad++;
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
static int cx, cy;                      /* the window's content on the screen */
static void click(int x, int y) { point(cx + x, cy + y, 1); point(cx + x, cy + y, 0); quiet(150); }
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(250); }
static int files_at(void)               /* the window 700 x 476 with its frame: its content found */
{
	for (int k = 0; k < 7; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == 700 && __mv_wm_hw[k].h == 476) { cx = __mv_wm_hw[k].x + 1; cy = __mv_wm_hw[k].y + 25; return 1; }
	return 0;
}
static int windows(int w, int h)        /* the hardware layers of windows of that size (h 0: any); the focused window
                                         * is one, the others are in the background's */
{
	int n = 0;
	for (int k = 0; k < 7; k++) if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == w && (!h || __mv_wm_hw[k].h == h)) n++;
	return n;
}
#define ALERT() windows(302, 0)          /* mv_ui_alert's window, 300 wide */
static int alert_wait(int want)         /* within 3 s */
{
	for (int k = 0; k < 300; k++) { if ((ALERT() > 0) == want) return 1; quiet(10); }
	return 0;
}
#define TERM_W 666                      /* the terminal's window with its frame (80 x 25) */
#define TERM_H 434
static int term_wait(int want)          /* a terminal's window there (1) / gone (0) within 3 s */
{
	for (int k = 0; k < 300; k++) { if ((windows(TERM_W, TERM_H) > 0) == want) return 1; quiet(10); }
	return 0;
}
static const char *slurp(const char *p)
{
	static char b[64];
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	b[n > 0 ? n : 0] = 0;
	return b;
}
static void open_row(int r)             /* a row of the table clicked, Enter */
{
	click(300, 64 + 20 * r + 10);
	keys("40 40u");
}
static mv_tid_t files;
static void cost(const char *k, const char *what)   /* keys sent; Files' CPU time till it waits */
{
	struct mv_task_info ti = { sizeof ti };
	mv_task_info(files, &ti);
	uint64_t c0 = ti.cpu_us, c1 = c0, t0 = mv_time_us(), t1 = t0;
	say("EMU KEYS %s\n", k);
	for (int n = 0, still = 0; n < 400 && still < 5; n++) {
		quiet(20);
		mv_task_info(files, &ti);
		if (ti.cpu_us != c1) { c1 = ti.cpu_us; t1 = mv_time_us(); still = 0; } else still++;
	}
	say("cost: %s: CPU %lu ms, done after %lu ms\n", what, (unsigned long)((c1 - c0) / 1000), (unsigned long)((t1 - t0) / 1000));
}
static void hex(char *o, const char *s)
{
	static const char d[] = "0123456789ABCDEF";
	if (!*s) { strcpy(o, "-"); return; }
	for (; *s; s++) { *o++ = d[(uint8_t)*s >> 4]; *o++ = d[*s & 15]; }
	*o = 0;
}
/* the state the run has led to: the check draws the window from it and the image's list */
static void shot_tip(const char *name, const char *path, int icons, int col, int down, int hidden, const char *sel, int back_on, int hov)
{
	if (hov) { point(cx + 150 + 30 * (hov - 1) + 13, cy + 20, 0); quiet(900); }   /* over ← / ↑: its tooltip after 0.6 s */
	else { point(790, 300, 0); quiet(200); }
	struct mv_volume v[3];
	for (int k = 0; k < 3; k++) { v[k].size = sizeof v[k]; if (mv_volume_info((uint32_t)k + 1, &v[k]) < 0) v[k].flags = 0; }
	char hp[600], hs[600];
	hex(hp, path); hex(hs, sel);
	say("FILESHOT %s %d %d %s %d %d %d %d %s %d %lu %lu %d %lu %lu %lu %lu %d %ld %ld\n", name, cx, cy, hp, icons, col, down, hidden, hs, back_on,
	    (unsigned long)v[0].free_bytes, (unsigned long)v[0].total_bytes, (v[1].flags & MV_VOL_PRESENT) != 0,
	    (unsigned long)v[1].free_bytes, (unsigned long)v[1].total_bytes, (unsigned long)v[2].free_bytes, (unsigned long)v[2].total_bytes,
	    hov, (long)__mv_wm_pointer[0], (long)__mv_wm_pointer[1]);
	say("EMU SHOTS 1 %s\n", name);
	quiet(100);
}
static void shot(const char *name, const char *path, int icons, int col, int down, int hidden, const char *sel, int back_on)
{
	shot_tip(name, path, icons, col, down, hidden, sel, back_on, 0);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	int64_t t = mv_clock() % 86400;
	__mv_wm_clock_delta = (int32_t)(9 * 3600 + 30 * 60 + 2 - t);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0); mv_font_open(0, 12, MV_FONT_BOLD);
	mv_font_open(0, 11, 0); mv_font_open(0, 11, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);

	const char *av[] = { "Files.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Files.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	uint64_t t0 = mv_time_us();
	files = mv_exec(&x);
	int came = 0;
	for (int k = 0; k < 1500 && !(came = files_at()); k++) quiet(10);
	say("cost: Files.mvx started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("Files.mvx starts: its window 700 x 476", came, 1);
	if (!came) { struct mv_task_info ti = { sizeof ti }; say("files: tid %ld, alive %d, info %ld\n", (long)files, __mv_alive(files), (long)mv_task_info(files, &ti)); for (int k = 0; k < 7; k++) say("hw %d: ctrl %x %d x %d\n", k, __mv_wm_hw[k].ctrl, __mv_wm_hw[k].w, __mv_wm_hw[k].h); }
	if (!came) goto end;
	quiet(600);                             /* the free space after the first frame */
	shot("f1", "/disk", 0, 0, 0, 0, "big", 0);

	keys("81 81u");                         /* Down: Documents */
	keys("40 40u");                         /* Enter: into it */
	shot("f2", "/disk/Documents", 0, 0, 0, 0, "", 1);
	shot_tip("f2t", "/disk/Documents", 0, 0, 0, 0, "", 1, 1);   /* the pointer on ◀: "Назад (Alt+←)" */
	keys("226 80 80u 226u");                /* Alt+←: back, Documents selected */
	click(150 + 1 + 310 + 20, 50);          /* the title "Размер": by size, up */
	shot("f3", "/disk", 0, 1, 0, 0, "Documents", 0);
	click(150 + 1 + 310 + 20, 50);          /* again: down */
	keys("224 31 31u 224u");                /* Ctrl+2: icons */
	shot("f4", "/disk", 1, 1, 1, 0, "Documents", 0);
	keys("224 30 30u 224u");                /* Ctrl+1 */
	click(150 + 20, 50);                    /* "Имя": by name, up */
	keys("224 11 11u 224u");                /* Ctrl+H: the hidden ones too */
	shot("f5", "/disk", 0, 0, 0, 1, "Documents", 0);
	keys("224 11 11u 224u");

	click(400, 20);                         /* the path field: typed into, Enter */
	keys("77 77u 56 56u 5 5u 12 12u 10 10u");   /* End, "/big" */
	cost("40 40u", "Enter on /disk/big (300 files) in the path field: read, sorted, shown");
	keys("77 77u");                         /* End: the last, scrolled */
	shot("f6", "/disk/big", 0, 0, 0, 0, "f299.txt", 1);
	keys("42 42u");                         /* Backspace: up, big selected */
	shot("f6u", "/disk", 0, 0, 0, 0, "big", 1);
	click(60, 232);                         /* Корзина (not made yet): empty */
	shot("f7", "/disk/.Trash", 0, 0, 0, 0, "", 1);
	click(400, 20);
	keys("77 77u 27 27u 40 40u");           /* "/disk/.Trashx": no such folder: an alert */
	keys("41 41u");                         /* Esc: the alert gone */
	check("a bad path: Files still there", __mv_alive(files), 1);

	say("EMU MEDIA sd2 swap\n");            /* a card: Files told, SD2 on in the side list */
	quiet(1200);
	check("a card in: fs has it", __mv_fs_media >> 1 & 1, 1);
	click(60, 88);                          /* SD2 */
	quiet(300);
	say("EMU MEDIA sd2 eject\n");           /* taken out while shown: back to /disk */
	quiet(1200);
	shot("f8", "/disk", 0, 0, 0, 0, "big", 0);

	/* opening (OS-API 61 ж); /disk by name: 0 big, 1 Documents, 2 Programs, 3 System, 4 Пустая, 5 AUTORUN.MVX,
	 * 6 data.bin, 7 demo.sh, 8 hello.lua, 9 readme.txt, 10 z.txt, 11 ель.txt, 12 Ёлка.txt, 13 заметки.lua, 14 картинка.png */
	open_row(8);
	check("hello.lua: the terminal (-hold) comes", term_wait(1), 1);
	quiet(1500);
	check_s("  lua ran it", slurp("/disk/ran.txt"), "lua ok");
	say("EMU SHOTS 1 o1\n");
	quiet(100);
	check("  the script ended: the window stays", windows(TERM_W, TERM_H), 1);
	keys("40 40u");                         /* Enter: closed */
	check("  Enter: it goes", term_wait(0), 1);
	open_row(7);
	check("demo.sh: the terminal", term_wait(1), 1);
	quiet(1500);
	check_s("  sh ran it, in the folder shown (its cwd)", slurp("/disk/ran_sh.txt"), "sh ok\n");
	keys("41 41u");
	check("  Esc: it goes", term_wait(0), 1);
	open_row(9);
	check("readme.txt: the terminal (cat)", term_wait(1), 1);
	quiet(1200);
	say("EMU SHOTS 1 o2\n");
	quiet(100);
	keys("40 40u");
	check("  Enter: it goes", term_wait(0), 1);
	open_row(6);
	quiet(300);
	check("data.bin (NUL in it): no terminal, an alert", windows(TERM_W, TERM_H) == 0 && ALERT() == 1, 1);
	say("EMU SHOTS 1 o3\n");
	quiet(100);
	keys("41 41u");
	quiet(300);
	check("  Esc: the alert gone", ALERT(), 0);
	uint64_t t1 = mv_time_us();
	open_row(5);
	check("AUTORUN.MVX (not a program): an alert", alert_wait(1), 1);
	say("cost: AUTORUN.MVX (2 MB, not MVX2): the alert after %lu ms\n", (unsigned long)((mv_time_us() - t1) / 1000));
	keys("41 41u");
	check("  Esc: gone", alert_wait(0), 1);
	open_row(14);
	check("картинка.png: an alert (no viewer yet)", alert_wait(1) && windows(TERM_W, TERM_H) == 0, 1);
	keys("41 41u");
	check("  Esc: gone", alert_wait(0), 1);
	open_row(2);                            /* into Programs: 0 Files.mvx, 1 Terminal.mvx */
	open_row(1);
	check("Terminal.mvx started: its window (the shell)", term_wait(1), 1);
	quiet(1500);
	keys("8 8u 27 27u 12 12u 23 23u 40 40u");   /* exit */
	check("  exit: it goes", term_wait(0), 1);
	check("Files still there", __mv_alive(files), 1);

	keys("224 26 26u 224u");                /* Ctrl+W */
	for (int k = 0; k < 300 && __mv_alive(files); k++) quiet(10);
	check("Ctrl+W: Files ended, its window gone", !__mv_alive(files) && !files_at(), 1);
end:
	say("O6FILES END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
