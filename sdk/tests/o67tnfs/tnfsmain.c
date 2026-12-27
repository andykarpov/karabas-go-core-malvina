/* О67 o67tnfs: «TNFS» (TNFS.mvx, sketch o67-tnfs.png) in Russian on the fonts' disk with the net task and SD2, against tnfssrv.py on the PC
 * at 127.0.0.1:16384. mode "ok": the root (t1), a folder of 304 files (t2), a search (t3), a file copied (t4), copied again (the question,
 * t5), the big one (its window: a look only, x1) stopped and whole, a text opened by Notepad, a file nothing opens (t6), up, a new server
 * (t7) that does not answer (t8), the dark theme (t9), a small window (t10); what is on the card is looked at by run.sh. mode "zifi": the
 * ZiFi32 alone: it says so (z1). mode "real": real.sh. */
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
static void shot(const char *name, int x, int y, int w, int h)
{
	point(790, 590, 0);
	settled();
	say("O67SHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static void pic(const char *name) { shot(name, cx - 1, cy - 25, WIN_W, WIN_H); }


static int j_up(int m) { struct mv_net_status s = { .size = sizeof s }; mv_net_status(&s); return (s.joined >> m & 1) != 0; }
static long bytes(const char *p) { struct mv_stat st = { .size = sizeof st }; return mv_stat(p, &st) == 0 ? (long)st.bytes : -1; }
static int file_comes(const char *p, long n, int ms) { for (int k = 0; k < ms / 50 && bytes(p) != n; k++) quiet(50); return bytes(p) == n; }
static void type(const char *s)
{
	for (; *s; s++) {
		if (*s >= 'a' && *s <= 'z') key(4 + *s - 'a', 0);
		else if (*s == '0') key(0x27, 0);
		else if (*s >= '1' && *s <= '9') key(0x1E + *s - '1', 0);
		else if (*s == '.') key(0x37, 0);
		else if (*s == '_') key(0x2D, 225);
	}
}
#define OK 40
#define DOWN 0x51
#define CTRL 224
#define ON "/sd2/malvina/TNFS/127.0.0.1"
int32_t k_init_task(void *arg)
{
	(void)arg;
	char mode[8] = "", b[600];
	check("the fs task starts", __mv_fs_start(), 0);
	int32_t fd = mv_open("/disk/mode.txt", MV_O_RDONLY, 0), n = mv_read(fd, b, 7);
	mv_close(fd);
	b[n > 0 ? n : 0] = 0;
	sscanf(b, "%7s", mode);
	int zifi = !strcmp(mode, "zifi");
	check("the net task starts", __mv_net_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	int up = 0;
	for (int k = 0; k < 1000 && !(up = j_up(zifi)); k++) quiet(20);
	check("the module joined", up, 1);
	const char *av[] = { "TNFS.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/TNFS.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	check("TNFS.mvx: its window", comes(WIN_W, WIN_H), 1);
	quiet(1500);
	if (zifi) { pic("z1"); goto close; }
	if (!strcmp(mode, "real")) {            /* real.sh, by hand: a real server, looked at */
		quiet(8000);
		pic("r1");
		for (int k = 0; k < 6; k++) key(DOWN, 0);     /* markround: images */
		key(OK, 0);
		quiet(8000);
		pic("r2");
		key(DOWN, 0);
		key(0x16, CTRL);
		for (int k = 0; k < 12; k++) quiet(10000);     /* the machine runs faster than the clock of the PC */
		pic("r3");
		goto close;
	}
	pic("t1");
	key(OK, 0);                             /* games */
	quiet(800);
	settled();
	key(OK, 0);                             /* c */
	quiet(2500);
	pic("t2");
	key(0x09, CTRL);
	type("game_01");
	key(OK, 0);
	quiet(1000);
	settled();
	key(DOWN, 0);
	pic("t3");
	key(0x16, CTRL);
	check("a file on the card", file_comes(ON "/games/c/Game_011.tap", 111, 10000), 1);
	quiet(300);
	pic("t4");
	key(0x16, CTRL);
	quiet(500);
	pic("t5");
	key(41, 0);                             /* Esc: not replaced */
	quiet(300);
	key(0x52, 226);                         /* up: the whole folder */
	quiet(2500);
	settled();
	key(0x4A, 0);
	key(0x16, CTRL);                        /* C.D.U.tap, 43000 bytes */
	quiet(900);
	say("O67SHOT x1 %d %d %d %d\n", cx - 1, cy - 25, WIN_W, WIN_H);
	say("EMU SHOTS 1 x1\n");
	key(41, 0);
	quiet(1500);
	check("stopped: no file", bytes(ON "/games/c/C.D.U.tap"), -1);
	check("  nor a part of it", bytes(ON "/games/c/C.D.U.tap.part"), -1);
	key(0x16, CTRL);
	check("copied whole", file_comes(ON "/games/c/C.D.U.tap", 43000, 60000), 1);
	quiet(500);
	key(OK, 0);                             /* opened: nothing for a .tap */
	quiet(500);
	for (int k = 0; k < 600 && bytes("/ram/tnfs/127.0.0.1/games/c/C.D.U.tap.part") >= 0; k++) quiet(50);
	quiet(1000);
	pic("t6");
	key(41, 0);
	quiet(300);
	key(0x52, 226);
	quiet(800);
	key(0x52, 226);
	quiet(800);
	settled();
	key(DOWN, 0);
	key(OK, 0);                             /* odd: names not of FAT, not of UTF-8 */
	quiet(800);
	pic("t12");
	key(0x52, 226);
	quiet(800);
	pic("t13");
	key(0x4D, 0);                           /* the last: readme.txt */
	key(OK, 0);
	check("a text: in /ram", file_comes("/ram/tnfs/127.0.0.1/readme.txt", 69, 10000), 1);
	quiet(3000);
	pic("t11");
	key(0x1A, CTRL);                        /* Notepad closed */
	quiet(1000);
	comes(WIN_W, WIN_H);
	click(84, 432);                         /* «Добавить…» */
	quiet(500);
	type("127.0.0.2");
	key(0x2B, 0);
	type("empty");
	pic("t7");
	key(OK, 0);
	quiet(18000);
	pic("t8");
	click(84, 45);                          /* the first server again */
	quiet(1000);
	struct mv_look l = { .size = sizeof l };
	mv_look(&l);
	l.dark = 1;
	mv_look_set(&l);
	quiet(500);
	pic("t9");
close:
	key(0x14, CTRL);
	int alive = 1;
	for (int k = 0; k < 500 && (alive = __mv_alive(app)); k++) quiet(10);
	check("Ctrl+Q: the program ended", alive, 0);
	__mv_wm_quit(0);
	check("net ends", __mv_net_quit(), 0);
	say("O67TNFS %s END %d WRONG\n", mode, bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
