/* О65 o65news: «Новости» (News.mvx, sketch o65-news.png) in Russian on the fonts' disk with the net task, against
 * tests/o65news/newssrv.py on the PC, driven through its control port. mode "plain": the list (n1), another by the keys (n2), an
 * article (n3), its end (n4), large (n5), the next ones, saved, copied; no answer: the waiting (n6), «Отмена»; the connection
 * dropped (n7), the server's errors; the topics by the keys (n8), by the mouse; the kept lists; a small window (n9), dark (n10); what
 * the second start remembers. mode "tls": the list and an article over TLS, the session resumed. mode "zifi": the ZiFi32 alone,
 * its own fetch: the list (z1), the article (z2). */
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
#define WIN_W 680
#define WIN_H 490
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
	say("O65SHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static void pic(const char *name) { shot(name, cx - 1, cy - 25, WIN_W, WIN_H); }

/* the control port of newssrv.py */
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

#define SET "/disk/System/Settings/"
static long gets_(void) { return count("^get "); }
static void start(const char *srv, const char *nw)
{
	static char e1[100], e2[40];
	const char *av[] = { "News.mvx", 0 };
	snprintf(e1, sizeof e1, "NEWS_SERVER=%s", srv);
	snprintf(e2, sizeof e2, "NEWS_NOW=%s", nw);
	const char *env[] = { e1, e2, 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/News.mvx", av, env, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	check("News.mvx: its window", comes(WIN_W, WIN_H), 1);
}
static void ends(void)
{
	key(0x14, 224);
	int alive = 1;
	for (int k = 0; k < 500 && (alive = __mv_alive(app)); k++) quiet(10);
	check("Ctrl+Q: the program ended", alive, 0);
}
#define NOW "1798311120"                        /* 2026-12-26 18:52 */

static int z_up(void) { struct mv_net_status s = { .size = sizeof s }; mv_net_status(&s); return (s.joined & 2) != 0; }
int32_t k_init_task(void *arg)
{
	(void)arg;
	static char b[8192], srv[64];
	char mode[8] = "";
	check("the fs task starts", __mv_fs_start(), 0);
	unsigned long ph = 0, pt = 0, pc = 0;
	if (get_file("/disk/ports.txt", b, sizeof b) > 0) sscanf(b, "%lu %lu %lu", &ph, &pt, &pc);
	if (get_file("/disk/mode.txt", b, sizeof b) > 0) sscanf(b, "%7s", mode);
	check("ports.txt", ph && pt && pc, 1);
	check("the net task starts", __mv_net_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	int zifi = !strcmp(mode, "zifi");
	check(zifi ? "ZiFi32 joined" : "ESP8266 joined (simnet)", wait_for(zifi ? z_up : e_up, 20000), 1);
	if (zifi) {                             /* no sockets: no control port, the server's log is looked at by run.sh */
		snprintf(srv, sizeof srv, "http://127.0.0.1:%lu/news.php", ph);
		start(srv, NOW);
		quiet(1500);
		settled();
		at(WIN_W, WIN_H, 1);
		pic("z1");
		key(40, 0);
		quiet(1500);
		settled();
		pic("z2");
		ends();
		goto end;
	}
	uint32_t ip = 0;
	check("localhost", mv_net_resolve("localhost", &ip), 0);
	ctl = mv_net_socket(MV_NET_TCP);
	check("the control port", ctl >= 0 && mv_net_connect(ctl, ip, (uint32_t)pc) == 0, 1);
	mv_mkdir("/disk/System/Settings", 0755);
	mv_mkdir("/disk/Documents", 0755);
	int tls = !strcmp(mode, "tls");
	snprintf(srv, sizeof srv, "%s://localhost:%lu/news.php", tls ? "https" : "http", tls ? pt : ph);
	start(srv, NOW);
	check("the list asked", waits("^get /news.php.t=lf&l=60&p=1&c=top$"), 1);
	settled();
	at(WIN_W, WIN_H, 1);
	if (tls) {
		check("tls: a whole handshake", waits("^tls new$"), 1);
		pic("t1");
		key(40, 0);
		check("tls: an article asked", waits("^get .*&a=1000$"), 1);
		check("tls: the session resumed", waits("^tls resumed$"), 1);
		settled();
		pic("t2");
		ends();
		goto end;
	}
	check("in the middle", (cx - 1) * 1000 + cy - 25, 60047);
	pic("n1");
	check("the list kept, with its time", get_file(SET "news-top.txt", b, sizeof b) > 0 && !strncmp(b, "@" NOW "\n1/3\n1000|2026-12-26 18:40:00|Village", 40), 1);
	key(0x51, 0);
	key(0x51, 0);
	key(0x4D, 0);
	settled();
	pic("n2");
	key(0x4A, 0);
	key(40, 0);
	check("Enter: the article asked", waits("^get /news.php.t=lf&ps=9000x300&p=1&a=1000$"), 1);
	settled();
	pic("n3");
	key(0x4D, 0);
	settled();
	pic("n4");
	key(0x06, 224);
	quiet(300);
	int32_t n = mv_clip_get("text/plain;charset=utf-8", b, sizeof b - 1);
	b[n > 0 && n < (int32_t)sizeof b ? n : 0] = 0;
	check("copied", !strncmp(b, "Village clock runs backwards for a week, nobody complains\nexample.org, 2026-12-26 18:40\n\nThe clock", 90) && strstr(b, "\n* the bell is not affected;\n* a second") != 0, 1);
	key(0x16, 224);
	quiet(1500);
	key(40, 0);
	struct mv_stat st = { .size = sizeof st };
	#define SAVED "/disk/Documents/Village clock runs backwards for a week nobody.txt"
	for (int k = 0; k < 500 && !(mv_stat(SAVED, &st) == 0 && st.bytes == (uint32_t)n); k++) quiet(20);
	check("Ctrl+S, Enter: saved, the same text", mv_stat(SAVED, &st) == 0 ? (long)st.bytes : -1, n);
	settled();
	comes(WIN_W, WIN_H);
	menu(2, 1);                             /* what is off is stepped over: «Крупный шрифт» */
	settled();
	pic("n5");
	check("large in the settings", get_file(SET "news.cfg", b, sizeof b) > 0 && strstr(b, "topic top\nbig 1\nread 1000\n") != 0, 1);
	menu(2, 1);
	key(0x4F, 0);
	check("→: the next one", waits("a=1001$"), 1);
	settled();
	key(0x4E, 0);
	key(0x51, 0);
	settled();
	pic("n11");
	key(0x4F, 0);
	check("→: one more, by the date", waits("a=1002$"), 1);
	settled();
	pic("n12");
	key(0x50, 0);
	counted("a=1001$", 2);
	check("←: back", count("a=1001$"), 2);
	settled();
	key(41, 0);
	settled();
	pic("n13");

	/* no answer */
	ask("keep mode hang");
	long g = gets_();
	key(0x3E, 0);
	counted("^get ", g + 1);
	settled();
	pic("n6");
	uint64_t t = mv_time_us();
	click(130 + 274, 267);
	settled();
	check("«Отмена»: at once", mv_time_us() - t < 6000000, 1);
	pic("n14");
	ask("keep mode drop");
	key(0x3E, 0);
	counted("^get ", g + 2);
	settled();
	pic("n7");
	ask("keep mode error");
	click(678 - 70, 20);
	counted("^get ", g + 3);
	settled();
	pic("n15");
	ask("keep mode ok");
	key(0x3E, 0);
	counted("^get ", g + 4);
	settled();
	pic("n16");

	/* the topics */
	key(0x2B, 0);
	key(0x51, 0);
	check("Tab, ↓: another topic", waits("&c=world$"), 1);
	settled();
	pic("n8");
	click(60, 8 + 24 * 8 + 10);
	check("a click: Sports", waits("&c=sports$"), 1);
	settled();
	g = gets_();
	click(60, 8 + 10);
	settled();
	check("a fresh list: not asked again", gets_(), g);
	click(300, 44 * 3 + 20);
	check("a click on a headline: the article", waits("a=1003$"), 1);
	settled();
	click(180, 23);
	settled();
	pic("n17");

	/* the dark theme, a small window */
	struct mv_look l = { .size = sizeof l };
	mv_look(&l);
	l.dark = 1;
	mv_look_set(&l);
	settled();
	pic("n10");
	key(40, 0);
	counted("a=1003$", 2);
	settled();
	pic("n18");
	key(41, 0);
	l.dark = 0;
	mv_look_set(&l);
	settled();
	ends();

	/* the second start: later, no network */
	ask("keep mode drop");
	g = gets_();
	start(srv, "1798400000");
	counted("^get ", g + 1);
	settled();
	at(WIN_W, WIN_H, 1);
	pic("n9");
	key(40, 0);
	counted("^get ", g + 2);
	settled();
	check("an article dropped: the list, a reason", at(WIN_W, WIN_H, 0), 1);
	ask("keep mode ok");
	click(678 - 70, 20);
	settled();
	check("«Ещё раз»: the same article", count("a=1000$"), 3);
	ends();
end:
	if (ctl >= 0) mv_close(ctl);
	__mv_wm_quit(0);
	check("net ends", __mv_net_quit(), 0);
	say("O65NEWS %s END %d WRONG\n", mode, bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
