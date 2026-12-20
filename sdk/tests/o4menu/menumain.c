/* О4.7 o4menu: menus (OS-API 50; sketches o4-toolkit.png B, o4-menu.png B): a window's menu in the top bar,
 * opened by a click, a press-drag-release, F10 and the arrows; its shortcuts (the server's, MV_EV_MENU); a
 * submenu in the menu's place and back; disabled items; a dialog of the same process keeps its menu in the
 * bar; a context menu (mv_menu_popup); closing by Esc, a click outside, a focus change, the end of the
 * process; the Dock's tooltip; the checks of the items. Frames: menucheck.py draws them again by the
 * blitter's and the compositor's formulas (docs/HW.md) from desk.h, frame.h, menu.h and the fonts. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"
#include "frame.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern uint32_t __mv_wm_font_us, __mv_wm_desk_us, __mv_wm_bake_us, __mv_wm_menu_us, __mv_wm_hover_us;
extern hw_win_t __mv_wm_hw[8];
extern int __mv_wm_hw_pop;   /* О15.2: layer 0 is a menu / tooltip / Alt+Tab */
extern int32_t __mv_wm_clock_delta;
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

/* ---------------------------------------------------------------- clients: one window each, events logged */
enum { C_HIDE = 1, C_SHOW, C_RAISE, C_MOVE, C_RESIZE, C_RECT, C_PX, C_FREE, C_MENU, C_STATE, C_POPUP, C_OPEN2, C_CLOSE2, C_RAISE2 };   /* in the client's process (its windows) */
#define LOGN 96
struct rec { uint8_t type, button, second; int16_t x, y, w, h; uint32_t key; };
struct cli {
	const char *title, *pname;      /* the window's title, the process's name (the Dock, the top bar) */
	int32_t x, y, w, h;
	uint32_t flags, colour;
	volatile int ready, cmd, n;
	volatile int rpop;               /* a context menu from its right button's press (as a program does) */
	int32_t ca, cb;
	volatile int32_t res;
	mv_win_t *win, *win2;           /* win2: a dialog of the same process, no menu of its own */
	mv_surface_t *s;
	mv_rect_t in, out;
	struct rec log[LOGN];
	mv_tid_t t;
};
static void paint(struct cli *c)
{
	c->s = mv_win_surface(c->win);
	mv_fill(c->s, 0, c->colour);
	mv_fill(c->s, &(mv_rect_t){ -5, -5, 20, 20 }, 0xFFC03020u);   /* clipped: 15 x 15 at the content's corner */
	mv_fill(c->s, &(mv_rect_t){ (int16_t)(c->w - 10), (int16_t)(c->h - 10), 40, 40 }, 0xFF2060C0u);   /* 10 x 10 at the other */
	mv_win_update(c->win, 0);
}
/* a pixel of the window's outer surface: the view's memory less the frame (the same video memory) */
static uint16_t own_px(struct cli *c, int x, int y)
{
	mv_surface_t *s = mv_win_surface(c->win);
	struct mv_surface_info si = { sizeof si };
	mv_surface_info(s, &si);
	uint8_t *p = mv_surface_lock(s);
	uint16_t v = *(volatile uint16_t *)(p + (int32_t)(y - 1 - DECO_TB) * (int32_t)si.stride + (x - 1) * 2);
	mv_surface_unlock(s);
	return v;
}
#include "menudef.h"
static int32_t client(void *arg)
{
	struct cli *c = arg;
	struct mv_win_new n = { sizeof n, c->title, c->x, c->y, c->w, c->h, c->flags, MV_FMT_RGB565, 255, 0, 0 };
	c->win = mv_win_open(&n);
	if (!c->win) { c->ready = -1; return 1; }
	paint(c);
	c->ready = 1;
	struct mv_event e = { sizeof e };
	for (;;) {
		if (mv_event(&e, 2000) == 1 && c->n < LOGN) {
			c->log[c->n] = (struct rec){ (uint8_t)e.type, (uint8_t)e.button, (uint8_t)(e.win == c->win2), (int16_t)e.x, (int16_t)e.y, (int16_t)e.w, (int16_t)e.h, e.key };
			c->n++;
			if (e.type == MV_EV_RESIZE) { c->w = e.w; c->h = e.h; paint(c); }
			if (e.type == MV_EV_BUTTON_DOWN && e.button == 2 && c->rpop) c->res = mv_menu_popup(c->win, ctx, sizeof ctx / sizeof ctx[0], e.x, e.y);
		}
		if (!c->cmd) continue;
		switch (c->cmd) {
		case C_HIDE: c->res = mv_win_show(c->win, 0); break;
		case C_SHOW: c->res = mv_win_show(c->win, 1); break;
		case C_RAISE: c->res = mv_win_show(c->win, 2); break;
		case C_MOVE: c->res = mv_win_move(c->win, c->ca, c->cb); break;
		case C_RESIZE: c->res = mv_win_resize(c->win, c->ca, c->cb); break;
		case C_RECT: c->res = mv_win_rect(c->win, &c->in, &c->out); break;
		case C_PX: c->res = own_px(c, c->ca, c->cb); break;
		case C_FREE: mv_surface_free(c->s); c->res = 0; break;
		case C_MENU: c->res = menu_set(c, c->ca); break;
		case C_STATE: c->res = mv_win_menu_state(c->win, (uint32_t)c->ca, (uint32_t)c->cb); break;
		case C_POPUP: c->res = mv_menu_popup(c->win, ctx, sizeof ctx / sizeof ctx[0], c->ca, c->cb); break;
		case C_OPEN2: {
			struct mv_win_new d = { sizeof d, "Свойства", 120, 330, 220, 120, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
			c->win2 = mv_win_open(&d);
			c->res = c->win2 ? 0 : -1;
			if (c->win2) {             /* as paint(): the corners marked */
				mv_surface_t *s = mv_win_surface(c->win2);
				mv_fill(s, 0, 0xFFE8ECF0u);
				mv_fill(s, &(mv_rect_t){ -5, -5, 20, 20 }, 0xFFC03020u);
				mv_fill(s, &(mv_rect_t){ 210, 110, 40, 40 }, 0xFF2060C0u);
				mv_win_update(c->win2, 0);
			}
			break;
		}
		case C_CLOSE2: mv_win_close(c->win2); c->win2 = 0; c->res = 0; break;
		case C_RAISE2: c->res = mv_win_show(c->win2, 2); break;
		}
		c->cmd = 0;
	}
	return 0;
}
static void start(struct cli *c)
{
	struct mv_spawn sp = { sizeof sp, client, c, 0, MV_PRI_NORMAL, { 1, 0, 0 }, c->pname };   /* a process of its own */
	c->t = mv_task_spawn(&sp);
	while (!c->ready) mv_sleep_us(1000);
	quiet(40);
}
extern mv_surface_t *__mv_wm_desk;
static int bar_plain(void)               /* the top bar from the sign to the layout: its colour only */
{
	static uint16_t row[700];
	uint16_t c = (uint16_t)((0xEC >> 3) << 11 | (0xEE >> 2) << 5 | (0xF2 >> 3));   /* DESK_BAR */
	for (int y = 6; y < 20; y++) {
		mv_get(__mv_wm_desk, &(mv_rect_t){ 32, (int16_t)y, 680, 1 }, row, 2 * 680);
		for (int x = 0; x < 680; x++) if (row[x] != c) return 0;
	}
	return 1;
}
static int32_t cmd(struct cli *c, int what, int32_t a, int32_t b)
{
	c->ca = a; c->cb = b; c->cmd = what;
	while (c->cmd) mv_sleep_us(1000);
	if (what < C_RECT) quiet(40);
	return c->res;
}
static int find(struct cli *c, int from, int type, int ms)
{
	for (int t = 0;; t++) {
		for (int i = from; i < c->n; i++) if (c->log[i].type == type) return i;
		if (t >= ms) return -1;
		mv_sleep_us(1000);
	}
}
static int count(struct cli *c, int from, int type)
{
	int k = 0;
	for (int i = from; i < c->n; i++) k += c->log[i].type == type;
	return k;
}
static void rects(struct cli *c, mv_rect_t *in, mv_rect_t *out)
{
	cmd(c, C_RECT, 0, 0);
	if (in) *in = c->in;
	if (out) *out = c->out;
}

/* hot: the button lit, 1 minimise .. 3 close; 0 none */
static void win_line(struct cli *c, int focused, int hot)
{
	mv_rect_t o;
	rects(c, 0, &o);
	char hex[300];
	int k = 0;
	for (const char *p = c->title; *p && k < 290; p++) k += snprintf(hex + k, sizeof hex - k, "%02X", (uint8_t)*p);
	hex[k] = 0;
	say("DECOWIN %d %d %d %d %d %d %d %08lX %s %d\n", o.x, o.y, o.w, o.h, (c->flags & MV_WIN_DECOR) != 0, focused, hot,
	    (unsigned long)c->colour, k ? hex : "-", c->flags & MV_WIN_DIALOG ? 1 : c->flags & MV_WIN_RESIZE ? 0 : 2);
}

static void hex_of(const char *s, char *out)
{
	int k = 0;
	for (; *s && k < 200; s++) k += snprintf(out + k, 4, "%02X", (uint8_t)*s);
	out[k] = 0;
	if (!k) { out[0] = '-'; out[1] = 0; }
}
static void keys(const char *s) { emu("EMU KEYS %s\n", s); quiet(60); }
static int menu_on(void) { return (__mv_wm_hw[0].ctrl & 1) && __mv_wm_hw_pop; }
static int find_menu(struct cli *c, int from, uint32_t id, int ms)
{
	for (int t = 0;; t++) {
		for (int i = from; i < c->n; i++) if (c->log[i].type == MV_EV_MENU && c->log[i].key == id) return i;
		if (t >= ms) return -1;
		mv_sleep_us(1000);
	}
}
static int count_key(struct cli *c, int from, int type, uint32_t key)
{
	int k = 0;
	for (int i = from; i < c->n; i++) k += c->log[i].type == type && c->log[i].key == key;
	return k;
}
static mv_font_t *b13, *r13;
static int32_t title_x(int k, int32_t *w)   /* the bar's title k of A's menu (OS-API 50 / the sketch's layout) */
{
	static const char *t[3] = { "Файл", "Правка", "Вид" };
	int32_t x = 40 /* DESK_BAR_NAME_X */ + mv_text_width(b13, "Документы", -1) + 10;
	for (int j = 0; j < k; j++) x += mv_text_width(r13, t[j], -1) + 16;
	if (w) *w = mv_text_width(r13, t[k], -1) + 16;
	return x;
}
static void click(int x, int y) { point(x, y, 1); point(x, y, 0); quiet(60); }   /* a menu drawn again: ~10 ms */
static void click_title(int k) { int32_t w; int32_t x = title_x(k, &w); click(x + w / 2, 12); }
static int32_t row_y(int mid) { return __mv_wm_hw[0].y + mid; }   /* a row's middle: its offset in the menu */
static int32_t row_x(void) { return __mv_wm_hw[0].x + 60; }
static void items_lines(void)          /* the items, for the frames' check */
{
	char h[210];
	for (int k = 0; k < NA; k++) {
		hex_of(menu_a[k].text ? menu_a[k].text : "", h);
		say("MENUITEM %d %d %lu %lu %lu %s\n", menu_a[k].level, menu_a[k].flags, (unsigned long)menu_a[k].id,
		    (unsigned long)menu_a[k].key, (unsigned long)menu_a[k].mods, h);
	}
	for (unsigned k = 0; k < sizeof ctx / sizeof ctx[0]; k++) {
		hex_of(ctx[k].text ? ctx[k].text : "", h);
		say("CTXITEM %d %d %lu %lu %lu %s\n", ctx[k].level, ctx[k].flags, (unsigned long)ctx[k].id,
		    (unsigned long)ctx[k].key, (unsigned long)ctx[k].mods, h);
	}
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	int64_t t = mv_clock() % 86400;
	__mv_wm_clock_delta = (int32_t)(9 * 3600 + 30 * 60 + 2 - t);   /* 09:30 on the frames */
	r13 = mv_font_open(0, 13, 0); b13 = mv_font_open(0, 13, MV_FONT_BOLD);
	mv_font_open(0, 12, 0); mv_font_open(0, 12, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	struct mv_mem_info m0 = mem();

	static struct cli A = { "Документ 1", "Документы", 40, 60, 340, 200, MV_WIN_DECOR, 0xFFF7F7F7u };
	static struct cli B = { "Терминал", "Терминал", 420, 280, 300, 180, MV_WIN_DECOR, 0xFF283038u };
	start(&B);
	start(&A);
	check("wrong items: a submenu's item after a plain one", cmd(&A, C_MENU, 1, 0), MV_EINVAL);
	check("  a 9th title", cmd(&A, C_MENU, 2, 0), MV_EINVAL);
	check("  an item with no id", cmd(&A, C_MENU, 3, 0), MV_EINVAL);
	check("  a title in a context menu", cmd(&A, C_MENU, 4, 0), MV_EINVAL);
	check("  a submenu in a submenu", cmd(&A, C_MENU, 5, 0), MV_EINVAL);
	check("  an item before any title", cmd(&A, C_MENU, 6, 0), MV_EINVAL);
	check("A's menu", cmd(&A, C_MENU, 0, 0), 0);
	quiet(40);
	mv_rect_t in, out;
	rects(&A, &in, &out);

	/* a click on a title: open; on an item: chosen */
	int a0 = A.n;
	int32_t tw, tx = title_x(1, &tw);
	click_title(1);
	check("a click on \"Правка\": its menu on layer 0 with the shadow, under its title", menu_on() && __mv_wm_hw[0].x == tx && __mv_wm_hw[0].y == 23 && __mv_wm_hw[0].h == 136, 1);
	check("  A's window on layer 1", __mv_wm_hw[1].x == out.x && __mv_wm_hw[1].y == out.y, 1);
	check("  A keeps the focus", count(&A, a0, MV_EV_FOCUS_OUT), 0);
	click(row_x(), row_y(72));
	check("  \"Копировать\" clicked: MV_EV_MENU 23 to A", find_menu(&A, a0, 23, 300) >= 0, 1);
	check("  the menu closed, A's window on layer 0 again", !menu_on() && __mv_wm_hw[0].x == out.x, 1);

	/* press on a title, drag, release on an item */
	a0 = A.n;
	point(tx + tw / 2, 12, 1);
	point(tx + 40, 23 + 16, 1);
	point(tx + 40, 23 + 16, 0);
	check("press on \"Правка\", released on \"Отменить\": MENU 21", find_menu(&A, a0, 21, 300) >= 0 && !menu_on(), 1);

	/* a disabled item; Esc; along the titles; outside */
	a0 = A.n;
	click_title(1);
	click(row_x(), row_y(40));
	check("\"Повторить\" (disabled) clicked: nothing, still open", menu_on() && A.n == a0, 1);
	keys("41 41u");
	check("  Esc: closed, no event", !menu_on() && find_menu(&A, a0, 0, 100) < 0 && count(&A, a0, MV_EV_MENU) == 0, 1);
	click_title(1);
	point(title_x(0, 0) + 10, 12, 0);
	check("open, the pointer along to \"Файл\": its menu", menu_on() && __mv_wm_hw[0].x == title_x(0, 0) && __mv_wm_hw[0].h == 8 + 24 * 3 + 8, 1);
	int b0 = B.n;
	rects(&B, &in, 0);
	click(in.x + 30, in.y + 30);
	check("  a click on B: closed; B gets no button, no focus", !menu_on() && count(&B, b0, MV_EV_BUTTON_DOWN) == 0 && count(&B, b0, MV_EV_FOCUS_IN) == 0, 1);
	click_title(1);
	click_title(1);
	check("  its title clicked again: closed", menu_on(), 0);

	/* the submenu in the menu's place, back, an item of it */
	a0 = A.n;
	click_title(1);
	click(row_x(), row_y(120));
	check("\"Выделить\": its submenu in the menu's place (88 high)", menu_on() && __mv_wm_hw[0].x == tx && __mv_wm_hw[0].h == 88, 1);
	click(row_x(), row_y(16));
	check("  its header: the menu back", __mv_wm_hw[0].h, 136);
	click(row_x(), row_y(120));
	click(row_x(), row_y(72));
	check("  \"Строку\": MENU 27", find_menu(&A, a0, 27, 300) >= 0 && !menu_on(), 1);

	/* the keys: F10, the arrows, Enter */
	a0 = A.n;
	keys("67 67u");
	check("F10: the first menu", menu_on() && __mv_wm_hw[0].x == title_x(0, 0), 1);
	keys("79 79u");
	check("  Right: \"Правка\"", __mv_wm_hw[0].x, tx);
	keys("80 80u 81 81u 40 40u");
	check("  Left, Down, Enter: \"Открыть…\", MENU 12", find_menu(&A, a0, 12, 300) >= 0 && !menu_on(), 1);
	a0 = A.n;
	keys("67 67u 79 79u 81 81u 81 81u 81 81u 79 79u 81 81u 40 40u");
	check("  F10, Right, Down x3 (the disabled one skipped), Right (the submenu), Down, Enter: MENU 27",
	      find_menu(&A, a0, 27, 300) >= 0 && !menu_on(), 1);

	/* F10 while a window is dragged by its title: nothing */
	point(out.x + 100, out.y + 10, 1);
	point(out.x + 120, out.y + 20, 1);
	keys("67 67u");
	check("F10 while A is dragged: no menu", menu_on(), 0);
	point(out.x + 100, out.y + 10, 0);
	cmd(&A, C_MOVE, out.x, out.y);

	/* shortcuts */
	a0 = A.n;
	keys("224 29 29u 224u");
	check("Ctrl+Z: MENU 21, no KEY_DOWN / KEY_UP of Z", find_menu(&A, a0, 21, 300) >= 0 && count_key(&A, a0, MV_EV_KEY_DOWN, 29) == 0 && count_key(&A, a0, MV_EV_KEY_UP, 29) == 0, 1);
	a0 = A.n;
	keys("224 225 10 10u 225u 224u");
	check("Ctrl+Shift+G: MENU 24", find_menu(&A, a0, 24, 300) >= 0, 1);
	a0 = A.n;
	keys("224 28 28u 224u");
	check("Ctrl+Y (disabled): a plain KEY_DOWN", count_key(&A, a0, MV_EV_KEY_DOWN, 28) == 1 && count(&A, a0, MV_EV_MENU) == 0, 1);
	check("mv_win_menu_state: \"Отменить\" off", cmd(&A, C_STATE, 21, MV_MENU_OFF), 0);
	a0 = A.n;
	keys("224 29 29u 224u");
	check("  Ctrl+Z: a plain KEY_DOWN now", count_key(&A, a0, MV_EV_KEY_DOWN, 29) == 1 && count(&A, a0, MV_EV_MENU) == 0, 1);
	check("  back on", cmd(&A, C_STATE, 21, 0), 0);
	check("  an id it has not", cmd(&A, C_STATE, 99, 0), MV_ENOENT);

	/* a dialog of the same process: the bar keeps A's menu, its events to A's window */
	check("A's dialog (no menu) opens, focused", cmd(&A, C_OPEN2, 0, 0), 0);
	quiet(40);
	a0 = A.n;
	click_title(1);
	click(row_x(), row_y(72));
	int i = find_menu(&A, a0, 23, 300);
	check("  \"Правка\" from the bar, \"Копировать\": MENU 23 to A's window", i >= 0 && !A.log[i].second, 1);
	a0 = A.n;
	keys("224 6 6u 224u");
	i = find_menu(&A, a0, 23, 300);
	check("  Ctrl+C in the dialog: MENU 23 to A's window", i >= 0 && !A.log[i].second, 1);

	/* B (no menu) focused: no titles; a click where they were is nothing */
	cmd(&B, C_RAISE, 0, 0);
	click_title(1);
	check("B focused (no menu): a click where the titles were opens nothing", menu_on(), 0);
	cmd(&A, C_RAISE2, 0, 0);

	/* a focus change shuts it */
	click_title(1);
	cmd(&B, C_RAISE, 0, 0);
	check("open, then B raised by its program: closed", menu_on(), 0);

	/* a context menu */
	b0 = B.n;
	rects(&B, &in, 0);
	check("B's context menu at (50, 40)", cmd(&B, C_POPUP, 50, 40), 0);
	check("  on layer 0 there", menu_on() && __mv_wm_hw[0].x == in.x + 50 && __mv_wm_hw[0].y == in.y + 40 && __mv_wm_hw[0].h == 88, 1);
	check("  another one: MV_EBUSY", cmd(&B, C_POPUP, 10, 10), MV_EBUSY);
	keys("41 41u");
	i = find(&B, b0, MV_EV_MENU, 300);
	check("  Esc: MENU 0 (no choice)", i >= 0 && B.log[i].key == 0 && !menu_on(), 1);
	b0 = B.n;
	cmd(&B, C_POPUP, 50, 40);
	click(row_x(), row_y(72));
	check("  again, \"Очистить\": MENU 43", find_menu(&B, b0, 43, 300) >= 0, 1);
	cmd(&B, C_POPUP, 50, 580 - in.y);
	check("  near the screen's bottom: above the point", menu_on() && __mv_wm_hw[0].y == 580 - 88, 1);
	keys("41 41u");

	/* a context menu from the right button's press: the press released for the window, the mouse the menu's */
	B.rpop = 1;
	b0 = B.n;
	point(in.x + 60, in.y + 30, 2);
	quiet(60);
	check("B's right press: its context menu at the pointer", menu_on() && __mv_wm_hw[0].x == in.x + 60 && __mv_wm_hw[0].y == in.y + 30, 1);
	check("  B got BUTTON_DOWN and BUTTON_UP of it", count(&B, b0, MV_EV_BUTTON_DOWN) == 1 && count(&B, b0, MV_EV_BUTTON_UP) == 1, 1);
	point(in.x + 60, in.y + 30, 0);
	check("  released where pressed: still open", menu_on(), 1);
	b0 = B.n;
	point(in.x + 100, in.y + 30 + 72, 0);
	check("  the pointer in it: B gets no MOUSE_MOVE", count(&B, b0, MV_EV_MOUSE_MOVE), 0);
	click(in.x + 100, in.y + 30 + 72);
	check("  \"Очистить\" clicked: MENU 43", find_menu(&B, b0, 43, 300) >= 0 && !menu_on(), 1);
	b0 = B.n;
	point(in.x + 60, in.y + 30, 2);
	point(in.x + 100, in.y + 30 + 16, 2);
	point(in.x + 100, in.y + 30 + 16, 0);
	check("  pressed, dragged to \"Копировать\", released: MENU 41", find_menu(&B, b0, 41, 300) >= 0 && !menu_on(), 1);
	B.rpop = 0;
	rects(&A, &in, 0);
	a0 = A.n; b0 = B.n;
	point(in.x + 100, in.y + 100, 0);
	point(in.x + 110, in.y + 105, 0);
	check("  then over A: A gets the moves, B none (no grab left)", find(&A, a0, MV_EV_MOUSE_MOVE, 200) >= 0 && count(&B, b0, MV_EV_MOUSE_MOVE) == 0, 1);

	/* the Dock's tooltip */
	point(400 - 36, 580, 0);            /* the first of 2 programs: x0 340 + 8 + 16 (О6.1) */
	quiet(300);
	check("the pointer on the Dock: no tooltip at once", (__mv_wm_hw[0].ctrl & 1) && __mv_wm_hw[0].y == 538, 0);
	quiet(400);
	check("  after 0.5 s: the tooltip over it (20 high, no shadow)", (__mv_wm_hw[0].ctrl & 1) && __mv_wm_hw[0].y == 538 && __mv_wm_hw[0].h == 20 && !(__mv_wm_hw[0].ctrl & WIN_SHADOW), 1);
	point(400, 300, 0);
	check("  the pointer away: gone", (__mv_wm_hw[0].ctrl & 1) && __mv_wm_hw[0].y == 538, 0);

	/* frames: the bar's menu with the pointer on "Копировать"; the submenu; B's context menu */
	char h[210];
	cmd(&A, C_RAISE, 0, 0);
	rects(&A, &in, &out);
	items_lines();
	say("DESKCLOCK 09:30\n");
	hex_of(A.pname, h);
	say("DESKBAR %s\n", h);
	say("DESKDOCK 2\n");
	say("DECOWIN 120 330 222 146 1 0 0 FFE8ECF0 %s 2\n", "D0A1D0B2D0BED0B9D181D182D0B2D0B0");
	win_line(&B, 0, 0);
	win_line(&A, 1, 0);
	click_title(1);
	point(row_x(), row_y(72), 0);
	quiet(60);
	say("MENUSHOT m1 bar 1 -1 3\n");   /* the frame, bar | ctx, the title's index, the submenu's item, the row lit */
	say("EMU SHOTS 1 m1\n");
	quiet(100);
	click(row_x(), row_y(120));
	point(row_x(), row_y(72), 0);
	quiet(60);
	say("MENUSHOT m2 bar 1 11 3\n");
	say("EMU SHOTS 1 m2\n");
	quiet(100);
	keys("41 41u");
	click_title(2);
	point(title_x(2, 0) + 10, 12, 0);
	quiet(60);
	say("MENUSHOT m4 bar 2 -1 -1\n");   /* "Вид": its long item cut at a whole character (63 bytes) */
	say("EMU SHOTS 1 m4\n");
	quiet(100);
	keys("41 41u");
	cmd(&B, C_POPUP, 50, 40);
	rects(&B, &in, 0);
	point(row_x(), row_y(16), 0);
	quiet(60);
	say("MENUSHOT m3 ctx %d %d 0\n", in.x + 50, in.y + 40);
	say("EMU SHOTS 1 m3\n");
	quiet(100);
	keys("41 41u");
	point(400 - 35, 580, 0);
	quiet(700);
	hex_of(B.pname, h);
	say("MENUSHOT m5 tip 0 %s\n", h);   /* the Dock's first program: its name over it */
	say("EMU SHOTS 1 m5\n");
	quiet(100);
	point(400, 300, 0);
	say("cost: a menu drawn: %lu us, a lit row changed: %lu us\n", (unsigned long)__mv_wm_menu_us, (unsigned long)__mv_wm_hover_us);

	/* the end of the process shuts its context menu; the memory back */
	cmd(&B, C_POPUP, 50, 40);
	mv_task_kill(B.t);
	while (__mv_alive(B.t)) quiet(1);
	quiet(80);
	check("B's process ends with its context menu open: closed", menu_on(), 0);

	/* the board (О4.8): the last focused window closed, no menu of its own (its process's shown): the bar emptied at once */
	cmd(&A, C_HIDE, 0, 0);
	cmd(&A, C_RAISE2, 0, 0);
	quiet(10);
	check("A's dialog focused, its main window hidden: the process's titles on the bar", bar_plain(), 0);
	cmd(&A, C_CLOSE2, 0, 0);
	quiet(10);
	check("  the dialog closed, no window left: the bar's name and titles gone", bar_plain(), 1);
	cmd(&A, C_RAISE, 0, 0);
	quiet(10);
	click_title(1);
	mv_task_kill(A.t);
	while (__mv_alive(A.t)) quiet(1);
	quiet(80);
	check("A's process ends with its bar's menu open: closed", menu_on(), 0);
	{   /* the board (О4.8): no program left: the Dock's line gone, the trash alone (x0 = (800 - 8 - 32 - 8 - 8) / 2, the line at x0 + 8 + 4) */
		uint16_t l, r;
		mv_get(__mv_wm_desk, &(mv_rect_t){ 372 + 8 + 4, 580, 1, 1 }, &l, 2);
		mv_get(__mv_wm_desk, &(mv_rect_t){ 372 + 8 + 6, 580, 1, 1 }, &r, 2);
		check("  no program left: no line in the Dock", l == r, 1);
	}
	struct mv_mem_info m1 = mem();
	check("  the memory back (SRAM)", m1.sram_free, m0.sram_free);
	check("  the video memory back", m1.vram_free, m0.vram_free);
	say("O4MENU END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
