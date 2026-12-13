/* Н1.5 n15net: «Настройки» — Сеть (sketch n15-net.png) on the fonts' disk in Russian with the net task, the
 * emulator's ESP8266 (--esp-net simnet) and ZiFi32 (--zifi --zifi-net simnet; mode "none": without it). Started on
 * its 3rd row (argv "3": Сеть, no snd here). mode "main": the page (s1); «Выбрать сеть…» of ZiFi32: the networks
 * found, the first one chosen, the password typed: dots (s2; no copy: tests/o4ui); «показать»: the letters
 * (s3); the password "bad": the error (s4); "secret": joined, the dialog gone, the page says so (s5); «Отключить»:
 * left; joined by another program: the page follows in 2 s (s7). mode "none": ZiFi32 «Нет на этой плате» and the note (s6). Frames against references (n15check.py). */
#include <stdarg.h>
#include <stdio.h>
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
	char b[400];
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
static int cx, cy;                      /* the window clicked into: its content's corner */
static void click(int x, int y) { point(cx + x, cy + y, 1); point(cx + x, cy + y, 0); quiet(250); }
static void type(const char *t)         /* a key at a time (the emulator's line of keys is short) */
{
	for (; *t; t++) { int k = *t - 'a' + 4; say("EMU KEYS %d %du\n", k, k); quiet(60); }
}
static void sel_all(void) { say("EMU KEYS 74 74u\n"); quiet(100); say("EMU KEYS 225 77 77u 225u\n"); quiet(150); }   /* Home, Shift+End */
#define SET_W 660
#define SET_H 440
#define DLG_W 422                       /* «Выбрать сеть…»: 420 x 316 */
#define DLG_H 342
static int win_at(int w, int h)
{
	for (int k = 0; k < 7; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == w && __mv_wm_hw[k].h == h) { cx = __mv_wm_hw[k].x + 1; cy = __mv_wm_hw[k].y + 25; return 1; }
	return 0;
}
static mv_tid_t app;
static void settled(void)               /* Settings idle (its time not growing for 300 ms) */
{
	uint64_t us = ~0ull;
	int still = 0;
	for (int k = 0; k < 100 && still < 3; k++) {
		quiet(100);
		struct mv_task_info ti = { .size = sizeof ti };
		if (mv_task_info(app, &ti)) return;
		still = ti.cpu_us == us ? still + 1 : 0;
		us = ti.cpu_us;
	}
}
static void shot(const char *name)
{
	point(790, 590, 0);
	settled();
	int d = win_at(DLG_W, DLG_H);           /* the dialog when open, else the window */
	if (!d) win_at(SET_W, SET_H);
	say("N15SHOT %s %d %d %d %d\n", name, cx - 1, cy - 25, d ? DLG_W : SET_W, d ? DLG_H : SET_H);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static struct mv_net_status st(void) { struct mv_net_status s = { .size = sizeof s }; mv_net_status(&s); return s; }
static int wait_for(int (*f)(void), int ms) { for (int k = 0; k < ms / 20; k++) { if (f()) return 1; quiet(20); } return f(); }
static int z_joined(void) { return (st().joined >> MV_NET_ESP32 & 1) != 0; }
static int z_left(void) { return (st().joined >> MV_NET_ESP32 & 1) == 0; }
static int dlg_gone(void) { return !win_at(DLG_W, DLG_H); }
static int e_up(void) { struct mv_net_status s = st(); return (s.modules & 1) && (s.joined & 1); }
static int z_there(void) { return (st().modules >> MV_NET_ESP32 & 1) != 0; }

int32_t k_init_task(void *arg)
{
	(void)arg;
	char mode[16] = "main";
	check("the fs task starts", __mv_fs_start(), 0);
	int32_t fd = mv_open("/disk/mode.txt", MV_O_RDONLY, 0);
	if (fd >= 0) { int32_t n = mv_read(fd, mode, sizeof mode - 1); mv_close(fd); mode[n > 0 ? n : 0] = 0; char *nl = strchr(mode, '\n'); if (nl) *nl = 0; }
	int none = !strcmp(mode, "none");
	check("the net task starts", __mv_net_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 18, MV_FONT_BOLD); mv_font_open(0, 12, 0);
	mv_font_open(0, 11, 0); mv_font_open(0, 11, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	check("ESP8266 joined (its flash: simnet)", wait_for(e_up, 20000), 1);
	if (!none) check("ZiFi32 found", wait_for(z_there, 20000), 1);
	check("ZiFi32 not joined (no esp32.net)", z_left(), 1);

	const char *av[] = { "Settings.mvx", "3", 0 };
	struct mv_locale_cfg lc = { .size = sizeof lc };   /* Н1.6: a local clock in UTC+3 (the network's time + 3 h) */
	mv_locale_get(&lc);
	lc.rtc = MV_RTC_LOCAL;
	lc.tz = 3 * 3600;
	check("locale: local clock, UTC+3", mv_locale_set(&lc), 0);
	struct mv_exec x = { sizeof x, "/disk/Programs/Settings.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	int came = 0;
	for (int k = 0; k < 1500 && !(came = win_at(SET_W, SET_H)); k++) quiet(10);
	check("Settings.mvx 3: its window", came, 1);
	if (!came) goto end;
	if (none) { quiet(2500); shot("s6"); goto close; }
	int64_t now = 0;
	check("mv_net_time (the ESP8266's SNTP)", mv_net_time(&now), 0);
	quiet(2500);                            /* the time over SNTP shown */
	shot("s1");

	click(190 + 80, 190 + 70 + 12);         /* ZiFi32: «Выбрать сеть…» */
	for (int k = 0; k < 300 && !win_at(DLG_W, DLG_H); k++) quiet(10);
	check("«Выбрать сеть…»: the dialog", win_at(DLG_W, DLG_H), 1);
	quiet(1500);                            /* the scan */
	click(200, 158);                        /* the password field */
	type("secret");
	quiet(400);
	shot("s2");
	click(335, 157);                        /* «показать» */
	shot("s3");
	click(200, 158);                        /* the field again (the focus on «показать») */
	sel_all(); type("bad");
	quiet(300);
	click(245, 288);                        /* «Подключить» */
	quiet(6000);
	check("the password \"bad\": not joined", z_left(), 1);
	check("  the dialog stays", win_at(DLG_W, DLG_H), 1);
	shot("s4");
	click(200, 158);
	sel_all(); type("secret");
	quiet(300);
	click(245, 288);
	check("\"secret\": joined", wait_for(z_joined, 25000), 1);
	check("  the dialog gone", wait_for(dlg_gone, 3000), 1);
	struct mv_net_status s = st();
	check("  ZiFi32's network: simnet", !strcmp(s.ssid[MV_NET_ESP32], "simnet"), 1);
	win_at(SET_W, SET_H);
	quiet(2500);
	shot("s5");
	click(190 + 158 + 50, 190 + 70 + 12);   /* «Отключить» */
	check("«Отключить»: ZiFi32 left", wait_for(z_left, 5000), 1);
	check("  ESP8266 still joined", e_up(), 1);
	check("joined elsewhere (not by Settings)", mv_net_join(MV_NET_ESP32, "simnet", "secret"), 0);
	quiet(2600);                            /* the page looks every 2 s */
	shot("s7");
	/* Н1.6 «Дата и время» — «Взять время» (sketch n16-time.png): the clock from the ESP8266's SNTP, local (zone 0) */
	click(80, 16 + 24);                     /* the side list's 2nd row */
	quiet(500);
	shot("s8");
	mv_clock_set(1000000000);               /* 2001: far off */
	quiet(300);
	click(190 + 140 + 70, 50 + 68 + 12);    /* «Взять время» */
	int64_t nt = 0;
	for (int k = 0; k < 150 && mv_clock() < 1700000000; k++) quiet(20);
	check("«Взять время»: the network's time", mv_net_time(&nt), 0);
	check("  the clock set from it + 3 h (+-5 s)", mv_clock() - nt - 3 * 3600 > -5 && mv_clock() - nt - 3 * 3600 < 5, 1);
	shot("s9");
close:
	win_at(SET_W, SET_H);
	say("EMU KEYS 224 26 26u 224u\n");      /* Ctrl+W */
	for (int k = 0; k < 300 && win_at(SET_W, SET_H); k++) quiet(10);
	check("Ctrl+W: the window gone", win_at(SET_W, SET_H), 0);
	quiet(300);
	check("  the program ended", __mv_alive(app), 0);
end:
	__mv_wm_quit(0);
	check("net ends", __mv_net_quit(), 0);
	say("N15NET END %d WRONG\n", bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
