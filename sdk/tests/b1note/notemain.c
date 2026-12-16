/* Б1.2 b1note: Notepad.mvx («Блокнот», sketch docs/sketches/b12-notepad.png) on the fonts' disk in Russian, no
 * notepad.cfg; /disk/Documents: заметки.txt (the sketch's text), readme.txt, план.md, long.txt (1000 lines), a folder.
 * Started with заметки.txt: «перенос строк по словам» selected by the mouse (n1, sketch A); F10: «Файл» (n2, B),
 * → «Правка» (n3, C), → «Вид»: wrap off, the menu again (n4, D); wrap on; «стр» selected, Ctrl+H: the bar, «строк»
 * pasted into Заменить, F3 (n5, E); Ctrl+O: the file dialog in Documents (n6, F), readme.txt opened by the keys;
 * Ctrl+N, "hello" typed, Ctrl+Shift+S: Save as (n7, G), a bare "hello" over its name, Enter: hello.txt written; Save as
 * readme.txt: «Заменить?», Esc: not written; a change, Ctrl+W: the question (n8, H), «Сохранить»: written, the
 * program ends, notepad.cfg written. Again with long.txt: its cost, Ctrl+End, the status (n9). Replace all, undo.
 * Frames (the screen's without the clock): notecheck.py against ref/ (NOTESHOT x y w h); notepad.cfg (NOTECFG lines) against ref/notepad.cfg. */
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
/* Б1.2: the file dialog shows a row of that name (its ui found by its size, dumped) */
typedef struct mv_ui mv_ui_t;
mv_ui_t *__mv_ui_find(int32_t ww, int32_t wh);
void __mv_ui_dump(mv_ui_t *u, void (*out)(const char *line));
static char row_hex[200];
static int row_found;
static void row_scan(const char *l) { if (!strncmp(l, "UIR ", 4) && strstr(l, row_hex)) row_found = 1; }
static int dlg_shows(const char *name)   /* waits up to 3 s */
{
	char *o = row_hex;
	*o++ = ' ';
	for (const char *c = name; *c; c++) o += sprintf(o, "%02X", (uint8_t)*c);
	strcpy(o, "09");
	for (int k = 0; k < 30; k++) {
		mv_ui_t *fu = __mv_ui_find(620, 394);
		row_found = 0;
		if (fu) __mv_ui_dump(fu, row_scan);
		if (row_found) return 1;
		quiet(100);
	}
	return 0;
}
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
	if (!__mv_wm_title_rect(t, r) || (w && r[2] != w + 2) || (h && r[3] != h + 26)) return 0;
	wx = r[0]; wy = r[1]; ww = r[2]; wh = r[3];
	return 1;
}
static int win_of(const char *t, int w, int h)  /* the window titled t (its content w x h, 0: any), within 3 s, staying 100 ms */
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
static mv_tid_t app;
static void settled(void)               /* Notepad idle (its time not growing for 300 ms) */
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
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(150); settled(); }
static void shot(const char *name, int x, int y, int w, int h)
{
	point(790, 590, 0);
	settled();
	say("NOTESHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static int titled(const char *t, int n)   /* n windows of that title (a dialog and its alert share it) */
{
	for (int k = 0; k < 300; k++) { if (__mv_wm_titled(t) == n) return 1; quiet(10); }
	return 0;
}
static char got[4000];
static const char *read_all(const char *p)
{
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), n = 0;
	if (fd >= 0) { n = mv_read(fd, got, sizeof got - 1); mv_close(fd); }
	got[n > 0 ? n : 0] = 0;
	return fd < 0 ? "(none)" : got;
}
static int cwp = 8, lh = 17;            /* Mono 13: a character's width, a row */
static void at(int row, int col, int buttons) { point(wx + 1 + 6 + col * cwp, wy + 25 + 4 + row * lh + lh / 2, buttons); }
static mv_tid_t start(const char *file)
{
	const char *av[] = { "Notepad.mvx", file, 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Notepad.mvx", av, 0, "/disk/Documents", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&x);
}
static void ended(void) { for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10); }

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);
	struct mv_stat st = { .size = sizeof st };                      /* run.sh put them in (fixed times: the dialog's frames) */
	check("/disk/Documents: заметки.txt, long.txt, a folder", !mv_stat("/disk/Documents/заметки.txt", &st) && st.bytes > 800 &&
	      !mv_stat("/disk/Documents/long.txt", &st) && st.bytes == 49000 && !mv_stat("/disk/Documents/Папка", &st), 1);
	mv_font_t *mf = mv_font_open("Malvina Mono", 13, MV_FONT_MONO);
	struct mv_font_metrics m = { .size = sizeof m };
	if (mf) { mv_font_metrics(mf, &m); cwp = m.max_advance; mv_font_close(mf); }

	uint64_t t0 = mv_time_us();
	app = start("заметки.txt");                                    /* relative: to the folder it runs in */
	int came = win_of("заметки.txt — Блокнот", 640, 460);
	say("cost: Notepad.mvx started with заметки.txt, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("Notepad.mvx starts with заметки.txt (relative): 640 x 460", came, 1);
	if (!came) goto end;
	char nm[64] = "";
	check("  its name in the language (the top bar): Блокнот", mvx2_local_name("/disk/Programs/Notepad.mvx", nm, sizeof nm) && !strcmp(nm, "Блокнот"), 1);
	settled();
	/* A: row 2 "1. Дописать «Блокнот» для Malvina: перенос строк по словам, ..." - the words at 35..58 */
	at(2, 35, 1);
	at(2, 58, 1);
	at(2, 58, 0);
	shot("n1", wx, wy, ww, wh);

	keys("67 67u");                                                 /* F10: «Файл», «Создать» lit */
	keys("81 81u");                                                 /* Down: «Открыть…» */
	shot("n2", 0, 0, 700, 600);
	keys("79 79u");                                                 /* Right: «Правка», its second lit (the row kept) */
	keys("81 81u 81 81u");                                          /* «Вырезать», «Копировать» */
	shot("n3", 0, 0, 700, 600);
	keys("41 41u");
	keys("67 67u 79 79u 79 79u 40 40u");                            /* «Вид», «Перенос по словам»: wrap off */
	settled();
	keys("67 67u 79 79u 79 79u 81 81u 81 81u");                     /* the menu again: «Шрифт 16» lit */
	shot("n4", 0, 0, 700, 600);
	keys("41 41u");
	keys("67 67u 79 79u 79 79u 40 40u");                            /* wrap on again */

	/* E: «стр» of «строк» on row 2 (col 43..46) selected, Ctrl+H; «строк» pasted into the second field, F3 */
	at(2, 43, 1);
	at(2, 46, 1);
	at(2, 46, 0);
	keys("224 11 11u 224u");
	check("Ctrl+H: the bar (the window still 640 x 460)", win_of("заметки.txt — Блокнот", 640, 460), 1);
	mv_clip_put("text/plain;charset=utf-8", "строк", 10);
	keys("43 43u");                                                 /* Tab: to Заменить; the mouse there too */
	point(wx + 1 + 84 + 20, wy + 25 + 460 - 22 - 64 + 35 + 12, 1);
	point(wx + 1 + 84 + 20, wy + 25 + 460 - 22 - 64 + 35 + 12, 0);
	keys("224 25 25u 224u");                                        /* Ctrl+V into it */
	keys("60 60u");                                                 /* F3: the next */
	shot("n5", wx, wy, ww, wh);
	keys("41 41u");                                                 /* Esc: the bar closed */

	keys("224 18 18u 224u");                                        /* Ctrl+O */
	check("Ctrl+O: the file dialog, 620 x 394", win_of("Открыть", 620, 394), 1);
	shot("n6", 0, 0, 700, 600);
	/* Documents: Папка, hello.lua (no: the type Text shows lua), long.txt, readme.txt, заметки.txt, план.md: readme by Down */
	keys("74 74u");                                                 /* Home: the first row */
	keys("81 81u 81 81u 81 81u");                                   /* Папка, hello.lua, long.txt, readme.txt */
	quiet(200);
	int32_t af = mv_open("/disk/Documents/a.txt", MV_O_WRONLY | MV_O_CREAT, 0644);   /* Б1.2: another program's file */
	if (af >= 0) mv_close(af);
	check("  Б1.2: a.txt made by another program: the dialog shows it", dlg_shows("a.txt"), 1);
	keys("40 40u");                                                 /* the cursor kept on readme.txt (a row lower now) */
	check("readme.txt opened by the dialog", win_of("readme.txt — Блокнот", 640, 460), 1);
	check("  the dialog gone", __mv_wm_titled("Открыть"), 0);
	mv_unlink("/disk/Documents/a.txt");

	keys("224 17 17u 224u");                                        /* Ctrl+N */
	check("Ctrl+N: untitled", win_of("Без имени — Блокнот", 640, 460), 1);
	keys("11 11u 8 8u 15 15u 15 15u 18 18u");                       /* hello */
	check("  typed: *", win_of("*Без имени — Блокнот", 640, 460), 1);
	keys("224 225 22 22u 225u 224u");                               /* Ctrl+Shift+S */
	check("Ctrl+Shift+S: Save as, 620 x 394", win_of("Сохранить как", 620, 394), 1);
	shot("n7", 0, 0, 700, 600);
	keys("225 77 77u 225u");                                        /* Shift+End: all of «Untitled.txt» (О15.5) */
	keys("11 11u 8 8u 15 15u"); keys("15 15u 18 18u"); keys("40 40u");   /* a bare hello, Enter: the dialog adds .txt
	                                         * (a window's queue is 16 events: a key is 3 of them, keys in short runs) */
	check("saved: hello.txt", win_of("hello.txt — Блокнот", 640, 460), 1);
	check("  its text", !strcmp(read_all("/disk/Documents/hello.txt"), "hello"), 1);
	keys("224 225 22 22u 225u 224u");                               /* Save as readme.txt: asked over */
	win_of("Сохранить как", 620, 394);
	keys("21 21u 8 8u 4 4u"); keys("7 7u 16 16u 8 8u"); keys("40 40u");   /* readme, Enter */
	check("  readme: «Заменить?» over the dialog", titled("Сохранить как", 2), 1);
	keys("41 41u");                                                 /* Esc: no */
	check("  not replaced", !strcmp(read_all("/disk/Documents/readme.txt"), "Malvina OS\r\nreadme\r\n"), 1);
	keys("41 41u");                                                 /* Esc: the dialog gone */
	check("  the dialog gone", __mv_wm_titled("Сохранить как"), 0);

	keys("77 77u 30 30u");                                          /* End, 1: "hello1" */
	keys("224 26 26u 224u");                                        /* Ctrl+W: asked */
	quiet(300);
	settled();
	shot("n8", 0, 0, 700, 600);
	keys("40 40u");                                                 /* Enter: Сохранить */
	ended();
	check("Сохранить: written, the program ended", __mv_alive(app), 0);
	check("  hello.txt", !strcmp(read_all("/disk/Documents/hello.txt"), "hello1"), 1);
	read_all("/disk/System/Settings/notepad.cfg");
	check("  notepad.cfg written", got[0] != 0, 1);
	for (char *p = got, *e; *p; p = e + 1) {
		if (!(e = strchr(p, '\n'))) break;
		*e = 0;
		say("NOTECFG %s\n", p);
	}

	t0 = mv_time_us();
	app = start("/disk/Documents/long.txt");
	came = win_of("long.txt — Блокнот", 0, 0);
	say("cost: Notepad.mvx with long.txt (1000 lines, 50 KB): its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("again with long.txt", came, 1);
	settled();
	t0 = mv_time_us();
	keys("224 77 77u 224u");                                        /* Ctrl+End */
	say("cost: Ctrl+End in 1000 lines, drawn: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	keys("224 11 11u 224u");                                        /* Ctrl+H: replace all "fox" by "cat": one undo step */
	keys("9 9u 18 18u 27 27u");                                     /* f o x */
	keys("43 43u");                                                 /* Tab: Найти -> Заменить (board: it went to ▲) */
	keys("6 6u 4 4u 23 23u");                                       /* c a t */
	t0 = mv_time_us();
	point(wx + 1 + 416 + 50, wy + 25 + wh - 26 - 22 - 64 + 35 + 12, 1);   /* Заменить все */
	point(wx + 1 + 416 + 50, wy + 25 + wh - 26 - 22 - 64 + 35 + 12, 0);
	settled();
	say("cost: replace all 1000 in 1000 lines: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	shot("n9", wx, wy, ww, wh);
	read_all("/disk/Documents/long.txt");
	check("replace all: not saved yet", !strncmp(got, "0001 the quick brown fox", 24), 1);
	keys("41 41u");                                                 /* Esc: the bar closed, the keys the text's */
	keys("224 22 22u 224u");                                        /* Ctrl+S */
	read_all("/disk/Documents/long.txt");
	check("  saved: cat", !strncmp(got, "0001 the quick brown cat", 24) && !strncmp(got + 49, "0002 the quick brown cat", 24), 1);
	keys("224 29 29u 224u");                                        /* Ctrl+Z: all back */
	keys("224 22 22u 224u");                                        /* Ctrl+S */
	read_all("/disk/Documents/long.txt");
	check("undo, saved: the first line as it was", !strncmp(got, "0001 the quick brown fox", 24), 1);
	keys("224 26 26u 224u");                                        /* Ctrl+W: no changes, no question */
	ended();
	check("  closed: ended", __mv_alive(app), 0);
end:
	say("B1NOTE END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
