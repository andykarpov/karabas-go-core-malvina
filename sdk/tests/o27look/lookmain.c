/* О27 o27look (OS-API 95): the look of the system: look.cfg at the start, the page «Вид» of Settings.mvx (a click - at once
 * everywhere - the file), mv_look_set from a program, the Dock at the bottom, the left, the right, over the windows, beyond the
 * edge; a program that knows of the look (the kit below: every kind of ui's elements; Settings) and one that does not
 * (Paint's stub: light inside, its frame dark). The frames: lookcheck.py against ref/. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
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
uint32_t __mv_wm_look(void);
int __mv_wm_title_rect(const char *t, int32_t r[4]);
static int bad;
static void say(const char *f, ...)
{
	char b[900];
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
static void point(int x, int y, int b)
{
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], b);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
static void click(int x, int y) { point(x, y, 1); point(x, y, 0); quiet(200); }
static void rclick(int x, int y) { point(x, y, 2); point(x, y, 0); quiet(100); }
static int32_t W[4];
static int TB0 = 24;                     /* the title's height now */
static int win(const char *t) { for (int k = 0; k < 400; k++) { if (__mv_wm_title_rect(t, W)) { quiet(100); return 1; } quiet(10); } return 0; }
static void wclick(int x, int y) { click((int)W[0] + 1 + x, (int)W[1] + 1 + TB0 + y); }
static void shot(const char *n)          /* the whole screen, the pointer as it is */
{
	quiet(250);
	say("LOOKSHOT %s\nEMU SHOTS 1 %s\n", n, n);
	quiet(200);
}


#define CFG "/disk/System/Settings/look.cfg"
static void is(const char *what, const char *want)   /* look.cfg after its first line */
{
	static char b[300];
	int32_t fd = mv_open(CFG, MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	b[n > 0 ? n : 0] = 0;
	char *t = strchr(b, '\n');
	int ok = t && b[0] == '#' && !strcmp(t + 1, want);
	check(what, ok, 1);
	if (!ok) say("look.cfg now:\n%s", b);
}
static long now(void)                   /* dark, small, dock, hide as decimal digits */
{
	struct mv_look l = { .size = sizeof l };
	return mv_look(&l) ? -1 : (long)(l.dark * 1000 + l.small * 100 + l.dock * 10 + l.hide);
}
static int set(int dark, int small, int dock, int hide)
{
	struct mv_look l = { sizeof l, (uint32_t)dark, (uint32_t)small, (uint32_t)dock, (uint32_t)hide };
	int r = mv_look_set(&l);
	quiet(300);
	return r;
}

/* ---------------------------------------------------------------- the kit: every kind of element, in this process */
static mv_win_t *kw;
static mv_ui_t *ku;
static int looks, klist;
static int32_t kbt, kdef, kfld;
static int32_t k_add(int kind, int fl, int x, int y, int w, int h, const char *t, int32_t v, int32_t max)
{
	struct mv_ui_item it = { .size = sizeof it, .kind = (uint16_t)kind, .flags = (uint16_t)fl, .x = (int16_t)x, .y = (int16_t)y, .w = (int16_t)w, .h = (int16_t)h, .text = t, .value = v, .max = max };
	return mv_ui_add(ku, &it);
}
static void kit(void)
{
	struct mv_win_new n = { sizeof n, "Набор", 120, 60, 560, 380, MV_WIN_DECOR | MV_WIN_RESIZE, MV_FMT_RGB565, 255, 300, 200 };
	kw = mv_win_open(&n);
	ku = mv_ui_new(kw);
	static const char *const tabs[] = { "Первая", "Вторая" }, *const rows[] = { "Один", "Два", "Три", "Четыре", "Пять", "Шесть", "Семь" };
	static const char *const tr[] = { "Файл\t12 КБ", "Папка\t—", "Ещё файл\t3 КБ" };
	int32_t e = k_add(MV_UI_TABS, MV_UI_WIDE, 10, 8, 540, 0, "", 0, 0);
	mv_ui_items(ku, e, tabs, 2);
	k_add(MV_UI_LABEL, 0, 14, 48, 0, 0, "Надпись", 0, 0);
	k_add(MV_UI_LABEL, MV_UI_OFF, 90, 48, 0, 0, "серая", 0, 0);
	kbt = k_add(MV_UI_BUTTON, 0, 14, 74, 110, 0, "Кнопка", 0, 0);
	kdef = k_add(MV_UI_BUTTON, MV_UI_DEFAULT, 134, 74, 110, 0, "Главная", 0, 0);
	k_add(MV_UI_BUTTON, MV_UI_OFF, 254, 74, 110, 0, "Нельзя", 0, 0);
	kfld = k_add(MV_UI_FIELD, 0, 14, 112, 230, 0, "Текст", 0, 0);
	k_add(MV_UI_FIELD, MV_UI_OFF, 254, 112, 110, 0, "серый", 0, 0);
	k_add(MV_UI_CHECK, 0, 14, 148, 0, 0, "Флажок", 1, 0);
	k_add(MV_UI_CHECK, 0, 114, 148, 0, 0, "Пустой", 0, 0);
	k_add(MV_UI_CHECK, MV_UI_OFF, 214, 148, 0, 0, "Серый", 1, 0);
	k_add(MV_UI_RADIO, 0, 14, 174, 0, 0, "Выбор", 1, 0);
	k_add(MV_UI_RADIO, 0, 114, 174, 0, 0, "Другой", 0, 0);
	k_add(MV_UI_NUMBER, 0, 214, 172, 60, 0, "", 42, 99);
	e = k_add(MV_UI_DROP, 0, 290, 172, 110, 0, "", 1, 0);
	mv_ui_items(ku, e, rows, 7);
	k_add(MV_UI_SLIDER, 0, 14, 208, 180, 0, "", 40, 100);
	k_add(MV_UI_PROGRESS, 0, 214, 210, 186, 0, "", 60, 100);
	klist = (int)k_add(MV_UI_LIST, 0, 14, 240, 180, 110, "", 1, 0);
	mv_ui_items(ku, klist, rows, 7);
	e = k_add(MV_UI_TABLE, 0, 204, 240, 196, 110, "", 0, 0);
	static const struct mv_ui_col col[] = { { "Имя", 0, MV_UI_COL_UP }, { "Размер", 80, MV_UI_COL_RIGHT } };
	mv_ui_columns(ku, e, col, 2);
	mv_ui_items(ku, e, tr, 3);
	e = k_add(MV_UI_SIDE, 0, 412, 48, 138, 180, "", 1, 0);
	static const struct mv_ui_row sr[] = { { "МЕСТА", 0, -1, MV_UI_ROW_HEAD }, { "Диск", "2,7 МБ", -1, 0 }, { "Папка", 0, -1, 0 }, { "Нет", 0, -1, MV_UI_ROW_OFF } };
	mv_ui_rows(ku, e, sr, 4);
	e = k_add(MV_UI_GRID, 0, 412, 240, 138, 110, "", 0, 0);
	static const struct mv_ui_row gr[] = { { "Значок", 0, -1, 0 }, { "Ещё", 0, -1, 0 } };
	mv_ui_rows(ku, e, gr, 2);
	mv_ui_focus(ku, kfld);
	mv_ui_draw(ku);
}
static void pump(int ms)                /* the kit's events */
{
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	uint64_t end = mv_time_us() + (uint64_t)ms * 1000;
	while (mv_time_us() < end) {
		int got = mv_event(&e, 10000) == 1;
		if (got && e.type == MV_EV_LOOK && e.win == kw) { looks++; mv_ui_draw(ku); }
		else mv_ui_event(ku, got ? &e : 0, &a);
	}
}
static void rect_is(const char *what, const char *t, int x, int y, int w, int h)
{
	int32_t r[4] = { 0 };
	int ok = __mv_wm_title_rect(t, r) && r[0] == x && r[1] == y && r[2] == w && r[3] == h;
	check(what, ok, 1);
	if (!ok) say("  %s at %d %d, %d x %d\n", t, (int)r[0], (int)r[1], (int)r[2], (int)r[3]);
}
static struct mv_mem_info mem(void) { struct mv_mem_info m = { .size = sizeof m }; mv_mem_info(&m); return m; }
static int dock_on(void)                /* its own layer is shown (32 rows, or columns at a side) */
{
	for (int k = 0; k < 7; k++) if ((__mv_wm_hw[k].ctrl & 1) && (__mv_wm_hw[k].h == 32 || __mv_wm_hw[k].w == 32)) return 1;
	return 0;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(200);
	check("ui in a program that has not asked of the look: light, the normal font", __mv_wm_look(), 0);
	check("look.cfg of the disk: dark, the rest as before (a word not known, a line not known)", now(), 1000);
	check("  it has asked: dark from here on", __mv_wm_look(), 1);
	check("mv_look_set: the Dock nowhere", set(0, 0, 3, 0), MV_EINVAL);
	check("  a theme not there", set(2, 0, 0, 0), MV_EINVAL);
	check("  nothing changed", now(), 1000);

	/* a program that knows nothing of the look, one that does */
	struct mv_exec p = { sizeof p, "/disk/Programs/Paint.mvx", 0, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	mv_tid_t old = mv_exec(&p);
	check("the old program's window", win("Рисовалка"), 1);
	quiet(300);
	shot("old");                            /* its frame and menus dark, light inside */
	const char *av[] = { "Settings.mvx", "look", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Settings.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	mv_tid_t app = mv_exec(&x);
	check("Settings.mvx look: the page «Вид»", win("Настройки — Вид"), 1);
	point(790, 300, 0);
	shot("dark");
	int32_t s0[4];
	memcpy(s0, W, sizeof s0);

	/* the page: each click at once, and in the file */
	wclick(190 + 220 + 8, 50 + 36 + 8);     /* Мелкий */
	check("«Мелкий»", now(), 1100);
	is("  in look.cfg", "theme = dark\nfont = small\ndock = bottom\nhide = 0\n");
	rect_is("  the window 4 rows lower in height, where it was", "Настройки — Вид", (int)s0[0], (int)s0[1], (int)s0[2], (int)s0[3] - 4);
	TB0 = 20;
	point(790, 300, 0);
	shot("dark_small");
	wclick(190 + 110 + 8, 50 + 8);          /* Светлая */
	check("«Светлая»", now(), 100);
	point(790, 300, 0);
	shot("small");
	wclick(190 + 110 + 8, 50 + 36 + 8);     /* Обычный */
	TB0 = 24;
	check("«Обычный»", now(), 0);
	rect_is("  the window as it was", "Настройки — Вид", (int)s0[0], (int)s0[1], (int)s0[2], (int)s0[3]);
	wclick(190 + 110 + 8, 50 + 127 + 8);    /* Прятать */
	check("«Прятать за край экрана»", now(), 1);
	is("  in look.cfg", "theme = light\nfont = normal\ndock = bottom\nhide = 1\n");
	wclick(190 + 110 + 8, 50 + 127 + 8);
	wclick(190 + 110 + 50, 50 + 88 + 12);   /* the drop: its second row */
	click((int)__mv_wm_hw[0].x + 30, (int)__mv_wm_hw[0].y + 4 + 24 + 12);
	check("Dock: «Слева»", now(), 10);
	point(790, 300, 0);
	shot("left");

	/* the Dock's own menu: by the right button on the trash; a click there, the page shows it */
	rclick(20, 24 + 288 + 4 + 32 + 8);      /* 2 programs + the trash: 8 + 96 + 8 + 8 = 120 high, centred in 24 .. 599 */
	shot("dock_menu");
	click((int)__mv_wm_hw[0].x + 40, (int)__mv_wm_hw[0].y + 4 + 24 * 2 + 12);
	quiet(200);
	check("the Dock's menu: «Справа»", now(), 20);
	point(400, 590, 0);
	shot("right");

	/* the kit: maximised over the field, the Dock over a window */
	kit();
	check("  it asks: it follows the look from here on", now(), 20);
	pump(200);
	int32_t k0[4];
	__mv_wm_title_rect("Набор", k0);
	W[0] = k0[0]; W[1] = k0[1]; W[2] = k0[2]; W[3] = k0[3];
	point((int)W[0] + 1 + 60, (int)W[1] + 25 + 86, 0);      /* the button lit */
	pump(200);
	check("the dark theme", set(1, 0, MV_DOCK_BOTTOM, 0), 0);
	pump(200);
	check("  MV_EV_LOOK to the kit's window: one", looks, 1);
	shot("kit_dark");
	point((int)W[0] + 1 + 190, (int)W[1] + 25 + 86, 1);     /* the default one pressed */
	pump(200);
	shot("kit_press");
	point((int)W[0] + 1 + 190, (int)W[1] + 25 + 86, 0);
	pump(200);
	set(1, 1, MV_DOCK_BOTTOM, 0);
	pump(200);
	point(790, 300, 0);
	pump(200);
	shot("kit_small");
	set(0, 0, MV_DOCK_BOTTOM, 0);
	pump(200);
	check("the Dock in the desktop: no layer of its own", dock_on(), 0);
	mv_win_move(kw, 120, 250);
	pump(200);
	check("a window under the Dock: over it on its layer", dock_on(), 1);
	shot("over");
	mv_win_move(kw, (int)k0[0], (int)k0[1]);
	pump(200);
	check("  away: back in the desktop", dock_on(), 0);
	click((int)W[0] + 200, (int)W[1] + 12);
	pump(50);
	click((int)W[0] + (int)W[2] - 36, (int)W[1] + 12);      /* the button «развернуть» */
	pump(300);
	rect_is("maximised: down to the Dock", "Набор", 0, 24, 800, 536);
	set(0, 0, MV_DOCK_LEFT, 0);
	pump(300);
	rect_is("  the Dock at the left: beside it", "Набор", 40, 24, 760, 576);
	set(0, 1, MV_DOCK_RIGHT, 1);
	pump(300);
	rect_is("  beyond the edge, the small font: all but the bar", "Набор", 0, 20, 800, 580);

	/* beyond the edge: out, back */
	set(0, 0, MV_DOCK_BOTTOM, 1);
	pump(300);
	check("hidden: not there", dock_on(), 0);
	point(400, 599, 0);
	pump(80);
	check("the pointer at its edge, 0.1 s: not yet", dock_on(), 0);
	pump(600);
	check("  held: out", dock_on(), 1);
	shot("out");
	point(400, 575, 0);
	pump(700);
	check("  on it: it stays", dock_on(), 1);
	point(400, 300, 0);
	pump(200);
	check("  the pointer gone, 0.2 s: still there", dock_on(), 1);
	pump(800);
	check("  gone", dock_on(), 0);
	set(0, 0, MV_DOCK_BOTTOM, 0);
	pump(100);
	click(800 - 36, 36);                    /* as it was before */
	pump(300);
	rect_is("not maximised: where it was, the title 24 again", "Набор", (int)k0[0], (int)k0[1], (int)k0[2], (int)k0[3]);

	/* no memory lost */
	set(1, 1, MV_DOCK_LEFT, 1); pump(100); set(0, 0, MV_DOCK_BOTTOM, 0); pump(300);
	struct mv_mem_info m0 = mem();
	for (int k = 0; k < 6; k++) { set(k & 1 ? 0 : 1, k & 1 ? 0 : 1, k % 3, k == 2); pump(60); }
	set(0, 0, MV_DOCK_BOTTOM, 0);
	pump(300);
	struct mv_mem_info m1 = mem();
	check("7 looks: the video memory back", (long)(m0.vram_free - m1.vram_free), 0);
	check("  no memory lost", (long)(m0.sram_free - m1.sram_free) <= 0, 1);

	mv_ui_free(ku);
	mv_win_close(kw);
	mv_task_kill(app);
	mv_task_kill(old);
	quiet(300);
	set(1, 1, MV_DOCK_RIGHT, 0);
	is("the file at the end", "theme = dark\nfont = small\ndock = right\nhide = 0\n");
	say("O27LOOK END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
