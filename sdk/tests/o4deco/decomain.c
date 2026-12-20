/* О4.7 o4deco: frames and title bars of the windows (MV_WIN_DECOR, style B: docs/sketches/o4-frame.png).
 * The program draws a view of the content; the server the border, the title bar and its buttons. Here:
 * the view (size, stride, clipping, its free), the coordinates (events in the content, positions outer,
 * sizes of the content), the focus' colours (read from the window's memory), dragging by the title (y
 * kept >= 0, also in VBL: "DECOGLIDE", decocheck.py), resizing by the edges and corners (one RESIZE on
 * the release, the cursor shapes), the buttons (lit, CLOSE on a release on it), a hidden window, owners
 * killed in the middle, no memory lost. Then a frame: decocheck.py draws it again from frame.h and the
 * committed fonts ("DECOWIN" lines, bottom first), pixel by pixel. */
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
extern uint32_t __mv_wm_font_us;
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
static uint16_t rgb565(uint32_t c) { return (uint16_t)(((c >> 19) & 31) << 11 | ((c >> 10) & 63) << 5 | ((c >> 3) & 31)); }
static uint32_t cur_shape(void) { uint32_t c = K_PUB->input->cur; return c & 0x80000000u ? c & 15 : 99; }

/* the pointer to (x, y) with the buttons, then a little time for wm */
static void point(int x, int y, int buttons)
{
	emu("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}

/* ---------------------------------------------------------------- clients: one window each, events logged */
enum { C_HIDE = 1, C_SHOW, C_RAISE, C_MOVE, C_RESIZE, C_RECT, C_PX, C_FREE };   /* in the client's process (its windows) */
#define LOGN 96
struct rec { uint8_t type, button; int16_t x, y, w, h; };
struct cli {
	const char *title;
	int32_t x, y, w, h;
	uint32_t flags, colour;
	volatile int ready, cmd, n;
	int32_t ca, cb;
	volatile int32_t res;
	mv_win_t *win;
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
			c->log[c->n] = (struct rec){ (uint8_t)e.type, (uint8_t)e.button, (int16_t)e.x, (int16_t)e.y, (int16_t)e.w, (int16_t)e.h };
			c->n++;
			if (e.type == MV_EV_RESIZE) { c->w = e.w; c->h = e.h; paint(c); }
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
		}
		c->cmd = 0;
	}
	return 0;
}
static void start(struct cli *c)
{
	struct mv_spawn sp = { sizeof sp, client, c, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "client" };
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
static uint16_t outer_px(struct cli *c, int x, int y) { return (uint16_t)cmd(c, C_PX, x, y); }
static int find(struct cli *c, int from, int type, int ms)
{
	for (int t = 0;; t++) {
		for (int i = from; i < c->n; i++) if (c->log[i].type == type) return i;
		if (t >= ms) return -1;
		mv_sleep_us(1000);
	}
}
static int bar_plain(struct cli *c, int32_t x)
{
	uint16_t bar = outer_px(c, 5, 5);
	for (int y = 3; y < DECO_TB; y += 2)   /* every other pixel: the glyph's strokes are 2 wide */
		for (int k = 2; k < DECO_TB - 1; k += 2) if (outer_px(c, x + k, y) != bar) return 0;
	return 1;
}
static int count(struct cli *c, int from, int type)
{
	int k = 0;
	for (int i = from; i < c->n; i++) k += c->log[i].type == type;
	return k;
}
#define BW 282                          /* B outer width: its title (63 bytes) cut to fit */
static void rects(struct cli *c, mv_rect_t *in, mv_rect_t *out)
{
	cmd(c, C_RECT, 0, 0);
	if (in) *in = c->in;
	if (out) *out = c->out;
}

static int32_t button_x(struct cli *c, int k)   /* screen x of button k's middle */
{
	mv_rect_t o;
	rects(c, 0, &o);
	int at = 3 - k;                         /* from the right; О26: of one size: no maximise, minimise in its place */
	if (!k && !(c->flags & (MV_WIN_RESIZE | MV_WIN_DIALOG))) at = 2;
	return o.x + o.w - 1 - at * DECO_TB + DECO_TB / 2;
}

#define GW_ 202                         /* the dialog's outer width */
/* the title bar's cell at x (outer) all of the bar's colour: no glyph there */
static int bar_plain(struct cli *c, int32_t x);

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

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the wm task starts (no fs yet)", __mv_wm_start(), 0);
	quiet(40);

	/* no disk: a frame without its title, no failure */
	static struct cli N = { "Без диска", 200, 200, 200, 100, MV_WIN_DECOR, 0xFFE0E0E0u };
	start(&N);
	check("no fonts yet: a decorated window opens", N.ready, 1);
	check("  its title bar drawn (focused colour)", outer_px(&N, 5, 5), rgb565(DECO_BAR));
	check("  no title text: the bar's colour where it would be", outer_px(&N, 14, 14), rgb565(DECO_BAR));
	mv_task_kill(N.t);
	while (__mv_alive(N.t)) quiet(1);
	struct mv_win_new bn = { sizeof bn, "clut", 10, 10, 50, 50, MV_WIN_DECOR, MV_FMT_CLUT8, 255, 0, 0 };
	check("MV_WIN_DECOR on CLUT8: refused", (long)mv_win_open(&bn), 0);
	bn.format = MV_FMT_ARGB4444;
	check("MV_WIN_DECOR on ARGB4444: refused", (long)mv_win_open(&bn), 0);

	check("the fs task starts", __mv_fs_start(), 0);
	quiet(40);

	/* the view */
	static struct cli C = { "", 640, 40, 120, 80, 0, 0xFFC8E0D0u };
	static struct cli G = { "Вопрос", 560, 470, 200, 80, MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_RESIZE, 0xFFE8E8F0u };
	static struct cli A = { "Документы", 40, 60, 300, 180, MV_WIN_DECOR | MV_WIN_RESIZE, 0xFFF7F7F7u };
	static struct cli B = { "Терминал: очень длинный заголовок, который не помещается в строку окна", 300, 200, 280, 200,
	                        MV_WIN_DECOR, 0xFF283038u };
	start(&C);
	start(&A);
	start(&B);
	for (int k = 0; k < 1500 && !__mv_wm_font_us; k++) quiet(1);   /* the bars drawn without text before fs: again within a second */
	say("cost: the title font loaded by wm (it waits meanwhile): %lu ms\n", (unsigned long)(__mv_wm_font_us / 1000));
	check("the title font loaded", __mv_wm_font_us != 0, 1);
	quiet(60);
	struct mv_surface_info si = { sizeof si };
	mv_surface_info(A.s, &si);
	check("A's surface: the content's width", si.w, 300);
	check("  its height", si.h, 180);
	check("  the stride of the outer surface (302 pixels, rows of 8 bytes)", si.stride, 608);
	mv_rect_t in, out;
	rects(&A, &in, &out);
	check("mv_win_rect: the content at (41, 85)", in.x == 41 && in.y == 85 && in.w == 300 && in.h == 180, 1);
	check("  the outer rectangle (40, 60) 302 x 206", out.x == 40 && out.y == 60 && out.w == 302 && out.h == 206, 1);
	cmd(&A, C_FREE, 0, 0);
	check("mv_surface_free on the view by the program: nothing", outer_px(&A, 5, 5), rgb565(DECO_BAR_OFF));
	check("A unfocused: grey bar", outer_px(&A, 5, 5), rgb565(DECO_BAR_OFF));
	check("  grey border", outer_px(&A, 0, 0), rgb565(DECO_BORDER_OFF));
	check("  the drawing clipped to the content: the bar under the red square", outer_px(&A, 1, DECO_TB), rgb565(DECO_BAR_OFF));
	check("  the border under the blue one", outer_px(&A, 301, 205), rgb565(DECO_BORDER_OFF));
	check("B focused: blue bar", outer_px(&B, 5, 5), rgb565(DECO_BAR));
	check("  its border", outer_px(&B, 0, 0), rgb565(DECO_BORDER));

	/* events in the content */
	int a0 = A.n;
	point(41 + 10, 85 + 5, 0);
	int j, i = find(&A, a0, MV_EV_MOUSE_MOVE, 300);
	check("the pointer in A's content: MOUSE_MOVE at (10, 5)", i >= 0 && A.log[i].x == 10 && A.log[i].y == 5, 1);
	a0 = A.n;
	point(100, 70, 0);
	check("over its title: LEAVE, no MOUSE_MOVE", find(&A, a0, MV_EV_LEAVE, 300) >= 0 && count(&A, a0, MV_EV_MOUSE_MOVE) == 0, 1);

	/* dragging by the title: y kept >= 0 */
	a0 = A.n;
	point(100, 70, 1);
	check("a press on A's title: A focused (blue bar)", outer_px(&A, 5, 5), rgb565(DECO_BAR));
	check("  B's bar grey", outer_px(&B, 5, 5), rgb565(DECO_BAR_OFF));
	check("  A no BUTTON_DOWN (the frame is the server's)", count(&A, a0, MV_EV_BUTTON_DOWN), 0);
	check("  the cursor MOVE", cur_shape(), MV_CURSOR_MOVE);
	point(130, 2, 1);
	point(130, 2, 0);
	i = find(&A, a0, MV_EV_MOVE, 300);
	check("released above the screen: MOVE to (70, 0), not (70, -8)", i >= 0 && A.log[i].x == 70 && A.log[i].y == 0, 1);
	rects(&A, &in, &out);
	check("  mv_win_rect says so", out.x == 70 && out.y == 0, 1);
	a0 = A.n;
	point(140, 12, 1);
	point(140, 12, 0);
	check("a click on the title without motion: no MOVE", find(&A, a0, MV_EV_MOVE, 100), -1);
	/* the same in VBL: a frame at a time (decocheck.py: no layer above y 0) */
	point(150, 10, 1);
	say("DECOGLIDE 20\n");
	emu("EMU GLIDE 20 0 -2 1\n");
	quiet(20 * 17 + 120);
	point(150, 0, 0);
	rects(&A, &in, &out);
	check("dragged up by the title a frame at a time: still at y 0", out.y, 0);
	/* Alt: no limit */
	a0 = A.n;
	emu("EMU KEYS 226\n");
	quiet(30);
	point(150, 40, 1);
	point(150, 20, 1);
	point(150, 20, 0);
	emu("EMU KEYS 226u\n");
	quiet(30);
	i = find(&A, a0, MV_EV_MOVE, 300);
	check("Alt + drag in the content: no limit (y -20)", i >= 0 ? A.log[i].y : -999, -20);
	cmd(&A, C_MOVE, 40, 60);
	rects(&A, &in, &out);
	check("mv_win_move: the outer corner (40, 60)", out.x == 40 && out.y == 60, 1);

	/* maximise (the field: the whole screen without the desktop), again: back; a double click on the title the same */
	a0 = A.n;
	point(button_x(&A, 1), 70, 1);
	point(button_x(&A, 1), 70, 0);
	i = find(&A, a0, MV_EV_RESIZE, 300);
	j = find(&A, a0, MV_EV_MOVE, 300);
	check("maximise: RESIZE 798 x 574, MOVE (0, 0)", i >= 0 && j >= 0 && A.log[i].w == 798 && A.log[i].h == 574 && A.log[j].x == 0 && A.log[j].y == 0, 1);
	a0 = A.n;
	point(button_x(&A, 1), 10, 1);
	point(button_x(&A, 1), 10, 0);
	i = find(&A, a0, MV_EV_RESIZE, 300);
	rects(&A, &in, &out);
	check("  again: back to 300 x 180 at (40, 60)", i >= 0 && A.log[i].w == 300 && out.x == 40 && out.y == 60, 1);
	a0 = A.n;
	point(150, 70, 1);
	point(150, 70, 0);
	point(151, 71, 1);
	point(151, 71, 0);
	i = find(&A, a0, MV_EV_RESIZE, 300);
	check("a double click on the title: maximised", i >= 0 ? A.log[i].w : -1, 798);
	a0 = A.n;
	point(150, 10, 1);
	point(150, 10, 0);
	quiet(450);
	point(150, 10, 1);
	point(150, 10, 0);
	check("  two clicks 450 ms apart: not a double click", count(&A, a0, MV_EV_RESIZE), 0);
	point(152, 11, 1);
	point(152, 11, 0);
	i = find(&A, a0, MV_EV_RESIZE, 300);
	rects(&A, &in, &out);
	check("  a double click again: back", i >= 0 && A.log[i].w == 300 && out.x == 40 && out.y == 60, 1);
	/* dragged down by the title: all of it stays on the screen (the field) */
	a0 = A.n;
	point(150, 70, 1);
	point(150, 590, 1);
	point(150, 590, 0);
	rects(&A, &in, &out);
	check("dragged down by the title: its bottom at the field's (y 394)", out.y, 600 - 206);
	cmd(&A, C_MOVE, 40, 60);

	/* resizing: the corner, an edge, the limits */
	a0 = A.n;
	point(341 + 2, 265 + 2, 0);
	check("2 pixels outside the bottom-right corner: SIZE_D1", cur_shape(), MV_CURSOR_SIZE_D1);
	point(341 + 2, 265 + 2, 1);
	point(383, 297, 1);                     /* the edges follow the pointer: + 40, + 30 */
	check("  while resizing: no event yet", count(&A, a0, MV_EV_RESIZE), 0);
	point(383, 297, 0);
	i = find(&A, a0, MV_EV_RESIZE, 300);
	quiet(40);
	check("released: one RESIZE 340 x 210", i >= 0 && A.log[i].w == 340 && A.log[i].h == 210 && count(&A, a0, MV_EV_RESIZE) == 1, 1);
	check("  no MOVE (the corner opposite stays)", count(&A, a0, MV_EV_MOVE), 0);
	rects(&A, &in, &out);
	check("  the content 340 x 210, the outer 342 x 236", in.w == 340 && in.h == 210 && out.w == 342 && out.h == 236, 1);
	a0 = A.n;
	point(39, 150, 0);
	check("left of the left edge: SIZE_H", cur_shape(), MV_CURSOR_SIZE_H);
	point(39, 150, 1);
	point(19, 150, 0);
	i = find(&A, a0, MV_EV_RESIZE, 300);
	j = find(&A, a0, MV_EV_MOVE, 300);
	check("the left edge 20 out: RESIZE 360 x 210, MOVE (20, 60)", i >= 0 && j >= 0 && A.log[i].w == 360 && A.log[j].x == 20 && A.log[j].y == 60, 1);
	point(20 + 362, 59, 0);
	check("above the top-right corner: SIZE_D2", cur_shape(), MV_CURSOR_SIZE_D2);
	point(200, 60 + 236, 0);
	check("on the bottom edge: SIZE_V", cur_shape(), MV_CURSOR_SIZE_V);
	a0 = A.n;
	point(200, 60 + 236, 1);
	point(200, 10, 0);
	i = find(&A, a0, MV_EV_RESIZE, 300);
	check("the bottom edge far up: kept at the least height (16)", i >= 0 ? A.log[i].h : -1, 16);
	a0 = A.n;
	check("mv_win_resize 300 x 180", cmd(&A, C_RESIZE, 300, 180), 0);
	i = find(&A, a0, MV_EV_RESIZE, 300);
	check("  RESIZE 300 x 180", i >= 0 && A.log[i].w == 300 && A.log[i].h == 180, 1);
	cmd(&A, C_MOVE, 40, 60);
	point(40 + 302 + 5, 60 + 206 + 5, 0);  /* О4.8: the zone wider (the board: a corner too hard to catch) */
	check("5 pixels outside the bottom-right corner: SIZE_D1", cur_shape(), MV_CURSOR_SIZE_D1);
	point(40 + 302 - 6, 60 + 206 - 6, 0);   /* О5: no grip inside, the content is the program's */
	check("6 pixels inside the bottom-right corner: not a size shape", cur_shape() != MV_CURSOR_SIZE_D1 && cur_shape() != MV_CURSOR_SIZE_V, 1);
	a0 = A.n;
	point(40 + 302 - 6, 60 + 206 - 6, 1);
	point(40 + 302 - 6, 60 + 206 - 6, 0);
	check("  pressed there: the press to the program, no RESIZE", find(&A, a0, MV_EV_BUTTON_DOWN, 300) >= 0 && count(&A, a0, MV_EV_RESIZE) == 0, 1);
	static struct cli F = { "Без изменения размера", 460, 380, 200, 100, MV_WIN_DECOR, 0xFFE0E0E0u };
	start(&F);
	point(460 + 202 + 1, 420, 0);
	check("a window not resizable: no size shape beside its edge", cur_shape(), MV_CURSOR_ARROW);
	mv_task_kill(F.t);
	while (__mv_alive(F.t)) quiet(1);

	/* the buttons */
	int b0 = B.n;
	cmd(&B, C_RAISE, 0, 0);
	int bx = button_x(&B, 2);
	point(bx, 210, 0);
	check("the pointer on B's close button: lit red", outer_px(&B, BW - 1 - DECO_TB + 2, 3), rgb565(DECO_CLOSE_HOVER));
	check("  minimise not lit", outer_px(&B, BW - 1 - 2 * DECO_TB + 2, 3), rgb565(DECO_BAR));
	point(bx, 210, 1);
	point(bx, 210, 0);
	check("pressed and released on it: CLOSE", find(&B, b0, MV_EV_CLOSE, 300) >= 0, 1);
	b0 = B.n;
	point(bx, 210, 1);
	check("  pressed: still lit", outer_px(&B, BW - 1 - DECO_TB + 2, 3), rgb565(DECO_CLOSE_HOVER));
	point(bx - 60, 210, 1);
	check("  moved off: not lit", outer_px(&B, BW - 1 - DECO_TB + 2, 3), rgb565(DECO_BAR));
	point(bx - 60, 210, 0);
	check("  released off it: no CLOSE", find(&B, b0, MV_EV_CLOSE, 100), -1);
	point(button_x(&B, 0), 210, 1);
	point(button_x(&B, 0), 210, 0);
	check("О26: of one size: no third button (the title's colour, not lit)", (point(out.x + BW - 1 - 3 * DECO_TB + 12, 210, 0), outer_px(&B, BW - 1 - 3 * DECO_TB + 2, 3)), rgb565(DECO_BAR));
	point(button_x(&B, 0), 210, 0);
	check("  minimise beside close: lit", outer_px(&B, BW - 1 - 2 * DECO_TB + 2, 3), rgb565(DECO_HOVER));
	point(620, 30, 0);
	rects(&B, &in, &out);
	check("minimise: nothing without the desktop; never maximised", count(&B, b0, MV_EV_CLOSE) + count(&B, b0, MV_EV_RESIZE) + (out.w != BW), 0);

	/* hidden while focused, shown without the focus: grey */
	cmd(&B, C_HIDE, 0, 0);
	cmd(&B, C_SHOW, 0, 0);
	check("B hidden while focused, shown again: its bar grey", outer_px(&B, 5, 5), rgb565(DECO_BAR_OFF));
	check("  A has the focus: blue", outer_px(&A, 5, 5), rgb565(DECO_BAR));

	/* owners killed in the middle of a resize, of a button press */
	for (int k = 0; k < 2; k++) {
		static struct cli E = { "Жертва", 500, 380, 200, 100, MV_WIN_DECOR | MV_WIN_RESIZE, 0xFFE0E0E0u };
		E.ready = 0; E.n = 0; E.w = 200; E.h = 100;
		start(&E);
		if (!k) point(500 + 202, 430, 1); else point(button_x(&E, 2), 390, 1);
		point(k ? button_x(&E, 2) : 720, k ? 390 : 430, 1);
		mv_task_kill(E.t);
		while (__mv_alive(E.t)) quiet(1);
		quiet(40);
		if (!k) check("killed while resized: the arrow before the release (no resize left)", cur_shape(), MV_CURSOR_ARROW);
		point(600, 560, 0);
		check(k ? "killed with its close button pressed: wm answers" : "killed while resized: wm answers", cmd(&C, C_MOVE, 640, 40), 0);
	}
	check("  the cursor the arrow again", cur_shape(), MV_CURSOR_ARROW);

	/* no memory lost: open, resize, close */
	quiet(60);
	struct mv_mem_info m0 = mem();
	for (int k = 0; k < 10; k++) {
		struct mv_win_new nw = { sizeof nw, "Окно", 100 + k * 10, 100, 200, 100, MV_WIN_DECOR | MV_WIN_RESIZE, MV_FMT_RGB565, 255, 0, 0 };
		mv_win_t *w = mv_win_open(&nw);
		mv_win_resize(w, 260, 140);
		mv_win_close(w);
	}
	quiet(80);
	struct mv_mem_info m1 = mem();
	check("10 times open, resize, close: the memory back", m0.sram_free == m1.sram_free && m0.vram_free == m1.vram_free, 1);
	say("memory: sram %ld, vram %ld bytes\n", (long)(m0.sram_free - m1.sram_free), (long)(m0.vram_free - m1.vram_free));

	/* a dialog (MV_WIN_DIALOG, correction 53): only "close"; never maximised (resizable all the same), nor minimised */
	start(&G);
	{
		int g0 = G.n;
		mv_rect_t gi, go;
		point(button_x(&G, 1), 480, 0);
		check("a dialog: no maximise button (its place not lit)", outer_px(&G, GW_ - 1 - 2 * DECO_TB + 2, 3), rgb565(DECO_BAR));
		check("  no minimise glyph: the bar's colour across its cell", bar_plain(&G, GW_ - 1 - 3 * DECO_TB), 1);
		point(button_x(&G, 1), 480, 1);
		point(button_x(&G, 1), 480, 0);
		point(button_x(&G, 0), 480, 1);
		point(button_x(&G, 0), 480, 0);
		point(620, 480, 1);
		point(620, 480, 0);
		point(621, 481, 1);
		point(621, 481, 0);
		rects(&G, &gi, &go);
		check("  presses where they were, a double click on the title: no RESIZE, no CLOSE, in place",
		      count(&G, g0, MV_EV_RESIZE) + count(&G, g0, MV_EV_CLOSE) + (go.w != 202) + (go.x != 560), 0);
		point(button_x(&G, 2), 480, 0);
		check("  its close button lit red", outer_px(&G, GW_ - 1 - DECO_TB + 2, 3), rgb565(DECO_CLOSE_HOVER));
		point(button_x(&G, 2), 480, 1);
		point(button_x(&G, 2), 480, 0);
		check("  pressed: CLOSE", find(&G, g0, MV_EV_CLOSE, 300) >= 0, 1);
		point(600, 560, 0);
	}

	/* the frame: G, C, A, B bottom first; B focused, its close button lit */
	cmd(&G, C_RAISE, 0, 0);
	cmd(&C, C_RAISE, 0, 0);
	cmd(&A, C_RAISE, 0, 0);
	cmd(&B, C_RAISE, 0, 0);
	__mv_wm_no_cursor = 1;
	point(button_x(&B, 2), 210, 0);
	quiet(60);
	say("DECODESK FF203040\n");
	win_line(&G, 0, 0);
	win_line(&C, 0, 0);
	win_line(&A, 0, 0);
	win_line(&B, 1, 3);
	say("EMU SHOTS 1 deco\n");
	quiet(100);

	say("O4DECO END %d WRONG\n", bad);
	__mv_wm_quit(0);
	mv_task_kill(A.t); mv_task_kill(B.t); mv_task_kill(C.t); mv_task_kill(G.t);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
