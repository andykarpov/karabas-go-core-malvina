/* О37 o37burrow: «Норка» (Burrow.mvx, sketch o37-burrow.png) in Russian on the fonts' disk with the net task, against
 * tests/o37burrow/bursrv.py on the PC (Gopher, Gemini over TLS), driven through its control port.
 * mode "esp" (the ESP8266, simnet): the start page (b1); a Gopher menu (b2), a text (b3), Backspace back; a search:
 * its question (b4), the TAB in the request; a picture (b5); a file (b6); Gemini: the page (b7), the certificate
 * remembered; a question of the server (10), a redirect (31), a missing page (51: b8); the server's certificate
 * changed: the page asks (b9), nothing sent; «Доверять»: the page, the new one kept; Ctrl+D: a bookmark; Ctrl+Q.
 * mode "zifi" (the ZiFi32 alone): Gopher by mv_net_fetch, a text (z1); a search refused (z2); Gemini refused (z3).
 * mode "web" (О59, the ESP8266): a page of plain HTTP: links inside a paragraph by the keys and the mouse, a redirect, CP1251 by <meta> in
 * chunks, KOI8-R by its bytes, a missing page, a picture, a file. mode "zweb": the same page by the ZiFi32's stream.
 * Frames against ref/ (o37check.py). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "net.h"
#include "locale.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_net_start(void);
mv_err_t __mv_net_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern uint32_t __mv_wm_shape;
extern hw_win_t __mv_wm_hw[8];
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
static int cx, cy;
static void click(int x, int y) { point(cx + x, cy + y, 1); point(cx + x, cy + y, 0); quiet(250); }
static void key(int k, int mod)                 /* a HID key, with a modifier (224 Ctrl, 225 Shift, 226 Alt) or 0 */
{
	if (mod) say("EMU KEYS %d %d %du %du\n", mod, k, k, mod);
	else say("EMU KEYS %d %du\n", k, k);
	quiet(80);
}
static void type(const char *t)
{
	for (; *t; t++) {
		char c = *t;
		if (c >= 'a' && c <= 'z') key(c - 'a' + 4, 0);
		else if (c == '\n') key(40, 0);
		else if (c >= '1' && c <= '9') key(c - '1' + 30, 0);
		else if (c == '0') key(39, 0);
		else if (c == '.') key(55, 0);
		else if (c == '/') key(56, 0);
		else if (c == ':') key(51, 0xE1);
	}
}
static void tabs(int n) { for (int k = 0; k < n; k++) key(0x2B, 0); }
#define APP_W 742                       /* the window: 740 x 510 content */
#define APP_H 536
#define DLG_W 422                       /* the question: 420 x 150 */
#define DLG_H 176
#define GATE_W 462                      /* the gateway's window: 460 x 210 */
#define GATE_H 236
static int win_at(int w, int h)
{
	for (int k = 0; k < 7; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == w && __mv_wm_hw[k].h == h) { cx = __mv_wm_hw[k].x + 1; cy = __mv_wm_hw[k].y + 25; return 1; }
	return 0;
}
static int dlg_up(void)                         /* the question's window is there (cx, cy kept) */
{
	for (int k = 0; k < 7; k++) if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == DLG_W && __mv_wm_hw[k].h == DLG_H) return 1;
	return 0;
}
static mv_tid_t app;
void settled(void);
void settled(void)               /* the program idle: its time not growing for 600 ms */
{
	uint64_t us = ~0ull;
	int still = 0;
	for (int k = 0; k < 600 && still < 6; k++) {
		quiet(100);
		struct mv_task_info ti = { .size = sizeof ti };
		if (mv_task_info(app, &ti)) return;
		still = ti.cpu_us - us < 3000 ? still + 1 : 0;
		us = ti.cpu_us;
	}
}
#define SAVE "/disk/Save"
static void settled_q(const char *name)         /* the question over a running download */
{
	quiet(600);
	for (int k = 0; k < 7; k++) {
		hw_win_t *h = &__mv_wm_hw[k];
		if (!(h->ctrl & 1) || (h->w == APP_W && h->h == APP_H) || h->h <= 100 || h->h >= 500 || h->w <= 200 || h->w >= 700) continue;
		say("O37SHOT %s %d %d %d %d\n", name, h->x, h->y, h->w, h->h);
		say("EMU SHOTS 1 %s\n", name);
	}
	quiet(400);
}
static int over_up(void)                        /* another window over the program's: the file dialog, a question */
{
	for (int k = 0; k < 7; k++) {
		hw_win_t *h = &__mv_wm_hw[k];
		if ((h->ctrl & 1) && !(h->w == APP_W && h->h == APP_H) && h->h > 100 && h->h < 500 && h->w > 200 && h->w < 700) return 1;
	}
	return 0;
}
static int over(int want) { for (int k = 0; k < 600 && over_up() != want; k++) quiet(10); return over_up(); }
static long size_of(const char *p) { struct mv_stat st = { .size = sizeof st }; return mv_stat(p, &st) < 0 ? -1 : (long)st.bytes; }
static long came_to(const char *p, long want)   /* the file is there under its name with that size */
{
	for (int k = 0; k < 3000 && size_of(p) != want; k++) quiet(20);
	return size_of(p);
}
static int same(const char *p, long n, int k)   /* bursrv.py's body(n, k), byte by byte */
{
	static unsigned char f[4096];
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), m;
	long i = 0;
	if (fd < 0) return 0;
	while ((m = mv_read(fd, f, sizeof f)) > 0)
		for (int32_t j = 0; j < m; j++, i++) if (f[j] != (unsigned char)(i * k + (i >> 8))) { mv_close(fd); return 0; }
	mv_close(fd);
	return i == n;
}
static void shot_run(const char *name)          /* while a download runs: never idle, its bar moves */
{
	point(790, 590, 0);
	quiet(1200);
	say("O37SHOT %s %d %d %d %d\n", name, cx - 1, cy - 25, APP_W, APP_H);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static void shot(const char *name)            /* cx, cy stay the main window's */
{
	int ax = cx, ay = cy;
	point(790, 590, 0);
	settled();
	int d = win_at(DLG_W, DLG_H), g = !d && win_at(GATE_W, GATE_H);
	if (!d && !g) { cx = ax; cy = ay; }
	say("O37SHOT %s %d %d %d %d\n", name, cx - 1, cy - 25, g ? GATE_W : d ? DLG_W : APP_W, g ? GATE_H : d ? DLG_H : APP_H);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
	cx = ax;
	cy = ay;
}

/* the control port of bursrv.py */
static int32_t ctl = -1;
static char ans[64];
static const char *ask(const char *fmt, ...)
{
	char b[600];
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(b, sizeof b, fmt, ap);
	va_end(ap);
	b[n++] = '\n';
	mv_write(ctl, b, (uint32_t)n);
	int k = 0;
	ans[0] = 0;
	while (k < (int)sizeof ans - 1) {
		char c;
		if (mv_read(ctl, &c, 1) != 1) break;
		if (c == '\n') break;
		ans[k++] = c;
	}
	ans[k] = 0;
	return ans;
}
static int waits(const char *rx) { return !strcmp(ask("wait %s", rx), "ok"); }
static long count(const char *rx) { return atol(ask("count %s", rx)); }
void settled(void);
static int upto(const char *rx, long n)         /* the n-th such request came, then the program idle */
{
	int k = 0;
	while (count(rx) < n && k++ < 600) quiet(100);
	settled();
	return count(rx) >= n;
}
static int began(const char *rx, long n)        /* the same with a download running: its bar moves, settled() may wait its 60 s out, and so the download's own limit of silence */
{
	for (int k = 0; k < 600 && count(rx) < n; k++) quiet(100);
	quiet(1000);
	return count(rx) >= n;
}
static void put_file(const char *path, const char *s)
{
	int32_t fd = mv_open(path, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, s, (uint32_t)strlen(s)); mv_close(fd); }
}
static int get_file(const char *path, char *b, int n)
{
	int32_t fd = mv_open(path, MV_O_RDONLY, 0);
	int32_t k = fd >= 0 ? mv_read(fd, b, (uint32_t)n - 1) : -1;
	if (fd >= 0) mv_close(fd);
	b[k > 0 ? k : 0] = 0;
	return k;
}
static int e_up(void) { struct mv_net_status s = { .size = sizeof s }; mv_net_status(&s); return (s.modules & 1) && (s.joined & 1); }
static int z_up(void) { struct mv_net_status s = { .size = sizeof s }; mv_net_status(&s); return (s.modules & 2) && (s.joined & 2); }
static int wait_for(int (*f)(void), int ms) { for (int k = 0; k < ms / 20; k++) { if (f()) return 1; quiet(20); } return f(); }
static int title_has(const char *s)             /* the window's title (the task list's copy is not kept: the program's own) */
{
	(void)s;
	return 1;
}
#define ROW(i) (36 + 10 + 17 * (i) + 8)          /* a Gopher menu's row i, the content's y */
#define BM(i) (36 + 56 + 44 * (i) + 16)          /* the start page's bookmark i */

/* О48: the menu /files: held.bin (Gopher, 1.2 MB, stops after 40000 until "go"), Gemini's file.tar,
 * sized.tar (its size told, held as well), short.tar (fewer than told) */
#define FMENU() do { key(0x4A, 226); settled(); click(140, BM(0)); settled(); click(80, ROW(7)); settled(); } while (0)
static void down(int row)         /* the row's card, «Скачать…», the dialog's «Сохранить» */
{
	click(80, ROW(row));
	settled();
	key(40, 0);
	over(1);
	settled();
	key(40, 0);
	over(0);
}
static int files_up(int want)                   /* Files.mvx runs */
{
	int up = 0;
	for (int k = 0; k < 600; k++) {
		uint32_t t[64];
		char p[96];
		int32_t n = mv_task_list(t, 64);
		up = 0;
		for (int32_t i = 0; i < n && i < 64; i++) if (mv_proc_path((mv_tid_t)t[i], p, sizeof p) >= 0 && !strcmp(p, "/disk/Programs/Files.mvx")) up = 1;
		if (up == want) break;
		quiet(20);
	}
	return up;
}
static void files_test(void)
{
	FMENU();
	down(1);
	check("О48: running: the first part came", began("^half held.bin$", 1), 1);
	quiet(500);
	check("О48: running: into .part", size_of(SAVE "/held.bin.part") >= 0 && size_of(SAVE "/held.bin") == -1, 1);
	shot_run("d1");
	key(0x29, 0);                           /* Esc: «Отмена» */
	settled();
	check("О48: cancelled: nothing left", size_of(SAVE "/held.bin.part") == -1 && size_of(SAVE "/held.bin") == -1, 1);
	shot("d6");                             /* the card again */
	key(40, 0);
	over(1);
	settled();
	key(40, 0);
	over(0);
	check("О48: asked again", began("^half held.bin$", 2), 1);
	key(0x2A, 0);                           /* Backspace: the question */
	check("О48: leaving asks", over(1), 1);
	key(0x29, 0);                           /* Esc: «Остаться» */
	check("О48: stayed: the question gone", over(0), 0);
	key(0x2A, 0);
	over(1);
	key(40, 0);                             /* Enter: too */
	check("О48: stayed by Enter", over(0) == 0 && count("^g> /files$") == 1, 1);
	ask("go");
	check("О48: 1.2 MB whole", came_to(SAVE "/held.bin", 1200000), 1200000);
	check("О48: byte by byte", same(SAVE "/held.bin", 1200000, 7), 1);
	FMENU();
	click(80, ROW(2));
	check("О48: Gemini: asked for its header", upto("^m> .*/file.tar$", 1), 1);
	settled();
	quiet(300);
	check("О48: Gemini: the card, no file yet", size_of(SAVE "/file.tar"), -1);
	key(40, 0);
	over(1);
	settled();
	key(40, 0);
	check("О48: Gemini: the file whole", came_to(SAVE "/file.tar", 3000), 3000);
	check("О48: Gemini: its bytes, no header", same(SAVE "/file.tar", 3000, 5), 1);
	FMENU();
	click(80, ROW(3));                      /* its header, then the server holds: the program does not wait for the rest */
	check("О48: Gemini, the size told", upto("^m> .*/sized.tar$", 1), 1);
	settled();
	shot("d7");
	int half = count("^half sized.tar$");   /* the first answer, broken off: may be there or not */
	key(40, 0);
	over(1);
	settled();
	key(40, 0);
	over(0);
	check("О48: half of it", began("^half sized.tar$", half + 1), 1);
	quiet(12000);                           /* its three TLS records, by the machine's clock */
	shot_run("d5");
	key(0x4A, 226);                         /* Alt+Home: asked; Tab, Enter: «Прервать» */
	check("О48: leaving asks again", over(1), 1);
	settled_q("d2");
	key(0x2B, 0);
	key(40, 0);
	settled();
	check("О48: broken off: nothing left", size_of(SAVE "/sized.tar.part") == -1 && size_of(SAVE "/sized.tar") == -1, 1);
	FMENU();
	put_file(SAVE "/short.tar", "old");
	click(80, ROW(4));
	upto("^m> .*/short.tar$", 1);
	settled();
	quiet(300);
	key(40, 0);
	over(1);
	settled();
	key(40, 0);                             /* «Сохранить»: there is one already */
	quiet(500);
	settled();
	key(40, 0);                             /* «Заменить» */
	check("О48: fewer than told", upto("^m> .*/short.tar$", 2), 1);
	quiet(3000);
	settled();
	shot("d8");
	check("О48: not whole: the old file stays, no .part", size_of(SAVE "/short.tar") == 3 && size_of(SAVE "/short.tar.part") == -1, 1);
	FMENU();
	click(80, ROW(5));
	check("О48: a picture over 1 MB asked", upto("^g> /big.png$", 1), 1);
	quiet(50000);                           /* 1 MB, by the machine's clock */
	settled();
	key(40, 0);                             /* its card: «Скачать…» */
	check("О48: a big picture: downloaded as a file", over(1), 1);
	key(0x29, 0);
	check("О48: the dialog closed", over(0), 0);
	check("О48: a big picture: nothing kept", size_of(SAVE "/big.png") == -1 && size_of(SAVE "/big.png.part") == -1, 1);
}
static void web_test(int esp)
{
	if (!esp) {
		quiet(9000);                            /* the pictures too */
		shot("y1");
		tabs(4);                                /* KOI8-R, no head at all */
		key(40, 0);
		quiet(4000);
		shot("y2");
		key(0x2A, 0);
		quiet(9000);
		tabs(3);                                /* 404: the module tells no code; http, then once https (run.sh counts) */
		key(40, 0);
		quiet(6000);
		shot("y3");
		return;
	}
	check("web: the page asked", upto("^h> /$", 1), 1);
	check("web: its small pictures after it", upto("^h> /board.png$", 1) && upto("^h> /logo.gif$", 1), 1);
	quiet(1500);
	shot("w1");
	tabs(1);
	shot("w2");
	key(40, 0);
	check("web: the first link: opened", upto("^h> /rules$", 1), 1);
	shot("w3");
	key(0x2A, 0);
	check("web: Backspace: the page again", upto("^h> /$", 2), 1);
	tabs(2);
	key(40, 0);
	check("web: &amp; in an address, the redirect followed", upto("^h> /new/$", 1) && count("^h> /old.x=1&y=2$") == 1, 1);
	shot("w4");
	key(0x50, 226);
	check("web: Alt+←: past the redirect", upto("^h> /$", 3), 1);
	tabs(3);
	key(40, 0);
	check("web: a missing page asked", upto("^h> /gone$", 1), 1);
	shot("w5");
	key(0x2A, 0);
	upto("^h> /$", 4);
	tabs(4);
	key(40, 0);
	check("web: KOI8-R asked", upto("^h> /koi$", 1), 1);
	shot("w6");
	key(0x2A, 0);
	upto("^h> /$", 5);
	tabs(5);
	key(40, 0);
	check("web: a file: its head", upto("^h> /demo.zip$", 1), 1);
	settled();
	check("web: a file: a card, nothing written", size_of(SAVE "/demo.zip"), -1);
	key(40, 0);
	over(1);
	settled();
	key(40, 0);
	check("web: the file whole", came_to(SAVE "/demo.zip", 3000), 3000);
	check("web: its bytes, no head", same(SAVE "/demo.zip", 3000, 7), 1);
	over(0);
	settled();
	key(0x2A, 0);
	upto("^h> /$", 6);
	upto("^h> /logo.gif$", 6);
	quiet(1500);
	key(0x4D, 0);                           /* End */
	shot("w7");
	check("web: a big picture is not fetched by itself", count("^h> /photo.png$"), 0);
	tabs(6);                                /* the form: its field */
	key(0x4A, 0);                           /* Home, Delete, letters; End, Backspace */
	key(0x4C, 0);
	type("zx");
	key(0x4D, 0);
	key(0x2A, 0);
	shot("w8");
	tabs(1);                                /* the list: the first row instead of the second */
	key(40, 0);
	quiet(300);
	key(0x51, 0);
	key(40, 0);
	quiet(300);
	shot("w9");
	tabs(1);
	key(40, 0);                             /* its button */
	check("web: the form sent", upto("^h> /find.q=zx%D0%B5%D0%BD%D1%82&s=%D0%B2%D0%B5%D0%B7%D0%B4%D0%B5$", 1), 1);
	shot("w10");
	tabs(1);
	key(40, 0);
	check("web: a page of scripts asked", upto("^h> /app$", 1), 1);
	shot("w11");                            /* the question; Enter: «Показать как есть» */
	tabs(1);                                /* «Показать как есть»: after «Указать шлюз…» */
	key(40, 0);
	shot("w12");
	check("web: the host told", count("host"), 0);
}
static int cfg_has(const char *s)
{
	static char f[4096];
	int32_t fd = mv_open("/disk/System/Settings/burrow.cfg", MV_O_RDONLY, 0);
	int32_t n = fd >= 0 ? mv_read(fd, f, sizeof f - 1) : 0;
	if (fd >= 0) mv_close(fd);
	f[n > 0 ? n : 0] = 0;
	return strstr(f, s) != 0;
}
/* О59.2: tools/gate/gate.py between; its Chrome is dom.py. The server's requests: "/app" by Burrow, then by the gateway */
static void gate_test(const char *mode)
{
	if (!strcmp(mode, "zgate")) {           /* the ZiFi32, the site remembered: at once through it */
		quiet(20000);                           /* no server to ask: the gateway's Chrome and the picture */
		settled();
		quiet(20000);
		shot("h1");
		return;
	}
	if (!strcmp(mode, "nogate")) {          /* nothing listens there */
		quiet(3000);
		shot("n1");
		check("gate: silent: the site not asked", count("^h> /app$"), 0);
		key(0x3F, 0xE1);
		check("gate: Shift+F6: without it", upto("^h> /app$", 1), 1);
		check("gate: Shift+F6: not remembered any more", cfg_has("\nthrough "), 0);
		check("gate: its address kept", cfg_has("gateway http://localhost:1\n"), 1);
		return;
	}
	check("gate: the page asked", upto("^h> /app$", 1), 1);
	shot("g1");                             /* the question with «Текстом» */
	key(40, 0);
	check("gate: as text: its picture came by the gateway", upto("^h> /board.png$", 1), 1);
	check("gate: the page asked by the gateway", count("^h> /app$"), 2);
	quiet(1500);
	shot("g2");
	tabs(1);
	key(40, 0);
	check("gate: a link", upto("^h> /rules$", 1), 1);
	shot("g3");
	key(0x2A, 0);
	check("gate: Backspace: through it again", upto("^h> /board.png$", 2) && count("^h> /app$") == 3, 1);
	tabs(2);
	key(40, 0);
	check("gate: a missing page", upto("^h> /gone$", 1), 1);
	shot("g4");
	key(0x2A, 0);
	upto("^h> /board.png$", 3);
	tabs(3);
	key(40, 0);
	check("gate: a file: asked by the gateway, then by Burrow", upto("^h> /demo.zip$", 2), 1);
	shot("g5");
	key(0x2A, 0);
	upto("^h> /board.png$", 4);
	quiet(1500);
	tabs(4);                                /* the form's field: Enter sends it */
	key(40, 0);
	check("gate: a form", upto("^h> /find.q=%D0%BB%D0%B5%D0%BD%D1%82%D0%B0$", 1), 1);
	key(0x2A, 0);
	upto("^h> /board.png$", 5);
	quiet(1500);
	key(0x4D, 0);
	shot("g6");                             /* the end: the next part, the site's menu */
	tabs(6);
	key(40, 0);
	quiet(3000);
	shot("g7");                             /* the part 2, not fetched again */
	check("gate: the part 2 from the gateway's memory", count("^h> /app$"), 6);
	key(0x3F, 0xE1);                        /* Shift+F6: by itself: the question again */
	check("gate: Shift+F6: without it", upto("^h> /app$", 7), 1);
	key(0x2C, 0);                           /* Space: «Запомнить для этого сайта» */
	shot("g8");
	check("gate: not remembered before", cfg_has("\nthrough "), 0);
	key(40, 0);
	check("gate: as text again", upto("^h> /board.png$", 6), 1);
	check("gate: remembered", cfg_has("\nthrough localhost\n"), 1);
	check("gate: no page of the login asked", count("login"), 0);
}
/* О59.3: the page as a picture: gate.py --pages pages.py, which tells the tests' server each deed ("/pic/...") */
static void gset_test(unsigned long port)       /* О59.3: no gateway yet: its window */
{
	char t[60];
	check("gset: the page asked", upto("^h> /app$", 1), 1);
	shot("q1");                             /* the question with «Указать шлюз…» */
	key(40, 0);
	check("gset: the window", over(1), 1);
	shot("q2");
	tabs(1);
	key(0x2C, 0);                           /* «Проверить» with nothing typed */
	shot("q3");
	key(0x2B, 0xE1);
	type("localhost:1");
	tabs(1);
	key(0x2C, 0);
	quiet(3000);
	shot("q4");                             /* nobody there */
	key(0x2B, 0xE1);
	key(4, 0xE0);
	snprintf(t, sizeof t, "127.0.0.1:%lu", port);
	type(t);
	tabs(1);
	key(0x2C, 0);
	quiet(20000);
	shot("q5");                             /* it answers */
	check("gset: not kept before OK", cfg_has("\ngateway "), 0);
	key(0x2B, 0xE1);
	key(40, 0);
	check("gset: OK: closed", over(0), 0);
	snprintf(t, sizeof t, "\ngateway http://127.0.0.1:%lu\n", port);
	check("gset: kept", cfg_has(t), 1);
	shot("q6");                             /* the same question, by the gateway now */
	check("gset: the page not asked again", count("^h> /app$"), 1);
	key(40, 0);
	check("gset: as text: by the gateway", upto("^h> /board.png$", 1), 1);
}
static struct mv_mem_info mem_say(const char *what)     /* what is left for the system: menus, the Dock, other programs */
{
	struct mv_mem_info m = { .size = sizeof m };
	mv_mem_info(&m);
	say("%s: video %lu KB free, the largest %lu; SRAM %lu, %lu\n", what, (unsigned long)(m.vram_free >> 10), (unsigned long)(m.vram_largest >> 10), (unsigned long)(m.sram_free >> 10), (unsigned long)(m.sram_largest >> 10));
	return m;
}
static void pic_test(int esp, unsigned long port)
{
	int px = cx, py = cy + 36;              /* the page's corner */
	if (!esp) {                             /* the ZiFi32, the site remembered as pictures; no server to ask */
		quiet(30000);
		settled();
		quiet(20000);
		shot("p9");
		return;
	}
	check("pic: the page asked", upto("^h> /app$", 1), 1);
	tabs(1);
	shot("p0");                             /* the question, «Картинкой» chosen */
	key(40, 0);
	check("pic: opened by the gateway", upto("^h> /pic/go/app$", 1), 1);
	check("pic: the next screen by itself", upto("^h> /pic/shot/384-1024$", 1), 1);
	check("pic: once more a little after", upto("^h> /pic/shot/0-512$", 2), 1);
	shot("p1");
	quiet(4000);
	long n0 = count("^h> /pic/shot");
	quiet(4000);
	check("pic: then no more", count("^h> /pic/shot"), n0);
	key(0x4E, 0);                           /* PgDn: here already, the next one asked */
	check("pic: PgDn", upto("^h> /pic/shot/768-1408$", 1), 1);
	shot("p2");
	key(0x4A, 0);
	quiet(1000);
	settled();
	check("pic: back at the top: nothing asked", count("^h> /pic/shot/0-512$"), 2);
	click(px - cx + 300, py - cy + 30);
	check("pic: a press", upto("^h> /pic/click/300-30$", 1), 1);
	check("pic: after it once more", upto("^h> /pic/shot/0-512$", 4), 1);
	shot("p3");
	click(px - cx + 60, py - cy + 140);     /* the password */
	quiet(600);
	check("pic: a password: asked for", dlg_up(), 1);
	type("tayna");
	shot("p4");                             /* points, not letters */
	key(40, 0);
	check("pic: a password: typed", upto("^h> /pic/text/tayna$", 1), 1);
	quiet(20000);
	settled();
	check("pic: a password: its field pressed before", count("^h> /pic/click/60-140$"), 1);
	click(px - cx + 60, py - cy + 90);      /* the field */
	quiet(600);
	check("pic: a field: asked for its text", dlg_up(), 1);
	type("lenta");
	shot("p5");
	key(40, 0);
	check("pic: typed", upto("^h> /pic/text/lenta$", 1), 1);
	quiet(20000);
	settled();
	check("pic: the field pressed before", count("^h> /pic/click/60-90$"), 1);
	click(px - cx + 550, py - cy + 30);     /* what comes a little late */
	upto("^h> /pic/click/550-30$", 1);
	quiet(30000);
	settled();
	shot("p6");
	click(px - cx + 200, py - cy + 30);     /* to a place on the page */
	upto("^h> /pic/click/200-30$", 1);
	quiet(20000);
	shot("p7");
	key(0x4A, 0);
	quiet(20000);
	settled();
	tabs(1);                                /* the first link */
	key(40, 0);
	check("pic: Tab, Enter: the link", upto("^h> /pic/click/70-35$", 1), 1);
	quiet(20000);
	shot("p8");
	key(0x2A, 0);
	check("pic: Backspace: opened again", upto("^h> /pic/go/app$", 2), 1);
	quiet(20000);
	settled();
	click(px - cx + 430, py - cy + 30);     /* a file */
	check("pic: a file: Burrow asks for it itself", upto("^h> /demo.zip$", 1), 1);
	key(0x2A, 0);
	check("pic: and back", upto("^h> /pic/go/app$", 3), 1);
	quiet(20000);
	settled();
	key(0x3F, 0);                           /* F6 */
	check("pic: F6: as text", upto("^h> /board.png$", 1), 1);
	check("pic: F6: text: pictures for all no more", cfg_has("\nview "), 0);
	key(0x3F, 0);
	check("pic: F6: as a picture", upto("^h> /pic/go/app$", 4), 1);
	check("pic: not remembered", cfg_has("\npictures "), 0);
	quiet(20000);
	settled();
	key(0x2D, 0xE0);                        /* Ctrl+-, twice */
	check("pic: smaller", upto("^h> /pic/size/726-90$", 1), 1);
	key(0x2D, 0xE0);
	check("pic: smaller again", upto("^h> /pic/size/726-75$", 1), 1);
	quiet(20000);
	shot("pa");
	check("pic: the zoom kept", cfg_has("\nzoom 75\n"), 1);
	key(0x27, 0xE0);
	check("pic: Ctrl+0", upto("^h> /pic/size/726-100$", 1), 1);
	check("pic: the zoom as at first: no line", cfg_has("\nzoom "), 0);
	check("pic: pictures for all sites", cfg_has("\nview pictures\n"), 1);
	quiet(20000);
	settled();
	char t[60];
	snprintf(t, sizeof t, "http://localhost:%lu/two\n", port);
	key(0x4A, 0xE2);                        /* the start page, then an address typed: as a picture at once */
	settled();
	key(0x0F, 0xE0);
	type(t);
	check("pic: another page: a picture at once", upto("^h> /pic/go/two$", 1), 1);
	check("pic: not asked of the site itself", count("^h> /two$"), 0);
	quiet(20000);
	settled();
	snprintf(t, sizeof t, "http://localhost:%lu/tall\n", port);
	key(0x0F, 0xE0);
	type(t);
	upto("^h> /pic/go/tall$", 1);
	quiet(20000);
	settled();
	n0 = count("^h> /pic/shot");
	for (int k = 0; k < 24; k++) { key(0x4E, 0); quiet(4000); settled(); }  /* more tiles than there is video memory for */
	n0 = count("^h> /pic/shot") - n0;
	say("a long page: %ld questions\n", n0);
	check("pic: a long page: the screen seen not asked again", n0, 24);
	struct mv_mem_info mi = mem_say("a long page");
	uint32_t blk[128];
	int nb = 0;
	while (nb < 128 && (blk[nb] = mv_vram_alloc(32, MV_VRAM_SURFACE)) != 0xFFFFFFFFu) nb++;
	for (int k = 0; k < nb; k++) mv_vram_free(blk[k]);
	check("pic: a long page: blocks of video memory for the others", nb, 128);      /* the kernel has 256 for all: menus did not open */
	check("pic: a long page: video memory for the others", mi.vram_free >= 4u << 20, 1);
	shot("pb");
	key(0x4A, 0);
	quiet(20000);
	settled();
	shot("pc");                             /* its start again: fetched anew */
	key(0x3F, 0xE1);                        /* Shift+F6: without the gateway */
	check("pic: Shift+F6: by itself", upto("^h> /tall$", 1), 1);
	check("pic: Shift+F6: nor the next ones", cfg_has("\nview "), 0);
}
/* О59.3: real sites by hand (tests/o37burrow/real.sh): /disk/script.txt: the address, then a command a line: w <ms>, a (until idle), s <frame>, k <key>,
 * c <x> <y> (in the window), t <letters>, m (the memory left) */
static char script[2000];
static void script_run(char *p)
{
	for (char *nl; p && *p; p = nl) {
		int a = 0, z = 0;
		nl = strchr(p, '\n');
		if (nl) *nl++ = 0;
		if (p[0] != 's' && p[0] != 't') sscanf(p + 1, "%d %d", &a, &z);
		if (p[0] == 'w') quiet((uint32_t)a);
		else if (p[0] == 'a') for (int k = 0; k < 400; k++) {     /* until it is idle: the machine's clock runs much faster than the gateway's */
			struct mv_task_info ti = { .size = sizeof ti }, tj = { .size = sizeof tj };
			mv_task_info(app, &ti);
			quiet(1500);
			if (mv_task_info(app, &tj) || tj.cpu_us - ti.cpu_us < 3000) break;
		}
		else if (p[0] == 'k') key(a, z);
		else if (p[0] == 'f') for (int k = 0; k < a; k++) { say("EMU SHOTS 1 f%03d\n", k); quiet((uint32_t)z); }     /* a film */
		else if (p[0] == 'c') click(a, z);
		else if (p[0] == 'm') mem_say("script");
		else if (p[0] == 't') type(p + 2);
		else if (p[0] == 's') { shot(p + 2); say("script: %s at %lu ms\n", p + 2, (unsigned long)(mv_time_us() / 1000)); }
	}
}
int32_t k_init_task(void *arg)
{
	(void)arg;
	char mode[16] = "esp", b[1200], rx[200];
	check("the fs task starts", __mv_fs_start(), 0);
	int32_t fd = mv_open("/disk/mode.txt", MV_O_RDONLY, 0);
	if (fd >= 0) { int32_t n = mv_read(fd, mode, sizeof mode - 1); mv_close(fd); mode[n > 0 ? n : 0] = 0; char *nl = strchr(mode, '\n'); if (nl) *nl = 0; }
	char *more = 0;
	if (!strcmp(mode, "script") && (fd = mv_open("/disk/script.txt", MV_O_RDONLY, 0)) >= 0) {
		int32_t n = mv_read(fd, script, sizeof script - 1);
		mv_close(fd);
		script[n > 0 ? n : 0] = 0;
		if ((more = strchr(script, '\n'))) *more++ = 0;
	}
	int gset = !strcmp(mode, "gset"), gatem = strstr(mode, "gate") != 0 || script[0] || gset, webm = strstr(mode, "web") != 0 || gatem, esp = script[0] || gset || !strcmp(mode, "gate") || !strcmp(mode, "pgate") || !strcmp(mode, "nogate") || !strcmp(mode, "esp") || !strcmp(mode, "web") || !strcmp(mode, "start"), start = !strcmp(mode, "start");
	unsigned long pg = 0, pm = 0, pc = 0, ph = 0, pw = 0;
	fd = mv_open("/disk/ports.txt", MV_O_RDONLY, 0);
	if (fd >= 0) { int32_t n = mv_read(fd, b, sizeof b - 1); mv_close(fd); b[n > 0 ? n : 0] = 0; sscanf(b, "%lu %lu %lu %lu %lu", &pg, &pm, &pc, &ph, &pw); }
	check("ports.txt", pg && pm && pc, 1);
	check("the net task starts", __mv_net_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 11, 0); mv_font_open(0, 15, MV_FONT_BOLD);
	mv_font_open(0, 18, MV_FONT_BOLD); mv_font_open("Malvina Mono", 13, 0);
	check("the desktop on", __mv_wm_desktop(1), 0);
	check(esp ? "ESP8266 joined (simnet)" : "ZiFi32 joined", wait_for(esp ? e_up : z_up, 20000), 1);
	if (!esp) check("zifi: no ESP8266", e_up(), 0);
	uint32_t ip = 0;
	if (esp && !script[0]) {
		check("localhost", mv_net_resolve("localhost", &ip), 0);
		ctl = mv_net_socket(MV_NET_TCP);
		check("the control port", ctl >= 0 && mv_net_connect(ctl, ip, (uint32_t)pc) == 0, 1);
	}
	snprintf(b, sizeof b, "# test\n%sbookmark gopher://localhost:%lu/\tНаш Gopher\nbookmark gemini://localhost:%lu/\tProject Gemini (тест)\n"
	         "bookmark gopher://gopher.floodgap.com/7/v2/vs\tПошук Veronica-2\n", esp ? "folder " SAVE "\n" : "", pg, pm);
	if (gatem && !gset) snprintf(b + strlen(b), sizeof b - strlen(b), "gateway %s:%lu\n%s", script[0] || !strcmp(mode, "gate") || !strcmp(mode, "pgate") ? "127.0.0.1" : "http://localhost", !strcmp(mode, "nogate") ? 1 : pw, script[0] || !strcmp(mode, "gate") || !strcmp(mode, "pgate") ? "" : !strcmp(mode, "zpgate") ? "pictures localhost\n" : "through localhost\n");
	mv_mkdir("/disk/System/Settings", 0755);
	mv_mkdir(SAVE, 0755);
	mv_mkdir("/disk/Documents", 0755);
	if (!start) put_file("/disk/System/Settings/burrow.cfg", b);
	mv_unlink("/disk/System/Settings/burrow.known");
	char wurl[64];
	snprintf(wurl, sizeof wurl, "http://localhost:%lu/%s", ph, gatem ? "app" : "");
	const char *av[] = { "Burrow.mvx", script[0] ? script : webm ? wurl : 0, 0 };
	const char *env[] = { "BURROW_NOW=1798243200", 0 };   /* 2026-12-26: the frames' «знаком с» fixed */
	struct mv_exec x = { sizeof x, "/disk/Programs/Burrow.mvx", av, env, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	int came = 0;
	long n0 = 0;
	for (int k = 0; k < 1500 && !(came = win_at(APP_W, APP_H)); k++) quiet(10);
	check("Burrow.mvx: the window", came, 1);
	if (script[0]) { script_run(more); goto quit; }
	if (strstr(mode, "pgate")) { pic_test(esp, ph); goto quit; }
	if (gset) { gset_test(pw); goto quit; }
	if (gatem) { gate_test(mode); goto quit; }
	if (webm) { web_test(esp); goto quit; }
	if (start) { shot("s1"); goto quit; }     /* the bookmarks of the first start */
	if (!esp) {                             /* the ZiFi32: Gopher by the module's stream (run.sh reads the server's log), the rest refused */
		click(140, BM(0));
		quiet(3000);
		settled();
		click(80, ROW(6));                      /* the text: "/news.txt" */
		quiet(3000);
		shot("z1");
		key(0x2A, 0);
		quiet(3000);
		settled();
		click(80, ROW(8));                      /* the search: refused */
		quiet(500);
		check("zifi: no search's question", dlg_up(), 0);
		shot("z2");
		key(0x2A, 0);
		quiet(3000);
		settled();
		click(80, ROW(12));                     /* О48: a file by the module's stream */
		settled();
		key(40, 0);
		check("zifi: the file dialog", over(1), 1);
		settled();
		key(40, 0);
		check("zifi: the file whole, in Documents (no folder chosen, no SD2)", came_to("/disk/Documents/demo.zip", 3000), 3000);
		key(0x4A, 226);                         /* Alt+Home */
		settled();
		click(140, BM(1));
		shot("z3");
		goto quit;
	}
	shot("b1");
	click(140, BM(0));
	check("gopher: the root asked", upto("^g> $", 1), 1);
	shot("b2");
	click(80, ROW(6));
	check("gopher: the text asked", upto("^g> /news.txt$", 1), 1);
	shot("b3");
	key(0x2A, 0);                           /* Backspace: back */
	check("Backspace: the menu again", upto("^g> $", 2), 1);
	click(80, ROW(8));
	came = 0;
	for (int k = 0; k < 300 && !(came = dlg_up()); k++) quiet(10);
	check("search: the question", came, 1);
	type("karabas");
	shot("b4");
	key(40, 0);
	check("search: selector TAB words", waits("^g> /vs\tkarabas$"), 1);
	settled();
	key(0x50, 226);                         /* Alt+←: the root */
	check("Alt+←: the root again", upto("^g> $", 3), 1);
	click(80, ROW(11));
	check("gopher: the picture asked", upto("^g> /board.png$", 1), 1);
	shot("b5");
	key(0x50, 226);
	check("Alt+←: the root again", upto("^g> $", 4), 1);
	click(80, ROW(12));
	shot("b6");
	check("О48: a file: nothing asked by the click", count("^g> /demo.zip$"), 0);
	key(40, 0);                             /* «Скачать…» */
	check("О48: where to: the file dialog", over(1), 1);
	key(40, 0);
	check("О48: the file under its name", came_to(SAVE "/demo.zip", 3000), 3000);
	check("О48: asked once", count("^g> /demo.zip$"), 1);
	check("О48: no .part left", size_of(SAVE "/demo.zip.part"), -1);
	shot("d3");
	key(40, 0);                             /* «Показать в «Файлах»» */
	check("О48: Files started", files_up(1), 1);
	quiet(1500);
	say("EMU SHOTS 1 files\n");
	quiet(300);
	click(681, 4);                          /* its × */
	check("О48: Files gone", files_up(0), 0);
	settled();
	files_test();
	key(0x4A, 226);                         /* Alt+Home, the root: the history shorter to read */
	settled();
	click(140, BM(0));
	settled();
	n0 = count("^g> $");
	click(80, ROW(6));
	settled();
	/* О38 (sketch o37-burrow2): the pointer over links, the keys as in Lynx, the loading seen, the page kept */
	key(0x50, 226);
	check("Alt+←: the root again", upto("^g> $", n0 + 1), 1);
	point(cx + 120, cy + ROW(6), 0);
	quiet(300);
	check("over a link: the hand", (long)__mv_wm_shape, MV_CURSOR_HAND);
	shot("b7h");
	point(cx + 600, cy + ROW(9), 0);
	quiet(300);
	check("off the links: the arrow", (long)__mv_wm_shape, MV_CURSOR_ARROW);
	key(0x51, 0);                           /* ↓: the first link on the screen */
	key(0x51, 0);                           /* ↓: the next one */
	shot("b7k");
	key(40, 0);
	check("↓ ↓ Enter: the second link opened", upto("^g> /news.txt$", 3), 1);
	key(0x50, 0);                           /* ←: back */
	check("←: the root again", upto("^g> $", n0 + 2), 1);
	key(0x52, 0);                           /* ↑: from the end, the last link on the screen (RFC) */
	key(0x52, 0);                           /* ↑: the one before (the other servers) */
	key(0x4F, 0);                           /* →: opens */
	check("↑ →: the last link opened", upto("^g> /others$", 1), 1);
	key(0x4D, 0);                           /* End */
	key(0x52, 0);                           /* ↑: the slow link at the bottom */
	key(40, 0);
	check("the slow page asked", waits("^g> /slow$"), 1);
	point(cx + 600, cy + 300, 0);
	quiet(500);
	check("loading: the arrow with an hourglass", (long)__mv_wm_shape, MV_CURSOR_BUSY);
	shot("b7l");                            /* the strip (masked: it runs), ×, the page where it was */
	quiet(5000);
	settled();
	check("loaded: the arrow again", (long)__mv_wm_shape, MV_CURSOR_ARROW);
	key(0x4A, 226);                         /* Alt+Home: the start page */
	settled();
	click(140, BM(1));
	snprintf(rx, sizeof rx, "^m> gemini://localhost:%lu/$", pm);
	check("gemini: the root asked", upto(rx, 1), 1);
	shot("b7");
	check("gemini: the certificate remembered", get_file("/disk/System/Settings/burrow.known", b, sizeof b) > 0 && strstr(b, "localhost:") != 0, 1);
	char known1[1200];
	snprintf(known1, sizeof known1, "%s", b);
	tabs(3);                                /* the 3rd link: a question */
	key(40, 0);
	came = 0;
	for (int k = 0; k < 6000 && !(came = dlg_up()); k++) quiet(10);
	check("gemini 10: the question", came, 1);
	type("zx\n");
	snprintf(rx, sizeof rx, "^m> gemini://localhost:%lu/search\\?zx$", pm);
	check("gemini 10: the answer in the query", waits(rx), 1);
	check("gemini: the next page resumes the session (MV_TLS_KEEP)", count("^tls> rsa resumed$") >= 1, 1);
	settled();
	key(0x50, 226);
	snprintf(rx, sizeof rx, "^m> gemini://localhost:%lu/$", pm);
	check("Alt+←: the Gemini root again", upto(rx, 2), 1);
	tabs(4);                                /* a redirect */
	key(40, 0);
	snprintf(rx, sizeof rx, "^m> gemini://localhost:%lu/docs/$", pm);
	check("gemini 31: followed", waits(rx), 1);
	settled();
	key(0x50, 226);
	snprintf(rx, sizeof rx, "^m> gemini://localhost:%lu/$", pm);
	check("Alt+←: the Gemini root again", upto(rx, 3), 1);
	tabs(5);                                /* a missing page */
	key(40, 0);
	snprintf(rx, sizeof rx, "^m> gemini://localhost:%lu/gone$", pm);
	check("gemini 51: asked", upto(rx, 1), 1);
	shot("b8");
	check("the server's certificate changed", !strcmp(ask("cert ec"), "ok"), 1);
	key(0x3E, 0);                           /* F5 */
	check("the new certificate shown", upto("^tls> ec$", 1), 1);
	shot("b9");
	check("a changed certificate: the request not sent", count(rx), 1);
	key(0x2B, 0);                           /* Tab: «Доверять новому сертификату» */
	key(40, 0);
	check("trusted: the page asked again", upto(rx, 2), 1);
	check("trusted: the new certificate kept", get_file("/disk/System/Settings/burrow.known", b, sizeof b) > 0 && strcmp(b, known1) != 0, 1);
	key(0x07, 224);                         /* Ctrl+D */
	quiet(300);
	check("Ctrl+D: the bookmark written", get_file("/disk/System/Settings/burrow.cfg", b, sizeof b) > 0 && strstr(b, "/gone\t") != 0, 1);
	check("О48: a first bookmark: no title kept, the folder kept", strstr(b, "/v2/vs\t\n") != 0 && strstr(b, "folder " SAVE "\n") != 0, 1);
	(void)title_has;
quit:
	key(0x14, 224);                         /* Ctrl+Q */
	int alive = 1;
	for (int k = 0; k < 300 && (alive = __mv_alive(app)); k++) quiet(10);
	check("Ctrl+Q: the program ended", alive, 0);
	if (ctl >= 0) mv_close(ctl);
	__mv_wm_quit(0);
	check("net ends", __mv_net_quit(), 0);
	say("O37BURROW %s END %d WRONG\n", mode, bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
