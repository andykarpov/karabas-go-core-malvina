/* О5.6 o5cmd, the first task of the OS image: the commands of apps/cmd in /disk/System/Bin, run by sh -c
 * (their output through a file of /ram) and directly: FAT (names in another case, across volumes, a
 * volume's root), ps / kill / df / date, Ctrl+C, a reader gone, grep's stack, memory back after each. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "libs.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);

#define BIN "/disk/System/Bin/"
#define SH BIN "sh.mvx"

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
	say("%-56s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static const char *vis(const char *s)
{
	static char v[1600];
	size_t n = 0;
	for (; *s && n < sizeof v - 6; s++) {
		if (*s == '\n') { v[n++] = '\\'; v[n++] = 'n'; }
		else if (*s == '\t') { v[n++] = '\\'; v[n++] = 't'; }
		else if ((unsigned char)*s < 32) n += (size_t)snprintf(v + n, 6, "^%c", *s + '@');
		else v[n++] = *s;
	}
	v[n] = 0;
	return v;
}
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-56s %s\n", what, ok ? "ok" : "WRONG");
	if (!ok) { say("   got  '%s'\n", vis(got)); say("   want '%s'\n", vis(want)); bad++; }
}
static uint32_t sram_free(void)
{
	int32_t p[2];
	if (mv_pipe(p) == 0) { mv_close(p[0]); mv_close(p[1]); }
	struct mv_mem_info m = { sizeof m };
	mv_mem_info(&m);
	return m.sram_free;
}
static int32_t ends(mv_tid_t t, uint32_t us)
{
	int32_t code = -1000;
	return t >= 0 && mv_proc_wait(t, &code, us) == t ? code : -1000;
}
static mv_tid_t find_task(const char *name)
{
	uint32_t ids[64];
	int32_t n = mv_task_list(ids, 64);
	for (int32_t j = 0; j < n; j++) {
		struct mv_task_info i;
		memset(&i, 0, sizeof i);
		i.size = sizeof i;
		if (mv_task_info((mv_tid_t)ids[j], &i) >= 0 && i.state != MV_TASK_DONE && !strcmp(i.name, name)) return i.id;
	}
	return 0;
}

/* a program (sh or a command) with stdout and stderr to /ram/o, stdin a file or the given descriptor */
static char out[8000];
static int32_t code;
static uint32_t most_stack;
static mv_tid_t start_to(const char *path, const char *const *av, int32_t in, const char *o)
{
	mv_unlink(o);
	int32_t f = mv_open(o, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	int32_t own = in < 0 ? mv_open("/disk/g/sub/b.txt", MV_O_RDONLY, 0) : in;
	struct mv_exec x = { sizeof x, path, av, 0, "/disk", { own, f, f }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t t = mv_exec(&x);
	mv_close(f);
	if (in < 0) mv_close(own);
	return t;
}
static mv_tid_t start(const char *path, const char *const *av, int32_t in) { return start_to(path, av, in, "/ram/o"); }
static const char *finish(mv_tid_t t)
{
	code = -1000;
	most_stack = 0;
	if (t >= 0)
		for (int k = 0; k < 3000; k++) {
			struct mv_task_info i;
			memset(&i, 0, sizeof i);
			i.size = sizeof i;
			if (mv_task_info(t, &i) >= 0 && i.stack_used > most_stack) most_stack = i.stack_used;
			if (mv_proc_wait(t, &code, 10000) == t) break;
		}
	int32_t f = mv_open("/ram/o", MV_O_RDONLY, 0);
	int32_t n = f >= 0 ? mv_read(f, out, sizeof out - 1) : 0;
	mv_close(f);
	out[n > 0 ? n : 0] = 0;
	mv_unlink("/ram/o");
	return out;
}
static const char *shc(const char *text) { const char *av[] = { "sh", "-c", text, 0 }; return finish(start(SH, av, -1)); }
static int memcheck = 1;               /* 0: a process started before ends during the run */
static void t1(const char *text, const char *want, int32_t want_code)
{
	char what[80];
	snprintf(what, sizeof what, "%.56s", vis(text));
	uint32_t m = sram_free();
	check_s(what, shc(text), want);
	long d = (long)m - (long)sram_free();
	if (d && memcheck) { say("   memory %ld  WRONG\n", d); bad++; }
	if (code != want_code) { say("   code %ld, want %ld  WRONG\n", (long)code, (long)want_code); bad++; }
}
/* the output must start with want (the rest varies) */
static void t1p(const char *text, const char *want, int32_t want_code)
{
	char what[80];
	snprintf(what, sizeof what, "%.56s", vis(text));
	const char *got = shc(text);
	int ok = !strncmp(got, want, strlen(want)) && code == want_code;
	say("%-56s %s\n", what, ok ? "ok" : "WRONG");
	if (!ok) { say("   got  '%s' (code %ld)\n", vis(got), (long)code); say("   want '%s...'\n", vis(want)); bad++; }
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	check("the fs task", __mv_fs_start(), 0);
	mv_sleep_us(50000);
	uint32_t m0 = sram_free();
	char cmd[200];

	/* the plain ones */
	t1(BIN "echo.mvx not  the builtin", "not the builtin\n", 0);
	t1(BIN "echo.mvx -n x", "x", 0);
	t1("cat g/a.txt | head -n 2 | wc -l", "      2\n", 0);
	t1("head -1 g/a.txt g/sub/b.txt", "==> g/a.txt <==\nalpha\n\n==> g/sub/b.txt <==\nb\n", 0);
	t1("cat -n g/Мир.txt", "     1\tмир\n     2\tМИР\n", 0);
	t1("wc g/a.txt big.txt", "      3       3      17 g/a.txt\n  20000   20000  108894 big.txt\n  20003   20003  108911 total\n", 0);
	t1("cat nope", "cat: nope: no such file or directory\n", 1);
	uint64_t t0 = mv_time_us();
	t1("cat big.txt | head -n 1", "1\n", 0);
	say("cost: cat of 106 KB | head -n 1: %lu us\n", (unsigned long)(mv_time_us() - t0));
	t0 = mv_time_us();
	t1("wc -l big.txt", "  20000 big.txt\n", 0);
	say("cost: wc -l of 106 KB: %lu us\n", (unsigned long)(mv_time_us() - t0));

	/* ls: sorted by bytes (a Russian name after the Latin ones), the volumes at /, -l with the file's time */
	t1("ls g", "a.txt\nsub\nМир.txt\n", 0);
	t1("ls -l g/a.txt g/Мир.txt", "-rw-r--r--        17 2026-12-06 10:20 g/a.txt\n-rw-r--r--        14 2026-12-06 10:20 g/Мир.txt\n", 0);
#ifndef O5_BOARD                                /* the board has /sd2 (the user's card): "/" not touched there */
	t1("ls /", "disk\nram\n", 0);
#endif
	t1("ls -d g g/sub /ram", "/ram\ng\ng/sub\n", 0);
	t1("cd g; ls ../g/sub", "b.txt\n", 0);

	/* grep, find */
	t1("grep -n a g/a.txt", "1:alpha\n2:beta\n3:Gamma\n", 0);
	t1("grep -i ^g g/a.txt", "Gamma\n", 0);
	t1("grep -E 'ph|ta' g/a.txt", "alpha\nbeta\n", 0);
	t1("grep -c мир g/Мир.txt; grep -ic мир g/Мир.txt", "1\n2\n", 0);   /* -i: Cyrillic folded too (OS-API 59) */
	t1("find g -iname 'МИР*'", "g/Мир.txt\n", 0);
	t1("grep x g/a.txt", "", 1);
	t1("grep -c '^1.*9$' big.txt", "1111\n", 0);
	t1("find g", "g\ng/a.txt\ng/sub\ng/sub/b.txt\ng/Мир.txt\n", 0);
	t1("find /disk -iname '*.TXT' -type f", "/disk/big.txt\n/disk/g/a.txt\n/disk/g/sub/b.txt\n/disk/g/Мир.txt\n/disk/n300.txt\n", 0);
#ifndef O5_BOARD
	t1("find / -maxdepth 1", "/\n/disk\n/ram\n", 0);
#endif

	/* mkdir, cp, mv, rm on FAT: names in another case are the same name; across volumes */
	t1("mkdir -p /ram/x/y && ls /ram/x", "y\n", 0);
	t1("mkdir /ram/x", "mkdir: /ram/x: already exists\n", 1);
	t1("cp g/a.txt /ram/x && cat /ram/x/a.txt", "alpha\nbeta\nGamma\n", 0);
	t1("cp g/a.txt g/A.txt; cat g/a.txt", "cp: g/a.txt: the same file\nalpha\nbeta\nGamma\n", 0);
	t1("cp -r g /ram/g2 && find /ram/g2", "/ram/g2\n/ram/g2/a.txt\n/ram/g2/sub\n/ram/g2/sub/b.txt\n/ram/g2/Мир.txt\n", 0);
	t1("mv /ram/g2 /disk/g3 && ls /ram && find g3", "o\nx\ng3\ng3/a.txt\ng3/sub\ng3/sub/b.txt\ng3/Мир.txt\n", 0);
	t1("mv g3/a.txt g3/A.txt && ls g3", "A.txt\nsub\nМир.txt\n", 0);
	t1("mv g3 G3 && ls -d G3 && cat G3/A.txt", "G3\nalpha\nbeta\nGamma\n", 0);
	t1("mv G3 G3/sub", "mv: G3: a directory into itself\n", 1);
	t1("cp big.txt /ram/big && wc -c /ram/big", " 108894 /ram/big\n", 0);
#ifdef O5_BOARD
#define AUTORUN "AUTORUN.MVX\n"                 /* the board's image starts this test from it */
#else
#define AUTORUN ""
#endif
	t1("rm -r G3 /ram/x /ram/big && ls; ls /ram", AUTORUN "System\nbig.txt\ng\nn300.txt\no\n", 0);   /* o: this output */
#ifndef O5_BOARD
	t1("rm -r /disk /ram /", "rm: /disk: a volume's root is not removed\nrm: /ram: a volume's root is not removed\nrm: /: a volume's root is not removed\n", 1);
#else
	t1("rm -r /disk /ram", "rm: /disk: a volume's root is not removed\nrm: /ram: a volume's root is not removed\n", 1);
#endif
	t1("rm g", "rm: g: is a directory (rm -r removes it)\n", 1);
	t1("rm -r ..", "rm: ..: not removed (. or ..)\n", 1);

	/* date: the clock as the top bar shows it. Not on the board: its clock is the MCU's, shared by every core
	 * (a crashed run left it in 2028, 2026-12-06) */
#ifndef O5_BOARD
	int64_t clk = mv_clock();
	t1("date -s '2026-12-06 18:05:30' && date '+%Y-%m-%d %H:%M'", "2026-12-06 18:05\n", 0);
	check("  the clock set", (long)(mv_clock() - 1796580330), 0);
	t1("date -s '2028-02-29 23:59' && date", "2028-02-29 23:59:00\n", 0);
	mv_clock_set(clk);
#endif
	t1("date -s '2026-02-29 10:00'", "date: 2026-02-29 10:00: not a time\nusage: date [+FORMAT] | date -s \"YYYY-MM-DD HH:MM[:SS]\" | date -n\n", 2);

	/* df: /disk (this image), /ram; the emulator has no /sd2 */
	const char *d = shc("df");
	say("df:\n%s", d);
	check("df: the header", !strncmp(d, "VOLUME FS         SIZE     USED     FREE USE%  LABEL\n", 53), 1);
	const char *dl = strstr(d, "\n/disk  FAT16       16M ");   /* the used part: the size of the commands in the image */
	check("  /disk", dl && dl[31] == 'K' && strstr(dl, "%  O5CMD\n") ? 1 : 0, 1);   /* used, free: what the image holds */
	check("  /ram", strstr(d, "\n/ram   FAT12      4.0M       0K     4.0M   0%  RAM\n") ? 1 : 0, 1);

	/* ps, kill */
	d = shc("ps");
	say("ps:\n%s", d);
	check("ps: the header", !strncmp(d, "  PID  MEM KB    CPU s  TASKS  NAME\n", 35), 1);
	check("  sh in it", strstr(d, "  sh\n") ? 1 : 0, 1);
	check("  ps in it", strstr(d, "  ps\n") ? 1 : 0, 1);
	t1p("ps -t", "  TID   PID STATE PRI  STACK USED / SIZE  NAME\n", 0);
	const char *sav[] = { "spin", 0 };
	mv_tid_t sp = start_to(BIN "spin.mvx", sav, -1, "/ram/s");   /* not /ram/o: the next runs open it anew */
	mv_sleep_us(200000);
	memcheck = 0;
	snprintf(cmd, sizeof cmd, "kill %ld", (long)sp);
	t1(cmd, "", 0);
	check("  spin ended by kill (Ctrl+C)", ends(sp, 1000000), 130);
	const char *stav[] = { "stubborn", 0 };
	mv_tid_t st = start_to(BIN "stubborn.mvx", stav, -1, "/ram/s");
	mv_sleep_us(200000);
	snprintf(cmd, sizeof cmd, "kill %ld; kill -9 %ld", (long)st, (long)st);
	t1(cmd, "", 0);
	check("  stubborn ended by kill -9", ends(st, 1000000), MV_EXIT_KILLED);
	mv_unlink("/ram/s");
	memcheck = 1;
	mv_tid_t fs = find_task("fs");
	check("  the fs task found", fs > 0, 1);
	snprintf(cmd, sizeof cmd, "kill -9 %ld", (long)fs);
	char want[80];
	snprintf(want, sizeof want, "kill: %ld: a task of the system\n", (long)fs);
	t1(cmd, want, 1);
	t1("kill 99999", "kill: 99999: no such process\n", 1);
	t1("kill -HUP 1", "kill: -HUP: unknown signal\nusage: kill [-KILL | -9 | -BREAK | -INT] ID...\n", 2);

	/* Ctrl+C to a command waiting for its stdin, and to a long walk */
	int32_t p[2];
	check("a pipe", mv_pipe(p), 0);
	const char *cav[] = { "cat", 0 };
	mv_tid_t c = start(BIN "cat.mvx", cav, p[0]);
	mv_close(p[0]);
	mv_write(p[1], "x\n", 2);
	mv_sleep_us(200000);
	mv_signal(c, MV_SIG_BREAK);
	check("cat waiting for its stdin: Ctrl+C", ends(c, 1000000), 130);
	mv_close(p[1]);
	const char *fav[] = { "grep", "-c", "9", "big.txt", "big.txt", "big.txt", "big.txt", "big.txt", "big.txt", 0 };
	c = start(BIN "grep.mvx", fav, -1);
	mv_sleep_us(300000);
	mv_signal(c, MV_SIG_BREAK);
	check("grep over files: Ctrl+C", ends(c, 1000000), 130);
	finish(-1);

	/* grep's stack and time: an expression with alternatives and stars on 300 lines */
	const char *gav[] = { "grep", "-cE", "^(1|2|3)*(4|5)*[0-9]*(9|8)$", "n300.txt", 0 };
	t0 = mv_time_us();
	check_s("grep -cE with alternatives", finish(start(BIN "grep.mvx", gav, -1)), "60\n");
	say("cost: grep -cE with alternatives, 300 lines: %lu us\n", (unsigned long)(mv_time_us() - t0));
	say("stack: grep at most %lu bytes of 16384\n", (unsigned long)most_stack);
	check("  grep's stack under 12 KB", most_stack < 12288, 1);

	/* О9.6а: tail (a FAT file read from its end), more not on a terminal, touch, rmdir, pwd, basename, dirname,
	 * sleep, true, false */
	t0 = mv_time_us();
	t1("tail -n 2 big.txt", "19999\n20000\n", 0);
	say("cost: tail -n 2 of 106 KB on FAT: %lu us\n", (unsigned long)(mv_time_us() - t0));
	t1("tail -c 6 big.txt; tail -n +19999 big.txt", "20000\n19999\n20000\n", 0);
	t1("cat big.txt | tail -n 1", "20000\n", 0);
	t1("tail -n 1 g/a.txt g/Мир.txt", "==> g/a.txt <==\nGamma\n\n==> g/Мир.txt <==\nМИР\n", 0);
	t1("more g/a.txt", "alpha\nbeta\nGamma\n", 0);
	t1("touch /ram/new.txt G/A.TXT && ls /ram/new.txt && cat g/a.txt", "/ram/new.txt\nalpha\nbeta\nGamma\n", 0);
	struct mv_stat ts = { .size = sizeof ts };
	check("  touch: g/a.txt's time now (not 2026-12-06 10:20)", mv_stat("/disk/g/a.txt", &ts) == 0 && ts.mtime > 1796552400 + 3600, 1);
	t1("touch -c /ram/none; ls /ram/none", "ls: /ram/none: no such file or directory\n", 1);
	t1("mkdir -p /ram/r/a/b && rmdir -p /ram/r/a/b && ls /ram/r", "ls: /ram/r: no such file or directory\n", 1);
	t1("rmdir g; rmdir g/a.txt", "rmdir: g: directory not empty\nrmdir: g/a.txt: not a directory\n", 1);
	t1("cd /ram && pwd; cd /disk/g/sub && pwd", "/ram\n/disk/g/sub\n", 0);
	t1("basename /disk/g/Мир.txt .txt; dirname /disk/g/Мир.txt; dirname Мир.txt", "Мир\n/disk/g\n.\n", 0);
	t1("true && false || echo no", "no\n", 0);
	t0 = mv_time_us();
	t1("sleep 0.3", "", 0);
	unsigned long sl = (unsigned long)((mv_time_us() - t0) / 1000);
	check("  sleep 0.3: 0.3 s and a little", sl >= 300 && sl < 900, 1);
	const char *tav[] = { "tail", "-n", "1", "-f", "g/a.txt", 0 };
	c = start(BIN "tail.mvx", tav, -1);
	mv_sleep_us(400000);
	int32_t af = mv_open("/disk/g/a.txt", MV_O_WRONLY | MV_O_APPEND, 0);
	mv_write(af, "delta\n", 6);
	mv_close(af);
	mv_sleep_us(600000);
	mv_signal(c, MV_SIG_BREAK);
	check("tail -f: Ctrl+C", ends(c, 1000000), 130);
	check_s("  tail -f: what came after", finish(-1), "Gamma\ndelta\n");
	/* О9.6а part 2: sort, uniq, cut, tr, tee, seq, env, which, xargs */
	t1("sort g/a.txt; sort -f -r g/a.txt", "Gamma\nalpha\nbeta\ndelta\nGamma\ndelta\nbeta\nalpha\n", 0);
	t0 = mv_time_us();
	t1("sort -rn big.txt | head -n 2", "20000\n19999\n", 0);
	say("cost: sort -rn of 20000 lines (106 KB) on FAT: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	t1("seq 3 | xargs -I @ echo a | uniq -c", "      3 a\n", 0);
	t1("cut -c 1-2 g/Мир.txt; echo мир | tr а-я А-Я; echo a:b:c | cut -d : -f 2-", "ми\nМИ\nМИР\nb:c\n", 0);
	t1("echo x | tee /ram/t1 && cat /ram/t1 && rm /ram/t1", "x\nx\n", 0);
	t1("seq 0.5 0.25 1", "0.50\n0.75\n1.00\n", 0);
	t1("env -i A=1 B=2; export Q=7; env | grep ^Q=", "A=1\nB=2\nQ=7\n", 0);
	t1("env -i X=5 sh -c 'echo $X $PATH'", "5 /disk/System/Bin:.\n", 0);
	t1("which ls sh; which nosuch; echo $?", BIN "ls.mvx\n" BIN "sh.mvx\n1\n", 0);
	t1("seq 4 | xargs echo; seq 3 | xargs -I @ echo [@]", "1 2 3 4\n[1]\n[2]\n[3]\n", 0);
	t1("echo a | xargs false; echo $?; echo a | xargs nosuch; echo $?", "123\nxargs: nosuch: not found\n127\n", 0);
	{                                       /* Ctrl+C to xargs: on to its sleep, both end */
		int32_t f = mv_open("/ram/x5", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
		mv_write(f, "5\n", 2);
		mv_close(f);
		int32_t in = mv_open("/ram/x5", MV_O_RDONLY, 0);
		const char *xav[] = { "xargs", "sleep", 0 };
		c = start(BIN "xargs.mvx", xav, in);
		mv_close(in);
		mv_sleep_us(400000);
		check("  xargs sleep 5 running", find_task("sleep") != 0, 1);
		mv_signal(c, MV_SIG_BREAK);
		t0 = mv_time_us();
		check("xargs sleep: Ctrl+C on to sleep, 130", ends(c, 1000000), 130);
		check("  in under 0.5 s, sleep gone", mv_time_us() - t0 < 500000 && !find_task("sleep"), 1);
		finish(-1);
		mv_unlink("/ram/x5");
	}

	/* О9.6а part 3: du, cmp, diff, hexdump (g/a.txt has "delta" from tail -f) */
	t1("du -b g; du -s g", "2\tg/sub\n39\tg\n1\tg\n", 0);
	t1("cmp g/a.txt g/a.txt && cmp big.txt n300.txt", "cmp: EOF on n300.txt after byte 1092\n", 1);
	t1("cmp g/a.txt g/Мир.txt", "g/a.txt g/Мир.txt differ: byte 1, line 1\n", 1);
	t1("head -n 5 n300.txt > /ram/d1; head -n 6 n300.txt | tail -n 4 > /ram/d2; diff -u /ram/d1 /ram/d2; rm /ram/d1 /ram/d2",
	   "--- /ram/d1\n+++ /ram/d2\n@@ -1,5 +1,4 @@\n-1\n-2\n 3\n 4\n 5\n+6\n", 0);
	t0 = mv_time_us();
	t1("cat n300.txt big.txt > /ram/bb; diff big.txt /ram/bb | wc -l; rm /ram/bb", "    301\n", 0);
	say("cost: cat + diff of 20000 and 20300 lines (300 new): %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	t1("hexdump -n 20 big.txt", "00000000  31 0a 32 0a 33 0a 34 0a  35 0a 36 0a 37 0a 38 0a  |1.2.3.4.5.6.7.8.|\n00000010  39 0a 31 30                                       |9.10|\n00000014\n", 0);
	t1("hexdump -s 10 -n 4 g/Мир.txt", "0000000a  98 d0 a0 0a                                       |....|\n0000000e\n", 0);

	mv_sleep_us(100000);
	check("memory back after all", (long)m0 - (long)sram_free(), 0);
	say("O5CMD END %d WRONG\n", bad);
	__mv_fs_quit();
	return bad;
}
