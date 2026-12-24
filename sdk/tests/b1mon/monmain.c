/* Б1.5 b1mon: Monitor.mvx («Системный монитор», sketch docs/sketches/b15-monitor.png) on the fonts' disk in Russian.
 * 1) Frames from tasks of a file (MON_FAKE: the processes of the sketch, their files Paint.mvx / Clock.mvx - the О4 stubs
 *    with icons - and Monitor.mvx itself; the memory, 60 points of history): m1 the processes by the CPU, Рисовалка
 *    selected (its file under the table); m2 with the tasks, the menu Вид open; m3 Загрузка; m4 Диски (the image's
 *    volumes, 2 files in the trash); m5 fs selected: the button grey, the line says why; m6 Delete on Рисовалка: the
 *    question; Esc: none; m7 sorted by the name (a click on its title); Ctrl+W: monitor.cfg (MONCFG lines against
 *    ref/monitor.cfg).
 * 2) Live (the kernel's tasks; MON_DUMP: the rows of every sample, MON_COST: a sample with its drawing): a task of
 *    init spinning at the idle priority - init near 100 %; the Clock stub's process in it; the cost; Delete on the stub
 *    and Enter: it ends, its window goes; on fs: no question, fs lives; Ctrl+W: the monitor ends. */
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

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_snd_start(void);
mv_err_t __mv_snd_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
int __mv_wm_titled(const char *t);
const char *__mv_wm_bar_name(void);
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
	if (!__mv_wm_title_rect(t, r) || (w && (r[2] != w + 2 || r[3] != h + 26))) return 0;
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
static int mx, my;                      /* the monitor's window */
static void click(int x, int y) { point(mx + 1 + x, my + 25 + y, 1); point(mx + 1 + x, my + 25 + y, 0); quiet(300); }
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(400); }
static void shot(const char *name, int x, int y, int w, int h)
{
	point(790, 590, 0);
	quiet(300);
	say("MONSHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static int titled(const char *t, int n)   /* n windows of that title within 3 s */
{
	for (int k = 0; k < 300; k++) { if (__mv_wm_titled(t) == n) return 1; quiet(10); }
	return 0;
}
static void put(const char *p, const char *s)
{
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, s, (uint32_t)strlen(s)); mv_close(fd); }
}
static int get(const char *p, char *b, int n)
{
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), k = fd < 0 ? 0 : mv_read(fd, b, (uint32_t)n - 1);
	if (fd >= 0) mv_close(fd);
	b[k > 0 ? k : 0] = 0;
	return k > 0 ? k : 0;
}
static int there(const char *p, int k)     /* the file came within k * 10 ms */
{
	for (; k > 0; k--) {
		int32_t fd = mv_open(p, MV_O_RDONLY, 0);
		if (fd >= 0) { mv_close(fd); return 1; }
		quiet(10);
	}
	return 0;
}
static mv_win_t *cover(void)            /* О55: over the whole screen, the keyboard stays where it is */
{
	struct mv_win_new n = { .size = sizeof n, .title = "cover", .w = 800, .h = 600, .flags = MV_WIN_NOFOCUS, .format = MV_FMT_RGB565 };
	return mv_win_open(&n);
}
#define CW 618
#define CH 444
#define TOP 47
static int row_y(int r) { return TOP + 6 + 23 + 20 * r + 10; }

/* the dump: "pid cpu10 mem_kb sys name" in the table's order */
static char dmp[3072];
static void dump_get(void)              /* whole: the monitor rewrites it (truncated, then written): again till its end line */
{
	for (int k = 0; k < 40; k++) {
		get("/disk/mon.dump", dmp, sizeof dmp);
		if (strstr(dmp, "total ")) return;
		mv_sleep_us(25000);
	}
}
static int dump_row(const char *name, long *cpu)     /* the row of that (task) name; -1: none */
{
	dump_get();
	int r = 0;
	for (char *ln = dmp, *nl; *ln; ln = nl + 1, r++) {
		if (!(nl = strchr(ln, '\n'))) break;
		*nl = 0;
		long pid, c, m;
		int sys, at = 0;
		if (sscanf(ln, "%ld %ld %ld %d %n", &pid, &c, &m, &sys, &at) == 4 && at && !strcmp(ln + at, name)) {
			if (cpu) *cpu = c;
			return r;
		}
	}
	return -1;
}
static long dump_total(void)
{
	dump_get();
	char *t = strstr(dmp, "total ");
	return t ? atol(t + 6) : -1;
}
static long dump_rows(void)
{
	dump_get();
	char *t = strstr(dmp, " rows ");
	return t ? atol(t + 6) : -1;
}

static volatile int spin_on = 1;
static int32_t spinner(void *arg)
{
	(void)arg;
	volatile uint32_t x = 0;
	while (spin_on) x++;
	return 0;
}

static char fake[6000];
static void fake_make(void)
{
	static const char *const T[] = {
		"task 256 256 3 1 0 17 0 900 4096 init", "task 257 257 3 1 0 10 0 1200 8192 fs",
		"task 258 258 3 1 31 61 3840 2000 8192 wm", "task 259 259 3 1 0 6 0 600 2048 snd",
		"task 8705 8705 3 0 4 128 1586 2700 16384 Files", "task 8961 8705 3 0 0 14 0 900 8192 copy",
		"task 9986 9986 3 0 4 200 2000 3100 16384 Paint", "task 10242 9986 1 0 306 14 878 5800 8192 load",
		"task 11010 11010 3 0 1 88 812 1500 16384 Terminal", "task 11266 11266 3 0 0 63 0 1200 16384 sh",
		"task 12034 12034 3 0 3 58 726 1400 16384 Clock", "task 13315 13315 1 0 42 96 1210 2100 16384 Monitor",
		"mem 4096 3379 2900 32768 21504 18432",
		"path 9986 /disk/Programs/Paint.mvx", "path 12034 /disk/Programs/Clock.mvx", "path 13315 /disk/Programs/Monitor.mvx",
		"path 11010 /disk/Programs/Terminal.mvx",
	};
	int n = 0;
	for (unsigned k = 0; k < sizeof T / sizeof T[0]; k++) n += snprintf(fake + n, sizeof fake - (size_t)n, "%s\n", T[k]);
	for (int i = 0; i < 60; i++) {         /* the sketch's: quiet, a load of ~14 s near 90 %, quiet */
		int c = 60 + (i * 37 % 100), m = 160 + (i * 13 % 30);
		if (i >= 44 && i < 58) c = 880 + (i * 7 % 40);
		n += snprintf(fake + n, sizeof fake - (size_t)n, "hist %d %d\n", c, m);
	}
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	check("the snd task starts", __mv_snd_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);
	mv_mkdir("/disk/.Trash", 0755);
	put("/disk/.Trash/a.txt", "trash one\n");
	put("/disk/.Trash/b.txt", "the second piece of trash, a little longer\n");
	fake_make();
	put("/disk/mon.fake", fake);
	mv_setenv("MON_FAKE", "/disk/mon.fake");

	/* ---- 1) the frames */
	const char *av[] = { "Monitor.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Monitor.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	uint64_t t0 = mv_time_us();
	mv_tid_t app = mv_exec(&x);
	int came = win_of("Системный монитор", CW, CH);
	say("cost: Monitor.mvx started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("Monitor.mvx starts: 618 x 444, titled Системный монитор", came, 1);
	check("  the top bar: the whole name (34 bytes, wm's name was 32)", !strcmp(__mv_wm_bar_name(), "Системный монитор"), 1);
	if (!came) goto end;
	mx = wx; my = wy;
	quiet(800);
	click(100, row_y(0));                   /* Рисовалка */
	shot("m1", mx, my, ww, wh);
	keys("224 23 23u 224u");                /* Ctrl+T: the tasks */
	keys("67 67u 79 79u 79 79u");           /* F10, Процесс, Вид */
	shot("m2", 0, 24, 800, 576);
	keys("41 41u 41 41u");
	check("  the menu closed", titled("Системный монитор", 1), 1);
	keys("224 23 23u 224u");                /* the tasks off */
	keys("59 59u");                         /* F2: Загрузка */
	shot("m3", mx, my, ww, wh);
	keys("60 60u");                         /* F3: Диски */
	quiet(500);
	shot("m4", mx, my, ww, wh);
	click(50, 24);                          /* the tab Процессы by the mouse (the disks' page took every click: board 2026-12-11) */
	click(100, row_y(7));                   /* fs */
	shot("m5", mx, my, ww, wh);
	keys("76 76u");                         /* Delete on fs: nothing */
	check("  Delete on fs: no question", titled("Снять процесс", 0), 1);
	click(100, row_y(0));
	keys("76 76u");                         /* Delete on Рисовалка: the question */
	check("  Delete on Рисовалка: the question", titled("Снять процесс", 1), 1);
	shot("m6", 0, 24, 800, 576);
	keys("41 41u");                         /* Esc: Отмена */
	check("  Esc: the question gone", titled("Снять процесс", 0), 1);
	click(30, TOP + 6 + 11);                /* the title Имя: by the name */
	shot("m7", mx, my, ww, wh);
	keys("224 26 26u 224u");                /* Ctrl+W */
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
	check("Ctrl+W: the monitor ended", __mv_alive(app), 0);
	{
		char b[300];
		get("/disk/System/Settings/monitor.cfg", b, sizeof b);
		for (char *ln = b, *nl; *ln; ln = nl + 1) {
			if (!(nl = strchr(ln, '\n'))) break;
			*nl = 0;
			say("MONCFG %s\n", ln);
		}
	}

	/* ---- 2) live */
	mv_setenv("MON_FAKE", 0);
	mv_setenv("MON_DUMP", "/disk/mon.dump");
	mv_setenv("MON_COST", "/disk/mon.cost");
	put("/disk/System/Settings/monitor.cfg", "tab = 0\ntasks = 1\nsystem = 1\nsort = 0 0\nevery = 500\n");
	const char *cv[] = { "Clock.mvx", 0 };   /* OS-API 74: started by a relative path, its name and icon still found */
	struct mv_exec cx = { sizeof cx, "../Programs/./Clock.mvx", cv, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	char cw0[64];
	if (mv_getcwd(cw0, sizeof cw0) < 0) strcpy(cw0, "/");
	mv_chdir("/disk/System");
	mv_tid_t stub = mv_exec(&cx);
	mv_chdir(cw0);
	check("the Clock stub runs", stub > 0 && titled("Часы", 1), 1);
	struct mv_spawn sp = { sizeof sp, spinner, 0, 1024, MV_PRI_IDLE, { 0 }, "spin" };
	mv_tid_t sp_t = mv_task_spawn(&sp);
	app = mv_exec(&x);
	came = win_of("Системный монитор", CW, CH);
	check("the monitor again", came, 1);
	if (!came) goto end;
	mx = wx; my = wy;
	quiet(2500);
	long c_init = -1, c_mon = -1, c_stub = -1;
	int r_init = dump_row("init", &c_init), r_mon = dump_row("Monitor", &c_mon), r_stub = dump_row("Часы", &c_stub);
	say("live: init %ld, Monitor %ld, Clock %ld, total %ld (tenths of %%)\n", c_init, c_mon, c_stub, dump_total());
	if (r_stub < 0 || r_init < 0 || r_mon < 0) { dump_get(); say("the dump:\n%s", dmp); }
	check("live: init in the table", r_init >= 0, 1);
	check("  spinning: above 60 %", c_init > 600, 1);
	check("  the total above 95 %", dump_total() > 950, 1);
	check("  the monitor itself in it", r_mon >= 0, 1);
	check("  the Clock stub in it (started as ../Programs/./Clock.mvx: its Russian name)", r_stub >= 0, 1);
	check("  sorted by the shown name: Часы the last of 6", r_stub, 5);
	{                                       /* OS-API 74: its file from /, its icon and name by it */
		char w[96];
		snprintf(w, sizeof w, "file %ld 1 /disk/Programs/Clock.mvx ", (long)stub);
		dump_get();
		check("  the Clock stub: its file from / (started relative), its icon by it", strstr(dmp, w) != 0, 1);
	}
	check("  monitor.cfg read: with the tasks, more rows than processes", dump_rows() > 6, 1);
	keys("224 23 23u 224u");                /* Ctrl+T: the tasks off, the rows as the processes */
	quiet(1200);
	check("  Ctrl+T: 6 rows", dump_rows(), 6);
	quiet(1500);                            /* settled (its start: icons, the first table): its share */
	dump_row("Monitor", &c_mon);
	say("live, settled: Monitor %ld (tenths of %%)\n", c_mon);
	check("  the monitor below 15 %", c_mon >= 0 && c_mon < 150, 1);
	click(290, TOP + 6 + 11);               /* the title ЦП: by the CPU, the biggest first */
	quiet(1200);
	check("  by the CPU: init (spinning) the first", dump_row("init", 0), 0);
	{
		char b[64];
		get("/disk/mon.cost", b, sizeof b);
		long us = 0, s_us = 0, t_us = 0;
		sscanf(b, "%ld %ld %ld", &us, &s_us, &t_us);
		say("cost: a sample with the table's redraw: %ld ms (every 0.5 s: %ld%% of the CPU): the tasks %ld ms, the table %ld ms\n",
		    us / 1000, us / 5000, s_us / 1000, t_us / 1000);
		check("  measured", us > 0, 1);
	}
	keys("59 59u");                         /* F2: Загрузка, its cost */
	quiet(1500);
	{
		char b[64];
		get("/disk/mon.cost", b, sizeof b);
		long us = 0, s_us = 0, t_us = 0;
		sscanf(b, "%ld %ld %ld", &us, &s_us, &t_us);
		say("cost: a sample with the graphs' redraw: %ld ms: the tasks %ld ms, the graphs %ld ms\n", us / 1000, s_us / 1000, t_us / 1000);
		check("  measured", t_us > 0, 1);
	}
	{                                       /* О55: covered: sampled, not drawn */
		mv_win_t *cv = cover();
		quiet(800);
		mv_unlink("/disk/mon.cost");
		mv_unlink("/disk/mon.dump");
		check("covered: 2 s, not drawn", cv && !there("/disk/mon.cost", 200), 1);
		check("  sampled all the same", there("/disk/mon.dump", 1), 1);
		mv_win_close(cv);
		check("  seen again: drawn", there("/disk/mon.cost", 80), 1);
	}
	keys("58 58u");                         /* F1 */
	quiet(800);
	r_stub = dump_row("Часы", 0);
	click(100, row_y(r_stub));
	keys("76 76u");                         /* Delete: the question */
	check("Delete on Часы: the question", titled("Снять процесс", 1), 1);
	keys("40 40u");                         /* Enter: Снять */
	for (int k = 0; k < 300 && __mv_alive(stub); k++) quiet(10);
	check("  the stub ended", __mv_alive(stub), 0);
	check("  its window gone", titled("Часы", 0), 1);
	quiet(1200);
	check("  its row gone", dump_row("Часы", 0), -1);
	int r_fs = dump_row("fs", 0);
	check("fs in the table", r_fs >= 0, 1);
	click(100, row_y(r_fs));
	keys("76 76u");
	quiet(300);
	check("  Delete on fs: no question", __mv_wm_titled("Снять процесс"), 0);
	spin_on = 0;
	for (int k = 0; k < 100 && __mv_alive(sp_t); k++) quiet(10);
	keys("224 26 26u 224u");                /* Ctrl+W */
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
	check("Ctrl+W: the monitor ended", __mv_alive(app), 0);
	{
		struct mv_task_info ti = { .size = sizeof ti };
		uint32_t ids[64];
		int32_t n = mv_task_list(ids, 64), fs = 0;
		for (int32_t k = 0; k < n && k < 64; k++) if (mv_task_info((mv_tid_t)ids[k], &ti) == 0 && !strcmp(ti.name, "fs") && ti.state != MV_TASK_DONE) fs = 1;
		check("  fs still runs", fs, 1);
	}
end:
	say("B1MON END %d WRONG\n", bad);
	__mv_wm_quit(0);
	check("snd ends", __mv_snd_quit(), 0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
