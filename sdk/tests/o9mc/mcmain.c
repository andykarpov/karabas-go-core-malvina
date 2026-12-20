/* О9.4 o9mc, the first task of the OS image: fs, wm and the desktop, then Malvina Commander (/System/Bin/mc.mvx) in
 * the terminal (/disk/term.mvx) on a tree of its own with fixed times (/disk/T): the frames (MCSHOT, against ref/ by
 * mccheck.py), the cost of a key, the command line, cd, Ctrl+O, a new size, F10; then mc from the shell, on an empty
 * /ram, F10 back to the shell's prompt; nothing left. О9.5: the operations F5-F8; О9.6: F4, the console editor,
 * F3 the viewer, F9 the menus, F2 the user menu (mc.menu), mc.cfg (removed before each mc but the last). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "locale.h"
#include "libs.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
int32_t __mv_wm_start(void);
mv_err_t __mv_wm_desktop(int32_t on);
mv_err_t __mv_fs_quit(void);
mv_err_t __mv_wm_quit(int32_t);
void __mv_stream_count(uint32_t *nobj, uint32_t *nends);

static int bad;
static void say(const char *f, ...)
{
	char b[300];
	va_list a;
	va_start(a, f);
	vsnprintf(b, sizeof b, f, a);
	va_end(a);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-52s %ld  %s\n", what, got, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static uint32_t sram_free(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m.sram_free; }
static long in_use(void) { uint32_t a, b; __mv_stream_count(&a, &b); return (long)(a * 1000 + b); }
static void emu(const char *s) { __mv_kdebug(s); mv_sleep_us(40000); }
static void keys(const char *s) { emu(s); mv_sleep_us(250000); }
extern int32_t __mv_wm_pointer[2];
static void point(int x, int y, int buttons)
{
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) mv_sleep_us(1000);
	mv_sleep_us(60000);
}
static void shot(const char *name)
{
	point(0, 0, 0);
	mv_sleep_us(300000);
	say("MCSHOT %s\n", name);
	char b[40];
	snprintf(b, sizeof b, "EMU SHOTS 1 %s\n", name);
	emu(b);
	mv_sleep_us(100000);
}
static char fb[2048];
static const char *slurp(const char *path)    /* a file as a string ("" none), then removed */
{
	fb[0] = 0;
	int32_t f = mv_open(path, MV_O_RDONLY, 0);
	if (f < 0) return fb;
	int32_t n = mv_read(f, fb, sizeof fb - 1);
	mv_close(f);
	fb[n > 0 ? n : 0] = 0;
	mv_unlink(path);
	return fb;
}
static const char *slurp_keep(const char *path)   /* a file as a string, kept */
{
	fb[0] = 0;
	int32_t f = mv_open(path, MV_O_RDONLY, 0);
	if (f < 0) return fb;
	int32_t n = mv_read(f, fb, sizeof fb - 1);
	mv_close(f);
	fb[n > 0 ? n : 0] = 0;
	return fb;
}
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-52s %s  %s\n", what, got, ok ? "ok" : "WRONG");
	if (!ok) { say("    want %s\n", want); bad++; }
}
static int32_t ends(mv_tid_t t, uint32_t us)
{
	int32_t code = -1000;
	return mv_proc_wait(t, &code, us) == t ? code : -1000;
}
#define MC_CFG "/disk/System/Settings/mc.cfg"
#define MC_MENU "/disk/System/Settings/mc.menu"
static int keep_cfg;                    /* 0: each mc starts as if new (the frames do not depend on the one before) */
static mv_tid_t term_of(const char *prog, const char *a1, const char *a2)
{
	if (!keep_cfg) mv_unlink(MC_CFG);
	const char *av[] = { "term", prog, a1, a2, 0 };
	struct mv_exec x = { sizeof x, "/disk/term.mvx", av, 0, "/disk", { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&x);
}
/* a line typed on the US layout, key by key (HID usage codes) */
static void type(const char *s)
{
	static const char plain[] = "abcdefghijklmnopqrstuvwxyz1234567890\n\033\b\t -=[]\\\001;'`,./";
	static const char shift[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\n\033\b\t _+{}|\001:\"~<>?";
	for (; *s; s++) {
		const char *p = strchr(plain, *s);
		int sh = 0;
		if (!p) { p = strchr(shift, *s); sh = 1; }
		if (!p) continue;
		int k = 4 + (int)(p - (sh ? shift : plain));
		if (sh) say("EMU KEYS 225 %d %du 225u\n", k, k);
		else say("EMU KEYS %d %du\n", k, k);
		mv_sleep_us(30000);
	}
}
/* the tree, its times fixed (the frames do not depend on the day) */
#define T0 1796810400                   /* 09.12.26 10:00 */
static void file(const char *p, uint32_t bytes, int64_t t)
{
	static char z[1024];
	memset(z, 'x', sizeof z);
	int32_t f = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0);
	while (f >= 0 && bytes) { uint32_t n = bytes < sizeof z ? bytes : sizeof z; mv_write(f, z, n); bytes -= n; }
	if (f >= 0) mv_close(f);
	mv_utime(p, t);
}
static void tree(void)
{
	mv_mkdir("/disk/T", 0);
	mv_mkdir("/disk/T/Programs", 0);
	mv_mkdir("/disk/T/Документы", 0);
	file("/disk/T/a very long file name that the column cuts.txt", 2048, T0 - 86400);
	file("/disk/T/big.bin", 1048576, T0 - 2 * 86400);
	file("/disk/T/demo.sh", 27, T0);
	file("/disk/T/hello.lua", 340, T0 - 3 * 86400);
	file("/disk/T/readme.txt", 4714, T0 - 3600);
	file("/disk/T/Привет.txt", 13, T0 - 5 * 86400);
	file("/disk/T/.hidden", 5, T0);
	file("/disk/T/Документы/Отчёт за год.txt", 12345, T0 - 40 * 86400);
	file("/disk/T/Документы/x.txt", 1, T0);
	mv_utime("/disk/T/Programs", T0 - 7 * 86400);
	mv_utime("/disk/T/Документы", T0 - 86400);
	mv_utime("/disk/T", T0);
}
static const char *cost(void) { static char c[64]; snprintf(c, sizeof c, "%s", slurp("/disk/mc.cost")); char *n = strchr(c, '\n'); if (n) *n = 0; return c; }

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	check("the fs task", __mv_fs_start(), 0);
	check("the wm task", __mv_wm_start(), 0);
	__mv_wm_desktop(1);
	mv_sleep_us(100000);
	tree();
	check("MC_COST set", mv_setenv("MC_COST", "/disk/mc.cost"), 0);

	/* 1. two panels: /disk/T and its Документы (the sketch's A1) */
	mv_tid_t t = term_of("/disk/System/Bin/mc.mvx", "/disk/T", "/disk/T/Документы");
	check("term with mc starts", t > 0, 1);
	mv_sleep_us(2500000);
	say("cost: the first screen: %s (us, bytes)\n", cost());
	shot("m1");

	/* 2. the cursor down to the long name, Ins Ins (2 selected: their sum), Down, Tab: the right panel active */
	keys("EMU KEYS 81 81u 81 81u 81 81u\n");
	keys("EMU KEYS 73 73u 73 73u\n");
	cost();
	keys("EMU KEYS 81 81u\n");
	say("cost: one Down: %s (us, bytes)\n", cost());
	keys("EMU KEYS 43 43u\n");
	shot("m2");

	/* 3. Tab back, Ctrl+F6 (by size), Home, into Документы (the 3rd now: .., Programs, Документы) and back by "..":
	 * the cursor on Документы */
	keys("EMU KEYS 43 43u 224 63 63u 224u\n");
	keys("EMU KEYS 74 74u 81 81u 81 81u 40 40u\n");
	keys("EMU KEYS 40 40u\n");
	shot("m3");

	/* 4. a command: sh -c in the panel's folder, its output on the terminal's own screen (Ctrl+O shows it) */
	type("echo hi > /ram/out.txt; pwd >> /ram/out.txt\n");
	mv_sleep_us(1500000);
	check_s("the command line: sh -c in the panel's folder", slurp("/ram/out.txt"), "hi\n/disk/T\n");
	keys("EMU KEYS 224 18 18u 224u\n");       /* Ctrl+O */
	shot("m4");
	keys("EMU KEYS 44 44u\n");                /* a key: the panels again */

	/* 5. cd here (the panel goes), End, Enter on ".." (back, on Programs), a smaller window: 70x22 */
	type("cd Programs\n");
	mv_sleep_us(300000);
	keys("EMU KEYS 77 77u 40 40u\n");
	point(40 + 666 + 2, 46 + 434 + 2, 0);
	point(40 + 666 + 2, 46 + 434 + 2, 1);
	point(40 + 666 + 2 - 80, 46 + 434 + 2 - 48, 1);
	point(40 + 666 + 2 - 80, 46 + 434 + 2 - 48, 0);
	mv_sleep_us(600000);
	shot("m5");

	/* 5b. Ctrl+H (.hidden away), * (the files the other way: all), the space (Programs too); Alt+F1: the volumes of the
	 * left panel, Down (/sd2); Esc; Ctrl+2, 3: the right panel on /ram */
	keys("EMU KEYS 224 11 11u 224u\n");
	type("*");
	keys("EMU KEYS 44 44u\n");
	keys("EMU KEYS 226 58 58u 226u\n");
	keys("EMU KEYS 81 81u\n");
	shot("m8");
	keys("EMU KEYS 41 41u\n");
	keys("EMU KEYS 224 31 31u 224u\n");
	keys("EMU KEYS 32 32u\n");                /* 3: /ram */
	shot("m9");

	/* 5c. a card in: Ctrl+2, 2 (/sd2: the emulator's volumes /disk, /sd2, /ram); taken out: the panel by itself to
	 * /disk (a command there says so) */
	say("EMU MEDIA sd2 swap\n");
	mv_sleep_us(1200000);
	keys("EMU KEYS 224 31 31u 224u\n");
	keys("EMU KEYS 31 31u\n");
	type("pwdx\b > /ram/p.txt\n");             /* Backspace: in the line (not Ctrl+H) */
	mv_sleep_us(1200000);
	check_s("a card in: Ctrl+2, 2: the right panel on it", slurp("/ram/p.txt"), "/sd2\n");
	say("EMU MEDIA sd2 eject\n");
	mv_sleep_us(1200000);
	type("pwd > /ram/p.txt\n");
	mv_sleep_us(1200000);
	check_s("  the card out: the panel to /disk by itself", slurp("/ram/p.txt"), "/disk\n");

	/* 6. F10: mc ends, the terminal with it */
	keys("EMU KEYS 67 67u\n");
	check("F10: mc ends, the terminal too", ends(t, 3000000), 0);
	mv_sleep_us(100000);
	check("  no terminal left", in_use(), 0);
	slurp("/disk/mc.cost");
	check("MC_COST unset", mv_setenv("MC_COST", 0), 0);
	t = term_of("/disk/System/Bin/sh.mvx", 0, 0);     /* the shell once (its first session keeps a little) */
	mv_sleep_us(1500000);
	type("echo ok > /ram/after.txt\n");
	mv_sleep_us(800000);
	slurp("/ram/after.txt");
	type("exit\n");
	check("a shell before", ends(t, 3000000), 0);
	mv_sleep_us(100000);
	uint32_t m0 = sram_free();              /* after the first: the caches filled */

	/* 7. from the shell: mc on an empty /ram (End, Enter, Ins, Del: nothing to do), F10: the shell's screen back */
	t = term_of("/disk/System/Bin/sh.mvx", 0, 0);
	mv_sleep_us(1500000);
	type("echo before\n");
	type("mc /ram /ram\n");
	mv_sleep_us(1500000);
	keys("EMU KEYS 77 77u 40 40u 73 73u 74 74u 40 40u\n");
	shot("m6");
	keys("EMU KEYS 67 67u\n");
	type("echo ok > /ram/after.txt\n");
	mv_sleep_us(800000);
	check_s("F10: the shell works on", slurp("/ram/after.txt"), "ok\n");
	shot("m7");
	type("exit\n");
	check("  exit", ends(t, 3000000), 0);
	mv_sleep_us(100000);
	check("  no terminal left", in_use(), 0);
	say("memory: %ld bytes less after all than after the first\n", (long)m0 - (long)sram_free());
	check("memory back", (long)m0 - (long)sram_free() <= 0, 1);

	/* 8. О9.5 the operations (o9-mc.png A4-A6, o95-ops.png C1-C6): mc /disk/T /ram. The order there: .., Programs,
	 * Документы, .hidden, the long name, big.bin, demo.sh, hello.lua, readme.txt, Привет.txt */
	t = term_of("/disk/System/Bin/mc.mvx", "/disk/T", "/ram");
	mv_sleep_us(2000000);
	keys("EMU KEYS 81 81u 73 73u\n");                       /* Programs selected */
	keys("EMU KEYS 81 81u 81 81u 81 81u 81 81u 81 81u\n");  /* hello.lua */
	keys("EMU KEYS 73 73u 73 73u\n");                       /* hello.lua, readme.txt */
	keys("EMU KEYS 62 62u\n");                              /* F5 */
	shot("m10");                                            /* C1: 2 files and a folder to /ram/ */
	keys("EMU KEYS 40 40u\n");
	mv_sleep_us(800000);
	struct mv_stat st = { .size = sizeof st };
	check("F5: the files copied, the folder too", mv_stat("/ram/readme.txt", &st) == 0 && st.bytes == 4714 && mv_stat("/ram/hello.lua", &st) == 0
	      && mv_stat("/ram/Programs", &st) == 0 && (st.mode & MV_S_IFMT) == MV_S_IFDIR, 1);
	check("  their time kept", mv_stat("/ram/readme.txt", &st) == 0 && st.mtime == T0 - 3600, 1);
	mv_utime("/ram/Programs", T0 - 7 * 86400);
	file("/ram/readme.txt", 10, T0 - 9 * 86400);            /* another readme there */
	keys("EMU KEYS 224 21 21u 224u\n");                     /* Ctrl+R */
	keys("EMU KEYS 82 82u 73 73u 82 82u 82 82u 73 73u\n");  /* readme.txt, hello.lua selected (the selection went) */
	keys("EMU KEYS 62 62u 40 40u\n");                       /* F5, Enter: hello.lua is there */
	mv_sleep_us(400000);
	shot("m11");                                            /* C2: taken, with "the same for the others" */
	keys("EMU KEYS 225 43 43u 225u 44 44u\n");              /* Shift+Tab: the box, Space */
	keys("EMU KEYS 43 43u 43 43u 40 40u\n");                /* Tab Tab: Пропустить, Enter */
	mv_sleep_us(600000);
	check("  skipped for all: the other readme kept", mv_stat("/ram/readme.txt", &st) == 0 && st.bytes == 10, 1);

	/* F6 of one: a new name here; F7 New (the whole name replaced); F8 it to the Trash */
	keys("EMU KEYS 74 74u 81 81u 81 81u 81 81u 81 81u 81 81u\n");   /* big.bin */
	keys("EMU KEYS 63 63u\n");
	keys("EMU KEYS 42 42u 42 42u 42 42u 42 42u 42 42u\n");  /* "/ram/" gone */
	type("big2.bin\n");
	mv_sleep_us(400000);
	check("F6: renamed here", mv_stat("/disk/T/big2.bin", &st) == 0 && st.bytes == 1048576 && mv_stat("/disk/T/big.bin", &st) < 0, 1);
	keys("EMU KEYS 64 64u\n");                              /* F7 */
	shot("m12");                                            /* C4 */
	type("New\n");
	mv_sleep_us(400000);
	check("F7: the folder made", mv_stat("/disk/T/New", &st) == 0 && (st.mode & MV_S_IFMT) == MV_S_IFDIR, 1);
	mv_utime("/disk/T/New", T0);
	keys("EMU KEYS 224 21 21u 224u\n");
	keys("EMU KEYS 65 65u\n");                              /* F8 on New (the cursor came on it) */
	shot("m13");                                            /* A6 */
	keys("EMU KEYS 40 40u\n");
	mv_sleep_us(400000);
	check("F8: to the Trash", mv_stat("/disk/T/New", &st) < 0 && mv_stat("/disk/.Trash/New", &st) == 0, 1);

	/* /ram: F8 is for good (asked, Cancel focused); then an error */
	keys("EMU KEYS 43 43u 74 74u 81 81u\n");                /* Tab, Home, Down: hello.lua (.. none at the root: Programs, hello, readme) */
	keys("EMU KEYS 65 65u\n");
	shot("m14");                                            /* C5 */
	keys("EMU KEYS 40 40u\n");                              /* Enter: Cancel */
	mv_sleep_us(300000);
	check("/ram, F8: Enter is Cancel", mv_stat("/ram/hello.lua", &st), 0);
	keys("EMU KEYS 65 65u 80 80u 40 40u\n");                /* F8, Left: Удалить насовсем, Enter */
	mv_sleep_us(300000);
	check("  Left, Enter: deleted", mv_stat("/ram/hello.lua", &st) < 0, 1);
	keys("EMU KEYS 64 64u\n");
	type("a/b\n");
	shot("m15");                                            /* C6: not a name */
	keys("EMU KEYS 40 40u\n");

	/* 1 MB copied: Esc stops it (the half-copied gone), then whole: its cost */
	keys("EMU KEYS 43 43u 74 74u 81 81u 81 81u 81 81u 81 81u 81 81u\n");   /* the left, big2.bin */
	keys("EMU KEYS 62 62u 40 40u\n");
	mv_sleep_us(700000);
	keys("EMU KEYS 41 41u\n");
	mv_sleep_us(400000);
	check("Esc: the copy stopped, nothing left", mv_stat("/ram/big2.bin", &st) < 0, 1);
	uint64_t c0 = mv_time_us();
	emu("EMU KEYS 62 62u 40 40u\n");
	while (mv_time_us() - c0 < 20000000 && !(mv_stat("/ram/big2.bin", &st) == 0 && st.bytes == 1048576 && mv_stat("/ram/big2.bin", &st) == 0 && st.mtime == T0 - 2 * 86400)) mv_sleep_us(20000);
	say("cost: 1 MB /disk -> /ram copied by mc (F5 Enter to its time set): %lu ms\n", (unsigned long)((mv_time_us() - c0) / 1000));
	check("  copied whole", st.bytes == 1048576, 1);
	keys("EMU KEYS 67 67u\n");
	check("F10: mc ends", ends(t, 3000000), 0);

	/* 9. О9.6 the console editor (o9-mc.png A9): F4 in mc /ram /disk/T on note.txt (/ram: Programs, big2.bin,
	 * note.txt, readme.txt); a line added to, found, Shift+F7, a line copied to the end, F10: saved */
	const char *note = "print(\"Привет из Lua!\")\nfor i = 1, 3 do\n  print(i * 10)\nend\n";
	int32_t f = mv_open("/ram/note.txt", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0);
	mv_write(f, note, (uint32_t)strlen(note));
	mv_close(f);
	mv_utime("/ram/note.txt", T0);
	const char *md = "Это текстовый файл Malvina OS.\nОткрой меня двойным щелчком: cat в Терминале.\n\n# Malvina Commander\n\n"
		"Две панели, клавиатура прежде всего:\n  F3  просмотр      F4  правка\n  F5  копия        F6  перенос / имя\n"
		"  F7  папка        F8  в корзину\n  Ctrl+O  панели прочь (вывод программ)\n  Alt+F1 / Alt+F2  тома слева / справа\n\n"
		"Строки длиннее экрана переносятся (F2) или режутся.\n\nШестнадцатеричный вид \xE2\x80\x94 F4.\n";
	f = mv_open("/ram/readme.md", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0);
	mv_write(f, md, (uint32_t)strlen(md));
	mv_close(f);
	mv_utime("/ram/readme.md", T0);
	t = term_of("/disk/System/Bin/mc.mvx", "/ram", "/disk/T");
	mv_sleep_us(2000000);
	keys("EMU KEYS 74 74u 81 81u 81 81u\n");               /* note.txt */
	keys("EMU KEYS 61 61u\n");                              /* F4 */
	mv_sleep_us(1500000);
	keys("EMU KEYS 81 81u 81 81u 77 77u\n");               /* line 3, End */
	type(" -- x10");
	shot("m16");                                            /* A9: "*", line 3 col 23 */
	keys("EMU KEYS 64 64u\n");                              /* F7 */
	type("print");
	shot("m17");                                            /* the search's question */
	keys("EMU KEYS 40 40u\n");                              /* round: line 1 */
	keys("EMU KEYS 225 64 64u 225u\n");                     /* Shift+F7: line 3 */
	keys("EMU KEYS 74 74u 225 77 77u 225u\n");              /* Home, Shift+End: line 3 selected */
	shot("m18");
	keys("EMU KEYS 224 6 6u 224u 224 77 77u 224u 224 25 25u 224u\n");   /* Ctrl+C, Ctrl+End, Ctrl+V */
	keys("EMU KEYS 67 67u\n");                              /* F10: changed, asked */
	shot("m19");
	keys("EMU KEYS 40 40u\n");                              /* Enter: Save */
	mv_sleep_us(800000);
	check_s("edit: F4, typed, found, copied, F10 Enter: saved", slurp_keep("/ram/note.txt"),
	        "print(\"Привет из Lua!\")\nfor i = 1, 3 do\n  print(i * 10) -- x10\nend\n  print(i * 10) -- x10");
	keys("EMU KEYS 61 61u\n");                              /* F4 again: z, Esc, Right (Don't save), Enter */
	mv_sleep_us(1500000);
	type("z");
	keys("EMU KEYS 41 41u\n");
	keys("EMU KEYS 79 79u 40 40u\n");
	mv_sleep_us(600000);
	check_s("  again, typed, Esc, Don't save: the file as saved", slurp_keep("/ram/note.txt"),
	        "print(\"Привет из Lua!\")\nfor i = 1, 3 do\n  print(i * 10) -- x10\nend\n  print(i * 10) -- x10");
	type("ls /ram > /ram/ls.txt\n");                         /* mc is back (its command line works) */
	mv_sleep_us(1200000);
	check("  mc back after edit", strstr(slurp("/ram/ls.txt"), "note.txt") != 0, 1);
	/* F3 on readme.md (A8), F4 hex, F4 back, F7 "commander" (the 4th line), F6 the editor there, Ctrl+Q, F3 back */
	keys("EMU KEYS 224 21 21u 224u\n");                     /* Ctrl+R (ls.txt gone) */
	keys("EMU KEYS 74 74u 81 81u 81 81u 81 81u\n");        /* readme.md */
	keys("EMU KEYS 60 60u\n");                              /* F3 */
	mv_sleep_us(500000);
	shot("m20");
	keys("EMU KEYS 61 61u\n");                              /* F4: hex */
	shot("m21");
	keys("EMU KEYS 61 61u 64 64u\n");                       /* F4: text, F7 */
	type("commander");                                      /* folded: "# Malvina Commander", the 4th line */
	shot("m22");
	keys("EMU KEYS 40 40u\n");
	shot("m23");
	keys("EMU KEYS 63 63u\n");                              /* F6: the editor on that line */
	mv_sleep_us(1500000);
	shot("m24");
	keys("EMU KEYS 224 20 20u 224u\n");                     /* Ctrl+Q: back to the view */
	mv_sleep_us(800000);
	keys("EMU KEYS 60 60u\n");                              /* F3: the panels */
	type("ls /ram > /ram/ls.txt\n");
	mv_sleep_us(1200000);
	check("  F3 back to the panels", strstr(slurp("/ram/ls.txt"), "readme.md") != 0, 1);
	keys("EMU KEYS 67 67u\n");
	check("F10: mc ends", ends(t, 3000000), 0);
	mv_sleep_us(100000);
	check("  nothing left", in_use(), 0);

	/* 10. О9.6 the menus (o96-menu.png D1-D7): mc /ram /disk/T. /ram: Programs, big2.bin, it's here.txt (the newest),
	 * note.txt, readme.md, readme.txt. F9: the left by time, the right by size, the hidden off; F2: the default menu;
	 * "Edit the user menu" writes it; a menu of our own: %f %s %d %D through sh; Ctrl+U; mc.cfg; mc again: as left */
	file("/ram/it's here.txt", 3, T0 + 60);
	mv_utime("/ram/note.txt", T0);                          /* saved by 9: today's date */
	mv_unlink(MC_MENU);
	t = term_of("/disk/System/Bin/mc.mvx", "/ram", "/disk/T");
	mv_sleep_us(2000000);
	keys("EMU KEYS 66 66u\n");                              /* F9: the left panel's menu */
	shot("m25");                                            /* D1 */
	keys("EMU KEYS 81 81u 81 81u 40 40u\n");               /* By time */
	keys("EMU KEYS 66 66u 80 80u\n");                       /* F9, Left: round to Правая */
	shot("m26");                                            /* D5: at the right edge */
	keys("EMU KEYS 81 81u 81 81u 81 81u 40 40u\n");        /* By size */
	keys("EMU KEYS 66 66u 79 79u 79 79u 79 79u\n");        /* F9, Right x3: Настройки */
	shot("m27");                                            /* D4 */
	keys("EMU KEYS 40 40u\n");                              /* the hidden off */
	keys("EMU KEYS 59 59u\n");                              /* F2: no mc.menu, the default */
	shot("m28");                                            /* D6 */
	keys("EMU KEYS 41 41u\n");
	keys("EMU KEYS 66 66u 79 79u 79 79u 81 81u 40 40u\n"); /* F9, Команды, Изменить меню: edit on mc.menu */
	mv_sleep_us(1500000);
	keys("EMU KEYS 67 67u\n");                              /* F10: edit ends (nothing changed) */
	mv_sleep_us(800000);
	check("Edit the user menu: the default written", !strncmp(slurp_keep(MC_MENU), "# Меню пользователя Malvina Commander (F2).\n", 60), 1);
	check("  its items", strstr(fb, "\nw Строки, слова, байты\n\twc %f\n") != 0, 1);
	const char *um = "# ours\ne Echo\n\techo %f / %s / %d / %D > /ram/um.txt\np Paths\n  echo %d %D > /ram/um2.txt\n";
	f = mv_open(MC_MENU, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0);
	mv_write(f, um, (uint32_t)strlen(um));
	mv_close(f);
	keys("EMU KEYS 74 74u 81 81u 73 73u 73 73u\n");        /* Home, Down: it's here.txt; Ins Ins: and note.txt; readme.md */
	keys("EMU KEYS 59 59u 8 8u\n");                         /* F2, e: at once */
	mv_sleep_us(1200000);
	check_s("F2 e: %f %s %d %D quoted through sh", slurp("/ram/um.txt"), "readme.md / it's here.txt note.txt / /ram / /disk/T\n");
	keys("EMU KEYS 224 24 24u 224u\n");                     /* Ctrl+U: the panels swapped */
	keys("EMU KEYS 67 67u\n");
	check("F10: mc ends", ends(t, 3000000), 0);
	check_s("mc.cfg written: the folders, the sorts (swapped with them), the hidden", slurp_keep(MC_CFG),
	        "# Malvina Commander: written by mc when it ends\nleft = /disk/T\nright = /ram\nsort.left = size\n"
	        "sort.right = time\nhidden = 0\nremember = 1\n");
	mv_utime(MC_CFG, T0);
	keep_cfg = 1;
	t = term_of("/disk/System/Bin/mc.mvx", 0, 0);           /* no folders given: mc.cfg's */
	mv_sleep_us(2000000);
	shot("m29");                                            /* /disk/T by size without .hidden, /ram by time */
	keys("EMU KEYS 59 59u 19 19u\n");                       /* F2, p */
	mv_sleep_us(1200000);
	check_s("  mc again: the folders back", slurp("/ram/um2.txt"), "/disk/T /ram\n");
	keys("EMU KEYS 67 67u\n");
	check("  F10: mc ends", ends(t, 3000000), 0);
	check("  nothing changed: mc.cfg not written", mv_stat(MC_CFG, &st) == 0 && st.mtime == T0, 1);
	mv_unlink(MC_CFG);
	mv_unlink(MC_MENU);
	mv_sleep_us(100000);
	check("  nothing left", in_use(), 0);

	/* 11. О9.6а more on the terminal (o96a-more.png E1-E4): 60 lines, a page, / malvina (folded: line 45), n: not
	 * found, b, Space to the end, q; then cat | more (the keys from the terminal, not from stdin) */
	f = mv_open("/ram/long.txt", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0);
	for (int i = 1; i <= 60; i++) {
		char ln[100];
		int n = snprintf(ln, sizeof ln, i == 45 ? "Строка %d: здесь слово Malvina\n" : "Строка %d — пример текста для more\n", i);
		mv_write(f, ln, (uint32_t)n);
	}
	mv_close(f);
	t = term_of("/disk/System/Bin/sh.mvx", 0, 0);
	mv_sleep_us(1500000);
	type("more /ram/long.txt\n");
	mv_sleep_us(800000);
	shot("m30");                                            /* E1: lines 1-24, "--Далее-- /ram/long.txt (N %)" */
	type("/malvina");
	shot("m31");                                            /* E2 */
	type("\n");
	mv_sleep_us(300000);
	shot("m32");                                            /* the page from line 45 */
	type("n");
	shot("m33");                                            /* E4: not found */
	type("b q");                                            /* back (21-44), Space: to the end, q */
	mv_sleep_us(500000);
	type("echo $? > /ram/more.txt\n");
	mv_sleep_us(800000);
	check_s("more: q, the shell back", slurp("/ram/more.txt"), "0\n");
	type("cat /ram/long.txt | more\n");
	mv_sleep_us(1000000);
	type(" ");
	mv_sleep_us(300000);
	shot("m34");                                            /* the pipe's second page: the keys came from the terminal */
	type("q");
	mv_sleep_us(400000);
	type("exit\n");
	check("  exit", ends(t, 3000000), 0);
	mv_unlink("/ram/long.txt");
	mv_sleep_us(100000);
	check("  nothing left", in_use(), 0);

	/* 11a. Б3 less on the terminal (b3-less.png L1-L6): 60 lines (line 10 long, 12 a tab, 45 and 50 Malvina), a page,
	 * / malvina (both highlighted), -N -S and Right, h, F with lines appended here, Ctrl+C, q: the shell's screen */
	f = mv_open("/ram/less.txt", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0);
	for (int i = 1; i <= 60; i++) {
		char ln[200];
		int n = i == 45 ? snprintf(ln, sizeof ln, "Строка 45: здесь слово Malvina\n")
		      : i == 50 ? snprintf(ln, sizeof ln, "Строка 50: и снова malvina\n")
		      : i == 10 ? snprintf(ln, sizeof ln, "Строка 10: длинная строка, она не помещается в ширину терминала и переносится на следующую\n")
		      : i == 12 ? snprintf(ln, sizeof ln, "Строка 12:\tтабуляция\n")
		      : snprintf(ln, sizeof ln, "Строка %d \xE2\x80\x94 пример текста для less\n", i);
		mv_write(f, ln, (uint32_t)n);
	}
	mv_close(f);
	t = term_of("/disk/System/Bin/sh.mvx", 0, 0);
	mv_sleep_us(1500000);
	type("echo before; less /ram/less.txt\n");
	mv_sleep_us(1000000);
	shot("m35");                                            /* L1: the page, the status */
	type("/malvina\n");
	mv_sleep_us(500000);
	shot("m36");                                            /* L2: found 2, highlighted */
	type("g-N-S");
	mv_sleep_us(300000);
	shot("m37");                                            /* L3: numbers, line 10 cut, ">" (Right: tests/b3less) */
	type("h");
	mv_sleep_us(300000);
	shot("m38");                                            /* L5: the help */
	type("q-N-SF");
	mv_sleep_us(600000);
	for (int k = 0; k < 50 && (f = mv_open("/ram/less.txt", MV_O_WRONLY | MV_O_APPEND, 0)) < 0; k++) mv_sleep_us(20000);   /* less does not
	                                                         * keep it open (FAT would refuse); it looks at it now and then: a try may fall on that */
	check("less F: the file can be written", f >= 0, 1);
	if (f >= 0) { mv_write(f, "STAT 61 2 41 0 430 43\nSTAT 62 2 45 0 437 42\n", 44); mv_close(f); }
	mv_sleep_us(1000000);
	shot("m39");                                            /* L4: waiting, the new lines at the bottom */
	keys("EMU KEYS 224 6 6u 224u\n");                      /* Ctrl+C: browsing again */
	type("q");
	mv_sleep_us(500000);
	type("echo after $?\n");
	mv_sleep_us(600000);
	shot("m40");                                            /* L6: the shell's screen as it was */
	type("less -N /ram/less.txt | tail -n 1 > /ram/l.txt\n");   /* not a terminal: as cat */
	mv_sleep_us(1500000);
	check_s("less not a terminal: as cat", slurp("/ram/l.txt"), "STAT 62 2 45 0 437 42\n");
	type("exit\n");
	check("  exit", ends(t, 3000000), 0);
	mv_unlink("/ram/less.txt");
	mv_sleep_us(100000);
	check("  nothing left", in_use(), 0);

	/* 12. О9.7 «Commander» (/disk/Programs on the board): the terminal built with TERM_MC runs mc by itself;
	 * its command line works, F10 closes it all */
	{
		const char *cav[] = { "Commander", 0 };
		struct mv_exec x = { sizeof x, "/disk/Commander.mvx", cav, 0, "/disk", { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
		t = mv_exec(&x);
		check("Commander: started", t > 0, 1);
		mv_sleep_us(1500000);
		type("pwd > /ram/c.txt\n");
		mv_sleep_us(1200000);
		check_s("  mc in it: its command line runs pwd", slurp("/ram/c.txt"), "/disk\n");
		mv_unlink("/ram/c.txt");
		keys("EMU KEYS 67 67u\n");
		check("  F10: mc and the window end", ends(t, 3000000), 0);
		mv_sleep_us(100000);
		check("  nothing left", in_use(), 0);
	}
	say("O9MC END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	return bad;
}
