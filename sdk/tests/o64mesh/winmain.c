/* О64 o64mesh: «Меш-чат» (Mesh.mvx, sketch o64-mesh.png) in Russian on the fonts' disk, with meshnode.py at the emulator's --usb-net,
 * told by "NODE command" lines of the console (run.sh pipes it there; EMU REST: the PC's time for the answer). The clock stands
 * (MESH_NOW). No node (w1); plugged in: its settings, the channel's talk, others' unread (w2); a line typed, on its way (w3), on the
 * air; the private talk (w4); the nodes (w5); one whose key is not known: refused, said why, sent again (w6); one never delivered
 * (w7); a message the node could not open (w8); the node lost and back (w9); scrolled in a small window (w10); dark (w11); Ctrl+Q, the
 * port free; the second start at the talk shown last, its history
 * from SD2 (w12); the node's name (О66): the menu (w13), the window (w14), a short one too long (w15), the node restarts (w16), back with
 * the new one (w17), a node that keeps its old one (w18); a talk closed. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern hw_win_t __mv_wm_hw[8];
static int bad;
static void say(const char *f, ...)             /* to the console, whoever has the port */
{
	char b[600];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	for (const char *s = b; *s; s++) *(volatile uint16_t *)0xE00018 = (uint16_t)(0x4500 | (uint8_t)*s);
}
static void check(const char *what, long got, long want)
{
	say("%-60s %8ld %8ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	bad += got != want;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static void point(int x, int y, int buttons)
{
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
static int cx, cy, ww, wh;
static void click(int x, int y) { point(cx + x, cy + y, 1); point(cx + x, cy + y, 0); quiet(250); }
static void key(int k, int mod)                 /* a HID key, with a modifier (224 Ctrl, 226 Alt) or 0 */
{
	if (mod) say("EMU KEYS %d %d %du %du\n", mod, k, k, mod);
	else say("EMU KEYS %d %du\n", k, k);
	quiet(60);
}
static void type(const char *t)
{
	for (; *t; t++) {
		char c = *t;
		key(c == ' ' ? 44 : c == '\n' ? 40 : c == '.' ? 55 : c == '0' ? 39 : c >= '1' && c <= '9' ? c - '1' + 30 : c - 'a' + 4, 0);
	}
}
static int at(int w, int h)
{
	for (int k = 0; k < 7; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == w && __mv_wm_hw[k].h == h) {
			cx = __mv_wm_hw[k].x + 1;
			cy = __mv_wm_hw[k].y + 25;
			ww = w;
			wh = h;
			return 1;
		}
	return 0;
}
static int comes(int w, int h) { int c = 0; for (int k = 0; k < 1500 && !(c = at(w, h)); k++) quiet(10); return c; }
static mv_tid_t app;
static void pic(const char *name)
{
	point(790, 590, 0);
	quiet(600);
	say("O64SHOT %s %d %d %d %d\n", name, cx - 1, cy - 25, ww, wh);
	say("EMU SHOTS 1 %s\n", name);
	quiet(300);
}
static void node(const char *cmd)               /* the made-up node does it; what it sends is here */
{
	say("NODE %s\n", cmd);
	say("EMU REST 150\n");
	quiet(400);
}
static void answer(void) { quiet(100); say("EMU REST 200\n"); quiet(600); }      /* it answers what was sent */
static void name_open(void)                     /* «Файл», «Имя узла…» */
{
	point(118, 12, 1); point(118, 12, 0); quiet(300);
	point(150, 24 + 4 + 24 + 12, 1); point(150, 24 + 4 + 24 + 12, 0);
	check("«Имя узла»: its window", comes(402, 232), 1);
	quiet(300);
}
static void rub(int n) { while (n--) key(42, 0); }
static void side(int k) { click(80, 8 + 24 * k + 11); }
#define NOW "1798362420"                        /* 2026-12-27 09:07 */

int32_t k_init_task(void *arg)
{
	static char hb[1024];
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	node("silent");
	const char *av[] = { "Mesh.mvx", 0 }, *env[] = { "MESH_NOW=" NOW, 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Mesh.mvx", av, env, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	check("Mesh.mvx: its window", comes(760, 500), 1);
	quiet(1500);
	pic("w1");
	node("talk");
	click(170 + 40 + 75, 10 + 232 + 13);    /* «Проверить сейчас» */
	answer();
	quiet(1500);                            /* the settings: 115200 baud */
	node("say Доброе утро! Кто на крыше, как слышно?");
	node("say Проверил антенну после ветра: стоит ровно, дальние узлы вернулись. Дачу слышно через два хопа, маяк пока молчит");
	int32_t hf = mv_open("/sd2/malvina/Mesh/4d4c564e.txt", MV_O_RDONLY, 0);
	check("what came: on the card at once", hf >= 0 && mv_read(hf, hb, sizeof hb) > 200, 1);
	mv_close(hf);
	node("dm Помидоры полить не забудь");
	node("dm И ключ под ковриком");
	type("slyshno horosho");
	pic("w2");
	node("pace 100");
	type("\n");
	answer();
	pic("w3");
	node("pace 0.02");
	quiet(500);
	say("EMU REST 900\n");
	type("vizhu vseh\n");
	answer();
	side(3);
	type("polyu utrom\n");
	answer();
	pic("w4");
	side(0);
	pic("w5");
	key(0x51, 0);                           /* down to Рюкзак: Крыша, Дача, Рюкзак */
	key(0x51, 0);
	key(40, 0);
	quiet(300);
	type("kak doroga\n");
	answer();
	key(0x15, 224);                         /* Ctrl+R */
	answer();
	pic("w6");
	side(0);
	for (int k = 0; k < 6; k++) key(0x51, 0);
	key(40, 0);                             /* Маяк, the last */
	quiet(300);
	type("ty zhiv\n");
	answer();
	pic("w7");
	node("sealed");
	side(3);
	pic("w8");
	node("silent");
	side(1);
	quiet(75000);                           /* a heartbeat not answered */
	pic("w9");
	node("talk");
	quiet(6000);
	say("EMU REST 200\n");
	quiet(2000);
	for (int k = 0; k < 9; k++) { type("eshche raz\n"); answer(); }
	point(cx + 760, cy + 476, 0);           /* the corner (its zone is outside the frame) dragged: the least size */
	point(cx + 760, cy + 476, 1);
	point(cx + 500, cy + 300, 1);
	point(cx + 500, cy + 300, 0);
	check("a small window", comes(662, 366), 1);
	key(0x4B, 0);                           /* PgUp */
	pic("w10");
	struct mv_look l = { .size = sizeof l };
	mv_look(&l);
	l.dark = 1;
	mv_look_set(&l);
	side(3);
	pic("w11");
	key(0x14, 224);
	int alive = 1;
	uint64_t t0 = mv_time_us();
	for (int k = 0; k < 500 && (alive = __mv_alive(app)); k++) quiet(10);
	int32_t took = (int32_t)((mv_time_us() - t0) / 1000);
	say("the end took %d ms\n", (int)took);
	check("Ctrl+Q: the program ended", alive, 0);
	check("  at once: its task's reading broken off", took < 1000, 1);
	int32_t fd = mv_open("/dev/usb", MV_O_RDWR, 0);
	check("the port is free", fd >= 0, 1);
	mv_close(fd);
	env[0] = "MESH_NOW=1798448820";         /* a day later: the dates of the old ones; the node's clock is behind */
	app = mv_exec(&x);
	check("the second start", comes(760, 500), 1);
	quiet(1000);
	say("EMU REST 200\n");
	quiet(6000);
	type("snova tut\n");
	answer();
	pic("w12");
	point(118, 12, 1); point(118, 12, 0); quiet(400);
	say("O64SHOT w13 0 0 420 200\nEMU SHOTS 1 w13\n");
	quiet(300);
	key(41, 0);
	quiet(300);
	name_open();
	pic("w14");
	click(120, 13 + 36 + 13);               /* the short name */
	key(77, 0);
	type("mlda");                           /* 8 bytes */
	key(40, 0);
	pic("w15");
	check("  too long: not taken", at(402, 232), 1);
	rub(8);
	type("  mlda ");
	click(300, 13 + 13);
	key(77, 0);
	type(" na dache");
	node("pace 100");
	at(402, 232);
	click(402 - 2 - 14 - 55, 206 - 38 + 13);        /* «Сменить» */
	answer();
	check("  taken: the window closed", at(402, 232), 0);
	at(760, 500);
	side(1);
	pic("w16");
	node("pace 0.02");
	quiet(3000);
	say("EMU REST 300\n");
	quiet(3000);
	pic("w17");
	node("managed");
	name_open();
	type("x");
	key(40, 0);
	answer();
	at(760, 500);
	quiet(14000);
	say("EMU REST 300\n");
	quiet(4000);
	pic("w18");
	name_open();
	key(40, 0);                             /* nothing changed: nothing sent */
	quiet(300);
	check("  the same name: closed", at(402, 232), 0);
	at(760, 500);
	side(4);                                /* Рюкзак: closed, kept in the history */
	key(0x1A, 224);
	quiet(300);
	key(0x14, 224);
	for (int k = 0; k < 500 && __mv_alive(app); k++) quiet(10);
	__mv_wm_quit(0);
	say("O64WIN END %d WRONG\n", bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
