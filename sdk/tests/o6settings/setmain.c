/* О6.3 o6settings: Settings.mvx («Настройки», sketch o6-settings-pages.png) on o5term's disk with RU and UA keymaps,
 * no locale.cfg: started as the desktop starts it; Язык и клавиатура: UA on, RU off and on, Alt+Shift, English
 * (locale.cfg and mv_locale_get follow); Дата и время: the fields from the clock, edited (they stop running),
 * «Установить» (the clock set: local, offset 0), the clock to UTC, a zone; О системе; Ctrl+W.
 * The test sets the emulator's clock (a known date for the frames) and puts it back at the end.
 * Frames: setcheck.py draws the window from the run's SETSHOT lines. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "locale.h"
#include "ui.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern hw_win_t __mv_wm_hw[8];
extern int32_t __mv_wm_clock_delta;
int32_t __mv_wm_bar_minute(void);
const char *__mv_wm_bar_name(void);
const char *__mv_wm_text(uint32_t id, const char *def);
int __mv_wm_titled(const char *t);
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
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = got && !strcmp(got, want);
	say("%-60s %s / %s  %s\n", what, got ? got : "(none)", want, ok ? "ok" : "WRONG");
	if (!ok) bad++;
}
static const char *ktitle(uint32_t i) { static char b[48]; return mv_keymap_title(i, b, sizeof b) == 0 ? b : "?"; }
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static void point(int x, int y, int buttons)
{
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
static int cx, cy;                      /* the window's content on the screen */
static void click(int x, int y) { point(cx + x, cy + y, 1); point(cx + x, cy + y, 0); quiet(250); }
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(300); }
#define SET_W 660                       /* the window with its frame */
#define SET_H 440
static int set_at(void)
{
	for (int k = 0; k < 7; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == SET_W && __mv_wm_hw[k].h == SET_H) { cx = __mv_wm_hw[k].x + 1; cy = __mv_wm_hw[k].y + 25; return 1; }
	return 0;
}
static const char *slurp(const char *p)
{
	static char b[400];
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	b[n > 0 ? n : 0] = 0;
	return b;
}
#define CFG "/disk/System/Settings/locale.cfg"
static int cfg_has(const char *line) { const char *s = strstr(slurp(CFG), line); if (!s) say("  locale.cfg:\n%s\n", slurp(CFG)); return s != 0; }
static struct mv_locale_cfg loc(void) { struct mv_locale_cfg c = { .size = sizeof c }; mv_locale_get(&c); return c; }
mv_ui_t *__mv_ui_find(int32_t ww, int32_t wh);
void __mv_ui_dump(mv_ui_t *u, void (*out)(const char *line));
static void out_line(const char *l) { __mv_kdebug(l); }
/* the frame: its page, what it shows (setcheck.py draws it) */
static void shot(const char *name, const char *state)
{
	point(790, 590, 0);
	quiet(300);
	struct mv_os_info oi = { .size = sizeof oi };
	mv_os_info(&oi);
	mv_ui_t *su = __mv_ui_find(SET_W - 2, SET_H - 26);
	say("UISHOT %s %d %d %d %d\n", name, cx, cy, SET_W - 2, SET_H - 26);
	if (su) __mv_ui_dump(su, out_line);
	say("SETSHOT %s %u %s\n", name, (unsigned)oi.version | (unsigned)oi.patch << 16, state);   /* О16: the patch above */
	say("EMU SHOTS 1 %s\n", name);
	quiet(600);                             /* the dump's lines drain from the debug FIFO first: the frame is taken late */
}
static int64_t days_from(int32_t y, int32_t m, int32_t d)
{
	y -= m <= 2;
	int32_t era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
	int32_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return (int64_t)era * 146097 + doe - 719468;
}
static long near(int64_t got, int64_t want) { int64_t d = got - want; return d >= -3 && d <= 3; }

#define SIDE(k) click(80, 16 + 24 * (k))
#define CHK(k) click(338, 101 + 22 * (k))      /* a keymap's check box (3 keymaps: EN RU UA) */
#define SW(k) click(338, 179 + 24 * (k))       /* how they are switched */

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	int64_t clk0 = mv_clock();             /* put back at the end */
	uint64_t us0 = mv_time_us();
	const int64_t T0 = days_from(2026, 12, 7) * 86400 + 15 * 3600 + 42 * 60;
	mv_clock_set(T0);
	__mv_wm_clock_delta = 0;
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 18, MV_FONT_BOLD); mv_font_open(0, 12, 0);
	mv_font_open(0, 11, 0); mv_font_open(0, 11, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);
	struct mv_locale_cfg c = loc();
	check("locale.cfg of lang = ru only: the clock local", (long)c.rtc, MV_RTC_LOCAL);
	check("  lang ru", !strcmp(c.lang, "ru"), 1);
	check("  3 keymaps (EN, RU, UA)", mv_keymap_count(), 3);
	check_s("  RU's title in Russian", ktitle(1), "русская (ЙЦУКЕН)");

	const char *av[] = { "Settings.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Settings.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	uint64_t t0 = mv_time_us();
	mv_tid_t app = mv_exec(&x);
	int came = 0;
	for (int k = 0; k < 1500 && !(came = set_at()); k++) quiet(10);
	say("cost: Settings.mvx started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("Settings.mvx starts: its window 660 x 440", came, 1);
	if (!came) { struct mv_task_info ti = { sizeof ti }; say("settings: tid %ld, alive %d, info %ld\n", (long)app, __mv_alive(app), (long)mv_task_info(app, &ti)); for (int k = 0; k < 7; k++) say("hw %d: ctrl %x %d x %d\n", k, __mv_wm_hw[k].ctrl, __mv_wm_hw[k].w, __mv_wm_hw[k].h); }
	if (!came) goto end;
	quiet(400);
	shot("s1", "kbd");
	check_s("wm in Russian: the bar's name (Settings.mvx's catalog)", __mv_wm_bar_name(), "Настройки");
	check_s("  its catalog: Disk is Диск", __mv_wm_text(1, "Disk"), "Диск");

	/* Язык и клавиатура */
	CHK(2);
	check("UA ticked: keymaps EN RU UA", loc().keymaps == 7 && cfg_has("keymaps = EN RU UA"), 1);
	CHK(1);
	check("RU off: EN UA", loc().keymaps == 5 && cfg_has("keymaps = EN UA"), 1);
	CHK(1);
	CHK(0);
	check("EN: grey, stays on", loc().keymaps, 7);
	SW(1);
	check("Alt + Shift", loc().keysw == MV_KEYSW_ALT_SHIFT && cfg_has("keysw = alt+shift"), 1);
	click(400, 62);                         /* the language: its list, English */
	keys("81 81u 81 81u 81 81u 81 81u 81 81u 40 40u");
	check("Zhmerynian: lang zm", !strcmp(loc().lang, "zm") && cfg_has("lang = zm"), 1);
	quiet(100);
	check_s("  wm at once: the bar's name", __mv_wm_bar_name(), "Настройкі");
	check_s("  wm's own texts: Disk", __mv_wm_text(1, "Disk"), "Діск");
	check_s("  the keymaps' titles", ktitle(1), "руська (ЙЦУКЕН)");
	click(400, 62);
	keys("81 81u 81 81u 81 81u 81 81u 40 40u");
	check("Olbanian: lang ol", !strcmp(loc().lang, "ol") && cfg_has("lang = ol"), 1);
	click(400, 62);
	keys("81 81u 81 81u 81 81u 40 40u");
	check("Ukrainian: lang uk", !strcmp(loc().lang, "uk") && cfg_has("lang = uk"), 1);
	quiet(100);
	check_s("  the bar's name", __mv_wm_bar_name(), "Налаштування");
	click(400, 62);
	keys("81 81u 81 81u 40 40u");
	check("English: lang en", !strcmp(loc().lang, "en") && cfg_has("lang = en"), 1);
	quiet(100);
	check_s("  wm at once: the bar's name Settings (no catalog: the program's)", __mv_wm_bar_name(), "Settings");
	check_s("  wm's own texts English: Disk", __mv_wm_text(1, "Disk"), "Disk");
	check_s("  the keymaps' titles English", ktitle(1), "Russian (ЙЦУКЕН)");
	click(400, 263);                        /* the field to try them */
	keys("4 4u 5 5u");
	shot("s2", "kbd ab");

	/* Дата и время: the clock local (offset 0) */
	SIDE(2);
	mv_clock_set(T0 + 7200);                /* the fields run: 17:42 */
	quiet(600);
	shot("s3", "time 7 11 2026 17 42");
	check("  the window's title: Настройки — Дата и время", __mv_wm_titled("Настройки — Дата и время"), 1);
	click(330 + 44 - 8, 84 + 5);            /* the hour's ▲: 18, editing */
	click(400, 96);                         /* the minutes typed: 05 */
	keys("77 77u 42 42u 42 42u");
	keys("39 39u 34 34u");
	click(345, 62);                         /* the day typed: 31 */
	keys("77 77u 42 42u 42 42u");
	keys("32 32u 30 30u");
	click(430, 62);                         /* the month: февраля (the popup below, from the top) */
	point(790, 590, 0);
	for (int k = 0; k < 2; k++) { say("EMU KEYS 81 81u\n"); quiet(60); }
	keys("40 40u");
	mv_clock_set(T0 + 3 * 3600 + 120);      /* the clock goes on: the fields edited stay */
	quiet(700);
	shot("s4", "time 28 1 2026 18 05 edit");   /* 31 февраля: the day its last, 28 */
	click(551, 96);                         /* Установить */
	int64_t want = days_from(2026, 2, 28) * 86400 + 18 * 3600 + 5 * 60;
	check("Установить: the clock 28.02.2026 18:05 (local: as it is)", near(mv_clock(), want), 1);
	click(338, 188);                        /* по UTC */
	check("по UTC: rtc utc", loc().rtc == MV_RTC_UTC && cfg_has("rtc = utc"), 1);
	click(400, 216);                        /* the zone: its list (a popup over the page: the pointer off it), from the top 15 down: UTC+3 */
	point(790, 590, 0);
	for (int k = 0; k < 17; k++) { say("EMU KEYS 81 81u\n"); quiet(60); }   /* a key a line (the queue holds 16 events); the first lights none yet */
	keys("40 40u");
	c = loc();
	say("  tz %ld\n", (long)c.tz);
	check("a zone chosen: tz +3:00", (long)c.tz, 3 * 3600);
	check("  locale.cfg: tz = +03:00", cfg_has("tz = +03:00"), 1);
	check("  mv_tz_offset", mv_tz_offset(0), 3 * 3600);
	mv_clock_set(T0);
	quiet(600);
	shot("s5", "time 7 11 2026 18 42 utc");
	check("  the top bar's clock local too: 18:42", (long)__mv_wm_bar_minute(), (long)((T0 + 3 * 3600) / 60));
	click(330 + 44 - 8, 84 + 5);            /* the hour's ▲: 19:42 local, Установить: 16:42 UTC */
	click(551, 96);
	check("UTC+3: Установить 19:42: the clock 16:42 UTC", near(mv_clock(), T0 + 3600), 1);
	click(338, 164);                        /* по местному */
	check("по местному: rtc local, offset 0", loc().rtc == MV_RTC_LOCAL && mv_tz_offset(0) == 0, 1);

	/* О системе */
	/* Вид: the 2nd row: tests/o27look; Автозапуск: the 4th (no snd, no net in this kernel), empty: tests/o26auto has the rest */
	SIDE(4);                                /* the 5th */
	shot("s6", "about");
	check("  the top bar's clock: the board's as it is (local) 16:42", (long)__mv_wm_bar_minute(), (long)((T0 + 3600) / 60));
	check("  О системе: the program alive", __mv_alive(app), 1);
	keys("224 26 26u 224u");                /* Ctrl+W */
	for (int k = 0; k < 300 && set_at(); k++) quiet(10);
	check("Ctrl+W: the window gone", set_at(), 0);
	quiet(300);
	check("  the program ended", __mv_alive(app), 0);
	{                                       /* wm's «О Мальвине»: Settings.mvx about (s7: О системе) */
		const char *ab[] = { "Settings.mvx", "about", 0 };
		x.argv = ab;
		app = mv_exec(&x);
		came = 0;
		for (int k = 0; k < 1500 && !(came = set_at()); k++) quiet(10);
		check("Settings.mvx about: its window", came, 1);
		if (came) {
			quiet(400);
			shot("s7", "about");
			keys("224 26 26u 224u");
			for (int k = 0; k < 300 && set_at(); k++) quiet(10);
			quiet(300);
		}
		check("  the program ended", __mv_alive(app), 0);
	}
	say("locale.cfg:\n%s\n", slurp(CFG));
end:
	mv_clock_set(clk0 + (int64_t)((mv_time_us() - us0) / 1000000));   /* the clock back */
	say("O6SETTINGS END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
