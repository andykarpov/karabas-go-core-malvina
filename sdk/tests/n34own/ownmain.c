/* Н3.4 n34own: OS-API 82, MV_UI_OWN (the program's own place in ui). A window 300 x 200: own place A (10, 10,
 * 200 x 120) with a button over it, own place H (10, 140, 100 x 40) hidden, a label beside A. The program draws a
 * pattern in A and H, then: mv_ui_draw keeps A bit for bit but under the button (drawn), H (hidden) is the page; a
 * label's text set (a single element drawn again) leaves A as it is; H shown (ui drawn whole) keeps its pattern, hidden
 * again: the page. Pixels read back from the window's surface by mv_get. */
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
#include "ui.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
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
	say("%-72s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }

#define AX 10
#define AY 10
#define AW 200
#define AH 120
#define HX 10
#define HY 140
#define HW 100
#define HH 40
#define BX 30                           /* the button over A: its place with the halo inside BX-4 .. BX+BW+4 */
#define BY 30
#define BW 80
static mv_surface_t *ws;
static uint16_t snap[AH][AW];
static uint16_t row[AW];

static void pattern(int x, int y, int w, int h, int salt)   /* rows of colours, every 4th column another */
{
	for (int k = 0; k < h; k++) mv_fill(ws, &(mv_rect_t){ (int16_t)x, (int16_t)(y + k), (int16_t)w, 1 }, 0xFF000000u | (uint32_t)((k * 37 + salt) * 0x010305));
	for (int k = 0; k < w; k += 4) mv_fill(ws, &(mv_rect_t){ (int16_t)(x + k), (int16_t)y, 1, (int16_t)h }, 0xFF000000u | (uint32_t)((k * 11 + salt) * 0x030201));
}
static uint16_t px(int x, int y) { uint16_t p = 0; mv_get(ws, &(mv_rect_t){ (int16_t)x, (int16_t)y, 1, 1 }, &p, sizeof p); return p; }
static void take(void) { for (int y = 0; y < AH; y++) mv_get(ws, &(mv_rect_t){ AX, (int16_t)(AY + y), AW, 1 }, snap[y], sizeof snap[y]); }
static int under_button(int x, int y) { return x >= BX - 4 && x < BX + BW + 4 && y >= BY - 4 && y < BY + 40; }
static int a_changed(int skip_button)   /* A's pixels not as taken */
{
	int n = 0;
	for (int y = 0; y < AH; y++) {
		mv_get(ws, &(mv_rect_t){ AX, (int16_t)(AY + y), AW, 1 }, row, sizeof row);
		for (int x = 0; x < AW; x++) if (row[x] != snap[y][x] && !(skip_button && under_button(AX + x, AY + y))) n++;
	}
	return n;
}
static int not_colour(int x, int y, int w, int h, uint16_t c)
{
	int n = 0;
	for (int k = 0; k < h; k++) {
		mv_get(ws, &(mv_rect_t){ (int16_t)x, (int16_t)(y + k), (int16_t)w, 1 }, row, sizeof row);
		for (int i = 0; i < w; i++) n += row[i] != c;
	}
	return n;
}

static volatile int done;
static int32_t prog(void *arg)
{
	(void)arg;
	struct mv_win_new n = { sizeof n, "Своё место", 120, 100, 300, 200, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *win = mv_win_open(&n);
	mv_ui_t *u = win ? mv_ui_new(win) : 0;
	check("the window and its ui", u != 0, 1);
	if (!u) { done = 1; return 1; }
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_OWN, 0, AX, AY, AW, AH, 0, 0, 0, "", 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, 0, BX, BY, BW, 0, 0, 0, 0, "Кнопка", 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_OWN, MV_UI_HIDDEN, HX, HY, HW, HH, 0, 0, 0, "", 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_LABEL, 0, 220, 10, 0, 0, 0, 0, 0, "Метка", 0, 0, 0, 0, 0 },
	};
	int ids = 1;
	for (int k = 0; k < 4; k++) ids &= mv_ui_add(u, &it[k]) == k + 1;
	check("MV_UI_OWN added (ids 1..4)", ids, 1);
	ws = mv_win_surface(win);
	mv_ui_draw(u);
	uint16_t page = px(290, 190);
	pattern(AX, AY, AW, AH, 1);
	pattern(HX, HY, HW, HH, 50);
	take();
	mv_ui_draw(u);
	check("mv_ui_draw: A as the program drew it (but under the button)", a_changed(1), 0);
	check("  the button over it drawn", px(BX + 2, BY + 10) != snap[BY + 10 - AY][BX + 2 - AX], 1);
	check("  H hidden: the page", not_colour(HX, HY, HW, HH, page), 0);
	take();
	check("a label's text set", mv_ui_text(u, 4, "Другая метка"), 0);
	check("  A as it was", a_changed(0), 0);
	pattern(HX, HY, HW, HH, 90);
	uint16_t h0 = px(HX + 5, HY + 5);
	check("H shown", mv_ui_show(u, 3, 1), 0);
	check("  its pattern kept", px(HX + 5, HY + 5) == h0 && px(HX + 5, HY + 5) != page, 1);
	check("  A kept (but under the button)", a_changed(1), 0);
	check("H hidden", mv_ui_show(u, 3, 0), 0);
	check("  the page", not_colour(HX, HY, HW, HH, page), 0);
	say("EMU SHOTS 1 o1\n");
	quiet(200);
	mv_ui_free(u);
	mv_win_close(win);
	done = 1;
	return 0;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0);
	struct mv_spawn sp = { sizeof sp, prog, 0, 16384, MV_PRI_NORMAL, { 0 }, "own" };
	mv_task_spawn(&sp);
	for (int k = 0; k < 1000 && !done; k++) quiet(10);
	check("the program ended", done, 1);
	say("N34OWN END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
