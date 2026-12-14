/* Н3.0 n30full: full screen windows (OS-API 80, sketch n3-audius.png E). F11 and mv_win_fullscreen there and back
 * (the place, the size, a maximised one), the top bar and the Dock under it (clicks, the wheel on the volume go to
 * the window), no drag, its own dialog over it, another program's window (Alt+Tab, mv_win_show 2) - back to the
 * window, F10 - back, then the menu; a window without MV_WIN_RESIZE (F11 is its key), a dialog (MV_EINVAL),
 * MV_WIN_FULLSCREEN in mv_win_open, mv_win_move / resize while full (where it goes back), hidden and shown again.
 * Frames: the hint (3 s), then the whole screen = the window's content (fullcheck.py). */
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
int __mv_wm_menu_open(void);
int32_t __mv_snd_start(void);
mv_err_t __mv_snd_quit(void);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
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
static void point(int x, int y, int buttons)
{
	emu("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
static void wheel(int n) { emu("EMU MOUSE 0 0 0 %d\n", n); quiet(60); }
static void keys(const char *s) { emu("EMU KEYS %s\n", s); quiet(80); }

enum { C_SHOW = 1, C_HIDE, C_RAISE, C_MOVE, C_RESIZE, C_RECT, C_FULL, C_MENU, C_DLG, C_DLG_FULL, C_DLG_CLOSE };
#define LOGN 128
struct rec { uint8_t type, button; int16_t x, y, w, h; uint16_t key; };
struct cli {
	const char *title, *pname;
	int32_t x, y, w, h;
	uint32_t flags, colour;
	volatile int ready, cmd, n;
	int32_t ca, cb;
	volatile int32_t res;
	mv_win_t *win, *dlg;
	mv_rect_t in, out;
	struct rec log[LOGN];
	mv_tid_t t;
};
static void paint(struct cli *c)
{
	mv_surface_t *s = mv_win_surface(c->win);
	mv_fill(s, 0, c->colour);
	mv_fill(s, &(mv_rect_t){ 0, 0, 15, 15 }, 0xFFC03020u);
	mv_fill(s, &(mv_rect_t){ (int16_t)(c->w - 10), (int16_t)(c->h - 10), 10, 10 }, 0xFF2060C0u);
	mv_win_update(c->win, 0);
}
static const struct mv_menu_item menu[] = {
	{ "Файл", 1, 0, 0, 0, 0, 0, 0, 0 },
	{ "Выход", 2, 0, 1, 0, 0x14, MV_MOD_CTRL, 0, 0 },
};
static int32_t client(void *arg)
{
	struct cli *c = arg;
	struct mv_win_new n = { sizeof n, c->title, c->x, c->y, c->w, c->h, c->flags, MV_FMT_RGB565, 255, 0, 0 };
	c->win = mv_win_open(&n);
	if (!c->win) { c->ready = -1; return 1; }
	mv_rect_t r;
	mv_win_rect(c->win, &r, 0);
	c->w = r.w; c->h = r.h;
	paint(c);
	c->ready = 1;
	struct mv_event e = { sizeof e };
	for (;;) {
		if (mv_event(&e, 2000) == 1 && c->n < LOGN && e.win == c->win) {
			c->log[c->n] = (struct rec){ (uint8_t)e.type, (uint8_t)e.button, (int16_t)e.x, (int16_t)e.y, (int16_t)e.w, (int16_t)e.h, (uint16_t)e.key };
			c->n++;
			if (e.type == MV_EV_RESIZE) { c->w = e.w; c->h = e.h; paint(c); }
		}
		if (!c->cmd) continue;
		switch (c->cmd) {
		case C_SHOW: c->res = mv_win_show(c->win, 2); break;
		case C_HIDE: c->res = mv_win_show(c->win, 0); break;
		case C_RAISE: c->res = mv_win_show(c->win, 2); break;
		case C_MOVE: c->res = mv_win_move(c->win, c->ca, c->cb); break;
		case C_RESIZE: c->res = mv_win_resize(c->win, c->ca, c->cb); break;
		case C_RECT: c->res = mv_win_rect(c->win, &c->in, &c->out); break;
		case C_FULL: c->res = mv_win_fullscreen(c->win, c->ca); break;
		case C_MENU: c->res = mv_win_menu(c->win, menu, 2); break;
		case C_DLG: {
			struct mv_win_new d = { sizeof d, "Открыть адрес", MV_WIN_CENTER, MV_WIN_CENTER, 300, 120, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
			c->dlg = mv_win_open(&d);
			if (c->dlg) { mv_fill(mv_win_surface(c->dlg), 0, 0xFFF7F7F7u); mv_win_update(c->dlg, 0); }
			c->res = c->dlg != 0;
			break;
		}
		case C_DLG_FULL: c->res = mv_win_fullscreen(c->dlg, 1); break;
		case C_DLG_CLOSE: mv_win_close(c->dlg); c->dlg = 0; c->res = 0; break;
		}
		c->cmd = 0;
	}
	return 0;
}
static void start(struct cli *c)
{
	struct mv_spawn sp = { sizeof sp, client, c, 0, MV_PRI_NORMAL, { 1, 0, 0 }, c->pname };
	c->t = mv_task_spawn(&sp);
	while (!c->ready) mv_sleep_us(1000);
	quiet(40);
}
static int32_t cmd(struct cli *c, int what, int32_t a, int32_t b)
{
	c->ca = a; c->cb = b; c->cmd = what;
	while (c->cmd) mv_sleep_us(1000);
	if (what != C_RECT) quiet(60);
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
/* its content and outer rectangles as wanted */
static int at(struct cli *c, int x, int y, int w, int h, int ox, int oy, int ow, int oh)
{
	cmd(c, C_RECT, 0, 0);
	mv_rect_t *i = &c->in, *o = &c->out;
	if (i->x == x && i->y == y && i->w == w && i->h == h && o->x == ox && o->y == oy && o->w == ow && o->h == oh) return 1;
	say("  at: content %d %d %d %d, outer %d %d %d %d\n", i->x, i->y, i->w, i->h, o->x, o->y, o->w, o->h);
	return 0;
}
static int full(struct cli *c) { return at(c, 0, 0, 800, 600, 0, 0, 800, 600); }
/* a RESIZE of w x h since from */
static int resized(struct cli *c, int from, int w, int h)
{
	int i = find(c, from, MV_EV_RESIZE, 300);
	if (i < 0) return 0;
	for (int j = i; j < c->n; j++) if (c->log[j].type == MV_EV_RESIZE) i = j;
	return c->log[i].w == w && c->log[i].h == h;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the snd task starts (the volume's icon)", __mv_snd_start(), 0);
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0); mv_font_open(0, 12, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	struct mv_mem_info m0 = { sizeof m0 };
	static struct cli A = { "Audius", "Audius", 100, 80, 400, 300, MV_WIN_DECOR | MV_WIN_RESIZE | MV_WIN_SHADOW, 0xFF3C5A8Cu };
	static struct cli B = { "Терминал", "Терминал", 300, 200, 300, 200, MV_WIN_DECOR | MV_WIN_RESIZE, 0xFF283038u };
	static struct cli C = { "Калькулятор", "Калькулятор", 500, 60, 200, 150, MV_WIN_DECOR, 0xFFE0E4EAu };
	start(&B);
	start(&C);
	quiet(60);
	mv_mem_info(&m0);
	start(&A);
	check("A: a window, outer 402 x 326 at 100, 80", at(&A, 101, 105, 400, 300, 100, 80, 402, 326), 1);

	/* F11: the whole screen */
	int a0 = A.n;
	keys("68 68u");
	check("F11: RESIZE 800 x 600", resized(&A, a0, 800, 600), 1);
	check("  content and outer 0, 0, 800 x 600 (no frame)", full(&A), 1);
	check("  F11 not given to it", count(&A, a0, MV_EV_KEY_DOWN), 0);
	say("EMU SHOTS 1 hint\n");
	quiet(120);
	quiet(3200);
	say("EMU SHOTS 1 full\n");
	quiet(120);
	say("FULLWIN %08lX\n", (unsigned long)A.colour);

	/* the top bar and the Dock are under it: the window's */
	a0 = A.n;
	point(400, 10, 1);
	point(400, 10, 0);
	check("a click at the top bar: the window's (BUTTON_DOWN at 400, 10), no menu", find(&A, a0, MV_EV_BUTTON_DOWN, 200) >= 0
	      && A.log[find(&A, a0, MV_EV_BUTTON_DOWN, 0)].y == 10 && __mv_wm_menu_open() == 0, 1);
	a0 = A.n;
	point(400, 580, 1);
	point(400, 580, 0);
	check("  at the Dock: the window's", find(&A, a0, MV_EV_BUTTON_DOWN, 200) >= 0 && full(&A), 1);
	a0 = A.n;
	point(690, 10, 0);
	wheel(1);
	check("  the wheel at the volume: the window's", find(&A, a0, MV_EV_WHEEL, 200) >= 0, 1);
	keys("226");
	point(300, 300, 1);
	point(200, 250, 1);
	point(200, 250, 0);
	keys("226u");
	check("  Alt + drag: it stays", full(&A), 1);

	/* its own dialog over it: still full */
	a0 = A.n;
	check("its own dialog opens", cmd(&A, C_DLG, 0, 0), 1);
	check("  A stays full, no RESIZE", full(&A) && count(&A, a0, MV_EV_RESIZE) == 0, 1);
	check("  mv_win_fullscreen of a dialog: MV_EINVAL", cmd(&A, C_DLG_FULL, 0, 0), MV_EINVAL);
	cmd(&A, C_DLG_CLOSE, 0, 0);
	quiet(60);

	/* F11 again: back where it was */
	a0 = A.n;
	keys("68 68u");
	check("F11 again: RESIZE 400 x 300, at 100, 80", resized(&A, a0, 400, 300) && at(&A, 101, 105, 400, 300, 100, 80, 402, 326), 1);

	/* maximised, full, back: maximised */
	cmd(&A, C_RECT, 0, 0);
	point(A.out.x + A.out.w - 1 - DECO_TB - DECO_TB / 2, A.out.y + 10, 1);
	point(A.out.x + A.out.w - 1 - DECO_TB - DECO_TB / 2, A.out.y + 10, 0);
	check("maximised (798 x 510 at 0, 24)", at(&A, 1, 49, 798, 510, 0, 24, 800, 536), 1);
	check("  mv_win_fullscreen(1)", cmd(&A, C_FULL, 1, 0), 0);
	check("  full", full(&A), 1);
	check("  mv_win_fullscreen(1) again: 0", cmd(&A, C_FULL, 1, 0), 0);
	check("  mv_win_fullscreen(0): maximised again", cmd(&A, C_FULL, 0, 0) == 0 && at(&A, 1, 49, 798, 510, 0, 24, 800, 536), 1);
	point(A.out.x + 800 - 1 - DECO_TB - DECO_TB / 2, 34, 1);
	point(A.out.x + 800 - 1 - DECO_TB - DECO_TB / 2, 34, 0);
	check("  and back from the maximised", at(&A, 101, 105, 400, 300, 100, 80, 402, 326), 1);

	/* under another program's window: mv_win_fullscreen raises it, focuses it */
	cmd(&B, C_RAISE, 0, 0);
	a0 = A.n;
	int b0 = B.n;
	check("A under B: mv_win_fullscreen(1)", cmd(&A, C_FULL, 1, 0), 0);
	check("  A focused (FOCUS_IN, B FOCUS_OUT) before any click", find(&A, a0, MV_EV_FOCUS_IN, 200) >= 0 && find(&B, b0, MV_EV_FOCUS_OUT, 200) >= 0, 1);
	point(450, 300, 1);
	point(450, 300, 0);
	check("  over B: a click at B's place is A's", find(&A, a0, MV_EV_BUTTON_DOWN, 200) >= 0 && count(&B, b0, MV_EV_BUTTON_DOWN) == 0, 1);
	cmd(&A, C_FULL, 0, 0);

	/* another program's window: back to the window */
	cmd(&A, C_FULL, 1, 0);
	a0 = A.n;
	cmd(&B, C_RAISE, 0, 0);
	check("B raised (another program): A back, RESIZE 400 x 300", resized(&A, a0, 400, 300) && at(&A, 101, 105, 400, 300, 100, 80, 402, 326), 1);
	cmd(&A, C_RAISE, 0, 0);
	cmd(&A, C_FULL, 1, 0);
	a0 = A.n;
	keys("226 43 43u 226u");
	quiet(100);
	check("Alt+Tab to B: A back", resized(&A, a0, 400, 300) && at(&A, 101, 105, 400, 300, 100, 80, 402, 326), 1);

	/* F10: back, then the menu */
	cmd(&A, C_RAISE, 0, 0);
	cmd(&A, C_MENU, 0, 0);
	cmd(&A, C_FULL, 1, 0);
	keys("67 67u");
	check("F10: A back to the window, the menu open", at(&A, 101, 105, 400, 300, 100, 80, 402, 326) && __mv_wm_menu_open() == 1, 1);
	keys("41 41u");

	/* move / resize while full: where it goes back */
	cmd(&A, C_FULL, 1, 0);
	a0 = A.n;
	check("mv_win_move while full: 0", cmd(&A, C_MOVE, 60, 70), 0);
	check("mv_win_resize while full: 0, no RESIZE", cmd(&A, C_RESIZE, 360, 240) == 0 && count(&A, a0, MV_EV_RESIZE) == 0 && full(&A), 1);
	cmd(&A, C_HIDE, 0, 0);
	cmd(&A, C_SHOW, 0, 0);
	check("  hidden, shown: still full", full(&A), 1);
	keys("68 68u");
	check("  F11: back at 60, 70 with 360 x 240", at(&A, 61, 95, 360, 240, 60, 70, 362, 266), 1);

	/* a window without MV_WIN_RESIZE: F11 is its own */
	int c0 = C.n;
	cmd(&C, C_RAISE, 0, 0);
	keys("68 68u");
	int k = find(&C, c0, MV_EV_KEY_DOWN, 200);
	check("C (no MV_WIN_RESIZE): F11 its KEY_DOWN, no RESIZE", k >= 0 && C.log[k].key == 68 && count(&C, c0, MV_EV_RESIZE) == 0, 1);

	/* opened full */
	static struct cli D = { "Видео", "Видео", 50, 50, 300, 200, MV_WIN_DECOR | MV_WIN_RESIZE | MV_WIN_FULLSCREEN, 0xFF205020u };
	start(&D);
	check("MV_WIN_FULLSCREEN in mv_win_open: full at once", full(&D), 1);
	int d0 = D.n;
	keys("68 68u");
	check("  F11: to its x, y, w, h (50, 50, 300 x 200)", resized(&D, d0, 300, 200) && at(&D, 51, 75, 300, 200, 50, 50, 302, 226), 1);

	mv_task_kill(D.t);
	mv_task_kill(A.t);
	while (__mv_alive(A.t) || __mv_alive(D.t)) quiet(1);
	quiet(3300);                    /* D's hint (opened full) gone too */
	struct mv_mem_info m1 = { sizeof m1 };
	mv_mem_info(&m1);
	check("A and D gone: their video memory back", m1.vram_free, m0.vram_free);
	__mv_wm_quit(0);
	mv_task_kill(B.t); mv_task_kill(C.t);
	say("N30FULL END %d WRONG\n", bad);
	__mv_snd_quit();
	__mv_fs_quit();
	quiet(60);
	return bad;
}
