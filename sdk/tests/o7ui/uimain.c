/* О7.4 o7ui: the ui's slider and the buttons' signs (OS-API 63; sketch o7-media.png): buttons with a sign alone
 * (normal, default, pressed, off) and with a text; sliders horizontal and vertical, min below 0, one off. The mouse
 * (a click on the groove: the value there, the knob dragged, past the ends), the wheel, the keys (← → ↑ ↓ ±1/20, Home,
 * End), mv_ui_set / get clamped; OS-API 81: « » (12, 13) normal, default, off with a text, 14 none; MV_UI_CHANGE at each change, none when the value stays. Frames: o7uicheck.py draws
 * the window's content again from the library's state (__mv_ui_dump), pixel by pixel. */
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
enum { C_DUMP = 1, C_FOCUS, C_GET, C_SET, C_RECT, C_FREE, C_BADMIN, C_BADKIND, C_ENABLE };
#define LOGN 64
struct act { int16_t id; uint8_t what; int32_t value; };
static struct {
	volatile int cmd, ready;
	volatile int32_t ca, cb, res;
	mv_win_t *win;
	mv_ui_t *u;
	mv_rect_t in;
	volatile int n;
	struct act log[LOGN];
} P;
enum { B_PREV = 1, B_PAUSE, B_STOP, B_NEXT, B_PLAY, B_SPK, B_MUTED, S_POS, S_VOL, S_VERT, S_OFF };
static int build(mv_ui_t *u)
{
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_BUTTON, 0, 16, 20, 34, 0, 0, 0, 0, "", 0, MV_UI_MARK_PREV, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_DEFAULT, 56, 20, 44, 0, 0, 0, 0, "", 0, MV_UI_MARK_PAUSE, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, 0, 106, 20, 34, 0, 0, 0, 0, "", 0, MV_UI_MARK_STOP, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, 0, 146, 20, 34, 0, 0, 0, 0, "", 0, MV_UI_MARK_NEXT, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_OFF, 186, 20, 34, 0, 0, 0, 0, "", 0, MV_UI_MARK_PLAY, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, 0, 226, 20, 90, 0, 0, 0, 0, "Звук", 0, MV_UI_MARK_SPEAKER, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_DEFAULT, 322, 20, 90, 0, 0, 0, 0, "Тихо", 0, MV_UI_MARK_MUTED, 0, 0, 0 },
		{ sizeof it[0], MV_UI_SLIDER, 0, 54, 70, 312, 0, 0, 0, 0, "", 0, 310, 1000, 0, 0 },
		{ sizeof it[0], MV_UI_SLIDER, 0, 250, 110, 100, 0, 0, 0, 0, "", 0, 192, 256, 0, 0 },
		{ sizeof it[0], MV_UI_SLIDER, 0, 30, 100, 18, 130, 0, 0, 0, "", 0, 75, 100, 0, 0 },
		{ sizeof it[0], MV_UI_SLIDER, MV_UI_OFF, 60, 150, 150, 0, 0, 0, 0, "", 0, 99, 50, 0, -50 },   /* clamped to 50 */
		{ sizeof it[0], MV_UI_BUTTON, 0, 250, 190, 34, 0, 0, 0, 0, "", 0, MV_UI_MARK_REW, 0, 0, 0 },   /* OS-API 81 */
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_DEFAULT, 290, 190, 44, 0, 0, 0, 0, "", 0, MV_UI_MARK_FF, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_OFF, 340, 190, 70, 0, 0, 0, 0, "10 с", 0, MV_UI_MARK_FF, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, 0, 340, 150, 70, 0, 0, 0, 0, "14", 0, 14, 0, 0, 0 },   /* past 13: no sign */
	};
	for (int k = 0; k < 15; k++) if (mv_ui_add(u, &it[k]) != k + 1) return 1;
	return 0;
}
static void out_line(const char *l) { __mv_kdebug(l); }
static int32_t prog(void *arg)
{
	(void)arg;
	struct mv_win_new n = { sizeof n, "Ползунки", 120, 100, 430, 250, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	P.win = mv_win_open(&n);
	if (!P.win || !(P.u = mv_ui_new(P.win))) { P.ready = -1; return 1; }
	P.ready = build(P.u) ? -2 : 1;
	mv_ui_draw(P.u);
	struct mv_event e = { .size = sizeof e };
	for (;;) {
		struct mv_ui_act a = { .size = sizeof a };
		uint32_t to = P.u ? mv_ui_timeout(P.u) : MV_FOREVER;
		int got = mv_event(&e, to < 5000 ? to : 5000) == 1;
		if (P.u && got && mv_ui_event(P.u, &e, &a) == 1 && P.n < LOGN) P.log[P.n++] = (struct act){ (int16_t)a.id, (uint8_t)a.what, a.value };
		if (!P.cmd) continue;
		switch (P.cmd) {
		case C_DUMP: __mv_ui_dump(P.u, out_line); P.res = 0; break;
		case C_FOCUS: P.res = mv_ui_focus(P.u, P.ca); break;
		case C_GET: P.res = mv_ui_get(P.u, P.ca); break;
		case C_SET: P.res = mv_ui_set(P.u, P.ca, P.cb); break;
		case C_RECT: P.res = mv_win_rect(P.win, &P.in, 0); break;
		case C_ENABLE: P.res = mv_ui_enable(P.u, P.ca, P.cb); break;
		case C_BADMIN: {                /* a slider: min not below max */
			struct mv_ui_item it = { sizeof it, MV_UI_SLIDER, 0, 0, 0, 50, 0, 0, 0, 0, "", 0, 5, 5, 0, 5 };
			P.res = mv_ui_add(P.u, &it);
			break;
		}
		case C_BADKIND: {
			struct mv_ui_item it = { sizeof it, MV_UI_OWN + 1, 0, 0, 0, 50, 0, 0, 0, 0, "", 0, 0, 5, 0, 0 };
			P.res = mv_ui_add(P.u, &it);
			break;
		}
		case C_FREE:
			mv_ui_free(P.u); P.u = 0;
			mv_win_close(P.win);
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
static void settle(void)
{
	int n;
	for (int t = 0; t < 12; t++) { n = P.n; quiet(150); if (P.n == n) return; }
}
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(80); settle(); }
static void click(int x, int y) { point(P.in.x + x, P.in.y + y, 1, 0); point(P.in.x + x, P.in.y + y, 0, 0); quiet(30); }
static int last(int from, int id, int what, int32_t value)   /* exactly one action since from: this one */
{
	for (int t = 0; t < 500 && P.n == from; t++) quiet(1);
	quiet(30);
	int ok = P.n == from + 1 && P.log[from].id == id && P.log[from].what == what && P.log[from].value == value;
	if (!ok) for (int i = from; i < P.n; i++) say("  action %d: id %d what %d value %ld\n", i - from, P.log[i].id, P.log[i].what, (long)P.log[i].value);
	return ok;
}
static int none(int from) { quiet(150); if (P.n != from) say("  %d actions, want none\n", P.n - from); return P.n == from; }
static void shot_here(const char *name)
{
	say("UISHOT %s %d %d %d %d\n", name, P.in.x, P.in.y, P.in.w, P.in.h);
	cmd(C_DUMP, 0, 0);
	say("EMU SHOTS 1 %s\n", name);
	quiet(100);
}
static void shot(const char *name) { point(790, 590, 0, 0); shot_here(name); }

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0);
	struct mv_mem_info m0 = mem();
	struct mv_spawn sp = { sizeof sp, prog, 0, 16384, MV_PRI_NORMAL, { 0 }, "sliders" };
	mv_task_spawn(&sp);
	for (int k = 0; k < 500 && !P.ready; k++) quiet(10);
	check("the window, its 11 elements", P.ready, 1);
	if (P.ready != 1) goto end;
	cmd(C_RECT, 0, 0);
	quiet(200);
	shot("u1");                                     /* as added: the knobs at 310 / 1000, 192 / 256, 75 / 100, 50 off */
	check("a slider over max at the start: max", cmd(C_GET, S_OFF, 0), 50);
	check("a slider: min not below max refused", cmd(C_BADMIN, 0, 0), MV_EINVAL);
	check("a kind after MV_UI_OWN (OS-API 82) refused", cmd(C_BADKIND, 0, 0), MV_EINVAL);
	check("mv_ui_set below min: min", (cmd(C_SET, S_VOL, -7), cmd(C_GET, S_VOL, 0)), 0);
	check("mv_ui_set over max: max", (cmd(C_SET, S_VOL, 999), cmd(C_GET, S_VOL, 0)), 256);
	cmd(C_SET, S_VOL, 192);
	int n0 = P.n;
	check("mv_ui_set: no action", none(n0), 1);

	/* the position slider: the groove 63..357 (9 in), 294 long */
	n0 = P.n;
	click(63 + 147, 70 + 9);
	check("a click on the groove's middle: CHANGE 500", last(n0, S_POS, MV_UI_CHANGE, 500), 1);
	n0 = P.n;
	click(63 + 147, 70 + 9);
	check("the same place again: no action", none(n0), 1);
	n0 = P.n;
	point(P.in.x + 63 + 147, P.in.y + 79, 1, 0);    /* the knob taken, dragged left to 101 of 294, then past the ends */
	point(P.in.x + 63 + 101, P.in.y + 79, 1, 0);
	check("dragged to 101 of 294: 343.5, rounded 344", P.n > n0 && P.log[P.n - 1].value == 344, 1);
	point(P.in.x + 20, P.in.y + 120, 1, 0);
	check("past the left end (and below): min", cmd(C_GET, S_POS, 0), 0);
	point(P.in.x + 400, P.in.y + 60, 1, 0);
	check("past the right end: max", cmd(C_GET, S_POS, 0), 1000);
	point(P.in.x + 400, P.in.y + 60, 0, 0);
	n0 = P.n;
	point(P.in.x + 300, P.in.y + 79, 0, 0);
	check("let go: moving changes nothing", none(n0), 1);

	/* the wheel over the volume (±1/20 of 256 = 12) */
	n0 = P.n;
	point(P.in.x + 300, P.in.y + 119, 0, 1);
	check("the wheel up: +12", last(n0, S_VOL, MV_UI_CHANGE, 204), 1);
	n0 = P.n;
	point(P.in.x + 300, P.in.y + 119, 0, -1);
	point(P.in.x + 300, P.in.y + 119, 0, -1);
	check("the wheel down twice: 180", P.n == n0 + 2 && P.log[P.n - 1].value == 180, 1);
	point(P.in.x + 300, P.in.y + 119, 1, 0);        /* taken, then turned off while held: the drag ends */
	cmd(C_ENABLE, S_VOL, 0);
	n0 = P.n;
	point(P.in.x + 260, P.in.y + 119, 1, 0);
	point(P.in.x + 260, P.in.y + 119, 0, 0);
	check("turned off while dragged: moving changes nothing", none(n0), 1);
	cmd(C_ENABLE, S_VOL, 1);
	check("its value: where it was taken (41 of 82: 128)", cmd(C_GET, S_VOL, 0), 128);

	/* the vertical one: the groove 109..221, min at the bottom */
	n0 = P.n;
	click(39, 221);
	check("vertical: a click at the bottom: 0", last(n0, S_VERT, MV_UI_CHANGE, 0), 1);
	n0 = P.n;
	keys("80 80u");
	check("Left at min: no action", none(n0), 1);
	n0 = P.n;
	keys("82 82u");
	check("Up: +5", last(n0, S_VERT, MV_UI_CHANGE, 5), 1);
	n0 = P.n;
	keys("79 79u 79 79u");
	check("Right twice: 15", P.n == n0 + 2 && P.log[P.n - 1].value == 15, 1);
	n0 = P.n;
	keys("77 77u");
	check("End: max", last(n0, S_VERT, MV_UI_CHANGE, 100), 1);
	n0 = P.n;
	keys("81 81u");
	check("Down: 95", last(n0, S_VERT, MV_UI_CHANGE, 95), 1);
	n0 = P.n;
	click(39, 109 + 28);
	check("vertical: 28 from the top of 112: 75", last(n0, S_VERT, MV_UI_CHANGE, 75), 1);
	cmd(C_SET, S_OFF, -30);                         /* off, min below 0: 20 of 100 */
	shot("u2");                                     /* the focus on the vertical one: its halo */
	n0 = P.n;
	keys("74 74u");
	check("Home: min", last(n0, S_VERT, MV_UI_CHANGE, 0), 1);

	/* off: nothing */
	n0 = P.n;
	click(100, 159);
	point(P.in.x + 100, P.in.y + 159, 0, -1);        /* down (it was at max at first: up changed nothing) */
	check("off: a click, the wheel: no action", none(n0), 1);
	check("off: its value kept", cmd(C_GET, S_OFF, 0), -30);
	n0 = P.n;
	click(200, 30);
	check("an off sign button: no action", none(n0), 1);

	/* the sign buttons: pressed (the sign 1 down and right), PRESS */
	n0 = P.n;
	click(78, 30);
	check("the default sign button: PRESS", last(n0, B_PAUSE, MV_UI_PRESS, 0), 1);
	point(P.in.x + 123, P.in.y + 30, 1, 0);
	shot_here("u3");                                /* stop pressed, the halo on the vertical slider still */
	n0 = P.n;
	point(P.in.x + 123, P.in.y + 30, 0, 0);
	check("stop: PRESS on the button up", last(n0, B_STOP, MV_UI_PRESS, 0), 1);
	cmd(C_FOCUS, S_POS, 0);
	n0 = P.n;
	keys("80 80u");
	check("the position by the keys: 1000 - 50", last(n0, S_POS, MV_UI_CHANGE, 950), 1);
	shot("u4");                                     /* the focus on the horizontal one */
	cmd(C_FREE, 0, 0);
	quiet(300);
	struct mv_mem_info m1 = mem();
	check("the memory back (SRAM; the fonts' cache kept)", m1.sram_free, m0.sram_free);
	check("the video memory back", m1.vram_free, m0.vram_free);
end:
	say("O7UI END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
