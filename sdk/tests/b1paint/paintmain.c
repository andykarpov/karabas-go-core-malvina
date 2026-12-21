/* Б1.4 b1paint: Paint.mvx («Рисовалка», sketch docs/sketches/b14-paint.png) on the fonts' disk in Russian.
 *  p1: started, the empty canvas 640 x 400, the pencil; a pencil stroke, the brush 14 blue, the spray red held: p2;
 *  the rectangle (outline + inside, 3 thick, navy / yellow by the right button) being dragged: p3 (the status: its
 *  size); the filled ellipse green, the line 5 thick, a polygon (clicks, a double click), a pencil stroke by
 *  the right button (the background, yellow), the fill orange in the rectangle, the pipette on the ellipse (back to the fill): p4; Ctrl+Z: the fill undone (p5), Ctrl+Y again;
 *  Ctrl+Shift+S: «Untitled.png» saved (PNG, mv_image_save); Save as b.bmp (BMP by the program); the canvas cropped
 *  (PAINTSHOT canvas): paintcheck.py: both files the same as it; Ctrl+4: 400 % with the grid (p6), Ctrl+1; F10: the
 *  File menu (p7); Правка - Размер холста… (p8), Esc; a dot, Ctrl+N: «Сохранить изменения?» (p9), Esc; Ctrl+S
 *  (b.bmp), Ctrl+N: «Новый рисунок» (p10): 320 × 200, Создать; pic.png opened by Files' way (mv_app_open): p11;
 *  the memory eaten: b.bmp opened in the old canvas' place, cut.png (broken: p12, b.bmp still) and big.png (no
 *  memory, said in words: p13) not opened, a dot on b.bmp (p14); given back:
 *  big.png (1024 x 700): reduced, so Ctrl+S asks for a name; a dot, closed: asked, «Не сохранять»: ended,
 *  paint.cfg (PAINTCFG lines).
 * PAINT_COST: the costs (the fill, the views, the saves, the openings) as cost: lines. */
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
#include "os/mvx2info.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
int __mv_wm_titled(const char *t);
int __mv_wm_title_rect(const char *t, int32_t r[4]);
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
static void point(int x, int y, int buttons)
{
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
static int wx, wy, ww, wh;
static int win_once(const char *t, int w, int h)
{
	int32_t r[4];
	if (!__mv_wm_title_rect(t, r) || r[2] != w + 2 || r[3] != h + 26) return 0;
	wx = r[0]; wy = r[1]; ww = r[2]; wh = r[3];
	return 1;
}
static int win_of(const char *t, int w, int h)  /* the window titled t, its content w x h, within 5 s, staying 100 ms */
{
	for (int k = 0; k < 500; k++) {
		if (win_once(t, w, h)) {
			int x = wx, y = wy;
			quiet(100);
			if (win_once(t, w, h) && wx == x && wy == y) return 1;
		}
		quiet(10);
	}
	return 0;
}
#define CW 778
#define CH 496
#define CX 102                          /* the 640 x 400 canvas at 100 % in the content */
#define CY 15
#define PY (CH - 66)                    /* the palette */
static int mx, my;                      /* Paint's window */
static void at(int x, int y, int b) { point(mx + 1 + x, my + 25 + y, b); }
static void click(int x, int y) { at(x, y, 1); at(x, y, 0); quiet(250); }
static void rclick(int x, int y) { at(x, y, 2); at(x, y, 0); quiet(250); }
static void tool(int k) { click(4 + (k % 2) * 30 + 14, 6 + (k / 2) * 30 + 14); }   /* the panel's k-th button */
static void colour(int k, int right)  /* the palette's k-th */
{
	int x = 62 + (k % 14) * 20 + 8, y = PY + 4 + (k / 14) * 19 + 8;
	if (right) rclick(x, y); else click(x, y);
}
static void stroke(const int *xy, int n, int b)   /* canvas points, a button held */
{
	at(CX + xy[0], CY + xy[1], b);
	for (int k = 1; k < n; k++) at(CX + xy[2 * k], CY + xy[2 * k + 1], b);
	at(CX + xy[2 * n - 2], CY + xy[2 * n - 1], 0);
	quiet(300);
}
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(400); }
static void shot(const char *name, int x, int y, int w, int h)
{
	point(799, 599, 0);
	quiet(300);
	say("PAINTSHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static void shot_win(const char *name) { shot(name, mx, my, ww, wh); }
static void shot_held(const char *name)  /* a button held: the pointer stays (no cursor drawn: __mv_wm_no_cursor) */
{
	quiet(300);
	say("PAINTSHOT %s %d %d %d %d\n", name, mx, my, ww, wh);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static int titled(const char *t, int n)
{
	for (int k = 0; k < 500; k++) { if (__mv_wm_titled(t) == n) return 1; quiet(10); }
	return 0;
}
static char got[4096];
static const char *read_all(const char *p)
{
	got[0] = 0;
	int32_t fd = mv_open(p, MV_O_RDONLY, 0);
	if (fd < 0) return got;
	int32_t n = mv_read(fd, got, sizeof got - 1);
	mv_close(fd);
	got[n > 0 ? n : 0] = 0;
	return got;
}
static long size_of(const char *p)
{
	struct mv_stat st = { .size = sizeof st };
	return mv_stat(p, &st) == 0 ? (long)st.bytes : -1;
}
static void copy(const char *from, const char *to)   /* a file saved, kept as it is now */
{
	static char b[8192];
	int32_t i = mv_open(from, MV_O_RDONLY, 0), o = mv_open(to, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644), n;
	while (i >= 0 && o >= 0 && (n = mv_read(i, b, sizeof b)) > 0) mv_write(o, b, (uint32_t)n);
	if (i >= 0) mv_close(i);
	if (o >= 0) mv_close(o);
}
static int wait_cost(const char *what)  /* Paint wrote its cost of what: it has done it */
{
	for (int k = 0; k < 500; k++) { if (strstr(read_all("/disk/paint.cost"), what)) return 1; quiet(20); }
	return 0;
}
static void costs(void)                 /* PAINT_COST's lines: "what us" */
{
	read_all("/disk/paint.cost");
	for (char *l = got; *l; ) {
		char *nl = strchr(l, '\n');
		if (nl) *nl = 0;
		char *sp = strrchr(l, ' ');
		if (sp) { *sp = 0; say("cost: Paint, %s: %lu ms\n", l, strtoul(sp + 1, 0, 10) / 1000); }
		if (!nl) break;
		l = nl + 1;
	}
	mv_unlink("/disk/paint.cost");
}
static void *eaten[64];
static int neaten;
static void eat(uint32_t keep)          /* the memory taken so that no free piece is bigger than keep */
{
	struct mv_mem_info m = { .size = sizeof m };
	for (mv_mem_info(&m); m.sram_largest > keep && neaten < 64; mv_mem_info(&m))
		if (!(eaten[neaten] = mv_alloc(m.sram_largest - keep > 64 ? m.sram_largest - keep : 64, 0))) break;
		else neaten++;
	mv_mem_info(&m);
	say("memory: %lu free, the largest piece %lu\n", (unsigned long)m.sram_free, (unsigned long)m.sram_largest);
	check("  no piece for a 640 x 400 canvas", m.sram_largest < 640 * 400 * 2, 1);
}
static void eat_free(void) { while (neaten) mv_free(eaten[--neaten]); }
static void ask_answer(int b)           /* «Сохранить изменения?» (400 x 104, titled Рисовалка): button b (0 the right one) */
{
	int32_t r[4];
	check("  asked: «Рисовалка» 400 x 104", titled("Рисовалка", 1) && __mv_wm_title_rect("Рисовалка", r) && r[2] == 402 && r[3] == 130, 1);
	int x = r[0] + 1 + 400 - 14 - 90 - b * 100 + 45, y = r[1] + 25 + 104 - 40 + 12;
	point(x, y, 1);
	point(x, y, 0);
	quiet(300);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);
	mv_setenv("PAINT_COST", "/disk/paint.cost");
	const char *av[] = { "Paint.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Paint.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	uint64_t t0 = mv_time_us();
	mv_tid_t app = mv_exec(&x);
	int came = win_of("Без имени — Рисовалка", CW, CH);
	say("cost: Paint.mvx started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("Paint.mvx starts: 778 x 496, «Без имени — Рисовалка»", came, 1);
	if (!came) goto end;
	mx = wx; my = wy;
	char nm[64] = "";
	check("  its name in the language (the top bar): Рисовалка", mvx2_local_name("/disk/Programs/Paint.mvx", nm, sizeof nm) && !strcmp(nm, "Рисовалка"), 1);
	quiet(300);
	shot_win("p1");

	static const int pen[] = { 40, 40, 80, 60, 120, 50, 160, 90, 170, 30 };
	stroke(pen, 5, 1);
	check("a stroke: changed (*)", win_of("*Без имени — Рисовалка", CW, CH), 1);
	tool(1);                                /* the brush */
	click(33, 168 + 78 + 12);               /* 14 */
	colour(21, 0);                          /* blue */
	static const int br[] = { 40, 140, 120, 170, 200, 160, 300, 120 };
	stroke(br, 4, 1);
	tool(2);                                /* the spray, 14: a ring cursor */
	colour(16, 0);                          /* red */
	at(CX + 380, CY + 80, 1);
	quiet(300);
	at(CX + 420, CY + 100, 1);
	quiet(300);
	at(CX + 420, CY + 100, 0);
	quiet(300);
	shot_win("p2");

	tool(7);                                /* the rectangle */
	click(33, 168 + 52 + 12);               /* outline + inside */
	click(33, 168 + 90 + 22 + 10);          /* 3 thick */
	colour(7, 0);                           /* navy */
	colour(18, 1);                          /* the background yellow (the right button) */
	at(CX + 420, CY + 220, 1);
	at(CX + 500, CY + 260, 1);
	at(CX + 560, CY + 300, 1);
	quiet(300);
	shot_held("p3");                        /* being dragged: 420, 220 → 141 × 81 */
	at(CX + 560, CY + 300, 0);
	quiet(300);
	tool(8);                                /* the ellipse, filled, green */
	click(33, 168 + 26 + 12);
	colour(19, 0);
	static const int el[] = { 60, 250, 120, 300, 200, 330 };
	stroke(el, 3, 1);
	tool(6);                                /* the line, 5 thick, black */
	click(33, 168 + 44 + 10);
	colour(0, 0);
	static const int ln[] = { 230, 380, 400, 300, 600, 200 };
	stroke(ln, 3, 1);
	tool(9);                                /* the polygon: outline, 1 thick */
	click(33, 168 + 12);
	click(33, 168 + 90 + 10);
	click(CX + 250, CY + 200);
	click(CX + 330, CY + 170);
	click(CX + 380, CY + 230);
	at(CX + 300, CY + 262, 1); at(CX + 300, CY + 262, 0);
	at(CX + 300, CY + 262, 1); at(CX + 300, CY + 262, 0);   /* a double click: closed */
	quiet(300);
	tool(0);                                /* the pencil by the right button: the background colour (yellow) */
	static const int rp[] = { 560, 340, 600, 360, 630, 340 };
	stroke(rp, 3, 2);
	tool(4);                                /* the fill, orange, in the rectangle */
	colour(17, 0);
	click(CX + 490, CY + 260);
	tool(5);                                /* the pipette on the ellipse: green the main colour, the fill back */
	click(CX + 130, CY + 290);
	shot_win("p4");
	costs();

	keys("224 29 29u 224u");                /* Ctrl+Z: the fill undone */
	shot_win("p5");
	keys("224 28 28u 224u");                /* Ctrl+Y */
	keys("224 225 22 22u 225u 224u");       /* Ctrl+Shift+S */
	check("Ctrl+Shift+S: Save as", win_of("Сохранить как", 620, 394), 1);
	keys("40 40u");                         /* Enter: «Untitled.png» (О15.5: English in any locale) */
	check("saved: «Untitled.png — Рисовалка»", win_of("Untitled.png — Рисовалка", CW, CH), 1);
	check("  the file", size_of("/disk/Documents/Untitled.png") > 1000, 1);
	keys("224 225 22 22u 225u 224u");
	win_of("Сохранить как", 620, 394);
	keys("225 77 77u 225u");                /* Shift+End: all of the name */
	keys("5 5u 55 55u 5 5u"); keys("16 16u 19 19u 40 40u");   /* b.bmp, Enter */
	check("saved: «b.bmp — Рисовалка»", win_of("b.bmp — Рисовалка", CW, CH), 1);
	check("  640 x 400 x 3 + 54 bytes", size_of("/disk/Documents/b.bmp"), 640 * 400 * 3 + 54);
	copy("/disk/Documents/b.bmp", "/disk/first.bmp");   /* b.bmp is saved again later */
	shot("canvas", mx + 1 + CX, my + 25 + CY, 640, 400);
	costs();

	keys("224 33 33u 224u");                /* Ctrl+4: 400 % */
	check("Ctrl+4: drawn at 400 %", wait_cost("view 400"), 1);
	shot_win("p6");
	costs();
	keys("224 30 30u 224u");                /* Ctrl+1 */
	check("Ctrl+1: drawn at 100 %", wait_cost("view 100"), 1);
	costs();
	keys("67 67u");                         /* F10: Файл */
	shot("p7", 0, 0, 320, 260);             /* the menus: the top bar's */
	keys("41 41u");
	keys("67 67u 79 79u 81 81u 81 81u 40 40u");   /* Правка (on Отменить): Очистить, Размер холста… (Повторить off) */
	check("Правка — Размер холста…: its dialog", win_of("Размер холста", 360, 130), 1);
	shot("p8", wx, wy, ww, wh);
	keys("41 41u");
	check("  Esc: gone", titled("Размер холста", 0), 1);

	tool(0);
	click(CX + 600, CY + 20);               /* a dot */
	keys("224 17 17u 224u");                /* Ctrl+N: asked */
	titled("Рисовалка", 1);
	shot("p9", 0, 24, 800, 576);             /* the screen under the top bar (its clock: the time run) */
	keys("41 41u");                         /* Esc: no */
	check("  Esc: still *b.bmp", win_of("*b.bmp — Рисовалка", CW, CH), 1);
	keys("224 22 22u 224u");                /* Ctrl+S: b.bmp */
	check("Ctrl+S: saved, b.bmp", win_of("b.bmp — Рисовалка", CW, CH), 1);
	costs();
	keys("224 17 17u 224u");                /* Ctrl+N: no question */
	check("Ctrl+N: «Новый рисунок»", win_of("Новый рисунок", 360, 186), 1);
	shot("p10", wx, wy, ww, wh);
	point(wx + 1 + 100 + 39, wy + 25 + 80 + 12, 1);   /* 320 × 200 */
	point(wx + 1 + 100 + 39, wy + 25 + 80 + 12, 0);
	quiet(200);
	keys("40 40u");                         /* Создать */
	check("  untitled again", win_of("Без имени — Рисовалка", CW, CH), 1);
	check("pic.png to Paint (Files' way)", mv_app_open("/disk/Programs/Paint.mvx", "/disk/Documents/pic.png") > 0, 1);
	check("  opened: «pic.png — Рисовалка»", win_of("pic.png — Рисовалка", CW, CH), 1);
	check("  drawn", wait_cost("open"), 1);
	shot_win("p11");
	costs();
	/* О31: too little memory for a second canvas: the old one's place is used; not opened: the old picture back */
	check("Untitled.png (640 x 400)", mv_app_open("/disk/Programs/Paint.mvx", "/disk/Documents/Untitled.png") > 0, 1);
	check("  opened", win_of("Untitled.png — Рисовалка", CW, CH), 1);
	check("  drawn", wait_cost("open"), 1);
	costs();
	eat(300000);
	check("b.bmp, little memory", mv_app_open("/disk/Programs/Paint.mvx", "/disk/Documents/b.bmp") > 0, 1);
	check("  opened in the old canvas' place", win_of("b.bmp — Рисовалка", CW, CH), 1);
	check("  drawn", wait_cost("open"), 1);
	costs();
	eat(300000);
	check("cut.png (its half), little memory", mv_app_open("/disk/Programs/Paint.mvx", "/disk/Documents/cut.png") > 0, 1);
	check("  said", titled("Рисовалка", 1), 1);
	keys("41 41u");
	check("  still b.bmp", titled("Рисовалка", 0) && win_of("b.bmp — Рисовалка", CW, CH), 1);
	shot_win("p12");
	check("big.png, little memory", mv_app_open("/disk/Programs/Paint.mvx", "/disk/Documents/big.png") > 0, 1);
	check("  said", titled("Рисовалка", 1), 1);
	shot_win("p13");                        /* in words, over b.bmp */
	keys("41 41u");
	check("  still b.bmp", titled("Рисовалка", 0) && win_of("b.bmp — Рисовалка", CW, CH), 1);
	tool(0);
	click(CX + 600, CY + 40);               /* a dot: it draws on */
	check("  a dot: changed", win_of("*b.bmp — Рисовалка", CW, CH), 1);
	shot_win("p14");
	keys("224 22 22u 224u");                /* Ctrl+S */
	check("  saved", win_of("b.bmp — Рисовалка", CW, CH), 1);
	costs();
	eat_free();
	check("big.png (1024 x 700)", mv_app_open("/disk/Programs/Paint.mvx", "/disk/Documents/big.png") > 0, 1);
	int big = 0;
	for (int k = 0; k < 6 && !big; k++) big = win_of("big.png — Рисовалка", CW, CH);   /* 30 s: decoded, reduced */
	check("  opened reduced", big, 1);
	check("  drawn", wait_cost("open"), 1);
	costs();
	keys("224 22 22u 224u");                /* Ctrl+S: a name asked (it would be smaller) */
	check("  Ctrl+S: Save as", win_of("Сохранить как", 620, 394), 1);
	keys("41 41u");
	titled("Сохранить как", 0);
	click(CX + 300, CY + 100);              /* a dot: changed */
	at(CW - 12, -13, 1);                    /* the close button */
	at(CW - 12, -13, 0);
	quiet(300);
	ask_answer(1);                          /* Не сохранять */
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
	check("closed, «Не сохранять»: ended", __mv_alive(app), 0);
	check("  big.png kept", size_of("/disk/Documents/big.png") > 0, 1);
	read_all("/disk/System/Settings/paint.cfg");
	for (char *l = got; *l; ) {
		char *nl = strchr(l, '\n');
		if (nl) *nl = 0;
		say("PAINTCFG %s\n", l);
		if (!nl) break;
		l = nl + 1;
	}
end:
	say("B1PAINT END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
