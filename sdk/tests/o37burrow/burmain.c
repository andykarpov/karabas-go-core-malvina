/* О37 o37burrow: «Норка» (Burrow.mvx, sketch o37-burrow.png) in Russian on the fonts' disk with the net task, against
 * tests/o37burrow/bursrv.py on the PC (Gopher, Gemini over TLS), driven through its control port.
 * mode "esp" (the ESP8266, simnet): the start page (b1); a Gopher menu (b2), a text (b3), Backspace back; a search:
 * its question (b4), the TAB in the request; a picture (b5); a file (b6); Gemini: the page (b7), the certificate
 * remembered; a question of the server (10), a redirect (31), a missing page (51: b8); the server's certificate
 * changed: the page asks (b9), nothing sent; «Доверять»: the page, the new one kept; Ctrl+D: a bookmark; Ctrl+Q.
 * mode "zifi" (the ZiFi32 alone): Gopher by mv_net_fetch, a text (z1); a search refused (z2); Gemini refused (z3).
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
	}
}
static void tabs(int n) { for (int k = 0; k < n; k++) key(0x2B, 0); }
#define APP_W 742                       /* the window: 740 x 510 content */
#define APP_H 536
#define DLG_W 422                       /* the question: 420 x 150 */
#define DLG_H 176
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
void settled(void)               /* the program idle: its time not growing for 300 ms */
{
	uint64_t us = ~0ull;
	int still = 0;
	for (int k = 0; k < 600 && still < 3; k++) {
		quiet(100);
		struct mv_task_info ti = { .size = sizeof ti };
		if (mv_task_info(app, &ti)) return;
		still = ti.cpu_us - us < 3000 ? still + 1 : 0;
		us = ti.cpu_us;
	}
}
static void shot(const char *name)            /* cx, cy stay the main window's */
{
	int ax = cx, ay = cy;
	point(790, 590, 0);
	settled();
	int d = win_at(DLG_W, DLG_H);
	if (!d) { cx = ax; cy = ay; }
	say("O37SHOT %s %d %d %d %d\n", name, cx - 1, cy - 25, d ? DLG_W : APP_W, d ? DLG_H : APP_H);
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

int32_t k_init_task(void *arg)
{
	(void)arg;
	char mode[16] = "esp", b[1200], rx[200];
	check("the fs task starts", __mv_fs_start(), 0);
	int32_t fd = mv_open("/disk/mode.txt", MV_O_RDONLY, 0);
	if (fd >= 0) { int32_t n = mv_read(fd, mode, sizeof mode - 1); mv_close(fd); mode[n > 0 ? n : 0] = 0; char *nl = strchr(mode, '\n'); if (nl) *nl = 0; }
	int esp = !strcmp(mode, "esp");
	unsigned long pg = 0, pm = 0, pc = 0;
	fd = mv_open("/disk/ports.txt", MV_O_RDONLY, 0);
	if (fd >= 0) { int32_t n = mv_read(fd, b, sizeof b - 1); mv_close(fd); b[n > 0 ? n : 0] = 0; sscanf(b, "%lu %lu %lu", &pg, &pm, &pc); }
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
	if (esp) {
		check("localhost", mv_net_resolve("localhost", &ip), 0);
		ctl = mv_net_socket(MV_NET_TCP);
		check("the control port", ctl >= 0 && mv_net_connect(ctl, ip, (uint32_t)pc) == 0, 1);
	}
	snprintf(b, sizeof b, "# test\nbookmark gopher://localhost:%lu/\tНаш Gopher\nbookmark gemini://localhost:%lu/\tProject Gemini (тест)\n"
	         "bookmark gopher://gopher.floodgap.com/7/v2/vs\tПоиск Veronica-2\n", pg, pm);
	mv_mkdir("/disk/System/Settings", 0755);
	put_file("/disk/System/Settings/burrow.cfg", b);
	mv_unlink("/disk/System/Settings/burrow.known");
	const char *av[] = { "Burrow.mvx", 0 };
	const char *env[] = { "BURROW_NOW=1798243200", 0 };   /* 2026-12-26: the frames' «знаком с» fixed */
	struct mv_exec x = { sizeof x, "/disk/Programs/Burrow.mvx", av, env, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	int came = 0;
	for (int k = 0; k < 1500 && !(came = win_at(APP_W, APP_H)); k++) quiet(10);
	check("Burrow.mvx: the window", came, 1);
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
	check("gopher: the file asked", upto("^g> /demo.zip$", 1), 1);
	shot("b6");
	/* О38 (sketch o37-burrow2): the pointer over links, the keys as in Lynx, the loading seen, the page kept */
	key(0x50, 226);
	check("Alt+←: the root again", upto("^g> $", 5), 1);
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
	check("↓ ↓ Enter: the second link opened", upto("^g> /news.txt$", 2), 1);
	key(0x50, 0);                           /* ←: back */
	check("←: the root again", upto("^g> $", 6), 1);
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
