/* О4.7 o4desk: the desktop (sketches o4-desk.png B, o4-dock.png A; OS-API 49): the background, the top bar
 * (the focused program's name, the layout, the clock), the volume's icon, the Dock (a program each, the
 * minimised windows, the trash), the windows' field between the bar and the Dock (centring, maximising,
 * dragging by the title, also in VBL: "DECOGLIDE n lo hi"), minimise and restore (no layer: still
 * minimised), clicks on the bar and the Dock (the focus stays). Then a frame: deskcheck.py draws it again
 * from desk.h, frame.h and the committed fonts by the blitter's formulas (docs/HW.md), pixel by pixel. */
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
extern uint32_t __mv_wm_font_us, __mv_wm_desk_us, __mv_wm_bake_us;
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
enum { C_HIDE = 1, C_SHOW, C_RAISE, C_MOVE, C_RESIZE, C_RECT, C_PX, C_FREE };   /* in the client's process (its windows) */
#define LOGN 96
struct rec { uint8_t type, button; int16_t x, y, w, h; };
struct cli {
	const char *title, *pname;      /* the window's title, the process's name (the Dock, the top bar) */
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

static int32_t button_x(struct cli *c, int k)   /* screen x of button k's middle */
{
	mv_rect_t o;
	rects(c, 0, &o);
	int at = !k && !(c->flags & MV_WIN_RESIZE) ? 2 : 3 - k;   /* О26: of one size: no maximise, minimise in its place */
	return o.x + o.w - 1 - at * DECO_TB + DECO_TB / 2;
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
static void point(int x, int y, int buttons);
/* shown: the pointer on its content gets it a MOUSE_MOVE (then the pointer to an empty place of the desktop) */
static int shown(struct cli *c)
{
	mv_rect_t in;
	rects(c, &in, 0);
	int n0 = c->n;
	point(in.x + in.w / 2, in.y + in.h / 2, 0);
	int r = find(c, n0, MV_EV_MOUSE_MOVE, 100) >= 0;
	point(795, 300, 0);
	return r;
}
#define DOCK_Y 564                       /* О4.8: 32 high, icons 24 (o4-dock-small.png A) */
static int32_t dock_item_x(int k, int napps)   /* the middle of program k's Dock icon (OS-API 49, correction 54) */
{
	int32_t n = napps + 1, w = 8 + 32 * n + 8 + 8, x0 = (800 - w) / 2;   /* О6.1: margins 8, an 8 gap with the line */
	return x0 + 8 + 32 * k + 16;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	int64_t t = mv_clock() % 86400;
	__mv_wm_clock_delta = (int32_t)(12 * 3600 + 45 * 60 + 2 - t);   /* 12:45 on the frame */
	/* the desktop's fonts in the cache first (the system's for good: not the desktop's memory) */
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0); mv_font_open(0, 12, MV_FONT_BOLD);
	struct mv_mem_info a = mem();
	check("the desktop on", __mv_wm_desktop(1), 0);
	struct mv_mem_info on = mem();
	check("  off", __mv_wm_desktop(0), 0);
	quiet(80);
	struct mv_mem_info b = mem();
	check("  its video memory back", b.vram_free, a.vram_free);
	say("memory: the desktop on takes %ld KB of video memory\n", (long)(a.vram_free - on.vram_free) / 1024);
	uint32_t t0 = (uint32_t)mv_time_us();
	check("the desktop on again", __mv_wm_desktop(1), 0);
	say("cost: the desktop turned on (the fonts loaded, all drawn): %lu ms\n", (unsigned long)(((uint32_t)mv_time_us() - t0) / 1000));
	struct mv_screen_info si = { sizeof si };
	mv_screen_info(&si);
	check("mv_screen_info: the work area 800 x 536 under the top bar", si.work.x == 0 && si.work.y == 24 && si.work.w == 800 && si.work.h == 536, 1);

	/* windows of three programs; one centred in the field */
	static struct cli A = { "Документы — отчёт", "Документы", 40, 60, 340, 200, MV_WIN_DECOR | MV_WIN_RESIZE, 0xFFF7F7F7u };
	static struct cli B = { "Терминал", "Терминал", MV_WIN_CENTER, MV_WIN_CENTER, 380, 240, MV_WIN_DECOR | MV_WIN_RESIZE, 0xFF283038u };
	static struct cli C = { "Калькулятор", "Калькулятор", 560, 300, 200, 150, MV_WIN_DECOR, 0xFFE0E4EAu };
	start(&A);
	start(&C);
	start(&B);
	mv_rect_t in, out;
	rects(&B, &in, &out);
	check("MV_WIN_CENTER: in the middle of the field (y 24 + (536 - 266) / 2)", out.x == (800 - 382) / 2 && out.y == 24 + (536 - 266) / 2, 1);

	/* maximise: the field */
	int b0 = B.n;
	point(button_x(&B, 1), out.y + 10, 1);
	point(button_x(&B, 1), out.y + 10, 0);
	int i = find(&B, b0, MV_EV_RESIZE, 300), j = find(&B, b0, MV_EV_MOVE, 300);
	check("maximised: RESIZE 798 x 510, MOVE (0, 24)", i >= 0 && j >= 0 && B.log[i].w == 798 && B.log[i].h == 510 && B.log[j].x == 0 && B.log[j].y == 24, 1);
	b0 = B.n;
	point(button_x(&B, 1), 34, 1);
	point(button_x(&B, 1), 34, 0);
	rects(&B, &in, &out);
	check("  back", find(&B, b0, MV_EV_RESIZE, 300) >= 0 && out.x == (800 - 382) / 2 && in.w == 380, 1);

	/* dragged by the title: kept in the field, also in VBL */
	int a0 = A.n;
	point(100, 70, 1);
	point(100, 30, 1);
	point(100, 30, 0);
	rects(&A, &in, &out);
	check("A dragged up by the title: its top at the field's (24)", out.y, 24);
	point(100, 34, 1);
	point(100, 590, 1);
	point(100, 590, 0);
	rects(&A, &in, &out);
	check("  down: its bottom at the screen's (600 - 226)", out.y, 600 - 226);
	point(100, out.y + 10, 1);
	say("DECOGLIDE 25 24 %d\n", 600 - 226);
	emu("EMU GLIDE 25 0 -20 1\n");
	quiet(25 * 17 + 120);
	point(100, 0, 0);
	rects(&A, &in, &out);
	check("  a frame at a time up: at 24", out.y, 24);
	point(100, 34, 1);
	say("DECOGLIDE 25 24 %d\n", 600 - 226);
	emu("EMU GLIDE 25 0 20 1\n");
	quiet(25 * 17 + 120);
	point(100, 599, 0);
	rects(&A, &in, &out);
	check("  a frame at a time down: its bottom at 600", out.y, 600 - 226);
	cmd(&A, C_MOVE, 40, 60);
	(void)a0;

	/* the top bar and the Dock are the server's: the focus stays */
	b0 = B.n;
	cmd(&B, C_RAISE, 0, 0);
	b0 = B.n;
	point(400, 10, 1);
	point(400, 10, 0);
	point(dock_item_x(3, 3) - 15, 580, 1);   /* on the Dock's line between the programs and the trash */
	point(dock_item_x(3, 3) - 15, 580, 0);
	check("clicks on the top bar, on the Dock (no item): B keeps the focus", count(&B, b0, MV_EV_FOCUS_OUT), 0);

	/* minimise C; back from the Dock; again */
	int c0 = C.n;
	rects(&C, &in, &out);
	point(button_x(&C, 0), out.y + 10, 1);
	point(button_x(&C, 0), out.y + 10, 0);
	quiet(40);
	check("C minimised (the press focused it): FOCUS_OUT, not shown", find(&C, c0, MV_EV_FOCUS_OUT, 300) >= 0 && !shown(&C), 1);
	c0 = C.n;
	point(dock_item_x(1, 3), DOCK_Y + 16, 1);    /* A, C, B: in the order their first windows came */
	point(dock_item_x(1, 3), DOCK_Y + 16, 0);
	check("  its program's icon in the Dock clicked (correction 54): back, focused", find(&C, c0, MV_EV_FOCUS_IN, 300) >= 0 && shown(&C), 1);
	a0 = A.n;
	point(dock_item_x(0, 3), DOCK_Y + 16, 1);
	point(dock_item_x(0, 3), DOCK_Y + 16, 0);
	check("A's program in the Dock clicked: A focused", find(&A, a0, MV_EV_FOCUS_IN, 300) >= 0, 1);
	c0 = C.n;
	check("mv_win_show(C, 0) of a shown one, then minimised by the user", cmd(&C, C_HIDE, 0, 0), 0);
	cmd(&C, C_SHOW, 0, 0);
	rects(&C, &in, &out);
	point(button_x(&C, 0), out.y + 10, 1);
	point(button_x(&C, 0), out.y + 10, 0);
	quiet(40);
	check("  minimised again", shown(&C), 0);

	/* no layer for a minimised window that needs one: it stays minimised */
	static struct cli L = { "Слой", "Слой", 100, 300, 160, 100, MV_WIN_DECOR | MV_WIN_LAYER, 0xFF406080u };
	start(&L);
	rects(&L, &in, &out);
	point(button_x(&L, 0), out.y + 10, 1);
	point(button_x(&L, 0), out.y + 10, 0);
	quiet(40);
	mv_win_t *lw[6];
	int nl = 0;
	for (int k = 0; k < 6; k++) {
		struct mv_win_new n = { sizeof n, "x", 10 + k * 8, 400, 40, 30, MV_WIN_LAYER | MV_WIN_NOFOCUS, MV_FMT_RGB565, 255, 0, 0 };
		lw[k] = mv_win_open(&n);
		nl += lw[k] != 0;
	}
	check("6 windows on layers (no focus: no Dock icon)", nl, 6);
	int l0 = L.n;
	point(dock_item_x(3, 4), DOCK_Y + 16, 1);
	point(dock_item_x(3, 4), DOCK_Y + 16, 0);
	check("  the layered minimised one clicked: no layer, still minimised", find(&L, l0, MV_EV_FOCUS_IN, 200) < 0 && !shown(&L), 1);
	for (int k = 0; k < 6; k++) mv_win_close(lw[k]);
	quiet(40);
	point(dock_item_x(3, 4), DOCK_Y + 16, 1);
	point(dock_item_x(3, 4), DOCK_Y + 16, 0);
	check("  their windows closed: back", find(&L, l0, MV_EV_FOCUS_IN, 300) >= 0 && shown(&L), 1);
	mv_task_kill(L.t);
	while (__mv_alive(L.t)) quiet(1);
	quiet(60);

	/* a change of the bar's or the Dock's: its cost */
	cmd(&B, C_RAISE, 0, 0);
	say("cost: the top bar / the Dock drawn again into the desktop: %lu us\n", (unsigned long)__mv_wm_desk_us);

	/* the frame: A under B (focused), C minimised */
	cmd(&A, C_RAISE, 0, 0);
	say("cost: A raised, the desktop drawn again from the drawn desktop (B baked): %lu ms\n", (unsigned long)(__mv_wm_bake_us / 1000));
	cmd(&B, C_RAISE, 0, 0);
	point(700, 200, 0);
	quiet(60);
	char h[130];
	say("DESKCLOCK 12:45\n");
	hex_of(B.pname, h);
	say("DESKBAR %s\n", h);
	say("DESKDOCK 3\n");            /* programs (C minimised: in its icon, correction 54) */
	win_line(&A, 0, 0);
	win_line(&B, 1, 0);
	say("EMU SHOTS 1 desk\n");
	quiet(100);

	__mv_wm_quit(0);
	mv_task_kill(A.t); mv_task_kill(B.t); mv_task_kill(C.t);
	say("O4DESK END %d WRONG\n", bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
