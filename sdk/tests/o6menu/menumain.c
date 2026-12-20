/* О6.1 o6menu: menus with icons and longer than the screen (OS-API 61; sketch o6-launch.png): an item's
 * 16 x 16 icon before its text (the texts of all rows 4 pixels further then), a bar's menu taller than the
 * screen scrolled by the wheel, by the arrows held under the pointer and by the keys, a context menu taller
 * than the screen from the top; an item chosen after a scroll is the one under the pointer. Frames:
 * menucheck6.py draws them again (with ../o4menu/menucheck.py's menu, plus the icons and the scroll). */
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
extern uint32_t __mv_wm_menu_us, __mv_wm_hover_us;
extern int32_t __mv_wm_menu_top;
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
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static struct mv_mem_info mem(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m; }
static void point(int x, int y, int buttons)
{
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
static void wheel(int d) { say("EMU MOUSE 0 0 0 %d\n", d); quiet(80); }
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(60); }
static void click(int x, int y) { point(x, y, 1); point(x, y, 0); quiet(60); }
static int menu_on(void)                /* О15.2: by __mv_wm_hw_pop (windows have shadows too) */
{
	return (__mv_wm_hw[0].ctrl & 1) && __mv_wm_hw_pop;
}

/* the icons: 16 x 16 ARGB4444 by a formula menucheck6.py knows too: icon q (1..) */
static uint16_t icons[40][256];
static void make_icons(void)
{
	for (int q = 1; q <= 40; q++)
		for (int j = 0; j < 16; j++)
			for (int i = 0; i < 16; i++) {
				int a = i >= 2 && i < 14 && j >= 2 && j < 14 ? 15 : i >= 1 && i < 15 && j >= 1 && j < 15 ? 7 : 0;
				icons[q - 1][j * 16 + i] = (uint16_t)(a << 12 | (q * 5 % 16) << 8 | (i + q) % 16 << 4 | (j * 2) % 16);
			}
}
#define NB 32                           /* the bar's: a title, 30 programs (a line after the 10th) */
#define NC 40                           /* the context menu: 40 items, icons on the even ones */
static struct mv_menu_item bar[NB], ctx[NC];
static char btext[NB][24], ctext[NC][24];
static void make_menus(void)
{
	bar[0] = (struct mv_menu_item){ "Пуск", 0, 0, 0, 0, 0, 0, 0, 0 };
	int k = 1;
	for (int p = 1; p <= 30; p++) {
		snprintf(btext[k], sizeof btext[k], "Программа %02d", p);
		bar[k] = (struct mv_menu_item){ btext[k], (uint32_t)(100 + p), 0, 1, 0, 0, 0, icons[p - 1], 0 };
		k++;
		if (p == 10) bar[k++] = (struct mv_menu_item){ 0, 0, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 };
	}
	for (int p = 0; p < NC; p++) {
		snprintf(ctext[p], sizeof ctext[p], "Пункт %02d", p + 1);
		ctx[p] = (struct mv_menu_item){ ctext[p], (uint32_t)(200 + p + 1), 0, 1, 0, 0, 0, p % 2 ? 0 : icons[p], 0 };
	}
}

/* the client: one window, its menu; a context menu on request */
struct cli { volatile int ready, cmd, n; volatile int32_t res; mv_win_t *win; uint32_t last; int32_t ca, cb; mv_tid_t t; };
static struct cli C;
enum { C_MENU = 1, C_POPUP, C_RAISE, C_RECT };
static mv_rect_t c_in, c_out;
static int32_t client(void *arg)
{
	struct cli *c = arg;
	struct mv_win_new n = { sizeof n, "Окно", 300, 120, 340, 200, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	c->win = mv_win_open(&n);
	if (!c->win) { c->ready = -1; return 1; }
	mv_surface_t *s = mv_win_surface(c->win);
	mv_fill(s, 0, 0xFFF7F7F7u);
	mv_fill(s, &(mv_rect_t){ -5, -5, 20, 20 }, 0xFFC03020u);
	mv_fill(s, &(mv_rect_t){ 330, 190, 40, 40 }, 0xFF2060C0u);
	mv_win_update(c->win, 0);
	c->ready = 1;
	struct mv_event e = { sizeof e };
	for (;;) {
		if (mv_event(&e, 2000) == 1 && e.type == MV_EV_MENU) { c->last = e.key; c->n++; }
		if (!c->cmd) continue;
		switch (c->cmd) {
		case C_MENU: c->res = mv_win_menu(c->win, bar, NB); break;
		case C_POPUP: c->res = mv_menu_popup(c->win, ctx, NC, c->ca, c->cb); break;
		case C_RAISE: c->res = mv_win_show(c->win, 2); break;
		case C_RECT: c->res = mv_win_rect(c->win, &c_in, &c_out); break;
		}
		c->cmd = 0;
	}
	return 0;
}
static int32_t cmd(int what, int32_t a, int32_t b)
{
	C.ca = a; C.cb = b; C.cmd = what;
	while (C.cmd) mv_sleep_us(1000);
	quiet(40);
	return C.res;
}
static void hex_of(const char *s, char *out)
{
	int k = 0;
	for (; *s && k < 200; s++) k += snprintf(out + k, 4, "%02X", (uint8_t)*s);
	out[k] = 0;
	if (!k) { out[0] = '-'; out[1] = 0; }
}
static void item_lines(const char *tag, const struct mv_menu_item *m, int n)
{
	char h[210];
	for (int k = 0; k < n; k++) {
		hex_of(m[k].text ? m[k].text : "", h);
		int q = m[k].icon ? (int)((m[k].icon - icons[0]) / 256) + 1 : 0;
		say("%s %d %d %lu %lu %lu %s %d\n", tag, m[k].level, m[k].flags, (unsigned long)m[k].id, 0ul, 0ul, h, q);
	}
}
static int32_t row_mid(int r) { return __mv_wm_hw[0].y + 20 + 24 * r + 12; }   /* row r shown from the top (no lines above) */

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	int64_t t = mv_clock() % 86400;
	__mv_wm_clock_delta = (int32_t)(9 * 3600 + 30 * 60 + 2 - t);   /* 09:30 on the frames */
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD);
	mv_font_open(0, 12, 0); mv_font_open(0, 12, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	make_icons();
	make_menus();
	struct mv_mem_info m0 = mem();

	struct mv_spawn sp = { sizeof sp, client, &C, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "Программы" };
	C.t = mv_task_spawn(&sp);
	while (!C.ready) mv_sleep_us(1000);
	quiet(40);
	check("a menu of 30 items with icons", cmd(C_MENU, 0, 0), 0);
	item_lines("MENUITEM", bar, NB);
	item_lines("CTXITEM", ctx, NC);
	say("DESKCLOCK 09:30\nDESKDOCK 1\n");
	char h[210];
	hex_of("Программы", h);
	say("DESKBAR %s\n", h);
	cmd(C_RECT, 0, 0);
	mv_rect_t in = c_in, out = c_out;
	hex_of("Окно", h);
	say("DECOWIN %d %d %d %d 1 1 0 FFF7F7F7 %s 2\n", out.x, out.y, out.w, out.h, h);

	/* the bar's menu: taller than the screen - 573 high (to 4 above the bottom), scrolled */
	int32_t tx = 40 /* DESK_BAR_NAME_X */ + mv_text_width(mv_font_open(0, 13, MV_FONT_BOLD), "Программы", -1) + 10;
	click(tx + 20, 12);
	check("the bar's menu open: 573 high (the screen less the bar and 4), from row 23", menu_on() && __mv_wm_hw[0].y == 23 && __mv_wm_hw[0].h == 573, 1);
	check("  its first row at the top", __mv_wm_menu_top, 0);
	point(__mv_wm_hw[0].x + 60, row_mid(2), 0);
	say("MENUSHOT s1 bar 0 -1 2 0\n");      /* the frame, bar | ctx, the title, the submenu's item, the row lit, the top row */
	say("EMU SHOTS 1 s1\n");
	quiet(100);
	wheel(-3);                              /* towards the user: down */
	check("  the wheel 3 down: 6 rows down", __mv_wm_menu_top, 6);
	wheel(1);
	check("  1 up: 4", __mv_wm_menu_top, 4);
	int n0 = C.n;
	click(__mv_wm_hw[0].x + 60, row_mid(0));
	check("  a click on the first row shown: \"Программа 05\" (MV_EV_MENU 105)", C.n == n0 + 1 && C.last == 105, 1);
	check("  closed", menu_on(), 0);

	click(tx + 20, 12);
	wheel(-40);
	int max = __mv_wm_menu_top;
	check("the wheel far down: stops with the last row at the bottom (top 9: 21 rows of 24 and the line)", max, 9);
	point(__mv_wm_hw[0].x + 60, row_mid(10), 0);
	say("MENUSHOT s2 bar 0 -1 20 %d\n", max);   /* row 20 ("Программа 20") under the pointer: rows 9, the line, 11.. */
	say("EMU SHOTS 1 s2\n");
	quiet(100);
	point(__mv_wm_hw[0].x + 60, __mv_wm_hw[0].y + 8, 0);   /* on the top arrow: a row each 60 ms */
	int up = __mv_wm_menu_top;
	check("  the pointer on the top arrow: it scrolls up", up < max, 1);
	quiet(900);
	check("  ... to the first row", __mv_wm_menu_top, 0);
	keys("41 41u");
	check("  Esc: closed", menu_on(), 0);

	/* the keys: up from the first wraps to the last, scrolled to it */
	point(700, 300, 0);                     /* off the menu's place: a pointer left on its top arrow scrolls it up */
	keys("67 67u");                         /* F10 (the keys: HID codes in decimal) */
	keys("82 82u");
	check("F10, Up: the last row lit, scrolled to the end", __mv_wm_menu_top, max);
	keys("81 81u");
	check("  Down: the first again, scrolled to the top", __mv_wm_menu_top, 0);
	keys("41 41u");

	/* a context menu of 40 rows: from the top of the screen, 600 high */
	cmd(C_RAISE, 0, 0);
	cmd(C_POPUP, 40, 60);
	check("a context menu of 40 rows: at y 0, 600 high", menu_on() && __mv_wm_hw[0].y == 0 && __mv_wm_hw[0].h == 600, 1);
	keys("81 81u 81 81u 81 81u");
	for (int k = 0; k < 24; k++) keys("81 81u");
	check("  27 down by the keys (\"Пункт 27\" lit): scrolled so it is the last shown", __mv_wm_menu_top, 4);
	quiet(60);                              /* the pointer stays left of it (on the bar menu's arrow before): no row lit by it */
	say("MENUSHOT s3 ctx %d %d 26 4\n", in.x + 40, in.y + 60);
	say("EMU SHOTS 1 s3\n");
	quiet(100);
	n0 = C.n;
	keys("40 40u");
	check("  Enter: \"Пункт 27\" (227)", C.n == n0 + 1 && C.last == 227, 1);
	say("cost: a long menu drawn: %lu us, a lit row changed: %lu us\n", (unsigned long)__mv_wm_menu_us, (unsigned long)__mv_wm_hover_us);

	mv_task_kill(C.t);
	while (__mv_alive(C.t)) quiet(1);
	quiet(80);
	struct mv_mem_info m1 = mem();
	check("the memory back (SRAM)", m1.sram_free, m0.sram_free);
	check("  the video memory back (the icons' surface too)", m1.vram_free, m0.vram_free);
	say("O6MENU END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
