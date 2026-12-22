/* О42 o42dock (sketch o42-dockmove.png; OS-API 100): the Dock's icons moved: by the left button (a click only on the release,
 * lifted after 5 pixels, the cell free, the others slide), carried off - unpinned, Esc, a program not pinned - pinned by
 * it, a second copy stays; the rows of an icon's menu; dock.cfg each time, the missing file's pin kept; the Dock at a
 * side, hidden, over a window. The frames: movecheck.py against ref/. */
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

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern hw_win_t __mv_wm_hw[8];
extern int __mv_wm_hw_pop;
extern uint32_t __mv_wm_dock_us, __mv_wm_desk_us, __mv_wm_pin_us;
uint32_t __mv_wm_dock_drag(void);
int __mv_wm_title_rect(const char *t, int32_t r[4]);
struct dapp { mv_tid_t proc; char name[64]; int8_t pin; };   /* as wm.c's (WM_NAME) */
extern const struct dapp *const __mv_wm_apps;
extern const int *const __mv_wm_napps;
static int bad;
static void say(const char *f, ...)
{
	char b[600];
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
static void key(int k) { say("EMU KEYS %d %du\n", k, k); quiet(150); }
static void shot(const char *n)
{
	quiet(200);
	say("MOVESHOT %s\nEMU SHOTS 1 %s\n", n, n);
	quiet(150);
}
static const char *order(void)          /* the Dock's programs: a letter each, small: not pinned */
{
	static char s[40];
	static const struct { const char *n; char c; } t[] = { { "Часы", 'C' }, { "Рисовалка", 'P' }, { "Настройки", 'S' }, { "Calculator", 'K' }, { "Калькулятор", 'K' } };
	int n = *__mv_wm_napps;
	for (int k = 0; k < n; k++) {
		s[k] = '?';
		for (int j = 0; j < 5; j++) if (!strcmp(__mv_wm_apps[k].name, t[j].n)) s[k] = (char)(t[j].c + (__mv_wm_apps[k].pin < 0 ? 32 : 0));
	}
	s[n] = 0;
	return s;
}
static void is(const char *what, const char *want, const char *file)   /* the order shown, dock.cfg's (M, G: the missing files) */
{
	static char b[600], f[20];
	int ok = 0, k = 0;
	quiet(400);                             /* the server writes it after the release; not opened meanwhile */
	int32_t fd = mv_open("/disk/System/Settings/dock.cfg", MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	b[n > 0 ? n : 0] = 0;
	k = 0;
	for (char *p = b; (p = strstr(p, "pin = /disk/Programs/")) != 0 && k < 19; p += 21) f[k++] = !strncmp(p + 21, "Calc", 4) ? 'K' : p[21];
	f[k] = 0;
	ok = !strcmp(order(), want) && !strcmp(f, file);
	check(what, ok, 1);
	if (!ok) say("  the Dock %s, dock.cfg %s; wanted %s, %s; the last one %s\n", order(), f, want, file, __mv_wm_apps[*__mv_wm_napps - 1].name);
}
static int side;                        /* the Dock at the left */
static int mid(int k)                   /* item k's middle along it */
{
	int l = 8 + 32 * (*__mv_wm_napps + 1) + 8 + 8;
	return (side ? 24 + (576 - l) / 2 : (800 - l) / 2) + 8 + 32 * k + 16;
}
static void at(int k, int b) { if (side) point(20, mid(k), b); else point(mid(k), 579, b); }
static int slot(void) { uint32_t d = __mv_wm_dock_drag(); return d & 1 ? (int)(d >> 8) : -1; }
static int off(void) { return (int)(__mv_wm_dock_drag() >> 1 & 1); }
static void row(int k, int r)           /* the right button on item k, row r of its menu (4 ..: the places) */
{
	at(k, 2); at(k, 0);
	quiet(100);
	check("  its menu", (__mv_wm_hw[0].ctrl & 1) && __mv_wm_hw_pop, 1);
	int x = __mv_wm_hw[0].x + 60, y = __mv_wm_hw[0].y + 4 + 24 * r + (r > 3 ? 8 : 0) + 12;
	point(x, y, 1); point(x, y, 0);
	quiet(100);
}
static mv_tid_t run(const char *p)
{
	struct mv_exec x = { sizeof x, p, 0, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	int n = *__mv_wm_napps;
	mv_tid_t t = mv_exec(&x);
	for (int k = 0; k < 400 && *__mv_wm_napps == n; k++) quiet(10);
	quiet(200);
	return t;
}
static void kill_(mv_tid_t t) { mv_task_kill(t); for (int k = 0; k < 200 && __mv_alive(t); k++) quiet(10); quiet(200); }
static uint32_t vram(void) { point(700, 300, 0); quiet(300); /* no tip */ struct mv_mem_info m = { .size = sizeof m }; mv_mem_info(&m); return m.vram_free; }
static void look(int dock, int hide) { struct mv_look l = { sizeof l, 0, 0, (uint32_t)dock, (uint32_t)hide }; check("mv_look_set", mv_look_set(&l), 0); side = dock == MV_DOCK_LEFT; quiet(300); }

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(300);
	is("the pins of dock.cfg", "CPS", "CMPSG");

	/* a click: on the release, also after a small move */
	at(0, 1);
	quiet(300);
	check("the button down on a pin: nothing started", __mv_wm_apps[0].proc, 0);
	point(mid(0) + 4, 579 - 4, 1);
	check("  4 pixels: not lifted", slot(), -1);
	point(mid(0) + 4, 579 - 4, 0);
	for (int k = 0; k < 300 && !__mv_wm_apps[0].proc; k++) quiet(10);
	mv_tid_t clock = __mv_wm_apps[0].proc;
	check("  released: started", clock > 0, 1);
	quiet(300);
	at(3, 1);                               /* the trash: never lifted */
	at(1, 1);
	check("the trash is not lifted", slot(), -1);
	at(1, 0);
	quiet(300);
	is("  and nothing started by it", "CPS", "CMPSG");

	/* along the Dock */
	uint32_t v0 = vram();
	at(0, 1);
	point(mid(0) + 5, 579, 1);
	check("5 pixels: lifted, its own cell free", slot(), 0);
	point(mid(2) - 4, 570, 1);
	check("carried to the third cell", slot(), 2);
	shot("carry");
	check("  the slide has ended", __mv_wm_dock_drag() >> 2 & 1, 0);
	check("  not in dock.cfg yet: the order as it was", !strcmp(order(), "CPS"), 1);
	point(mid(2) - 4, 570, 0);
	is("  released: there, the missing file kept", "PSC", "MPSCG");
	check("  nothing started or carried", __mv_wm_apps[0].proc == 0 && slot() < 0, 1);
	check("  the video memory back", (long)(v0 - vram()), 0);
	shot("placed");
	at(2, 1);
	point(20, 579, 1);
	point(mid(1), 579, 1);
	check("past the end and back: the second cell", slot(), 1);
	key(41);
	check("  Esc: nothing carried", slot(), -1);
	point(mid(0), 579, 1);
	point(mid(0), 579, 0);
	is("  the order as it was", "PSC", "MPSCG");
	at(0, 1); at(1, 1); at(0, 1); at(0, 0);
	is("there and back: as it was", "PSC", "MPSCG");
	check("  not taken for a click", __mv_wm_apps[0].proc, 0);

	/* off the Dock */
	at(1, 1);
	point(430, 440, 1);
	check("a pin carried off", off(), 1);
	shot("off");
	point(790, 440, 1);
	shot("off_right");
	point(mid(1), 575, 1);
	check("  back over the Dock: a cell again", off() == 0 && slot() >= 0, 1);
	point(430, 440, 1);
	key(41);
	point(430, 440, 0);
	is("  off, Esc: it stays", "PSC", "MPSCG");
	at(1, 1);
	point(430, 440, 1);
	point(430, 440, 0);
	is("  off, released: unpinned", "PC", "MPCG");
	at(1, 1);
	point(430, 440, 1);
	point(430, 440, 0);
	is("a running one off: still there, not pinned", "Pc", "MPG");

	/* a program not pinned */
	at(1, 1);
	at(0, 1);
	check("not pinned, carried before the pins", slot(), 0);
	at(0, 0);
	is("  pinned there", "CP", "MCPG");
	mv_tid_t calc = run("/disk/Programs/Calc.mvx"), two = run("/disk/Programs/Clock.mvx");
	is("the calculator and a second clock started", "CPkc", "MCPG");
	at(3, 1); at(0, 1);
	check("the second copy of a pinned program: its own cell", slot(), 3);
	at(0, 0);
	is("  nothing changed", "CPkc", "MCPG");
	at(2, 1);
	point(430, 440, 1);
	check("not pinned, carried off: its cell waits", off() == 0 && slot() == 2, 1);
	point(430, 440, 0);
	is("  nothing changed", "CPkc", "MCPG");

	/* the Dock changes meanwhile */
	at(3, 1); point(mid(3) + 8, 575, 1);
	kill_(calc);
	check("another program ended: still carried, a cell nearer", slot(), 2);
	kill_(two);
	check("the carried one ended: nothing carried", slot(), -1);
	point(400, 300, 0);
	is("  the rest as it was", "CP", "MCPG");

	/* the menu */
	calc = run("/disk/Programs/Calc.mvx");
	at(2, 1); at(1, 1); at(1, 0);
	is("the calculator pinned second", "CKP", "MCKPG");
	at(2, 1);
	key(67);
	check("a pin pressed, F10: the window's menu", __mv_wm_hw_pop, 1);
	at(2, 0);
	key(41);
	at(1, 0); at(0, 0);
	check("  released over it, moved on: nothing lifted", slot(), -1);
	at(1, 2); at(1, 0);
	shot("menu");
	key(41);
	row(1, 4);
	is("  back", "KCP", "MKCPG");
	row(0, 5);
	is("  forward", "CKP", "MCKPG");
	row(1, 5);
	is("  forward: the last", "CPK", "MCPKG");
	row(2, 5);
	check("  the last one forward: the row is grey, the menu stays", __mv_wm_hw_pop, 1);
	key(41);
	row(2, 6);
	is("  to the start", "KCP", "MKCPG");

	/* at a side, over a window, hidden */
	look(MV_DOCK_LEFT, 0);
	at(0, 1);
	point(28, mid(2), 1);
	check("at the left: carried down", slot(), 2);
	shot("side");
	point(28, mid(2), 0);
	is("  there", "CPK", "MCPKG");
	at(0, 2); at(0, 0);
	shot("side_menu");
	key(41);
	look(MV_DOCK_BOTTOM, 0);
	struct mv_win_new n = { sizeof n, "Над", 200, 420, 400, 170, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *w = mv_win_open(&n);
	quiet(300);
	v0 = vram();
	at(2, 1);
	at(0, 1);
	shot("over");
	say("cost: a pin moved (dock.cfg read, written): %lu us\n", (unsigned long)__mv_wm_pin_us);
	say("cost: the Dock drawn: on its layer %lu us, in the desktop %lu us\n", (unsigned long)__mv_wm_dock_us, (unsigned long)__mv_wm_desk_us);
	at(0, 0);
	is("over a window: there", "KCP?", "MKCPG");     /* ?: this test's own window */
	check("  the video memory back", (long)(v0 - vram()), 0);
	mv_win_close(w);
	look(MV_DOCK_BOTTOM, 1);
	point(mid(0), 599, 0);
	quiet(600);
	at(0, 1);
	point(mid(0), 400, 1);
	quiet(1200);
	int on = 0;
	for (int k = 0; k < 7; k++) on |= (__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].h == 32 && __mv_wm_hw[k].y == 564;
	check("hidden: called out, it stays while an icon is carried", on && off(), 1);
	at(1, 1);
	at(1, 0);
	is("  put there", "CKP", "MCKPG");
	point(400, 300, 0);
	quiet(300);

	kill_(calc);
	kill_(clock);
	say("O42DOCK END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
