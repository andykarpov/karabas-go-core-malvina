/* О4.7 o4tab: Alt+Tab (OS-API 51; sketch o4-dock.png C): the programs with windows by their last focus on
 * layer 0 in the middle; Tab the next, Shift+Tab back, Alt released - its windows up, Esc - nothing; the Tab
 * not the programs'; a hidden window not in it; an open menu shut by it. A frame: tabcheck.py draws it again
 * by the blitter's and the compositor's formulas from desk.h, frame.h and the fonts. */
#pragma GCC diagnostic ignored "-Wunused-function"   /* the helpers shared with o4menu */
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
extern uint32_t __mv_wm_font_us, __mv_wm_desk_us, __mv_wm_bake_us, __mv_wm_menu_us, __mv_wm_hover_us, __mv_wm_switch_us;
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
enum { C_HIDE = 1, C_SHOW, C_RAISE, C_MOVE, C_RESIZE, C_RECT, C_PX, C_FREE, C_MENU, C_STATE, C_POPUP, C_OPEN2, C_CLOSE2, C_RAISE2, C_CLIPPUT };   /* in the client's process (its windows) */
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
#include "../o4menu/menudef.h"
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
		case C_CLIPPUT: c->res = mv_clip_put("text/plain;charset=utf-8", "Привет из A", 20); break;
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
	for (; *s && k < 120; s++) k += snprintf(out + k, 4, "%02X", (uint8_t)*s);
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

static int sw_on_(int w) { return (__mv_wm_hw[0].ctrl & 1) && __mv_wm_hw_pop && __mv_wm_hw[0].y == 245 && __mv_wm_hw[0].w == w; }

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	int64_t t = mv_clock() % 86400;
	__mv_wm_clock_delta = (int32_t)(18 * 3600 + 5 * 60 + 2 - t);   /* 18:05 on the frame */
	r13 = mv_font_open(0, 13, 0); b13 = mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0); mv_font_open(0, 12, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	static struct cli A = { "Отчёт", "Редактор текста", 40, 60, 300, 180, MV_WIN_DECOR, 0xFFF7F7F7u };
	static struct cli B = { "Терминал", "Терминал", 260, 160, 300, 180, MV_WIN_DECOR, 0xFF283038u };
	static struct cli C = { "Калькулятор", "Калькулятор", 480, 260, 240, 160, MV_WIN_DECOR, 0xFFE0E4EAu };
	start(&A);
	start(&B);
	start(&C);
	check("A's menu", cmd(&A, C_MENU, 0, 0), 0);

	/* Alt held, Tab: the previous program lit */
	int c0 = C.n, b0 = B.n;
	keys("226 43 43u");
	check("Alt+Tab: the switcher in the middle of the screen, 3 programs (320 x 110 at 240, 245)", sw_on_(320) && __mv_wm_hw[0].x == 240 && __mv_wm_hw[0].h == 110, 1);
	check("  the focused program gets no Tab", count_key(&C, c0, MV_EV_KEY_DOWN, 43) + count_key(&C, c0, MV_EV_KEY_UP, 43), 0);
	char h[130];
	say("DESKCLOCK 18:05\n");
	hex_of(C.pname, h);
	say("DESKBAR %s\n", h);
	say("DESKDOCK 3\n");
	win_line(&A, 0, 0);
	win_line(&B, 0, 0);
	win_line(&C, 1, 0);
	char h2[130], h3[130];
	hex_of(B.pname, h2);
	hex_of(A.pname, h3);
	hex_of(C.pname, h);
	say("TABSHOT t1 1 %s %s %s\n", h, h2, h3);   /* the lit one, the names by the last focus (A's cut: "…") */
	say("EMU SHOTS 1 t1\n");
	quiet(100);
	keys("226u");
	int fo = find(&B, b0, MV_EV_FOCUS_IN, 300) >= 0;
	quiet(20);                              /* О15.2: the registers after the focus event (by the flag, not the shadow) */
	check("  Alt released: B's program focused, the switcher gone", fo && !__mv_wm_hw_pop, 1);

	/* by the last focus: B, C, A now */
	int a0 = A.n;
	keys("226 43 43u 43 43u 226u");
	check("Alt+Tab+Tab: the third by the last focus (A)", find(&A, a0, MV_EV_FOCUS_IN, 300) >= 0, 1);
	c0 = C.n;
	keys("226 225 43 43u 225u 226u");
	check("Alt+Shift+Tab: back, the last of them (C)", find(&C, c0, MV_EV_FOCUS_IN, 300) >= 0, 1);
	a0 = A.n; b0 = B.n;
	keys("226 43 43u 41 41u 226u");
	quiet(60);
	check("Alt+Tab, Esc: nothing", count(&A, a0, MV_EV_FOCUS_IN) + count(&B, b0, MV_EV_FOCUS_IN) == 0 && !__mv_wm_hw_pop, 1);

	a0 = A.n;
	keys("226 43 43u 43 43u 225 43 43u 225u 226u");
	check("Alt+Tab+Tab+Shift+Tab: one back (A, the previous)", find(&A, a0, MV_EV_FOCUS_IN, 300) >= 0, 1);

	/* a press while it is shown: it goes, nothing chosen; Alt + the press drags as before */
	{
		mv_rect_t o;
		rects(&A, 0, &o);
		int32_t ax0 = o.x;
		int b1 = B.n, a1 = A.n;
		keys("226 43 43u");
		point(o.x + 100, o.y + 100, 0);
		point(o.x + 100, o.y + 100, 1);
		check("Alt+Tab, then a press: the switcher gone", !__mv_wm_hw_pop, 1);
		point(o.x + 120, o.y + 110, 1);
		point(o.x + 120, o.y + 110, 0);
		keys("226u");
		rects(&A, 0, &o);
		check("  Alt + the press dragged A; Alt released: no program raised", o.x == ax0 + 20 && count(&B, b1, MV_EV_FOCUS_IN) == 0 && count(&A, a1, MV_EV_FOCUS_IN) <= 1, 1);
	}

	/* a hidden window is not a program's in it */
	cmd(&B, C_HIDE, 0, 0);
	keys("226 43 43u");
	check("B hidden by its program: 2 programs", sw_on_(220), 1);
	keys("41 41u 226u");
	cmd(&B, C_SHOW, 0, 0);

	/* an open menu: shut by Alt+Tab */
	cmd(&A, C_RAISE, 0, 0);
	click_title(1);
	check("A's menu open", __mv_wm_hw_pop && __mv_wm_hw[0].y == 23, 1);
	keys("226 43 43u");
	check("  Alt+Tab: the menu shut, the switcher shown", sw_on_(320), 1);
	keys("41 41u 226u");
	mv_rect_t in;
	rects(&A, &in, 0);
	a0 = A.n;
	click(in.x + 50, in.y + 50);
	check("  then a click in A: A's (no menu left open)", count(&A, a0, MV_EV_BUTTON_DOWN), 1);
	say("cost: the switcher drawn: %lu us\n", (unsigned long)__mv_wm_switch_us);

	/* programs with their own icons (MVX2, correction 52): Рисовалка and Часы from the pack, beside A, B, C
	 * (spawned, no file: the common icon); in the switcher (48 x 48) and in the Dock (40 x 40) */
	{
		static const struct { const char *name; int32_t x, y, w, h; uint32_t col; } IP[2] = {
			{ "Рисовалка", 120, 330, 220, 120, 0xFFF4EEDCu }, { "Часы", 400, 90, 160, 140, 0xFFE4ECF6u } };   /* as the Makefile's */
		struct mv_mem_info m0 = { sizeof m0 }, m1 = { sizeof m1 };
		quiet(60);
		mv_mem_info(&m0);
		cmd(&C, C_RAISE, 0, 0);
		cmd(&B, C_RAISE, 0, 0);
		cmd(&A, C_RAISE, 0, 0);
		mv_tid_t ip[2];
		for (int k = 0; k < 2; k++) {
			struct mv_exec x = { sizeof x, IP[k].name, 0, 0, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
			ip[k] = mv_exec(&x);
			check(k ? "  Часы started" : "Рисовалка (MVX2 with an icon) started", ip[k] > 0, 1);
			quiet(300);
		}
		keys("226 43 43u");
		check("Alt+Tab: 5 programs (520 wide)", sw_on_(520), 1);
		char hn[5][130];
		const char *nm[5] = { IP[1].name, IP[0].name, A.pname, B.pname, C.pname };   /* by the last focus */
		for (int k = 0; k < 5; k++) hex_of(nm[k], hn[k]);
		say("DESKCLOCK 18:05\n");
		say("DESKBAR %s\n", hn[0]);
		say("DESKDOCK 5\n");
		say("DESKICONS - - - icon_paint.mvx icon_clock.mvx\n");   /* the Dock's: in the order the first windows came */
		say("TABICON %s icon_clock.mvx\n", hn[0]);
		say("TABICON %s icon_paint.mvx\n", hn[1]);
		say("WINS2\n");                 /* the windows of this frame, bottom first */
		win_line(&C, 0, 0);
		win_line(&B, 0, 0);
		win_line(&A, 0, 0);
		for (int k = 0; k < 2; k++) {
			char t[130];
			hex_of(IP[k].name, t);
			say("DECOWIN %ld %ld %ld %ld 1 %d 0 %08lX %s 2\n", (long)IP[k].x, (long)IP[k].y, (long)IP[k].w + 2, (long)IP[k].h + 2 + DECO_TB,
			    k == 1, (unsigned long)IP[k].col, t);
		}
		say("TABSHOT t2 1 %s %s %s %s %s\n", hn[0], hn[1], hn[2], hn[3], hn[4]);
		say("EMU SHOTS 1 t2\n");
		quiet(100);
		keys("41 41u 226u");
		for (int k = 0; k < 2; k++) { mv_task_kill(ip[k]); int32_t code; mv_proc_wait(ip[k], &code, 2000000); }
		quiet(100);
		mv_mem_info(&m1);
		check("  both ended: the video memory back (their windows, their icons in wm)", m1.vram_free, m0.vram_free);
	}

	/* О6.4 (o6-long.png B): more programs than 7 cells - triangles at the sides (lit: more that way), "9 из 10" below,
	 * the switcher 14 higher; 7 more clients D..J on top of A, B, C (by the last focus: J .. D, A, B, C) */
	{
		static struct cli X[7] = {
			{ "D", "Дэ", 60, 300, 120, 80, MV_WIN_DECOR, 0xFFE8D8D8u }, { "E", "Е", 100, 320, 120, 80, MV_WIN_DECOR, 0xFFD8E8D8u },
			{ "F", "Эф", 140, 340, 120, 80, MV_WIN_DECOR, 0xFFD8D8E8u }, { "G", "Гэ", 180, 360, 120, 80, MV_WIN_DECOR, 0xFFE8E8D8u },
			{ "H", "Аш", 220, 380, 120, 80, MV_WIN_DECOR, 0xFFE8D8E8u }, { "I", "И", 260, 400, 120, 80, MV_WIN_DECOR, 0xFFD8E8E8u },
			{ "J", "Жи", 300, 420, 120, 80, MV_WIN_DECOR, 0xFFF0F0F0u } };
		for (int k = 0; k < 7; k++) start(&X[k]);
		keys("226 43 43u");
		check("Alt+Tab, 10 programs: 7 cells and the sides (756 wide, 124 high, at 22, 238)",
		      (__mv_wm_hw[0].ctrl & 1) && __mv_wm_hw[0].w == 756 && __mv_wm_hw[0].h == 124 && __mv_wm_hw[0].x == 22 && __mv_wm_hw[0].y == 238, 1);
		char hn[10][130];
		const char *nm[10] = { X[6].pname, X[5].pname, X[4].pname, X[3].pname, X[2].pname, X[1].pname, X[0].pname, A.pname, B.pname, C.pname };
		for (int k = 0; k < 10; k++) hex_of(nm[k], hn[k]);
		say("DESKCLOCK 18:05\n");
		say("DESKBAR %s\n", hn[0]);
		say("DESKDOCK 10\n");
		say("DESKICONS - - - - - - - - - -\n");
		say("WINS2\n");
		win_line(&C, 0, 0);
		win_line(&B, 0, 0);
		win_line(&A, 0, 0);
		for (int k = 0; k < 7; k++) win_line(&X[k], k == 6, 0);
		say("TABSHOT t3 1 %s %s %s %s %s %s %s %s %s %s\n", hn[0], hn[1], hn[2], hn[3], hn[4], hn[5], hn[6], hn[7], hn[8], hn[9]);
		say("EMU SHOTS 1 t3\n");               /* the first 7, the 2nd lit: the left side dim */
		quiet(100);
		for (int k = 0; k < 7; k++) keys("43 43u");
		say("TABSHOT t4 8 %s %s %s %s %s %s %s %s %s %s\n", hn[0], hn[1], hn[2], hn[3], hn[4], hn[5], hn[6], hn[7], hn[8], hn[9]);
		say("EMU SHOTS 1 t4\n");               /* the 9th lit: both sides lit */
		quiet(100);
		keys("41 41u 226u");
		for (int k = 0; k < 7; k++) { mv_task_kill(X[k].t); int32_t code; mv_proc_wait(X[k].t, &code, 2000000); }
		quiet(100);
	}

	/* the clipboard: one record, from one process to another, it outlives the one that put it */
	static const char T[] = "text/plain;charset=utf-8";
	char buf[64];
	check("the clipboard empty: MV_ENOENT", mv_clip_get(T, buf, sizeof buf), MV_ENOENT);
	check("A puts a text", cmd(&A, C_CLIPPUT, 0, 0), 0);
	mv_task_kill(A.t);
	while (__mv_alive(A.t)) quiet(1);
	quiet(60);
	memset(buf, 0x55, sizeof buf);
	check("  A's process ended; another gets it: its length", mv_clip_get(T, buf, sizeof buf), 20);
	check("  the same bytes", memcmp(buf, "Привет из A", 20), 0);
	memset(buf, 0x55, sizeof buf);
	check("  into 6 bytes: the length still, 6 copied", mv_clip_get(T, buf, 6) == 20 && !memcmp(buf, "Привет", 6) && (uint8_t)buf[6] == 0x55, 1);
	check("  another type: MV_ENOENT", mv_clip_get("image/png", buf, sizeof buf), MV_ENOENT);
	static char big[65537];
	check("over 64 KB: MV_EINVAL", mv_clip_put(T, big, sizeof big), MV_EINVAL);
	check("  the record kept", mv_clip_get(T, buf, sizeof buf), 20);
	check("64 KB: put", mv_clip_put("application/octet-stream", big, 65536), 0);
	mv_clip_put("application/octet-stream", big, 65536);   /* the new one taken before the old one goes: two blocks take turns */
	struct mv_mem_info m1 = mem();
	for (int k = 0; k < 6; k++) mv_clip_put("application/octet-stream", big, 65536);
	struct mv_mem_info m2 = mem();
	check("  put 6 times more: no memory lost", m2.sram_free, m1.sram_free);
	check("  the new one replaced the text", mv_clip_get(T, buf, sizeof buf), MV_ENOENT);
	check("an empty one: 0 bytes", mv_clip_put(T, 0, 0) == 0 && mv_clip_get(T, buf, sizeof buf) == 0, 1);

	mv_task_kill(B.t); mv_task_kill(C.t);
	quiet(80);
	say("O4TAB END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
