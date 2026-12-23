/* О6.1 o6sys: the menu at the sign (OS-API 61; sketch o6-launch.png A): a click on the sign opens it under the
 * sign (lit), its items grey while their programs are not on the disk; "Программы" in its place lists the
 * programs of /disk/Programs by their MVX2 names, sorted, with their icons halved twice (16 x 16), not a
 * file that is not MVX2, not a directory; a grey item does nothing; a program chosen starts (its window
 * comes), the menu closed; the memory back. Б1.9: a directory of /disk/Programs (Games) is a submenu "Игры" first
 * in "Программы", with a folder; its programs a level down; a directory in it is not read; an empty one not shown;
 * ← back up a level, its item lit. О44 (OS-API 101): a program with a group in its header is in the group's submenu
 * ("Интернет", its own icon) among the directories by name; an unknown group: in the list; in a directory: the directory's. Frames: ../o6menu/menucheck6.py (sys). */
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
extern uint32_t __mv_wm_sys_us;
extern int32_t __mv_wm_sys_started, __mv_wm_sys_reads;
extern mv_tid_t __mv_wm_sys_last;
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
static void click(int x, int y) { point(x, y, 1); point(x, y, 0); quiet(60); }
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(60); }
static int tasks_used(void) { int n = 0; for (int i = 0; i < K_TASKS; i++) n += K_PUB->tasks[i].state != 0; return n; }
static int menu_on(void) { return (__mv_wm_hw[0].ctrl & 1) && __mv_wm_hw_pop; }
static int32_t row(int mid) { return 23 + mid; }   /* a row's middle in the menu at the sign (under the bar) */
static int window_at(int x, int y)
{
	for (int k = 0; k < 7; k++) if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].x == x && __mv_wm_hw[k].y == y) return 1;
	return 0;
}
static void hex_of(const char *s, char *out)
{
	int k = 0;
	for (; *s && k < 200; s++) k += snprintf(out + k, 4, "%02X", (uint8_t)*s);
	out[k] = 0;
	if (!k) { out[0] = '-'; out[1] = 0; }
}
/* the menu's items as wm builds them, for the frames' check: level flags id key mods text icon (a file or -) */
static void item(int level, int flags, int id, const char *text, const char *icon)
{
	char h[210];
	hex_of(text ? text : "", h);
	say("MENUITEM %d %d %d 0 0 %s %s\n", level, flags, id, h, icon ? icon : "-");
}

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
	extern int32_t __mv_wm_sys_bg, __mv_wm_sys_hold, __mv_wm_sys_wants;
	__mv_wm_sys_hold = 2000000;             /* О29: the menu opened while wm's task reads the programs (from the desktop on) */
	check("the desktop on", __mv_wm_desktop(1), 0);
	int tasks0 = tasks_used();             /* wm's task reading the programs among them */
	__mv_wm_no_cursor = 0;
	quiet(800);
	struct mv_mem_info v0 = mem();         /* the video memory (the task takes none) */
	click(16, 12);
	uint64_t c0 = mv_time_us();
	check("  О29: the sign clicked while they are read: the menu put off", __mv_wm_sys_wants == 1 && !menu_on(), 1);
	quiet(400);
	check("  after 0.3 s the hourglass (record 2: chosen by wm's loop, it goes on meanwhile)", ((struct k_input *)K_PUB->input)->cur, (long)0x80000002u);
	check("  the task still reading", __mv_wm_sys_bg == 0 && !menu_on(), 1);
	for (int k = 0; k < 300 && !menu_on(); k++) quiet(10);
	check("  open in 1.6 s: the task began at the desktop, not at the click", menu_on() && mv_time_us() - c0 < 1600000, 1);
	check("  then it opens with them, read once, by the task", menu_on() && __mv_wm_sys_bg == 1 && __mv_wm_sys_reads == 1, 1);
	extern uint32_t __mv_wm_sys_stack;
	say("cost: the task reading the programs: %lu bytes of its stack of 8192\n", (unsigned long)__mv_wm_sys_stack);
	check("  its stack: less than 6 KB of 8 used", __mv_wm_sys_stack > 0 && __mv_wm_sys_stack < 6144, 1);
	keys("41 41u");
	__mv_wm_no_cursor = 1;
	quiet(300);
	check("  closed: its icons' video memory back", mem().vram_free, v0.vram_free);
	struct mv_mem_info m0 = mem();

	item(1, MV_MENU_OFF, 1, "О Malvina", 0);
	item(1, MV_MENU_SEP, 0, 0, 0);
	item(1, MV_MENU_SUB, 0, "Программы", 0);
	item(2, MV_MENU_SUB, 0, "Tools", "FOLDER");   /* the directories by their names (Latin first), not the empty Dir.mvx */
	item(3, 0, 101, "Рисовалка", "Paint.mvx");
	item(2, MV_MENU_SUB, 0, "Игры", "GROUP0");
	item(3, 0, 105, "Часы", "Clock.mvx");
	item(2, MV_MENU_SUB, 0, "Интернет", "GROUP1");   /* О44: Net.mvx; no "Мультимедиа", "Утилиты": empty */
	item(3, 0, 104, "Часы", "Clock.mvx");
	item(2, 0, 100, "Рисовалка", "Paint.mvx");
	item(2, 0, 102, "Терминал", "Terminal.mvx");
	item(2, 0, 103, "Часы", "Clock.mvx");
	item(1, MV_MENU_SEP, 0, 0, 0);
	item(1, MV_MENU_OFF, 3, "Файлы", 0);
	item(1, MV_MENU_OFF, 4, "Настройки…", 0);
	say("CTXITEM 1 0 1 0 0 - 0\nDESKCLOCK 09:30\nDESKDOCK 0\nDESKBAR -\nDECOWIN none\n");

	click(16, 12);
	check("a click on the sign: a menu under it, 120 high (4 rows, 2 lines; О30: no «Все программы…»)", menu_on() && __mv_wm_hw[0].x == 0 && __mv_wm_hw[0].y == 23 && __mv_wm_hw[0].h == 120, 1);
	say("cost: the menu at the sign built (the disk read, 6 programs, 3 directories + one in one): %lu us\n", (unsigned long)__mv_wm_sys_us);
	point(60, row(48), 0);
	say("MENUSHOT t1 sys -1 2 0\n");        /* the frame, sys, the submenu's item, the row lit, the top row */
	say("EMU SHOTS 1 t1\n");
	quiet(100);
	click(60, row(80));
	check("  \"Файлы\" (grey: no Files.mvx) clicked: still open, nothing started", menu_on() && __mv_wm_sys_started == 0, 1);
	click(60, row(48));
	check("  \"Программы\": Tools, \"Игры\", \"Интернет\" + 3 programs in its place (not Broken.mvx, Dir.mvx, readme.txt): 184 high", menu_on() && __mv_wm_hw[0].h == 184, 1);
	point(60, row(120), 0);
	say("MENUSHOT t2 sys 2 5 0\n");
	say("EMU SHOTS 1 t2\n");
	quiet(100);
	click(60, row(72));
	check("  \"Игры\": its one program in its place (not Deep/Paint.mvx): 64 high", menu_on() && __mv_wm_hw[0].h == 64, 1);
	point(60, row(48), 0);
	say("MENUSHOT t3 sys 5 2 0\n");
	say("EMU SHOTS 1 t3\n");
	quiet(100);
	keys("80 80u");
	check("  ←: back to \"Программы\" (184 high)", menu_on() && __mv_wm_hw[0].h == 184, 1);
	say("MENUSHOT t4 sys 2 3 0\n");          /* "Игры" lit */
	say("EMU SHOTS 1 t4\n");
	quiet(100);
	click(60, row(96));
	check("  О44: \"Интернет\": Net.mvx alone (not Tools/Paint.mvx, of the same group): 64 high", menu_on() && __mv_wm_hw[0].h == 64, 1);
	point(60, row(48), 0);
	say("MENUSHOT t5 sys 7 2 0\n");
	say("EMU SHOTS 1 t5\n");
	quiet(100);
	keys("80 80u");
	keys("80 80u");
	check("  ← again: the menu (120 high)", menu_on() && __mv_wm_hw[0].h == 120, 1);
	click(16, 12);
	check("  the sign clicked again: closed", menu_on(), 0);
	click(16, 12);
	keys("41 41u");
	check("  open again, Esc: closed", menu_on(), 0);
	check("  opened 3 times, the programs' files read once (the entries the same)", __mv_wm_sys_reads, 1);
	say("cost: the menu at the sign opened again (the entries only): %lu us\n", (unsigned long)__mv_wm_sys_us);
	quiet(100);
	struct mv_mem_info m1 = mem();
	check("  the memory back (SRAM)", m1.sram_free, m0.sram_free);
	check("  the video memory back (the icons)", m1.vram_free, m0.vram_free);

	/* a program copied into /disk/Programs: in the menu at its next opening */
	__mv_wm_no_cursor = 0;                  /* О29: the pointers checked (no frames from here on) */
	static uint8_t buf[4096];
	int32_t in = mv_open("/disk/Programs/Clock.mvx", MV_O_RDONLY, 0), out = mv_open("/disk/Programs/Clock2.mvx", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644), n;
	while (in >= 0 && out >= 0 && (n = mv_read(in, buf, sizeof buf)) > 0) mv_write(out, buf, (uint32_t)n);
	mv_close(in); mv_close(out);
	click(16, 12);
	for (int k = 0; k < 300 && !menu_on(); k++) quiet(10);
	click(60, row(48));
	check("Clock2.mvx copied in: read again, 3 submenus + 4 programs (208 high)", __mv_wm_sys_reads == 2 && menu_on() && __mv_wm_hw[0].h == 208, 1);
	check("  О29: read by the task, the menu put off meanwhile", __mv_wm_sys_wants == 2 && __mv_wm_sys_bg == 2, 1);
	keys("41 41u");

	/* a program chosen: started detached, its window comes; the menu closed */
	click(16, 12);
	click(60, row(48));
	click(60, row(120));                    /* "Рисовалка" */
	check("\"Рисовалка\" chosen: the menu closed", menu_on(), 0);
	quiet(20);
	check("  О29: the pointer \"starting\" (wm's record 9) until its window", ((struct k_input *)K_PUB->input)->cur, (long)0x80000009u);
	int ok = 0;
	for (int k = 0; k < 300 && !ok; k++) { quiet(10); ok = window_at(120, 330); }
	check("  its window comes (at 120, 330)", ok && __mv_wm_sys_started == 1, 1);
	quiet(60);
	check("  О29: its window shown: the arrow again", ((struct k_input *)K_PUB->input)->cur, (long)0x80000000u);
	if (__mv_wm_sys_last > 0) {             /* it ends: detached, nobody waits for it */
		mv_task_kill(__mv_wm_sys_last);
		for (int k = 0; k < 300 && __mv_alive(__mv_wm_sys_last); k++) quiet(10);
	}
	check("  it ends when killed", __mv_wm_sys_last > 0 && !__mv_alive(__mv_wm_sys_last), 1);

	/* Б1.9: a program of "Игры" chosen by the keys: → opens the submenu, Enter starts it; twice (the first start of a
	 * program leaves the server's records of it: the memory compared after the second) */
	quiet(300);                             /* Paint's memory freed */
	struct mv_mem_info m2 = mem();
	for (int pass = 0; pass < 2; pass++) {
		if (pass) { quiet(200); m2 = mem(); }
		click(16, 12);
		keys("81 81u 79 79u");          /* down to "Программы" (the first on), → */
		keys("81 81u 79 79u");          /* Tools lit first: down to "Игры", → */
		check("  the keys: \"Игры\" in its place (64 high)", menu_on() && __mv_wm_hw[0].h == 64, 1);
		int was = __mv_wm_sys_started;
		keys("40 40u");
		ok = 0;
		for (int k = 0; k < 300 && !ok; k++) { quiet(10); ok = __mv_wm_sys_started == was + 1 && __mv_wm_sys_last > 0; }
		check("  Enter: Games/Clock.mvx started, the menu closed", ok && !menu_on(), 1);
		quiet(1500);                    /* its window up: killed when it runs */
		if (__mv_wm_sys_last > 0) {
			mv_task_kill(__mv_wm_sys_last);
			for (int k = 0; k < 300 && __mv_alive(__mv_wm_sys_last); k++) quiet(10);
		}
		check("  it ends when killed", __mv_wm_sys_last > 0 && !__mv_alive(__mv_wm_sys_last), 1);
	}
	quiet(200);
	{                                       /* Б2.3: sram_free counts each free block less its 8-byte header (mem.c): the
	                                         * order things are freed in (wm's timing) splits the free space one block more or
	                                         * less. A leak is a block, 12 bytes at least (1 + its header, on 4): one header's slack catches it */
		long fr = (long)mem().sram_free, was = (long)m2.sram_free;
		say("  the second time: free SRAM %ld, before %ld\n", fr, was);
		check("  the second time: the memory back (SRAM, one header's slack)", fr >= was - 8, 1);
	}
	/* О23.4: the card's programs in the same menu: a new one, one that is on the disk too (once), one in Games */
	say("EMU MEDIA sd2 swap\n");
	quiet(1500);
	mv_mkdir("/sd2/malvina", 0755); mv_mkdir("/sd2/malvina/Programs", 0755); mv_mkdir("/sd2/malvina/Programs/Games", 0755);
	static const char *const card[] = { "CLOCK.MVX", "Card1.mvx", "Games/Card2.mvx" };
	for (int k = 0; k < 3; k++) {
		char p[64];
		snprintf(p, sizeof p, "/sd2/malvina/Programs/%s", card[k]);
		in = mv_open("/disk/Programs/Games/Clock.mvx", MV_O_RDONLY, 0); out = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
		while (in >= 0 && out >= 0 && (n = mv_read(in, buf, sizeof buf)) > 0) mv_write(out, buf, (uint32_t)n);
		mv_close(in); mv_close(out);
	}
	click(16, 12);
	for (int k = 0; k < 300 && !menu_on(); k++) quiet(10);   /* О29: read by wm's task first */
	say("cost: the menu with the card's programs: %lu us\n", (unsigned long)__mv_wm_sys_us);
	click(60, row(48));
	check("the card's Card1.mvx in the menu, its CLOCK.MVX not twice: 232 high", menu_on() ? __mv_wm_hw[0].h : 0, 232);
	click(60, row(72));
	check("  \"Игры\": one directory of both, 2 programs: 88 high", menu_on() ? __mv_wm_hw[0].h : 0, 88);
	click(60, row(72));                     /* the second: Card2.mvx, or Clock.mvx (the names are the same) */
	check("  chosen: started", !menu_on(), 1);
	quiet(1500);
	if (__mv_wm_sys_last > 0) {
		check("  it runs", __mv_alive(__mv_wm_sys_last), 1);
		mv_task_kill(__mv_wm_sys_last);
		for (int k = 0; k < 300 && __mv_alive(__mv_wm_sys_last); k++) quiet(10);
	}
	say("EMU MEDIA sd2 eject\n");
	quiet(1500);
	click(16, 12);
	for (int k = 0; k < 300 && !menu_on(); k++) quiet(10);
	click(60, row(48));
	check("  the card out: as before, 208 high", menu_on() ? __mv_wm_hw[0].h : 0, 208);
	keys("41 41u");
	check("О29: the tasks' slots back (wm's own tasks that ended reaped: 4 starts, 4 readings)", tasks_used() < tasks0, 1);
	say("O6SYS END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
