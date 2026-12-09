/* Malvina OS: /disk/Programs/Settings.mvx, «Настройки» (О6.3, the sketch o6-settings-pages.png, layout B): the
 * sections at the left (ui's side list), a page at the right; no OK / Отмена: a choice is applied at once
 * (mv_locale_set writes locale.cfg), the date and time by «Установить» (mv_clock_set; while they are edited they do
 * not run). Pages: Язык и клавиатура (the language, the keymaps on, how they are switched, a field to try them),
 * Дата и время (the board's clock local or UTC, the zone only for UTC), Звук (О7.4, OS-API 67, sketch o7-media.png F:
 * only with snd running), О системе (read only).
 * argv[1]: the page to start on ("1".. its row in the side list; "about": О системе, wm's «О Мальвине»). The texts: English, the catalog "settings" (os/l10n.h; ru: apps/settings/ru.cat). */
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "locale.h"
#include "snd.h"
#include "l10n.h"
#include "sicons.h"

static mv_catalog_t *l10n_cat;

#define CW0 658                         /* the sketch's window 660 x 440: its content */
#define CH0 414
#define SIDE_W 170
#define PX 190                          /* a page's left */
#define PY 50                           /* its first row (its title above) */
#define NOTE 0                          /* a grey note: MV_UI_OFF label */

static mv_win_t *w;
static mv_ui_t *u;
static mv_font_t *b13, *b18;
static mv_surface_t *ic16, *logo;
static struct mv_locale_cfg cfg = { .size = sizeof cfg };
static int page = -1;

enum { P_KBD, P_TIME, P_SOUND, P_ABOUT, NPAGES };
static const struct mv_tstr ptitle[NPAGES] = { TS(1, "Language & keyboard"), TS(2, "Date and time"), TS(120, "Sound"), TS(3, "About") };
static const int picon[NPAGES] = { 0, 1, 3, 2 };   /* their squares in sicon16 */
static int pg[NPAGES], npg;             /* the pages in the side list (Звук: with snd) */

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
static const char *const langs[] = { "Русский", "English" };   /* each in its own language: not translated */
static const char *const lang_id[] = { "ru", "en" };

static void kbd_page(void)
{
	static char mt[MV_KEYMAP_MAX][64];
	label(P_KBD, PX, PY + 4, T(4, "System language:"), 0);
	lang_d = add(P_KBD, MV_UI_DROP, 0, PX + 140, PY, 200, "", 0, 0, 0);
	mv_ui_items(u, lang_d, langs, 2);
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
	mv_ui_set(u, lang_d, !strcmp(cfg.lang, "en"));
	for (int32_t k = 0; k < nmaps; k++) mv_ui_set(u, map_c[k], k == 0 || (cfg.keymaps >> k & 1));
	for (int k = 0; k < 3; k++) mv_ui_set(u, sw_r[k], (uint32_t)k == cfg.keysw);
}

static void say_ok(const char *title, const char *text)
{
	static const char *const ok[] = { "OK" };
	mv_ui_alert(u, title, text, ok, 1);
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
static int32_t day_n, mon_d, year_n, hour_n, min_n, set_b, rtc_r[2], tz_l, tz_d, tz_off;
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
	mv_ui_enable(u, tz_l, utc);
	if (page == P_TIME) {           /* the label grey or not, the field: the window drawn again (by mv_ui_show) */
		mv_ui_show(u, utc ? tz_off : tz_d, 0);
		mv_ui_show(u, utc ? tz_d : tz_off, 1);
		decor();
	}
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
	label(P_TIME, PX, PY + 72, T(73, "Board's clock:"), 0);
	const char *rt[] = { T(74, "in local time (as the other cores)"), T(75, "in UTC") };
	for (int k = 0; k < 2; k++) rtc_r[k] = add_g(P_TIME, MV_UI_RADIO, 0, PX + 140, PY + 72 + 24 * k, 0, rt[k], 0, 0, 0, 2);
	tz_l = label(P_TIME, PX, PY + 124, T(76, "Time zone:"), 0);
	int utc = cfg.rtc == MV_RTC_UTC;        /* one of the two by cfg.rtc */
	tz_d = add(P_TIME, MV_UI_DROP, utc ? 0 : MV_UI_HIDDEN, PX + 140, PY + 120, 250, "", 0, 0, 0);
	tz_off = add(P_TIME, MV_UI_FIELD, (uint16_t)(MV_UI_OFF | (utc ? MV_UI_HIDDEN : 0)), PX + 140, PY + 120, 250, T(77, "not needed: the clock is local"), 0, 0, 0);
	label(P_TIME, PX, PY + 169, T(78, "The date and time: by the Set button (while edited, the fields stop);"), 1);
	label(P_TIME, PX, PY + 187, T(79, "the rest at once. The clock is shared by all the board's cores (MCU)."), 1);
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
	if (oi.build) snprintf(b, sizeof b, T(98, "build %u"), (unsigned)oi.build);
	else b[0] = 0;
	mv_ui_text(u, about_l[0], b);
	snprintf(b, sizeof b, T(99, "TG68K (68000), %lu MHz"), (unsigned long)((oi.cpu_hz + 500000) / 1000000));
	mv_ui_text(u, about_l[1], b);
	mv_ui_text(u, about_l[2], "Karabas Mini G");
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
static int32_t vol_s, vol_l, midi_s, midi_l, beep_c, icon_c, test_b, out_l;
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
	test_b = add(P_SOUND, MV_UI_BUTTON, 0, PX, PY + 182, 150, T(125, "Test the sound"), 0, 0, 0);
	out_l = label(P_SOUND, PX, PY + 222, "", 1);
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

/* ---------------------------------------------------------------- the window */
static void decor(void)                 /* after ui's drawing: the page's title (13 bold), About's logo and name */
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s || page < 0) return;
	mv_text(s, b13, PX, 30, TT(ptitle[page]), -1, 0xFF1E2228u);
	if (page == P_ABOUT) {
		struct mv_os_info oi = { .size = sizeof oi };
		char b[40];
		mv_os_info(&oi);
		snprintf(b, sizeof b, "Malvina %u.%u", (unsigned)(oi.version >> 8), (unsigned)(oi.version & 255));
		if (logo) mv_blend(s, PX, PY + 4, logo, 0);
		mv_text(s, b18, PX + 64, PY + 26, b, -1, 0xFF1E2228u);
	}
	mv_win_update(w, &(mv_rect_t){ PX, 0, CW0 - PX, PY + 60 });
}
static void show(int p)
{
	if (p == page) return;
	page = p;
	if (p == P_TIME) { editing = 0; time_show(); }   /* the values while hidden: drawn once, below */
	if (p == P_ABOUT) about_show();
	if (p == P_SOUND) sound_show();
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

int main(int argc, char **argv)
{
	l10n_cat = mv_cat_open("settings");
	menu[0].text = T(110, "File");
	menu[1].text = T(111, "Close");
	menu[2].text = T(112, "Help");
	menu[3].text = T(113, "About");
	struct mv_win_new n = { sizeof n, T(0, "Settings"), 61, 75, CW0, CH0, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	b13 = mv_font_open(0, 13, MV_FONT_BOLD);
	b18 = mv_font_open(0, 18, MV_FONT_BOLD);
	ic16 = mv_surface_new(256, 16, MV_FMT_ARGB4444, MV_SURF_CLEAR);   /* ui's icons: 16 a row */
	logo = mv_surface_new(48, 48, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	if (!ic16 || !(w = mv_win_open(&n)) || !(u = mv_ui_new(w))) return 1;
	for (int k = 0; k < NPAGES; k++) mv_put(ic16, 16 * k, 0, sicon16[k], 16, 16, 32, MV_FMT_ARGB4444);
	int has_snd = mv_snd_get(&sc) == 0;     /* no snd: no Звук */
	for (int k = 0; k < NPAGES; k++) if (k != P_SOUND || has_snd) pg[npg++] = k;
	if (logo) mv_put(logo, 0, 0, slogo48, 48, 48, 96, MV_FMT_ARGB4444);
	mv_win_menu(w, menu, sizeof menu / sizeof menu[0]);
	mv_locale_get(&cfg);
	{
		static const char *const tn[NPAGES] = { "1", "2", "3", "4" };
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
	about_page();
	kbd_show();
	tz_show();
	int p0 = argc > 1 && !strcmp(argv[1], "about") ? P_ABOUT
	       : argc > 1 && argv[1][0] >= '1' && argv[1][0] <= '0' + npg ? pg[argv[1][0] - '1'] : P_KBD;
	show(p0);
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	int64_t shown_t = mv_clock();
	for (;;) {
		uint32_t to = mv_ui_timeout(u);
		if ((page == P_TIME || page == P_SOUND) && to > 250000) to = 250000;   /* the clock, the sound looked at 4 times a second */
		if (sc_dirty && to > 100000) to = 100000;
		int got = mv_event(&e, to) == 1;
		if (page == P_TIME && mv_clock() != shown_t) { shown_t = mv_clock(); time_show(); }
		if (sc_dirty && mv_time_us() - sc_at >= 300000) sound_apply();
		if (page == P_SOUND && !sc_dirty) {     /* changed elsewhere (the top bar): shown */
			struct mv_snd_cfg k = { .size = sizeof k };
			if (mv_snd_get(&k) == 0 && memcmp(&k, &sc, sizeof k)) sound_show();
		}
		if (!got) { if (mv_ui_event(u, 0, &a) != 1) continue; }
		else {
			if (e.type == MV_EV_CLOSE && e.win == w) break;
			if (e.type == MV_EV_MENU && e.key >= M_CLOSE) {
				if (e.key == M_CLOSE) break;
				if (e.key == M_ABOUT) say_ok(T(113, "About"), T(114, "Settings: the language, the keyboard, the date and time of Malvina OS."));
				continue;
			}
			int r = mv_ui_event(u, &e, &a);
			if (r != 1) continue;
		}
		if (a.id == side && a.what == MV_UI_CHANGE) { if (a.value >= 0 && a.value < npg) show(pg[a.value]); continue; }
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
		if (page == P_SOUND && a.what == MV_UI_CHANGE && (a.id == beep_c || a.id == icon_c)) {
			if (a.id == beep_c) sc.beep = a.value != 0; else sc.icon = a.value != 0;
			sound_apply();
			continue;
		}
		if (page == P_SOUND && a.id == test_b && a.what == MV_UI_PRESS) { if (sc_dirty) sound_apply(); sound_test(); continue; }
		if (a.id == lang_d && a.what == MV_UI_CHANGE && a.value >= 0 && a.value < 2) {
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
	}
	if (sc_dirty) sound_apply();
	mv_ui_free(u);
	mv_win_close(w);
	mv_cat_close(l10n_cat);
	return 0;
}
