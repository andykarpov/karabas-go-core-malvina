/* Malvina OS: /disk/Programs/Settings.mvx, «Настройки» (О6.3, the sketch o6-settings-pages.png, layout B): the
 * sections at the left (ui's side list), a page at the right; no OK / Отмена: a choice is applied at once
 * (mv_locale_set writes locale.cfg), the date and time by «Установить» (mv_clock_set; while they are edited they do
 * not run). Pages: Язык и клавиатура (the language, the keymaps on, how they are switched, a field to try them),
 * Дата и время (the board's clock local or UTC, the zone only for UTC), О системе (read only).
 * argv[1]: the page to start on ("1".."3"). */
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "locale.h"
#include "sicons.h"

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

enum { P_KBD, P_TIME, P_ABOUT, NPAGES };
static const char *const ptitle[NPAGES] = { "Язык и клавиатура", "Дата и время", "О системе" };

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
static const char *const langs[] = { "Русский", "English" };
static const char *const lang_id[] = { "ru", "en" };

static void kbd_page(void)
{
	static char mt[MV_KEYMAP_MAX][64];
	label(P_KBD, PX, PY + 4, "Язык системы:", 0);
	lang_d = add(P_KBD, MV_UI_DROP, 0, PX + 140, PY, 200, "", 0, 0, 0);
	mv_ui_items(u, lang_d, langs, 2);
	label(P_KBD, PX, PY + 43, "Раскладки:", 0);
	nmaps = mv_keymap_count();
	if (nmaps > MV_KEYMAP_MAX) nmaps = MV_KEYMAP_MAX;
	for (int32_t k = 0; k < nmaps; k++) {   /* "EN — английская (US)"; EN always on */
		char n[8] = "", t[48] = "";
		mv_keymap_name((uint32_t)k, n, sizeof n);
		mv_keymap_title((uint32_t)k, t, sizeof t);
		snprintf(mt[k], sizeof mt[k], t[0] ? "%s — %s" : "%s", n, t);
		map_c[k] = add(P_KBD, MV_UI_CHECK, k ? 0 : MV_UI_OFF, PX + 140, PY + 43 + 22 * k, 0, mt[k], 0, 0, 0);
	}
	int y = PY + 43 + 22 * nmaps + 12;
	label(P_KBD, PX, y, "Переключать:", 0);
	static const char *const sw[] = { "Ctrl + Shift", "Alt + Shift", "Caps Lock" };
	for (int k = 0; k < 3; k++) sw_r[k] = add_g(P_KBD, MV_UI_RADIO, 0, PX + 140, y + 24 * k, 0, sw[k], 0, 0, 0, 1);
	y += 48 + 32;
	label(P_KBD, PX, y + 4, "Проверка:", 0);
	add(P_KBD, MV_UI_FIELD, 0, PX + 140, y, 260, "", 0, 0, 0);
	label(P_KBD, PX, y + 47, "Раскладки — файлы /disk/System/Keymaps/*.kmap;", 1);
	label(P_KBD, PX, y + 65, "EN вшита: без диска клавиатура работает.", 1);
	label(P_KBD, PX, y + 83, "Язык — для программ, запущенных после.", 1);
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
		say_ok("Настройки", "Не удалось сохранить настройки (locale.cfg).");
		cfg.size = sizeof cfg;
		mv_locale_get(&cfg);
		kbd_show();
		tz_show();
	}
}

/* ---------------------------------------------------------------- the date and time */
static int32_t day_n, mon_d, year_n, hour_n, min_n, set_b, rtc_r[2], tz_l, tz_d, tz_off;
static int editing;                     /* the fields changed by the user: they do not run until «Установить» */
static const char *const month[12] = { "января", "февраля", "марта", "апреля", "мая", "июня", "июля", "августа",
                                       "сентября", "октября", "ноября", "декабря" };
#define NZONE 28                        /* UTC-12 .. UTC+14 and the file's own (not a whole hour) */
static int32_t zone[NZONE], nzone;
static char ztext[NZONE][48];
static const char *const city[27] = {
	"", "", "Гавайи", "Аляска", "Лос-Анджелес", "Денвер", "Мехико, Чикаго", "Нью-Йорк", "Галифакс", "Буэнос-Айрес", "",
	"Азорские острова", "Лондон, Лиссабон", "Белград, Варшава", "Киев, Афины", "Москва, Стамбул", "Самара, Баку",
	"Екатеринбург", "Омск", "Новосибирск", "Иркутск, Пекин", "Якутск, Токио", "Владивосток", "Магадан", "Камчатка",
	"Тонга", "Кирибати" };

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
static void zone_text(char *b, uint32_t n, int32_t s)   /* "UTC+3 — Москва, Стамбул", "UTC−3:30" */
{
	int32_t a = s < 0 ? -s : s, h = a / 3600, m = a / 60 % 60;
	char t[16];
	if (!s) strcpy(t, "UTC");
	else if (m) snprintf(t, sizeof t, "UTC%s%ld:%02ld", s < 0 ? "\xE2\x88\x92" : "+", (long)h, (long)m);
	else snprintf(t, sizeof t, "UTC%s%ld", s < 0 ? "\xE2\x88\x92" : "+", (long)h);
	const char *c = !m ? city[s / 3600 + 12] : "";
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
	label(P_TIME, PX, PY + 4, "Дата:", 0);
	day_n = add(P_TIME, MV_UI_NUMBER, 0, PX + 140, PY, 44, "", 1, 31, 1);
	mon_d = add(P_TIME, MV_UI_DROP, 0, PX + 190, PY, 110, "", 0, 0, 0);
	mv_ui_items(u, mon_d, month, 12);
	year_n = add(P_TIME, MV_UI_NUMBER, 0, PX + 306, PY, 60, "", 2026, 2099, 1980);
	label(P_TIME, PX, PY + 38, "Время:", 0);
	hour_n = add(P_TIME, MV_UI_NUMBER, 0, PX + 140, PY + 34, 44, "", 0, 23, 0);
	label(P_TIME, PX + 188, PY + 38, ":", 0);
	min_n = add(P_TIME, MV_UI_NUMBER, 0, PX + 196, PY + 34, 44, "", 0, 59, 0);
	set_b = add(P_TIME, MV_UI_BUTTON, 0, PX + 306, PY + 34, 110, "Установить", 0, 0, 0);
	label(P_TIME, PX, PY + 72, "Часы платы:", 0);
	static const char *const rt[] = { "по местному времени (как у других ядер)", "по UTC" };
	for (int k = 0; k < 2; k++) rtc_r[k] = add_g(P_TIME, MV_UI_RADIO, 0, PX + 140, PY + 72 + 24 * k, 0, rt[k], 0, 0, 0, 2);
	tz_l = label(P_TIME, PX, PY + 124, "Часовой пояс:", 0);
	int utc = cfg.rtc == MV_RTC_UTC;        /* one of the two by cfg.rtc */
	tz_d = add(P_TIME, MV_UI_DROP, utc ? 0 : MV_UI_HIDDEN, PX + 140, PY + 120, 250, "", 0, 0, 0);
	tz_off = add(P_TIME, MV_UI_FIELD, (uint16_t)(MV_UI_OFF | (utc ? MV_UI_HIDDEN : 0)), PX + 140, PY + 120, 250, "не нужен: часы и так местные", 0, 0, 0);
	label(P_TIME, PX, PY + 169, "Дата и время — по кнопке «Установить» (пока поля правят, они не", 1);
	label(P_TIME, PX, PY + 187, "идут); остальное — сразу. Часы общие для всех ядер платы (MCU).", 1);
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
	if (r < 0) say_ok("Дата и время", "Часы платы не установлены.");
	time_show();
}

/* ---------------------------------------------------------------- about */
static int32_t about_l[6], mem_p;
static void size_text(char *b, uint32_t n, uint64_t v)   /* "4 МБ", "1,3 МБ", "780 КБ" */
{
	if (v < 1024 * 1024) { snprintf(b, n, "%lu\xC2\xA0КБ", (unsigned long)((v + 1023) >> 10)); return; }
	uint32_t t = (uint32_t)(((v >> 10) * 10 + 512) >> 10);   /* tenths of a MB */
	if (t >= 100 || t % 10 == 0) snprintf(b, n, "%lu\xC2\xA0МБ", (unsigned long)((t + 5) / 10));
	else snprintf(b, n, "%lu,%lu\xC2\xA0МБ", (unsigned long)(t / 10), (unsigned long)(t % 10));
}
static void about_page(void)
{
	about_l[0] = label(P_ABOUT, PX + 64, PY + 33, "", 1);   /* the version's line under the name (the name: drawn, 18 bold) */
	static const char *const what[] = { "Процессор:", "Плата:", "Память:", "Видео:", "Диск:" };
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
	if (oi.build) snprintf(b, sizeof b, "сборка %u", (unsigned)oi.build);
	else b[0] = 0;
	mv_ui_text(u, about_l[0], b);
	snprintf(b, sizeof b, "TG68K (68000), %lu МГц", (unsigned long)((oi.cpu_hz + 500000) / 1000000));
	mv_ui_text(u, about_l[1], b);
	mv_ui_text(u, about_l[2], "Karabas Mini G");
	size_text(s1, sizeof s1, mi.sram_total); size_text(s2, sizeof s2, mi.sram_total - mi.sram_free);
	snprintf(b, sizeof b, "%s SRAM: занято %s", s1, s2);
	mv_ui_text(u, about_l[3], b);
	mv_ui_set(u, mem_p, mi.sram_total ? (int32_t)((uint64_t)(mi.sram_total - mi.sram_free) * 100 / mi.sram_total) : 0);
	size_text(s1, sizeof s1, mi.vram_total); size_text(s2, sizeof s2, mi.vram_total - mi.vram_free);
	snprintf(b, sizeof b, "%s SDRAM: занято %s", s1, s2);
	mv_ui_text(u, about_l[4], b);
	if (mv_volume_info(1, &v) == 0) {
		size_text(s1, sizeof s1, v.total_bytes); size_text(s2, sizeof s2, v.free_bytes);
		snprintf(b, sizeof b, "%s: %s, свободно %s", v.mount, s1, s2);
	} else strcpy(b, "/disk: нет");
	mv_ui_text(u, about_l[5], b);
}

/* ---------------------------------------------------------------- the window */
static void decor(void)                 /* after ui's drawing: the page's title (13 bold), О системе's logo and name */
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s || page < 0) return;
	mv_text(s, b13, PX, 30, ptitle[page], -1, 0xFF1E2228u);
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
	mv_ui_set(u, side, p);
	char t[64];
	snprintf(t, sizeof t, "Настройки — %s", ptitle[p]);
	mv_win_title(w, t);
	mv_ui_set(u, tabs, p);                  /* the page: the window drawn again whole */
	mv_ui_draw(u);                          /* (the same page at the start) */
	decor();
}

enum { M_CLOSE = 1001, M_ABOUT };       /* above a drop-down's rows (its popup's items: 1..)  */
static const struct mv_menu_item menu[] = {
	{ "Файл", 1, 0, 0, 0, 0, 0, 0, 0 },
	{ "Закрыть", M_CLOSE, 0, 1, 0, 0x1A, MV_MOD_CTRL, 0, 0 },
	{ "Справка", 2, 0, 0, 0, 0, 0, 0, 0 },
	{ "О программе", M_ABOUT, 0, 1, 0, 0, 0, 0, 0 },
};

int main(int argc, char **argv)
{
	struct mv_win_new n = { sizeof n, "Настройки", 61, 75, CW0, CH0, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	b13 = mv_font_open(0, 13, MV_FONT_BOLD);
	b18 = mv_font_open(0, 18, MV_FONT_BOLD);
	ic16 = mv_surface_new(256, 16, MV_FMT_ARGB4444, MV_SURF_CLEAR);   /* ui's icons: 16 a row */
	logo = mv_surface_new(48, 48, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	if (!ic16 || !(w = mv_win_open(&n)) || !(u = mv_ui_new(w))) return 1;
	for (int k = 0; k < NPAGES; k++) mv_put(ic16, 16 * k, 0, sicon16[k], 16, 16, 32, MV_FMT_ARGB4444);
	if (logo) mv_put(logo, 0, 0, slogo48, 48, 48, 96, MV_FMT_ARGB4444);
	mv_win_menu(w, menu, sizeof menu / sizeof menu[0]);
	mv_locale_get(&cfg);
	{
		static const char *const tn[NPAGES] = { "1", "2", "3" };
		struct mv_ui_item it = { sizeof it, MV_UI_TABS, MV_UI_OFF, -2000, 0, 300, 0, 0, 0, 0, "", 0, 0, 0, 0, 0 };
		tabs = mv_ui_add(u, &it);
		mv_ui_items(u, tabs, tn, NPAGES);
	}
	{
		struct mv_ui_item it = { sizeof it, MV_UI_SIDE, MV_UI_TALL, 0, 0, SIDE_W, CH0, 0, 0, 0, "", 0, 0, 0, 0, 0 };
		side = mv_ui_add(u, &it);
	}
	static struct mv_ui_row sr[NPAGES];
	for (int k = 0; k < NPAGES; k++) sr[k] = (struct mv_ui_row){ ptitle[k], 0, k, 0 };
	mv_ui_rows(u, side, sr, NPAGES);
	mv_ui_icons(u, side, ic16);
	kbd_page();
	time_page();
	about_page();
	kbd_show();
	tz_show();
	int p0 = argc > 1 && argv[1][0] >= '1' && argv[1][0] <= '0' + NPAGES ? argv[1][0] - '1' : P_KBD;
	show(p0);
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	int64_t shown_t = mv_clock();
	for (;;) {
		uint32_t to = mv_ui_timeout(u);
		if (page == P_TIME && to > 250000) to = 250000;   /* the clock looked at 4 times a second */
		int got = mv_event(&e, to) == 1;
		if (page == P_TIME && mv_clock() != shown_t) { shown_t = mv_clock(); time_show(); }
		if (!got) { if (mv_ui_event(u, 0, &a) != 1) continue; }
		else {
			if (e.type == MV_EV_CLOSE && e.win == w) break;
			if (e.type == MV_EV_MENU && e.key >= M_CLOSE) {
				if (e.key == M_CLOSE) break;
				if (e.key == M_ABOUT) say_ok("О программе", "Настройки — язык, клавиатура, дата и время Malvina OS.");
				continue;
			}
			int r = mv_ui_event(u, &e, &a);
			if (r != 1) continue;
		}
		if (a.id == side && a.what == MV_UI_CHANGE) { show(a.value); continue; }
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
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
