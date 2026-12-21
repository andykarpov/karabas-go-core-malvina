/* О6.2 o6ui: the ui's new elements (OS-API 61; sketch o6-files.png A): the side list (headings, rows with a sub
 * line, a grey row not chosen, icons 16), the table (columns: a sorted one with its mark, one at the right, the
 * rest; cells by '\t', icons, a long name cut, a grey row; the scroll bar; a click on a title: MV_UI_SORT; no rows:
 * the hint), a grid in its field (icons 32, without the focus grey), a progress bar; the keys and the mouse.
 * Frames: o6uicheck.py draws the window's content again from the library's state (__mv_ui_dump), pixel by pixel. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"
#include "ui.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
void __mv_ui_dump(mv_ui_t *u, void (*out)(const char *line));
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
static struct mv_mem_info mem(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m; }
static void point(int x, int y, int buttons, int wheel)
{
	say("EMU MOUSE %d %d %d %d\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons, wheel);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}

/* ---------------------------------------------------------------- the program */
enum { C_DUMP = 1, C_FOCUS, C_GET, C_SET, C_ROWS0, C_SORTDOWN, C_RECT, C_FREE, C_BADICONS, C_BADCOLS, C_BADKIND, C_MARKED, C_MARK, C_NUMBERS };
#define LOGN 64
struct act { int16_t id; uint8_t what; int32_t value; };
static struct {
	volatile int cmd, ready;
	volatile int32_t ca, cb, cc, res;
	int32_t rows[40];                       /* C_MARKED's */
	mv_win_t *win;
	mv_ui_t *u;
	mv_rect_t in;
	volatile int n;
	struct act log[LOGN];
} P;
enum { SIDE = 1, TABLE, GRID, PROG, B_BACK, B_UP, B_DOWN };
#define NROWS 30
static mv_surface_t *ic16, *ic32;
/* the test's icons: side n, k-th: a square with a rim, colours from k (o6uicheck.py: the same) */
static mv_surface_t *icons(int n, int count)
{
	mv_surface_t *s = mv_surface_new(16 * (uint32_t)n, (uint32_t)n, MV_FMT_ARGB4444, 0);
	static uint16_t px[32 * 32];
	for (int k = 0; s && k < count; k++) {
		for (int j = 0; j < n; j++)
			for (int i = 0; i < n; i++) {
				int a = i >= 2 && i < n - 2 && j >= 2 && j < n - 2 ? 15 : i >= 1 && i < n - 1 && j >= 1 && j < n - 1 ? 7 : 0;
				px[j * n + i] = (uint16_t)(a << 12 | (k * 5 + 3) % 16 << 8 | (i + k) % 16 << 4 | (j * 2 + k) % 16);
			}
		mv_put(s, n * k, 0, px, (uint32_t)n, (uint32_t)n, (uint32_t)n * 2, MV_FMT_ARGB4444);
	}
	return s;
}
static const struct mv_ui_col cols[] = { { "Имя", 0, MV_UI_COL_UP }, { "Размер", 80, MV_UI_COL_RIGHT }, { "Изменён", 130, 0 } };
static int build(mv_ui_t *u)
{
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_SIDE, MV_UI_TALL, 0, 0, 140, 452, 0, 0, 0, "", 0, 1, 0, 0 },
		{ sizeof it[0], MV_UI_TABLE, MV_UI_WIDE | MV_UI_MULTI, 150, 10, 540, 250, 0, 0, 0, "", "Папка пуста", 4, 0, 0 },
		{ sizeof it[0], MV_UI_GRID, MV_UI_MULTI, 150, 270, 360, 150, 0, 0, 0, "", 0, 2, 0, 0 },
		{ sizeof it[0], MV_UI_PROGRESS, 0, 520, 300, 170, 0, 0, 0, 0, "", 0, 30, 100, 0 },
		{ sizeof it[0], MV_UI_BUTTON, 0, 520, 340, 26, 24, 0, 0, 0, "", "Назад (Alt+Left)", MV_UI_MARK_LEFT, 0, 0 },   /* OS-API 61 (л) */
		{ sizeof it[0], MV_UI_BUTTON, 0, 552, 340, 90, 0, 0, 0, 0, "Вверх", 0, MV_UI_MARK_UP, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_OFF, 648, 340, 26, 24, 0, 0, 0, "", "Вниз", MV_UI_MARK_DOWN, 0, 0 },
	};
	for (int k = 0; k < 7; k++) if (mv_ui_add(u, &it[k]) != k + 1) return 1;
	static const struct mv_ui_row side[] = {
		{ "ТОМА", 0, -1, MV_UI_ROW_HEAD }, { "Диск", "9,8 МБ свободно", 0, 0 }, { "SD2", "нет карты", 1, MV_UI_ROW_OFF },
		{ "RAM", "1,1 МБ свободно", 2, 0 }, { "МЕСТА", 0, -1, MV_UI_ROW_HEAD }, { "Документы", 0, 3, 0 },
		{ "Программы", 0, 3, 0 }, { "Корзина", 0, 4, 0 },
	};
	static char text[NROWS][160];
	static struct mv_ui_row rows[NROWS];
	for (int k = 0; k < NROWS; k++) {
		if (k == 3) snprintf(text[k], sizeof text[k], "отчёт за декабрь 2026 года, окончательный вариант.txt\t12 КБ\t06.12.2026 17:40");
		else snprintf(text[k], sizeof text[k], "файл %02d.txt\t%d КБ\t0%d.12.2026 1%d:%02d", k, k * 7 + 1, k % 7 + 1, k % 10, k * 2 % 60);
		rows[k] = (struct mv_ui_row){ text[k], 0, k % 3, k == 5 ? MV_UI_ROW_OFF : 0 };
	}
	static const struct mv_ui_row cells[] = {
		{ "System", 0, 0, 0 }, { "Fonts", 0, 1, 0 }, { "Программы", 0, 2, 0 }, { "очень длинное имя файла.txt", 0, 3, 0 },
		{ "term.mvx", 0, 4, 0 }, { "lua.mvx", 0, 0, 0 }, { "заметки.lua", 0, 1, 0 }, { "z.txt", 0, 2, 0 },
	};
	if (mv_ui_rows(u, SIDE, side, 8) || mv_ui_columns(u, TABLE, cols, 3) || mv_ui_rows(u, TABLE, rows, NROWS) || mv_ui_rows(u, GRID, cells, 8)) return 2;
	if (mv_ui_icons(u, SIDE, ic16) || mv_ui_icons(u, TABLE, ic16) || mv_ui_icons(u, GRID, ic32)) return 3;
	return mv_ui_focus(u, TABLE) ? 4 : 0;
}
static void out_line(const char *l) { __mv_kdebug(l); }
static volatile int tip_up;
static char tip_text[160];
static void out_tip(const char *l)
{
	if (strncmp(l, "UITIP ", 6)) return;
	tip_up = 1;
	const char *p = l;
	for (int k = 0; k < 4 && p; k++) { p = strchr(p, ' '); if (p) p++; }
	int n = 0;
	for (; p && p[0] && p[1] && p[0] != '\n' && n < (int)sizeof tip_text - 1; p += 2) {
		int h = (p[0] <= '9' ? p[0] - '0' : p[0] - 'A' + 10) << 4 | (p[1] <= '9' ? p[1] - '0' : p[1] - 'A' + 10);
		tip_text[n++] = (char)h;
	}
	tip_text[n] = 0;
}
static int32_t cmd(int what, int32_t a, int32_t b);
static int tip(void) { tip_up = 0; tip_text[0] = 0; cmd(C_DUMP, 1, 0); return tip_up; }
static int32_t prog(void *arg)
{
	(void)arg;
	struct mv_win_new n = { sizeof n, "Файлы", 40, 60, 700, 452, MV_WIN_DECOR | MV_WIN_RESIZE, MV_FMT_RGB565, 255, 300, 200 };
	ic16 = icons(16, 5);
	ic32 = icons(32, 5);
	P.win = mv_win_open(&n);
	if (!ic16 || !ic32 || !P.win || !(P.u = mv_ui_new(P.win))) { P.ready = -1; return 1; }
	P.ready = build(P.u) ? -2 : 1;
	mv_ui_draw(P.u);
	struct mv_event e = { .size = sizeof e };
	for (;;) {
		struct mv_ui_act a = { .size = sizeof a };
		uint32_t to = P.u ? mv_ui_timeout(P.u) : MV_FOREVER;
		int got = mv_event(&e, to < 5000 ? to : 5000) == 1;
		if (P.u && got && mv_ui_event(P.u, &e, &a) == 1 && P.n < LOGN) P.log[P.n++] = (struct act){ (int16_t)a.id, (uint8_t)a.what, a.value };
		if (P.u && !mv_ui_timeout(P.u) && mv_ui_event(P.u, 0, &a) == 1 && P.n < LOGN) P.log[P.n++] = (struct act){ (int16_t)a.id, (uint8_t)a.what, a.value };
		if (!P.cmd) continue;
		switch (P.cmd) {
		case C_DUMP: __mv_ui_dump(P.u, P.ca ? out_tip : out_line); P.res = 0; break;   /* ca: only whether a tooltip is up */
		case C_FOCUS: P.res = mv_ui_focus(P.u, P.ca); break;
		case C_GET: P.res = mv_ui_get(P.u, P.ca); break;
		case C_SET: P.res = mv_ui_set(P.u, P.ca, P.cb); break;
		case C_ROWS0: P.res = mv_ui_rows(P.u, TABLE, 0, 0); break;
		case C_SORTDOWN: {
			static const struct mv_ui_col c2[] = { { "Имя", 0, 0 }, { "Размер", 80, MV_UI_COL_RIGHT | MV_UI_COL_DOWN }, { "Изменён", 130, 0 } };
			P.res = mv_ui_columns(P.u, TABLE, c2, 3);
			break;
		}
		case C_RECT: P.res = mv_win_rect(P.win, &P.in, 0); break;
		case C_MARKED: P.res = mv_ui_marked(P.u, P.ca, P.cb ? P.rows : 0, (uint32_t)P.cb); break;
		case C_MARK: P.res = mv_ui_mark(P.u, P.ca, P.cb, P.cc); break;
		case C_BADICONS: {
			mv_surface_t *s = mv_surface_new(100, 10, MV_FMT_ARGB4444, 0);
			P.res = mv_ui_icons(P.u, TABLE, s);
			mv_surface_free(s);
			break;
		}
		case C_BADCOLS: {
			static struct mv_ui_col c9[9];
			P.res = mv_ui_columns(P.u, TABLE, c9, 9);
			break;
		}
		case C_BADKIND: {               /* a number field: min over max */
			struct mv_ui_item it = { sizeof it, MV_UI_NUMBER, 0, 0, 0, 50, 0, 0, 0, 0, "", 0, 5, 4, 0, 5 };
			P.res = mv_ui_add(P.u, &it);
			break;
		}
		case C_NUMBERS: {               /* OS-API 61, О6.3: the window anew, number fields only */
			mv_ui_free(P.u);
			P.u = mv_ui_new(P.win);
			struct mv_ui_item it[] = {
				{ sizeof it[0], MV_UI_NUMBER, 0, 20, 20, 50, 0, 0, 0, 0, "", 0, 7, 23, 0, 0 },     /* hours */
				{ sizeof it[0], MV_UI_NUMBER, 0, 80, 20, 50, 0, 0, 0, 0, "", 0, 0, 59, 0, 0 },     /* minutes */
				{ sizeof it[0], MV_UI_NUMBER, 0, 140, 20, 70, 0, 0, 0, 0, "", 0, 2026, 2099, 0, 1980 },
				{ sizeof it[0], MV_UI_NUMBER, 0, 220, 20, 56, 0, 0, 0, 0, "", 0, 3, 14, 0, -12 },
				{ sizeof it[0], MV_UI_NUMBER, MV_UI_OFF, 286, 20, 50, 0, 0, 0, 0, "", 0, 99, 9, 0, 0 },   /* clamped to 9 */
				{ offsetof(struct mv_ui_item, min), MV_UI_NUMBER, 0, 346, 20, 60, 0, 0, 0, 0, "", 0, -5, 100, 0, 0 },   /* an older size: min 0 */
			};
			P.res = 0;
			for (int k = 0; k < 6; k++) if (mv_ui_add(P.u, &it[k]) != k + 1) P.res = -1 - k;
			if (!P.res) P.res = mv_ui_text(P.u, 1, "5") == MV_EINVAL ? 0 : -10;
			mv_ui_draw(P.u);
			break;
		}
		case C_FREE:
			mv_ui_free(P.u); P.u = 0;
			mv_win_close(P.win);
			mv_surface_free(ic16); mv_surface_free(ic32);
			P.res = 0;
			P.cmd = 0;
			return 0;
		}
		P.cmd = 0;
	}
	return 0;
}
static int32_t cmd(int what, int32_t a, int32_t b)
{
	P.ca = a; P.cb = b; P.cmd = what;
	while (P.cmd) mv_sleep_us(1000);
	quiet(30);
	return P.res;
}
static void settle(void)                 /* no new action for 250 ms (a redraw of the table is slow: a key's action comes late) */
{
	int n;
	for (int t = 0; t < 12; t++) { n = P.n; quiet(250); if (P.n == n) return; }
}
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(80); settle(); }
/* OS-API 61 с: the selected rows as "a b c" (up to 40), their count first: "3: 4 6 7" */
static const char *sel_of(int id)
{
	static char b[300];
	int32_t n = cmd(C_MARKED, id, 40), k = snprintf(b, sizeof b, "%ld:", (long)n);
	for (int32_t i = 0; i < n && i < 40; i++) k += snprintf(b + k, sizeof b - k, " %ld", (long)P.rows[i]);
	return b;
}
static int sel_is(int id, const char *want) { const char *g = sel_of(id); if (strcmp(g, want)) say("  selected %s, want %s\n", g, want); return !strcmp(g, want); }
static void click(int x, int y) { point(P.in.x + x, P.in.y + y, 1, 0); point(P.in.x + x, P.in.y + y, 0, 0); quiet(30); }
static void mod_click(const char *mod, int x, int y) { char b[16]; snprintf(b, sizeof b, "%s", mod); keys(b); click(x, y); snprintf(b, sizeof b, "%su", mod); keys(b); settle(); }
static int edits(int from, int id)       /* since from: only MV_UI_EDIT of id (a number typed, not a value yet) */
{
	for (int k = from; k < P.n; k++) if (P.log[k].id != id || P.log[k].what != MV_UI_EDIT) return 0;
	return 1;
}
static int last(int from, int id, int what, int32_t value)   /* exactly one action since from: this one */
{
	for (int t = 0; t < 500 && P.n == from; t++) quiet(1);   /* a key's action may come late (a redraw before it) */
	quiet(30);
	int ok = P.n == from + 1 && P.log[from].id == id && P.log[from].what == what && P.log[from].value == value;
	if (!ok) for (int i = from; i < P.n; i++) say("  action %d: id %d what %d value %ld\n", i - from, P.log[i].id, P.log[i].what, (long)P.log[i].value);
	return ok;
}
static void shot_here(const char *name)   /* the pointer where it is (a tooltip kept) */
{
	say("UISHOT %s %d %d %d %d\n", name, P.in.x, P.in.y, P.in.w, P.in.h);
	cmd(C_DUMP, 0, 0);
	say("EMU SHOTS 1 %s\n", name);
	quiet(100);
}
static void shot(const char *name)
{
	point(790, 590, 0, 0);
	say("UISHOT %s %d %d %d %d\n", name, P.in.x, P.in.y, P.in.w, P.in.h);
	cmd(C_DUMP, 0, 0);
	say("EMU SHOTS 1 %s\n", name);
	quiet(100);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0);
	mv_font_open(0, 11, 0); mv_font_open(0, 11, MV_FONT_BOLD);
	struct mv_mem_info m0 = mem();
	struct mv_spawn sp = { sizeof sp, prog, 0, 16384, MV_PRI_NORMAL, { 0 }, "files" };
	mv_task_spawn(&sp);
	for (int k = 0; k < 500 && !P.ready; k++) quiet(10);
	check("the window, its side list, table, grid, progress bar, rows, columns, icons", P.ready, 1);
	if (P.ready != 1) goto end;
	quiet(200);
	cmd(C_RECT, 0, 0);
	check("mv_ui_icons: a surface not 16 squares a row: MV_EINVAL", cmd(C_BADICONS, 0, 0), MV_EINVAL);
	check("mv_ui_columns: 9 columns: MV_EINVAL", cmd(C_BADCOLS, 0, 0), MV_EINVAL);
	check("mv_ui_add: a number field's min over its max: MV_EINVAL", cmd(C_BADKIND, 0, 0), MV_EINVAL);
	shot("u1");

	int f = P.n;
	keys("77 77u");                         /* End: the last row, scrolled */
	check("the table: End: the last row (MV_UI_CHANGE 29)", last(f, TABLE, MV_UI_CHANGE, 29) && cmd(C_GET, TABLE, 0) == 29, 1);
	keys("43 43u");                         /* Tab: the grid */
	f = P.n;
	keys("78 78u");                         /* PgDn: a page of rows down */
	check("Tab: the grid (3 columns beside its scroll bar); PgDn: a row down (2 -> 5)", last(f, GRID, MV_UI_CHANGE, 5), 1);
	keys("82 82u");                         /* О30 (from o6apps): Up a row (5 -> 2), Down a row back (2 -> 5) */
	f = P.n;
	keys("81 81u");
	check("  Down: the cell a row below (2 -> 5), not the next", last(f, GRID, MV_UI_CHANGE, 5), 1);
	cmd(C_SET, PROG, 100);
	check("the progress bar: 100", cmd(C_GET, PROG, 0), 100);
	cmd(C_SET, PROG, 140);
	check("  140: clamped to its max", cmd(C_GET, PROG, 0), 100);
	cmd(C_SET, PROG, 65);
	shot("u2");

	/* the mouse: the titles, the side list, the rows */
	f = P.n;
	click(150 + 1 + 312 + 20, 12);          /* "Размер": the rows 540 - 2 - 16 (the scroll bar) = 522 wide: 312, 80, 130 */
	check("a click on the title \"Размер\": MV_UI_SORT 1 (up)", last(f, TABLE, MV_UI_SORT, 1), 1);
	f = P.n;
	click(150 + 20, 12);
	check("on \"Имя\" (sorted up): MV_UI_SORT 0 + 0x100 (down)", last(f, TABLE, MV_UI_SORT, 0x100), 1);
	f = P.n;
	click(40, 4 + 24 + 40 + 20);            /* SD2: grey */
	click(40, 4 + 8);                       /* the heading */
	check("the side list: the grey SD2, the heading: nothing", P.n, f);
	click(40, 4 + 24 + 3 * 40 + 24 + 12);   /* Документы */
	check("  \"Документы\": MV_UI_CHANGE 5", last(f, SIDE, MV_UI_CHANGE, 5), 1);
	f = P.n;
	point(P.in.x + 300, P.in.y + 100, 0, 0);
	point(P.in.x + 300, P.in.y + 100, 0, 1);   /* the wheel up: 3 rows back */
	point(P.in.x + 300, P.in.y + 100, 0, 0);
	cmd(C_DUMP, 0, 0);
	check("  the wheel over the table: no action", P.n, f);
	click(300, 10 + 23 + 20 * 2 + 10);      /* the third row shown */
	int32_t row = cmd(C_GET, TABLE, 0);
	check("a click on a row of the table: it selected (16 after the wheel: 19 - 3)", row, 16 + 2);
	f = P.n;
	point(P.in.x + 300, P.in.y + 10 + 23 + 50, 1, 0); point(P.in.x + 300, P.in.y + 10 + 23 + 50, 0, 0);
	point(P.in.x + 300, P.in.y + 10 + 23 + 50, 1, 0); point(P.in.x + 300, P.in.y + 10 + 23 + 50, 0, 0);
	check("  a double click: MV_UI_ENTER", P.n >= f + 1 && P.log[P.n - 1].what == MV_UI_ENTER && P.log[P.n - 1].value == row, 1);

	/* the tooltips: a cut text under the pointer for 0.6 s */
	cmd(C_SET, TABLE, 3);                   /* the long name: the first row shown */
	point(790, 590, 0, 0);
	int lx = P.in.x + 300, ly = P.in.y + 10 + 23 + 10;
	point(lx, ly, 0, 0);
	quiet(300);
	check("a table's cut name under the pointer: no tooltip at 0.3 s", tip(), 0);
	quiet(500);
	check("  at 0.8 s: its tooltip, the whole name",
	      tip() && !strcmp(tip_text, "отчёт за декабрь 2026 года, окончательный вариант.txt"), 1);
	point(P.in.x + 150 + 1 + 312 + 40, ly, 0, 0);
	quiet(800);
	check("  to its size (not cut): gone, none", tip(), 0);
	point(lx, ly, 0, 0);
	quiet(800);
	check("  back: again", tip(), 1);
	f = P.n;
	click(300, 10 + 23 + 10);
	check("  a click: gone (the click a row's as always)", tip() == 0 && P.n == f, 1);
	int gx = P.in.x + 190 + 44, gy = P.in.y + 276 + 30;   /* the grid's first cell: "очень длин…" */
	point(gx, gy, 0, 0);
	quiet(800);
	check("a grid's cut name: its tooltip", tip() && !strcmp(tip_text, "очень длинное имя файла.txt"), 1);
	shot_here("u4");
	point(gx + 88, gy, 0, 0);
	quiet(800);
	check("  the next cell (\"term.mvx\", whole): none", tip(), 0);
	f = P.n;                                /* О30 (from o6apps): a double click on a cell: MV_UI_ENTER of it */
	point(gx + 88, gy, 1, 0); point(gx + 88, gy, 0, 0); point(gx + 88, gy, 1, 0); point(gx + 88, gy, 0, 0);
	quiet(100);
	check("  a double click on a grid's cell: MV_UI_ENTER of it (the one selected)", P.n >= f + 2 && P.log[P.n - 1].what == MV_UI_ENTER && P.log[P.n - 1].id == GRID && P.log[P.n - 1].value == cmd(C_GET, GRID, 0), 1);
	point(P.in.x + 60, P.in.y + 4 + 24 + 40 + 10, 0, 0);
	quiet(800);
	check("the side list: SD2's name not cut: none", tip(), 0);
	point(gx, gy, 0, 0);
	quiet(800);
	keys("43 43u");
	check("a key: gone", tip(), 0);
	point(P.in.x + 533, P.in.y + 352, 0, 0);   /* (л) a button's hint: its tooltip */
	quiet(800);
	check("a button ◀ with a hint: its tooltip", tip() && !strcmp(tip_text, "Назад (Alt+Left)"), 1);
	shot_here("u6");
	point(P.in.x + 597, P.in.y + 352, 0, 0);
	quiet(800);
	check("  \"▲ Вверх\" without a hint: none", tip(), 0);
	point(P.in.x + 661, P.in.y + 352, 0, 0);
	quiet(800);
	check("  ▼ off, with a hint: its tooltip too", tip() && !strcmp(tip_text, "Вниз"), 1);
	f = P.n;
	click(533, 352);
	check("  a click: gone, the button pressed", tip() == 0 && last(f, B_BACK, MV_UI_PRESS, 0), 1);

	/* OS-API 61 с: several rows selected (the table and the grid MV_UI_MULTI) */
#define RY(k) (10 + 23 + 20 * (k) + 10)
	cmd(C_FOCUS, TABLE, 0);
	cmd(C_SET, TABLE, 0);
	check("MULTI: mv_ui_set: only its row selected", sel_is(TABLE, "1: 0"), 1);
	f = P.n; click(300, RY(2));
	check("  a click: only it (MV_UI_CHANGE 2)", last(f, TABLE, MV_UI_CHANGE, 2) && sel_is(TABLE, "1: 2"), 1);
	f = P.n; mod_click("224", 300, RY(4));
	check("  Ctrl+click: added (MV_UI_CHANGE 4, the cursor on it)", last(f, TABLE, MV_UI_CHANGE, 4) && sel_is(TABLE, "2: 2 4") && cmd(C_GET, TABLE, 0) == 4, 1);
	f = P.n; mod_click("225", 300, RY(7));
	check("  Shift+click: the range from the last Ctrl+click (4..7)", last(f, TABLE, MV_UI_CHANGE, 7) && sel_is(TABLE, "4: 4 5 6 7"), 1);
	f = P.n; mod_click("224", 300, RY(5));
	check("  Ctrl+click on a selected one: out (the cursor on it)", last(f, TABLE, MV_UI_CHANGE, 5) && sel_is(TABLE, "3: 4 6 7") && cmd(C_GET, TABLE, 0) == 5, 1);
	f = P.n; mod_click("224", 300, RY(5)); mod_click("224", 300, RY(5));
	check("  Ctrl+click twice soon: in, out - no double click", P.n == f + 2 && P.log[f].what == MV_UI_CHANGE && P.log[f + 1].what == MV_UI_CHANGE && sel_is(TABLE, "3: 4 6 7"), 1);
	shot("u7");
	f = P.n; keys("224 81 81u 224u");
	check("  Ctrl+Down: the cursor only (MV_UI_CHANGE 6, the set the same)", last(f, TABLE, MV_UI_CHANGE, 6) && sel_is(TABLE, "3: 4 6 7"), 1);
	f = P.n; keys("224 44 44u 224u");
	check("  Ctrl+Space: the cursor's row out", last(f, TABLE, MV_UI_CHANGE, 6) && sel_is(TABLE, "2: 4 7"), 1);
	f = P.n; keys("225 81 81u 225u");
	check("  Shift+Down: the range from it (6..7)", last(f, TABLE, MV_UI_CHANGE, 7) && sel_is(TABLE, "2: 6 7"), 1);
	f = P.n; keys("225 82 82u 82 82u 82 82u 225u");
	check("  Shift+Up x3: the range turned over (4..6)", P.n == f + 3 && sel_is(TABLE, "3: 4 5 6") && cmd(C_GET, TABLE, 0) == 4, 1);
	f = P.n; keys("224 4 4u 224u");
	check("  Ctrl+A: all 30", last(f, TABLE, MV_UI_CHANGE, 4) && cmd(C_MARKED, TABLE, 0) == 30, 1);
	f = P.n; keys("224 4 4u 224u");
	check("  again: nothing new, no action", P.n, f);
	f = P.n; point(P.in.x + 300, P.in.y + RY(3), 2, 0); point(P.in.x + 300, P.in.y + RY(3), 0, 0);
	check("  the right button on a selected row: the set kept (MV_UI_CONTEXT 3)", last(f, TABLE, MV_UI_CONTEXT, 3) && cmd(C_MARKED, TABLE, 0) == 30, 1);
	check("  mv_ui_mark(9, 0): out", cmd((P.cc = 0, C_MARK), TABLE, 9) == 0 && cmd(C_MARKED, TABLE, 0) == 29, 1);
	f = P.n; point(P.in.x + 300, P.in.y + RY(9), 2, 0); point(P.in.x + 300, P.in.y + RY(9), 0, 0);
	check("  on a row not selected: only it", last(f, TABLE, MV_UI_CONTEXT, 9) && sel_is(TABLE, "1: 9"), 1);
	f = P.n; keys("81 81u");
	check("  Down: only the next", last(f, TABLE, MV_UI_CHANGE, 10) && sel_is(TABLE, "1: 10"), 1);
	keys("225 81 81u 81 81u 225u");
	f = P.n; keys("225 67 67u 225u");
	check("  Shift+Down x2 (10..12), Shift+F10: MV_UI_CONTEXT 12, the set kept", last(f, TABLE, MV_UI_CONTEXT, 12) && sel_is(TABLE, "3: 10 11 12"), 1);
	P.rows[2] = -5;
	check("  mv_ui_marked, room for 2 of 3: 3, the first two written, not the third", cmd(C_MARKED, TABLE, 2) == 3 && P.rows[0] == 10 && P.rows[1] == 11 && P.rows[2] == -5, 1);
	check("  mv_ui_mark(-1, 1): all; (-1, 0): none (the cursor kept)", cmd((P.cc = 1, C_MARK), TABLE, -1) == 0 && cmd(C_MARKED, TABLE, 0) == 30 &&
	      cmd((P.cc = 0, C_MARK), TABLE, -1) == 0 && cmd(C_MARKED, TABLE, 0) == 0 && cmd(C_GET, TABLE, 0) == 12, 1);
	check("  mv_ui_mark(30): MV_EINVAL; mv_ui_marked of the side list: MV_EINVAL", cmd((P.cc = 1, C_MARK), TABLE, 30) == MV_EINVAL && cmd(C_MARKED, SIDE, 0) == MV_EINVAL, 1);
	check("  mv_ui_mark on the side list (no MULTI): MV_EINVAL", cmd((P.cc = 1, C_MARK), SIDE, 3), MV_EINVAL);
	cmd(C_SET, TABLE, 0); cmd((P.cc = 0, C_MARK), TABLE, -1);   /* the first rows shown, none selected */
	mod_click("224", 300, RY(2)); mod_click("224", 300, RY(4));
	check("  Ctrl+click from nothing: 2 in, 4 in", sel_is(TABLE, "2: 2 4"), 1);
	cmd(C_SET, GRID, 0);
	f = P.n; click(190 + 44, 276 + 30);
	mod_click("225", 190 + 88 * 0 + 44, 276 + 76 + 30);
	check("the grid: a click on 0 (it already), Shift+click on 3: 0..3 in order", last(f, GRID, MV_UI_CHANGE, 3) && sel_is(GRID, "4: 0 1 2 3"), 1);
	f = P.n; keys("225 79 79u 225u");
	check("  Shift+Right: 0..4", last(f, GRID, MV_UI_CHANGE, 4) && sel_is(GRID, "5: 0 1 2 3 4"), 1);
	f = P.n; keys("224 82 82u 224u");
	check("  Ctrl+Up: the cursor only (4 -> 1)", last(f, GRID, MV_UI_CHANGE, 1) && sel_is(GRID, "5: 0 1 2 3 4"), 1);
	keys("224 44 44u 224u");
	check("  Ctrl+Space: 1 out (the cursor's dots on a cell not selected)", sel_is(GRID, "4: 0 2 3 4"), 1);
	shot("u8");                             /* the table without the focus: its set grey */
	cmd(C_SORTDOWN, 0, 0);
	cmd(C_ROWS0, 0, 0);
	{                                       /* another window takes the focus: the side list's choice grey */
		struct mv_win_new o = { sizeof o, "", 746, 548, 50, 40, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
		mv_win_t *ow = mv_win_open(&o);
		quiet(200);
		point(300, 590, 0, 0);
		shot_here("u5");
		mv_win_close(ow);
		quiet(200);
	}
	check("no rows: value -1", cmd(C_GET, TABLE, 0), -1);
	shot("u3");

	/* OS-API 61, О6.3: MV_UI_NUMBER */
	check("number fields added (an older size too), mv_ui_text refused", cmd(C_NUMBERS, 0, 0), 0);
	quiet(100);
	check("  the value clamped to max at add", cmd(C_GET, 5, 0), 9);
	check("  an older size: min 0 (-5 -> 0)", cmd(C_GET, 6, 0), 0);
	shot("u9");
	f = P.n; click(20 + 50 - 8, 20 + 5);
	check("  ▲ clicked: 8 (MV_UI_CHANGE)", last(f, 1, MV_UI_CHANGE, 8) && cmd(C_GET, 1, 0) == 8, 1);
	f = P.n; click(80 + 50 - 8, 20 + 18);
	check("  ▼ at min: nothing", P.n == f && cmd(C_GET, 2, 0) == 0, 1);
	point(P.in.x + 20 + 50 - 8, P.in.y + 20 + 18, 1, 0); quiet(800); point(P.in.x + 20 + 50 - 8, P.in.y + 20 + 18, 0, 0); settle();
	{ int32_t v = cmd(C_GET, 1, 0); check("  ▼ held: it repeats (8 -> 0 .. 5)", v >= 0 && v <= 5, 1); }
	f = P.n; point(P.in.x + 160, P.in.y + 30, 0, 1); settle();
	check("  the wheel up: 2027", last(f, 3, MV_UI_CHANGE, 2027), 1);
	f = P.n; point(P.in.x + 160, P.in.y + 30, 0, -1); point(P.in.x + 160, P.in.y + 30, 0, -1); settle();
	check("  the wheel down twice: 2025", cmd(C_GET, 3, 0) == 2025 && P.n == f + 2, 1);
	cmd(C_FOCUS, 2, 0);                     /* "00" all selected: a letter refused keeps it, End: no room for a third digit */
	f = P.n; keys("4 4u");
	keys("77 77u 36 36u");
	check("  a letter over the selected: refused, the text kept", P.n == f && cmd(C_GET, 2, 0) == 0, 1);
	f = P.n; check("  mv_ui_set of the same value: no action", cmd(C_SET, 2, 0), 0);
	cmd(C_FOCUS, 4, 0);
	f = P.n; keys("34 34u");                /* "5" over all selected */
	check("  typed 5: 5", last(f, 4, MV_UI_CHANGE, 5), 1);
	f = P.n; keys("82 82u");
	check("  Up: 6", last(f, 4, MV_UI_CHANGE, 6), 1);
	f = P.n; keys("78 78u");
	check("  PgDn: -4", last(f, 4, MV_UI_CHANGE, -4), 1);
	f = P.n; keys("78 78u");
	check("  PgDn: clamped to -12", last(f, 4, MV_UI_CHANGE, -12), 1);
	f = P.n; keys("45 45u");                /* "-" over all selected: typed, no value */
	check("  typed -: MV_UI_EDIT", P.n == f + 1 && edits(f, 4), 1);
	f = P.n; keys("31 31u");
	check("  typed -2: -2", last(f, 4, MV_UI_CHANGE, -2) && cmd(C_GET, 4, 0) == -2, 1);
	f = P.n; keys("39 39u");                /* "-20": out of the range: kept -2 */
	check("  typed -20: MV_UI_EDIT, -2 kept", P.n == f + 1 && edits(f, 4) && cmd(C_GET, 4, 0) == -2, 1);
	keys("39 39u");                         /* a third digit: refused */
	cmd(C_FOCUS, 3, 0);
	f = P.n; keys("42 42u 42u 42 42u 34 34u");   /* BS: all gone, then "5": not in the range */
	check("  the year: typed 5: MV_UI_EDIT only", P.n > f && edits(f, 3) && cmd(C_GET, 3, 0) == 2025, 1);
	keys("42 42u 4 4u");                    /* BS, a (refused) */
	keys("30 30u 38 38u 38 38u 34 34u");    /* 1995 */
	check("  the year typed 1995", cmd(C_GET, 3, 0), 1995);
	keys("74 74u 81 81u");                  /* Home, Down: 1994, its text all selected */
	check("  the year: Down: 1994", cmd(C_GET, 3, 0), 1994);
	keys("77 77u 42 42u");                  /* End, BS: "199" shown, 1994 kept (no 199 in the range) */
	keys("38 38u 38 38u");                  /* 9, 9: "1999", the second refused */
	check("  the year typed 1999 (a fifth digit refused)", cmd(C_GET, 3, 0), 1999);
	shot("u10");

	cmd(C_FREE, 0, 0);
	quiet(300);
	struct mv_mem_info m1 = mem();
	check("the memory back (SRAM; the fonts' cache kept)", m1.sram_free, m0.sram_free);
	check("the video memory back", m1.vram_free, m0.vram_free);
end:
	say("O6UI END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
