/* О4.7 o4ui: the ui library (OS-API 51; sketches o4-toolkit.png B, o4-ui.png): the dialog "Настройки" of the
 * sketch in a program of its own; the elements by the mouse and the keyboard, the actions back, the field's
 * editing with the clipboard, tabs' pages, a drop-down by mv_menu_popup, the edges followed on a resize, an
 * alert; memory given back. Frames: uicheck.py draws the window's content again from the library's state
 * (__mv_ui_dump), look.h and the fonts by the blitter's formulas, pixel by pixel. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"
#include "frame.h"
#include "ui.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern hw_win_t __mv_wm_hw[8];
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
	say("%-64s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
#define emu say
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static struct mv_mem_info mem(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m; }

/* the pointer to (x, y) with the buttons, then a little time for wm */
static void point(int x, int y, int buttons)
{
	emu("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}


/* ---------------------------------------------------------------- the program: the dialog, its actions logged */
enum { C_DUMP = 1, C_FOCUS, C_EDIT, C_ALERT, C_RESIZE, C_TEXT, C_GET, C_SET, C_NEWFREE, C_RECT, C_ENABLE, C_ARECT, C_FREE, C_SETTEXT, C_SHOW, C_SECRET };
#define LOGN 128
struct act { int16_t id; uint8_t what; int32_t value, x, y, size; };
static struct {
	volatile int ready, cmd, n;
	volatile int small;                     /* the actions asked with size 16 (an older program) */
	int32_t ca, cb;
	volatile int32_t res;
	char buf[300];
	mv_win_t *win;
	mv_ui_t *u;
	mv_rect_t in;
	struct act log[LOGN];
	int32_t alert;
	mv_tid_t t;
} P;
enum { TABS = 1, L_NAME, F_NAME, L_FIND, F_FIND, L_TITLE, F_TITLE, L_DIR, F_DIR, CH_SHADOW, CH_SECS, CH_CLICK,
       R_800, R_640, LIST, B_HELP, B_APPLY, B_CANCEL, B_OK, DROP, G_LABEL, G_CHECK, S_H, S_V, S_SHORT };
static const char *tabs4[] = { "Общие", "Экран", "Клавиатура", "Звук" };
static const char *progs[] = { "Диск", "Терминал", "Документы", "Калькулятор", "Рисовалка", "Часы", "Ещё одна", "Настройки" };
static const char *depth[] = { "65 536 цветов", "256 цветов" };
static int add(mv_ui_t *u, uint16_t kind, uint16_t flags, int x, int y, int w, int page, const char *text, int32_t value)
{
	struct mv_ui_item it = { sizeof it, kind, flags, (int16_t)x, (int16_t)y, (int16_t)w, 0, (uint8_t)page, 0, (int16_t)(page ? TABS : 0) };
	it.text = text; it.value = value;
	if (kind == MV_UI_RADIO) it.group = 1;
	if (kind == MV_UI_LIST) it.h = 142;
	return mv_ui_add(u, &it);
}
static int build(mv_ui_t *u)
{
	int bad_ = 0;
	bad_ |= add(u, MV_UI_TABS, MV_UI_WIDE, 13, 11, 532, 0, "", 1) != TABS;
	bad_ |= add(u, MV_UI_LABEL, 0, 13, 61, 0, 2, "Имя машины:", 0) != L_NAME;
	bad_ |= add(u, MV_UI_FIELD, 0, 133, 57, 200, 2, "Malvina", 0) != F_NAME;
	bad_ |= add(u, MV_UI_LABEL, 0, 13, 95, 0, 2, "Поиск:", 0) != L_FIND;
	{
		struct mv_ui_item it = { sizeof it, MV_UI_FIELD, 0, 133, 91, 200, 0, 2, 0, TABS };
		it.text = ""; it.hint = "Введите имя…"; it.max = 40;
		bad_ |= mv_ui_add(u, &it) != F_FIND;
	}
	bad_ |= add(u, MV_UI_LABEL, 0, 13, 129, 0, 2, "Заголовок:", 0) != L_TITLE;
	bad_ |= add(u, MV_UI_FIELD, 0, 133, 125, 200, 2, "Рабочий стол", 0) != F_TITLE;
	bad_ |= add(u, MV_UI_LABEL, 0, 13, 163, 0, 2, "Каталог:", 0) != L_DIR;
	bad_ |= add(u, MV_UI_FIELD, MV_UI_OFF, 133, 159, 200, 2, "/disk/System", 0) != F_DIR;
	bad_ |= add(u, MV_UI_CHECK, 0, 13, 203, 0, 2, "Тени окон", 1) != CH_SHADOW;
	bad_ |= add(u, MV_UI_CHECK, 0, 13, 229, 0, 2, "Часы с секундами", 0) != CH_SECS;
	bad_ |= add(u, MV_UI_CHECK, MV_UI_OFF, 13, 255, 0, 2, "Звук щелчка (нет устройства)", 0) != CH_CLICK;
	bad_ |= add(u, MV_UI_RADIO, 0, 273, 203, 0, 2, "800 × 600", 1) != R_800;
	bad_ |= add(u, MV_UI_RADIO, 0, 273, 229, 0, 2, "640 × 480", 0) != R_640;
	bad_ |= add(u, MV_UI_LIST, 0, 363, 57, 182, 2, "", 1) != LIST;
	bad_ |= add(u, MV_UI_BUTTON, MV_UI_OFF | MV_UI_BOTTOM, 13, 383, 110, 0, "Справка", 0) != B_HELP;
	bad_ |= add(u, MV_UI_BUTTON, MV_UI_RIGHT | MV_UI_BOTTOM, 195, 383, 110, 0, "Применить", 0) != B_APPLY;
	bad_ |= add(u, MV_UI_BUTTON, MV_UI_RIGHT | MV_UI_BOTTOM | MV_UI_CANCEL, 315, 383, 110, 0, "Отмена", 0) != B_CANCEL;
	bad_ |= add(u, MV_UI_BUTTON, MV_UI_RIGHT | MV_UI_BOTTOM | MV_UI_DEFAULT, 435, 383, 110, 0, "OK", 0) != B_OK;
	bad_ |= add(u, MV_UI_DROP, 0, 273, 293, 170, 2, "", 0) != DROP;
	bad_ |= add(u, MV_UI_LABEL, 0, 13, 61, 0, 1, "Здесь — общие настройки", 0) != G_LABEL;
	bad_ |= add(u, MV_UI_CHECK, 0, 13, 91, 0, 1, "Запускать при старте", 0) != G_CHECK;
	{
		struct mv_ui_item it = { sizeof it, MV_UI_SCROLL, 0, 363, 210, 182, 16, 2, 0, TABS };
		it.max = 100; it.page_size = 20; it.value = 30;
		bad_ |= mv_ui_add(u, &it) != S_H;
		struct mv_ui_item v = { sizeof v, MV_UI_SCROLL, MV_UI_TALL, 530, 230, 0, 120, 2, 0, TABS };
		v.max = 50; v.page_size = 10;
		bad_ |= mv_ui_add(u, &v) != S_V;
		struct mv_ui_item sh = { sizeof sh, MV_UI_SCROLL, MV_UI_HIDDEN, 363, 240, 40, 16, 2, 0, TABS };   /* too short for a thumb */
		sh.max = 10; sh.page_size = 5;
		bad_ |= mv_ui_add(u, &sh) != S_SHORT;
	}
	bad_ |= mv_ui_items(u, TABS, tabs4, 4) != 0;
	bad_ |= mv_ui_items(u, LIST, progs, 8) != 0;
	bad_ |= mv_ui_items(u, DROP, depth, 2) != 0;
	return bad_;
}
static volatile int32_t drop_now = -9, list_top = -9;
static void out_line(const char *l) { __mv_kdebug(l); }
static void out_set(const char *l)        /* "UISET focus active drop ...": the drop-down open, -1 none */
{
	if (!strncmp(l, "UIEL 14 ", 8)) {         /* the list: its first row shown (the 12th number) */
		const char *p = l;
		for (int k = 0; k < 12 && p; k++) { p = strchr(p, ' '); if (p) p++; }
		if (p) list_top = atol(p);
		return;
	}
	if (strncmp(l, "UISET ", 6)) return;
	int32_t f, a, d;
	if (sscanf(l + 6, "%ld %ld %ld", (long *)&f, (long *)&a, (long *)&d) == 3) drop_now = d;
}
static int32_t prog(void *arg)
{
	(void)arg;
	struct mv_win_new n = { sizeof n, "Настройки", 40, 56, 558, 426, MV_WIN_DECOR | MV_WIN_RESIZE, MV_FMT_RGB565, 255, 300, 200 };
	P.win = mv_win_open(&n);
	if (!P.win || !(P.u = mv_ui_new(P.win))) { P.ready = -1; return 1; }
	P.ready = build(P.u) ? -2 : 1;
	mv_ui_draw(P.u);
	struct mv_event e = { sizeof e };
	for (;;) {
		struct mv_ui_act a;
		uint32_t to = P.u ? mv_ui_timeout(P.u) : MV_FOREVER;   /* an arrow held: ui's ticks */
		int got = mv_event(&e, to < 5000 ? to : 5000) == 1;
		a.size = P.small ? 16 : sizeof a; a.x = a.y = -7;
		if (P.u && got && mv_ui_event(P.u, &e, &a) == 1 && P.n < LOGN) P.log[P.n++] = (struct act){ (int16_t)a.id, (uint8_t)a.what, a.value, a.x, a.y, (int32_t)a.size };
		a.size = P.small ? 16 : sizeof a;
		if (P.u && !mv_ui_timeout(P.u) && mv_ui_event(P.u, 0, &a) == 1 && P.n < LOGN) P.log[P.n++] = (struct act){ (int16_t)a.id, (uint8_t)a.what, a.value, a.x, a.y, (int32_t)a.size };
		if (!P.cmd) continue;
		switch (P.cmd) {
		case C_DUMP: __mv_ui_dump(P.u, P.ca ? out_set : out_line); P.res = 0; break;   /* ca: parsed, not printed */
		case C_FOCUS: P.res = mv_ui_focus(P.u, P.ca); break;
		case C_EDIT: P.res = mv_ui_edit(P.u, (uint32_t)P.ca); break;
		case C_ALERT: {
			static const char *b2[] = { "Да", "Нет" };
			P.res = P.alert = P.cb ? mv_ui_alert_check(P.u, "Вопрос", "Сохранить изменения перед выходом?", P.cb == 1 ? "Не спрашивать снова" : 0, b2, (uint32_t)P.ca)   /* OS-API 61 н */
			                       : mv_ui_alert(P.u, "Вопрос", "Сохранить изменения перед выходом?", b2, (uint32_t)P.ca);
			break;
		}
		case C_RESIZE: P.res = mv_win_resize(P.win, P.ca, P.cb); break;
		case C_TEXT: P.res = mv_ui_text_get(P.u, P.ca, P.buf, sizeof P.buf); break;
		case C_GET: P.res = mv_ui_get(P.u, P.ca); break;
		case C_SET: P.res = mv_ui_set(P.u, P.ca, P.cb); break;
		case C_ENABLE: P.res = mv_ui_enable(P.u, P.ca, P.cb); break;
		case C_SETTEXT: P.res = mv_ui_text(P.u, P.ca, P.buf); break;
		case C_SHOW: P.res = mv_ui_show(P.u, P.ca, P.cb); break;
		case C_SECRET: P.res = mv_ui_secret(P.u, P.ca, P.cb); break;   /* OS-API 78 */
		case C_RECT: P.res = mv_win_rect(P.win, &P.in, 0); break;
		case C_NEWFREE: {                   /* a set made and freed again: no memory kept */
			mv_ui_t *v = mv_ui_new(P.win);
			P.res = v ? build(v) : -1;
			mv_ui_free(v);
			break;
		}
		case C_FREE: mv_ui_free(P.u); P.u = 0; P.res = 0; break;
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
static void keys(const char *s) { emu("EMU KEYS %s\n", s); quiet(60); }
static void click(int x, int y) { point(x, y, 1); point(x, y, 0); quiet(30); }
static mv_rect_t in_;
static mv_font_t *r13_;
static void cl(int x, int y) { click(in_.x + x, in_.y + y); }   /* in the content */
static int last(int from, int id, int what, int32_t *value)
{
	for (int t = 0; t < 300; t++) {
		for (int i = from; i < P.n; i++)
			if (P.log[i].id == id && P.log[i].what == what) { if (value) *value = P.log[i].value; return 1; }
		mv_sleep_us(1000);
	}
	return 0;
}
static int acts(int from) { quiet(30); return P.n - from; }
static void typestr(const char *s)        /* ASCII letters, digits, space as HID keys (the EN keymap) */
{
	char b[40];
	for (; *s; s++) {                       /* one at a time: the emulator's key FIFO is short */
		int c = *s, up = c >= 'A' && c <= 'Z', h = c == ' ' ? 44 : c == '0' ? 39 : c >= '1' && c <= '9' ? 30 + c - '1' : 4 + ((c | 32) - 'a');
		snprintf(b, sizeof b, up ? "225 %d %du 225u" : "%d %du", h, h);
		keys(b);
	}
}
static void shot(const char *name)
{
	cmd(C_RECT, 0, 0);
	say("UISHOT %s %d %d %d %d\n", name, P.in.x, P.in.y, P.in.w, P.in.h);
	if ((__mv_wm_hw[0].ctrl & 1) && (__mv_wm_hw[0].ctrl & WIN_SHADOW))   /* a menu over it: not compared there */
		say("UIMASK %d %d %d %d\n", __mv_wm_hw[0].x - P.in.x - 1, __mv_wm_hw[0].y - P.in.y - 1, __mv_wm_hw[0].w + 10, __mv_wm_hw[0].h + 12);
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
	quiet(40);
	mv_font_open(0, 13, MV_FONT_BOLD);
	r13_ = mv_font_open(0, 13, 0);
	struct mv_spawn sp = { sizeof sp, prog, 0, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "Настройки" };
	P.t = mv_task_spawn(&sp);
	while (!P.ready) mv_sleep_us(1000);
	check("the program: its window, mv_ui_new, 24 elements by mv_ui_add (ids 1..22), rows by mv_ui_items", P.ready, 1);
	quiet(60);
	cmd(C_RECT, 0, 0);
	in_ = P.in;
	int f;

	/* the mouse */
	f = P.n; cl(13 + 8, 229 + 8);
	int32_t v = -9;
	check("a click on a check box: MV_UI_CHANGE 1", last(f, CH_SECS, MV_UI_CHANGE, &v) && v == 1, 1);
	f = P.n; cl(13 + 40, 229 + 8);
	check("  on its text: MV_UI_CHANGE 0", last(f, CH_SECS, MV_UI_CHANGE, &v) && v == 0, 1);
	f = P.n; cl(13 + 30, 255 + 8);
	check("  a disabled one: nothing", acts(f), 0);
	f = P.n; cl(273 + 8, 229 + 8);
	check("a radio button: MV_UI_CHANGE; the other of its group off", last(f, R_640, MV_UI_CHANGE, 0) && cmd(C_GET, R_800, 0) == 0 && cmd(C_GET, R_640, 0) == 1, 1);
	f = P.n; cl(273 + 8, 203 + 8);
	check("  back: 800 on, 640 off", cmd(C_GET, R_800, 0) == 1 && cmd(C_GET, R_640, 0) == 0, 1);
	f = P.n; cl(250, 383 + 13);
	check("a button: MV_UI_PRESS on the release inside", last(f, B_APPLY, MV_UI_PRESS, 0), 1);
	f = P.n;
	point(in_.x + 250, in_.y + 396, 1); point(in_.x + 250, in_.y + 330, 1); point(in_.x + 250, in_.y + 330, 0);
	check("  released outside: nothing", acts(f), 0);
	f = P.n; cl(60, 396);
	check("  a disabled one: nothing", acts(f), 0);
	f = P.n; cl(363 + 40, 57 + 1 + 20 * 3 + 10);
	check("a list row: MV_UI_CHANGE 3", last(f, LIST, MV_UI_CHANGE, &v) && v == 3, 1);
	f = P.n; cl(363 + 40, 57 + 1 + 20 * 3 + 10);
	check("  the same row again soon: MV_UI_ENTER 3 (a double click)", last(f, LIST, MV_UI_ENTER, &v) && v == 3, 1);
	quiet(500);                             /* OS-API 61 п: the right button on a row */
	f = P.n; point(in_.x + 363 + 40, in_.y + 57 + 1 + 20 * 5 + 10, 2); point(in_.x + 363 + 40, in_.y + 57 + 1 + 20 * 5 + 10, 0);
	check("the right button on a list row: MV_UI_CONTEXT 5", last(f, LIST, MV_UI_CONTEXT, &v) && v == 5, 1);
	check("  the row selected, at the pointer", cmd(C_GET, LIST, 0) == 5 && P.log[P.n - 1].x == 363 + 40 && P.log[P.n - 1].y == 57 + 1 + 20 * 5 + 10, 1);
	f = P.n; point(in_.x + 363 + 40, in_.y + 57 + 1 + 20 * 5 + 10, 2); point(in_.x + 363 + 40, in_.y + 57 + 1 + 20 * 5 + 10, 0);
	check("  again on it: MV_UI_CONTEXT, not a double click", last(f, LIST, MV_UI_CONTEXT, &v) && v == 5 && acts(f) == 1, 1);
	P.small = 1;
	f = P.n; point(in_.x + 363 + 40, in_.y + 57 + 1 + 20 * 2 + 10, 2); point(in_.x + 363 + 40, in_.y + 57 + 1 + 20 * 2 + 10, 0);
	check("  an older program's act (size 16): no x, y written", last(f, LIST, MV_UI_CONTEXT, &v) && v == 2 && P.log[P.n - 1].size == 16 && P.log[P.n - 1].x == -7, 1);
	P.small = 0;
	f = P.n; point(in_.x + 250, in_.y + 396, 2); point(in_.x + 250, in_.y + 396, 0);
	check("  the right button on a button: nothing", acts(f), 0);
	keys("225 67 67u 225u");                /* Shift+F10: the list has the focus */
	check("  Shift+F10: MV_UI_CONTEXT 2 under its row", last(f, LIST, MV_UI_CONTEXT, &v) && v == 2 && P.log[P.n - 1].y == 57 + 1 + 20 * 3, 1);
	f = P.n; keys("101 101u");              /* Menu */
	check("  Menu: the same", last(f, LIST, MV_UI_CONTEXT, &v) && v == 2, 1);
	f = P.n; keys("67 67u");
	check("  F10 alone: nothing", acts(f), 0);
	cmd(C_SET, LIST, 3);                   /* as the click before left it */

	/* the keyboard: the focus by Tab, keys to the focused one */
	cmd(C_FOCUS, F_NAME, 0);
	f = P.n;
	keys("43 43u");
	check("Tab: from a field to the next one (an empty field)", acts(f) == 0 && cmd(C_TEXT, F_FIND, 0) == 0, 1);
	typestr("Malvina 2");
	check("  typed into it (MV_EV_CHAR): its text", cmd(C_TEXT, F_FIND, 0) == 9 && !strcmp(P.buf, "Malvina 2"), 1);
	check("  MV_UI_EDIT for each character", last(f, F_FIND, MV_UI_EDIT, 0), 1);
	keys("42 42u 42 42u");
	check("  Backspace twice", cmd(C_TEXT, F_FIND, 0) == 7 && !strcmp(P.buf, "Malvina"), 1);
	keys("74 74u 79 79u 225 79 79u 79 79u 79 79u 225u");
	check("  Home, Right, Shift+Right x3: \"alv\" selected; copy: the clipboard has it", cmd(C_EDIT, MV_UI_COPY, 0) == 0 && mv_clip_get("text/plain;charset=utf-8", P.buf, sizeof P.buf) == 3 && !memcmp(P.buf, "alv", 3), 1);
	typestr("X");
	check("  a character over the selection: \"MXina\"", cmd(C_TEXT, F_FIND, 0) == 5 && !strcmp(P.buf, "MXina"), 1);
	cmd(C_EDIT, MV_UI_UNDO, 0);
	check("  undo: \"Malvina\" again", cmd(C_TEXT, F_FIND, 0) == 7 && !strcmp(P.buf, "Malvina"), 1);
	cmd(C_EDIT, MV_UI_ALL, 0);
	cmd(C_EDIT, MV_UI_CUT, 0);
	check("  select all, cut: empty, the clipboard \"Malvina\"", cmd(C_TEXT, F_FIND, 0) == 0 && mv_clip_get("text/plain;charset=utf-8", P.buf, sizeof P.buf) == 7, 1);
	cmd(C_EDIT, MV_UI_PASTE, 0);
	cmd(C_EDIT, MV_UI_PASTE, 0);
	check("  paste twice: \"MalvinaMalvina\"", cmd(C_TEXT, F_FIND, 0) == 14 && !strcmp(P.buf, "MalvinaMalvina"), 1);
	/* OS-API 78: a password field (MV_UI_SECRET): its text not copied nor cut; paste as before */
	check("mv_ui_secret on: a field", cmd(C_SECRET, F_FIND, 1), 0);
	check("  on a list: MV_EINVAL", cmd(C_SECRET, LIST, 1), MV_EINVAL);
	mv_clip_put("text/plain;charset=utf-8", "zz", 2);
	cmd(C_EDIT, MV_UI_ALL, 0);
	check("  all selected, copy: 0, the clipboard as it was", cmd(C_EDIT, MV_UI_COPY, 0) == 0 && mv_clip_get("text/plain;charset=utf-8", P.buf, sizeof P.buf) == 2, 1);
	cmd(C_EDIT, MV_UI_CUT, 0);
	check("  cut: the text stays, the clipboard as it was", cmd(C_TEXT, F_FIND, 0) == 14 && mv_clip_get("text/plain;charset=utf-8", P.buf, sizeof P.buf) == 2, 1);
	check("mv_ui_secret off", cmd(C_SECRET, F_FIND, 0), 0);
	cmd(C_EDIT, MV_UI_COPY, 0);
	check("  copy again: the clipboard has it", mv_clip_get("text/plain;charset=utf-8", P.buf, sizeof P.buf), 14);
	cmd(C_EDIT, MV_UI_ALL, 0);              /* as before: "MalvinaMalvina", the clipboard "Malvina" */
	cmd(C_EDIT, MV_UI_CUT, 0);
	mv_clip_put("text/plain;charset=utf-8", "Malvina", 7);
	cmd(C_EDIT, MV_UI_PASTE, 0);
	cmd(C_EDIT, MV_UI_PASTE, 0);
	for (int k = 0; k < 4; k++) cmd(C_EDIT, MV_UI_PASTE, 0);
	check("  4 more: cut at its 40 bytes", cmd(C_TEXT, F_FIND, 0), 40);
	keys("77 77u 225 80 80u 80 80u 80 80u 80 80u 225u 76 76u");
	check("  End, Shift+Left x4, Del: 36 bytes", cmd(C_TEXT, F_FIND, 0), 36);
	f = P.n;
	keys("43 43u 44 44u");
	check("Tab to the next, a field (all selected by Tab): Space types over it", cmd(C_TEXT, F_TITLE, 0) == 1 && !strcmp(P.buf, " "), 1);
	cmd(C_EDIT, MV_UI_UNDO, 0);
	f = P.n;
	keys("225 43 43u 225u 225 43 43u 225u");
	check("Shift+Tab x2: back over the field to the empty-hint one (focus on F_FIND)", cmd(C_EDIT, MV_UI_ALL, 0) == 0 && cmd(C_TEXT, F_FIND, 0) == 36, 1);
	cmd(C_FOCUS, CH_SECS, 0);
	f = P.n;
	keys("44 44u");
	check("a check box: Space toggles it", last(f, CH_SECS, MV_UI_CHANGE, &v) && v == 1, 1);
	keys("43 43u");
	f = P.n;
	keys("81 81u");
	check("Tab over the disabled one to the radio group; Down: 640", last(f, R_640, MV_UI_CHANGE, 0) && cmd(C_GET, R_640, 0) == 1, 1);
	keys("82 82u");
	cmd(C_FOCUS, LIST, 0);
	f = P.n;
	keys("81 81u 81 81u 81 81u");
	check("a list: Down x3 from 3: 6", last(f, LIST, MV_UI_CHANGE, &v) && cmd(C_GET, LIST, 0) == 6, 1);
	keys("77 77u");
	check("  End: 7 (the last; it scrolls)", cmd(C_GET, LIST, 0), 7);
	keys("74 74u");
	check("  Home: 0", cmd(C_GET, LIST, 0), 0);
	f = P.n;
	keys("40 40u");
	check("  Enter: MV_UI_ENTER 0", last(f, LIST, MV_UI_ENTER, &v) && v == 0, 1);
	cmd(C_FOCUS, CH_SHADOW, 0);
	f = P.n;
	keys("40 40u");
	check("Enter elsewhere: the default button (OK) pressed", last(f, B_OK, MV_UI_PRESS, 0), 1);
	f = P.n;
	keys("41 41u");
	check("Esc: the cancel button (Отмена)", last(f, B_CANCEL, MV_UI_PRESS, 0), 1);
	f = P.n;
	keys("224 6 6u 224u");
	check("Ctrl+C: not the ui's (the program's menu)", acts(f), 0);

	/* the drop-down: mv_menu_popup, the chosen row back */
	f = P.n;
	cl(273 + 60, 293 + 13);
	for (int t = 0; t < 300 && !(__mv_wm_hw[0].ctrl & WIN_SHADOW); t++) quiet(1);   /* the program opens it on the press */
	quiet(30);
	check("a drop-down: its rows as a context menu (layer 0)", (__mv_wm_hw[0].ctrl & 1) && __mv_wm_hw[0].x == in_.x + 273 && __mv_wm_hw[0].y == in_.y + 293 + 26, 1);
	click(__mv_wm_hw[0].x + 40, __mv_wm_hw[0].y + 4 + 24 + 12);
	check("  the second row: MV_UI_CHANGE 1", last(f, DROP, MV_UI_CHANGE, &v) && v == 1, 1);
	f = P.n;
	cl(273 + 60, 293 + 13);
	for (int t = 0; t < 300 && !(__mv_wm_hw[0].ctrl & WIN_SHADOW); t++) quiet(1);
	quiet(30);
	keys("41 41u");
	check("  open, Esc: nothing chosen, no Отмена either", acts(f) == 0 && cmd(C_GET, DROP, 0) == 1, 1);

	/* tabs: pages */
	f = P.n;
	cl(13 + 20, 11 + 14);
	check("tab \"Общие\": MV_UI_CHANGE 0", last(f, TABS, MV_UI_CHANGE, &v) && v == 0, 1);
	f = P.n;
	cl(13 + 8, 229 + 8);
	cl(13 + 8, 91 + 8);
	check("  another page: \"Часы с секундами\" not there, \"Запускать при старте\" is", acts(f) == 1 && last(f, G_CHECK, MV_UI_CHANGE, 0), 1);
	cmd(C_SET, G_CHECK, 0);
	cl(13 + 110, 11 + 14);
	check("  back on \"Экран\"", cmd(C_GET, TABS, 0), 1);

	/* scroll bars: a page by the track, the thumb dragged, the wheel */
	f = P.n;
	cl(363 + 140, 210 + 8);
	check("a horizontal scroll bar: the track right of the thumb: a page (30 + 20)", last(f, S_H, MV_UI_CHANGE, &v) && v == 50, 1);
	{
		int32_t room = 182 - 2 * 16 - 4, sz = room * 20 / 120; if (sz < 16) sz = 16;   /* between the arrows, as bar_thumb */
		int32_t pos = 16 + 2 + (room - sz) * 50 / 100;
		f = P.n;
		point(in_.x + 363 + pos + 5, in_.y + 218, 0);
		point(in_.x + 363 + pos + 5, in_.y + 218, 1);
		point(in_.x + 363 + pos + 5 + (room - sz) / 4, in_.y + 230, 1);
		point(in_.x + 363 + pos + 5 + (room - sz) / 4, in_.y + 230, 0);
		v = cmd(C_GET, S_H, 0);
		check("  its thumb dragged a quarter of the way: 75 (+-1: the pixel's rounding)", v >= 74 && v <= 76, 1);
	}
	f = P.n;
	emu("EMU MOUSE %d %d 0 0\n", in_.x + 537 - (int)__mv_wm_pointer[0], in_.y + 300 - (int)__mv_wm_pointer[1]);
	quiet(60);
	emu("EMU MOUSE 0 0 0 -2\n");
	quiet(80);
	check("a vertical one: the wheel toward the user, 2 steps of page / 4 (2): 4", cmd(C_GET, S_V, 0), 4);
	cmd(C_SET, S_H, 30);
	cmd(C_SET, S_V, 0);
	/* the arrows (o4-scroll.png B): a step; held: repeated */
	f = P.n;
	cl(530 + 8, 230 + 120 - 8);
	check("a vertical bar's down arrow: a step (page 10: 1)", last(f, S_V, MV_UI_CHANGE, &v) && v == 1, 1);
	f = P.n;
	point(in_.x + 538, in_.y + 342, 1);
	quiet(1000);
	point(in_.x + 538, in_.y + 342, 0);
	v = cmd(C_GET, S_V, 0);
	check("  held a second: repeated (400 ms, then each 60 ms: ~10 more)", v >= 8 && v <= 16, 1);
	{
		int32_t v2 = v;
		point(in_.x + 538, in_.y + 342, 1);
		point(in_.x + 538, in_.y + 300, 1);
		quiet(600);
		point(in_.x + 538, in_.y + 300, 0);
		check("  held, the pointer moved off it: one step only", cmd(C_GET, S_V, 0), v2 + 1);
		v2 = cmd(C_GET, S_V, 0);
		point(in_.x + 538, in_.y + 342, 1);
		cmd(C_SHOW, S_V, 0);
		quiet(700);
		point(in_.x + 538, in_.y + 342, 0);
		cmd(C_SHOW, S_V, 1);
		check("  held, then the bar hidden: no more steps", cmd(C_GET, S_V, 0), v2 + 1);
	}
	cmd(C_SET, S_V, 0);
	/* the list's own: its down arrow a row; its thumb */
	cl(363 + 182 - 9, 57 + 142 - 9);
	cmd(C_DUMP, 2, 0);
	check("the list's down arrow: its rows one down (top 1)", list_top, 1);
	cl(363 + 182 - 9, 57 + 1 + 8);
	{
		int32_t room = 140 - 2 * 16 - 4, sz = room * 7 / 8;
		f = P.n;
		point(in_.x + 363 + 182 - 8, in_.y + 57 + 1 + 16 + 2 + 3, 1);
		point(in_.x + 363 + 182 - 8, in_.y + 57 + 1 + 16 + 2 + 3 + (room - sz), 1);
		point(in_.x + 363 + 182 - 8, in_.y + 57 + 1 + 16 + 2 + 3 + (room - sz), 0);
		cmd(C_DUMP, 2, 0);
		check("  its thumb dragged to the end: top 1 (the last), no action", list_top == 1 && acts(f) == 0, 1);
		check("the list's thumb dragged down: no action (the rows only scroll)", acts(f), 0);
	}
	/* a field by the mouse: the place clicked, a drag selects */
	cmd(C_FOCUS, CH_SHADOW, 0);
	cl(133 + 6 + mv_text_width(r13_, "Malv", -1), 57 + 12);   /* just right of "v": before the middle of "i" */
	keys("42 42u");
	check("a click in a field (not focused): the cursor there; Backspace: \"Malina\"", cmd(C_TEXT, F_NAME, 0) == 6 && !strcmp(P.buf, "Malina"), 1);
	point(in_.x + 133 + 7, in_.y + 69, 1);
	point(in_.x + 133 + 6 + mv_text_width(r13_, "Mal", -1), in_.y + 69, 1);   /* "Malina": the narrow "i" next */
	point(in_.x + 133 + 6 + mv_text_width(r13_, "Mal", -1), in_.y + 69, 0);
	typestr("Z");
	check("  dragged over \"Mal\", a character: \"Zina\"", cmd(C_TEXT, F_NAME, 0) == 4 && !strcmp(P.buf, "Zina"), 1);
	strcpy(P.buf, "Malvina");
	cmd(C_SETTEXT, F_NAME, 0);
	check("  mv_ui_text: \"Malvina\" again", cmd(C_TEXT, F_NAME, 0), 7);
	strcpy(P.buf, "Часы");
	cmd(C_SETTEXT, CH_SECS, 0);
	check("mv_ui_text on a check box's text", cmd(C_TEXT, CH_SECS, 0) == 8 && !strcmp(P.buf, "Часы"), 1);
	strcpy(P.buf, "Часы с секундами");
	cmd(C_SETTEXT, CH_SECS, 0);
	cmd(C_SHOW, CH_SECS, 0);
	f = P.n;
	cl(13 + 8, 229 + 8);
	check("mv_ui_show 0: a click on its place: nothing", acts(f), 0);
	cmd(C_SHOW, CH_SECS, 1);
	cl(13 + 8, 229 + 8);
	check("  shown again: it is there", last(f, CH_SECS, MV_UI_CHANGE, 0), 1);
	cmd(C_SET, CH_SECS, 0);

	/* a real program through ui's slot table (library 8) */
	{
		struct mv_exec x = { sizeof x, "uiprog", 0, 0, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
		mv_tid_t p = mv_exec(&x);
		int32_t code = -1;
		check("uiprog (MVX2, mv_exec): ui through slot table 8, ends with code 0", (mv_proc_wait(p, &code, 5000000) == p) ? code : -100 + p, 0);
	}

	/* the frame u1: as the sketch - the title field focused, "стол" selected, Применить under the pointer */
	cmd(C_SET, LIST, 0);                   /* scrolled back to the top */
	cmd(C_SET, LIST, 1);
	cmd(C_SET, CH_SECS, 0);
	cmd(C_SET, R_800, 1);
	cmd(C_SET, DROP, 0);
	cmd(C_FOCUS, F_TITLE, 0);
	keys("77 77u 225 80 80u 80 80u 80 80u 80 80u 225u");
	strcpy(P.buf, "Каталоги и файлы:");     /* a label longer, then shorter: the old tail cleared (the frame) */
	cmd(C_SETTEXT, L_DIR, 0);
	strcpy(P.buf, "Каталог:");
	cmd(C_SETTEXT, L_DIR, 0);
	check("mv_ui_text: the same text again: 0", cmd(C_SETTEXT, L_DIR, 0), 0);
	point(in_.x + 250, in_.y + 396, 0);
	shot("u1");

	/* the focus on each kind (o4-ui.png): frames u4..u8; the drop-down open: u9 (its menu masked) */
	point(in_.x + 200, in_.y + 420, 0);
	cmd(C_FOCUS, CH_SHADOW, 0); shot("u4");
	cmd(C_FOCUS, R_800, 0); shot("u5");
	cmd(C_FOCUS, TABS, 0); shot("u6");
	cmd(C_FOCUS, LIST, 0); shot("u7");
	cmd(C_FOCUS, DROP, 0); shot("u8");
	keys("44 44u");
	for (int t = 0; t < 300 && !(__mv_wm_hw[0].ctrl & WIN_SHADOW); t++) quiet(1);
	quiet(40);
	shot("u9");
	keys("41 41u");
	quiet(40);
	/* Alt+Tab while the drop-down is open: the menu shut, no row taken */
	keys("44 44u");
	for (int t = 0; t < 300 && !(__mv_wm_hw[0].ctrl & WIN_SHADOW); t++) quiet(1);
	quiet(40);
	f = P.n;
	keys("226 43 43u 41 41u 226u");
	quiet(60);
	cmd(C_DUMP, 1, 0);
	check("the drop-down open, Alt+Tab, Esc: the menu shut, ui's drop-down closed (MV_EV_MENU 0)", drop_now == -1 && !(__mv_wm_hw[0].ctrl & WIN_SHADOW) && cmd(C_GET, DROP, 0) == 0, 1);

	/* an arrow under the pointer (u10), one held (u11) */
	cmd(C_FOCUS, F_TITLE, 0);
	point(in_.x + 363 + 182 - 8, in_.y + 218, 0);
	shot("u10");
	point(in_.x + 363 + 182 - 9, in_.y + 57 + 1 + 8, 1);
	shot("u11");
	point(in_.x + 363 + 182 - 9, in_.y + 57 + 1 + 8, 0);
	point(in_.x + 200, in_.y + 420, 0);

	/* a resize: the right / bottom buttons follow */
	check("a resize to 640 x 470", cmd(C_RESIZE, 640, 470), 0);
	quiet(100);
	cmd(C_RECT, 0, 0);
	in_ = P.in;
	f = P.n;
	cl(435 + 82 + 50, 383 + 44 + 13);
	check("  OK at its new place (+82, +44): pressed", last(f, B_OK, MV_UI_PRESS, 0), 1);
	f = P.n;
	cl(13 + 50, 383 + 44 + 13);
	check("  Справка (bottom only, disabled) moved down: still nothing", acts(f), 0);
	cmd(C_ENABLE, B_HELP, 1);
	f = P.n;
	cl(13 + 50, 383 + 44 + 13);
	check("  enabled: pressed", last(f, B_HELP, MV_UI_PRESS, 0), 1);
	/* a bar too short for a thumb (u2): the arrows only; its track a page, its arrows a step */
	cmd(C_SHOW, S_SHORT, 1);
	f = P.n;
	cl(363 + 20, 240 + 8);
	check("a bar too short for a thumb: its track a page (5)", cmd(C_GET, S_SHORT, 0), 5);
	cl(363 + 40 - 8, 240 + 8);
	check("  its right arrow a step (6)", cmd(C_GET, S_SHORT, 0), 6);
	point(in_.x + 200, in_.y + 470, 0);
	shot("u2");

	/* an alert: its own window; Enter: the first button, Esc / close: the last */
	int32_t id = cmd(C_ALERT, 2, 0);
	check("an alert: its id", id > 0, 1);
	quiet(60);
	shot("u3");
	f = P.n;
	keys("40 40u");
	check("  Enter: MV_UI_ANSWER 0 (Да)", last(f, id, MV_UI_ANSWER, &v) && v == 0, 1);
	id = cmd(C_ALERT, 2, 0);
	quiet(60);
	f = P.n;
	keys("41 41u");
	check("  another, Esc: MV_UI_ANSWER 1 (Нет), the dialog's Отмена not pressed", last(f, id, MV_UI_ANSWER, &v) && v == 1 && !last(f, B_CANCEL, MV_UI_PRESS, 0), 1);
	/* OS-API 61 н: a check box under the text */
	check("mv_ui_alert_check without its text: MV_EINVAL", cmd(C_ALERT, 2, 2), MV_EINVAL);
	id = cmd(C_ALERT, 2, 1);
	quiet(60);
	f = P.n;
	keys("43 43u");                         /* Tab: the check box */
	keys("44 44u");                         /* Space: ticked */
	keys("40 40u");
	check("  ticked, Enter: MV_UI_ANSWER 0 + MV_UI_CHECKED", last(f, id, MV_UI_ANSWER, &v) ? v : -1, MV_UI_CHECKED);
	id = cmd(C_ALERT, 2, 1);
	quiet(60);
	f = P.n;
	keys("41 41u");
	check("  not ticked, Esc: 1", last(f, id, MV_UI_ANSWER, &v) ? v : -1, 1);

	/* memory */
	cmd(C_NEWFREE, 0, 0);
	struct mv_mem_info m1 = mem();
	check("a set of 22 made and freed", cmd(C_NEWFREE, 0, 0), 0);
	struct mv_mem_info m2 = mem();
	check("  no memory kept (SRAM, video)", m2.sram_free == m1.sram_free && m2.vram_free == m1.vram_free, 1);

	mv_task_kill(P.t);
	quiet(80);
	say("O4UI END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
