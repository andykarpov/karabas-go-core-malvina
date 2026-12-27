/* Н1.6 n16irc: «Чат IRC» (IRC.mvx, sketch n16-irc.png) in Russian on the fonts' disk with the net task and the
 * emulator's ESP8266 (simnet), against tests/n16irc/ircsrv.py on the PC, driven through its control port (ctl: what
 * the program sent, what the server says next). The clock of the lines fixed (IRC_CLOCK=14:07).
 * mode "plain": «Подключение» from irc.cfg (i1); Enter: NICK, USER, PONG, JOIN #karabas,#zx; the talk of a channel
 * with its nicks, another channel's unread, a private one; a line typed (i2), sent; CTCP VERSION answered; the
 * private talk (i3), /me; the connection lost: said, «Переподключение» (i4); Ctrl+N: again, the channels joined
 * again; Ctrl+Q: QUIT sent, the program ended. mode "tls": the same server over TLS (lib tls: the test CA in
 * roots.ta), the nick taken (busy_nick -> busy_nick_), a line both ways (t1). mode "pass" (О43): irc.cfg of another
 * server; the menu «Канал» → #karabas (IRC_HOME: ircsrv.py): «Подключение» filled in, the other's password not (p1); a
 * wrong password: said, no reconnecting (p2); Ctrl+N, the right one: PASS nick:password, kept in irc.cfg; the menu (p3):
 * #zx joined and shown, #karabas shown. Frames against ref/ (n16check.py). */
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
	quiet(60);
}
static void type(const char *t)
{
	for (; *t; t++) {
		char c = *t;
		if (c >= 'a' && c <= 'z') key(c - 'a' + 4, 0);
		else if (c >= '1' && c <= '9') key(c - '1' + 30, 0);
		else if (c == '0') key(39, 0);
		else if (c == ' ') key(44, 0);
		else if (c == '/') key(56, 0);
		else if (c == '.') key(55, 0);
		else if (c == '-') key(45, 0);
		else if (c == '#') key(32, 225);
		else if (c == '_') key(45, 225);
		else if (c == '\n') key(40, 0);
	}
}
#define APP_W 760                       /* the window: 758 x 474 content */
#define APP_H 500
#define DLG_W 402                       /* «Подключение»: 400 x 312 */
#define DLG_H 338
static int win_at(int w, int h)
{
	for (int k = 0; k < 7; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == w && __mv_wm_hw[k].h == h) { cx = __mv_wm_hw[k].x + 1; cy = __mv_wm_hw[k].y + 25; return 1; }
	return 0;
}
static mv_tid_t app;
static void settled(void)               /* the program idle: its time not growing for 300 ms (it wakes every 50 ms: little) */
{
	uint64_t us = ~0ull;
	int still = 0;
	for (int k = 0; k < 100 && still < 3; k++) {
		quiet(100);
		struct mv_task_info ti = { .size = sizeof ti };
		if (mv_task_info(app, &ti)) return;
		still = ti.cpu_us - us < 3000 ? still + 1 : 0;
		us = ti.cpu_us;
	}
}
static void shot(const char *name)
{
	point(790, 590, 0);
	settled();
	int d = win_at(DLG_W, DLG_H);
	if (!d) win_at(APP_W, APP_H);
	say("N16SHOT %s %d %d %d %d\n", name, cx - 1, cy - 25, d ? DLG_W : APP_W, d ? DLG_H : APP_H);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}

static void menu_open(void) { point(223, 12, 1); point(223, 12, 0); quiet(300); }       /* «Канал» in the top bar */
static void menu_pre(int k)             /* its k-th channel of irc.karabas.uk (0..2) */
{
	menu_open();
	int y = 24 + 4 + 4 * 24 + 8 + 24 + 24 * k + 12;
	point(250, y, 1);
	point(250, y, 0);
	quiet(300);
}

/* the control port of ircsrv.py */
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
static int e_up(void) { struct mv_net_status s = { .size = sizeof s }; mv_net_status(&s); return (s.modules & 1) && (s.joined & 1); }
static int wait_for(int (*f)(void), int ms) { for (int k = 0; k < ms / 20; k++) { if (f()) return 1; quiet(20); } return f(); }

int32_t k_init_task(void *arg)
{
	(void)arg;
	char mode[16] = "plain", b[200];
	check("the fs task starts", __mv_fs_start(), 0);
	int32_t fd = mv_open("/disk/mode.txt", MV_O_RDONLY, 0);
	if (fd >= 0) { int32_t n = mv_read(fd, mode, sizeof mode - 1); mv_close(fd); mode[n > 0 ? n : 0] = 0; char *nl = strchr(mode, '\n'); if (nl) *nl = 0; }
	int tls = !strcmp(mode, "tls"), pass = !strcmp(mode, "pass");
	unsigned long pi = 0, pt = 0, pc = 0;
	fd = mv_open("/disk/ports.txt", MV_O_RDONLY, 0);
	if (fd >= 0) { int32_t n = mv_read(fd, b, sizeof b - 1); mv_close(fd); b[n > 0 ? n : 0] = 0; sscanf(b, "%lu %lu %lu", &pi, &pt, &pc); }
	check("ports.txt", pi && pt && pc, 1);
	check("the net task starts", __mv_net_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0); mv_font_open(0, 12, MV_FONT_BOLD);
	mv_font_open(0, 11, 0); mv_font_open(0, 11, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	check("ESP8266 joined (simnet)", wait_for(e_up, 20000), 1);
	uint32_t ip = 0;
	check("localhost", mv_net_resolve("localhost", &ip), 0);
	ctl = mv_net_socket(MV_NET_TCP);
	check("the control port", ctl >= 0 && mv_net_connect(ctl, ip, (uint32_t)pc) == 0, 1);

	snprintf(b, sizeof b, "# test\nserver = localhost\nport = %lu\nnick = %s\nchannels = %s\ntls = %d\n", tls ? pt : pi,
	         tls ? "busy_nick" : "malvina", tls ? "#karabas" : "#karabas #zx", tls);
	if (pass) snprintf(b, sizeof b, "server = other.test\nport = 6697\nnick = guest43\npassword = others\nchannels = #other\ntls = 1\n");
	else if (!tls) strcat(b, "password = pw:43\n");
	put_file("/disk/System/Settings/irc.cfg", b);
	char home[40];
	snprintf(home, sizeof home, "IRC_HOME=localhost:%lu", pi);
	const char *av[] = { "IRC.mvx", 0 };
	const char *env[] = { "IRC_CLOCK=14:07", pass ? "IRC_RECONNECT=1" : "IRC_RECONNECT=30", home, 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/IRC.mvx", av, env, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	int came = 0;
	for (int k = 0; k < 1500 && !(came = win_at(DLG_W, DLG_H)); k++) quiet(10);
	check("IRC.mvx: «Подключение» at the start", came, 1);
	if (pass) {
		menu_pre(0);                    /* #karabas: not connected: the dialog for it */
		check("pass: «Подключение» for the channel", win_at(DLG_W, DLG_H), 1);
		shot("p1");
		win_at(DLG_W, DLG_H);
		click(200, 12 + 36 * 3 + 12);   /* the password's field */
		type("wrong\n");
		check("pass: PASS nick:password", waits("^c1> PASS guest43:wrong$"), 1);
		quiet(4000);
		check("pass: not let in: no reconnecting", count("^c2> "), 0);
		shot("p2");
		key(0x11, 224);                 /* Ctrl+N: the password's field has the focus */
		quiet(400);
		key(0x04, 224);
		type("right1\n");
		check("pass: the right one", waits("^c2> PASS guest43:right1$"), 1);
		check("pass: the menu's channel joined", waits("^c2> JOIN #karabas$"), 1);
		quiet(500);
		fd = mv_open("/disk/System/Settings/irc.cfg", MV_O_RDONLY, 0);
		int32_t n = fd >= 0 ? mv_read(fd, b, sizeof b - 1) : 0;
		mv_close(fd);
		b[n > 0 ? n : 0] = 0;
		check("pass: kept in irc.cfg", strstr(b, "\nserver = localhost\n") && strstr(b, "\npassword = right1\n"), 1);
		menu_open();
		settled();
		say("N16SHOT p3 190 24 250 230\nEMU SHOTS 1 p3\n");
		quiet(400);
		key(0x29, 0);                   /* Esc */
		quiet(200);
		menu_pre(2);
		check("pass: #zx of the menu joined", waits("^c2> JOIN #zx$"), 1);
		quiet(300);
		type("in zx\n");
		check("pass: and shown", waits("^c2> PRIVMSG #zx :in zx$"), 1);
		menu_pre(0);
		type("in karabas\n");
		check("pass: #karabas, joined already: shown", waits("^c2> PRIVMSG #karabas :in karabas$"), 1);
		check("pass: not joined twice", count("^c2> JOIN #karabas"), 1);
		goto quit;
	}
	if (!tls) shot("i1");
	key(40, 0);                             /* Enter: «Подключить» */
	if (tls) {
		check("tls: 433: NICK busy_nick_", waits("^c1> NICK busy_nick_$"), 1);
		check("tls: the channel joined", waits("^c1> JOIN #karabas$"), 1);
		check("tls: PONG", waits("^c1> PONG :tok1$"), 1);
		quiet(300);
		type("tls ok\n");
		check("tls: a line typed came", waits("^c1> PRIVMSG #karabas :tls ok$"), 1);
		ask("send :andyk!a@b PRIVMSG #karabas :по TLS всё видно, ответ дошёл");   /* after ours: the order fixed */
		shot("t1");
		goto quit;
	}
	check("plain: PASS nick:password (a : in it)", waits("^c1> PASS malvina:pw:43$"), 1);
	check("plain: NICK, USER", waits("^c1> USER malvina 0 \\* :Malvina IRC$") && count("^c1> NICK malvina$") == 1, 1);
	check("plain: PONG", waits("^c1> PONG :tok1$"), 1);
	check("plain: the channels joined at once", waits("^c1> JOIN #karabas,#zx$"), 1);
	quiet(300);
	/* the talk of the sketch */
	static const char *const lines[] = {
		":andyk!a@b PRIVMSG #karabas :Malvina уже ходит в сеть: ping, wget, telnet",
		":zxbit!a@b PRIVMSG #karabas :а IRC?",
		":andyk!a@b PRIVMSG #karabas :вот он, в окне :)",
		":newbie!a@b JOIN :#karabas",
		":newbie!a@b PRIVMSG #karabas :привет всем! https://karabas.uk/ — новая прошивка? Как её прошить, если в меню нет пункта про обновление, а SD-карта старая?",
		":zxbit!a@b PRIVMSG #karabas :да, 26121301",
		":zxbit!a@b PRIVMSG #zx :первое",
		":zxbit!a@b PRIVMSG #zx :\001ACTION машет\001",
		":speccy48!a@b PRIVMSG #zx :третье",
		":zxbit!a@b PRIVMSG malvina :привет, а telnet в Malvina есть?",
		":andyk!a@b MODE #karabas +v newbie",
	};
	for (unsigned k = 0; k < sizeof lines / sizeof lines[0]; k++) ask("send %s", lines[k]);
	quiet(300);
	type("hello from malvina");
	shot("i2");
	type("\n");
	check("a line typed: PRIVMSG to the channel", waits("^c1> PRIVMSG #karabas :hello from malvina$"), 1);
	ask("send :zxbit!a@b PRIVMSG malvina :\001VERSION\001");
	check("CTCP VERSION answered", waits("^c1> NOTICE zxbit :\001VERSION Malvina IRC"), 1);
	click(80, 8 + 3 * 24 + 11);             /* the side list's 4th row: zxbit */
	type("/me waves\n");
	check("/me in the private talk", waits("^c1> PRIVMSG zxbit :\001ACTION waves\001$"), 1);
	ask("send :zxbit!a@b PRIVMSG malvina :отлично, попробую на BBS");
	quiet(300);
	shot("i3");
	click(80, 8 + 11);                      /* the server's talk */
	ask("close");
	quiet(1500);
	shot("i4");
	check("lost: not again before 30 s", count("^c2> "), 0);
	key(0x11, 224);                         /* Ctrl+N: «Подключить» now */
	check("again: NICK, USER", waits("^c2> USER malvina "), 1);
	check("again: the channels joined again", waits("^c2> JOIN #karabas,#zx$"), 1);
	quiet(500);
	click(80, 8 + 24 + 11);                 /* #karabas */
	shot("i5");
	for (int k = 1; k <= 30; k++) ask("send :zxbit!a@b PRIVMSG #karabas :строка %d", k);
	quiet(300);
	key(0x4B, 0);                           /* PgUp: the mark «ниже новые строки» */
	shot("i6");
quit:
	key(0x14, 224);                         /* Ctrl+Q */
	check("Ctrl+Q: QUIT sent", waits(tls ? "^c1> QUIT :Malvina IRC$" : "^c2> QUIT :Malvina IRC$"), 1);
	int alive = 1;
	for (int k = 0; k < 300 && (alive = __mv_alive(app)); k++) quiet(10);
	check("Ctrl+Q: the program ended", alive, 0);
	mv_close(ctl);
	__mv_wm_quit(0);
	check("net ends", __mv_net_quit(), 0);
	say("N16IRC %s END %d WRONG\n", mode, bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
