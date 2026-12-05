/* О4.7 o4menu: the menus of the test (the frames' check reads the same items from the run's MENUITEMS lines) */
#define CTRL MV_MOD_CTRL
static const struct mv_menu_item menu_a[] = {
	{ "Файл", 0, 0, 0, 0, 0, 0, { 0 } },
	{ "Новый", 11, 0, 1, 0, 0x11, CTRL, { 0 } },
	{ "Открыть…", 12, 0, 1, 0, 0x12, CTRL, { 0 } },
	{ 0, 0, MV_MENU_SEP, 1, 0, 0, 0, { 0 } },
	{ "Выход", 13, 0, 1, 0, 0x14, CTRL, { 0 } },
	{ "Правка", 0, 0, 0, 0, 0, 0, { 0 } },
	{ "Отменить", 21, 0, 1, 0, 0x1D, CTRL, { 0 } },
	{ "Повторить", 22, MV_MENU_OFF, 1, 0, 0x1C, CTRL, { 0 } },
	{ 0, 0, MV_MENU_SEP, 1, 0, 0, 0, { 0 } },
	{ "Копировать", 23, 0, 1, 0, 0x06, CTRL, { 0 } },
	{ "Показывать сетку", 24, MV_MENU_CHECKED, 1, 0, 0x0A, CTRL | MV_MOD_SHIFT, { 0 } },
	{ "Выделить", 25, MV_MENU_SUB, 1, 0, 0, 0, { 0 } },
	{ "Всё", 26, 0, 2, 0, 0x04, CTRL, { 0 } },
	{ "Строку", 27, 0, 2, 0, 0, 0, { 0 } },
	{ "Вид", 0, 0, 0, 0, 0, 0, { 0 } },
	{ "Очень длинный пункт меню с обрезкой", 31, 0, 1, 0, 0x3B, 0, { 0 } },   /* 31 bytes: 15 letters shown */
};
#define NA (int)(sizeof menu_a / sizeof menu_a[0])
static const struct mv_menu_item ctx[] = {
	{ "Копировать", 41, 0, 1, 0, 0x06, CTRL, { 0 } },
	{ "Вставить", 42, MV_MENU_OFF, 1, 0, 0x19, CTRL, { 0 } },
	{ 0, 0, MV_MENU_SEP, 1, 0, 0, 0, { 0 } },
	{ "Очистить", 43, 0, 1, 0, 0, 0, { 0 } },
};
/* wrong ones: a submenu item after a plain one, a 9th title, an item with no id, a title in a context menu,
 * a submenu in a submenu, an item before any title */
static const struct mv_menu_item bad1[] = { { "A", 0, 0, 0, 0, 0, 0, { 0 } }, { "b", 1, 0, 1, 0, 0, 0, { 0 } }, { "c", 2, 0, 2, 0, 0, 0, { 0 } } };
static const struct mv_menu_item bad2[] = {
	{ "1", 0, 0, 0, 0, 0, 0, { 0 } }, { "2", 0, 0, 0, 0, 0, 0, { 0 } }, { "3", 0, 0, 0, 0, 0, 0, { 0 } }, { "4", 0, 0, 0, 0, 0, 0, { 0 } },
	{ "5", 0, 0, 0, 0, 0, 0, { 0 } }, { "6", 0, 0, 0, 0, 0, 0, { 0 } }, { "7", 0, 0, 0, 0, 0, 0, { 0 } }, { "8", 0, 0, 0, 0, 0, 0, { 0 } },
	{ "9", 0, 0, 0, 0, 0, 0, { 0 } } };
static const struct mv_menu_item bad3[] = { { "A", 0, 0, 0, 0, 0, 0, { 0 } }, { "b", 0, 0, 1, 0, 0, 0, { 0 } } };
static const struct mv_menu_item bad5[] = { { "A", 0, 0, 0, 0, 0, 0, { 0 } }, { "b", 1, MV_MENU_SUB, 1, 0, 0, 0, { 0 } }, { "c", 2, MV_MENU_SUB, 2, 0, 0, 0, { 0 } } };
static const struct mv_menu_item bad6[] = { { "b", 1, 0, 1, 0, 0, 0, { 0 } } };
static int32_t menu_set(struct cli *c, int which)
{
	switch (which) {
	case 0: return mv_win_menu(c->win, menu_a, NA);
	case 1: return mv_win_menu(c->win, bad1, 3);
	case 2: return mv_win_menu(c->win, bad2, 9);
	case 3: return mv_win_menu(c->win, bad3, 2);
	case 4: return mv_menu_popup(c->win, menu_a, 2, 0, 0);
	case 5: return mv_win_menu(c->win, bad5, 3);
	case 6: return mv_win_menu(c->win, bad6, 1);
	case 7: return mv_win_menu(c->win, 0, 0);
	}
	return -1;
}
