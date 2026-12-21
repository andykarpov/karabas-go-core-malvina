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
static void typed(const char *s)        /* a key at a time, as typed: a window's queue holds 16 events (3 a key) */
{
	char t[16];
	while (*s) {
		int n = 0;
		while (*s == ' ') s++;
		while (*s && *s != ' ' && n < 15) t[n++] = *s++;
		t[n] = 0;
		if (n) { say("EMU KEYS %s\n", t); quiet(60); }
	}
	quiet(200);
}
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
	static char b[256];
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
static void hex(char *o, const char *s);
static int files_at(void);
static void files_focused(void)         /* its window on a layer of its own: the focused one */
{
	for (int k = 0; k < 300 && !files_at(); k++) quiet(10);
	quiet(100);
}
#define DLG() windows(380, 132)          /* the name's dialog: 378 x 106 and its frame */
static int dlg_wait(int want)           /* gone: then Files' window has the keyboard again */
{
	for (int k = 0; k < 300; k++) { if ((DLG() > 0) == want) { if (!want) files_focused(); return 1; } quiet(10); }
	return 0;
}
static void dlg_shot(const char *name, int kind, const char *text, int cur, int anchor)   /* the dialog's content */
{
	char ht[300];
	point(790, 300, 0);
	quiet(200);
	hex(ht, text);
	say("DLGSHOT %s %d %d %d %s %d %d\n", name, cx + 160 + 1, cy + 172 + 25, kind, ht, cur, anchor);   /* its frame at the middle of the content (as an alert) */
	say("EMU SHOTS 1 %s\n", name);
	quiet(100);
}
static void menu_item(int k)            /* Файл ▸ its k-th item (0: Открыть) */
{
	point(110, 12, 1); point(110, 12, 0); quiet(150);
	point(130, 39 + 24 * k, 1); point(130, 39 + 24 * k, 0); quiet(250);
}
static int there(const char *p) { struct mv_stat st = { .size = sizeof st }; return mv_stat(p, &st) == 0; }
static void put_file(const char *p, const char *s)
{
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, s, (uint32_t)strlen(s)); mv_close(fd); }
}
static int listed(const char *dir, const char *name)   /* О34: in dir's own list (a stat of /disk/Programs/x may be the card's: fs) */
{
	int32_t d = mv_opendir(dir), f = 0;
	struct mv_dirent de = { .size = sizeof de };
	while (d >= 0 && !f && mv_readdir(d, &de) == 0) f = !strcmp(de.name, name);
	if (d >= 0) mv_close(d);
	return f;
}
static int count_of(const char *dir)    /* its entries (not . / ..), -1: none */
{
	int32_t d = mv_opendir(dir), n = 0;
	if (d < 0) return -1;
	struct mv_dirent de = { .size = sizeof de };
	while (mv_readdir(d, &de) == 0) if (strcmp(de.name, ".") && strcmp(de.name, "..")) n++;
	mv_close(d);
	return n;
}
static mv_tid_t files;
extern mv_tid_t __mv_wm_sys_last;
extern const char *__mv_wm_sys_arg;
extern mv_tid_t __mv_wm_app_sent;
extern int32_t __mv_wm_sys_started;
const char *__mv_wm_opens_title(mv_tid_t p);
static const char *opens_title(mv_tid_t p) { const char *t = __mv_wm_opens_title(p); return t ? t : "(none)"; }
static int title_is(mv_tid_t p, const char *t, int ms)   /* within ms */
{
	for (int k = 0; k < ms / 10; k++) { if (!strcmp(opens_title(p), t)) return 1; quiet(10); }
	return 0;
}
static int alert1(void) { return ALERT(); }
#include "os/mvx2info.h"
int __mv_wm_titled(const char *t);
static int two_ctx(void) { return __mv_wm_titled("Файлы — /ram/ctx") == 2; }   /* Files and the "Блокнот" (Files' code) */
static int chooser(void) { return windows(400, 262); }   /* «Чем открыть»: 398 x 236 and its frame */
/* Б1.2: Files' table shows a row of that name (its ui found by its size, dumped: a row "name\t…") */
typedef struct mv_ui mv_ui_t;
mv_ui_t *__mv_ui_find(int32_t ww, int32_t wh);
void __mv_ui_dump(mv_ui_t *u, void (*out)(const char *line));
static char row_hex[200], cur_hex[300];
static int row_found;
static long el_val[16];
static void row_scan(const char *l)     /* a row of that name; the table's (element 4) cursor row */
{
	int i; unsigned kd, fl; long x, y, ww, hh, v; int sh; int r;
	if (sscanf(l, "UIEL %d %u %u %ld %ld %ld %ld %d %ld", &i, &kd, &fl, &x, &y, &ww, &hh, &sh, &v) == 9 && i >= 0 && i < 16) el_val[i] = v;
	if (strncmp(l, "UIR ", 4)) return;
	if (strstr(l, row_hex)) row_found = 1;
	long ic; unsigned rf; char t[300];
	if (sscanf(l, "UIR %d %d %ld %u %299s", &i, &r, &ic, &rf, t) == 5 && i == 4 && r == el_val[4]) strcpy(cur_hex, t);
}
static int shows(const char *name, int want)   /* waits up to 3 s for it shown (want 1) / not (0) */
{
	char *o = row_hex;
	*o++ = ' ';
	for (const char *c = name; *c; c++) o += sprintf(o, "%02X", (uint8_t)*c);
	strcpy(o, "09");
	for (int k = 0; k < 30; k++) {
		mv_ui_t *fu = __mv_ui_find(698, 450);
		row_found = 0;
		if (fu) __mv_ui_dump(fu, row_scan);
		if (row_found == want) return 1;
		quiet(100);
	}
	return 0;
}
static void open_cfg_put(const char *s) { mv_mkdir("/disk/System/Settings", 0755); put_file("/disk/System/Settings/open.cfg", s); }
int __mv_wm_titled(const char *t);
static int files2(void) { return __mv_wm_titled("Файлы — /ram/ctx/d"); }
static int in_d(void) { return there("/ram/ctx/d/f.txt"); }
/* OS-API 61 п: a context menu on layer 0 (a tooltip there is lower) */
int __mv_wm_menu_open(void);
static int menu_h(void) { return __mv_wm_menu_open() == 2 && (__mv_wm_hw[0].ctrl & 1) && __mv_wm_hw[0].w < 400 ? __mv_wm_hw[0].h : 0; }   /* on its layer by then */
static int menu_wait(int want) { for (int k = 0; k < 300; k++) { if ((menu_h() > 0) == want) return 1; quiet(10); } return 0; }
static void rclick(int x, int y) { point(cx + x, cy + y, 2); point(cx + x, cy + y, 0); }   /* in Files' content */
static void menu_pick(int y) { int x = __mv_wm_hw[0].x + 40, yy = __mv_wm_hw[0].y + y; point(x, yy, 0); quiet(60); point(x, yy, 1); point(x, yy, 0); quiet(200); }   /* y: the item's middle */
/* slice 4 */
static void go_path(const char *p)      /* the path field: all of it replaced by p (a-z 0-9 / . _ space), Enter */
{
	char b[16];
	click(400, 20);
	keys("74 74u 225 77 77u 225u");          /* Home, Shift+End */
	for (; *p; p++) {
		int c = (uint8_t)*p, k = c >= 'a' && c <= 'z' ? 4 + c - 'a' : c >= '1' && c <= '9' ? 30 + c - '1' : c == '0' ? 39
		      : c == '/' ? 56 : c == '.' ? 55 : c == ' ' ? 44 : c == '(' ? 38 : c == ')' ? 39 : c == '_' ? 45 : 0;
		int sh = c == '(' || c == ')' || c == '_';
		if (sh) snprintf(b, sizeof b, "225 %d %du 225u", k, k); else snprintf(b, sizeof b, "%d %du", k, k);
		say("EMU KEYS %s\n", b);
		quiet(60);
	}
	quiet(200);
	keys("40 40u");
	quiet(200);
}
static void row(int k) { click(300, 64 + 20 * k + 10); }
#define COPY() keys("224 6 6u 224u")
static void ctrl_row(int k) { keys("224"); row(k); keys("224u"); }   /* OS-API 61 с */
static void shift_row(int k) { keys("225"); row(k); keys("225u"); }
static int clip_is(const char *want)
{
	static char cb[300];
	int32_t n = mv_clip_get("files", cb, sizeof cb - 1);
	cb[n > 0 ? n : 0] = 0;
	if (strcmp(cb, want)) say("  the clipboard: \"%s\"\n", cb);
	return !strcmp(cb, want);
}
static int in_ms_d3(void) { return count_of("/disk/ms/d") == 3; }
#define CUT() keys("224 27 27u 224u")
#define PASTE() keys("224 25 25u 224u")
#define ALERT3() windows(402, 0)        /* mv_ui_alert with 3 buttons: 400 wide */
#define PROG() windows(380, 150)        /* «Копирование»: 378 x 124 and its frame */
static int wait_for(int (*f)(void), int want, int ms)
{
	for (int k = 0; k < ms / 10; k++) { if ((f() > 0) == want) return 1; quiet(10); }
	return 0;
}
static int alert3(void) { return ALERT3(); }
static int alert3c(void) { return windows(402, 156); }   /* with the check box: 26 higher */
static int prog(void) { return PROG(); }
static int same_file(const char *a, const char *b)   /* the same bytes */
{
	static uint8_t x[4096], y[4096];
	int32_t fa = mv_open(a, MV_O_RDONLY, 0), fb = mv_open(b, MV_O_RDONLY, 0), ok = fa >= 0 && fb >= 0, n, m;
	while (ok && (n = mv_read(fa, x, sizeof x)) > 0) { m = mv_read(fb, y, (uint32_t)n); ok = m == n && !memcmp(x, y, (size_t)n); }
	if (ok) ok = mv_read(fb, y, 1) == 0;
	if (fa >= 0) mv_close(fa);
	if (fb >= 0) mv_close(fb);
	return ok;
}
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
static const char *moves = "";          /* files moved by the run so far ("from>to|…", under /disk): the check's list follows */
static const char *multi;               /* OS-API 61 с: "cursor:row,row…" selected (the shot's last field), 0: one */
static void shot_tip(const char *name, const char *path, int icons, int col, int down, int hidden, const char *sel, int back_on, int hov)
{
	if (hov) { point(cx + 150 + 30 * (hov - 1) + 13, cy + 20, 0); quiet(900); }   /* over ← / ↑: its tooltip after 0.6 s */
	else { point(790, 300, 0); quiet(200); }
	struct mv_volume v[3];
	for (int k = 0; k < 3; k++) { v[k].size = sizeof v[k]; if (mv_volume_info((uint32_t)k + 1, &v[k]) < 0) v[k].flags = 0; }
	char hp[600], hs[600];
	hex(hp, path); hex(hs, sel);
	char hm[600];
	hex(hm, moves);
	say("FILESHOT %s %d %d %s %d %d %d %d %s %d %lu %lu %d %lu %lu %lu %lu %d %ld %ld %s %s\n", name, cx, cy, hp, icons, col, down, hidden, hs, back_on,
	    (unsigned long)v[0].free_bytes, (unsigned long)v[0].total_bytes, (v[1].flags & MV_VOL_PRESENT) != 0,
	    (unsigned long)v[1].free_bytes, (unsigned long)v[1].total_bytes, (unsigned long)v[2].free_bytes, (unsigned long)v[2].total_bytes,
	    hov, (long)__mv_wm_pointer[0], (long)__mv_wm_pointer[1], hm, multi ? multi : "-");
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
	ctrl_row(6); shift_row(9); ctrl_row(7);  /* OS-API 61 с: data.bin, Ctrl: 6 added; Shift: 6..9; Ctrl: 7 out (the cursor on it) */
	multi = "7:6,8,9";
	shot("fm", "/disk", 0, 0, 0, 0, "", 0);  /* 3 selected, the dotted cursor, «выделено 3 (…)» */
	multi = 0;
	row(0);                                 /* big alone again */
	keys("67 67u 79 79u 79 79u");           /* Б1.2: F10, Right, Right: the menu Вид, «Обновить F5» in it */
	quiet(300);
	say("EMU SHOTS 1 mv\n");
	quiet(100);
	keys("41 41u");
	quiet(200);

	/* opening (OS-API 61 ж); /disk by name: 0 big, 1 Documents, 2 Programs, 3 System, 4 Пустая, 5 AUTORUN.MVX,
	 * 6 data.bin, 7 demo.sh, 8 hello.lua, 9 readme.txt, 10 z.txt, 11 ель.txt, 12 Ёлка.txt, 13 заметки.lua, 14 картинка.png;
	 * Б1.2: the scripts' ran.txt (9), ran_sh.txt (10) shown as they come: readme.txt 11, картинка.png 16 */
	open_row(8);
	check("hello.lua: the terminal (-hold) comes", term_wait(1), 1);
	quiet(1500);
	check_s("  lua ran it", slurp("/disk/ran.txt"), "lua ok");
	check("  Б1.2: Files shows ran.txt by itself (mv_dir_watch: lua's process wrote it)", shows("ran.txt", 1), 1);
	check("    the cursor still on hello.lua (by its name, now a row above ran.txt)", !strncmp(cur_hex, "68656C6C6F2E6C756109", 20), 1);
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
	check("  Б1.2: ran_sh.txt shown too", shows("ran_sh.txt", 1), 1);
	open_row(11);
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
	open_row(16);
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
	quiet(600);                             /* the programs' own icons: a table's, then 32 x 32 */
	shot("i1", "/disk/Programs", 0, 0, 0, 0, "Terminal.mvx", 1);
	keys("224 31 31u 224u");
	quiet(300);
	shot("i2", "/disk/Programs", 1, 0, 0, 0, "Terminal.mvx", 1);
	keys("224 30 30u 224u");
	quiet(300);

	/* slice 3 (sketch o6-files-dlg.png A, B, D; OS-API 61 г): back in /disk; by name now: 0 big, 1 Documents, 2 Programs,
	 * 3 System, 4 Пустая, 5 AUTORUN.MVX, 6 data.bin, 7 demo.sh, 8 hello.lua, 9 ran.txt, 10 ran_sh.txt, 11 readme.txt, 12 z.txt */
	keys("42 42u");                         /* Backspace: /disk */
	keys("224 225 17 17u 225u 224u");       /* Ctrl+Shift+N */
	check("Ctrl+Shift+N: the dialog «Новая папка»", dlg_wait(1), 1);
	dlg_shot("d1", 1, "New folder", (int)strlen("New folder"), 0);   /* О15.5: the name in English */
	typed("225 23 23u 225u 8 8u 22 22u 23 23u"); keys("40 40u");   /* "Test", Enter */
	check("  \"Test\", Enter: made, the dialog gone", dlg_wait(0) && there("/disk/Test"), 1);
	keys("224 225 17 17u 225u 224u");
	dlg_wait(1);
	typed("225 23 23u 225u 8 8u 22 22u 23 23u"); keys("40 40u");   /* "Test" again: taken */
	quiet(300);
	check("  a taken name: an alert over the dialog, which stays", alert_wait(1) && DLG() == 0, 1);   /* the alert has the layer */
	keys("41 41u");
	check("  Esc: the alert gone, the dialog back", alert_wait(0) && dlg_wait(1), 1);
	typed("56 56u"); keys("40 40u");                  /* "Test/": a bad name */
	check("  \"Test/\": an alert", alert_wait(1), 1);
	keys("41 41u");
	alert_wait(0);
	keys("41 41u");                         /* Esc: the dialog closed, nothing made */
	check("  Esc: the dialog gone", dlg_wait(0), 1);
	click(300, 64 + 20 * 12 + 10);          /* readme.txt (Test is row 4 now: the files one lower) */
	keys("59 59u");                         /* F2 */
	check("F2: the dialog «Переименовать»", dlg_wait(1), 1);
	dlg_shot("d2", 2, "readme.txt", 6, 0);   /* "readme" selected, not ".txt" */
	typed("17 17u 18 18u 23 23u 8 8u 22 22u"); keys("40 40u");   /* "notes" over it, Enter */
	check("  \"notes\" typed over the name: notes.txt", dlg_wait(0) && there("/disk/notes.txt") && !there("/disk/readme.txt"), 1);
	/* now: 4 Test, 5 Пустая, 6 AUTORUN.MVX, 7 data.bin, 8 demo.sh, 9 hello.lua, 10 notes.txt, 11 ran.txt, 12 ran_sh.txt, 13 z.txt */
	click(300, 64 + 20 * 11 + 10);          /* ran.txt renamed to ran_sh.txt (there): asked, nothing replaced */
	keys("59 59u");
	dlg_wait(1);
	typed("21 21u 4 4u 17 17u 225 45 45u 225u 22 22u 11 11u"); keys("40 40u");
	check("F2 ran.txt -> ran_sh.txt (taken): an alert", alert_wait(1), 1);
	keys("41 41u");
	alert_wait(0);
	dlg_wait(1);
	keys("41 41u");
	dlg_wait(0);
	check_s("  ran_sh.txt kept, ran.txt too", there("/disk/ran.txt") ? slurp("/disk/ran_sh.txt") : "ran.txt gone", "sh ok\n");
	click(300, 64 + 20 * 10 + 10);
	keys("76 76u");                         /* Delete: to the trash */
	check("Delete: notes.txt in /disk/.Trash (made now)", there("/disk/.Trash/notes.txt") && !there("/disk/notes.txt"), 1);
	check_s("  .Trash/.info: where it came from", slurp("/disk/.Trash/.info"), "notes.txt = /disk/notes.txt\n");
	click(300, 64 + 20 * 12 + 10);          /* z.txt (row 12 now) */
	keys("76 76u");
	click(300, 64 + 20 * 7 + 10);           /* data.bin */
	keys("76 76u");
	check("  z.txt, data.bin too", there("/disk/.Trash/z.txt") && there("/disk/.Trash/data.bin"), 1);
	click(60, 232); quiet(500);            /* Корзина; its folder drawn (200 ms of shot(): ↑ sometimes still off from /disk) */
	moves = "readme.txt>.Trash/notes.txt|z.txt>.Trash/z.txt|data.bin>.Trash/data.bin|>.Trash";
	shot("f9", "/disk/.Trash", 0, 0, 0, 0, "", 1);
	/* the trash: 0 data.bin, 1 notes.txt, 2 z.txt */
	click(300, 64 + 20 * 2 + 10);
	menu_item(4);                           /* Восстановить */
	check("Восстановить z.txt: back in /disk", there("/disk/z.txt") && !there("/disk/.Trash/z.txt"), 1);
	check_s("  its line gone from .info", slurp("/disk/.Trash/.info"), "notes.txt = /disk/notes.txt\ndata.bin = /disk/data.bin\n");
	put_file("/disk/data.bin", "x");        /* its old place taken */
	click(300, 64 + 10);                    /* data.bin */
	menu_item(4);
	check("  data.bin: its place taken: an alert, kept in the trash", alert_wait(1) && there("/disk/.Trash/data.bin"), 1);
	keys("41 41u");
	alert_wait(0);
	mv_unlink("/disk/data.bin");
	put_file("/disk/.Trash/stray.txt", "?");   /* not in .info */
	click(60, 48);                          /* Диск, Корзина: read again: 0 data.bin, 1 notes.txt, 2 stray.txt */
	click(60, 232);
	click(300, 64 + 20 * 2 + 10);
	menu_item(4);
	check("  stray.txt (no line): an alert", alert_wait(1), 1);
	keys("41 41u");
	alert_wait(0);
	keys("76 76u");                         /* Delete in the trash: for good, asked */
	check("  Delete in the trash: asked", alert_wait(1), 1);
	keys("40 40u");                         /* Enter: Удалить */
	check("  Enter: stray.txt gone for good", alert_wait(0) && !there("/disk/.Trash/stray.txt"), 1);
	keys("41 41u");                         /* nothing: Esc on the list */
	click(60, 48);                          /* Диск */
	/* /disk: 4 Test; F2 on it: the folder renamed, then to the trash (a folder moved) */
	click(300, 64 + 20 * 4 + 10);
	keys("59 59u");
	dlg_wait(1);
	typed("225 5 5u 225u 18 18u 27 27u"); keys("40 40u");   /* "Box" */
	check("F2 on a folder: Test -> Box", dlg_wait(0) && there("/disk/Box") && !there("/disk/Test"), 1);
	put_file("/disk/Box/in.txt", "inside");
	keys("76 76u");                         /* Box selected (renamed): to the trash */
	check("  Delete: the folder in the trash with its file", there("/disk/.Trash/Box/in.txt") && !there("/disk/Box"), 1);
	keys("224 225 17 17u 225u 224u");       /* a new "New folder", deleted: the trash has a Box already -> "Box (2)" */
	dlg_wait(1);
	typed("225 5 5u 225u 18 18u 27 27u"); keys("40 40u");
	dlg_wait(0);
	keys("76 76u");
	check("  another Box: \"Box (2)\" in the trash", there("/disk/.Trash/Box (2)"), 1);
	menu_item(5);                           /* Очистить корзину */
	check("Очистить корзину: asked", alert_wait(1), 1);
	say("EMU SHOTS 1 q1\n");
	quiet(100);
	keys("40 40u");
	alert_wait(0);
	for (int k = 0; k < 300 && count_of("/disk/.Trash") != 0; k++) quiet(10);
	check("  Enter: the trash empty, .info gone", count_of("/disk/.Trash"), 0);
	menu_item(5);
	check("  again: \"Корзина пуста.\"", alert_wait(1), 1);
	keys("41 41u");
	alert_wait(0);
	put_file("/ram/x.txt", "ram");          /* /ram: no trash */
	click(60, 128);                         /* RAM */
	click(300, 64 + 10);
	keys("76 76u");
	check("/ram: Delete asks (no trash there)", alert_wait(1), 1);
	keys("41 41u");                         /* Esc: Отмена */
	check("  Отмена: kept", alert_wait(0) && there("/ram/x.txt"), 1);
	keys("76 76u");
	alert_wait(1);
	keys("40 40u");
	check("  Удалить: gone, no /ram/.Trash", alert_wait(0) && !there("/ram/x.txt") && !there("/ram/.Trash"), 1);
	check("Files still there", __mv_alive(files), 1);

	/* OS-API 61 с: several selected (sketch o6-files-multi.png) */
	mv_mkdir("/disk/ms", 0755); mv_mkdir("/disk/ms/d", 0755);
	put_file("/disk/ms/a.txt", "a\n"); put_file("/disk/ms/b.txt", "bb\n"); put_file("/disk/ms/c.txt", "ccc\n");
	go_path("/disk/ms");                    /* 0 d, 1 a.txt, 2 b.txt, 3 c.txt */
	row(1); ctrl_row(3);
	mv_clip_put("files", "", 0);
	COPY();
	check("several: Ctrl+click a.txt, c.txt, Ctrl+C: both in the clipboard, a path a line", clip_is("copy\n/disk/ms/a.txt\n/disk/ms/c.txt"), 1);
	go_path("/disk/ms/d");
	PASTE();
	for (int k = 0; k < 300 && count_of("/disk/ms/d") != 2; k++) quiet(10);
	check("  Ctrl+V in d: both copied", there("/disk/ms/d/a.txt") && there("/disk/ms/d/c.txt") && count_of("/disk/ms/d") == 2, 1);
	go_path("/disk/ms");
	row(1); shift_row(3);
	CUT();
	check("  Shift+click: a..c; Ctrl+X: the three", clip_is("move\n/disk/ms/a.txt\n/disk/ms/b.txt\n/disk/ms/c.txt"), 1);
	go_path("/disk/ms/d");
	PASTE();
	check("  Ctrl+V (one volume, 2 names taken): asked, with «Так же для остальных»", wait_for(alert3c, 1, 3000), 1);
	keys("40 40u");                         /* Заменить, not ticked */
	check("  Заменить: asked again for c.txt, the last taken (no check box)", wait_for(alert3c, 0, 3000) && wait_for(alert3, 1, 3000), 1);
	keys("40 40u");
	wait_for(alert3, 0, 3000);
	wait_for(in_ms_d3, 1, 3000);
	check("  all three moved (renamed) over the old ones", count_of("/disk/ms") == 1 && in_ms_d3() && !strcmp(slurp("/disk/ms/d/c.txt"), "ccc\n"), 1);
	quiet(1000);                            /* the files are there before Files has read the folder again and selected them */
	keys("76 76u");                         /* Delete: the three moved are selected */
	for (int k = 0; k < 300 && count_of("/disk/ms/d") != 0; k++) quiet(10);
	check("  Delete: the three in the trash at once, not asked", count_of("/disk/ms/d") == 0 && there("/disk/.Trash/b.txt") && ALERT() == 0, 1);
	click(60, 232);                         /* Корзина (go_path types no capitals) */
	title_is(files, "Файлы — Корзина", 2000);
	keys("224 4 4u 224u");                  /* Ctrl+A (Правка ▸ Выделить всё) */
	menu_item(4);                           /* Восстановить */
	for (int k = 0; k < 300 && !in_ms_d3(); k++) quiet(10);
	check("  in the trash: Ctrl+A, Восстановить: all three back", in_ms_d3() && !there("/disk/.Trash/a.txt"), 1);
	go_path("/disk/ms/d");
	row(0); ctrl_row(1);                    /* a.txt, b.txt */
	keys("76 76u");
	for (int k = 0; k < 300 && count_of("/disk/ms/d") != 1; k++) quiet(10);
	put_file("/disk/ms/d/a.txt", "new\n");  /* its place taken: a.txt is not restored */
	click(60, 232);                         /* Корзина (go_path types no capitals) */
	title_is(files, "Файлы — Корзина", 2000);
	keys("224 4 4u 224u");
	menu_item(4);
	check("  Восстановить a, b: a's place taken: said, «Продолжить?»", alert_wait(1), 1);
	keys("41 41u");                         /* Esc: Отмена */
	alert_wait(0);
	quiet(300);
	check("  Отмена: b not restored either", there("/disk/.Trash/b.txt") && !there("/disk/ms/d/b.txt"), 1);
	keys("224 4 4u 224u");
	menu_item(4);
	alert_wait(1);
	keys("40 40u");                         /* Продолжить */
	alert_wait(0);
	quiet(300);
	check("  Продолжить: b back, a kept in the trash", there("/disk/ms/d/b.txt") && there("/disk/.Trash/a.txt") && !strcmp(slurp("/disk/ms/d/a.txt"), "new\n"), 1);
	keys("76 76u");                         /* a, left selected: for good */
	check("  a.txt (still selected) Delete: asked", alert_wait(1), 1);
	keys("40 40u");
	alert_wait(0);
	quiet(300);
	check("  gone", there("/disk/.Trash/a.txt"), 0);
	go_path("/disk/ms/d");
	keys("224 4 4u 224u");
	COPY();
	go_path("/ram");
	PASTE();
	for (int k = 0; k < 300 && count_of("/ram") != 3; k++) quiet(10);
	check("  Ctrl+A, Ctrl+C, to /ram: 3 files", count_of("/ram"), 3);
	rclick(300, 64 + 20 * 1 + 10);          /* on a selected one: the menu for all */
	check("  the right button on one of the 3 pasted: the menu for several (200 high)", menu_wait(1) && menu_h() == 200, 1);
	menu_pick(4 + 24 * 2 + 8 + 24 * 2 + 8 + 12);   /* Переименовать: off */
	quiet(300);
	check("  Переименовать there: off (no dialog, the menu stays)", DLG() == 0 && menu_h() == 200, 1);
	keys("41 41u");                         /* Esc: the menu closed */
	menu_wait(0);
	rclick(300, 64 + 20 * 1 + 10);
	menu_wait(1);
	menu_pick(4 + 24 * 2 + 8 + 24 * 2 + 8 + 24 + 12);   /* В корзину (3): on /ram for good */
	check("  «В корзину (3)» on /ram: one question for all", alert_wait(1), 1);
	quiet(200);
	say("EMU SHOTS 1 fr\n");               /* its text by eye: «3 объекта (…)», not a name */
	quiet(100);
	keys("40 40u");
	alert_wait(0);
	for (int k = 0; k < 300 && count_of("/ram") != 0; k++) quiet(10);
	check("  Удалить: the three gone", count_of("/ram"), 0);
	mv_unlink("/disk/ms/d/a.txt"); mv_unlink("/disk/ms/d/b.txt"); mv_unlink("/disk/ms/d/c.txt"); mv_rmdir("/disk/ms/d"); mv_rmdir("/disk/ms");
	check("  (cleaned up)", there("/disk/ms"), 0);

	/* slice 4: copy / move (OS-API 61 з; sketch o6-files.png D, o6-files-dlg.png C) */
	mv_mkdir("/disk/cp", 0755); mv_mkdir("/disk/cp/to", 0755); mv_mkdir("/disk/cp/dir", 0755); mv_mkdir("/disk/cp/dir/sub", 0755);
	put_file("/disk/cp/a.txt", "alpha\n"); put_file("/disk/cp/to/a.txt", "old\n");
	put_file("/disk/cp/dir/one.txt", "one\n"); put_file("/disk/cp/dir/sub/two.txt", "two\n");
	{
		static uint8_t blk[4096];
		int32_t fd = mv_open("/disk/cp/big.bin", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
		for (int k = 0; fd >= 0 && k < 256; k++) { for (int j = 0; j < 4096; j++) blk[j] = (uint8_t)(k * 7 + j); mv_write(fd, blk, sizeof blk); }
		if (fd >= 0) mv_close(fd);
	}
	go_path("/disk/cp");                    /* 0 dir, 1 to, 2 a.txt, 3 big.bin */
	row(2); COPY();
	go_path("/disk/cp/to");
	PASTE();
	check("Ctrl+C a.txt, Ctrl+V where it is: Заменить / Пропустить / Отмена (400)", wait_for(alert3, 1, 3000), 1);
	check("  the only one taken: no check box", windows(402, 130), 1);
	point(790, 300, 0);
	quiet(300);
	say("EMU SHOTS 1 c1\n");
	quiet(100);
	keys("41 41u");                         /* Esc: Отмена */
	check_s("  Esc (Отмена): kept", wait_for(alert3, 0, 3000) ? slurp("/disk/cp/to/a.txt") : "?", "old\n");
	files_focused();
	PASTE();
	wait_for(alert3, 1, 3000);
	click(149 + 400 - 14 - 90 - 100 + 45, (450 - 104) / 2 + 25 + 64 + 13);   /* Пропустить (its title bar 25) */
	check_s("  Пропустить: kept", wait_for(alert3, 0, 3000) ? slurp("/disk/cp/to/a.txt") : "?", "old\n");
	files_focused();
	PASTE();
	wait_for(alert3, 1, 3000);
	keys("40 40u");                         /* Enter: Заменить */
	wait_for(alert3, 0, 3000);
	quiet(300);
	check_s("  Заменить: copied over it", slurp("/disk/cp/to/a.txt"), "alpha\n");
	check_s("  the source kept", slurp("/disk/cp/a.txt"), "alpha\n");

	go_path("/disk/cp");
	row(2); COPY(); PASTE();                /* into its own folder: beside it */
	quiet(500);
	check_s("Ctrl+V in its own folder: \"a (2).txt\"", slurp("/disk/cp/a (2).txt"), "alpha\n");
	row(0); COPY();                         /* 0 dir */
	click(60, 128);                         /* RAM */
	PASTE();
	for (int k = 0; k < 300 && !there("/ram/dir/sub/two.txt"); k++) quiet(10);
	quiet(300);
	check_s("a folder to /ram: all in it", there("/ram/dir/one.txt") ? slurp("/ram/dir/sub/two.txt") : "?", "two\n");
	check("  the source kept", there("/disk/cp/dir/sub/two.txt"), 1);
	go_path("/disk/cp/dir/sub");
	PASTE();                                /* dir under itself */
	check("  into itself: an alert", alert_wait(1), 1);
	keys("41 41u");
	alert_wait(0);
	files_focused();
	check("  nothing made there", there("/disk/cp/dir/sub/dir"), 0);

	go_path("/disk/cp");                    /* 0 dir, 1 to, 2 a (2).txt, 3 a.txt, 4 big.bin */
	row(4); COPY();
	click(60, 128);
	PASTE();
	check("1 MB to /ram: the window «Копирование» after 0.4 s", wait_for(prog, 1, 5000), 1);
	point(790, 300, 0);
	quiet(150);
	say("PROGSHOT p1 %d %d\n", cx + 160 + 1, cy + 163 + 25);
	say("EMU SHOTS 1 p1\n");
	quiet(50);
	keys("41 41u");                         /* Esc: Отмена */
	check("  Esc: stopped, the half-copied file deleted", wait_for(prog, 0, 3000) && !there("/ram/big.bin"), 1);
	files_focused();
	uint64_t c0 = mv_time_us();
	PASTE();
	wait_for(prog, 1, 5000);
	check("  again: done, the window gone", wait_for(prog, 0, 60000), 1);
	say("cost: 1 MB /disk -> /ram copied by Files (Ctrl+V to the window gone): %lu ms\n", (unsigned long)((mv_time_us() - c0) / 1000));
	quiet(300);
	check("  the same bytes", same_file("/disk/cp/big.bin", "/ram/big.bin"), 1);
	{
		struct mv_stat a = { .size = sizeof a }, b = { .size = sizeof b };
		check("  its time kept", mv_stat("/disk/cp/big.bin", &a) == 0 && mv_stat("/ram/big.bin", &b) == 0 && a.mtime == b.mtime, 1);
	}

	go_path("/disk/cp");
	row(2); CUT();                          /* a (2).txt */
	go_path("/disk/cp/to");
	PASTE();
	quiet(500);
	check("Ctrl+X, Ctrl+V on one volume: moved", there("/disk/cp/to/a (2).txt") && !there("/disk/cp/a (2).txt"), 1);
	PASTE();
	quiet(500);
	check("  moved once: Ctrl+V again does nothing", ALERT() == 0 ? count_of("/disk/cp/to") : -1, 2);
	go_path("/disk/cp");
	row(2); CUT();                          /* a.txt: its name in to */
	go_path("/disk/cp/to");
	PASTE();
	check("  a name taken: asked as a copy (Заменить / Пропустить / Отмена, OS-API 61 с)", wait_for(alert3, 1, 3000), 1);
	keys("40 40u");
	wait_for(alert3, 0, 3000);
	quiet(300);
	check("  Заменить: moved over it", there("/disk/cp/a.txt") == 0 ? count_of("/disk/cp/to") : -1, 2);
	files_focused();
	click(60, 128);                         /* RAM: 0 dir, 1 big.bin */
	row(0); CUT();
	go_path("/disk/cp/to");
	PASTE();
	for (int k = 0; k < 300 && there("/ram/dir"); k++) quiet(10);
	quiet(300);
	/* "Так же для остальных совпадений" (sketch o6-files-over.png C, OS-API 61 н) */
	mv_mkdir("/disk/cp/m", 0755); mv_mkdir("/ram/m", 0755);
	put_file("/disk/cp/m/x1.txt", "new\n"); put_file("/disk/cp/m/x2.txt", "new\n"); put_file("/disk/cp/m/x3.txt", "new\n");
	put_file("/ram/m/x1.txt", "old\n"); put_file("/ram/m/x2.txt", "old\n"); put_file("/ram/m/x3.txt", "old\n");
	go_path("/disk/cp");                    /* 0 dir, 1 m, 2 to, 3 big.bin */
	row(1); COPY();
	click(60, 128);
	PASTE();
	check("3 names taken: the question with «Так же для остальных совпадений»", wait_for(alert3c, 1, 3000), 1);
	point(790, 300, 0);
	quiet(300);
	say("ALERTSHOT c2 %d %d\n", cx + 149 + 1, cy + (450 - 130) / 2 + 25);
	say("EMU SHOTS 1 c2\n");
	quiet(100);
	click(149 + 56 + 8, (450 - 130) / 2 + 25 + 65 + 8);   /* the check box */
	click(149 + 400 - 14 - 90 - 100 + 45, (450 - 130) / 2 + 25 + 130 - 40 + 13);   /* Пропустить */
	check("  ticked + Пропустить: no more questions", wait_for(alert3c, 0, 3000) && !wait_for(alert3, 1, 1500), 1);
	check_s("  all three kept", slurp("/ram/m/x1.txt"), "old\n");
	check_s("", slurp("/ram/m/x3.txt"), "old\n");
	files_focused();
	PASTE();
	wait_for(alert3c, 1, 3000);
	keys("40 40u");                         /* Enter: Заменить, not ticked */
	{                                       /* Б2.3: the next question may come between two looks (10 ms): x1 replaced,
	                                         * then asked again with the box, x2 not yet */
		int done1 = 0;
		for (int k = 0; k < 300 && !done1; k++) { done1 = !strcmp(slurp("/ram/m/x1.txt"), "new\n"); if (!done1) quiet(10); }
		check("  not ticked: x1 replaced, asked again, with the check box (one more after it)",
		      done1 && wait_for(alert3c, 1, 3000) && !strcmp(slurp("/ram/m/x2.txt"), "old\n"), 1);
	}
	keys("40 40u");
	{                                       /* Б2.3: as above, x2 replaced first */
		int done2 = 0;
		for (int k = 0; k < 300 && !done2; k++) { done2 = !strcmp(slurp("/ram/m/x2.txt"), "new\n"); if (!done2) quiet(10); }
		check("  the last one: no check box", done2 && wait_for(alert3c, 0, 3000) && wait_for(alert3, 1, 3000) && windows(402, 130), 1);
	}
	keys("41 41u");                         /* Esc: Отмена */
	wait_for(alert3, 0, 3000);
	quiet(300);
	check_s("  x1, x2 replaced, x3 not (Отмена)", slurp("/ram/m/x2.txt"), "new\n");
	check_s("", slurp("/ram/m/x3.txt"), "old\n");
	files_focused();
	PASTE();
	wait_for(alert3, 1, 3000);              /* x1 taken (new): 2 more after it */
	click(149 + 56 + 8, (450 - 130) / 2 + 25 + 65 + 8);
	keys("40 40u");                         /* ticked + Заменить */
	check("  ticked + Заменить: no more questions", wait_for(alert3, 0, 3000) && !wait_for(alert3, 1, 1500), 1);
	quiet(300);
	check_s("  all replaced", slurp("/ram/m/x3.txt"), "new\n");
	files_focused();

	/* slice 5: no room on the target; a card taken out while copied to */
	{
		struct mv_volume v = { .size = sizeof v };
		static uint8_t z[8192];
		uint64_t want = mv_volume_info(3, &v) == 0 && v.free_bytes > 600 * 1024 ? v.free_bytes - 512 * 1024 : 0, put = 0;
		int32_t fd = mv_open("/ram/fill.bin", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
		while (fd >= 0 && put < want && mv_write(fd, z, sizeof z) == sizeof z) put += sizeof z;
		if (fd >= 0) mv_close(fd);
	}
	go_path("/disk/cp");                    /* 0 dir, 1 m, 2 to, 3 big.bin */
	row(3); COPY();
	go_path("/ram/m");
	PASTE();
	check("1 MB to /ram with 0.5 MB free: an alert (нет места)", wait_for(alert1, 1, 8000) && !PROG(), 1);
	point(790, 300, 0); quiet(300); say("EMU SHOTS 1 e1\n"); quiet(100);
	keys("41 41u");
	alert_wait(0);
	check("  the half-copied file deleted", there("/ram/m/big.bin"), 0);
	mv_unlink("/ram/fill.bin");
	files_focused();
	say("EMU MEDIA sd2 insert\n");
	quiet(1200);
	click(60, 88);                          /* SD2 */
	PASTE();
	check("1 MB to SD2: «Копирование»", wait_for(prog, 1, 5000), 1);
	say("EMU MEDIA sd2 eject\n");          /* the card out while copied to */
	check("  the card out: the window gone, an alert", wait_for(prog, 0, 6000) && wait_for(alert1, 1, 6000), 1);
	point(790, 300, 0); quiet(300); say("EMU SHOTS 1 e2\n"); quiet(100);
	keys("41 41u");
	alert_wait(0);
	quiet(500);
	check("  Files still there, back on /disk", __mv_alive(files) && files_at(), 1);
	files_focused();
	/* О23.3: the Trash shows every volume's; one name on both */
	say("EMU MEDIA sd2 insert\n");
	quiet(1500);
	mv_mkdir("/sd2/td", 0755); mv_mkdir("/disk/td", 0755); mv_mkdir("/ram/tp", 0755);
	put_file("/sd2/td/tr.txt", "card\n"); put_file("/disk/td/tr.txt", "disk\n"); put_file("/disk/td/zz.txt", "zz\n");
	go_path("/sd2/td"); row(0); keys("76 76u");
	for (int k = 0; k < 300 && count_of("/sd2/td") != 0; k++) quiet(10);
	go_path("/disk/td"); keys("224 4 4u 224u 76 76u");
	for (int k = 0; k < 300 && count_of("/disk/td") != 0; k++) quiet(10);
	check("the Trash of two volumes: each file in its own", there("/sd2/.Trash/tr.txt") && there("/disk/.Trash/tr.txt") && there("/disk/.Trash/zz.txt"), 1);
	click(60, 232);                         /* Корзина: 0 tr.txt (disk), 1 tr.txt (SD2), 2 zz.txt */
	title_is(files, "Файлы — Корзина", 2000);
	keys("224 4 4u 224u"); COPY();
	check("  shown together", clip_is("copy\n/disk/.Trash/tr.txt\n/sd2/.Trash/tr.txt\n/disk/.Trash/zz.txt"), 1);
	point(790, 300, 0); quiet(300); say("EMU SHOTS 1 tv\n"); quiet(100);
	row(1); ctrl_row(2); COPY();
	go_path("/ram/tp"); PASTE();
	for (int k = 0; k < 500 && count_of("/ram/tp") != 2; k++) quiet(10);
	check("  SD2's tr.txt and /disk's zz.txt copied out: both, the right ones", there("/ram/tp/zz.txt") && !strcmp(slurp("/ram/tp/tr.txt"), "card\n"), 1);
	click(60, 232);
	title_is(files, "Файлы — Корзина", 2000);
	row(1);
	menu_item(4);                           /* Восстановить */
	for (int k = 0; k < 300 && !there("/sd2/td/tr.txt"); k++) quiet(10);
	check("  the second tr.txt restored: to SD2, /disk's kept", there("/sd2/td/tr.txt") && !there("/sd2/.Trash/tr.txt") && there("/disk/.Trash/tr.txt") && !there("/disk/td/tr.txt"), 1);
	put_file("/sd2/.Trash/new.txt", "n\n");   /* by another program, while shown */
	quiet(1500);
	keys("224 4 4u 224u"); COPY();
	check("  a file come into SD2's trash: shown at once", clip_is("copy\n/sd2/.Trash/new.txt\n/disk/.Trash/tr.txt\n/disk/.Trash/zz.txt"), 1);
	row(0); keys("76 76u");
	alert_wait(1);
	keys("40 40u");
	alert_wait(0);
	for (int k = 0; k < 300 && there("/sd2/.Trash/new.txt"); k++) quiet(10);
	check("  Delete, Enter: SD2's gone for good", !there("/sd2/.Trash/new.txt") && there("/disk/.Trash/tr.txt"), 1);
	go_path("/sd2/td"); row(0); keys("76 76u");
	for (int k = 0; k < 300 && count_of("/sd2/td") != 0; k++) quiet(10);
	click(60, 232);
	title_is(files, "Файлы — Корзина", 2000);
	say("EMU MEDIA sd2 eject\n");
	quiet(1500);
	keys("224 4 4u 224u"); COPY();
	check("  the card out: the Trash still there, /disk's only", clip_is("copy\n/disk/.Trash/tr.txt\n/disk/.Trash/zz.txt") && !strcmp(opens_title(files), "Файлы — Корзина"), 1);
	say("EMU MEDIA sd2 insert\n");
	quiet(1500);
	keys("224 4 4u 224u"); COPY();
	check("  back in: both", clip_is("copy\n/disk/.Trash/tr.txt\n/sd2/.Trash/tr.txt\n/disk/.Trash/zz.txt"), 1);
	menu_item(5);                           /* Очистить корзину */
	alert_wait(1);
	keys("40 40u");
	alert_wait(0);
	for (int k = 0; k < 300 && (count_of("/disk/.Trash") != 0 || count_of("/sd2/.Trash") != 0); k++) quiet(10);
	check("  Очистить корзину: both empty", count_of("/disk/.Trash") + count_of("/sd2/.Trash"), 0);
	mv_rmdir("/disk/td"); mv_clip_put("files", "", 0);
	say("EMU MEDIA sd2 eject\n");
	quiet(1500);
	go_path("/disk");
	files_focused();
	check_s("a folder from /ram to /disk (cut): copied, the source gone", !there("/ram/dir") ? slurp("/disk/cp/to/dir/sub/two.txt") : "/ram/dir still there", "two\n");
	check("Files still there", __mv_alive(files), 1);

	/* OS-API 61 п: the context menus (sketch o6-files-ctx.png) */
	mv_mkdir("/ram/ctx", 0755); mv_mkdir("/ram/ctx/d", 0755); put_file("/ram/ctx/f.txt", "ctx\n");
	go_path("/ram/ctx");                    /* 0 d, 1 f.txt */
	mv_clip_put("files", "", 0);
	rclick(300, 64 + 20 * 1 + 10);
	check("the right button on a file: its menu (10 rows: 200 high)", menu_wait(1) ? menu_h() : 0, 200);
	point(790, 300, 0); quiet(200);
	say("EMU SHOTS 1 x1\n");
	quiet(100);
	menu_pick(4 + 24 * 2 + 8 + 24 + 12);    /* Открыть, с помощью, -, Вырезать, Копировать */
	char cb[64];
	int32_t cn = mv_clip_get("files", cb, sizeof cb - 1);
	cb[cn > 0 && cn < 64 ? cn : 0] = 0;
	check_s("  «Копировать»: that file", menu_wait(0) ? cb : "(menu open)", "copy\n/ram/ctx/f.txt");
	rclick(300, 64 + 10);
	check("the right button on a folder: its menu (9 rows, 2 more items: 192)", menu_wait(1) ? menu_h() : 0, 192);
	point(790, 300, 0); quiet(200);
	say("EMU SHOTS 1 x2\n");
	quiet(100);
	menu_pick(4 + 24 * 2 + 8 + 24 * 2 + 12);   /* Открыть, в новом окне, -, Вырезать, Копировать, Вставить в папку */
	check("  «Вставить в папку»: the file in it", wait_for(in_d, 1, 3000), 1);
	check_s("  Files still on the folder", opens_title(files), "Файлы — /ram/ctx");
	rclick(300, 64 + 20 * 6 + 10);
	check("the right button on the empty place: its menu (144)", menu_wait(1) ? menu_h() : 0, 144);
	point(790, 300, 0); quiet(200);
	say("EMU SHOTS 1 x3\n");
	quiet(100);
	menu_pick(4 + 12);                      /* Новая папка */
	check("  «Новая папка»: the dialog", dlg_wait(1), 1);
	keys("41 41u");
	dlg_wait(0);
	quiet(200);
	row(1);
	keys("225 67 67u 225u");                /* Shift+F10 */
	check("Shift+F10: the selected one's menu", menu_wait(1), 1);
	keys("41 41u");
	check("  Esc: closed", menu_wait(0), 1);
	rclick(300, 64 + 10);
	menu_wait(1);
	menu_pick(4 + 24 + 12);                 /* Открыть в новом окне */
	check("«Открыть в новом окне»: a second Files", wait_for(files2, 1, 5000), 1);
	quiet(500);
	keys("224 26 26u 224u");                /* Ctrl+W: that one */
	check("  Ctrl+W: one again", wait_for(files2, 0, 5000), 1);
	files_focused();

	/* OS-API 61 р: who opens what (sketch o6-files-openwith.png) */
	char ob[300];
	check_s("mvx2_opens: Terminal's", mvx2_opens("/disk/Programs/Terminal.mvx", ob, sizeof ob) > 0 ? ob : "?", "txt md cfg log ini c h:show lua bas sh:run");
	check("  Files' none: 0", mvx2_opens("/disk/Programs/Files.mvx", ob, sizeof ob), 0);
	check("  not a program: MV_ENOEXEC", mvx2_opens("/ram/ctx/d/f.txt", ob, sizeof ob), MV_ENOEXEC);
	const char *o = "txt md cfg log ini c h:show lua bas sh:run";
	check("mvx2_verb: txt show, LUA run, H show, bin / tx / t / empty none",
	      !strcmp(mvx2_verb(o, "txt"), "show") && !strcmp(mvx2_verb(o, "LUA"), "run") && !strcmp(mvx2_verb(o, "H"), "show")
	      && !mvx2_verb(o, "bin") && !mvx2_verb(o, "tx") && !mvx2_verb(o, "t") && !mvx2_verb(o, ""), 1);
	rclick(300, 64 + 20 * 1 + 10);          /* f.txt: only Terminal says txt */
	menu_wait(1);
	menu_pick(4 + 24 + 12);                 /* Открыть с помощью */
	quiet(300);
	check("  «Открыть с помощью ▸»: Terminal, a line, «Выбрать…» (96 high)", menu_h(), 96);
	menu_pick(4 + 24 + 8 + 12);             /* Терминал — показать */
	check("  Terminal — показать: it shows f.txt", term_wait(1), 1);
	quiet(1000);
	keys("40 40u");
	term_wait(0);
	files_focused();
	mv_rename("/disk/System/Notes.mvx", "/disk/Programs/Notes.mvx");   /* a "Блокнот": txt md:open (Files' code) */
	rclick(300, 64 + 20 * 1 + 10);
	menu_wait(1);
	menu_pick(4 + 24 + 12);
	quiet(300);
	check("a Блокнот added (no restart): two programs (120 high)", menu_h(), 120);
	point(790, 300, 0); quiet(200);
	say("EMU SHOTS 1 x4\n");
	quiet(100);
	keys("41 41u");
	menu_wait(0);
	quiet(200);
	row(1);
	keys("40 40u");                         /* Enter: the default, Блокнот (first by name): mv_app_open(path) */
	check("  Enter: Блокнот opens it (its window on f.txt's folder)", wait_for(two_ctx, 1, 5000), 1);
	quiet(500);
	keys("224 26 26u 224u");                /* Ctrl+W: that one */
	check("  (closed)", wait_for(two_ctx, 0, 5000), 1);
	files_focused();
	open_cfg_put("md = /disk/Programs/Notes.mvx\n");   /* another type's line: kept */
	rclick(300, 64 + 20 * 1 + 10);
	menu_wait(1);
	menu_pick(4 + 24 + 12);
	quiet(300);
	menu_pick(4 + 24 + 8 + 48 + 8 + 12);    /* Выбрать по умолчанию… */
	check("«Выбрать по умолчанию…»: «Чем открыть»", wait_for(chooser, 1, 3000), 1);
	quiet(300);
	point(790, 300, 0); quiet(200);
	say("EMU SHOTS 1 x5\n");
	quiet(100);
	keys("81 81u 43 43u 44 44u 40 40u");     /* Down: Терминал, Tab, Space: the check box, Enter: Открыть */
	check("  Терминал, «Всегда»: it shows f.txt", term_wait(1) && !chooser(), 1);
	check_s("  open.cfg written, md's line kept", slurp("/disk/System/Settings/open.cfg"), "md = /disk/Programs/Notes.mvx\ntxt = /disk/Programs/Terminal.mvx\n");
	quiet(1000);
	keys("40 40u");
	term_wait(0);
	files_focused();
	row(1);
	keys("40 40u");
	check("  Enter now: Терминал (open.cfg's)", term_wait(1) && !two_ctx(), 1);
	quiet(1000);
	keys("40 40u");
	term_wait(0);
	files_focused();
	open_cfg_put("md = /disk/Programs/Notes.mvx\ntxt = /disk/Programs/Gone.mvx\n");
	rclick(300, 64 + 20 * 1 + 10);
	menu_wait(1);
	menu_pick(4 + 24 + 12);
	quiet(300);
	menu_pick(4 + 24 + 8 + 48 + 8 + 12);
	wait_for(chooser, 1, 3000);
	quiet(300);
	keys("40 40u");                         /* open.cfg's program gone: Блокнот again, first; Enter on the list: Открыть, not kept */
	check("  a gone program in open.cfg: the first again (Блокнот), not kept", wait_for(two_ctx, 1, 5000) && !chooser(), 1);
	check_s("  open.cfg as it was", slurp("/disk/System/Settings/open.cfg"), "md = /disk/Programs/Notes.mvx\ntxt = /disk/Programs/Gone.mvx\n");
	quiet(500);
	keys("224 26 26u 224u");
	wait_for(two_ctx, 0, 5000);
	files_focused();
	mv_unlink("/disk/System/Settings/open.cfg");
	mv_rename("/disk/Programs/Notes.mvx", "/disk/System/Notes.mvx");
	say("EMU MEDIA sd2 insert\n");          /* О23.4: the same program on the card: offered as one of /disk/Programs */
	quiet(1500);
	mv_mkdir("/sd2/malvina", 0755); mv_mkdir("/sd2/malvina/Programs", 0755);
	{
		static uint8_t buf[4096];
		int32_t in = mv_open("/disk/System/Notes.mvx", MV_O_RDONLY, 0), out = mv_open("/sd2/malvina/Programs/Notes.mvx", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644), n;
		while (in >= 0 && out >= 0 && (n = mv_read(in, buf, sizeof buf)) > 0) mv_write(out, buf, (uint32_t)n);
		mv_close(in); mv_close(out);
	}
	files_focused();
	row(1);
	keys("40 40u");
	check("a Блокнот on the card: Enter opens f.txt with it", wait_for(two_ctx, 1, 8000), 1);
	quiet(500);
	keys("224 26 26u 224u");
	wait_for(two_ctx, 0, 5000);
	/* О34 (sketch o34-places.png): the place «Программы»: /disk/Programs and the card's at once, a file of both once (the
	 * card's), its actions on the card's file; the title and the field name the place; a typed path: that folder alone */
	{
		static uint8_t buf[4096];
		int32_t in = mv_open("/disk/System/Notes.mvx", MV_O_RDONLY, 0), out = mv_open("/sd2/malvina/Programs/Terminal.mvx", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644), n;
		while (in >= 0 && out >= 0 && (n = mv_read(in, buf, sizeof buf)) > 0) mv_write(out, buf, (uint32_t)n);
		mv_close(in); mv_close(out);
		mv_mkdir("/sd2/malvina/Programs/Games", 0755);
	}
	files_focused();
	click(60, 208);                         /* МЕСТА: Программы */
	check("О34: «Программы»: the place's name in the title", title_is(files, "Файлы — Программы", 3000), 1);
	quiet(300);
	keys("224 4 4u 224u"); COPY();
	check("  both folders: the card's Games, Notes, its Terminal over the image's", clip_is("copy\n/sd2/malvina/Programs/Games\n/disk/Programs/Files.mvx\n/sd2/malvina/Programs/Notes.mvx\n/sd2/malvina/Programs/Terminal.mvx"), 1);
	row(3); keys("76 76u");                 /* Delete: the card's Terminal to the Trash */
	for (int k = 0; k < 300 && !there("/sd2/.Trash/Terminal.mvx"); k++) quiet(10);
	quiet(500);
	check("  Delete: the card's one to SD2's trash, the image's kept", there("/sd2/.Trash/Terminal.mvx") && !there("/sd2/malvina/Programs/Terminal.mvx") && there("/disk/Programs/Terminal.mvx"), 1);
	keys("224 4 4u 224u"); COPY();
	check("  the image's Terminal shown again, still the place", clip_is("copy\n/sd2/malvina/Programs/Games\n/disk/Programs/Files.mvx\n/sd2/malvina/Programs/Notes.mvx\n/disk/Programs/Terminal.mvx") && title_is(files, "Файлы — Программы", 500), 1);
	keys("224 225 17 17u 225u 224u");      /* the user's: a new folder, a paste in the place go to the card */
	quiet(500); keys("40 40u");
	for (int k = 0; k < 300 && !there("/sd2/malvina/Programs/New folder"); k++) quiet(10);
	check("  Ctrl+Shift+N: the folder on the card", there("/sd2/malvina/Programs/New folder") && !there("/disk/Programs/New folder"), 1);
	mv_rmdir("/sd2/malvina/Programs/New folder");
	mv_clip_put("files", "copy\n/disk/z.txt", 16);
	quiet(500);
	keys("224 25 25u 224u");                /* Ctrl+V */
	for (int k = 0; k < 300 && !there("/sd2/malvina/Programs/z.txt"); k++) quiet(10);
	check("  Ctrl+V: onto the card", there("/sd2/malvina/Programs/z.txt") && !listed("/disk/Programs", "z.txt") && there("/disk/z.txt"), 1);
	mv_unlink("/sd2/malvina/Programs/z.txt");
	quiet(800);
	row(2); keys("59 59u");                 /* F2 on the card's Notes (Games, Files, Notes, Terminal) */
	quiet(500);
	typed("17 17u 5 5u");
	keys("40 40u");
	for (int k = 0; k < 300 && !there("/sd2/malvina/Programs/nb.mvx"); k++) quiet(10);
	check("  F2 on the card's row: renamed there", there("/sd2/malvina/Programs/nb.mvx") && !there("/sd2/malvina/Programs/Notes.mvx") && !listed("/disk/Programs", "nb.mvx"), 1);
	mv_rename("/sd2/malvina/Programs/nb.mvx", "/sd2/malvina/Programs/Notes.mvx");
	quiet(800);
	row(0); keys("40 40u");                 /* Games: the card's only */
	check("  a folder of it: «Программы › Games»", title_is(files, "Файлы — Программы › Games", 3000), 1);
	keys("42 42u");
	check("  Backspace: the place again", title_is(files, "Файлы — Программы", 3000), 1);
	keys("42 42u");
	check("  Backspace at its top: /sd2/malvina", title_is(files, "Файлы — /sd2/malvina", 3000), 1);
	keys("226 80 80u 226u");                /* Назад (Alt+Left): «Программы» */
	check("  Назад: the place, not /disk/Programs", title_is(files, "Файлы — Программы", 3000), 1);
	go_path("/disk/programs");
	quiet(300);
	keys("224 4 4u 224u"); COPY();
	check("  typed /disk/programs: that folder alone", title_is(files, "Файлы — /disk/programs", 3000) && clip_is("copy\n/disk/programs/Files.mvx\n/disk/programs/Terminal.mvx"), 1);
	static const char *const places[3][2] = { { "Программы › Games", "Файлы — Программы › Games" }, { "Программы/Games", "Файлы — Программы › Games" }, { "Корзина", "Файлы — Корзина" } };
	for (int k = 0; k < 3; k++) {           /* a place's name typed (pasted: the keys type ASCII only) */
		mv_clip_put("text/plain;charset=utf-8", places[k][0], (uint32_t)strlen(places[k][0]));
		click(400, 20);
		keys("74 74u 225 77 77u 225u 224 25 25u 224u 40 40u");
		check_s("  the place's name in the field", title_is(files, places[k][1], 3000) ? places[k][1] : opens_title(files), places[k][1]);
	}
	mv_unlink("/sd2/.Trash/Terminal.mvx");
	say("EMU MEDIA sd2 eject\n");
	quiet(1500);
	files_focused();
	go_path("/disk");
	title_is(files, "Файлы — /disk", 2000);

	/* OS-API 61 о: a command to Files' window (mv_app_open, MV_EV_OPEN) */
	check_s("Files' window takes the requests (mv_win_opens)", opens_title(files), "Файлы — /disk");
	int32_t started = __mv_wm_sys_started;
	point(420, 580, 1); point(420, 580, 0);  /* step г: the Dock's trash: the open Files go to /disk/.Trash */
	check("the Dock's trash: sent to the open Files", title_is(files, "Файлы — Корзина", 3000) && __mv_wm_app_sent == files, 1);
	check("  no second Files started", __mv_wm_sys_started - started, 0);
	quiet(300);
	point(790, 300, 0);
	quiet(200);
	say("EMU SHOTS 1 f10\n");
	quiet(100);
	point(756, 60, 1); point(756, 60, 0); point(756, 60, 1); point(756, 60, 0);   /* the desktop's «Диск»: a double click */
	check("«Диск» on the desktop, a double click: Files on /disk", title_is(files, "Файлы — /disk", 3000) && __mv_wm_sys_started == started, 1);
	go_path("/ram");
	check("  (Files on /ram)", title_is(files, "Файлы — /ram", 2000), 1);
	point(756, 60, 1); point(756, 60, 0); quiet(600); point(756, 60, 1); point(756, 60, 0);   /* two clicks far apart */
	quiet(500);
	check_s("  two clicks 600 ms apart: nothing", opens_title(files), "Файлы — /ram");
	click(300, 200);                        /* Files focused again */
	check("mv_app_open from a program: its process", mv_app_open("/disk/Programs/Files.mvx", "/disk/cp"), files);
	check("  Files on it", title_is(files, "Файлы — /disk/cp", 3000), 1);
	int all = 1;                            /* more than the texts kept for the queues (8): each freed when taken */
	for (int k = 0; k < 12; k++) { all &= mv_app_open("/disk/Programs/Files.mvx", k & 1 ? "/ram" : "/disk/cp") == files; quiet(150); }
	check("  12 requests one after another: each sent", all && title_is(files, "Файлы — /ram", 3000), 1);
	mv_app_open("/disk/Programs/Files.mvx", "/disk/cp");
	title_is(files, "Файлы — /disk/cp", 3000);
	check("mv_app_open: a relative path: MV_EINVAL", mv_app_open("Files.mvx", 0), MV_EINVAL);
	check("mv_app_open with no arg: only raised", mv_app_open("/disk/Programs/Files.mvx", 0) == files && (quiet(500), !strcmp(opens_title(files), "Файлы — /disk/cp")), 1);
	mv_app_open("/disk/Programs/Files.mvx", "/disk/nowhere");
	check("  a path that is not there: an alert", alert_wait(1), 1);
	keys("41 41u");
	alert_wait(0);
	quiet(300);
	check_s("  Files stayed where they were", opens_title(files), "Файлы — /disk/cp");
	keys("224 225 17 17u 225u 224u");       /* Ctrl+Shift+N: the name's dialog open */
	dlg_wait(1);
	mv_app_open("/disk/Programs/Files.mvx", "/ram");
	quiet(800);
	check_s("  busy (the name's dialog): only raised, not gone to", opens_title(files), "Файлы — /disk/cp");
	check("  the dialog still above, with the keyboard", DLG(), 1);
	keys("41 41u");
	check("  (the dialog closed)", dlg_wait(0), 1);
	quiet(300);
	{                                       /* О11.5: Files.mvx cp in /disk (the shell's way): its path made absolute */
		const char *av2[] = { "Files.mvx", "cp", 0 };
		struct mv_exec x2 = { sizeof x2, "/disk/Programs/Files.mvx", av2, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
		mv_tid_t f2 = mv_exec(&x2);
		check("a second Files with a relative path (cp in /disk): on /disk/cp", f2 > 0 && title_is(f2, "Файлы — /disk/cp", 5000), 1);
		mv_task_kill(f2);
		quiet(500);
		click(300, 200);                    /* the first one focused again */
	}

	keys("224 26 26u 224u");                /* Ctrl+W */
	for (int k = 0; k < 300 && __mv_alive(files); k++) quiet(10);
	check("Ctrl+W: Files ended, its window gone", !__mv_alive(files) && !files_at(), 1);
	mv_tid_t was = __mv_wm_sys_last;
	point(756, 60, 1); point(756, 60, 0); point(756, 60, 1); point(756, 60, 0);   /* none open: started */
	for (int k = 0; k < 500 && __mv_wm_sys_last == was; k++) quiet(10);
	check_s("«Диск» with no Files open: Files started on /disk", __mv_wm_sys_last != was && __mv_wm_sys_arg ? __mv_wm_sys_arg : "?", "/disk");
	check("  its window", title_is(__mv_wm_sys_last, "Файлы — /disk", 5000), 1);
	keys("224 26 26u 224u");
	for (int k = 0; k < 300 && __mv_alive(__mv_wm_sys_last); k++) quiet(10);
	check("  Ctrl+W: it ended", !__mv_alive(__mv_wm_sys_last), 1);
end:
	say("O6FILES END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
