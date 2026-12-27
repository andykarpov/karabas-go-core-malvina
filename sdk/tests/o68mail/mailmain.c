/* О68 o68mail: «Почта» (Mail.mvx, sketch o68-mail.png) in Russian on the fonts' disk with the net task and SD2, against mailsrv.py on the PC
 * at localhost, over TLS (the test CA's roots). mode "ok": the list, a letter, an answer sent (what came: run.sh), a letter with files, one of
 * them opened by View, HTML, the older letters, marks, the trash, a new letter found, an address refused, the dark theme, a small window.
 * "login": the dialog, a wrong password, the right one. "drop": the connection ends in the middle, comes again. "lost": SMTP ends after the
 * letter. "name": the certificate of another name. "zifi": the ZiFi32 alone. */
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
#define WIN_W 760
#define WIN_H 500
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
/* the frames show the minute of the last look at the server: its next one is not near a minute's end */
static void till(uint32_t s)
{
	say("EMU at %lu s, till %lu\n", (unsigned long)(mv_time_us() / 1000000), (unsigned long)s);
	while (mv_time_us() < (uint64_t)s * 1000000) quiet(100);
}
static uint32_t stack, mem;                     /* the most seen: the net task's, the program's */
static void net_idle(void)                      /* no job of the program for 400 ms */
{
	int still = 0;
	for (int k = 0; k < 3000 && still < 4; k++) {
		uint32_t id[64];
		int on = 0, n = mv_task_list(id, 64);
		quiet(100);
		for (int t = 0; t < n && t < 64; t++) {
			struct mv_task_info ti = { .size = sizeof ti };
			if (mv_task_info((mv_tid_t)id[t], &ti)) continue;
			if ((mv_tid_t)id[t] == app && ti.mem_bytes > mem) mem = ti.mem_bytes;
			if (strcmp(ti.name, "mail net")) continue;
			on = 1;
			if (ti.stack_used > stack) stack = ti.stack_used;
		}
		still = on ? 0 : still + 1;
	}
}
static void shot(const char *name, int x, int y, int w, int h)
{
	point(790, 590, 0);
	net_idle();
	settled();
	net_idle();
	settled();
	say("O68SHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static void pic(const char *name) { shot(name, cx - 1, cy - 25, WIN_W, WIN_H); }


static int j_up(int m) { struct mv_net_status s = { .size = sizeof s }; mv_net_status(&s); return (s.joined >> m & 1) != 0; }
static long bytes(const char *p) { struct mv_stat st = { .size = sizeof st }; return mv_stat(p, &st) == 0 ? (long)st.bytes : -1; }
static int file_comes(const char *p, long n, int ms) { for (int k = 0; k < ms / 50 && bytes(p) != n; k++) quiet(50); return bytes(p) == n; }
static void type(const char *s)
{
	static const struct { char c; uint8_t k, sh; } o[] = { { ' ', 0x2C, 0 }, { '.', 0x37, 0 }, { '@', 0x1F, 1 }, { '"', 0x34, 1 }, { '\\', 0x31, 0 }, { '?', 0x38, 1 }, { ',', 0x36, 0 } };
	for (; *s; s++) {
		if (*s >= 'a' && *s <= 'z') key(4 + *s - 'a', 0);
		else if (*s >= 'A' && *s <= 'Z') key(4 + *s - 'A', 225);
		else if (*s == '0') key(0x27, 0);
		else if (*s >= '1' && *s <= '9') key(0x1E + *s - '1', 0);
		else for (unsigned k = 0; k < sizeof o / sizeof *o; k++) if (o[k].c == *s) key(o[k].k, o[k].sh ? 225 : 0);
	}
}
#define ENTER 40
#define ESC 41
#define TAB 0x2B
#define DOWN 0x51
#define UP 0x52
#define HOME 0x4A
#define END 0x4D
#define CTRL 224
#define ON "/sd2/malvina/Mail/"
static void row(int k) { click(300, 23 * k + 11); quiet(300); net_idle(); }     /* a letter of the list */
static void comp(const char *name) { shot(name, cx - 1, cy - 25, 600, 420); }
static int sent(const char *to, const char *subj, const char *text)            /* a new letter written and sent */
{
	key(0x11, CTRL);
	int c = comes(600, 420);
	quiet(300);
	type(to);
	key(ENTER, 0);
	type(subj);
	key(ENTER, 0);
	type(text);
	return c;
}
int32_t k_init_task(void *arg)
{
	(void)arg;
	char mode[8] = "", b[100], ports[3][8] = { "", "", "" };
	check("the fs task starts", __mv_fs_start(), 0);
	int32_t fd = mv_open("/disk/mode.txt", MV_O_RDONLY, 0), n = mv_read(fd, b, 99);
	mv_close(fd);
	b[n > 0 ? n : 0] = 0;
	sscanf(b, "%7s %7s %7s %7s", mode, ports[0], ports[1], ports[2]);
	int zifi = !strcmp(mode, "zifi");
	check("the net task starts", __mv_net_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	int up = 0;
	for (int k = 0; k < 1000 && !(up = j_up(zifi)); k++) quiet(20);
	check("the module joined", up, 1);
	const char *av[] = { "Mail.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Mail.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	check("Mail.mvx: its window", comes(WIN_W, WIN_H), 1);
	int mx = cx, my = cy;
	quiet(1000);
	if (zifi) { pic("z1"); goto close; }
	if (!strcmp(mode, "name")) { pic("n1"); goto close; }
	if (!strcmp(mode, "ask")) {             /* the password was not remembered: asked, and not remembered now */
		check("the dialog", comes(460, 398), 1);
		say("O68SHOT x1 0 0 800 600\nEMU SHOTS 1 x1\n");
		quiet(400);
		type("secret \"1\\");
		key(ENTER, 0);
		quiet(1000);
		comes(WIN_W, WIN_H);
		pic("a1");
		goto close;
	}
	if (!strcmp(mode, "login")) {
		check("the dialog", comes(460, 290), 1);
		shot("c1", cx - 1, cy - 25, 460, 290);
		type("malina@example.org");
		key(TAB, 0);
		type("abc");
		key(ENTER, 0);                  /* nobody chose Gmail: the servers are asked for */
		check("another service", comes(460, 398), 1);
		quiet(300);
		shot("c3", cx - 1, cy - 25, 460, 398);
		key(ESC, 0);
		quiet(500);
		comes(WIN_W, WIN_H);
		key(0x11, CTRL);                /* no mailbox: no letter */
		quiet(300);
		check("no letter without a mailbox", at(600, 420, 0), 0);
		point(112, 12, 1);              /* File, Mailbox */
		point(112, 12, 0);
		quiet(300);
		key(DOWN, 0);
		say("O68SHOT x7 0 0 800 600\nEMU SHOTS 1 x7\n");
		quiet(400);
		key(ENTER, 0);
		check("the dialog again", comes(460, 290), 1);
		quiet(300);
		type("malina@ya.ru");
		key(TAB, 0);
		type("abc");
		shot("c2", cx - 1, cy - 25, 460, 290);      /* the service by the address */
		key(TAB, 225);
		key(TAB, 225);
		key(0x2C, 0);                   /* another service: the last one */
		quiet(300);
		key(UP, 0);
		say("O68SHOT x4 0 0 800 600\nEMU SHOTS 1 x4\n");
		quiet(400);
		key(ENTER, 0);
		check("the dialog with the servers", comes(460, 398), 1);
		quiet(300);
		click(250, 60);
		key(0x04, CTRL);
		type("malina@example.org");
		key(TAB, 0);
		type("localhost");
		key(TAB, 0);
		key(0x04, CTRL);
		type(ports[0]);
		key(TAB, 0);
		type("localhost");
		key(TAB, 0);
		key(0x04, CTRL);
		type(ports[1]);
		key(TAB, 0);
		type("malina");
		say("O68SHOT x1 %d %d 460 398\nEMU SHOTS 1 x1\n", cx - 1, cy - 25);    /* the ports are never the same */
		quiet(400);
		key(ENTER, 0);
		quiet(1000);
		net_idle();
		check("refused: the dialog again", comes(460, 398), 1);
		quiet(500);
		say("O68SHOT x2 %d %d 460 398\nEMU SHOTS 1 x2\n", cx - 1, cy - 25);
		quiet(400);
		key(0x04, CTRL);
		type("secret \"1\\");
		key(ENTER, 0);
		quiet(1000);
		comes(WIN_W, WIN_H);
		pic("c5");
		check("a letter's window", sent("maria@example.org, pavel@example.org", "File", "Here"), 1);
		click(14 + 65, 394 - 27);       /* a file attached: /disk/mode.txt */
		quiet(1500);
		key(END, 0);
		key(ENTER, 0);
		quiet(500);
		comes(600, 420);
		say("O68SHOT x5 0 0 800 600\nEMU SHOTS 1 x5\n");
		quiet(400);
		key(ENTER, CTRL);
		quiet(1000);
		net_idle();
		check("sent: the window closed", at(600, 420, 0), 0);
		comes(WIN_W, WIN_H);
		pic("c6");
		goto close;
	}
	if (!strcmp(mode, "drop")) {
		net_idle();
		row(3);
		pic("d1");
		check("a letter's window", sent("maria@example.org", "Hi", "By STARTTLS"), 1);
		key(ENTER, CTRL);
		quiet(1000);
		net_idle();
		check("sent: the window closed", at(600, 420, 0), 0);
		comes(WIN_W, WIN_H);
		goto close;
	}
	if (!strcmp(mode, "lost")) {
		net_idle();
		check("a letter's window", sent("maria@example.org", "Hi", "Hello"), 1);
		key(ENTER, CTRL);
		quiet(1000);
		shot("l1", mx - 1, my - 25, WIN_W, WIN_H);
		key(ENTER, 0);
		quiet(300);
		key(0x1A, CTRL);
		quiet(300);
		key(ENTER, 0);                  /* not sent: closed */
		quiet(500);
		comes(WIN_W, WIN_H);
		goto close;
	}
	pic("m1");
	row(3);
	pic("m2");
	key(0x15, CTRL);                        /* an answer */
	check("the answer's window", comes(600, 420), 1);
	quiet(300);
	type("I have the book.");
	key(ENTER, 0);
	type("Bye");
	comp("m3");
	key(ENTER, CTRL);
	quiet(1000);
	net_idle();
	comes(WIN_W, WIN_H);
	pic("m4");
	row(1);
	pic("m5");
	click(150 + 608 - 28 - 160, 474 - 24 - 102 + 4 + 13);                /* its first file: opened */
	quiet(500);
	net_idle();
	check("the picture: in /ram", bytes("/ram/mail/Проезд.png") > 60, 1);
	quiet(3000);
	say("O68SHOT x3 0 0 800 600\nEMU SHOTS 1 x3\n");
	quiet(400);
	key(0x1A, CTRL);                        /* View closed */
	quiet(1500);
	comes(WIN_W, WIN_H);
	click(150 + 608 - 28 - 160, 474 - 24 - 102 + 4 + 13);                /* and again: over the first one */
	quiet(500);
	net_idle();
	quiet(3000);
	say("O68SHOT x6 0 0 800 600\nEMU SHOTS 1 x6\n");
	quiet(400);
	key(0x1A, CTRL);
	quiet(1500);
	comes(WIN_W, WIN_H);
	click(150 + 608 - 28 - 50, 474 - 24 - 102 + 34 + 13);                /* the second one: to SD2 */
	quiet(500);
	net_idle();
	pic("m6");
	row(2);
	pic("m7");                              /* HTML */
	point(cx + 150 + 14 + 60, cy + 173 + 51 + 38, 0);                   /* a link's address in the foot */
	quiet(400);
	say("O68SHOT m8 %d %d %d %d\nEMU SHOTS 1 m8\n", cx - 1, cy - 25, WIN_W, WIN_H);
	quiet(400);
	click(150 + 14 + 60, 173 + 51 + 38);    /* and Burrow opened by it */
	mv_tid_t bur = 0;
	for (int k = 0; k < 100 && !bur; k++) {
		uint32_t id[64];
		int c = mv_task_list(id, 64);
		quiet(50);
		for (int t = 0; t < c && t < 64; t++) {
			struct mv_task_info ti = { .size = sizeof ti };
			if (!mv_task_info((mv_tid_t)id[t], &ti) && ti.process == ti.id && strstr(ti.name, "Burrow")) bur = (mv_tid_t)ti.id;
		}
	}
	check("a link: Burrow started", bur != 0, 1);
	quiet(3000);
	say("O68SHOT x8 0 0 800 600\nEMU SHOTS 1 x8\n");
	quiet(400);
	if (bur) mv_task_kill(bur);
	quiet(1000);
	comes(WIN_W, WIN_H);
	click(300, 23 * 2 + 11);
	row(4);
	key(0x0B, CTRL);                        /* both kinds: HTML */
	quiet(500);
	pic("m9");
	click(150 + 608 - 28 - 50, 474 - 24 - 42 + 4 + 13);
	check("a file to SD2", file_comes(ON "Счёт.bin", 50001, 60000), 1);
	key(0x0B, CTRL);
	quiet(500);
	row(5);
	key(0x18, CTRL);                        /* not read */
	quiet(300);
	net_idle();
	key(0x4C, 0);                           /* to the trash; the next one opened */
	quiet(1000);
	pic("m10");
	for (int k = 0; k < 4; k++) { key(END, 0); quiet(700); net_idle(); }
	pic("m11");                             /* the oldest */
	key(HOME, 0);
	quiet(500);
	net_idle();
	uint64_t t0 = mv_time_us();
	settled();
	say("EMU the long letter laid out: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	net_idle();
	till(125);
	key(0x3E, 0);                           /* F5: a new letter, the first one gone */
	quiet(1000);
	pic("m12");
	click(60, 62 + 24 * 4 + 12);            /* the trash */
	quiet(1000);
	net_idle();
	row(0);
	key(0x4C, 0);
	quiet(500);
	shot("m13", mx - 1, my - 25, WIN_W, WIN_H);     /* asked */
	key(ENTER, 0);
	quiet(1000);
	comes(WIN_W, WIN_H);
	pic("m14");
	check("a letter's window", sent("nobody@example.org", "Hi", "Hello"), 1);
	key(ENTER, CTRL);
	quiet(1000);
	shot("m15", mx - 1, my - 25, WIN_W, WIN_H);     /* refused */
	key(ENTER, 0);
	quiet(300);
	key(0x1A, CTRL);
	quiet(500);
	key(ENTER, 0);
	quiet(500);
	comes(WIN_W, WIN_H);
	till(185);
	click(60, 62 + 12);                     /* the inbox */
	quiet(1000);
	net_idle();
	row(1);
	struct mv_look l = { .size = sizeof l };
	mv_look(&l);
	l.dark = 1;
	mv_look_set(&l);
	quiet(500);
	pic("m16");
	point(cx + WIN_W - 2, cy + WIN_H - 26, 1);                            /* made small by its corner */
	point(cx + 640, cy + 380, 1);
	point(cx + 640, cy + 380, 0);
	quiet(1000);
	shot("m17", mx - 1, my - 25, WIN_W, WIN_H);
close:
	say("EMU the net task's stack %lu, the program's memory %lu\n", (unsigned long)stack, (unsigned long)mem);
	key(0x14, CTRL);
	int alive = 1;
	for (int k = 0; k < 1000 && (alive = __mv_alive(app)); k++) quiet(10);
	check("Ctrl+Q: the program ended", alive, 0);
	check("  nothing left in /ram", bytes("/ram/mail/Проезд.png"), -1);
	__mv_wm_quit(0);
	check("net ends", __mv_net_quit(), 0);
	say("O68MAIL %s END %d WRONG\n", mode, bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
