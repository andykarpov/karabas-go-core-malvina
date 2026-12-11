/* Б1.6 b1chars: CharMap.mvx («Таблица символов», sketch docs/sketches/b16-chars.png) on the fonts' disk in Russian, no
 * charmap.cfg (CM_DUMP: its state after every action, CM_COST: the last drawing's time):
 *  1) the defaults: Liberation Sans 16, all characters, A; the group Кириллица (a click on the list); «Жёлты» pasted
 *     into the line (Ctrl+V in the field); a click on Ж, Down Down Right x3: й, Enter: «Жёлтый»; back to Ж (ch1, sketch A);
 *  2) the family drop: Liberation Mono (its loupe 16 px x4); Псевдографика; Ctrl+F 256c Enter: ╬; Очистить, ╬ Enter,
 *     Left Enter: «╬╫» (ch2, sketch B);
 *  3) Liberation Sans again, all characters; Ctrl+F 2192 (ch3), Enter: → (ch4, sketch C); Ctrl+F zz: not found, Esc;
 *  4) the right button on →: the menu (ch5, sketch D), «Копировать код»: U+2192 in the clipboard; Ctrl+C: →;
 *     Ctrl+Shift+C: the line; in the field Ctrl+A Ctrl+C: its selection; the menu's «как &#…;»;
 *  5) Латиница-1, é clicked, F10 Right: the menu Правка (ch6, sketch E);
 *  6) all characters: Home, PgDn (scrolled a row), End (the last row), the wheel, a typed «a»;
 *  7) the close button: charmap.cfg (CMCFG lines) against ref/charmap.cfg; started again: as it ended.
 * Frames: charcheck.py against ref/ (cropped by CHSHOT x y w h). */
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
int __mv_wm_titled(const char *t);
int __mv_wm_title_rect(const char *t, int32_t r[4]);
const char *__mv_wm_bar_name(void);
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
	if (!__mv_wm_title_rect(t, r) || r[2] != w + 2 || r[3] != h + 26) return 0;
	wx = r[0]; wy = r[1]; ww = r[2]; wh = r[3];
	return 1;
}
static int win_of(const char *t, int w, int h)  /* the window titled t, its content w x h, within 3 s, staying 100 ms */
{
	for (int k = 0; k < 300; k++) {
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
static void settled(void)               /* the program idle (its time not growing for 300 ms) */
{
	uint64_t us = ~0ull;
	int still = 0;
	for (int k = 0; k < 100 && still < 3; k++) {
		quiet(100);
		struct mv_task_info ti = { .size = sizeof ti };
		if (mv_task_info(app, &ti)) return;
		still = ti.cpu_us == us ? still + 1 : 0;
		us = ti.cpu_us;
	}
}
static void click_b(int x, int y, int b) { point(wx + 1 + x, wy + 25 + y, b); point(wx + 1 + x, wy + 25 + y, 0); quiet(150); settled(); }
static void click(int x, int y) { click_b(x, y, 1); }
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(150); settled(); }
static void shot(const char *name, int x, int y, int w, int h)
{
	point(790, 590, 0);
	settled();
	say("CHSHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static int get(const char *p, char *b, int n)
{
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), k = fd < 0 ? 0 : mv_read(fd, b, (uint32_t)n - 1);
	if (fd >= 0) mv_close(fd);
	b[k > 0 ? k : 0] = 0;
	return k > 0 ? k : 0;
}

/* the dump: "face=… group=… sel=XXXX idx=… top=… cols=… rows=… cell=… n=… gfocus=… goto=… loupe=… xS line=…\n" */
static char dmp[800];                   /* " " + the dump: every key after a space */
static void dump_get(void)              /* whole: rewritten (truncated, then written): again till its newline */
{
	dmp[0] = ' ';
	for (int k = 0; k < 40; k++) {
		get("/disk/cm.dump", dmp + 1, sizeof dmp - 1);
		if (strstr(dmp, " line=") && strchr(dmp, '\n')) return;
		quiet(25);
	}
}
static const char *val(const char *key) /* the value of key (to a space; line: to the newline) */
{
	static char v[300];
	char k[24];
	snprintf(k, sizeof k, " %s=", key);
	const char *p = strstr(dmp, k);
	v[0] = 0;
	if (!p) return v;
	p += strlen(k);
	int n = 0;
	while (p[n] && p[n] != '\n' && (p[n] != ' ' || !strcmp(key, "line")) && n < (int)sizeof v - 1) { v[n] = p[n]; n++; }
	v[n] = 0;
	return v;
}
static long num(const char *key) { dump_get(); long v = 0; sscanf(val(key), "%ld", &v); return v; }
static long hex(const char *key) { dump_get(); long v = 0; sscanf(val(key), "%lx", &v); return v; }
static int is(const char *key, const char *want) { dump_get(); return !strcmp(val(key), want); }
static int line_is(const char *want)
{
	dump_get();
	int r = !strcmp(val("line"), want);
	if (!r) say("  the line: \"%s\"\n", val("line"));
	return r;
}
static int clip_is(const char *want)
{
	char b[300];
	int32_t n = mv_clip_get("text/plain;charset=utf-8", b, sizeof b - 1);
	b[n > 0 && n < (int32_t)sizeof b ? n : 0] = 0;
	if (strcmp(b, want)) say("  the clipboard: \"%s\"\n", b);
	return !strcmp(b, want);
}
static long cost(const char *what)      /* the last time of that kind of drawing, us */
{
	char b[200], k[20];
	long us = -1;
	get("/disk/cm.cost", b, sizeof b);
	snprintf(k, sizeof k, "%s ", what);
	const char *p = strstr(b, k);
	if (p) sscanf(p + strlen(k), "%ld", &us);
	return us;
}
#define GX 168
#define GY 44
static void cell_click(int col, int row, int b) { click_b(GX + col * 28 + 14, GY + row * 28 + 14, b); }
static void group_click(int g) { click(10 + 75, GY + 1 + 20 * g + 10); }
static void drop_choose(int x, int row)  /* a drop at content x: opened, row chosen by the keys */
{
	click(x, 22);
	char k[80] = "";
	for (int r = 0; r <= row; r++) strcat(k, "81 81u ");
	strcat(k, "40 40u");
	keys(k);
}
static void sel_cell_click(int b)       /* a click on the selected cell */
{
	long i = num("idx"), t = num("top"), c = num("cols");
	cell_click((int)(i % c), (int)(i / c - t), b);
}
static void mem(const char *when)
{
	struct mv_mem_info mi = { .size = sizeof mi };
	mv_mem_info(&mi);
	say("mem: %s: SRAM free %lu KB, video free %lu KB\n", when, (unsigned long)(mi.sram_free / 1024), (unsigned long)(mi.vram_free / 1024));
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
	mv_setenv("CM_DUMP", "/disk/cm.dump");
	mv_setenv("CM_COST", "/disk/cm.cost");
	mem("before");

	const char *av[] = { "CharMap.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/CharMap.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	uint64_t t0 = mv_time_us();
	app = mv_exec(&x);
	int came = win_of("Таблица символов", 658, 474);
	say("cost: CharMap.mvx started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("CharMap.mvx starts: 658 x 474", came, 1);
	if (!came) goto end;
	char nm[64] = "";
	check("  its name in the language: Таблица символов", mvx2_local_name("/disk/Programs/CharMap.mvx", nm, sizeof nm) && !strcmp(nm, "Таблица символов"), 1);
	check("  the top bar: Таблица символов", !strcmp(__mv_wm_bar_name(), "Таблица символов"), 1);
	settled();
	check("  the font: Liberation Sans 16", is("face", "LiberationSans-16.mvf"), 1);
	check("  35 font files (BadFont-13 .. 16 read when chosen)", num("faces"), 35);
	check("  all characters: 506", num("n") * 10 + num("group"), 5060);
	check("  A selected", hex("sel"), 0x41);
	check("  16 columns, 9 rows of 28 px", num("cols") * 10000 + num("rows") * 100 + num("cell"), 160928);
	check("  the loupe: Sans 24, x3", is("loupe", "LiberationSans-24.mvf") && num("scale") == 3, 1);
	check("  the grid has the keys", num("gfocus"), 1);
	say("cost: the whole grid %ld us, the info %ld us\n", cost("grid"), cost("info"));

	/* 1) Кириллица, the line, Ж (sketch A) */
	group_click(4);
	check("Кириллица clicked: 98 characters", num("group") * 1000 + num("n"), 4098);
	check("  A not in it: the first, U+0400", hex("sel"), 0x400);
	check("  the keys: the list's", num("gfocus"), 0);
	mv_clip_put("text/plain;charset=utf-8", "Жёлты", 10);
	click(200, 474 - 62 + 12);                                      /* the line field */
	keys("224 25 25u 224u");                                        /* Ctrl+V */
	check("Ctrl+V in the line: «Жёлты»", line_is("Жёлты"), 1);
	cell_click(6, 1, 1);
	check("a click on Ж: selected, the grid has the keys", hex("sel") == 0x416 && num("gfocus") == 1, 1);
	keys("81 81u 81 81u");
	check("Down Down: ж", hex("sel"), 0x436);
	say("cost: a selection moved (two cells, the info): %ld us\n", cost("select"));
	keys("79 79u 79 79u 79 79u");
	check("Right x3: й", hex("sel"), 0x439);
	keys("40 40u");
	check("Enter: «Жёлтый»", line_is("Жёлтый"), 1);
	keys("82 82u 82 82u 80 80u 80 80u 80 80u");
	check("Up Up Left x3: Ж", hex("sel"), 0x416);
	shot("ch1", wx, wy, ww, wh);

	/* 2) Bad Font (damaged: out), Liberation Mono, Псевдографика (sketch B) */
	drop_choose(147, 0);
	check("the family drop: Bad Font: -16, -15, -14, -13 damaged, out; the first family, Mono 16", is("face", "LiberationMono-16.mvf") && num("faces") == 31, 1);
	check("  its loupe: Mono 16, x4", is("loupe", "LiberationMono-16.mvf") && num("scale") == 4, 1);
	check("  Ж kept, Кириллица", hex("sel") == 0x416 && num("group") == 4, 1);
	group_click(7);
	check("Псевдографика: 48", num("group") * 1000 + num("n"), 7048);
	keys("224 9 9u 224u");                                          /* Ctrl+F */
	check("Ctrl+F: «Перейти» open", num("goto"), 1);
	keys("31 31u 34 34u 35 35u 6 6u 40 40u");                       /* 2 5 6 c Enter */
	check("256c Enter: ╬, in the group", hex("sel") == 0x256C && num("group") == 7, 1);
	check("  closed, the grid has the keys", num("goto") * 10 + num("gfocus"), 1);
	click(658 - 10 - 210 + 50, 474 - 62 + 12);                      /* Очистить */
	check("Очистить: the line empty", line_is(""), 1);
	sel_cell_click(1);
	keys("40 40u 80 80u 40 40u");
	check("╬ Enter Left Enter: «╬╫»", line_is("╬╫"), 1);
	shot("ch2", wx, wy, ww, wh);

	/* 3) «Перейти» (sketch C) */
	drop_choose(147, 1);
	check("Liberation Sans again", is("face", "LiberationSans-16.mvf"), 1);
	group_click(0);
	check("all characters: ╫ kept", hex("sel") == 0x256B && num("group") == 0, 1);
	keys("224 9 9u 224u 31 31u 30 30u 38 38u 31 31u");              /* Ctrl+F 2192 */
	shot("ch3", wx, wy, ww, wh);
	keys("40 40u");
	check("2192 Enter: →", hex("sel"), 0x2192);
	check("  shown: its row in the rows", num("idx") / num("cols") - num("top") >= 0 && num("idx") / num("cols") - num("top") < num("rows"), 1);
	shot("ch4", wx, wy, ww, wh);
	keys("224 9 9u 224u 29 29u 29 29u 40 40u");                     /* Ctrl+F zz Enter */
	check("zz: not found, «Перейти» stays open", num("goto") * 0x10000 + hex("sel"), 0x10000 + 0x2192);
	keys("41 41u");
	check("Esc: closed", num("goto"), 0);

	/* 4) the context menu, the clipboard (sketch D) */
	sel_cell_click(2);
	shot("ch5", wx, wy, ww, wh);
	keys("81 81u 81 81u 81 81u 40 40u");                            /* the 3rd item past the line: «Копировать код» */
	check("the menu's «Копировать код U+2192»: in the clipboard", clip_is("U+2192"), 1);
	keys("224 6 6u 224u");
	check("Ctrl+C: → in the clipboard", clip_is("→"), 1);
	keys("224 225 6 6u 225u 224u");
	check("Ctrl+Shift+C: the line", clip_is("╬╫"), 1);
	mv_clip_put("text/plain;charset=utf-8", "x", 1);
	click(200, 474 - 62 + 12);
	keys("224 4 4u 224u 224 6 6u 224u");                            /* in the field: Ctrl+A Ctrl+C */
	check("the field: Ctrl+A Ctrl+C: its text", clip_is("╬╫"), 1);
	check("  the keys not the grid's", num("gfocus"), 0);
	sel_cell_click(2);
	keys("81 81u 81 81u 81 81u 81 81u 40 40u");
	check("the menu's «Копировать как &#8594;»", clip_is("&#8594;"), 1);
	check("  the grid has the keys again", num("gfocus"), 1);

	/* 5) Латиница-1, the menu Правка (sketch E) */
	group_click(2);
	check("Латиница-1: 96, from U+00A0", num("n") * 0x10000 + hex("sel"), 96 * 0x10000 + 0xA0);
	cell_click(9, 4, 1);
	check("é clicked", hex("sel"), 0xE9);
	keys("67 67u 79 79u");                                          /* F10, Right: Правка */
	shot("ch6", wx, 0, ww, wy + wh);
	keys("41 41u");
	keys("224 9 9u 224u 33 33u 30 30u 35 35u 40 40u");              /* Ctrl+F 416 Enter: not in Латиница-1 */
	check("Ctrl+F 416 Enter: Ж, all characters", hex("sel") == 0x416 && num("group") == 0, 1);

	/* 6) the keys over all characters, the scroll */
	group_click(0);
	cell_click(0, 0, 1);
	keys("74 74u");
	check("Home: U+0020, the top 0", hex("sel") == 0x20 && num("top") == 0, 1);
	keys("78 78u");
	check("PgDn: 9 rows on, scrolled a row", num("idx") * 100 + num("top"), 14401);
	say("cost: scrolled a row (mv_copy + a row): %ld us; a font chosen: %ld us\n", cost("scroll"), cost("font"));
	keys("77 77u");
	check("End: U+2593 ▓, the last rows (top 32 - 9)", hex("sel") == 0x2593 && num("top") == 23, 1);
	say("EMU MOUSE %d %d 0 1\n", wx + 1 + 300 - (int)__mv_wm_pointer[0], wy + 25 + 150 - (int)__mv_wm_pointer[1]);
	quiet(200);
	settled();
	check("the wheel away: 3 rows up", num("top"), 20);
	keys("74 74u");
	int dx = wx + 1 + GX + 28 + 14, dy = wy + 25 + GY + 14;         /* a double click on «!» */
	point(dx, dy, 1); point(dx, dy, 0); point(dx, dy, 1); point(dx, dy, 0);
	quiet(150);
	settled();
	check("a double click on !: to the line", hex("sel") == 0x21 && line_is("╬╫!"), 1);
	click(658 - 26 - 8, GY + 230);                                  /* the bar under its thumb */
	check("the bar under the thumb: a page on (9 rows)", num("top"), 9);
	keys("4 4u");                                                   /* a */
	check("a typed: a", hex("sel"), 0x61);
	keys("80 80u 80 80u 80 80u");
	check("Left x3: ^ (U+005E)", hex("sel"), 0x5E);
	keys("43 43u");
	check("Tab: the keys to the elements", num("gfocus"), 0);

	/* 7) the close button: charmap.cfg; again */
	point(wx + ww - 1 - 12, wy + 12, 1);
	point(wx + ww - 1 - 12, wy + 12, 0);
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
	check("the close button: ended", __mv_alive(app), 0);
	static char t[1200];
	int32_t fd = mv_open("/disk/System/Settings/charmap.cfg", MV_O_RDONLY, 0), n = 0;
	check("  charmap.cfg written", fd >= 0, 1);
	if (fd >= 0) { n = mv_read(fd, t, sizeof t - 1); mv_close(fd); }
	t[n > 0 ? n : 0] = 0;
	for (char *p = t, *e; *p; p = e + 1) {
		if (!(e = strchr(p, '\n'))) break;
		*e = 0;
		say("CMCFG %s\n", p);
	}
	fd = mv_open("/disk/cm.dump", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);   /* emptied: the new run's */
	if (fd >= 0) mv_close(fd);
	app = mv_exec(&x);
	check("started again", win_of("Таблица символов", 658, 474), 1);
	settled();
	check("  as it ended: Sans 16, all, ^", is("face", "LiberationSans-16.mvf") && num("group") == 0 && hex("sel") == 0x5E, 1);
	say("cost: the font files read at the start: %ld us\n", cost("fonts"));
	check("  the line «╬╫!»", line_is("╬╫!"), 1);
	point(wx + ww - 1 - 12, wy + 12, 1);
	point(wx + ww - 1 - 12, wy + 12, 0);
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
	check("  closed: ended", __mv_alive(app), 0);
	mem("after (the fonts opened stay in the system's cache)");
end:
	say("B1CHARS END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
