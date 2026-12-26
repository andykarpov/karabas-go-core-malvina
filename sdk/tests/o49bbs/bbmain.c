/* О49 o49bbs: «BBS» (BBS.mvx, sketch o49-bbs.png A - D) in Russian on the fonts' disk with the net task, against
 * tests/o49bbs/bbssrv.py on the PC, driven through its control port. The list (b1); a BBS of one's own changed (b2); the screen (b3);
 * CP866 chosen for what is there (b4); sixty lines (b5), what has scrolled away (b6), a key: back (b7 = b5); three lines more (b12); no blinking (b10) and
 * blinking again (b11 = b3); the whole screen (b8); a RIPscrip screen (О53; c1 - c7), its files (c8 - c10), Tab (c11, c13), a picture from the card (c12); NAPLPS (О54; d1 - d6, d8 - d10); files by ZMODEM (О52; b13 - b18; run.sh compares them); the keys; the text copied and pasted; the connection lost (b9), again; hung up. */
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
		else if (c == '.') key(55, 0);
	}
}

#define LIST_W 580                      /* the list's window: 578 x 414 */
#define LIST_H 440
#define TERM_W 642                      /* the screen's: 640 x 426 */
#define TERM_H 452
#define RIP_WW 642                      /* a picture's: 640 x 376 */
#define RIP_WH 402
#define NAP_WH 532                      /* NAPLPS: 640 x 506 */
#define DLG_W 382                       /* «Своя BBS»: 380 x 230 */
#define DLG_H 256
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
	say("O49SHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static void shot_win(const char *name, int w, int h) { shot(name, cx - 1, cy - 25, w, h); }

/* О52: a file's window 418 x 154, the file dialog's 620 x 394; the whole screen, without waiting for the program to be idle */
#define ZWIN_W 420
#define ZWIN_H 180
#define FILE_W 622
#define FILE_H 420
#define XWIN_W 420      /* О63: by which protocol */
#define XWIN_H 218
static void raw_shot(const char *name)
{
	point(790, 590, 0);
	quiet(200);
	say("O49SHOT %s 0 0 800 600\n", name);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static void click_term(void) { if (at(TERM_W, TERM_H, 1)) click(320, 410); }

/* the control port of bbssrv.py */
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
#define CFG "/disk/System/Settings/bbs.cfg"

int32_t k_init_task(void *arg)
{
	(void)arg;
	static char b[16384];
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
	snprintf(b, sizeof b, "last Наша BBS\nservice Наша BBS\tlocalhost\t%lu\t0\npage 3\tvert.synchro.net\t23\npage 9\tblackflag.acid.org\t23\n"
		 "service Elevenses\televenses.bbs.io\t23\t2\n", pp);       /* the user's own until it was built in */
	for (int k = 0; k < 49; k++)            /* 14 built in, his, these: 64, the file longer than 4 KB */
		snprintf(b + strlen(b), sizeof b - strlen(b), "service One more of my own %02d\ta-long-name-of-a-board-of-somebody.far-away-%02d.example\t23\t0\n", k, k);
	mv_mkdir("/disk/System/Settings", 0755);
	put_file(CFG, b);
	const char *av[] = { "BBS.mvx", 0 };
	const char *env[] = { "BBS_TIME=00:03:10", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/BBS.mvx", av, env, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	check("BBS.mvx: the list's window", comes(LIST_W, LIST_H), 1);
	shot_win("b1", LIST_W, LIST_H);
	click(190, 387);
	check("«Изменить…»: the window", comes(DLG_W, DLG_H), 1);
	shot_win("b2", DLG_W, DLG_H);
	key(0x4D, 0);
	type("2\n");
	quiet(300);
	check("saved: the window gone", at(DLG_W, DLG_H, 0), 0);
	snprintf(b + 8192, 200, "service Наша BBS2\tlocalhost\t%lu\t0\n", pp);
	check("in the settings: the name; the built-in ones' characters", get_file(CFG, b, 8192) > 0 && strstr(b, b + 8192) != 0
	      && strstr(b, "page 3\tvert.synchro.net\t23\n") != 0 && strstr(b, "page 0\tblackflag.acid.org\t23\n") != 0, 1);
	check("64 of them: the last one is kept", strstr(b, "service One more of my own 48\t") != 0 && b[strlen(b) - 1] == '\n', 1);
	check("his own that is built in now: once, his characters", strstr(b, "page 2\televenses.bbs.io\t23\n") != 0 && !strstr(b, "service Elevenses"), 1);
	comes(LIST_W, LIST_H);
	click(70, 387);
	quiet(300);
	check("«Добавить…» is grey: the list is full", at(DLG_W, DLG_H, 0), 0);
	comes(LIST_W, LIST_H);
	click(500, 387);
	check("«Подключить»: the screen's window", comes(TERM_W, TERM_H), 1);
	check("connected", waits("^conn$") && waits("^page 0$"), 1);
	check("the options answered", waits("^tel fb 18$") && waits("^tel fd 01$") && waits("^tel fd 03$") && waits("^tel fb 1f$") && waits("^tel fb 00$"), 1);
	check("the size told", waits("^sub 1f00500019$"), 1);
	settled();
	at(TERM_W, TERM_H, 1);
	check("the place in the sketch: 60, 44", (cx - 1) * 1000 + cy - 25, 60044);
	shot_win("b3", TERM_W, TERM_H);

	/* the characters */
	type("1");
	check("a key", waits("^key 31$") && waits("^page 1$"), 1);
	settled();
	menu(2, 5);
	settled();
	shot_win("b4", TERM_W, TERM_H);
	snprintf(b + 8192, 200, "service Наша BBS2\tlocalhost\t%lu\t1\n", pp);
	check("CP866 in the settings", get_file(CFG, b, 8192) > 0 && strstr(b, b + 8192) != 0, 1);
	key(0x49, 224);
	quiet(300);
	int32_t n = mv_clip_get("text/plain;charset=utf-8", b, sizeof b - 1);
	b[n > 0 && n < (int32_t)sizeof b ? n : 0] = 0;
	check("copied", strstr(b, "│ Станция проверки, узел 1") != 0 && strstr(b, "\nда выпей чаю № 5.\n") != 0, 1);
	mv_clip_put("text/plain;charset=utf-8", "Юz\n", 4);
	key(0x49, 225);
	check("pasted: in CP866, the line's end as Enter", waits("^key 9e$") && waits("^key 7a$") && waits("^key 0d$"), 1);

	/* the keys */
	key(0x29, 0);
	check("Esc", waits("^key 1b$"), 1);
	key(0x06, 224);
	check("Ctrl+C", waits("^key 03$"), 1);
	key(0x52, 0);
	check("the arrow up", waits("^key 5b$") && waits("^key 41$"), 1);
	key(0x2A, 0);
	check("Backspace", waits("^key 08$"), 1);
	key(0x4C, 0);
	check("Delete", waits("^key 7f$"), 1);

	/* what has scrolled away */
	type("2");
	waits("^page 2$");
	settled();
	shot_win("b5", TERM_W, TERM_H);
	key(0x4B, 225);
	settled();
	shot_win("b6", TERM_W, TERM_H);
	type("a");
	check("a key: sent", waits("^key 61$"), 1);
	settled();
	shot_win("b7", TERM_W, TERM_H);

	type("3");                              /* a few lines: the picture moves up */
	waits("^page 3$");
	settled();
	shot_win("b12", TERM_W, TERM_H);

	/* blinking, the whole screen */
	type("0");
	counted("^page 0$", 2);
	settled();
	menu(2, 7);                             /* UTF-8, then CP437 again: the start as it was */
	settled();
	menu(2, 4);
	settled();
	menu(2, 12);
	settled();
	shot_win("b10", TERM_W, TERM_H);
	check("no blinking in the settings", get_file(CFG, b, 4096) > 0 && strstr(b, "blink 0\n") != 0, 1);
	menu(2, 12);
	settled();
	shot_win("b11", TERM_W, TERM_H);

	/* О63: PETSCII, ATASCII: another machine's screen, its keys; then back (RIP and NAPLPS are grey there: passed over) */
	menu(2, 8);
	settled();
	type("p");
	check("PETSCII: a small letter is its 50", waits("^key 50$") && waits("^page P$"), 1);
	settled();
	shot_win("p1", TERM_W, TERM_H);
	key(0x52, 0);
	key(0x2A, 0);
	key(0x3A, 0);
	check("... its arrow up, DEL, F1", waits("^key 91$") && waits("^key 14$") && waits("^key 85$"), 1);
	snprintf(b + 8192, 200, "service Наша BBS2\tlocalhost\t%lu\t4\n", pp);
	check("... in the settings", get_file(CFG, b, 8192) > 0 && strstr(b, b + 8192) != 0, 1);
	menu(2, 7);
	settled();
	type("p");
	counted("^page P$", 2);
	settled();
	shot_win("p2", TERM_W, TERM_H);
	menu(2, 8);
	settled();
	type("q");
	check("ATASCII", waits("^key 71$") && waits("^page q$"), 1);
	settled();
	shot_win("p3", TERM_W, TERM_H);
	key(40, 0);
	key(0x2A, 0);
	check("... its Return, Backspace", waits("^key 9b$") && waits("^key 7e$"), 1);
	menu(2, 9);
	settled();
	type("q");
	counted("^page q$", 2);
	settled();
	shot_win("p4", TERM_W, TERM_H);
	menu(2, 2);
	settled();
	type("0");
	counted("^page 0$", 3);
	settled();
	key(0x44, 0);
	settled();
	shot("b8", 0, 0, 800, 600);
	key(0x43, 0);
	check("F10: the window back", comes(TERM_W, TERM_H), 1);
	key(0x44, 0);
	settled();
	check("F11: no window", at(TERM_W, TERM_H, 0), 0);
	key(0x44, 0);
	check("F11 again: the window back", comes(TERM_W, TERM_H), 1);

	/* О52: files by ZMODEM */
	settled();
	type("4");
	check("a file comes: its window by itself", waits("^zhalf$") && comes(ZWIN_W, ZWIN_H), 1);
	quiet(3000);                            /* all of the half is here; under 10 s: ZMODEM would ask again */
	raw_shot("b13");
	click(-60, 60);
	type("a");
	struct mv_task_info t0 = { .size = sizeof t0 }, t1 = { .size = sizeof t1 };
	mv_task_info(app, &t0);
	uint64_t us = mv_time_us();
	ask("keep go");
	check("the BBS: the file taken", waits("^zsent 0$"), 1);
	mv_task_info(app, &t1);
	say("O49 30 KB received in %lu ms, the program's own %lu ms\n", (unsigned long)((mv_time_us() - us) / 1000), (unsigned long)((t1.cpu_us - t0.cpu_us) / 1000));
	quiet(1000);
	raw_shot("b14");
	check("a key meanwhile: not sent", count("^key 61$"), 1);
	check("... the window in front, though the screen was clicked", at(ZWIN_W, ZWIN_H, 1), 1);
	click(ZWIN_W - 60, 125);
	check("«Закрыть»: the window gone", at(ZWIN_W, ZWIN_H, 0), 0);
	click_term();
	type("5");
	check("two files, a byte damaged on the way: once back", waits("^zsent 1$"), 1);
	comes(ZWIN_W, ZWIN_H);
	quiet(1000);
	raw_shot("b15");
	key(40, 0);
	quiet(300);
	check("Enter: the window gone", at(ZWIN_W, ZWIN_H, 0), 0);
	click_term();
	type("6");
	check("another", counted("^zhalf$", 2) && comes(ZWIN_W, ZWIN_H), 1);
	quiet(500);
	key(0x29, 0);
	check("Esc: the BBS knows", waits("^zcan$"), 1);
	quiet(3000);
	check("... the window gone", at(ZWIN_W, ZWIN_H, 0), 0);
	click_term();
	type("7");
	check("the BBS waits for a file: the question which", comes(FILE_W, FILE_H), 1);
	quiet(1500);
	raw_shot("b16");
	key(0x4A, 0);
	key(40, 0);
	check("sent: in the BBS's characters, whole", waits("^zgot _______1.txt 5000 5000$"), 1);
	quiet(1500);
	raw_shot("b17");
	key(0x29, 0);
	quiet(300);
	check("Esc: the window gone", at(ZWIN_W, ZWIN_H, 0), 0);
	click_term();
	type("7");
	comes(FILE_W, FILE_H);
	quiet(500);
	key(0x29, 0);
	check("no file: the BBS need not wait", counted("^zcan$", 2), 1);
	quiet(1000);
	click_term();
	long k2 = count("^key 62$");
	type("b");
	check("the keys go to the BBS again", counted("^key 62$", k2 + 1), 1);
	check("no error seen by the BBS", count("^zbad"), 0);

	/* О63: files by XMODEM, by Punter: told by the user */
	type("f");
	check("XMODEM: the BBS has begun", waits("^ready$"), 1);
	menu(3, 1);
	check("«Принять файл…»: the window", comes(XWIN_W, XWIN_H), 1);
	key(40, 0);
	quiet(300);
	check("... without a name: it stays", at(XWIN_W, XWIN_H, 1), 1);
	type("disk.xex");
	raw_shot("x1");
	key(40, 0);
	check("received, a broken block once more", waits("^xsent 1$") && comes(ZWIN_W, ZWIN_H), 1);
	quiet(1000);
	raw_shot("x2");
	key(40, 0);
	quiet(300);
	click_term();
	type("g");
	counted("^ready$", 2);
	menu(3, 2);
	check("«Отправить файл…»: which one", comes(FILE_W, FILE_H), 1);
	quiet(1500);
	key(0x4A, 0);
	key(40, 0);
	check("... by which protocol", comes(XWIN_W, XWIN_H), 1);
	raw_shot("x3");
	key(40, 0);
	check("sent, in whole blocks", waits("^xgot 5120$") && comes(ZWIN_W, ZWIN_H), 1);
	quiet(1000);
	key(40, 0);
	quiet(300);
	click_term();
	menu(2, 8);
	settled();
	type("f");
	counted("^ready$", 3);
	menu(3, 1);
	comes(XWIN_W, XWIN_H);
	type("game.prg");
	raw_shot("x4");
	key(40, 0);
	check("Punter: received, a broken block once more", waits("^psent 1$") && comes(ZWIN_W, ZWIN_H), 1);
	quiet(1000);
	key(40, 0);
	quiet(300);
	click_term();
	type("g");
	counted("^ready$", 4);
	menu(3, 2);
	comes(FILE_W, FILE_H);
	quiet(1500);
	key(0x4A, 0);
	key(40, 0);
	check("... sending: the file's kind is asked", comes(XWIN_W, XWIN_H), 1);
	raw_shot("x5");
	key(40, 0);
	check("Punter: sent, to the byte; .txt: SEQ", waits("^pgot 5000 1$") && comes(ZWIN_W, ZWIN_H), 1);
	quiet(4000);
	raw_shot("x6");
	key(40, 0);
	quiet(300);
	click_term();
	menu(2, 2);
	settled();
	type("0");
	counted("^page 0$", 4);
	settled();

	/* О53: a picture: its window, the buttons, a list, a question */
	settled();
	type("9");
	check("RIPscrip: the window is the picture's", comes(RIP_WW, RIP_WH), 1);
	settled();
	shot_win("c1", RIP_WW, RIP_WH);
	check("the version told", waits("^rip RIPSCRIP015400$"), 1);
	long m0 = count("^key 6d$");
	type("m");
	check("a button's key: its command", counted("^key 6d$", m0 + 1) && counted("^key 0d$", 1), 1);
	m0 = count("^key 6d$");
	click(95, 243);
	check("... by the mouse", counted("^key 6d$", m0 + 1), 1);
	point(cx + 95, cy + 243, 1);
	quiet(300);
	say("O49SHOT c2 %d %d %d %d\n", cx - 1, cy - 25, RIP_WW, RIP_WH);
	say("EMU SHOTS 1 c2\n");
	quiet(300);
	point(cx + 170, cy + 243, 0);
	quiet(500);
	check("... let go beside it: nothing", count("^key 6d$"), m0 + 1);
	click(245, 243);
	int rx = cx, ry = cy;
	check("a list: its window", comes(334, 212), 1);
	raw_shot("c3");
	key(0x51, 0);
	key(40, 0);
	check("the second line's text", waits("^key 70$") && waits("^key 69$") && waits("^key 63$"), 1);
	cx = rx; cy = ry;
	click(545, 243);
	check("a variable not known: a question", comes(432, 214), 1);
	type("ann");
	raw_shot("c4");
	click(24, 82);
	key(40, 0);
	check("answered", waits("^key 6e$") && waits("^key 3e$"), 1);
	quiet(300);
	check("... kept for this BBS", get_file("/disk/System/Settings/bbs.ans", b, sizeof b) > 0 && strstr(b, "\tFULL_NAME\tann\n") != 0, 1);
	long g0 = count("^key 3e$");
	cx = rx; cy = ry;
	click(545, 243);
	check("the second time: not asked", counted("^key 3e$", g0 + 1), 1);
	menu(2, 2);
	check("4:3: the window", comes(RIP_WW, 532), 1);
	settled();
	shot_win("c5", RIP_WW, 532);
	m0 = count("^key 6d$");
	click(95, 243 * 48 / 35);
	check("... a button there", counted("^key 6d$", m0 + 1), 1);
	menu(2, 2);
	comes(RIP_WW, RIP_WH);
	key(0x44, 0);
	settled();
	shot("c6", 0, 0, 800, 600);
	key(0x44, 0);
	comes(RIP_WW, RIP_WH);
	menu(2, 1);
	check("RIP off: the screen of text", comes(TERM_W, TERM_H), 1);
	settled();
	shot_win("c7", TERM_W, TERM_H);
	check("... in the settings", get_file(CFG, b, sizeof b) > 0 && strstr(b, "\t0\t1\n") != 0, 1);

	/* its files: a folder of its own on the card */
	mv_mkdir("/sd2/malvina", 0755);
	menu(2, 1);
	settled();
	static uint8_t own[134] = { 15, 0, 15, 0 };     /* 16 x 16, colour 12 */
	for (int k = 0; k < 128; k++) own[4 + k] = k & 4 ? 0 : 0xFF;
	int32_t fo = mv_open("/sd2/malvina/BBS/Icons/SHARE.ICN", MV_O_WRONLY | MV_O_CREAT, 0644);
	check("the folder of icons for all: it is there", mv_write(fo, own, sizeof own), sizeof own);
	mv_close(fo);
	type("x");
	check("pictures come: the first half", counted("^zhalf$", 3), 1);
	quiet(3000);
	check("... no window", at(ZWIN_W, ZWIN_H, 0), 0);
	raw_shot("c8");
	ask("keep go");
	check("... an icon, a picture; no program", waits("^files 1.4406;0;1;0;$"), 1);
	comes(RIP_WW, RIP_WH);
	settled();
	shot_win("c9", RIP_WW, RIP_WH);
	char dir[80];
	snprintf(dir, sizeof dir, "/sd2/malvina/BBS/localhost_%lu", pp);
	int32_t dd = mv_opendir(dir), nf = 0;
	struct mv_dirent de = { .size = sizeof de };
	while (dd >= 0 && mv_readdir(dd, &de) == 0) nf += de.name[0] != '.';
	mv_close(dd);
	check("... three files in its folder", nf, 3);
	point(cx + 150, cy + 60, 1);
	quiet(300);
	say("O49SHOT c10 %d %d %d %d\n", cx - 1, cy - 25, RIP_WW, RIP_WH);
	say("EMU SHOTS 1 c10\n");
	quiet(300);
	m0 = count("^key 74$");
	point(cx + 150, cy + 60, 0);
	check("a button with an icon", counted("^key 74$", m0 + 1), 1);
	type("w");
	check("a file by XMODEM: no", waits("^nox 1818181818181818"), 1);
	type("9");
	counted("^page 9$", 2);
	settled();
	long n9 = count("^key 09$");
	key(0x2B, 0); key(0x2B, 0); key(0x2B, 0); key(0x2B, 225);
	shot_win("c11", RIP_WW, RIP_WH);
	m0 = count("^key 6d$");
	key(0x2B, 225);
	key(0x2C, 0);
	check("a space goes to the BBS, the choice ends", counted("^key 20$", 1), 1);
	key(0x2B, 0);
	key(40, 0);
	check("Tab: the first button again; Enter", counted("^key 6d$", m0 + 1), 1);
	check("... Tab is not sent", count("^key 09$"), n9);
	type("v");
	check("a picture shown at once: its questions answered", waits("^shown 1$"), 1);
	key(0x2B, 0);
	settled();
	shot_win("c13", RIP_WW, RIP_WH);
	key(40, 0);
	check("a button with a picture that asks: its own command", counted("^key 71$", 1), 1);
	check("... then what the picture asks", counted("^key 64$", 1), 1);
	menu(2, 1);
	settled();
	key(0x2B, 0);
	check("text: it is", counted("^key 09$", n9 + 1), 1);
	menu(2, 1);

	/* О54: NAPLPS: ESC % A of the BBS: the picture is the screen; the menu; a key ends a pause; ESC % @: the text */
	settled();
	type("u");
	check("NAPLPS: the window is the picture's", waits("^nap n$") && comes(RIP_WW, NAP_WH), 1);
	settled();
	at(RIP_WW, NAP_WH, 1);
	check("... its place", (cx - 1) * 1000 + cy - 25, 60028);
	shot_win("d1", RIP_WW, NAP_WH);
	key(0x43, 0);
	key(0x4F, 0); key(0x4F, 0); key(0x51, 0);
	quiet(300);
	raw_shot("d2");
	key(0x29, 0); key(0x29, 0);
	quiet(300);
	at(RIP_WW, NAP_WH, 1);
	click(320, 200);
	type("h");
	waits("^nap m$");
	settled();
	shot_win("d3", RIP_WW, NAP_WH);
	key(0x44, 0);
	settled();
	shot("d4", 0, 0, 800, 600);
	key(0x44, 0);
	comes(RIP_WW, NAP_WH);
	type("o");
	check("ESC % @: the window of text", waits("^nap u$") && comes(TERM_W, TERM_H), 1);
	settled();
	at(TERM_W, TERM_H, 1);
	shot_win("d5", TERM_W, TERM_H);
	type("u");
	comes(RIP_WW, NAP_WH);
	settled();
	type("l");
	quiet(1500);
	check("a pause: still the picture", at(RIP_WW, NAP_WH, 0), 1);
	k2 = count("^key 6a$");
	us = mv_time_us();
	type("j");
	check("... a key goes to the BBS meanwhile", counted("^key 6a$", k2 + 1), 1);
	check("... and ends it: what waited is read", comes(TERM_W, TERM_H), 1);
	check("... at once", mv_time_us() - us < 3500000, 1);
	settled();
	at(TERM_W, TERM_H, 1);
	shot_win("d6", TERM_W, TERM_H);
	menu(2, 3);
	check("NAPLPS off: in the settings", get_file(CFG, b, sizeof b) > 0 && strstr(b, "\t0\t2\n") != 0, 1);
	type("u");
	counted("^nap n$", 3);
	settled();
	check("... the window stays the text's", at(TERM_W, TERM_H, 0), 1);
	menu(2, 3);
	type("9");
	comes(RIP_WW, RIP_WH);
	settled();
	type("u");
	check("from RIPscrip into NAPLPS", comes(RIP_WW, NAP_WH), 1);
	settled();
	menu(2, 2);                             /* 4:3 is grey: passed over */
	check("... switched off in it: the text's window", comes(TERM_W, TERM_H), 1);
	menu(2, 3);
	n9 = count("^page 0$");
	type("0");
	counted("^page 0$", n9 + 1);

	/* lost, again, hung up, the list */
	settled();
	ask("close");
	quiet(1000);
	shot("b9", 0, 0, 800, 600);
	key(40, 0);
	counted("^conn$", 2);
	check("«Позвонить ещё раз»: connected again", count("^conn$"), 2);
	comes(TERM_W, TERM_H);
	settled();
	long k0 = count("^key");
	key(0x0B, 226);
	quiet(500);
	type("a");
	quiet(300);
	check("Alt+H: hung up, a key goes nowhere", count("^key"), k0);
	key(0x15, 226);
	counted("^conn$", 3);
	check("Alt+R: called again", count("^conn$"), 3);
	settled();
	type("8");                              /* the connection lost in the middle of a file */
	counted("^zhalf$", 3);
	for (int k = 0; k < 1000 && at(ZWIN_W, ZWIN_H, 0) == 0; k++) quiet(20);
	for (int k = 0; k < 3000 && at(ZWIN_W, ZWIN_H, 0); k++) quiet(20);
	quiet(1000);
	raw_shot("b18");
	check("... its window gone", at(ZWIN_W, ZWIN_H, 0), 0);
	key(40, 0);
	counted("^conn$", 4);
	check("called again", count("^conn$"), 4);
	comes(TERM_W, TERM_H);
	settled();
	key(0x07, 226);
	check("Alt+D: the list", comes(LIST_W, LIST_H), 1);
	/* О53: a picture from the card: its icon beside it, nothing is written */
	static uint8_t icn[8] = { 7, 0, 0, 0, 0xFF, 0xF0, 0, 0xFF };
	int32_t fi = mv_open("/disk/Documents/dot.icn", MV_O_WRONLY | MV_O_CREAT, 0644);
	mv_write(fi, icn, 8);
	mv_close(fi);
	put_file("/disk/Documents/scene.rip", "!|*|S0901|B0000HR9P|c0E|Y01000400|@2020A picture|1I0A0A00010DOT\r\n!|1C00000Z0Z0|1W0BAD.ICN|1B00000201DU030F080F080700000E07000000|1U2050905F4D00<>Dead<>$NAME$\r\n");
	settled();
	key(0x12, 226);
	check("Alt+O: which picture", comes(FILE_W, FILE_H), 1);
	quiet(500);
	key(0x4A, 0);
	key(40, 0);
	check("... it is shown", comes(RIP_WW, RIP_WH), 1);
	settled();
	at(RIP_WW, RIP_WH, 1);
	shot_win("c12", RIP_WW, RIP_WH);
	struct mv_stat st = { .size = sizeof st };
	check("... wrote nothing", mv_stat("/disk/Documents/BAD.ICN", &st), MV_ENOENT);
	/* О54: a .nap: its pause, the space, F5 */
	static char nap[2048];
	int32_t nn = get_file("/disk/light.nap", nap, sizeof nap);
	int32_t fp = mv_open("/disk/Documents/LIGHT.NAP", MV_O_WRONLY | MV_O_CREAT, 0644);
	check("light.nap", nn > 0 && mv_write(fp, nap, (uint32_t)nn) == nn, 1);
	mv_close(fp);
	key(0x12, 226);
	check("Alt+O: which picture", comes(FILE_W, FILE_H), 1);
	quiet(500);
	key(0x4A, 0);
	key(40, 0);
	check("NAPLPS from the card", comes(RIP_WW, NAP_WH), 1);
	settled();
	at(RIP_WW, NAP_WH, 1);
	shot_win("d8", RIP_WW, NAP_WH);
	key(0x2C, 0);
	settled();
	shot_win("d9", RIP_WW, NAP_WH);
	key(0x3E, 0);
	settled();
	shot_win("d10", RIP_WW, NAP_WH);
	key(0x07, 226);
	check("Alt+D: the list again", comes(LIST_W, LIST_H), 1);
	key(0x1B, 226);
	int alive = 1;
	for (int k = 0; k < 300 && (alive = __mv_alive(app)); k++) quiet(10);
	check("Alt+X: the program ended", alive, 0);
	mv_close(ctl);
	__mv_wm_quit(0);
	check("net ends", __mv_net_quit(), 0);
	say("O49BBS END %d WRONG\n", bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
