/* Malvina OS: /disk/Programs/Settings.mvx, «Настройки» (О6.3, the sketch o6-settings-pages.png, layout B): the
 * sections at the left (ui's side list), a page at the right; no OK / Отмена: a choice is applied at once
 * (mv_locale_set writes locale.cfg), the date and time by «Установить» (mv_clock_set; while they are edited they do
 * not run). Pages: Язык и клавиатура (the language, the keymaps on, how they are switched, a field to try them),
 * Дата и время (the board's clock local or UTC, the zone only for UTC), Звук (О7.4, OS-API 67, sketch o7-media.png F:
 * only with snd running), Сеть (Н1.5, sketch n15-net.png: only with the net task; a block per module - ESP8266, ZiFi32 -,
 * «Выбрать сеть…» a dialog: the networks found, the password (MV_UI_SECRET), mv_net_join in a task of its own, so the
 * windows stay alive for its 20 s), Автозапуск (О26, sketch o26-autostart.png: autostart.cfg, os/wm/autostart.h),
 * О системе (read only).
 * argv[1]: the page to start on ("1".. its row in the side list; "about": О системе, wm's «О Мальвине»; "time", "kbd": the top
 * bar's menus, О39; the same as MV_EV_OPEN's text to the open Settings). The texts: English, the catalog "settings" (os/l10n.h; ru: apps/settings/ru.cat). */
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "locale.h"
#include "snd.h"
#include "net.h"
#include "l10n.h"
#include "about.h"
#include "sicons.h"
#include "nicons.h"
#include "aicon.h"
#include "vicon.h"
#include "wicon.h"
#include "os/mvx2info.h"
#include "autostart.h"
#include "mghttp.h"                     /* О41: the places on karabas.uk (apps/games/mghttp.c) */
#include "wxcore.h"

static mv_catalog_t *l10n_cat;

#define CW0 658                         /* the sketch's window 660 x 440: its content */
#define CH0 414
#define SIDE_W 170
#define PX 190                          /* a page's left */
#define PY 50                           /* its first row (its title above) */
#define NOTE 0                          /* a grey note: MV_UI_OFF label */

static mv_win_t *w;
static mv_ui_t *u;
static mv_font_t *b13, *b18, *r13;
static mv_surface_t *ic16, *logo;
static struct mv_locale_cfg cfg = { .size = sizeof cfg };
static int page = -1;

enum { P_KBD, P_TIME, P_SOUND, P_NET, P_START, P_ABOUT, P_LOOK, P_WEATHER, NPAGES };
static const struct mv_tstr ptitle[NPAGES] = { TS(1, "Language & keyboard"), TS(2, "Date and time"), TS(120, "Sound"), TS(130, "Network"), TS(180, "Startup"), TS(3, "About"), TS(196, "Appearance"), TS(212, "Weather") };
static const int picon[NPAGES] = { 0, 1, 3, 4, 5, 2, 6, 7 };   /* their squares in ic16 (sicon16, nicon16[0], aicon16, vicon16) */
static int pg[NPAGES], npg;             /* the pages in the side list (Звук: with snd, Сеть: with the net task) */

/* the pages: ui's tabs, off the window (not drawn, grey: no focus), switched by the side list: an element of page p
 * is shown with it only, one drawing a switch (mv_ui_show draws the window whole each time) */
static int32_t side, tabs;
static int32_t add_g(int p, uint16_t kind, uint16_t flags, int x, int y, int wd, const char *text, int32_t value, int32_t max, int32_t min, uint8_t group)
{
	struct mv_ui_item it = { sizeof it, kind, flags, (int16_t)x, (int16_t)y, (int16_t)wd, 0, (uint8_t)(p >= 0 ? p + 1 : 0), group,
	                         (int16_t)(p >= 0 ? tabs : 0), text, 0, value, max, 0, min };
	return mv_ui_add(u, &it);
}
static int32_t add(int p, uint16_t kind, uint16_t flags, int x, int y, int wd, const char *text, int32_t value, int32_t max, int32_t min)
{
	return add_g(p, kind, flags, x, y, wd, text, value, max, min, 0);
}
static int32_t label(int p, int x, int y, const char *t, int grey) { return add(p, MV_UI_LABEL, grey ? MV_UI_OFF : 0, x, y, 0, t, 0, 0, 0); }

/* ---------------------------------------------------------------- the language and the keymaps */
static int32_t lang_d, map_c[MV_KEYMAP_MAX], sw_r[3], nmaps;
static const char *const langs[] = { "Русский", "English", "Українська", "Олбанский", "Жмеринський" };   /* each in its own language: not translated */
static const char *const lang_id[] = { "ru", "en", "uk", "ol", "zm" };
#define NLANG ((int)(sizeof lang_id / sizeof lang_id[0]))

static void kbd_page(void)
{
	static char mt[MV_KEYMAP_MAX][64];
	label(P_KBD, PX, PY + 4, T(4, "System language:"), 0);
	lang_d = add(P_KBD, MV_UI_DROP, 0, PX + 140, PY, 200, "", 0, 0, 0);
	mv_ui_items(u, lang_d, langs, NLANG);
	label(P_KBD, PX, PY + 43, T(5, "Keymaps:"), 0);
	nmaps = mv_keymap_count();
	if (nmaps > MV_KEYMAP_MAX) nmaps = MV_KEYMAP_MAX;
	for (int32_t k = 0; k < nmaps; k++) {   /* "EN — English (US)"; EN always on (built in: its title here) */
		char n[8] = "", t[48] = "";
		mv_keymap_name((uint32_t)k, n, sizeof n);
		if (k) mv_keymap_title((uint32_t)k, t, sizeof t);
		else snprintf(t, sizeof t, "%s", T(15, "English (US)"));
		snprintf(mt[k], sizeof mt[k], t[0] ? "%s — %s" : "%s", n, t);
		map_c[k] = add(P_KBD, MV_UI_CHECK, k ? 0 : MV_UI_OFF, PX + 140, PY + 43 + 22 * k, 0, mt[k], 0, 0, 0);
	}
	int y = PY + 43 + 22 * nmaps + 12;
	label(P_KBD, PX, y, T(6, "Switch with:"), 0);
	static const char *const sw[] = { "Ctrl + Shift", "Alt + Shift", "Caps Lock" };
	for (int k = 0; k < 3; k++) sw_r[k] = add_g(P_KBD, MV_UI_RADIO, 0, PX + 140, y + 24 * k, 0, sw[k], 0, 0, 0, 1);
	y += 48 + 32;
	label(P_KBD, PX, y + 4, T(7, "Try them:"), 0);
	add(P_KBD, MV_UI_FIELD, 0, PX + 140, y, 260, "", 0, 0, 0);
	label(P_KBD, PX, y + 47, T(8, "The keymaps are the files /disk/System/Keymaps/*.kmap;"), 1);
	label(P_KBD, PX, y + 65, T(9, "EN is built in: the keyboard works without a disk."), 1);
	label(P_KBD, PX, y + 83, T(10, "The language: for the programs started after."), 1);
}
static void kbd_show(void)              /* the controls from cfg */
{
	int l = 1;                              /* one it does not know: English, as the programs show it */
	for (int k = 0; k < NLANG; k++) if (!strcmp(cfg.lang, lang_id[k])) l = k;
	mv_ui_set(u, lang_d, l);
	for (int32_t k = 0; k < nmaps; k++) mv_ui_set(u, map_c[k], k == 0 || (cfg.keymaps >> k & 1));
	for (int k = 0; k < 3; k++) mv_ui_set(u, sw_r[k], (uint32_t)k == cfg.keysw);
}

static void say_ok(const char *title, const char *text)
{
	static const char *const ok[] = { "OK" };
	mv_ui_alert(u, title, text, ok, 1);
}
static void about(void)
{
	const char *const what[] = { T(114, "The look, sound, network, clock and language"), 0 };
	mv_about_show(&(struct mv_about){ .title = T(113, "About"), .name = T(0, "Settings"), .version = T(115, "Version %s"), .what = what });
}
static void tz_show(void);
static void decor(void);
static void apply(void)                 /* cfg written; refused: as it is again */
{
	mv_err_t r = mv_locale_set(&cfg);
	if (r < 0) {
		say_ok(T(0, "Settings"), T(11, "Could not save the settings (locale.cfg)."));
		cfg.size = sizeof cfg;
		mv_locale_get(&cfg);
		kbd_show();
		tz_show();
	}
}

/* ---------------------------------------------------------------- the date and time */
static int32_t day_n, mon_d, year_n, hour_n, min_n, set_b, rtc_r[2], tz_l, tz_d, tz_note, nt_l, nt_b, nt_s;
static int nt_state = -1;                /* Н1.6 «Взять время»: 0 no network, 1 ready, 2 asking, 3 set (nt_text) */
static char nt_text[64];
static int nt_pending;                  /* the worker asked for the button */
static uint64_t nt_at;
static int editing;                     /* the fields changed by the user: they do not run until «Установить» */
static const struct mv_tstr month[12] = {   /* ru: of the month (the date's form) */
	TS(20, "January"), TS(21, "February"), TS(22, "March"), TS(23, "April"), TS(24, "May"), TS(25, "June"),
	TS(26, "July"), TS(27, "August"), TS(28, "September"), TS(29, "October"), TS(30, "November"), TS(31, "December") };
#define NZONE 28                        /* UTC-12 .. UTC+14 and the file's own (not a whole hour) */
static int32_t zone[NZONE], nzone;
static char ztext[NZONE][48];
static const struct mv_tstr city[27] = {   /* UTC-12 .. UTC+14; { 0, "" }: none */
	{ 0, "" }, { 0, "" }, TS(42, "Hawaii"), TS(43, "Alaska"), TS(44, "Los Angeles"), TS(45, "Denver"),
	TS(46, "Mexico City, Chicago"), TS(47, "New York"), TS(48, "Halifax"), TS(49, "Buenos Aires"), { 0, "" },
	TS(51, "Azores"), TS(52, "London, Lisbon"), TS(53, "Belgrade, Warsaw"), TS(54, "Kyiv, Athens"),
	TS(55, "Moscow, Istanbul"), TS(56, "Samara, Baku"), TS(57, "Yekaterinburg"), TS(58, "Omsk"), TS(59, "Novosibirsk"),
	TS(60, "Irkutsk, Beijing"), TS(61, "Yakutsk, Tokyo"), TS(62, "Vladivostok"), TS(63, "Magadan"), TS(64, "Kamchatka"),
	TS(65, "Tonga"), TS(66, "Kiribati") };

static int64_t days_from(int32_t y, int32_t m, int32_t d)   /* days since 1970-01-01 (H. Hinnant's) */
{
	y -= m <= 2;
	int32_t era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
	int32_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return (int64_t)era * 146097 + doe - 719468;
}
static void civil(int32_t z, int32_t *y, int32_t *m, int32_t *d)   /* days since 1970 (>= 0): the date (32-bit: no __divdi3 in c.lib) */
{
	z += 719468;
	int32_t era = z / 146097, doe = z - era * 146097;
	int32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	int32_t mp = (5 * doy + 2) / 153;
	*d = doy - (153 * mp + 2) / 5 + 1;
	*m = mp < 10 ? mp + 3 : mp - 9;
	*y = yoe + era * 400 + (*m <= 2);
}
static int32_t mdays(int32_t m, int32_t y)
{
	static const uint8_t n[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	return m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : n[m - 1];
}
static void zone_text(char *b, uint32_t n, int32_t s)   /* "UTC+3 — Moscow, Istanbul", "UTC−3:30" */
{
	int32_t a = s < 0 ? -s : s, h = a / 3600, m = a / 60 % 60;
	char t[16];
	if (!s) strcpy(t, "UTC");
	else if (m) snprintf(t, sizeof t, "UTC%s%ld:%02ld", s < 0 ? "\xE2\x88\x92" : "+", (long)h, (long)m);
	else snprintf(t, sizeof t, "UTC%s%ld", s < 0 ? "\xE2\x88\x92" : "+", (long)h);
	const struct mv_tstr *ct = &city[s / 3600 + 12];
	const char *c = !m && ct->s[0] ? TT(*ct) : "";
	snprintf(b, n, c[0] ? "%s — %s" : "%s", t, c);
}
static void zones(void)                 /* the list: the whole hours and cfg.tz in its place */
{
	static const char *r[NZONE];
	nzone = 0;
	for (int32_t h = -12; h <= 14; h++) {
		int32_t s = h * 3600;
		if (cfg.tz % 3600 && cfg.tz > s - 3600 && cfg.tz < s) zone[nzone++] = cfg.tz;
		zone[nzone++] = s;
	}
	for (int32_t k = 0; k < nzone; k++) {
		zone_text(ztext[k], sizeof ztext[k], zone[k]);
		r[k] = ztext[k];
	}
	mv_ui_items(u, tz_d, r, (uint32_t)nzone);
}
static void tz_show(void)
{
	int utc = cfg.rtc == MV_RTC_UTC;
	mv_ui_set(u, rtc_r[0], !utc);
	mv_ui_set(u, rtc_r[1], utc);
	zones();
	for (int32_t k = 0; k < nzone; k++) if (zone[k] == cfg.tz) mv_ui_set(u, tz_d, k);
	mv_ui_show(u, tz_note, !utc);   /* Н1.6: the zone always (the network's time is UTC), a local clock: why */
	if (page == P_TIME) decor();    /* the window drawn again (by mv_ui_show): the title, the dot */
}

static void time_page(void)
{
	label(P_TIME, PX, PY + 4, T(70, "Date:"), 0);
	day_n = add(P_TIME, MV_UI_NUMBER, 0, PX + 140, PY, 44, "", 1, 31, 1);
	mon_d = add(P_TIME, MV_UI_DROP, 0, PX + 190, PY, 110, "", 0, 0, 0);
	static const char *mn[12];
	for (int k = 0; k < 12; k++) mn[k] = TT(month[k]);
	mv_ui_items(u, mon_d, mn, 12);
	year_n = add(P_TIME, MV_UI_NUMBER, 0, PX + 306, PY, 60, "", 2026, 2099, 1980);
	label(P_TIME, PX, PY + 38, T(71, "Time:"), 0);
	hour_n = add(P_TIME, MV_UI_NUMBER, 0, PX + 140, PY + 34, 44, "", 0, 23, 0);
	label(P_TIME, PX + 188, PY + 38, ":", 0);
	min_n = add(P_TIME, MV_UI_NUMBER, 0, PX + 196, PY + 34, 44, "", 0, 59, 0);
	set_b = add(P_TIME, MV_UI_BUTTON, 0, PX + 306, PY + 34, 110, T(72, "Set"), 0, 0, 0);
	/* Н1.6 (sketch n16-time.png): the network's time (SNTP of the ESP8266), as date -n */
	nt_l = label(P_TIME, PX, PY + 72, T(161, "From the network:"), 0);
	nt_b = add(P_TIME, MV_UI_BUTTON, 0, PX + 140, PY + 68, 140, T(162, "Get the time"), 0, 0, 0);
	nt_s = label(P_TIME, PX + 300, PY + 72, "", 1);
	label(P_TIME, PX, PY + 106, T(73, "Board's clock:"), 0);
	const char *rt[] = { T(74, "in local time (as the other cores)"), T(75, "in UTC") };
	for (int k = 0; k < 2; k++) rtc_r[k] = add_g(P_TIME, MV_UI_RADIO, 0, PX + 140, PY + 106 + 24 * k, 0, rt[k], 0, 0, 0, 2);
	tz_l = label(P_TIME, PX, PY + 158, T(76, "Time zone:"), 0);
	tz_d = add(P_TIME, MV_UI_DROP, 0, PX + 140, PY + 154, 250, "", 0, 0, 0);
	tz_note = label(P_TIME, PX + 140, PY + 184, T(163, "not needed by the board's clock: only for the time from the network"), 1);
	label(P_TIME, PX, PY + 219, T(78, "The date and time: by the Set button (while edited, the fields stop)"), 1);
	label(P_TIME, PX, PY + 237, T(79, "or Get the time; the rest at once. The clock is shared by all"), 1);
	label(P_TIME, PX, PY + 255, T(164, "the board's cores (MCU)."), 1);
}
static int64_t now_local(void) { int64_t t = mv_clock(); return t + mv_tz_offset(t); }
static void time_show(void)             /* the fields from the clock (not while edited) */
{
	if (editing) return;
	int64_t n = now_local();
	uint64_t t = n > 0 ? (uint64_t)n : 0;
	uint32_t d = (uint32_t)(t / 86400u);
	int32_t s = (int32_t)(t - (uint64_t)d * 86400u), y, m, dd;
	civil((int32_t)d, &y, &m, &dd);
	mv_ui_set(u, day_n, dd);
	mv_ui_set(u, mon_d, m - 1);
	mv_ui_set(u, year_n, y);
	mv_ui_set(u, hour_n, s / 3600);
	mv_ui_set(u, min_n, s / 60 % 60);
}
static void day_fit(void)               /* 31 in a month of 30: its last day */
{
	int32_t n = mdays(mv_ui_get(u, mon_d) + 1, mv_ui_get(u, year_n));
	if (mv_ui_get(u, day_n) > n) mv_ui_set(u, day_n, n);
}
static void time_set(void)
{
	day_fit();
	int64_t t = days_from(mv_ui_get(u, year_n), mv_ui_get(u, mon_d) + 1, mv_ui_get(u, day_n)) * 86400 +
	            mv_ui_get(u, hour_n) * 3600 + mv_ui_get(u, min_n) * 60;
	mv_err_t r = mv_clock_set(t - mv_tz_offset(t));   /* the clock: UTC or local as cfg.rtc says (offset 0) */
	editing = 0;
	if (r < 0) say_ok(TT(ptitle[P_TIME]), T(80, "The board's clock is not set."));
	time_show();
}

static int nt_ready(void)               /* the ESP8266 joined: it has the SNTP time */
{
	struct mv_net_status st = { .size = sizeof st };
	return mv_net_status(&st) == 0 && (st.joined >> MV_NET_ESP8266 & 1);
}
static void nt_show(int st)             /* the button and the line by the state */
{
	if (st == nt_state) return;
	nt_state = st;
	mv_ui_enable(u, nt_l, st != 0);
	mv_ui_enable(u, nt_b, st == 1 || st == 3);
	mv_ui_text(u, nt_s, st == 0 ? T(165, "no network (the page Network)") : st == 1 ? T(166, "SNTP over the ESP8266")
	                  : st == 2 ? T(167, "asking the module…") : nt_text);
	mv_ui_enable(u, nt_s, st == 3);         /* the result black, the rest grey */
	decor();
}
static void nt_got(int32_t r, int64_t t)        /* the worker's answer: the clock set (UTC + the zone with a local clock) */
{
	if (r == 0) {
		int local = cfg.rtc != MV_RTC_UTC;
		r = mv_clock_set(t + (local ? cfg.tz : 0));
	}
	if (r < 0) {
		nt_show(nt_ready());
		say_ok(TT(ptitle[P_TIME]), T(168, "The network gave no time."));
		return;
	}
	editing = 0;
	time_show();
	int64_t n = now_local();
	int32_t sd = (int32_t)(((n % 86400) + 86400) % 86400);
	if (cfg.rtc == MV_RTC_UTC)      /* the seconds; a local clock: the zone taken instead (the line's room) */
		snprintf(nt_text, sizeof nt_text, T(169, "set: %02ld:%02ld:%02ld"), (long)(sd / 3600), (long)(sd / 60 % 60), (long)(sd % 60));
	else {
		char z[16];
		int32_t a = cfg.tz < 0 ? -cfg.tz : cfg.tz;
		if (!a) snprintf(z, sizeof z, "UTC");
		else if (a % 3600) snprintf(z, sizeof z, "UTC%c%ld:%02ld", cfg.tz < 0 ? '-' : '+', (long)(a / 3600), (long)(a / 60 % 60));
		else snprintf(z, sizeof z, "UTC%c%ld", cfg.tz < 0 ? '-' : '+', (long)(a / 3600));
		snprintf(nt_text, sizeof nt_text, T(170, "set: %02ld:%02ld (%s)"), (long)(sd / 3600), (long)(sd / 60 % 60), z);
	}
	nt_state = -1;
	nt_show(3);
	mv_ui_focus(u, nt_b);                   /* back on the button (off while asking) */
}

/* ---------------------------------------------------------------- about */
static int32_t about_l[6], mem_p;
static void size_text(char *b, uint32_t n, uint64_t v)   /* "4 MB", "1.3 MB", "780 KB" (a no-break space) */
{
	if (v < 1024 * 1024) { snprintf(b, n, T(90, "%lu\xC2\xA0KB"), (unsigned long)((v + 1023) >> 10)); return; }
	uint32_t t = (uint32_t)(((v >> 10) * 10 + 512) >> 10);   /* tenths of a MB */
	if (t >= 100 || t % 10 == 0) snprintf(b, n, T(91, "%lu\xC2\xA0MB"), (unsigned long)((t + 5) / 10));
	else snprintf(b, n, T(92, "%lu.%lu\xC2\xA0MB"), (unsigned long)(t / 10), (unsigned long)(t % 10));
}
static void about_page(void)
{
	about_l[0] = label(P_ABOUT, PX + 64, PY + 33, "", 1);   /* the version's line under the name (the name: drawn, 18 bold) */
	const char *what[] = { T(93, "CPU:"), T(94, "Board:"), T(95, "Memory:"), T(96, "Video:"), T(97, "Disk:") };
	int y = PY + 77;
	for (int k = 0; k < 5; k++) {
		label(P_ABOUT, PX, y, what[k], 1);
		about_l[k + 1] = label(P_ABOUT, PX + 100, y, "", 0);
		if (k == 2) { mem_p = add(P_ABOUT, MV_UI_PROGRESS, 0, PX + 100, y + 19, 200, "", 0, 100, 0); y += 18; }
		y += 24;
	}
}
static void about_show(void)
{
	struct mv_os_info oi = { .size = sizeof oi };
	struct mv_mem_info mi = { .size = sizeof mi };
	struct mv_volume v = { .size = sizeof v };
	char b[80], s1[24], s2[24];
	mv_os_info(&oi);
	mv_mem_info(&mi);
	if (oi.release) snprintf(b, sizeof b, T(98, "build %u"), (unsigned)oi.release);   /* О15.6 */
	else if (oi.build) snprintf(b, sizeof b, T(98, "build %u"), (unsigned)oi.build);
	else b[0] = 0;
	mv_ui_text(u, about_l[0], b);
	snprintf(b, sizeof b, T(99, "TG68K (68000), %lu MHz"), (unsigned long)((oi.cpu_hz + 500000) / 1000000));
	mv_ui_text(u, about_l[1], b);
	struct mv_hw_info hi = { .size = sizeof hi };   /* О25: the board and the core's build (an old core: not known) */
	static const char *const BOARD[4] = { "Karabas", "Karabas Go", "Karabas Mini", "Karabas Mini G" };
	mv_hw_info(&hi);
	if (hi.build[0]) snprintf(b, sizeof b, T(171, "%s, core %s"), BOARD[hi.board < 4 ? hi.board : 0], hi.build);
	else snprintf(b, sizeof b, "%s", BOARD[hi.board < 4 ? hi.board : 0]);
	mv_ui_text(u, about_l[2], b);
	size_text(s1, sizeof s1, mi.sram_total); size_text(s2, sizeof s2, mi.sram_total - mi.sram_free);
	snprintf(b, sizeof b, T(100, "%s SRAM: %s used"), s1, s2);
	mv_ui_text(u, about_l[3], b);
	mv_ui_set(u, mem_p, mi.sram_total ? (int32_t)((uint64_t)(mi.sram_total - mi.sram_free) * 100 / mi.sram_total) : 0);
	size_text(s1, sizeof s1, mi.vram_total); size_text(s2, sizeof s2, mi.vram_total - mi.vram_free);
	snprintf(b, sizeof b, T(101, "%s SDRAM: %s used"), s1, s2);
	mv_ui_text(u, about_l[4], b);
	if (mv_volume_info(1, &v) == 0) {
		size_text(s1, sizeof s1, v.total_bytes); size_text(s2, sizeof s2, v.free_bytes);
		snprintf(b, sizeof b, T(102, "%s: %s, %s free"), v.mount, s1, s2);
	} else snprintf(b, sizeof b, "%s", T(103, "/disk: none"));
	mv_ui_text(u, about_l[5], b);
}

/* ---------------------------------------------------------------- the sound (OS-API 67) */
static struct mv_snd_cfg sc = { .size = sizeof sc };
static int32_t vol_s, vol_l, midi_s, midi_l, beep_c, icon_c, thru_c, test_b, out_l;
static int sc_dirty;                    /* a slider moved: mv_snd_set 300 ms after its last move (not a file a step) */
static uint64_t sc_at;
static int32_t pct(uint32_t master) { return (int32_t)((master * 100 + 128) / 256); }
static void sound_page(void)            /* o7-media.png F; «Линейный вход» not (the user: later, with the RTL) */
{
	label(P_SOUND, PX, PY + 18, T(121, "Master volume"), 0);
	vol_s = add(P_SOUND, MV_UI_SLIDER, 0, PX + 210, PY + 18, 180, "", 0, 100, 0);
	vol_l = label(P_SOUND, PX + 404, PY + 18, "", 1);
	label(P_SOUND, PX, PY + 58, T(122, "MIDI synthesizer (SAM2695)"), 0);
	midi_s = add(P_SOUND, MV_UI_SLIDER, 0, PX + 210, PY + 58, 180, "", 0, 100, 0);
	midi_l = label(P_SOUND, PX + 404, PY + 58, "", 1);
	beep_c = add(P_SOUND, MV_UI_CHECK, 0, PX, PY + 100, 0, T(123, "System sounds (error, warning)"), 0, 0, 0);
	icon_c = add(P_SOUND, MV_UI_CHECK, 0, PX, PY + 136, 0, T(124, "The volume icon in the top bar"), 0, 0, 0);
	struct mv_hw_info hi = { .size = sizeof hi };
	mv_hw_info(&hi);
	thru_c = add(P_SOUND, MV_UI_CHECK, hi.features & MV_HW_MIDI ? 0 : MV_UI_OFF, PX, PY + 172, 0, T(172, "Play from a MIDI keyboard (while no program listens to it)"), 0, 0, 0);
	test_b = add(P_SOUND, MV_UI_BUTTON, 0, PX, PY + 218, 150, T(125, "Test the sound"), 0, 0, 0);
	out_l = label(P_SOUND, PX, PY + 258, "", 1);
}
static void sound_labels(void)
{
	char b[48];
	if (sc.mute) snprintf(b, sizeof b, "%s", T(126, "muted"));
	else snprintf(b, sizeof b, "%ld\xC2\xA0%%", (long)mv_ui_get(u, vol_s));
	mv_ui_text(u, vol_l, b);
	snprintf(b, sizeof b, "%ld\xC2\xA0%%", (long)mv_ui_get(u, midi_s));
	mv_ui_text(u, midi_l, b);
	struct mv_snd_info si = { .size = sizeof si };
	mv_snd_info(&si);
	char o[120];
	snprintf(o, sizeof o, T(127, "Output: 48 kHz, stereo, 16 bit; latency < 1 ms; streams: %lu of %lu"),
	         (unsigned long)si.streams, (unsigned long)si.streams_max);
	mv_ui_text(u, out_l, o);
}
static void sound_show(void)            /* the controls from the kernel's settings (the top bar may change them) */
{
	if (mv_snd_get(&sc)) return;
	mv_ui_set(u, vol_s, pct(sc.master));
	mv_ui_set(u, midi_s, (int32_t)sc.midi);
	mv_ui_set(u, beep_c, (int32_t)sc.beep);
	mv_ui_set(u, icon_c, (int32_t)sc.icon);
	mv_ui_set(u, thru_c, sc.thru != 0);
	sound_labels();
}
static void sound_apply(void)           /* the settings at once; the file: refused, said */
{
	sc_dirty = 0;
	if (mv_snd_set(&sc) < 0) say_ok(T(0, "Settings"), T(128, "Could not save the settings (sound.cfg)."));
}
static void sound_test(void)            /* a tone of its own, 0.4 s (not mv_beep: it sounds with the system sounds off) */
{
	struct mv_stream_new n = { sizeof n, 48000, 1, MV_SND_S16, 19200, 0 };
	mv_stream_t *st = mv_snd_open(&n);
	if (!st) { say_ok(T(0, "Settings"), T(129, "The sound is busy: two programs play already.")); return; }
	static int16_t f[19200];
	int32_t ph = 0;
	for (int32_t k = 0; k < 19200; k++) {   /* 660 Hz, a triangle; 10 ms in, the rest out */
		ph = (ph + 660 * 65536 / 48000) & 0xFFFF;
		int32_t tri = ph < 32768 ? ph - 16384 : 49152 - ph;   /* -16384..16384 */
		int32_t env = k < 480 ? k * 256 / 480 : (19200 - k) * 256 / (19200 - 480);
		f[k] = (int16_t)(tri * env / 512);
	}
	mv_snd_write(st, f, 19200, MV_FOREVER);
	mv_snd_close(st);                       /* what is queued plays */
	sound_labels();
}


/* ---------------------------------------------------------------- the network (Н1.5, sketch n15-net.png) */
#define C_OK TH(0xFF2E8C46u, 0xFF6CC88Au)
#define C_WAIT TH(0xFFD6A028u, 0xFFE6B45Au)
#define C_NONE TH(0xFFBEC2C8u, TD_OFF)
#define C_BAD TH(0xFFC4342Cu, 0xFFF08078u)
#define C_DIM TH(0xFF606874u, TD_DIM)
static struct mv_net_status ns = { .size = sizeof ns };
static int has_net, ns_ok;
static int32_t nm_what[2], nm_state[2], nm_al[2], nm_av[2], nm_ll, nm_lv, nm_pick[2], nm_leave[2], nm_note, nm_note2;
static int nm_vis[2] = { -1, -1 };      /* shown: 0 none, 1 not joined, 2 joined */
static const int nm_y[2] = { PY + 4, PY + 140 };
static const char *const mod_name[2] = { "Wi-Fi ESP8266", "ZiFi32 (ESP32)" };
static uint64_t ns_at;
static char net_time[48];
static int64_t net_delta;              /* the module's time - the board's clock (the line goes on with the clock) */
static int has_time;

/* the work of a task of its own: scan, join, leave, the time (each takes seconds; the windows go on) */
static volatile int w_busy, w_done;
static volatile int32_t w_res;
static int w_op, w_mod;
static mv_tid_t w_tid = -1;
static char w_ssid[36], w_pwd[68];
static struct mv_net_ap w_ap[24];
static int64_t w_time;
enum { W_SCAN = 1, W_JOIN, W_LEAVE, W_TIME, W_PLACE };
static int32_t wx_place_work(void);
static void wx_found_now(void);
static int32_t worker(void *arg)
{
	(void)arg;
	int32_t r = MV_EINVAL;
	switch (w_op) {
	case W_SCAN: r = mv_net_scan((uint32_t)w_mod, w_ap, sizeof w_ap / sizeof w_ap[0]); break;
	case W_JOIN: r = mv_net_join((uint32_t)w_mod, w_ssid, w_pwd); break;
	case W_LEAVE: r = mv_net_join((uint32_t)w_mod, 0, 0); break;
	case W_TIME: r = mv_net_time(&w_time); break;
	case W_PLACE: r = wx_place_work(); break;
	}
	w_res = r;
	w_done = 1;
	return 0;
}
static void work_reap(void)
{
	if (w_tid >= 0 && w_done) {
		mv_task_wait(w_tid, 0, 0);
		w_tid = -1;
		w_busy = 0;
		if (w_op == W_TIME && nt_pending) { nt_pending = 0; nt_got(w_res, w_time); }   /* wherever reaped */
		if (w_op == W_TIME && w_res == 0) { net_delta = w_time - mv_clock(); has_time = 1; }   /* after the clock is set */
		if (w_op == W_PLACE) wx_found_now();   /* О41: the places found, wherever reaped */
	}
}
static int work(int op, int mod)
{
	work_reap();
	if (w_busy) return -1;
	w_op = op; w_mod = mod; w_done = 0; w_busy = 1;
	struct mv_spawn sp = { sizeof sp, worker, 0, 0, MV_PRI_NORMAL, { 0 }, "settings net" };
	w_tid = mv_task_spawn(&sp);
	if (w_tid < 0) { w_busy = 0; return -1; }
	return 0;
}

static void net_page(void)
{
	for (int m = 0; m < 2; m++) {
		int y = nm_y[m];
		nm_what[m] = label(P_NET, PX + 10 + (int)mv_text_width(b13, mod_name[m], -1), y, m ? T(132, "HTTPS, HTTP, gopher") : T(131, "sockets, up to 5 links"), 1);
		nm_state[m] = label(P_NET, PX + 18, y + 23, "", 0);
		nm_al[m] = label(P_NET, PX + 18, y + 43, T(133, "Address:"), 1);
		nm_av[m] = label(P_NET, PX + 118, y + 43, "", 0);
		nm_pick[m] = add(P_NET, MV_UI_BUTTON, 0, PX + 18, y + (m ? 70 : 90), 130, T(134, "Choose network…"), 0, 0, 0);
		nm_leave[m] = add(P_NET, MV_UI_BUTTON, 0, PX + 158, y + (m ? 70 : 90), 100, T(135, "Disconnect"), 0, 0, 0);
	}
	nm_ll = label(P_NET, PX + 18, nm_y[0] + 63, T(136, "Links:"), 1);
	nm_lv = label(P_NET, PX + 118, nm_y[0] + 63, "", 0);
	nm_note = label(P_NET, PX, nm_y[1] + 110, "", 1);
	nm_note2 = label(P_NET, PX, nm_y[1] + 128, "", 1);
}
static void net_decor(mv_surface_t *s)  /* the modules' names (bold), their state dots, the line between */
{
	for (int m = 0; m < 2; m++) {
		int there = ns_ok && (ns.modules >> m & 1), j = there && (ns.joined >> m & 1);
		mv_fill(s, &(mv_rect_t){ PX, (int16_t)(nm_y[m] - 2), (int16_t)(mv_text_width(b13, mod_name[m], -1) + 4), 20 }, TH(0xFFF7F7F7u, TD_PAGE));
		mv_text(s, b13, PX, nm_y[m] + 13, mod_name[m], -1, there ? TH(0xFF1E2228u, TD_TXT) : TH(0xFFA0A6AEu, TD_OFF));
		mv_fill(s, &(mv_rect_t){ PX + 2, (int16_t)(nm_y[m] + 27), 8, 8 }, !there ? C_NONE : j ? C_OK : C_WAIT);
	}
	mv_fill(s, &(mv_rect_t){ PX, (int16_t)(nm_y[1] - 10), CW0 - PX - 20, 1 }, TH(0xFFDCE0E6u, TD_SEP));
}
static void civil(int32_t z, int32_t *y, int32_t *m, int32_t *d);
static void net_time_text(void)         /* the time W_TIME got: local with the board's clock in UTC (its zone), else UTC */
{
	int utc = cfg.rtc == MV_RTC_UTC;
	int64_t t = mv_clock() + net_delta;
	t += utc ? mv_tz_offset(t) : 0;
	uint64_t ut = t > 0 ? (uint64_t)t : 0;
	uint32_t d = (uint32_t)(ut / 86400u);
	int32_t s = (int32_t)(ut - (uint64_t)d * 86400u), y, m, dd;
	civil((int32_t)d, &y, &m, &dd);
	snprintf(net_time, sizeof net_time, "%02ld.%02ld.%04ld %02ld:%02ld%s", (long)dd, (long)m, (long)y, (long)(s / 3600), (long)(s / 60 % 60), utc ? "" : " UTC");
}
static void net_show(void)              /* the state now (every 2 s while the page is shown) */
{
	ns.size = sizeof ns;
	ns_ok = mv_net_status(&ns) == 0;
	ns_at = mv_time_us();
	int redraw_all = 0;
	for (int m = 0; m < 2; m++) {
		int there = ns_ok && (ns.modules >> m & 1), j = there && (ns.joined >> m & 1), v = !there ? 0 : j ? 2 : 1;
		char b[80];
		if (!there) snprintf(b, sizeof b, "%s", ns_ok ? T(137, "Not on this board") : T(141, "The network does not run"));
		else if (j) snprintf(b, sizeof b, T(138, "Connected to «%s»"), ns.ssid[m]);
		else snprintf(b, sizeof b, "%s", w_busy && w_op == W_JOIN && w_mod == m ? T(139, "Connecting…") : T(140, "Not connected"));
		mv_ui_text(u, nm_state[m], b);
		mv_ui_enable(u, nm_state[m], there);
		uint32_t ip = ns.ip[m];
		snprintf(b, sizeof b, "%u.%u.%u.%u", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 255), (unsigned)(ip >> 8 & 255), (unsigned)(ip & 255));
		mv_ui_text(u, nm_av[m], b);
		if (v != nm_vis[m]) {           /* what is shown changed: the elements (each mv_ui_show draws the window) */
			nm_vis[m] = v;
			mv_ui_show(u, nm_al[m], v == 2);
			mv_ui_show(u, nm_av[m], v == 2);
			mv_ui_show(u, nm_pick[m], v != 0);
			mv_ui_show(u, nm_leave[m], v == 2);
			if (m == 0) { mv_ui_show(u, nm_ll, v == 2); mv_ui_show(u, nm_lv, v == 2); }
			redraw_all = 1;
		}
	}
	char b[200];                        /* (Cyrillic: two bytes a letter) */
	snprintf(b, sizeof b, T(142, "%lu of 5"), (unsigned long)ns.links);
	mv_ui_text(u, nm_lv, b);
	if (ns_ok && !(ns.modules >> MV_NET_ESP32 & 1)) snprintf(b, sizeof b, "%s", T(143, "Without ZiFi32, HTTPS is our own TLS over the ESP8266\n(slow: 9-60 s to connect)."));
	else if (has_time) { net_time_text(); snprintf(b, sizeof b, T(144, "Time from the network (SNTP over the ESP8266): %s."), net_time); }
	else b[0] = 0;
	char *nl = strchr(b, '\n');            /* two lines */
	mv_ui_text(u, nm_note2, nl ? nl + 1 : "");
	if (nl) *nl = 0;
	mv_ui_text(u, nm_note, b);
	(void)redraw_all;
	decor();
}

/* «Выбрать сеть…»: a dialog of its own; 1: joined */
#define DW 420
#define DH 316
static mv_win_t *dw;
static mv_ui_t *du;
static const char *d_status;
static mv_color_t d_col;
static void d_paint(void)               /* the status line(s): the program's (red for an error) */
{
	mv_surface_t *s = mv_win_surface(dw);
	if (!s) return;
	mv_fill(s, &(mv_rect_t){ 16, 186, DW - 32, 44 }, TH(0xFFF7F7F7u, TD_PAGE));
	if (d_status) {
		const char *nl = strchr(d_status, '\n');
		mv_text(s, r13, 16, 200, d_status, nl ? (int32_t)(nl - d_status) : -1, d_col);
		if (nl) mv_text(s, r13, 16, 218, nl + 1, -1, d_col);
	}
	mv_win_update(dw, &(mv_rect_t){ 16, 186, DW - 32, 44 });
}
static void d_say(const char *t, mv_color_t c) { d_status = t; d_col = c; d_paint(); }
static int choose(int m)
{
	char title[64];
	snprintf(title, sizeof title, T(145, "Network for %s"), mod_name[m]);
	struct mv_win_new n = { sizeof n, title, MV_WIN_CENTER, MV_WIN_CENTER, DW, DH, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	if (!(dw = mv_win_open(&n))) return 0;
	mv_surface_t *ic = mv_surface_new(256, 16, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	if (!(du = mv_ui_new(dw)) || !ic) { if (du) mv_ui_free(du); if (ic) mv_surface_free(ic); mv_win_close(dw); return 0; }
	for (int k = 0; k < 10; k++) {          /* all greys: turned over in the dark theme, so the bars that are off stay dim (th_put would not) */
		static uint16_t b[16 * 16];
		for (int i = 0; i < 16 * 16; i++) {
			uint32_t v = nicon16[1 + k][i], r = 16 - (v >> 8 & 15), g = 16 - (v >> 4 & 15), c = 16 - (v & 15);
			b[i] = (uint16_t)(!th_look.dark ? v : (v & 0xF000) | (r > 15 ? 15 : r) << 8 | (g > 15 ? 15 : g) << 4 | (c > 15 ? 15 : c));
		}
		mv_put(ic, 16 * k, 0, b, 16, 16, 32, MV_FMT_ARGB4444);
	}
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_LABEL, 0, 16, 14, 200, 0, 0, 0, 0, T(146, "Networks found:"), 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, 0, DW - 16 - 100, 8, 100, 0, 0, 0, 0, T(147, "Refresh"), 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_LIST, 0, 16, 40, DW - 32, 92, 0, 0, 0, "", 0, -1, 0, 0, 0 },
		{ sizeof it[0], MV_UI_LABEL, 0, 16, 150, 70, 0, 0, 0, 0, T(148, "Password:"), 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_FIELD, MV_UI_SECRET, 86, 146, 230, 0, 0, 0, 0, "", 0, 0, 63, 0, 0 },
		{ sizeof it[0], MV_UI_CHECK, 0, 328, 150, 0, 0, 0, 0, 0, T(149, "show"), 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_PROGRESS, MV_UI_HIDDEN, 16, 206, DW - 32, 14, 0, 0, 0, "", 0, 0, 200, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_DEFAULT, DW - 15 - 210, DH - 40, 100, 0, 0, 0, 0, T(150, "Connect"), 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_CANCEL, DW - 15 - 100, DH - 40, 100, 0, 0, 0, 0, T(151, "Cancel"), 0, 0, 0, 0, 0 },
	};
	int32_t id[9];
	for (int k = 0; k < 9; k++) id[k] = mv_ui_add(du, &it[k]);
	int32_t refresh = id[1], list = id[2], pwd = id[4], showc = id[5], prog = id[6], ok = id[7], cancel = id[8];
	mv_ui_icons(du, list, ic);
	mv_ui_enable(du, ok, 0);
	mv_ui_draw(du);
	static struct mv_ui_row rows[24];
	int32_t nap = 0, joined = 0, joining = 0;
	uint64_t t0 = 0;
	if (work(W_SCAN, m) == 0) d_say(T(152, "Looking for networks…"), C_DIM);
	else d_say(T(153, "Busy: try again in a moment."), C_DIM);
	int scanning = w_busy && w_op == W_SCAN;
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	for (;;) {
		uint32_t to = mv_ui_timeout(du);
		if (to > 100000) to = 100000;
		int got = mv_event(&e, to) == 1;
		if (got && e.win != dw) {       /* the main window: its page's state goes on */
			if (e.win == w && e.type == MV_EV_CLOSE) break;
			if (e.win == w) mv_ui_event(u, &e, &a);
			continue;
		}
		if (got && e.type == MV_EV_CLOSE) break;
		if (w_done && (scanning || joining)) {
			int32_t r = w_res;
			int op = w_op;
			work_reap();
			if (op == W_SCAN) {
				scanning = 0;
				nap = r > 0 ? (r < 24 ? r : 24) : 0;
				int sel = nap ? 0 : -1;
				for (int k = 0; k < nap; k++) {
					int lv = w_ap[k].rssi >= -55 ? 4 : w_ap[k].rssi >= -65 ? 3 : w_ap[k].rssi >= -75 ? 2 : w_ap[k].rssi >= -85 ? 1 : 0;
					rows[k] = (struct mv_ui_row){ w_ap[k].ssid, 0, (w_ap[k].secure ? 5 : 0) + lv, 0 };
					if (ns_ok && !strcmp(w_ap[k].ssid, ns.ssid[m])) sel = k;
				}
				mv_ui_rows(du, list, rows, (uint32_t)nap);
				mv_ui_set(du, list, sel);
				mv_ui_enable(du, ok, sel >= 0);
				mv_ui_enable(du, pwd, sel >= 0 && w_ap[sel].secure);
				if (r < 0) d_say(T(154, "Could not look for networks: the module does not answer."), C_BAD);
				else if (!nap) d_say(T(155, "No networks found."), C_DIM);
				else d_say(T(156, "The network and the password are kept: Malvina joins it at the start."), C_DIM);
				if (sel >= 0 && w_ap[sel].secure) mv_ui_focus(du, pwd);
			} else {
				joining = 0;
				mv_ui_show(du, prog, 0);
				mv_ui_enable(du, ok, 1);
				mv_ui_enable(du, refresh, 1);
				if (r == 0) { joined = 1; break; }
				d_say(r == MV_EACCES || r == MV_ENOENT ? T(157, "Not connected: a wrong password\nor the network is out of reach.")
				      : r == MV_ETIMEDOUT ? T(158, "Not connected: no answer in 20 s.") : T(159, "Not connected: the module does not answer."), C_BAD);
			}
		}
		if (joining) mv_ui_set(du, prog, (int32_t)((mv_time_us() - t0) / 100000 > 200 ? 200 : (mv_time_us() - t0) / 100000));
		if (mv_ui_event(du, got ? &e : 0, &a) != 1) continue;
		if (a.id == cancel && a.what == MV_UI_PRESS) break;
		if (a.id == showc && a.what == MV_UI_CHANGE) { mv_ui_secret(du, pwd, !a.value); continue; }
		if (a.id == list && a.what == MV_UI_CHANGE && a.value >= 0 && a.value < nap) {
			mv_ui_enable(du, pwd, w_ap[a.value].secure);
			mv_ui_enable(du, ok, !joining);
			continue;
		}
		if (a.id == refresh && a.what == MV_UI_PRESS && !w_busy) {
			if (work(W_SCAN, m) == 0) { scanning = 1; d_say(T(152, "Looking for networks…"), C_DIM); }
			continue;
		}
		if ((a.id == ok && a.what == MV_UI_PRESS) || (a.id == pwd && a.what == MV_UI_ENTER)) {
			int32_t k = mv_ui_get(du, list);
			if (k < 0 || k >= nap || w_busy) continue;
			snprintf(w_ssid, sizeof w_ssid, "%s", w_ap[k].ssid);
			w_pwd[0] = 0;
			if (w_ap[k].secure) mv_ui_text_get(du, pwd, w_pwd, sizeof w_pwd);
			if (work(W_JOIN, m) < 0) continue;
			joining = 1;
			t0 = mv_time_us();
			mv_ui_enable(du, ok, 0);
			mv_ui_enable(du, refresh, 0);
			mv_ui_set(du, prog, 0);
			mv_ui_show(du, prog, 1);
			static char msg[96];
			snprintf(msg, sizeof msg, T(160, "Connecting to «%s»…"), w_ssid);
			d_say(msg, TH(0xFF1E2228u, TD_TXT));
		}
	}
	memset(w_pwd, 0, sizeof w_pwd);         /* not kept here (the module / esp32.net keep it) */
	mv_ui_free(du);
	du = 0;
	mv_surface_free(ic);
	mv_win_close(dw);
	dw = 0;
	return joined;
}

/* ---------------------------------------------------------------- Автозапуск (О26) */
#define PROGS 48                        /* as the menu "Программы" shows */
struct prog { char path[AS_PATH], name[48]; };
static struct as_list as;               /* as shown */
static uint64_t as_at;                  /* when it was read */
static int as_bad;                      /* the file cannot be read: nothing is changed */
static struct prog progs[PROGS];
static int nprogs;
static int32_t as_t, as_b[4];           /* the table; Добавить, Убрать, Выше, Ниже */
static mv_surface_t *as_ic;             /* 16 a row: 0..15 the list's, 16..63 the dialog's */

static int32_t icon_put(int32_t k, const uint16_t *px)   /* its square, -1: no icon of its own */
{
	int any = 0;
	for (int i = 0; i < 256 && !any; i++) any = px[i] != 0;
	if (!any || !as_ic) return -1;
	mv_put(as_ic, 16 * (k % 16), 16 * (k / 16), px, 16, 16, 32, MV_FMT_ARGB4444);
	return k;
}
static void start_page(void)
{
	as_ic = mv_surface_new(256, 64, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	struct mv_ui_item it = { sizeof it, MV_UI_TABLE, 0, PX, PY, 310, 204, P_START + 1, 0, (int16_t)tabs, "", T(183, "Nothing: an empty desktop"), -1, 0, 0, 0 };
	as_t = mv_ui_add(u, &it);
	const struct mv_ui_col col[] = { { T(181, "At startup, top to bottom"), 0, 0 }, { "", 80, MV_UI_COL_RIGHT } };
	mv_ui_columns(u, as_t, col, 2);
	mv_ui_icons(u, as_t, as_ic);
	static const struct mv_tstr bt[4] = { TS(184, "Add…"), TS(185, "Remove"), TS(186, "Up"), TS(187, "Down") };
	static const int by[4] = { 0, 34, 82, 116 };
	for (int k = 0; k < 4; k++) as_b[k] = add(P_START, MV_UI_BUTTON, 0, PX + 322, PY + by[k], 116, TT(bt[k]), 0, 0, 0);
	label(P_START, PX, PY + 216, T(188, "A change works from the next start."), 1);
	label(P_START, PX, PY + 234, T(189, "Also in the Dock: the right button on a program's icon."), 1);
}
static void start_buttons(void)
{
	int32_t k = mv_ui_get(u, as_t);
	mv_ui_enable(u, as_b[0], !as_bad && as.n < AS_MAX);
	mv_ui_enable(u, as_b[1], !as_bad && k >= 0);
	mv_ui_enable(u, as_b[2], !as_bad && k > 0);
	mv_ui_enable(u, as_b[3], !as_bad && k >= 0 && k < as.n - 1);
}
static void start_show(const char *sel)   /* the file read; sel: the row to choose (0: the one chosen now) */
{
	static char t[AS_MAX][100];
	static struct as_list now;
	static int shown;
	struct mv_ui_row row[AS_MAX];
	uint16_t px[256];
	char keep[AS_PATH] = "";
	int32_t k = mv_ui_get(u, as_t);
	if (sel) strcpy(keep, sel);
	else if (k >= 0 && k < as.n) strcpy(keep, as.path[k]);
	as_bad = as_load(&now) != 0;
	as_at = mv_time_us();
	if (!sel && shown && now.n == as.n && !memcmp(now.path, as.path, (size_t)now.n * AS_PATH)) { start_buttons(); return; }
	as = now;
	shown = 1;
	for (int32_t i = 0; i < as.n; i++) {
		char nm[48];
		int32_t r = mvx2_info(as.path[i], nm, sizeof nm, px, 0);
		if (r < 0) { strncpy(nm, strrchr(as.path[i], '/') + 1, sizeof nm - 1); nm[sizeof nm - 1] = 0; }
		snprintf(t[i], sizeof t[i], "%s\t%s", nm, r < 0 ? T(182, "no file") : "");
		row[i] = (struct mv_ui_row){ t[i], 0, r < 0 ? -1 : icon_put(i, px), r < 0 ? MV_UI_ROW_OFF : 0 };
	}
	mv_ui_rows(u, as_t, row, (uint32_t)as.n);
	k = as_find(&as, keep);
	mv_ui_set(u, as_t, k >= 0 ? k : as.n ? 0 : -1);
	start_buttons();
}
static void progs_in(const char *real, const char *dir, int sub)   /* the .mvx of a directory and of those in it, by name; the card's
                                                                     * (real) under the names of /disk/Programs, as the menu does */
{
	struct mv_dirent de = { .size = sizeof de };
	char subs[4][16];
	int ns = 0;
	int32_t d = mv_opendir(real);
	if (d < 0) return;
	while (mv_readdir(d, &de) == 0) {
		size_t l = strlen(de.name);
		if ((de.mode & MV_S_IFMT) == MV_S_IFDIR) {
			if (sub && de.name[0] != '.' && l < sizeof subs[0] && ns < 4) strcpy(subs[ns++], de.name);
			continue;
		}
		if (l < 5 || strcasecmp(de.name + l - 4, ".mvx") || strlen(dir) + l + 2 > AS_PATH || nprogs >= PROGS) continue;
		struct prog p;
		snprintf(p.path, sizeof p.path, "%s/%s", dir, de.name);
		int had = as_find(&as, p.path) >= 0;
		for (int i = 0; i < nprogs && !had; i++) had = !strcasecmp(progs[i].path, p.path);
		if (had || mvx2_info(p.path, p.name, sizeof p.name, 0, 0) < 0) continue;
		int k = nprogs++;
		for (; k > 0 && strcmp(progs[k - 1].name, p.name) > 0; k--) progs[k] = progs[k - 1];
		progs[k] = p;
	}
	mv_close(d);
	for (int i = 0; i < ns; i++) {
		char r2[64], d2[48];
		snprintf(r2, sizeof r2, "%s/%s", real, subs[i]);
		snprintf(d2, sizeof d2, "%s/%s", dir, subs[i]);
		progs_in(r2, d2, 0);
	}
}
#define AW 338                          /* the dialog's content */
#define AH 304
static int32_t start_pick(void)         /* «Добавить…»: the program chosen, -1 */
{
	struct mv_win_new n = { sizeof n, T(191, "Add to startup"), MV_WIN_CENTER, MV_WIN_CENTER, AW, AH, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	static struct mv_ui_row row[PROGS];
	uint16_t px[256];
	int32_t got = -1;
	nprogs = 0;
	progs_in("/disk/Programs", "/disk/Programs", 1);
	progs_in("/sd2/malvina/Programs", "/disk/Programs", 1);
	if (!nprogs) { say_ok(T(191, "Add to startup"), T(194, "There is nothing to add: every program is in the list.")); return -1; }
	for (int k = 0; k < nprogs; k++) {
		mvx2_info(progs[k].path, 0, 0, px, 0);
		row[k] = (struct mv_ui_row){ progs[k].name, 0, icon_put(16 + k, px), 0 };
	}
	mv_win_t *pw = mv_win_open(&n);
	mv_ui_t *pu = pw ? mv_ui_new(pw) : 0;
	if (!pu) { if (pw) mv_win_close(pw); return -1; }
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_LIST, 0, 14, 14, AW - 28, 242, 0, 0, 0, "", 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_DEFAULT, AW - 14 - 110, AH - 38, 110, 0, 0, 0, 0, T(192, "Add"), 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_CANCEL, AW - 14 - 220, AH - 38, 100, 0, 0, 0, 0, T(151, "Cancel"), 0, 0, 0, 0, 0 },
	};
	int32_t list = mv_ui_add(pu, &it[0]), ok = mv_ui_add(pu, &it[1]), no = mv_ui_add(pu, &it[2]);
	mv_ui_rows(pu, list, row, (uint32_t)nprogs);
	mv_ui_icons(pu, list, as_ic);
	mv_ui_set(pu, list, 0);
	mv_ui_draw(pu);
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	for (;;) {
		int ev = mv_event(&e, mv_ui_timeout(pu)) == 1;
		if (ev && e.win != pw) {        /* the main window waits; its close closes the dialog */
			if (e.win == w && e.type == MV_EV_CLOSE) break;
			if (e.win == w) mv_ui_event(u, &e, &a);
			continue;
		}
		if (ev && e.type == MV_EV_CLOSE) break;
		if (mv_ui_event(pu, ev ? &e : 0, &a) != 1) continue;
		if (a.id == no && a.what == MV_UI_PRESS) break;
		if ((a.id == ok && a.what == MV_UI_PRESS) || (a.id == list && a.what == MV_UI_ENTER)) { got = mv_ui_get(pu, list); break; }
	}
	mv_ui_free(pu);
	mv_win_close(pw);
	return got;
}
static void start_saved(int32_t r, const char *sel)
{
	if (r < 0) say_ok(T(0, "Settings"), r == MV_ENOSPC && as.n >= AS_MAX ? T(195, "The list is full: 16 programs at most.") : T(193, "Could not save the list (autostart.cfg)."));
	start_show(sel);
}
static int start_act(const struct mv_ui_act *a)   /* 1: the page's */
{
	if (a->id == as_t) { if (a->what == MV_UI_CHANGE) start_buttons(); return 1; }
	int b = 0;
	while (b < 4 && a->id != as_b[b]) b++;
	if (b == 4 || a->what != MV_UI_PRESS) return b < 4;
	char p[AS_PATH];
	if (b == 0) {
		start_show(0);
		int32_t k = start_pick();
		if (k < 0 || k >= nprogs) return 1;
		strcpy(p, progs[k].path);
		start_saved(as_set(&as, p, 1), p);
		return 1;
	}
	int32_t k = mv_ui_get(u, as_t);
	if (k < 0 || k >= as.n) return 1;
	strcpy(p, as.path[k]);
	if (b == 1) {                           /* the next one chosen (the last: the one before) */
		char q[AS_PATH] = "";
		if (as.n > 1) strcpy(q, as.path[k < as.n - 1 ? k + 1 : k - 1]);
		start_saved(as_set(&as, p, 0), q);
		return 1;
	}
	int32_t r = as_load(&as);               /* read again: the Dock's menu writes it too */
	k = as_find(&as, p);
	int32_t o = b == 2 ? k - 1 : k + 1;
	if (!r && k >= 0 && o >= 0 && o < as.n) {
		strcpy(as.path[k], as.path[o]);
		strcpy(as.path[o], p);
		r = as_save(&as);
	}
	start_saved(r, p);
	return 1;
}

/* ---------------------------------------------------------------- О27: the look (the approved sketch o27-set.png) */
static int32_t lk_r[4], lk_dock, lk_hide;       /* light, dark; normal, small */
static void look_page(void)
{
	static const struct mv_tstr rt[4] = { TS(198, "Light"), TS(199, "Dark"), TS(201, "Normal"), TS(202, "Small") };
	label(P_LOOK, PX, PY, T(197, "Theme:"), 0);
	label(P_LOOK, PX, PY + 36, T(200, "Font:"), 0);
	for (int k = 0; k < 4; k++) lk_r[k] = add_g(P_LOOK, MV_UI_RADIO, 0, PX + (k & 1 ? 220 : 110), PY + (k & 2 ? 36 : 0), 0, TT(rt[k]), 0, 0, 0, (uint8_t)(20 + k / 2));
	label(P_LOOK, PX, PY + 92, T(203, "Dock:"), 0);
	const char *side_t[3] = { T(204, "Bottom"), T(205, "Left"), T(206, "Right") };
	lk_dock = add(P_LOOK, MV_UI_DROP, 0, PX + 110, PY + 88, 150, "", 0, 0, 0);
	mv_ui_items(u, lk_dock, side_t, 3);
	lk_hide = add(P_LOOK, MV_UI_CHECK, 0, PX + 110, PY + 127, 0, T(207, "Hide beyond the screen's edge"), 0, 0, 0);
	label(P_LOOK, PX + 134, PY + 146, T(208, "Push the pointer against that edge to bring it out."), 1);
	label(P_LOOK, PX, CH0 - 29, T(209, "Changes are seen at once, in all windows."), 1);
}
static void look_show(void)             /* as the system has it */
{
	struct mv_look l = { .size = sizeof l };
	if (mv_look(&l)) return;
	mv_ui_set(u, lk_r[l.dark ? 1 : 0], 1);
	mv_ui_set(u, lk_r[l.small ? 3 : 2], 1);
	mv_ui_set(u, lk_dock, (int32_t)l.dock);
	mv_ui_set(u, lk_hide, l.hide != 0);
}
static int look_act(const struct mv_ui_act *a)
{
	struct mv_look l = { .size = sizeof l };
	if (a->what != MV_UI_CHANGE || mv_look(&l)) return 0;
	if (a->id == lk_r[0] || a->id == lk_r[1]) { if (!a->value) return 1; l.dark = a->id == lk_r[1]; }
	else if (a->id == lk_r[2] || a->id == lk_r[3]) { if (!a->value) return 1; l.small = a->id == lk_r[3]; }
	else if (a->id == lk_dock) { if (a->value < 0 || a->value > 2) return 1; l.dock = (uint32_t)a->value; }
	else if (a->id == lk_hide) l.hide = a->value != 0;
	else return 0;
	mv_err_t r = mv_look_set(&l);
	if (r < 0) { look_show(); say_ok(TT(ptitle[P_LOOK]), r == MV_ENOMEM ? T(211, "Not enough memory.") : T(210, "The choice works now, but could not be saved (look.cfg).")); }
	return 1;
}

/* ---------------------------------------------------------------- О41: the weather (the approved sketch o41-weather.png C) */
/* the top bar's mark on / off, the place: by IP or one found by name on karabas.uk (/api/malvina/place: the work task),
 * °C / °F; weather.cfg written at once (wm reads it again). Only with /disk/System/Bin/weather.mvx (the system 0.16 on). */
#define WX_PAGE_APP "/disk/System/Bin/weather.mvx"
static int has_wx;
static struct wx_cfg wxs;
static int32_t wx_show_c, wx_ip_r, wx_set_r, wx_field, wx_find_b, wx_list, wx_c_r, wx_f_r, wx_msg;
static struct wx_place wx_found[WX_PLACES];
static int wx_nfound;
static char wx_q[64], wx_body[4096];
static volatile int wx_blen;
static char wx_server_line[128];        /* a server = of its own kept as it was */
static int32_t wx_place_work(void)       /* in the work task */
{
	static char url[400], e[200];
	static const char hx[] = "0123456789ABCDEF";
	size_t k = 0;
	for (const char *s = wx_q; *s && k + 4 < sizeof e; s++) {
		unsigned char c = (unsigned char)*s;
		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_') e[k++] = (char)c;
		else { e[k++] = '%'; e[k++] = hx[c >> 4]; e[k++] = hx[c & 15]; }
	}
	e[k] = 0;
	snprintf(url, sizeof url, "%s/api/malvina/place?l=%s&q=%s", wxs.server, mv_lang(), e);
	struct mg_http_ctx c = { 20000, 0 };
	int n = mg_http(&c, url, wx_body, (int)sizeof wx_body - 1);
	wx_blen = n > 0 && wx_body[n - 1] == '\n' ? n : -1;
	return 0;
}
static void wx_load(void)
{
	static char b[1024];
	int32_t fd = mv_open(WX_CFG, MV_O_RDONLY, 0), n = 0;
	if (fd >= 0) { n = mv_read(fd, b, sizeof b - 1); mv_close(fd); }
	if (n < 0) n = 0;
	b[n] = 0;
	wx_cfg_parse(b, (size_t)n, &wxs);
	wx_server_line[0] = 0;
	char *sl = strstr(b, "server");
	if (sl && (sl == b || sl[-1] == '\n')) { int l = 0; while (sl[l] && sl[l] != '\n' && l < 126) l++; memcpy(wx_server_line, sl, (size_t)l); wx_server_line[l] = '\n'; wx_server_line[l + 1] = 0; }
}
static void wx_save(void)
{
	char b[512];
	int n = snprintf(b, sizeof b, "show = %d\nplace = %s\nlat = %s\nlon = %s\nname = %s\nunits = %s\n%s", wxs.show, wxs.set ? "set" : "ip",
	                 wxs.lat, wxs.lon, wxs.name, wxs.units_f ? "f" : "c", wx_server_line);
	int32_t fd = mv_open(WX_CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0);
	int ok = fd >= 0 && n > 0 && n < (int)sizeof b && mv_write(fd, b, (uint32_t)n) == n;
	if (fd >= 0) mv_close(fd);
	if (!ok) say_ok(TT(ptitle[P_WEATHER]), T(226, "Could not save weather.cfg."));
}
static void wx_ip_text(void)            /* «по адресу в сети (IP) — сейчас: …» of weather.txt */
{
	static char b[4096], t[160];
	int32_t fd = mv_open(WX_TXT, MV_O_RDONLY, 0), n = 0;
	if (fd >= 0) { n = mv_read(fd, b, sizeof b); mv_close(fd); }
	struct wx w;
	if (n > 0 && wx_parse(b, (size_t)n, &w) && w.src_ip && w.place[0]) snprintf(t, sizeof t, T(215, "by the network address (IP) — now: %s"), w.place);
	else snprintf(t, sizeof t, "%s", T(216, "by the network address (IP)"));
	mv_ui_text(u, wx_ip_r, t);
}
static void wx_page(void)
{
	label(P_WEATHER, PX, PY + 4, T(213, "On the top bar:"), 0);
	wx_show_c = add(P_WEATHER, MV_UI_CHECK, 0, PX + 150, PY + 4, 0, T(214, "picture and temperature"), 0, 0, 0);
	label(P_WEATHER, PX, PY + 44, T(217, "Place:"), 0);
	wx_ip_r = add_g(P_WEATHER, MV_UI_RADIO, 0, PX + 150, PY + 44, 0, T(216, "by the network address (IP)"), 0, 0, 0, 2);
	wx_set_r = add_g(P_WEATHER, MV_UI_RADIO, 0, PX + 150, PY + 72, 0, T(218, "chosen:"), 0, 0, 0, 2);
	struct mv_ui_item f = { sizeof f, MV_UI_FIELD, 0, PX + 252, PY + 68, 140, 0, P_WEATHER + 1, 0, (int16_t)tabs, "", T(219, "a city"), 0, 60, 0, 0 };
	wx_field = mv_ui_add(u, &f);
	wx_find_b = add(P_WEATHER, MV_UI_BUTTON, 0, PX + 398, PY + 68, 62, T(220, "Find"), 0, 0, 0);
	struct mv_ui_item l = { sizeof l, MV_UI_LIST, 0, PX + 150, PY + 102, 310, 74, P_WEATHER + 1, 0, (int16_t)tabs, "", 0, -1, 0, 0, 0 };
	wx_list = mv_ui_add(u, &l);
	wx_msg = label(P_WEATHER, PX + 150, PY + 186, "", 1);
	label(P_WEATHER, PX, PY + 222, T(221, "Temperature:"), 0);
	wx_c_r = add_g(P_WEATHER, MV_UI_RADIO, 0, PX + 150, PY + 222, 0, "°C", 0, 0, 0, 3);
	wx_f_r = add_g(P_WEATHER, MV_UI_RADIO, 0, PX + 220, PY + 222, 0, "°F", 0, 0, 0, 3);
	label(P_WEATHER, PX, PY + 268, T(222, "The forecast comes from karabas.uk (data by Open-Meteo, CC BY 4.0) every 30 minutes,"), 1);
	label(P_WEATHER, PX, PY + 286, T(223, "while there is a network. The server finds the place by IP; the chosen one is kept"), 1);
	label(P_WEATHER, PX, PY + 304, T(224, "in /disk/System/Settings/weather.cfg."), 1);
}
static void wx_rows(void)
{
	static char rt[WX_PLACES][240];
	static const char *rows[WX_PLACES];
	for (int k = 0; k < wx_nfound; k++) {
		snprintf(rt[k], sizeof rt[k], wx_found[k].detail[0] ? "%s, %s" : "%s", wx_found[k].name, wx_found[k].detail);
		rows[k] = rt[k];
	}
	mv_ui_items(u, wx_list, rows, (uint32_t)wx_nfound);
	mv_ui_set(u, wx_list, -1);
}
static void wx_show(void)
{
	wx_load();
	mv_ui_set(u, wx_show_c, wxs.show);
	mv_ui_set(u, wx_ip_r, !wxs.set);
	mv_ui_set(u, wx_set_r, wxs.set);
	mv_ui_set(u, wx_c_r, !wxs.units_f);
	mv_ui_set(u, wx_f_r, wxs.units_f);
	if (wxs.name[0]) mv_ui_text(u, wx_field, wxs.name);
	wx_ip_text();
}
static int wx_searching;
static void wx_search(void)
{
	mv_ui_text_get(u, wx_field, wx_q, sizeof wx_q);
	if (!wx_q[0] || wx_searching) return;
	if (work(W_PLACE, 0) < 0) { mv_ui_text(u, wx_msg, T(227, "Busy with the network: try again in a moment.")); return; }
	wx_searching = 1;
	wx_nfound = 0;
	wx_rows();
	mv_ui_text(u, wx_msg, T(225, "Looking…"));
	mv_ui_enable(u, wx_find_b, 0);
}
static void wx_found_now(void)          /* the work done: its rows */
{
	wx_searching = 0;
	mv_ui_enable(u, wx_find_b, 1);
	int n = wx_blen > 0 ? wx_places(wx_body, (size_t)wx_blen, wx_found, WX_PLACES) : -1;
	wx_nfound = n > 0 ? n : 0;
	wx_rows();
	mv_ui_text(u, wx_msg, n < 0 ? T(228, "No answer from the server.") : n == 0 ? T(229, "Nothing found.") : T(230, "Choose the place in the list."));
}
static int wx_act(const struct mv_ui_act *a)
{
	if (a->id == wx_show_c && a->what == MV_UI_CHANGE) { wxs.show = a->value != 0; wx_save(); return 1; }
	if (a->id == wx_c_r || a->id == wx_f_r) { if (a->what == MV_UI_CHANGE && a->value) { wxs.units_f = a->id == wx_f_r; wx_save(); } return 1; }
	if (a->id == wx_ip_r && a->what == MV_UI_CHANGE && a->value) { wxs.set = 0; wx_save(); return 1; }
	if (a->id == wx_set_r && a->what == MV_UI_CHANGE && a->value) {
		if (wxs.lat[0] && wxs.lon[0]) { wxs.set = 1; wx_save(); }
		else { mv_ui_set(u, wx_set_r, 0); mv_ui_set(u, wx_ip_r, 1); mv_ui_focus(u, wx_field); mv_ui_text(u, wx_msg, T(231, "Type a city's name and press «Find».")); }
		return 1;
	}
	if ((a->id == wx_find_b && a->what == MV_UI_PRESS) || (a->id == wx_field && a->what == MV_UI_ENTER)) { wx_search(); return 1; }
	if (a->id == wx_list && (a->what == MV_UI_CHANGE || a->what == MV_UI_ENTER) && a->value >= 0 && a->value < wx_nfound) {
		const struct wx_place *p = &wx_found[a->value];
		snprintf(wxs.lat, sizeof wxs.lat, "%s", p->lat);
		snprintf(wxs.lon, sizeof wxs.lon, "%s", p->lon);
		snprintf(wxs.name, sizeof wxs.name, "%s", p->name);
		wxs.set = 1;
		wx_save();
		mv_ui_text(u, wx_field, wxs.name);
		mv_ui_set(u, wx_set_r, 1);
		mv_ui_set(u, wx_ip_r, 0);
		mv_ui_text(u, wx_msg, "");
		return 1;
	}
	return a->id == wx_field || a->id == wx_list;
}

/* ---------------------------------------------------------------- the window */
static void decor(void)                 /* after ui's drawing: the page's title (13 bold), About's logo and name */
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s || page < 0) return;
	mv_fill(s, &(mv_rect_t){ PX, 14, CW0 - PX - 8, 22 }, TH(0xFFF7F7F7u, TD_PAGE));   /* drawn again over itself (Сеть: every 2 s) */
	mv_text(s, b13, PX, 30, TT(ptitle[page]), -1, TH(0xFF1E2228u, TD_TXT));
	if (page == P_NET) { net_decor(s); mv_win_update(w, 0); return; }
	if (page == P_TIME) {           /* Н1.6: the dot before «установлено» */
		mv_fill(s, &(mv_rect_t){ PX + 288, PY + 73, 8, 8 }, nt_state == 3 ? TH(0xFF2E8C46u, 0xFF6CC88Au) : TH(0xFFF7F7F7u, TD_PAGE));
		mv_win_update(w, &(mv_rect_t){ PX + 288, PY + 73, 8, 8 });
	}
	if (page == P_LOOK) mv_fill(s, &(mv_rect_t){ PX, PY + 75, CW0 - PX - 20, 1 }, TH(0xFFD6DAE0u, TD_SEP));   /* between the windows' and the Dock's */
	if (page == P_ABOUT) {
		struct mv_os_info oi = { .size = sizeof oi };
		char b[40];
		mv_os_info(&oi);
		if (oi.patch) snprintf(b, sizeof b, "Malvina %u.%u.%u", (unsigned)(oi.version >> 8), (unsigned)(oi.version & 255), (unsigned)oi.patch);   /* О16 */
		else snprintf(b, sizeof b, "Malvina %u.%u", (unsigned)(oi.version >> 8), (unsigned)(oi.version & 255));
		if (logo) mv_blend(s, PX, PY + 4, logo, 0);
		mv_text(s, b18, PX + 64, PY + 26, b, -1, TH(0xFF1E2228u, TD_TXT));
	}
	mv_win_update(w, &(mv_rect_t){ PX, 0, CW0 - PX, PY + 80 });
}
static void show(int p)
{
	if (p == page) return;
	page = p;
	if (p == P_TIME) { editing = 0; time_show(); nt_state = -1; nt_show(nt_pending ? 2 : nt_text[0] ? 3 : nt_ready()); nt_at = mv_time_us(); }   /* the values while hidden: drawn once, below */
	if (p == P_ABOUT) about_show();
	if (p == P_SOUND) sound_show();
	if (p == P_START) start_show(0);
	if (p == P_LOOK) look_show();
	if (p == P_WEATHER) wx_show();
	if (p == P_NET) { nm_vis[0] = nm_vis[1] = -1; net_show(); if (!has_time && ns_ok && (ns.joined & 1)) work(W_TIME, 0); }
	for (int k = 0; k < npg; k++) if (pg[k] == p) mv_ui_set(u, side, k);
	char t[64];
	snprintf(t, sizeof t, "%s — %s", T(0, "Settings"), TT(ptitle[p]));
	mv_win_title(w, t);
	mv_ui_set(u, tabs, p);                  /* the page: the window drawn again whole (once: ui draws it for the tabs, at the
	                                         * start too) */
	decor();
}

enum { M_CLOSE = 1001, M_ABOUT };       /* above a drop-down's rows (its popup's items: 1..)  */
static struct mv_menu_item menu[] = {  /* the texts at the start (the catalog's) */
	{ 0, 1, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_CLOSE, 0, 1, 0, 0x1A, MV_MOD_CTRL, 0, 0 },
	{ 0, 2, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_ABOUT, 0, 1, 0, 0, 0, 0, 0 },
};

static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&b13, 0, 13, MV_FONT_BOLD);
	th_font(&b18, 0, 18, MV_FONT_BOLD);
	th_font(&r13, 0, 13, 0);
}
/* argv[1] / MV_EV_OPEN's text: the page; О39: "kbd", "time" (the top bar's menus) */
static int by_arg[NPAGES], nargs;
static int page_of(const char *a)
{
	return !strcmp(a, "about") ? P_ABOUT : !strcmp(a, "look") ? P_LOOK : !strcmp(a, "time") ? P_TIME
	     : !strcmp(a, "weather") && has_wx ? P_WEATHER
	     : a[0] >= '1' && a[0] <= '0' + nargs ? by_arg[a[0] - '1'] : P_KBD;
}

int main(int argc, char **argv)
{
	l10n_cat = mv_cat_open("settings");
	menu[0].text = T(110, "File");
	menu[1].text = T(111, "Close");
	menu[2].text = T(112, "Help");
	menu[3].text = T(113, "About");
	struct mv_win_new n = { sizeof n, T(0, "Settings"), 61, 75, CW0, CH0, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	th_take();
	fonts();
	ic16 = mv_surface_new(256, 16, MV_FMT_ARGB4444, MV_SURF_CLEAR);   /* ui's icons: 16 a row */
	logo = mv_surface_new(48, 48, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	if (!ic16 || !(w = mv_win_open(&n)) || !(u = mv_ui_new(w))) return 1;
	for (int k = 0; k < (int)(sizeof sicon16 / sizeof sicon16[0]); k++) mv_put(ic16, 16 * k, 0, sicon16[k], 16, 16, 32, MV_FMT_ARGB4444);
	mv_put(ic16, 16 * 4, 0, nicon16[0], 16, 16, 32, MV_FMT_ARGB4444);
	mv_put(ic16, 16 * 5, 0, aicon16, 16, 16, 32, MV_FMT_ARGB4444);
	mv_put(ic16, 16 * 6, 0, vicon16, 16, 16, 32, MV_FMT_ARGB4444);
	mv_put(ic16, 16 * 7, 0, wicon16, 16, 16, 32, MV_FMT_ARGB4444);
	{
		struct mv_stat st = { .size = sizeof st };
		has_wx = mv_stat(WX_PAGE_APP, &st) == 0;   /* О41: the system's weather there */
	}
	int has_snd = mv_snd_get(&sc) == 0;     /* no snd: no Звук */
	has_net = mv_net_status(&ns) == 0;       /* the net library of the kernel: always (no module: «Нет на этой плате») */
	static const int order[NPAGES] = { P_KBD, P_LOOK, P_TIME, P_SOUND, P_NET, P_WEATHER, P_START, P_ABOUT };
	nargs = 0;                              /* «Settings.mvx 3»: the pages counted without «Вид» (О27), «Погода» (О41), as before them */
	for (int k = 0; k < NPAGES; k++) if ((order[k] != P_SOUND || has_snd) && (order[k] != P_NET || has_net) && (order[k] != P_WEATHER || has_wx)) {
		pg[npg++] = order[k];
		if (order[k] != P_LOOK && order[k] != P_WEATHER) by_arg[nargs++] = order[k];
	}
	if (logo) mv_put(logo, 0, 0, slogo48, 48, 48, 96, MV_FMT_ARGB4444);
	mv_win_menu(w, menu, sizeof menu / sizeof menu[0]);
	mv_locale_get(&cfg);
	{
		static const char *const tn[NPAGES] = { "1", "2", "3", "4", "5", "6", "7", "8" };
		struct mv_ui_item it = { sizeof it, MV_UI_TABS, MV_UI_OFF, -2000, 0, 300, 0, 0, 0, 0, "", 0, 0, 0, 0, 0 };
		tabs = mv_ui_add(u, &it);
		mv_ui_items(u, tabs, tn, NPAGES);
	}
	{
		struct mv_ui_item it = { sizeof it, MV_UI_SIDE, MV_UI_TALL, 0, 0, SIDE_W, CH0, 0, 0, 0, "", 0, 0, 0, 0, 0 };
		side = mv_ui_add(u, &it);
	}
	static struct mv_ui_row sr[NPAGES];
	for (int k = 0; k < npg; k++) sr[k] = (struct mv_ui_row){ TT(ptitle[pg[k]]), 0, picon[pg[k]], 0 };
	mv_ui_rows(u, side, sr, (uint32_t)npg);
	mv_ui_icons(u, side, ic16);
	kbd_page();
	time_page();
	if (has_snd) sound_page();
	if (has_net) net_page();
	start_page();
	look_page();
	if (has_wx) wx_page();
	about_page();
	kbd_show();
	tz_show();
	show(page_of(argc > 1 ? argv[1] : ""));
	mv_win_opens(w, 1);                     /* О39: the top bar's menus ask for a page of the open Settings (MV_EV_OPEN) */
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	int64_t shown_t = mv_clock();
	for (;;) {
		uint32_t to = mv_ui_timeout(u);
		if ((page == P_TIME || page == P_SOUND) && to > 250000) to = 250000;   /* the clock, the sound looked at 4 times a second */
		if (page == P_NET && to > 250000) to = 250000;   /* the network every 2 s, the time when it comes */
		if (page == P_START && to > 1000000) to = 1000000;   /* autostart.cfg looked at once a second */
		if (wx_searching && to > 100000) to = 100000;       /* О41: the places found */
		if (sc_dirty && to > 100000) to = 100000;
		int got = mv_event(&e, to) == 1;
		if (th_new()) { fonts(); mv_ui_draw(u); decor(); }
		if (page == P_TIME && mv_clock() != shown_t) { shown_t = mv_clock(); time_show(); }
		if (sc_dirty && mv_time_us() - sc_at >= 300000) sound_apply();
		if (w_done && w_tid >= 0 && !dw) {      /* a work the dialog left (closed while joining), the time */
			work_reap();
			if (page == P_NET) net_show();
		}
		if (page == P_NET && mv_time_us() - ns_at >= 2000000) net_show();
		if (page == P_START && mv_time_us() - as_at >= 1000000) start_show(0);   /* the Dock's menu writes it too (it does not take the focus) */
		if (page == P_TIME && nt_state < 2 && mv_time_us() - nt_at >= 2000000) { nt_at = mv_time_us(); nt_show(nt_ready()); }
		if (page == P_SOUND && !sc_dirty) {     /* changed elsewhere (the top bar): shown */
			struct mv_snd_cfg k = { .size = sizeof k };
			if (mv_snd_get(&k) == 0 && memcmp(&k, &sc, sizeof k)) sound_show();
		}
		if (!got) { if (mv_ui_event(u, 0, &a) != 1) continue; }
		else {
			if (e.type == MV_EV_CLOSE && e.win == w) break;
			if (e.type == MV_EV_MENU && e.key >= M_CLOSE) {
				if (e.key == M_CLOSE) break;
				if (e.key == M_ABOUT) about();
				continue;
			}
			if (e.type == MV_EV_LOOK && page == P_LOOK) look_show();   /* set here or by the Dock's menu */
			if (e.type == MV_EV_OPEN) { if (!dw) show(page_of(e.text)); continue; }   /* О39: a dialog open: only raised */
			int r = mv_ui_event(u, &e, &a);
			if (r != 1) continue;
		}
		if (a.id == side && a.what == MV_UI_CHANGE) { if (a.value >= 0 && a.value < npg) show(pg[a.value]); continue; }
		if (page == P_START && start_act(&a)) continue;
		if (page == P_LOOK && look_act(&a)) continue;
		if (page == P_WEATHER && wx_act(&a)) continue;
		if (page == P_NET && a.what == MV_UI_PRESS && (a.id == nm_pick[0] || a.id == nm_pick[1])) {
			choose(a.id == nm_pick[1]);
			net_show();
			continue;
		}
		if (page == P_NET && a.what == MV_UI_PRESS && (a.id == nm_leave[0] || a.id == nm_leave[1])) {
			if (work(W_LEAVE, a.id == nm_leave[1]) == 0) { while (!w_done) mv_sleep_us(50000); work_reap(); }
			net_show();
			continue;
		}
		if (page == P_SOUND && a.what == MV_UI_CHANGE && (a.id == vol_s || a.id == midi_s)) {
			if (a.id == vol_s) sc.master = (uint32_t)a.value * 256 / 100;
			else sc.midi = (uint32_t)a.value;
			if (a.id == vol_s && sc.mute) { sc.mute = 0; sound_apply(); }   /* muted: moving it unmutes (user 2026-12-09), at once */
			else {
				if (a.id == vol_s) mv_snd_master(sc.master);   /* heard at once */
				sc_dirty = 1; sc_at = mv_time_us();
			}
			sound_labels();
			continue;
		}
		if (page == P_SOUND && a.what == MV_UI_CHANGE && (a.id == beep_c || a.id == icon_c || a.id == thru_c)) {
			if (a.id == thru_c) sc.thru = a.value != 0;
			else if (a.id == beep_c) sc.beep = a.value != 0; else sc.icon = a.value != 0;
			sound_apply();
			continue;
		}
		if (page == P_SOUND && a.id == test_b && a.what == MV_UI_PRESS) { if (sc_dirty) sound_apply(); sound_test(); continue; }
		if (a.id == lang_d && a.what == MV_UI_CHANGE && a.value >= 0 && a.value < NLANG) {
			strcpy(cfg.lang, lang_id[a.value]);
			apply();
			continue;
		}
		for (int32_t k = 1; k < nmaps; k++)
			if (a.id == map_c[k] && a.what == MV_UI_CHANGE) {
				cfg.keymaps = a.value ? cfg.keymaps | 1u << k : cfg.keymaps & ~(1u << k);
				apply();
			}
		for (int k = 0; k < 3; k++) if (a.id == sw_r[k] && a.what == MV_UI_CHANGE && a.value) { cfg.keysw = (uint32_t)k; apply(); }
		for (int k = 0; k < 2; k++)
			if (a.id == rtc_r[k] && a.what == MV_UI_CHANGE && a.value) {
				cfg.rtc = k ? MV_RTC_UTC : MV_RTC_LOCAL;
				apply();
				tz_show();
				time_show();
			}
		if (a.id == tz_d && a.what == MV_UI_CHANGE && a.value >= 0 && a.value < nzone) {
			cfg.tz = zone[a.value];
			apply();
			time_show();
		}
		if ((a.id == day_n || a.id == mon_d || a.id == year_n || a.id == hour_n || a.id == min_n) &&
		    (a.what == MV_UI_CHANGE || a.what == MV_UI_EDIT)) {
			editing = 1;
			if (a.what == MV_UI_CHANGE && (a.id == mon_d || a.id == year_n)) day_fit();
		}
		if (a.id == set_b && a.what == MV_UI_PRESS) time_set();
		if (a.id == nt_b && a.what == MV_UI_PRESS && !nt_pending) {
			if (!nt_ready()) nt_show(0);
			else if (work(W_TIME, 0) == 0) { nt_pending = 1; nt_show(2); }
		}
	}
	if (sc_dirty) sound_apply();
	mv_ui_free(u);
	mv_win_close(w);
	mv_cat_close(l10n_cat);
	return 0;
}
