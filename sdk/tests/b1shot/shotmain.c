/* Б1.7 b1shot: OS-API 73 (wm 30 mv_screen_grab, 31 mv_win_at, wm's PrtSc keys) and Screenshot.mvx («Снимок экрана»,
 * sketch docs/sketches/b17-shot.png) on the fonts' disk in Russian, the Calculator open (SC_DUMP: its state after every
 * action, SC_COST: the times). Pictures are compared by shotcheck.py: "SAME <file> <frame> x y w h m" - a file taken
 * out of the disk (SHOTFILE) or saved here = the emulator's frame there (RGB565), m pixels in from the edges:
 *  0) mv_screen_grab by this task (no windows of its own) = the frame g1; with the Calculator's menu open = g2; with
 *     the pointer (MV_GRAB_CURSOR) = g3; a part into a small surface = the whole one's part; the wrong surfaces;
 *     mv_win_at: the Calculator, its rectangle and name; the desktop: none;
 *  1) PrtSc: started with "screen", saved at once = g1 (under the top bar), the picture's window (s1, sketch D);
 *     closed: the program ends;
 *  2) Alt+PrtSc: the focused window (the Calculator) = g1's part; «Новый снимок»: the window (s2, sketch A);
 *  3) «Окно», Снять: the frozen screen, the Calculator lit under the pointer (s3, sketch B), clicked: = its lit part;
 *  4) «Область», BMP: drawn, a handle and the inside dragged (s4, sketch C), Enter: = s4's part (inside the handles);
 *     Esc in the picker: back to the window; the File menu (s5, sketch E);
 *  5) PrtSc while it runs (MV_EV_OPEN): its windows left out (= g1); «Открыть в Рисовалке», «Показать в папке»: the
 *     programs started with the file / the folder (stand-ins: copies of the Calculator);
 *  6) another folder typed: made; closed: screenshot.cfg (CFG lines) against ref/screenshot.cfg; started again: as it
 *     ended;
 *  7) a translucent ARGB4444 window of this task's: PrtSc = the frame (the CPU's mix as the compositor's).
 * Step 0 also: a copy of the Calculator dragged off it (two windows, one baked with its shadow) = the frame g4;
 * step 4: Alt+PrtSc on its own window picks a window, Shift+PrtSc an area. SC_NOW: the files' time fixed. */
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
#include "os/mvx2info.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern uint32_t __mv_wm_grab_us;
extern const char *const *__mv_wm_run_env;
int __mv_wm_title_rect(const char *t, int32_t r[4]);
const char *__mv_wm_bar_name(void);
#define CW 378
#define CH 290
#define RW 578
#define RH 426
#define TAKE_X (CW - 124 + 50)                  /* «Снять» */
#define TAKE_Y (CH - 40 + 12)
static int bad;
static void say(const char *f, ...)
{
	char b[700];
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
static int wx, wy, ww, wh;              /* the window found: outer */
static int win_once(const char *t, int w, int h)
{
	int32_t r[4];
	if (!__mv_wm_title_rect(t, r) || (w && (r[2] != w + 2 || r[3] != h + 26))) return 0;
	wx = r[0]; wy = r[1]; ww = r[2]; wh = r[3];
	return 1;
}
static int win_of(const char *t, int w, int h)  /* the window titled t (its content w x h; 0: any), within 6 s, staying 100 ms */
{
	for (int k = 0; k < 600; k++) {
		if (win_once(t, w, h)) {
			int x = wx, y = wy;
			quiet(100);
			if (win_once(t, w, h) && wx == x && wy == y) return 1;
		}
		quiet(10);
	}
	return 0;
}
static mv_tid_t app;
static mv_tid_t find_proc(const char *path)    /* a running process of that program, 0: none */
{
	uint32_t t[64];
	int32_t n = mv_task_list(t, 64);
	char p[300];
	for (int32_t k = 0; k < n; k++)
		if (mv_proc_path((mv_tid_t)t[k], p, sizeof p) >= 0 && !strcmp(p, path)) return (mv_tid_t)t[k];
	return 0;
}
static void settled(void)               /* the program idle (its time not growing for 300 ms) */
{
	mv_tid_t a = app ? app : find_proc("/disk/Programs/Screenshot.mvx");
	uint64_t us = ~0ull;
	int still = 0;
	for (int k = 0; k < 100 && still < 3; k++) {
		quiet(100);
		struct mv_task_info ti = { .size = sizeof ti };
		if (!a || mv_task_info(a, &ti)) return;
		still = ti.cpu_us == us ? still + 1 : 0;
		us = ti.cpu_us;
	}
}
static void click_b(int x, int y, int b) { point(wx + 1 + x, wy + 25 + y, b); point(wx + 1 + x, wy + 25 + y, 0); quiet(150); settled(); }
static void click(int x, int y) { click_b(x, y, 1); }
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(150); settled(); }
static void frame(const char *name) { say("EMU SHOTS 1 %s\n", name); quiet(400); }
static void shot(const char *name, int x, int y, int w, int h)
{
	settled();
	say("SHOT %s %d %d %d %d\n", name, x, y, w, h);
	frame(name);
}
static int get(const char *p, char *b, int n)
{
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), k = fd < 0 ? 0 : mv_read(fd, b, (uint32_t)n - 1);
	if (fd >= 0) mv_close(fd);
	b[k > 0 ? k : 0] = 0;
	return k > 0 ? k : 0;
}

/* the dump: "mode=… what=… … main=… hover=…<TAB>folder=…<TAB>file=…<TAB>info=…\n" */
static char dmp[1000];
static void dump_get(void)
{
	dmp[0] = ' ';
	for (int k = 0; k < 40; k++) {
		get("/disk/sc.dump", dmp + 1, sizeof dmp - 1);
		if (strstr(dmp, "\tinfo=") && strchr(dmp, '\n')) return;
		quiet(25);
	}
}
static const char *val(const char *key)
{
	static char v[400];
	char k[24];
	int text = !strcmp(key, "hover") || !strcmp(key, "folder") || !strcmp(key, "file") || !strcmp(key, "info") || !strcmp(key, "shown");
	snprintf(k, sizeof k, "%c%s=", text && strcmp(key, "hover") ? '\t' : ' ', key);
	const char *p = strstr(dmp, k);
	v[0] = 0;
	if (!p) return v;
	p += strlen(k);
	int n = 0;
	while (p[n] && p[n] != '\n' && p[n] != '\t' && (text || p[n] != ' ') && n < (int)sizeof v - 1) { v[n] = p[n]; n++; }
	v[n] = 0;
	return v;
}
static long num(const char *key) { dump_get(); long v = 0; sscanf(val(key), "%ld", &v); return v; }
static int is(const char *key, const char *want)
{
	dump_get();
	int r = !strcmp(val(key), want);
	if (!r) say("  %s: \"%s\"\n", key, val(key));
	return r;
}
static int starts(const char *key, const char *want) { dump_get(); return !strncmp(val(key), want, strlen(want)); }
static int mode_is(const char *m)       /* the program's mode, within 30 s (a PNG saved: seconds) */
{
	for (int k = 0; k < 600; k++) { dump_get(); if (!strcmp(val("mode"), m)) return 1; quiet(50); }
	say("  mode: \"%s\"\n", val("mode"));
	return 0;
}
static long cost(const char *what)
{
	char b[200], k[20];
	long us = -1;
	get("/disk/sc.cost", b, sizeof b);
	snprintf(k, sizeof k, "%s ", what);
	const char *p = strstr(b, k);
	if (p) sscanf(p + strlen(k), "%ld", &us);
	return us;
}
static void dump_clear(void)            /* emptied: the next run's */
{
	int32_t fd = mv_open("/disk/sc.dump", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) mv_close(fd);
}
static int result_win(void)             /* the picture's window: titled as its file, within 6 s */
{
	if (!mode_is("result")) return 0;
	dump_get();
	const char *f = strrchr(val("file"), '/');
	if (!win_of(f ? f + 1 : "?", RW, RH)) { say("  no window \"%s\"\n", f ? f + 1 : "?"); return 0; }
	return 1;
}
static int nfile;
static void file_out(const char *path, const char *frame_, int x, int y, int w, int h, int m)   /* compared by shotcheck.py */
{
	char local[16];
	snprintf(local, sizeof local, "f%d.%s", ++nfile, strstr(path, ".bmp") ? "bmp" : "png");
	say("SHOTFILE %s %s\n", local, path + 5);   /* the path on the disk without /disk */
	say("SAME %s %s %d %d %d %d %d\n", local, frame_, x, y, w, h, m);
}
static void mem(const char *when)
{
	struct mv_mem_info mi = { .size = sizeof mi };
	mv_mem_info(&mi);
	say("mem: %s: SRAM free %lu KB, video free %lu KB\n", when, (unsigned long)(mi.sram_free / 1024), (unsigned long)(mi.vram_free / 1024));
}
static int wins_n(void)                 /* shown windows of others (the test's own: none) on the screen */
{
	int n = 0;
	mv_rect_t o;
	for (int y = 30; y < 560; y += 6)       /* each distinct window found by a scan of the middle column and a row */
		for (int x = 100; x < 700; x += 150) {
			if (mv_win_at(x, y, &o, 0, 0)) continue;
			static int16_t seen[8][2];
			int k = 0;
			while (k < n && !(seen[k][0] == o.x && seen[k][1] == o.y)) k++;
			if (k == n && n < 8) { seen[n][0] = o.x; seen[n][1] = o.y; n++; }
		}
	return n;
}
static void close_btn(void) { point(wx + ww - 1 - 12, wy + 12, 1); point(wx + ww - 1 - 12, wy + 12, 0); quiet(150); }
static int gone(mv_tid_t t) { for (int k = 0; k < 300 && __mv_alive(t); k++) quiet(10); return !__mv_alive(t); }

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);
	mv_setenv("SC_DUMP", "/disk/sc.dump");
	mv_setenv("SC_COST", "/disk/sc.cost");
	mv_setenv("SC_NOW", "1797012084");     /* 2026-12-11 18:01:24: the files' names as the references */
	static const char *const env[] = { "SC_DUMP=/disk/sc.dump", "SC_COST=/disk/sc.cost", "SC_NOW=1797012084", 0 };
	__mv_wm_run_env = env;                  /* for Screenshot.mvx started by wm's PrtSc keys */
	mem("before");

	/* the Calculator: a window on the screen (focused: on a hardware layer, its shadow) */
	const char *cav[] = { "Calculator.mvx", 0 };
	struct mv_exec cx = { sizeof cx, "/disk/Programs/Calculator.mvx", cav, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&cx);
	check("Calculator.mvx starts", win_of("Калькулятор", 260, 388), 1);
	mv_tid_t calc = app;
	int cwx = wx, cwy = wy, cww = ww, cwh = wh;
	settled();
	app = 0;

	/* 0) the OS-API itself */
	struct mv_mem_info m0 = { .size = sizeof m0 }, m1 = { .size = sizeof m1 };
	mv_mem_info(&m0);
	mv_surface_t *g = mv_surface_new(800, 600, MV_FMT_RGB565, 0);
	check("mv_screen_grab: the whole screen", mv_screen_grab(g, 0, 0, 0, 0), 0);
	say("cost: mv_screen_grab of the screen (the Calculator): %lu us\n", (unsigned long)__mv_wm_grab_us);
	frame("g1");
	check("  saved by this task", mv_image_save(g, "/disk/grab1.png"), 0);
	file_out("/disk/grab1.png", "g1", 0, 0, 800, 600, 0);
	mv_surface_t *part = mv_surface_new(100, 80, MV_FMT_RGB565, 0);
	check("  a part into a small surface at 10, 5", mv_screen_grab(part, 10, 5, &(mv_rect_t){ (int16_t)cwx, (int16_t)cwy, 90, 75 }, 0), 0);
	static uint16_t a[90], b_[90];
	int same = 1;
	for (int y = 0; y < 75; y++) {
		mv_get(part, &(mv_rect_t){ 10, (int16_t)(5 + y), 90, 1 }, a, sizeof a);
		mv_get(g, &(mv_rect_t){ (int16_t)cwx, (int16_t)(cwy + y), 90, 1 }, b_, sizeof b_);
		same &= !memcmp(a, b_, sizeof a);
	}
	check("    = the whole one's part", same, 1);
	mv_surface_t *s4 = mv_surface_new(100, 80, MV_FMT_ARGB4444, 0);
	check("  NULL: MV_EINVAL", mv_screen_grab(0, 0, 0, 0, 0), MV_EINVAL);
	check("  an ARGB4444 surface: MV_EINVAL", mv_screen_grab(s4, 0, 0, 0, 0), MV_EINVAL);
	check("  a rectangle off the screen: MV_EINVAL", mv_screen_grab(part, 0, 0, &(mv_rect_t){ 900, 0, 10, 10 }, 0), MV_EINVAL);
	mv_surface_free(s4);
	mv_surface_free(part);
	mv_rect_t o = { 0, 0, 0, 0 };
	char nm[64] = "";
	check("mv_win_at in the Calculator's title", mv_win_at(cwx + 40, cwy + 10, &o, nm, sizeof nm), 0);
	check("  its outer rectangle", o.x == cwx && o.y == cwy && o.w == cww && o.h == cwh, 1);
	check("  its program's name: Калькулятор", !strcmp(nm, "Калькулятор"), 1);
	char small[5];
	check("  a short buffer: cut", mv_win_at(cwx + 40, cwy + 10, 0, small, sizeof small) == 0 && strlen(small) == 4, 1);
	check("mv_win_at on the desktop: MV_ENOENT", mv_win_at(30, 300, &o, nm, sizeof nm), MV_ENOENT);
	keys("67 67u");                                                 /* F10: the Calculator's first menu */
	check("  with its menu open", mv_screen_grab(g, 0, 0, 0, 0), 0);
	frame("g2");
	mv_image_save(g, "/disk/grab2.png");
	file_out("/disk/grab2.png", "g2", 0, 0, 800, 600, 0);
	keys("41 41u");
	__mv_wm_no_cursor = 0;                                          /* the pointer shown: over the Calculator */
	point(cwx + 100, cwy + 200, 0);
	point(cwx + 101, cwy + 201, 0);
	quiet(100);
	check("  with the pointer (MV_GRAB_CURSOR)", mv_screen_grab(g, 0, 0, 0, MV_GRAB_CURSOR), 0);
	frame("g3");
	mv_image_save(g, "/disk/grab3.png");
	file_out("/disk/grab3.png", "g3", 0, 0, 800, 600, 0);
	__mv_wm_no_cursor = 1;
	point(790, 590, 0);
	point(791, 591, 0);
	quiet(100);
	mv_surface_free(g);
	mv_mem_info(&m1);
	check("  six grabs: no memory kept (SRAM, video)", m1.sram_free == m0.sram_free && m1.vram_free == m0.vram_free, 1);
	if (m1.vram_free != m0.vram_free || m1.sram_free != m0.sram_free)
		say("  SRAM %ld, video %ld bytes\n", (long)(m1.sram_free - m0.sram_free), (long)(m1.vram_free - m0.vram_free));

	/* two windows of others, one over the other (a copy of the Calculator dragged by its title): the lower baked
	 * with its shadow, the upper's shadow over it, the order */
	const char *pav[] = { "Paint.mvx", 0 };
	struct mv_exec px = { sizeof px, "/disk/Programs/Paint.mvx", pav, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&px);
	mv_tid_t p2 = app;
	mv_rect_t o2 = { 0, 0, 0, 0 };
	quiet(500);
	settled();                              /* its window drawn: the process idle */
	mv_win_at(400, 300, &o2, 0, 0);
	point(o2.x + 60, o2.y + 12, 0);
	point(o2.x + 60, o2.y + 12, 1);
	point(o2.x - 90, o2.y + 52, 1);
	point(o2.x - 90, o2.y + 52, 0);
	point(790, 590, 0);
	settled();
	mv_rect_t o3;
	check("a copy of the Calculator dragged off it: two windows", wins_n(), 2);
	check("  dragged by -150, +40", mv_win_at(o2.x - 140, o2.y + 50, &o3, 0, 0) == 0 && o3.x == o2.x - 150 && o3.y == o2.y + 40, 1);
	g = mv_surface_new(800, 600, MV_FMT_RGB565, 0);
	check("  mv_screen_grab: two windows", mv_screen_grab(g, 0, 0, 0, 0), 0);
	frame("g4");
	mv_image_save(g, "/disk/grab4.png");
	file_out("/disk/grab4.png", "g4", 0, 0, 800, 600, 0);
	mv_task_kill(p2);
	gone(p2);
	app = 0;
	quiet(300);
	mv_surface_free(g);

	/* 1) PrtSc: the whole screen at once */
	keys("70 70u");
	check("PrtSc: Screenshot.mvx started, the picture's window", result_win(), 1);
	app = find_proc("/disk/Programs/Screenshot.mvx");
	check("  its process", app != 0, 1);
	settled();
	check("  saved at once, the window (A) not opened", mode_is("result") && num("main") == 0, 1);
	check("  /disk/Documents/Screenshots/Screenshot 2026-12-11 18-01-24.png", is("file", "/disk/Documents/Screenshots/Screenshot 2026-12-11 18-01-24.png"), 1);
	check("  its bytes", num("bytes") > 1000, 1);
	check("  «Весь экран, 800 × 600, … КБ · сохранён в …»", starts("info", "Весь экран, 800 × 600, "), 1);
	char f1[300];
	dump_get();
	snprintf(f1, sizeof f1, "%s", val("file"));
	file_out(f1, "g1", 0, 24, 800, 576, 0);                         /* under the top bar (its clock) */
	char nm2[64] = "";
	check("  its name in the language: Снимок экрана", mvx2_local_name("/disk/Programs/Screenshot.mvx", nm2, sizeof nm2) && !strcmp(nm2, "Снимок экрана"), 1);
	say("cost: grab %ld us, save %ld us, the picture reduced %ld us\n", cost("grab"), cost("save"), cost("preview"));
	shot("s1", wx, wy, ww, wh);
	close_btn();
	check("its close button: the program ended (started by the key)", gone(app), 1);
	app = 0;
	dump_clear();

	/* 2) Alt+PrtSc: the focused window */
	keys("226 70 70u 226u");
	check("Alt+PrtSc: the picture's window", result_win(), 1);
	app = find_proc("/disk/Programs/Screenshot.mvx");
	settled();
	check("  the Calculator's rectangle, «Окно «Калькулятор», …»", num("rect") == cwx && starts("info", "Окно «Калькулятор», "), 1);
	check("  the same second: «Screenshot 2026-12-11 18-01-24 (2).png»", is("file", "/disk/Documents/Screenshots/Screenshot 2026-12-11 18-01-24 (2).png"), 1);
	dump_get();
	snprintf(f1, sizeof f1, "%s", val("file"));
	file_out(f1, "g1", cwx, cwy, cww, cwh, 0);
	click(RW - 134 + 60, RH - 40 + 12);                             /* «Новый снимок» */
	check("«Новый снимок»: the window (A)", win_of("Снимок экрана", CW, CH) && mode_is("main") && num("main") == 1, 1);
	settled();
	shot("s2", wx, wy, ww, wh);

	/* 3) «Окно»: a click on the Calculator */
	int mx = wx, my = wy;
	click(30, 36 + 24 + 10);                                        /* the radio «Окно» */
	check("«Окно» chosen", num("what"), 1);
	keys("40 40u");                                                 /* Enter: «Снять» */
	check("Enter: the picker", mode_is("pick"), 1);
	point(cwx + 130, cwy + 200, 0);
	point(cwx + 131, cwy + 201, 0);
	quiet(200);
	settled();
	check("  the Calculator lit under the pointer", is("hover", "Калькулятор"), 1);
	say("cost: the picker shown %ld us, a window lit %ld us\n", cost("picker"), cost("lit"));
	say("SHOT s3 0 0 800 600\n");
	frame("s3");
	point(cwx + 131, cwy + 201, 1);
	point(cwx + 131, cwy + 201, 0);
	check("  clicked: the picture's window", result_win(), 1);
	settled();
	check("  the Calculator's rectangle", starts("info", "Окно «Калькулятор», 262 × 414"), 1);
	dump_get();
	snprintf(f1, sizeof f1, "%s", val("file"));
	file_out(f1, "s3", cwx, cwy, cww, cwh, 0);

	/* 4) «Область», BMP */
	click(RW - 134 + 60, RH - 40 + 12);
	check("«Новый снимок»: the window (A) where it was", win_of("Снимок экрана", CW, CH) && wx == mx && wy == my, 1);
	settled();
	click(30, 36 + 48 + 10);
	click(100 + 45, 230 + 12);                                      /* the format's drop */
	keys("81 81u 81 81u 40 40u");                                   /* BMP */
	check("«Область», BMP", num("what") * 10 + num("format"), 21);
	click(TAKE_X, TAKE_Y);                                          /* «Снять» (Enter: the drop's) */
	check("«Снять»: the picker for an area", mode_is("area"), 1);
	point(300, 200, 0);
	point(300, 200, 1);
	point(400, 300, 1);
	point(500, 350, 1);
	point(500, 350, 0);
	settled();
	check("  drawn: 300, 200, 201 x 151", is("rect", "300,200,201,151"), 1);
	point(500, 350, 1);                                             /* the bottom right handle */
	point(520, 360, 1);
	point(520, 360, 0);
	settled();
	check("  its corner dragged: 221 x 161", is("rect", "300,200,221,161"), 1);
	point(400, 280, 1);                                             /* inside: all moved */
	point(350, 260, 1);
	point(350, 260, 0);
	settled();
	check("  moved by -50, -20", is("rect", "250,180,221,161"), 1);
	shot("s4", 0, 0, 800, 600);
	keys("40 40u");
	check("Enter: the picture's window", result_win(), 1);
	settled();
	check("  a .bmp, «Область, 221 × 161, …»", strstr(val("file"), ".bmp") != 0 && starts("info", "Область, 221 × 161, "), 1);
	check("  its bytes: 54 + 161 rows of 664", num("bytes"), 54 + 161 * 664);
	say("cost: an area 221 x 161 saved as BMP: %ld us\n", cost("save"));
	dump_get();
	snprintf(f1, sizeof f1, "%s", val("file"));
	file_out(f1, "s4", 250, 180, 221, 161, 4);                      /* inside the handles and the frame */
	click(RW - 134 + 60, RH - 40 + 12);
	check("«Новый снимок»", win_of("Снимок экрана", CW, CH), 1);
	settled();
	click(TAKE_X, TAKE_Y);
	check("«Снять»: the picker", mode_is("area"), 1);
	keys("41 41u");
	check("Esc: back to the window (A), nothing taken", win_of("Снимок экрана", CW, CH) && mode_is("main"), 1);
	settled();
	keys("226 70 70u 226u");
	check("Alt+PrtSc on its own window: the window picked", mode_is("pick"), 1);
	keys("41 41u");
	check("  Esc: back", win_of("Снимок экрана", CW, CH) && mode_is("main"), 1);
	settled();
	keys("225 70 70u 225u");
	check("Shift+PrtSc: an area", mode_is("area"), 1);
	keys("41 41u");
	check("  Esc: back", win_of("Снимок экрана", CW, CH) && mode_is("main"), 1);
	settled();
	keys("67 67u");                                                 /* F10: Файл */
	shot("s5", 140, 0, wx + ww - 140, wy + wh);                     /* the menu at Файл (x 146) and the window */
	keys("41 41u");

	/* 5) PrtSc while it runs: its windows left out */
	keys("70 70u");
	check("PrtSc while it runs: the picture's window", result_win(), 1);
	settled();
	check("  the whole screen", starts("info", "Весь экран, 800 × 600, ") && strstr(val("file"), ".bmp") != 0, 1);
	say("cost: the screen saved as BMP: %ld us\n", cost("save"));
	dump_get();
	snprintf(f1, sizeof f1, "%s", val("file"));
	say("SHOTFILE f%d.bmp %s\n", ++nfile, f1 + 5);                  /* the Calculator only, unfocused now: as g1 but its title */
	say("SAME f%d.bmp g1 0 %d 800 %d 0\n", nfile, cwy + 26, cwh - 26 + 12);   /* (the Dock has its icon now) */
	click(14 + 70, RH - 40 + 12);                                   /* «Открыть в Рисовалке» */
	mv_tid_t p = 0;
	for (int k = 0; k < 100 && !(p = find_proc("/disk/Programs/Paint.mvx")); k++) quiet(20);
	check("«Открыть в Рисовалке»: Paint.mvx started", p != 0, 1);
	if (p) { mv_task_kill(p); gone(p); }
	quiet(300);                                                     /* its window gone from wm */
	check("  the picture's window back on top", result_win(), 1);
	click(172 + 60, RH - 40 + 12);                                  /* «Показать в папке» */
	p = 0;
	for (int k = 0; k < 100 && !(p = find_proc("/disk/Programs/Files.mvx")); k++) quiet(20);
	check("«Показать в папке»: Files.mvx started", p != 0, 1);
	dump_get();
	check("  with the file (its folder, it selected)", is("shown", f1), 1);
	quiet(300);
	point(wx + 40, wy + 12, 1);                                     /* its title: over the stand-in's window */
	point(wx + 40, wy + 12, 0);
	quiet(150);
	settled();
	click(172 + 60, RH - 40 + 12);                                  /* again, Files running: the folder */
	quiet(300);
	dump_get();
	check("  again, Files running: the folder (a file would be opened)", is("shown", "/disk/Documents/Screenshots"), 1);
	while ((p = find_proc("/disk/Programs/Files.mvx"))) { mv_task_kill(p); gone(p); }   /* the stand-in takes no
	                                                                * requests (no mv_win_opens): wm started a second */
	quiet(300);
	result_win();
	point(wx + 40, wy + 12, 1);                                     /* the focus: the stand-in raised by the request had it */
	point(wx + 40, wy + 12, 0);
	quiet(150);
	settled();
	keys("224 6 6u 224u");                                          /* Ctrl+C: the path */
	char cb[300];
	int32_t n = mv_clip_get("text/plain;charset=utf-8", cb, sizeof cb - 1);
	cb[n > 0 && n < (int32_t)sizeof cb ? n : 0] = 0;
	check("Ctrl+C: the file's path in the clipboard", !strcmp(cb, f1), 1);

	/* 6) another folder; the settings */
	click(RW - 134 + 60, RH - 40 + 12);
	check("«Новый снимок»", win_of("Снимок экрана", CW, CH), 1);
	settled();
	click(30, 36 + 10);                                             /* «Весь экран» */
	click(150, 196 + 12);                                           /* the folder's field */
	keys("224 4 4u 224u");                                          /* Ctrl+A */
	mv_clip_put("text/plain;charset=utf-8", "/disk/Мои", 12);
	keys("224 25 25u 224u");                                        /* Ctrl+V */
	click(100 + 45, 230 + 12);
	keys("81 81u 40 40u");                                          /* the list opens with no row: Down = its first, PNG */
	click(TAKE_X, TAKE_Y);
	check("another folder: made, saved there", result_win() && starts("file", "/disk/Мои/Screenshot ") && num("format") == 0, 1);
	settled();
	struct mv_stat st = { .size = sizeof st };
	check("  /disk/Мои is a folder", mv_stat("/disk/Мои", &st) == 0 && (st.mode & MV_S_IFDIR), 1);
	close_btn();
	check("the picture's window closed: back to the window (A)", win_of("Снимок экрана", CW, CH) && mode_is("main"), 1);
	settled();
	close_btn();
	check("its close button: ended", gone(app), 1);
	static char t[600];
	n = get("/disk/System/Settings/screenshot.cfg", t, sizeof t);
	check("  screenshot.cfg written", n > 0, 1);
	for (char *q = t, *e; *q; q = e + 1) {
		if (!(e = strchr(q, '\n'))) break;
		*e = 0;
		say("CFG %s\n", q);
	}
	dump_clear();
	const char *av[] = { "Screenshot.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Screenshot.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	app = mv_exec(&x);
	check("started again: the window (A)", win_of("Снимок экрана", CW, CH), 1);
	settled();
	check("  as it ended: the screen, PNG, /disk/Мои", num("what") == 0 && num("format") == 0 && is("folder", "/disk/Мои"), 1);
	close_btn();
	check("  closed: ended", gone(app), 1);

	/* 7) this task's windows (another program's for Screenshot.mvx: in its picture): an ARGB4444 one, the pixels'
	 * alpha a ramp; an RGB565 one with its frame, the window's alpha 160. PrtSc: the CPU's mix = the compositor's */
	app = 0;
	dump_clear();
	struct mv_win_new tn = { sizeof tn, "a", 40, 60, 200, 120, 0, MV_FMT_ARGB4444, 200, 0, 0 };   /* < 255: the CPU mixes it */
	mv_win_t *tw = mv_win_open(&tn);
	mv_surface_t *ts = tw ? mv_win_surface(tw) : 0;
	struct mv_win_new hn = { sizeof hn, "Полупрозрачное", 520, 330, 220, 140, MV_WIN_DECOR, MV_FMT_RGB565, 160, 0, 0 };
	mv_win_t *hw = mv_win_open(&hn);
	mv_surface_t *hs = hw ? mv_win_surface(hw) : 0;
	check("an ARGB4444 window and an RGB565 one of alpha 160 opened", ts && hs, 1);
	if (ts && hs) {
		static uint16_t row[220];
		for (int y = 0; y < 120; y++) {
			for (int x = 0; x < 200; x++)   /* alpha 0 .. 15 across, red down, green across, blue in squares */
				row[x] = (uint16_t)((x * 16 / 200) << 12 | (y * 16 / 120) << 8 | (x * 16 / 200 ^ 15) << 4 | (((x / 20 + y / 20) & 1) ? 15 : 3));
			mv_put(ts, 0, y, row, 200, 1, sizeof row, MV_FMT_ARGB4444);
		}
		for (int y = 0; y < 140; y++) {
			for (int x = 0; x < 220; x++) row[x] = (uint16_t)((x * 32 / 220) << 11 | (y * 64 / 140) << 5 | (((x / 22 + y / 14) & 1) ? 31 : 0));
			mv_put(hs, 0, y, row, 220, 1, sizeof row, MV_FMT_RGB565);
		}
		mv_win_update(tw, 0);
		mv_win_update(hw, 0);
	}
	quiet(300);
	mv_surface_t *own = mv_surface_new(200, 120, MV_FMT_RGB565, 0);
	check("mv_screen_grab by this task: its own windows left out", mv_screen_grab(own, 0, 0, &(mv_rect_t){ 40, 60, 200, 120 }, 0), 0);
	mv_image_save(own, "/disk/grab7.png");
	mv_surface_free(own);
	file_out("/disk/grab7.png", "g1", 40, 60, 200, 120, 0);   /* the desktop there, as in g1 */
	check("mv_win_at on its own window: MV_ENOENT", mv_win_at(100, 100, 0, 0, 0), MV_ENOENT);
	frame("e1");
	keys("70 70u");
	check("PrtSc over it: the picture's window", result_win(), 1);
	app = find_proc("/disk/Programs/Screenshot.mvx");
	settled();
	dump_get();
	char f7[300];
	snprintf(f7, sizeof f7, "%s", val("file"));
	file_out(f7, "e1", 0, 24, 800, 576, 0);
	close_btn();
	check("  closed: ended", gone(app), 1);
	if (tw) mv_win_close(tw);
	if (hw) mv_win_close(hw);
	mv_task_kill(calc);
	gone(calc);
	mem("after");
	say("B1SHOT END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
