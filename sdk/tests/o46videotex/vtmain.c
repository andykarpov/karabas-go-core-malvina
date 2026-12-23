/* О46 o46videotex: «Видеотекс» (Videotex.mvx, sketch o46-online.png D - F) in Russian on the fonts' disk with the net task,
 * against tests/o46videotex/vdsrv.py on the PC, driven through its control port. The services (v1); the first page (v2); the page
 * of the attributes (v3), the hidden shown (v4) and hidden (v5 = v3); the keys; «Номер страницы…» (v6); narrow (v7) and back
 * (v9 = v3); the whole screen; the text copied and pasted; the picture saved; the connection lost (v8), again; Ctrl+O. */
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
		else if (c >= '1' && c <= '9') key(c - '1' + 30, 0);
		else if (c == '0') key(39, 0);
		else if (c == '\n') key(40, 0);
	}
}

#define LIST_W 560                      /* the services' window: 558 x 374 */
#define LIST_H 400
#define TERM_W 642                      /* the screen's: 640 x 506; narrow: 480 */
#define NARROW_W 482
#define TERM_H 532
#define NUM_W 302                       /* «Номер страницы…» */
#define NUM_H 118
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

/* the control port of vdsrv.py */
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
/* the server lives by the PC's clock, quiet() by the emulator's: what depends on the server is asked, not slept for */
static int counted(const char *rx, long n) { for (int k = 0; k < 1500 && count(rx) < n; k++) quiet(20); return count(rx) >= n; }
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
#define CFG "/disk/System/Settings/videotex.cfg"
#define ROW(i) (42 + 40 * (i) + 20)             /* the services' row i */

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
	snprintf(b, sizeof b, "colours 7\nservice Наша служба\tlocalhost\t%lu\n", pp);
	mv_mkdir("/disk/System/Settings", 0755);
	mv_mkdir("/disk/Pictures", 0755);
	put_file(CFG, b);
	const char *av[] = { "Videotex.mvx", 0 };
	const char *env[] = { "VIDEOTEX_TIME=00:03:10", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Videotex.mvx", av, env, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	check("Videotex.mvx: the services' window", comes(LIST_W, LIST_H), 1);
	shot_win("v1", LIST_W, LIST_H);
	click(200, ROW(4));
	key(40, 0);
	check("Enter: the screen's window", comes(TERM_W, TERM_H), 1);
	check("connected", waits("^conn$") && waits("^page 0$"), 1);
	settled();
	at(TERM_W, TERM_H, 1);
	check("the place in the sketch: 60, 26", (cx - 1) * 1000 + cy - 25, 60026);
	shot_win("v2", TERM_W, TERM_H);

	type("1");
	check("a digit", waits("^key 31$") && waits("^page 1$"), 1);
	settled();
	shot_win("v3", TERM_W, TERM_H);
	key(0x3B, 0);                           /* F2 */
	shot_win("v4", TERM_W, TERM_H);
	key(0x3B, 0);
	shot_win("v5", TERM_W, TERM_H);

	/* the keys */
	key(0x3E, 0);
	check("F5: the page again", waits("^cmd \\*00_$"), 1);
	key(0x4A, 0);
	check("Home: the start", waits("^cmd \\*0_$"), 1);
	key(0x50, 226);
	check("Alt+Left: back", waits("^cmd \\*_$"), 1);
	key(40, 0);
	check("Enter: #", waits("^cmd _$"), 1);
	key(0x20, 225);
	counted("^cmd _$", 2);
	check("the key # of the keyboard: # as well", count("^cmd _$"), 2);
	type("a");
	check("a typed letter", waits("^key 61$"), 1);
	key(4, 225);
	check("Shift+A", waits("^key 41$"), 1);
	key(0x2A, 0);
	check("Backspace: the cursor left", waits("^key 08$"), 1);
	key(0x51, 0);
	check("the arrow down", waits("^key 0a$"), 1);
	key(0x25, 225);
	check("*", waits("^key 2a$"), 1);
	type("7\n");
	check("* 7 Enter: a page asked", waits("^cmd \\*7_$") && waits("^page 7$"), 1);
	settled();

	/* a page by its number */
	key(0x0A, 224);
	check("Ctrl+G: the window", comes(NUM_W, NUM_H), 1);
	type("a\n");
	check("a letter: no page", at(NUM_W, NUM_H, 0), 1);
	key(0x2A, 0);
	type("1");
	shot_win("v6", NUM_W, NUM_H);
	key(40, 0);
	quiet(300);
	check("the number typed: the window gone", at(NUM_W, NUM_H, 0), 0);
	check("asked", waits("^cmd \\*1_$"), 1);
	counted("^page", count("^cmd") + 2);
	settled();

	/* the text, the picture */
	comes(TERM_W, TERM_H);
	key(0x06, 224);
	quiet(300);
	int32_t n = mv_clip_get("text/plain;charset=utf-8", b, sizeof b - 1);
	b[n > 0 && n < (int32_t)sizeof b ? n : 0] = 0;
	check("copied: the signs; not what is hidden", strstr(b, "£ # ← ½ → ↑ — ¼ ‖ ¾ ÷") != 0 && !strstr(b, "answer") && !strstr(b, "never"), 1);
	long k0 = count("^key 5f$");
	mv_clip_put("text/plain;charset=utf-8", "q£\n", 4);
	key(0x19, 224);
	check("pasted: a letter, the pound, a line's end", waits("^key 71$") && waits("^key 23$") && waits("^key 5f$"), 1);
	quiet(300);
	check("its end: one #", count("^key 5f$") - k0, 1);
	long pg = count("^page");
	key(0x4A, 0);
	counted("^page", pg + 1);
	type("1");
	counted("^page", pg + 2);
	settled();
	key(0x16, 224);
	quiet(1500);
	key(40, 0);
	struct mv_stat st = { .size = sizeof st };
	for (int k = 0; k < 500 && !(mv_stat("/disk/Pictures/videotex.png", &st) == 0 && st.bytes > 2000); k++) quiet(20);
	settled();
	check("Ctrl+S, Enter: the picture saved", mv_stat("/disk/Pictures/videotex.png", &st) == 0 && st.bytes > 2000, 1);

	/* the widths, the whole screen */
	comes(TERM_W, TERM_H);
	menu(2, 2);
	check("narrow: the window", comes(NARROW_W, TERM_H), 1);
	settled();
	at(NARROW_W, TERM_H, 1);
	shot_win("v7", NARROW_W, TERM_H);
	check("in the settings", get_file(CFG, b, sizeof b) > 0 && strstr(b, "wide 0\n") != 0 && strstr(b, "service Наша служба\t") != 0, 1);
	menu(2, 1);
	check("wide again", comes(TERM_W, TERM_H), 1);
	settled();
	at(TERM_W, TERM_H, 1);
	shot_win("v9", TERM_W, TERM_H);
	menu(2, 5);
	settled();
	shot_win("v11", TERM_W, TERM_H);
	check("pure colours in the settings, the width as it was", get_file(CFG, b, sizeof b) > 0 && strstr(b, "wide 1\ncolours 2\n") != 0, 1);
	menu(2, 4);
	settled();
	shot_win("v12", TERM_W, TERM_H);
	menu(2, 3);
	settled();
	shot_win("v13", TERM_W, TERM_H);
	key(0x44, 0);
	settled();
	shot("v10", 0, 0, 800, 600);
	key(0x43, 0);
	check("F10: the window back", comes(TERM_W, TERM_H), 1);

	/* lost, again */
	settled();
	ask("close");
	quiet(1000);
	shot("v8", 0, 0, 800, 600);
	key(40, 0);
	counted("^conn$", 2);
	check("«Снова»: connected again", count("^conn$"), 2);
	comes(TERM_W, TERM_H);
	settled();
	key(0x12, 224);
	check("Ctrl+O: the services", comes(LIST_W, LIST_H), 1);
	key(0x14, 224);
	int alive = 1;
	for (int k = 0; k < 300 && (alive = __mv_alive(app)); k++) quiet(10);
	check("Ctrl+Q: the program ended", alive, 0);
	mv_close(ctl);
	__mv_wm_quit(0);
	check("net ends", __mv_net_quit(), 0);
	say("O46VIDEOTEX END %d WRONG\n", bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
