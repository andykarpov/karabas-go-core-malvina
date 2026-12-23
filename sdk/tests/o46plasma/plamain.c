/* О46 o46plasma: «Плазма» (Plasma.mvx, sketch o46-online.png A - C) in Russian on the fonts' disk with the net task, against
 * tests/o46plasma/platosrv.py on the PC, driven through its control port. The services (p1), «Добавить…» (p2), one added and
 * removed; the lesson's page (p3): each kind of drawing; the keys (typed, Ctrl, the panel's buttons, with Shift), a touch only
 * when allowed; the orange look (p4) and back (p5: the same picture as p3, drawn again); a light page (p6); without the panel
 * (p7), the whole screen (p8), F10 back; the text copied, a text pasted; the connection lost: the question (p9), again; F2: the
 * services. Frames against ref/ (o46check.py). */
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
	}
}

#define LIST_W 560                      /* the services' window: 558 x 374 */
#define LIST_H 400
#define TERM_W 664                      /* the screen's: 662 x 512 */
#define TERM_H 538
#define ADD_W 382                       /* «Новая служба»: 380 x 194 */
#define ADD_H 220
static int at(int w, int h, int set)
{
	for (int k = 0; k < 7; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == w && __mv_wm_hw[k].h == h) {
			if (set) { cx = __mv_wm_hw[k].x + 1; cy = __mv_wm_hw[k].y + 25; }
			return 1;
		}
	return 0;
}
static int comes(int w, int h) { int c = 0; for (int k = 0; k < 1500 && !(c = at(w, h, 1)); k++) quiet(10); return c; }
static mv_tid_t app;
static void settled(void)                       /* the program idle: its time not growing for 300 ms */
{
	uint64_t us = ~0ull;
	int still = 0;
	for (int k = 0; k < 600 && still < 3; k++) {
		quiet(100);
		struct mv_task_info ti = { .size = sizeof ti };
		if (mv_task_info(app, &ti)) return;
		still = ti.cpu_us - us < 6000 ? still + 1 : 0;
		us = ti.cpu_us;
	}
}
static void shot(const char *name, int x, int y, int w, int h)
{
	point(790, 590, 0);
	settled();
	say("O46SHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static void shot_win(const char *name, int w, int h) { shot(name, cx - 1, cy - 25, w, h); }

/* the control port of platosrv.py */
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
static int wait_for(int (*f)(void), int ms) { for (int k = 0; k < ms / 20; k++) { if (f()) return 1; quiet(20); } return f(); }
static void menu(int title, int down)            /* the bar's title-th menu, its down-th item (the separators not counted) */
{
	key(0x43, 0);
	for (int k = 0; k < title; k++) key(0x4F, 0);
	for (int k = 0; k < down; k++) key(0x51, 0);
	key(40, 0);
	quiet(200);
}
#define CFG "/disk/System/Settings/plasma.cfg"
#define ROW(i) (42 + 40 * (i) + 20)             /* the services' row i */
#define BTN(i) (10 + 34 * (i) + 13)             /* the panel's key i */

int32_t k_init_task(void *arg)
{
	(void)arg;
	static char b[4096];
	check("the fs task starts", __mv_fs_start(), 0);
	unsigned long pp = 0, pc = 0;
	if (get_file("/disk/ports.txt", b, sizeof b) > 0) sscanf(b, "%lu %lu", &pp, &pc);
	check("ports.txt", pp && pc, 1);
	check("the net task starts", __mv_net_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 11, 0);
	check("the desktop on", __mv_wm_desktop(1), 0);
	check("ESP8266 joined (simnet)", wait_for(e_up, 20000), 1);
	uint32_t ip = 0;
	check("localhost", mv_net_resolve("localhost", &ip), 0);
	ctl = mv_net_socket(MV_NET_TCP);
	check("the control port", ctl >= 0 && mv_net_connect(ctl, ip, (uint32_t)pc) == 0, 1);
	snprintf(b, sizeof b, "service Наш урок\tlocalhost\t%lu\n", pp);
	mv_mkdir("/disk/System/Settings", 0755);
	put_file(CFG, b);
	const char *av[] = { "Plasma.mvx", 0 };
	const char *env[] = { "PLASMA_TIME=00:12:40", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Plasma.mvx", av, env, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	check("Plasma.mvx: the services' window", comes(LIST_W, LIST_H), 1);
	shot_win("p1", LIST_W, LIST_H);

	/* a service added and removed */
	click(70, 374 - 27);
	check("Add…: the window", comes(ADD_W, ADD_H), 1);
	type("abc");
	key(0x2B, 0);
	key(40, 0);
	quiet(200);
	check("no address: not added", at(ADD_W, ADD_H, 0), 1);
	shot_win("p2", ADD_W, ADD_H);
	type("host\n");
	quiet(300);
	check("the address typed: the window gone", at(ADD_W, ADD_H, 0), 0);
	settled();
	check("the service in the settings", get_file(CFG, b, sizeof b) > 0 && strstr(b, "service abc\thost\t8005\n") != 0, 1);
	comes(LIST_W, LIST_H);
	click(190, 374 - 27);                   /* «Удалить» */
	settled();
	check("removed; the other one kept", get_file(CFG, b, sizeof b) > 0 && !strstr(b, "service abc") && strstr(b, "service Наш урок\tlocalhost\t") != 0, 1);

	/* the lesson */
	key(0x52, 0);
	click(200, ROW(2));
	key(40, 0);
	check("Enter: the screen's window", comes(TERM_W, TERM_H), 1);
	check("the terminal's type said", waits("^key10 8c$"), 1);
	check("its touch panel said", waits("^key10 c0$"), 1);
	check("the page's end: its echo", waits("^key10 aa$"), 1);
	settled();
	at(TERM_W, TERM_H, 1);
	check("the place in the sketch: 30, 24", (cx - 1) * 1000 + cy - 25, 30024);
	shot_win("p3", TERM_W, TERM_H);
	click(100, 511 - 120);
	check("a click: the touch", waits("^touch 100 120$"), 1);
	check("a touch: its square, too", waits("^key10 133$"), 1);
	type("a");
	check("a typed letter", waits("^key 61$"), 1);
	key(4, 225);
	check("Shift+A", waits("^key 41$"), 1);
	key(0x0B, 224);
	check("Ctrl+H: HELP", waits("^key 0b$"), 1);
	key(0x52, 0);
	check("the arrow up: w", waits("^key 77$"), 1);
	key(0x29, 0);
	check("Esc: ASSIGN", waits("^key 5e$"), 1);
	click(512 + 45, BTN(5));
	check("the button STOP", waits("^key 01$"), 1);
	click(512 + 20, 358 + 9);
	click(512 + 45, BTN(3));
	check("with SHIFT, the button LAB: SHIFT-LAB", waits("^key 0f$"), 1);
	click(512 + 20, 358 + 9);

	/* the text */
	key(0x49, 224);                         /* Ctrl+Ins */
	quiet(300);
	int32_t n = mv_clip_get("text/plain;charset=utf-8", b, sizeof b - 1);
	b[n > 0 && n < (int32_t)sizeof b ? n : 0] = 0;
	check("copied: the title, the last line", strstr(b, "   MALVINA TEST LESSON\n") != 0 && strstr(b, "Press NEXT to go on, BACK to return.") != 0, 1);
	mv_clip_put("text/plain;charset=utf-8", "qz", 2);
	key(0x49, 225);                         /* Shift+Ins */
	check("pasted", waits("^key 7a$") && count("^key 71$") == 1, 1);

	/* the looks */
	menu(2, 3);
	shot_win("p4", TERM_W, TERM_H);
	check("orange: in the settings", get_file(CFG, b, sizeof b) > 0 && strstr(b, "orange 1\n") != 0, 1);
	menu(2, 2);
	shot_win("p5", TERM_W, TERM_H);
	check("drawn again twice: nothing answered again", count("^key10 aa$"), 1);
	key(40, 0);
	check("Enter: NEXT", waits("^key 0d$"), 1);
	quiet(500);
	shot_win("p6", TERM_W, TERM_H);
	long t0 = count("^touch ");
	click(200, 200);
	key(0x05, 224);
	check("Ctrl+B: BACK", waits("^key 02$"), 1);
	check("no touch when it is off", count("^touch ") - t0, 0);
	settled();
	menu(2, 1);
	check("without the panel: the window", comes(514, TERM_H), 1);
	shot_win("p7", 514, TERM_H);
	menu(2, 1);
	check("the panel again", comes(TERM_W, TERM_H), 1);
	settled();
	key(0x44, 0);                           /* F11 */
	quiet(500);
	shot("p8", 0, 0, 800, 600);
	key(0x43, 0);
	check("F10: the window again", comes(TERM_W, TERM_H), 1);
	settled();

	/* lost, again */
	ask("close");
	quiet(500);
	settled();
	shot("p9", 0, 0, 800, 600);
	key(0x2B, 0);
	key(0x2B, 0);
	key(0x2B, 0);
	key(40, 0);
	check("lost: «Снова»", waits("^conn$") && (quiet(3000), count("^conn$")) == 2, 1);
	settled();
	check("more than is kept for another look", !strcmp(ask("more 700"), "ok"), 1);
	quiet(2000);
	settled();
	menu(2, 3);                             /* another look with a part of it lost: no harm */
	settled();
	key(0x3B, 0);                           /* F2 */
	check("F2: the services", comes(LIST_W, LIST_H), 1);
	settled();
	at(LIST_W, LIST_H, 1);
	check("the last service kept", get_file(CFG, b, sizeof b) > 0 && strstr(b, "last Наш урок\n") != 0, 1);
	click(LIST_W - 14, -12);                /* the cross */
	int alive = 1;
	for (int k = 0; k < 300 && (alive = __mv_alive(app)); k++) quiet(10);
	check("closed: the program ended", alive, 0);
	mv_close(ctl);
	__mv_wm_quit(0);
	check("net ends", __mv_net_quit(), 0);
	say("O46PLASMA END %d WRONG\n", bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
