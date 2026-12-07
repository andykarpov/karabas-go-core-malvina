/* О4.8: the desktop to look at and use on the board (no checks): the top bar and the Dock, the editor's
 * window with its menu and a context menu, the dialog "Настройки" of the ui library (its OK asks in an alert),
 * and two MVX2 programs with their own icons from the pack (Рисовалка, Часы). Windows move by their titles
 * and by Alt + the left button, resize by their edges, minimise to the Dock, Alt+Tab switches. Runs until
 * the machine is reset. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
int32_t __mv_wm_start(void);
mv_err_t __mv_wm_desktop(int32_t on);
static void say(const char *f, ...)
{
	char b[200];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}

/* ---------------------------------------------------------------- the editor: a menu, text, a context menu */
#define CTRL MV_MOD_CTRL
static const struct mv_menu_item menu[] = {
	{ "Файл", 0, 0, 0, 0, 0, 0, 0, 0 },
	{ "Новый", 11, 0, 1, 0, 0x11, CTRL, 0, 0 },
	{ 0, 0, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ "Закрыть", 13, 0, 1, 0, 0x1A, CTRL, 0, 0 },
	{ "Правка", 0, 0, 0, 0, 0, 0, 0, 0 },
	{ "Копировать", 23, 0, 1, 0, 0x06, CTRL, 0, 0 },
	{ "Показывать сетку", 24, MV_MENU_CHECKED, 1, 0, 0x0A, CTRL | MV_MOD_SHIFT, 0, 0 },
	{ "Вид", 0, 0, 0, 0, 0, 0, 0, 0 },
	{ "Крупнее", 31, 0, 1, 0, 0x2E, CTRL, 0, 0 },
	{ "Мельче", 32, 0, 1, 0, 0x2D, CTRL, 0, 0 },
};
static const struct mv_menu_item ctx[] = {
	{ "Копировать", 41, 0, 1, 0, 0x06, CTRL, 0, 0 },
	{ "Вставить", 42, MV_MENU_OFF, 1, 0, 0x19, CTRL, 0, 0 },
	{ 0, 0, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ "Очистить", 43, 0, 1, 0, 0, 0, 0, 0 },
};
static const char *text[] = {
	"Malvina: своя машина для своей новой ОС.",
	"TG68K в SRAM, ускоритель окон и блиттер в SDRAM.",
	"",
	"Окна двигаются за заголовок и Alt + левой кнопкой,",
	"меняют размер за край, сворачиваются в Dock.",
	"Alt+Tab — переключение программ, F10 — меню.",
	"Правая кнопка в этом окне — контекстное меню.",
};
static int grid = 1, size = 13;
static void editor_paint(mv_win_t *w, int32_t cw, int32_t ch)
{
	mv_surface_t *s = mv_win_surface(w);
	mv_fill(s, 0, 0xFFFFFFFFu);
	if (grid)
		for (int32_t y = 30; y < ch; y += 20) mv_fill(s, &(mv_rect_t){ 0, (int16_t)y, (int16_t)cw, 1 }, 0xFFE8ECF2u);
	mv_font_t *f = mv_font_open(0, (uint32_t)size, 0), *b = mv_font_open(0, (uint32_t)size + 3, MV_FONT_BOLD);
	if (b) mv_text(s, b, 14, 26, "Отчёт", -1, 0xFF203048u);
	for (int k = 0; f && k < (int)(sizeof text / sizeof text[0]); k++) mv_text(s, f, 14, 48 + k * (size + 7), text[k], -1, 0xFF303640u);
	mv_win_update(w, 0);
}
static int32_t editor(void *arg)
{
	(void)arg;
	int32_t cw = 420, ch = 230;
	struct mv_win_new n = { sizeof n, "Отчёт — Редактор текста", 40, 60, cw, ch, MV_WIN_DECOR | MV_WIN_RESIZE | MV_WIN_SHADOW, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *w = mv_win_open(&n);
	if (!w) return 1;
	mv_win_menu(w, menu, sizeof menu / sizeof menu[0]);
	editor_paint(w, cw, ch);
	struct mv_event e = { sizeof e };
	for (;;) {
		if (mv_event(&e, MV_FOREVER) != 1) continue;
		if (e.type == MV_EV_CLOSE) break;
		if (e.type == MV_EV_RESIZE) { cw = e.w; ch = e.h; editor_paint(w, cw, ch); }
		if (e.type == MV_EV_BUTTON_DOWN && e.button == 2) mv_menu_popup(w, ctx, sizeof ctx / sizeof ctx[0], e.x, e.y);
		if (e.type == MV_EV_MENU) {
			if (e.key == 13) break;
			if (e.key == 24) { grid = !grid; mv_win_menu_state(w, 24, grid ? MV_MENU_CHECKED : 0); editor_paint(w, cw, ch); }
			if (e.key == 31 && size < 20) { size = size == 16 ? 18 : size == 14 ? 16 : size + 1; editor_paint(w, cw, ch); }
			if (e.key == 32 && size > 10) { size = size == 18 ? 16 : size == 16 ? 14 : size - 1; editor_paint(w, cw, ch); }
			if (e.key == 23 || e.key == 41) mv_clip_put("text/plain;charset=utf-8", text[0], (uint32_t)strlen(text[0]));
		}
	}
	mv_win_close(w);
	return 0;
}

/* ---------------------------------------------------------------- the dialog of the ui library */
enum { TABS = 1, L_NAME, F_NAME, L_FIND, F_FIND, CH_SHADOW, CH_SECS, R_800, R_640, LIST, B_CANCEL, B_OK, DROP, G_LABEL, G_CHECK, S_V };
static const char *tabs4[] = { "Общие", "Экран", "Клавиатура", "Звук" };
static const char *progs[] = { "Диск", "Терминал", "Документы", "Калькулятор", "Рисовалка", "Часы", "Ещё одна", "Настройки", "Корзина", "Справка" };
static const char *depth[] = { "65 536 цветов", "256 цветов" };
static int add(mv_ui_t *u, uint16_t kind, uint16_t flags, int x, int y, int w, int page, const char *t, int32_t value)
{
	struct mv_ui_item it = { sizeof it, kind, flags, (int16_t)x, (int16_t)y, (int16_t)w, 0, (uint8_t)page, 0, (int16_t)(page ? TABS : 0) };
	it.text = t; it.value = value;
	if (kind == MV_UI_RADIO) it.group = 1;
	if (kind == MV_UI_LIST) it.h = 142;
	return mv_ui_add(u, &it);
}
static int32_t dialog(void *arg)
{
	(void)arg;
	struct mv_win_new n = { sizeof n, "Настройки", 220, 70, 558, 420, MV_WIN_DECOR | MV_WIN_RESIZE | MV_WIN_SHADOW, MV_FMT_RGB565, 255, 0, 0 };
	n.min_w = 558; n.min_h = 420;
	mv_win_t *w = mv_win_open(&n);
	if (!w) return 1;
	mv_ui_t *u = mv_ui_new(w);
	if (!u) return 2;
	add(u, MV_UI_TABS, MV_UI_WIDE, 13, 11, 532, 0, "", 1);
	add(u, MV_UI_LABEL, 0, 13, 61, 0, 2, "Имя машины:", 0);
	add(u, MV_UI_FIELD, 0, 133, 57, 200, 2, "Malvina", 0);
	add(u, MV_UI_LABEL, 0, 13, 95, 0, 2, "Поиск:", 0);
	{
		struct mv_ui_item it = { sizeof it, MV_UI_FIELD, 0, 133, 91, 200, 0, 2, 0, TABS };
		it.text = ""; it.hint = "Введите имя…"; it.max = 40;
		mv_ui_add(u, &it);
	}
	add(u, MV_UI_CHECK, 0, 13, 203, 0, 2, "Тени окон", 1);
	add(u, MV_UI_CHECK, 0, 13, 229, 0, 2, "Часы с секундами", 0);
	add(u, MV_UI_RADIO, 0, 273, 203, 0, 2, "800 × 600", 1);
	add(u, MV_UI_RADIO, 0, 273, 229, 0, 2, "640 × 480", 0);
	add(u, MV_UI_LIST, MV_UI_RIGHT, 363, 57, 182, 2, "", 1);
	add(u, MV_UI_BUTTON, MV_UI_RIGHT | MV_UI_BOTTOM | MV_UI_CANCEL, 315, 383, 110, 0, "Отмена", 0);
	add(u, MV_UI_BUTTON, MV_UI_RIGHT | MV_UI_BOTTOM | MV_UI_DEFAULT, 435, 383, 110, 0, "OK", 0);
	add(u, MV_UI_DROP, 0, 273, 293, 170, 2, "", 0);
	add(u, MV_UI_LABEL, 0, 13, 61, 0, 1, "Здесь — общие настройки", 0);
	add(u, MV_UI_CHECK, 0, 13, 91, 0, 1, "Запускать при старте", 0);
	{
		struct mv_ui_item v = { sizeof v, MV_UI_SCROLL, MV_UI_RIGHT, 530, 230, 0, 120, 2, 0, TABS };
		v.max = 50; v.page_size = 10;
		mv_ui_add(u, &v);
	}
	mv_ui_items(u, TABS, tabs4, 4);
	mv_ui_items(u, LIST, progs, 10);
	mv_ui_items(u, DROP, depth, 2);
	mv_ui_draw(u);
	static const char *const yn[] = { "Да", "Нет" };
	struct mv_event e = { sizeof e };
	struct mv_ui_act a = { sizeof a };
	int quit = 0;
	while (!quit) {
		uint32_t to = mv_ui_timeout(u);
		int got = mv_event(&e, to) == 1;
		int r = got ? mv_ui_event(u, &e, &a) : mv_ui_event(u, 0, &a);
		if (got && e.type == MV_EV_CLOSE && e.win == w) break;
		if (r != 1) continue;
		if (a.what == MV_UI_PRESS && a.id == B_OK) mv_ui_alert(u, "Вопрос", "Сохранить изменения перед выходом?", yn, 2);
		if (a.what == MV_UI_PRESS && a.id == B_CANCEL) quit = 1;
		if (a.what == MV_UI_ANSWER && a.value == 0) quit = 1;
	}
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}

/* ---------------------------------------------------------------- the machine */
int32_t k_init_task(void *arg)
{
	(void)arg;
	long fs = __mv_fs_start(), wm = __mv_wm_start();   /* in this order: wm reads the disk */
	say("o4demo: the fs task %ld, the wm task %ld\n", fs, wm);
	__mv_wm_desktop(1);
	struct mv_spawn a = { sizeof a, editor, 0, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "Редактор текста" };
	struct mv_spawn d = { sizeof d, dialog, 0, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "Настройки" };
	mv_task_spawn(&a);
	static const char *const pk[] = { "Рисовалка", "Часы" };
	for (int k = 0; k < 2; k++) {
		struct mv_exec x = { sizeof x, pk[k], 0, 0, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
		say("o4demo: %s %ld\n", pk[k], (long)mv_exec(&x));
	}
	mv_task_spawn(&d);
	say("o4demo: running (until a reset)\n");
	for (;;) {
		mv_sleep_us(1000000);
	}
}
