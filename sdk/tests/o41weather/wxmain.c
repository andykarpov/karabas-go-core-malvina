/* О41 o41weather: the weather of the top bar (sketch o41-weather.png A, B2, C) in the emulator, in Russian, the dark
 * theme, against tests/o41weather/wxsrv.py (weather.cfg's server = it; the place made up). wm starts
 * /disk/System/Bin/weather.mvx -check (here 1 s after the start): weather.txt, the mark (frame w1: −3°); a click on it -
 * the popover (w2: now, today and 4 days from the 22nd), Esc / the mark again / a press outside: closed. Settings
 * "weather" (s1); «Найти» with "tri": the places (s2); the first one chosen: weather.cfg place = set, wm asks again for
 * its point (src set); °F: 26°; the mark off: hidden; a broken weather.txt: the forecast before kept. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "locale.h"
#include "net.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_net_start(void);
mv_err_t __mv_net_quit(void);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern uint32_t __mv_wm_wx_first_us, __mv_wm_wx_retry_us, __mv_wm_wx_asked;
extern int32_t __mv_wm_wx_fresh_s;
extern uint32_t __mv_wm_wx_load_us;
int __mv_wm_menu_open(void);
int __mv_wm_title_rect(const char *t, int32_t r[4]);
const char *__mv_wm_wx_text(void);
int32_t __mv_wm_wx_mid(void);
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
static void checks(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-72s %s / %s  %s\n", what, got, want, ok ? "ok" : "WRONG");
	if (!ok) bad++;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static void point(int x, int y, int buttons)
{
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(60);
}
static void click(int x, int y) { point(x, y, 1); point(x, y, 0); quiet(100); }
static void key(int k) { say("EMU KEYS %d %du\n", k, k); quiet(150); }
static void shot(const char *name)
{
	quiet(200);
	say("WXSHOT %s\n", name);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static int get_file(const char *p, char *b, int max)
{
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), n = 0;
	if (fd >= 0) { n = mv_read(fd, b, (uint32_t)max - 1); mv_close(fd); }
	if (n < 0) n = 0;
	b[n] = 0;
	return n;
}
static void put_file(const char *p, const char *s)
{
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0);
	if (fd >= 0) { mv_write(fd, s, (uint32_t)strlen(s)); mv_close(fd); }
}
static int until_text(const char *want, int ms)    /* the mark's text is want (ms at most) */
{
	for (int k = 0; k < ms / 20; k++) { if (!strcmp(__mv_wm_wx_text(), want)) return 1; quiet(20); }
	return 0;
}
static int weathers(void)                          /* weather.mvx processes still at work */
{
	uint32_t ids[64];
	int32_t n = mv_task_list(ids, 64), c = 0;
	for (int32_t k = 0; k < n && k < 64; k++) {
		struct mv_task_info ti = { .size = sizeof ti };
		if (mv_task_info((mv_tid_t)ids[k], &ti) == 0 && !strcmp(ti.name, "weather") && ti.state != MV_TASK_DONE) c++;
	}
	return c;
}
static char cfgbase[256];
static void cfg(const char *more)
{
	char b[512];
	snprintf(b, sizeof b, "%s%s", cfgbase, more);
	put_file("/disk/System/Settings/weather.cfg", b);
}
#define MINUS "\xE2\x88\x92"
#define DEG "\xC2\xB0"

int32_t k_init_task(void *arg)
{
	(void)arg;
	char b[4096];
	check("the fs task starts", __mv_fs_start(), 0);
	get_file("/disk/port.txt", b, sizeof b);
	long port = 0;
	sscanf(b, "%ld", &port);
	check("the server's port", port > 0, 1);
	snprintf(cfgbase, sizeof cfgbase, "server = http://localhost:%ld\n", port);
	cfg("");
	check("the net task starts", __mv_net_start(), 0);
	int up = 0;
	for (int k = 0; k < 1000 && !up; k++) {
		struct mv_net_status s = { .size = sizeof s };
		up = mv_net_status(&s) == 0 && (s.joined & 1);
		if (!up) quiet(20);
	}
	check("ESP8266 joined (simnet)", up, 1);
	__mv_wm_wx_first_us = 1000000;
	__mv_wm_wx_retry_us = 4000000;
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0); mv_font_open(0, 12, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	check("no mark before the forecast", __mv_wm_wx_mid(), -1);
	check("the forecast came: the mark −3°", until_text(MINUS "3" DEG, 30000), 1);
	quiet(6000);
	check("  asked once (fresh: not again after the retry's time)", (long)__mv_wm_wx_asked, 1);
	get_file("/disk/System/Settings/weather.txt", b, sizeof b);
	check("  weather.txt: fetched, the place by IP", !strncmp(b, "fetched ", 8) && strstr(b, "\nplace Лукоморье\nsrc ip\n") != 0, 1);
	shot("w1");
	say("WX pictures: the longest load step %lu us\n", (unsigned long)__mv_wm_wx_load_us);
	check("  the pictures: no load step over 30 ms", __mv_wm_wx_load_us > 0 && __mv_wm_wx_load_us < 30000, 1);

	static const char *const av1[] = { "weather", 0 }, *const av2[] = { "weather", "-find", "tri", 0 };
	const char *const *avs[2] = { av1, av2 };
	for (int k = 0; k < 2; k++) {
		int32_t fd = mv_open("/disk/wout.txt", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0);
		struct mv_exec x = { sizeof x, "/disk/System/Bin/weather.mvx", avs[k], 0, "/disk", { -1, fd, fd }, 0, MV_PRI_NORMAL, { 0 } };
		mv_tid_t t = mv_exec(&x);
		int32_t code = -1;
		check(k ? "weather -find tri: ended" : "weather: ended", t > 0 && mv_proc_wait(t, &code, 30000000) == t, 1);
		mv_close(fd);
		check("  exit 0", code, 0);
		get_file("/disk/wout.txt", b, sizeof b);
		if (!k) {
			check("  the place, by IP, the time", strstr(b, "Лукоморье (по IP) 18:00\n") != 0, 1);
			check("  now", strstr(b, "Сейчас " MINUS "3" DEG ", пасмурно; ощущается как " MINUS "8" DEG "\n") != 0, 1);
			check("  wind, humidity, pressure", strstr(b, "ветер 4 м/с СЗ, влажность 86 %, давление 752 мм\n") != 0, 1);
			check("  a day", strstr(b, "Вт 22.12  " MINUS "6" DEG " .. " MINUS "1" DEG "  снег, 2 мм\n") != 0, 1);
		} else check("  a place a line", strstr(b, "12.3456\t65.4321\tEtc/GMT-2\tТридевятое царство\tСказочная обл., Страна\n") != 0, 1);
	}

	int mx = __mv_wm_wx_mid();
	click(mx, 12);
	check("a click on the mark: the popover", __mv_wm_menu_open(), 6);
	shot("w2");
	get_file("/disk/System/Settings/weather.txt", b, sizeof b);
	mv_unlink("/disk/System/Settings/weather.txt");    /* as weather -check's rename: the old one gone first */
	quiet(600);
	check("no weather.txt a moment: still open", __mv_wm_menu_open(), 6);
	checks("  the mark kept", __mv_wm_wx_text(), MINUS "3" DEG);
	put_file("/disk/System/Settings/weather.txt", b);
	snprintf(b, sizeof b, "fetched %lld\nMW1 ok\nplace Лукоморье\nsrc ip\nat 2026-12-22 18:00\nnow t=-5.0 code=3 day=0\n", (long long)mv_clock());
	put_file("/disk/System/Settings/weather.new", b);
	mv_rename("/disk/System/Settings/weather.new", "/disk/System/Settings/weather.txt");
	check("a new forecast while open: −5°", until_text(MINUS "5" DEG, 3000), 1);
	check("  still open", __mv_wm_menu_open(), 6);
	key(41);
	check("Esc: closed", __mv_wm_menu_open(), 0);
	click(mx, 12);
	click(mx, 12);
	check("the mark again: closed", __mv_wm_menu_open(), 0);
	click(mx, 12);
	click(300, 400);
	check("a press outside: closed", __mv_wm_menu_open(), 0);


	static const char *const av[] = { "Settings", "weather", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Settings.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	mv_tid_t st = mv_exec(&x);
	int32_t W[4] = { 0, 0, 0, 0 };
	int on = 0;
	for (int k = 0; k < 400 && !(on = __mv_wm_title_rect("Настройки — Погода", W)); k++) quiet(20);
	check("Settings \"weather\": «Погода»", on, 1);
	quiet(800);
	int ox = W[0] + (W[2] - 658) / 2, oy = W[1] + W[3] - 414 - (W[2] - 658) / 2;   /* its content */
	shot("s1");
	click(ox + 190 + 300, oy + 50 + 78);    /* the field */
	key(0x17); key(0x15); key(0x0C);        /* tri */
	click(ox + 190 + 428, oy + 50 + 80);    /* «Найти» */
	quiet(6000);                            /* the work task's request */
	shot("s2");
	__mv_wm_wx_asked = 0;
	click(ox + 190 + 200, oy + 50 + 112);   /* the first place */
	quiet(600);
	get_file("/disk/System/Settings/weather.cfg", b, sizeof b);
	check("the first place chosen: weather.cfg", strstr(b, "place = set\nlat = 12.3456\nlon = 65.4321\nname = Тридевятое царство\n") != 0, 1);
	check("  the server line kept", strstr(b, cfgbase) != 0, 1);
	for (int k = 0; k < 300 && !strstr(b, "src set"); k++) { quiet(50); get_file("/disk/System/Settings/weather.txt", b, sizeof b); }
	check("  wm asked for its point: src set", strstr(b, "\nsrc set\n") != 0, 1);
	check("  asked once more", (long)__mv_wm_wx_asked, 1);
	click(ox + 190 + 228, oy + 50 + 228);   /* °F */
	check("°F: the mark 26°", until_text("26" DEG, 3000), 1);
	get_file("/disk/System/Settings/weather.cfg", b, sizeof b);
	check("  units = f", strstr(b, "\nunits = f\n") != 0, 1);
	shot("s3");
	click(ox + 190 + 158, oy + 50 + 10);    /* «значок и температура» off */
	check("the mark off: hidden", until_text("", 3000), 1);
	check("Settings ended", mv_task_kill(st), 0);
	quiet(300);
	click(ox + 190 + 158, oy + 50 + 10);    /* nothing there now */
	cfg("units = c\n");
	check("by IP, °C", until_text(MINUS "3" DEG, 3000), 1);
	put_file("/disk/System/Settings/weather.txt", "fetched 1\nMW1 limit\n");
	quiet(600);
	checks("a broken weather.txt: the forecast before kept", __mv_wm_wx_text(), MINUS "3" DEG);
	__mv_wm_wx_fresh_s = 1;
	check("the forecast old: the mark goes", until_text("", 3000), 1);
	__mv_wm_wx_fresh_s = 21600;
	check("  fresh again: back", until_text(MINUS "3" DEG, 3000), 1);
	__mv_wm_quit(0);                        /* no new weather.mvx after it */
	int left = weathers(), k61 = 0;
	for (; k61 < 1500 && weathers(); k61++) quiet(20);
	say("WX weather.mvx at the end: %d, waited %d ms\n", left, k61 * 20);
	check("weather.mvx ended before the network", weathers(), 0);   /* or its exit code 1 is the kernel's last: KERNEL HALT 1 */
	check("net ends", __mv_net_quit(), 0);
	say("O41WEATHER END %d WRONG\n", bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
