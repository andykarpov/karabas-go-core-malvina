/* О72 o72telega: «Телега» (Telega.mvx, sketch o72-telegram.png) in Russian on the fonts' disk with the net task, against the gateway
 * itself with a made-up Telegram (telsrv.py), driven through its control port. mode "plain": the pairing page (p1), a wrong code (p2), the
 * chats (c1), a talk (c2), a line sent and read (c3, c4), a group from its new messages (c5), its end, the older ones (c6), an answer (c7),
 * a long text in parts, a refusal (c8), a channel (c9), the search (c10), no gateway (c11) and a message that went once, another epoch,
 * no sign-in (c12), dark (c13), a small window (c14), the second start, the machine forgotten (c15). mode "zifi": the ZiFi32 alone. */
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
#define WIN_W 768
#define WIN_H 516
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

/* the control port of telsrv.py */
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
static void start(void)
{
	const char *av[] = { "Telega.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Telega.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	check("Telega.mvx: its window", comes(WIN_W, WIN_H), 1);
}
static void ends(void)
{
	key(0x14, 224);
	int alive = 1;
	for (int k = 0; k < 500 && (alive = __mv_alive(app)); k++) quiet(10);
	check("Ctrl+Q: the program ended", alive, 0);
}
static void digits(const char *s) { for (; *s; s++) key(*s == '0' ? 0x27 : 0x1E + *s - '1', 0); }
static void paste(const char *s) { mv_clip_put("text/plain;charset=utf-8", s, (uint32_t)strlen(s)); key(0x19, 224); }
static void after(void) { long n = count("^get /g/s"); counted("^get /g/s", n + 2); settled(); }       /* what the gateway knows is on the screen */
static int z_up(void) { struct mv_net_status s = { .size = sizeof s }; mv_net_status(&s); return (s.joined & 2) != 0; }
static void put_file(const char *p, const char *s)
{
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, s, (uint32_t)strlen(s)); mv_close(fd); }
}
#define SIDE 214
#define FILE_Y 317                      /* a file over the last message */
#define LAST_Y 385                      /* a file as the last one */
static int exists(const char *p) { struct mv_stat st = { .size = sizeof st }; return mv_stat(p, &st) == 0; }
static long right(const char *p)                /* fake.py's file: its bytes, -1 spoilt */
{
	static uint8_t q[1000];
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), k;
	long n = 0;
	while (fd >= 0 && (k = mv_read(fd, q, sizeof q)) > 0) for (int i = 0; i < k; i++, n++) if (q[i] != ((n / 4096 * 4096 + n % 4096) & 255)) { mv_close(fd); return -1; }
	if (fd >= 0) mv_close(fd);
	return n;
}
#define ROW(n) (40 + 44 * (n) + 20)
int32_t k_init_task(void *arg)
{
	(void)arg;
	static char b[8192];
	char mode[8] = "", code[12] = "";
	check("the fs task starts", __mv_fs_start(), 0);
	unsigned long ph = 0, pc = 0;
	if (get_file("/disk/ports.txt", b, sizeof b) > 0) sscanf(b, "%lu %lu %11s", &ph, &pc, code);
	if (get_file("/disk/mode.txt", b, sizeof b) > 0) sscanf(b, "%7s", mode);
	check("ports.txt", ph && pc && strlen(code) == 8, 1);
	check("the net task starts", __mv_net_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	int zifi = !strcmp(mode, "zifi");
	check(zifi ? "ZiFi32 joined" : "ESP8266 joined (simnet)", wait_for(zifi ? z_up : e_up, 20000), 1);
	mv_mkdir("/disk/System/Settings", 0755);
	snprintf(b, sizeof b, "# x\nzoom 100\ngateway http://127.0.0.1:%lu\n", ph);
	put_file(SET "burrow.cfg", b);
	if (zifi) {                             /* no sockets: no control port, the server's log is looked at by run.sh */
		start();
		quiet(300);
		digits(code);
		key(40, 0);
		quiet(6000);
		click(100, ROW(1));
		quiet(5000);
		key(0x12, 0);
		key(0x0E, 0);
		key(40, 0);
		quiet(8000);
		at(WIN_W, WIN_H, 1);
		pic("z1");
		click(100, ROW(0));                     /* a photo, a file through it; none can be sent */
		quiet(4000);
		key(0x4D, 224);
		quiet(8000);
		pic("z2");
		click(300, LAST_Y);
		for (int k = 0; k < 1500 && !exists("/sd2/Downloads/gerbers.zip"); k++) quiet(20);
		check("a file through the ZiFi32", right("/sd2/Downloads/gerbers.zip"), 421888);
		quiet(9000);
		click(SIDE + 27, 440);
		quiet(500);
		shot("z3", 0, 26, 800, 574);
		key(40, 0);
		quiet(300);
		ends();
		goto end;
	}
	uint32_t ip = 0;
	check("localhost", mv_net_resolve("localhost", &ip), 0);
	ctl = mv_net_socket(MV_NET_TCP);
	check("the control port", ctl >= 0 && mv_net_connect(ctl, ip, (uint32_t)pc) == 0, 1);

	/* the code */
	start();
	check("in the middle", (cx - 1) * 1000 + cy - 25, 16034);
	pic("p1");
	digits(code[0] == '1' ? "20000000" : "10000000");
	key(40, 0);
	check("a wrong code", waits("^get /g/pair .*TG code"), 1);
	settled();
	pic("p2");
	digits(code);
	key(40, 0);
	check("the right one", waits("^get /g/pair .*TG token"), 1);
	check("the chats asked", waits("^get /g/s a=0 c= -> TG ok"), 1);
	after();
	pic("c1");
	check("the key kept", get_file(SET "telega.cfg", b, sizeof b) > 0 && strstr(b, "\ngateway http://127.0.0.1:18059\nkey ") != 0, 1);

	/* a talk */
	click(100, ROW(1));
	check("a click: its messages asked", waits("^get /g/h c=5000000001 n=20 "), 1);
	after();
	pic("c2");
	check("nothing unread: not told as read", count("^get /g/r"), 0);
	paste("Хорошо, до вечера");
	quiet(100);
	key(40, 0);
	check("sent", waits("^get /g/m .*TG sent"), 1);
	after();
	pic("c3");
	check("as it was typed", !strcmp(ask("last alice"), "17 0 Хорошо, до вечера"), 1);
	ask("read alice");
	ask("say alice Алиса До встречи!");
	ask("say boris Борис Когда зайдёшь?");
	after();
	pic("c4");
	check("shown: told as read", waits("^get /g/r c=5000000001 "), 1);

	/* a group: new messages, the older ones, an answer */
	key(0x4E, 224);
	check("Ctrl+PgDn: the next chat, read at once", waits("^get /g/r c=-1009876543210 "), 1);
	after();
	click(100, ROW(0));
	check("the group's messages asked", waits("^get /g/h c=-1001234567890 n=20 "), 1);
	after();
	pic("c5");
	for (int k = 0; k < 4; k++) key(0x4B, 0);
	check("up: the older ones asked", waits("^get /g/h b=[0-9]* c=-1001234567890 n=30 "), 1);
	after();
	pic("c6");
	for (int k = 0; k < 30; k++) key(0x4B, 0);
	after();
	for (int k = 0; k < 30; k++) key(0x4B, 0);
	after();
	pic("c16");
	key(0x4D, 224);
	check("the end: told as read", waits("^get /g/r c=-1001234567890 "), 1);
	for (int k = 0; k < 3; k++) key(0x52, 224);
	after();
	pic("c7");
	paste("Красиво");
	key(40, 0);
	counted("^get /g/m .*TG sent", 2);
	check("an answer to it", atol(ask("last club") + 2) > 0 && strstr(ans, " Красиво") != 0, 1);
	after();
	pic("c17");

	/* the photo, the file: to SD2, stopped half way, once more; what does not come */
	check("the photo asked once", count("^get /g/p .*TG data"), 1);
	click(300, 250);
	check("a click on it: the big one", waits("^get /g/p b=1 .*TG data"), 1);
	for (int k = 0; k < 500 && get_file("/ram/telega/172.png", b, 9) != 8; k++) quiet(20);
	check("  for the Viewer", !memcmp(b, "\x89PNG", 4), 1);
	for (int k = 0; k < 300 && at(WIN_W, WIN_H, 0) && !__mv_wm_hw[1].w; k++) quiet(20);
	quiet(9000);
	shot("f1", 0, 26, 800, 574);
	key(0x29, 0);
	quiet(500);
	at(WIN_W, WIN_H, 1);
	settled();
	ask("mode slow");
	click(300, FILE_Y);
	check("the file asked", waits("^get /g/f "), 1);
	quiet(1500);
	settled();
	pic("f2");
	check("  not under its name yet", exists("/sd2/Downloads/gerbers.zip"), 0);
	click(300, FILE_Y);
	ask("mode ok");
	after();
	check("a click stopped it: nothing left", exists("/sd2/Downloads/telega.part") + exists("/sd2/Downloads/gerbers.zip"), 0);
	pic("f3");
	for (int k = 0; k < 2; k++) {
		ask("file club 5000 ../Settings/te:le.cfg");
		after();
		click(300, LAST_Y);
		counted("^get /g/f ", 2 + k);
		after();
	}
	pic("f4");
	check("another's path is only a name", exists("/sd2/Downloads/___Settings_te_le.cfg") + exists("/sd2/Downloads/___Settings_te_le (2).cfg") * 10, 11);
	check("  whole", right("/sd2/Downloads/___Settings_te_le.cfg"), 5000);
	check("  not out of the folder", exists("/sd2/Settings"), 0);

	/* «+» */
	click(SIDE + 27, 440);
	quiet(500);
	key(0x51, 0);                           /* under Downloads */
	quiet(300);
	key(40, 0);
	check("a file sent", waits("^get /g/u .*TG sent"), 1);
	after();
	check("  whole, under its name", !strcmp(ask("up"), "100000 whole Схема платы.bin"), 1);
	pic("f6");
	ask("mode lost");
	click(SIDE + 27, 440);
	quiet(500);
	key(0x51, 0);
	quiet(300);
	key(40, 0);
	counted("^get /g/u .*TG sent", 3);
	ask("mode ok");
	counted("^get /g/u .*TG sent", 4);
	after();
	check("the answer lost: asked if it went, sent once", atol(ask("sent")), 2);

	/* long, refused, a channel */
	char *p = b;
	for (int k = 0; k < 100; k++) p += sprintf(p, "слово%d ", k);
	p[-1] = 0;
	paste(b);
	quiet(200);
	key(40, 0);
	counted("^get /g/m .*TG sent", 3);
	check("a long text in parts", count("^get /g/m .* n=3 "), 3);
	check("  whole", atol(ask("last club")), 789);
	paste("flood");
	key(40, 0);
	check("refused", waits("^get /g/m .*TG wait"), 1);
	after();
	pic("c8");
	key(0x15, 224);
	counted("^get /g/m .*TG wait", 2);
	check("Ctrl+R: once more, not by itself", count("^get /g/m .*TG wait"), 2);
	settled();
	menu(2, 2);
	settled();
	pic("c18");
	key(0x04, 224);
	key(0x4C, 0);
	click(100, ROW(5));
	settled();
	click(100, ROW(3));
	check("the channel", waits("^get /g/h c=-1009876543210 "), 1);
	after();
	pic("c9");
	key(0x09, 224);
	paste("клу");
	settled();
	pic("c10");
	key(40, 0);
	counted("^get /g/h c=-1001234567890 n=20 ", 2);
	check("Enter: the chat found", count("^get /g/h c=-1001234567890 n=20 "), 2);
	key(0x29, 0);
	click(100, ROW(2));
	after();

	/* the network goes, comes */
	ask("mode drop");
	paste("Связь");
	key(40, 0);
	counted("^drop /g/m", 4);
	settled();
	pic("c11");
	ask("mode ok");
	counted("^get /g/m .*TG sent", 4);
	check("the gateway is back: sent", !strcmp(ask("last alice"), "5 0 Связь"), 1);
	after();
	ask("mode lost");
	paste("Один раз");
	key(40, 0);
	counted("^get /g/m .*TG sent", 6);
	ask("mode ok");
	after();
	check("answers lost: sent once", !strcmp(ask("last alice"), "8 0 Один раз") && atol(ask("same alice")) == 1, 1);
	long n = count("^get /g/h c=5000000001 ");
	ask("anew");
	counted("^get /g/h c=5000000001 ", n + 1);
	after();
	check("the gateway anew: all asked again", count("^get /g/s a=0 "), 2);
	ask("mode code");
	check("not signed in", waits("^get /g/s .*TG login"), 1);
	settled();
	pic("c12");
	ask("mode ok");
	after();

	/* dark, small */
	struct mv_look l = { .size = sizeof l };
	mv_look(&l);
	l.dark = 1;
	mv_look_set(&l);
	settled();
	pic("c13");
	key(0x52, 224);
	settled();
	pic("c19");
	l.dark = 0;
	mv_look_set(&l);
	settled();
	int x = cx + 766, y = cy + 490;
	point(x, y, 0);
	point(x, y, 1);
	point(x - 100, y - 80, 1);
	point(x - 100, y - 80, 0);
	quiet(500);
	shot("c14", 0, 26, 800, 574);
	ends();

	/* the second start */
	n = count("^get /g/h c=5000000001 ");
	start();
	check("the second start: the same chat", counted("^get /g/h c=5000000001 ", n + 1), 1);
	check("  no code asked", count("^get /g/pair"), 2);
	after();
	ask("forget");
	check("the machine forgotten", waits("^get /g/s .*TG token"), 1);
	settled();
	pic("c15");
	ask("mode off");
	digits("12345678");
	key(40, 0);
	quiet(1000);
	settled();
	pic("p3");
	ask("mode ok");
	check("  its key too", get_file(SET "telega.cfg", b, sizeof b) > 0 && strstr(b, "\nkey \n") != 0, 1);
	strcpy(code, ask("code"));
	key(0x04, 224);
	digits(code);
	key(40, 0);
	counted("^get /g/pair .*TG token", 2);
	after();

	/* «Другой шлюз…» while the one here is silent */
	strcpy(code, ask("code"));
	ask("mode hang");
	check("a question without an answer", waits("^hang"), 1);
	menu(0, 0);
	quiet(300);
	uint64_t t0 = mv_time_us();
	digits(code);
	key(40, 0);
	check("another gateway: asked at once", counted("^get /g/pair .*TG token", 3), 1);
	check("  in seconds", mv_time_us() - t0 < 15000000, 1);
	ask("mode ok");
	after();
	ends();
end:
	if (ctl >= 0) mv_close(ctl);
	__mv_wm_quit(0);
	check("net ends", __mv_net_quit(), 0);
	say("O72TELEGA %s END %d WRONG\n", mode, bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
