/* О70 o70share: «Общий доступ» (Share.mvx, sketch o70-share.png) in Russian on the fonts' disk with the net task and SD2; the loaded module
 * of the emulator's ZiFi32 is the real server's source (host.cpp), the PC works with the folder by smbclient (client.py, started by run.sh when
 * the server has started; it leaves /sd2/done.flg). mode "ok": off (s1), on, nobody yet (s2), help (s3), a file being written (x1: a look
 * only), after the client (s4), "read only" ticked (s5; share.cfg), stopped (s6), on again and the window closed; mode "left": the ZiFi32
 * without a network (z2); mode "none": no ZiFi32 (z1), dark. What is on the card is looked at by run.sh. */
#include <stdarg.h>
#include "sock.h"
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
#define WIN_W 500
#define WIN_H 340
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
	say("O70SHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static void pic(const char *name) { shot(name, cx - 1, cy - 25, WIN_W, WIN_H); }



#define OK 40
#define CTRL 224
static int up(int m) { struct mv_net_status s = { .size = sizeof s }; mv_net_status(&s); return (s.modules >> m & 1) != 0; }
static int joined(void) { struct mv_net_status s = { .size = sizeof s }; mv_net_status(&s); return (s.joined >> MV_NET_ESP32 & 1) != 0; }
static long bytes(const char *p) { struct mv_stat st = { .size = sizeof st }; return mv_stat(p, &st) == 0 ? (long)st.bytes : -1; }
static int file_comes(const char *p, int ms) { for (int k = 0; k < ms / 50 && bytes(p) < 0; k++) quiet(50); return bytes(p) >= 0; }
static int gone(void) { for (int k = 0; k < 1500 && __mv_alive(app); k++) quiet(20); return !__mv_alive(app); }
static int sock_state(void)
{
	for (int i = 0; i < K_NSOCK; i++) if (__mv_socks[i].type == MV_NET_MODULE && __mv_socks[i].state != K_SK_FREE) return __mv_socks[i].state;
	return K_SK_FREE;
}
static int serves(int on)                       /* the module's socket: the server is on */
{
	for (int k = 0; k < 1500; k++) {
		if (sock_state() == (on ? K_SK_OPEN : K_SK_FREE)) return 1;
		quiet(20);
	}
	return 0;
}
static void start(void)
{
	static const char *av[] = { "Share.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Share.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	check("Share.mvx: its window", comes(WIN_W, WIN_H), 1);
	quiet(1500);
}
int32_t k_init_task(void *arg)
{
	(void)arg;
	char mode[8] = "", b[64];
	check("the fs task starts", __mv_fs_start(), 0);
	int32_t fd = mv_open("/disk/mode.txt", MV_O_RDONLY, 0), n = mv_read(fd, b, 7);
	mv_close(fd);
	b[n > 0 ? n : 0] = 0;
	sscanf(b, "%7s", mode);
	int none = !strcmp(mode, "none"), left = !strcmp(mode, "left"), ok = 0;
	check("the net task starts", __mv_net_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	for (int k = 0; k < 1000 && !(ok = none ? up(MV_NET_ESP8266) : left ? up(MV_NET_ESP32) : joined()); k++) quiet(20);
	check("the module is there", ok, 1);
	if (none) {
		struct mv_look l = { .size = sizeof l };
		mv_look(&l);
		l.dark = 1;
		mv_look_set(&l);
	}
	start();
	if (none) { pic("z1"); goto close; }
	if (left) { key(OK, 0); quiet(1000); pic("z2"); goto close; }
	pic("s1");
	key(OK, 0);                             /* «Включить» */
	check("on", serves(1), 1);
	quiet(8000);
	pic("s2");
	key(0x3A, 0);                           /* F1 */
	quiet(500);
	pic("s3");
	key(41, 0);
	key(6, 224);                            /* Ctrl+C: the address */
	n = mv_clip_get("text/plain;charset=utf-8", b, sizeof b - 1);
	b[n > 0 && n < 60 ? n : 0] = 0;
	say("O70 CLIP %s\n", b);
	check("the address in the clipboard", !strncmp(b, "\\\\", 2) && !strcmp(b + strlen(b) - 4, "\\SD2"), 1);
	say("O70 READY\n");
	check("a folder made by the PC", file_comes("/sd2/Новая/копия 1.bin", 600000), 1);
	quiet(400);
	say("O70SHOT x1 %d %d %d %d\n", cx - 1, cy - 25, WIN_W, WIN_H);
	say("EMU SHOTS 1 x1\n");
	check("the PC has done all of it", file_comes("/sd2/done.flg", 900000), 1);
	quiet(3000);
	pic("s4");
	click(23, 227);                         /* «Только чтение» */
	quiet(300);
	pic("s5");
	check("  kept", bytes("/sd2/malvina/Settings/share.cfg"), 11);
	click(420, 22);                         /* «Остановить» */
	check("off", serves(0), 1);
	quiet(1500);
	pic("s6");
	key(OK, 0);
	check("on again", serves(1), 1);
	click(420, 22);
	check("  off", serves(0), 1);
	quiet(300);
	key(OK, 0);
	quiet(1300);
	check("  starting", sock_state(), K_SK_CONNECTING);
	click(420, 22);
	check("  stopped while it starts", serves(0), 1);
	quiet(300);
	key(OK, 0);                             /* at once: the module joins the network again */
	check("on the third time", serves(1), 1);
	quiet(8000);
close:
	key(0x14, CTRL);
	check("Ctrl+Q: the program ended", gone(), 1);
	if (!none && !left) check("  its server too", serves(0), 1);
	__mv_wm_quit(0);
	check("net ends", __mv_net_quit(), 0);
	say("O70SHARE %s END %d WRONG\n", mode, bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
