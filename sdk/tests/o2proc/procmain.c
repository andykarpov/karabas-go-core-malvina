/* О2 o2proc, the first task of the OS image: processes (mv_exec, mv_proc_wait, mv_proc_args, mv_getenv)
 * and the library registry (libs.c), with programs and libraries from the pack in the image.
 * Every case also checks that nothing stays behind: free SRAM, task slots, loaded libraries. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "libs.h"
#include "c.h"                          /* the slots of c (C_SLOT_*, made by tools/libcsort.py) */

mv_tid_t k_mem_owner_at(const void *a);        /* kernel/mem.c (the test is linked with the kernel) */

void __mv_kdebug(const char *s);
extern const uint8_t __lib_table_dos[];

static int bad;
static void say(const char *f, ...)
{
	char b[256];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-48s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-48s %s  %s\n", what, got, ok ? "ok" : "WRONG");
	if (!ok) { say("    want %s\n", want); bad++; }
}

static uint32_t sram_free(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m.sram_free; }
static int32_t ntasks(void) { uint32_t ids[64]; return mv_task_list(ids, 64); }
#define BUILTIN 8                       /* exec, dos, gfx, wm, snd (О7.1), locale (OS-API 59), ui, net (Н1.2) */
static int32_t nlibs(void) { return __mv_lib_loaded(0); }
static uint32_t loads(void) { uint32_t n; __mv_lib_loaded(&n); return n; }

static char buf[4][200];
static char hex[4][12];
static const char *const env[] = { "HOME=/home/andy", "LANG=ru", 0 };

/* run `path` with argv { name, buf[k], more... }; the child id or MV_E* */
static mv_tid_t start(const char *path, int k, const char *more, int8_t prio)
{
	snprintf(hex[k], sizeof hex[k], "%lx", (unsigned long)buf[k]);
	buf[k][0] = 0;
	const char *argv[] = { path, hex[k], more, 0 };
	struct mv_exec e = { sizeof e, path, argv, env, 0, { -1, -1, -1 }, 0, prio, { 0 } };
	return mv_exec(&e);
}
static mv_tid_t run2(const char *path, const char *what, const char *tag)
{
	const char *argv[] = { path, what, tag, 0 };
	struct mv_exec e = { sizeof e, path, argv, 0, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&e);
}
static mv_tid_t run_env(const char *path, const char *const *envp)
{
	const char *argv[] = { path, 0 };
	struct mv_exec e = { sizeof e, path, argv, envp, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&e);
}
static int32_t code_of(mv_tid_t t)
{
	int32_t code = -1000;
	return t > 0 && mv_proc_wait(t, &code, 10000000) == t ? code : -1000;
}
static int32_t exec_err(const char *path, const char *cwd, uint32_t flags)
{
	const char *argv[] = { path, 0 };
	struct mv_exec e = { sizeof e, path, argv, 0, cwd, { -1, -1, -1 }, flags, 0, { 0 } };
	return mv_exec(&e);
}

static mv_tid_t waited;
static int32_t waiter(void *arg)                /* another task of this process waits for a child */
{
	int32_t code = 0;
	mv_err_t r = mv_proc_wait(waited, &code, 2000000);
	*(int32_t *)arg = code;
	return r;
}

static mv_tid_t th_child;
static int32_t starter(void *arg)               /* starts a child and ends before it */
{
	(void)arg;
	th_child = start("args", 3, "~", MV_PRI_NORMAL);
	return 0;
}

static mv_tid_t polled;
static int32_t polled_code;
static int32_t poller(void *arg)                /* a sibling that keeps asking for any ended child */
{
	(void)arg;
	for (int i = 0; i < 2000; i++) {
		int32_t c;
		mv_tid_t r = mv_proc_wait(-1, &c, 1000);
		if (r > 0) { polled = r; polled_code = c; break; }
		if (r == MV_ESRCH) mv_sleep_us(500);
	}
	return 0;
}

/* a task that opens a library and holds it until `release`: the result of its slot 1 (slow_fn: 8), 100
 * (opened, not called), -1 (not opened) */
struct op { const char *name; int32_t result; };
static volatile int release;
static int32_t opener(void *arg)
{
	struct op *o = arg;
	mv_lib_t *l = mv_lib_open(o->name, 1);
	o->result = !l ? -1 : strcmp(o->name, "slow") ? 100 : ((int (*)(void))mv_lib_slot(l, 1))();
	while (!release) mv_sleep_us(1000);
	mv_lib_close(l);
	return 0;
}
static mv_tid_t run_opener(struct op *o, const char *name)
{
	o->name = name;
	o->result = -2;
	struct mv_spawn sp = { sizeof sp, opener, o, 0, MV_PRI_NORMAL, { 0 }, name };
	return mv_task_spawn(&sp);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	int32_t code;
	char want[200];
	const uint32_t *dos = (const uint32_t *)__lib_table_dos;
	check("dos: slots of the table", dos[0], 43);   /* 71: mv_dir_watch (40), 91: mv_boot (41) */
	check("dos: mv_exec / proc_wait / getenv / setenv / args there", dos[29] && dos[30] && dos[31] && dos[32] && dos[33], 1);
	check("dos: every slot has a function (the later ones answer MV_ENOSYS)", dos[11] && dos[28] && dos[34] && dos[37], 1);
	check("  mv_pipe (О5.1) by its slot: NULL MV_EFAULT", ((mv_err_t (*)(int32_t *))dos[34])(0), MV_EFAULT);
	check("  mv_pty_open (О5.2) by its slot: NULL MV_EFAULT", ((mv_err_t (*)(int32_t *, int32_t *))dos[35])(0, 0), MV_EFAULT);
	check("built-in libraries (exec, dos, gfx, wm, snd, locale, ui, net)", nlibs(), BUILTIN);
	/* the start of the OS: c is resident, loaded once, never unloaded (spec correction 35) */
	check("the OS's start loads c", __mv_lib_preload("c"), 0);
	check("  the built-in ones and c", nlibs(), BUILTIN + 1);
	check("  a library that is not resident: refused", __mv_lib_preload("slow"), MV_EINVAL);
	check("  and not kept", nlibs(), BUILTIN + 1);
	check("  nothing there: MV_ENOENT", __mv_lib_preload("nothere"), MV_ENOENT);
	uint32_t L0 = loads();
	uint32_t m0 = sram_free();
	int32_t t0 = ntasks();

	/* a program of each compiler: argv, envp, the exit code; c stays */
	const char *prog[2] = { "args", "argsv" };
	for (int i = 0; i < 2; i++) {
		char what[64];
		mv_tid_t t = start(prog[i], i, "~", MV_PRI_NORMAL);      /* sleeps: alive while we look */
		snprintf(what, sizeof what, "%s: mv_exec gives a process", prog[i]);
		check(what, t > 0, 1);
		check("  libc loaded for it while it runs", nlibs(), BUILTIN + 1);
		mv_lib_t *c = mv_lib_open("c", 1);
		check("  its block belongs to the system", c ? k_mem_owner_at(mv_lib_slot(c, 1)) : -1, 0);
		mv_lib_close(c);
		if (i == 0) {                   /* correction 72: the file of a running program, the system flag */
			char pb[64], sm[4];
			check_s("  mv_proc_path: as mv_exec got it", mv_proc_path(t, pb, sizeof pb) == (int32_t)strlen(prog[i]) ? pb : "?", prog[i]);
			check("  mv_proc_path: no room", mv_proc_path(t, sm, sizeof sm), MV_EINVAL);
			check("  mv_proc_path: not a process", mv_proc_path(0x7F01, pb, sizeof pb), MV_ESRCH);
			struct mv_task_info ti = { sizeof ti };
			check("  mv_task_info: a program is not of the system", mv_task_info(t, &ti) == 0 ? ti.flags : -1, 0);
		}
		snprintf(what, sizeof what, "%s: mv_proc_wait gives its id", prog[i]);
		check(what, mv_proc_wait(t, &code, 2000000), t);
		check("  exit code 40 + argc", code, 43);
		snprintf(want, sizeof want, "3|%s|%s|~|/home/andy|ru", prog[i], hex[i]);
		check_s("  argv and environment", buf[i], want);
		check("  memory back at the reap (libc too)", sram_free(), m0);   /* before nlibs(): its gc */
		check("  c stays (resident)", nlibs(), BUILTIN + 1);
	}
	check("c not loaded again by programs", loads(), L0);
	/* a library that is not resident goes at the reap of its last user (before any registry call) */
	mv_tid_t ns = start("needslow", 0, "~", MV_PRI_NORMAL);
	check("a program needing slow: its code (slow_fn)", ns > 0 && mv_proc_wait(ns, &code, 2000000) == ns ? code : -1, 8);
	check("  slow gone at the reap (memory)", sram_free(), m0);
	check("  registry: the built-in ones, c", nlibs(), BUILTIN + 1);
	ns = start("needslow", 0, "!", MV_PRI_NORMAL);
	check("a program needing slow crashes", ns > 0 && mv_proc_wait(ns, &code, 2000000) == ns ? code : -1, (long)(MV_EXIT_CRASHED | 4 << 16));
	check("  slow gone at the reap of the crashed one (memory)", sram_free(), m0);
	check("  registry: the built-in ones, c", nlibs(), BUILTIN + 1);
	/* a detached one is never reaped: its library goes at the next mv_exec of anyone */
	snprintf(hex[0], sizeof hex[0], "%lx", (unsigned long)buf[0]);
	{
		const char *av[] = { "needslow", hex[0], "~", 0 };
		struct mv_exec dx = { sizeof dx, "needslow", av, env, 0, { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
		ns = mv_exec(&dx);
	}
	check("a detached program needing slow runs", ns > 0, 1);
	struct mv_task_info dti = { sizeof dti };
	for (int i = 0; i < 300 && mv_task_info(ns, &dti) == 0; i++) mv_sleep_us(1000);
	check("  it ended and is gone (no reap)", mv_task_info(ns, &dti), MV_ESRCH);
	check("  slow gone at the next registry call", nlibs(), BUILTIN + 1);
	{
		char pb[64];
		check("mv_proc_path: an ended process: MV_ESRCH", mv_proc_path(ns, pb, sizeof pb), MV_ESRCH);
	}
	check("  memory back", sram_free(), m0);

	/* a child that ended but is not reaped yet holds nothing any more */
	mv_tid_t z = start("args", 0, "quick", MV_PRI_NORMAL);
	struct mv_task_info ti = { sizeof ti };
	for (int i = 0; i < 100 && !mv_task_info(z, &ti) && ti.state != MV_TASK_DONE; i++) mv_sleep_us(1000);
	check("ended, not reaped: state DONE", ti.state, MV_TASK_DONE);
	check("  nothing else loaded", nlibs(), BUILTIN + 1);
	check("  reaped", mv_proc_wait(z, &code, 0), z);
	check("  memory back at the reap", sram_free(), m0);

	/* two alive at once (each sleeps): one libc for both, each holds it; any-child waits */
	uint32_t l0 = loads();
	mv_tid_t a = start("args", 0, "~", MV_PRI_NORMAL), b = start("argsv", 1, "~", MV_PRI_NORMAL);
	check("two at once: both start", a > 0 && b > 0, 1);
	check("  c already there for both (no load)", loads() - l0, 0);
	mv_tid_t w1 = mv_proc_wait(-1, &code, 2000000);
	check("  mv_proc_wait(-1): one of them", w1 == a || w1 == b, 1);
	check("  its code", code, 43);
	mv_tid_t w2 = mv_proc_wait(-1, &code, 2000000);
	check("  mv_proc_wait(-1): the other", w2 == (w1 == a ? b : a), 1);
	check("  its code", code, 43);
	snprintf(want, sizeof want, "3|args|%s|~|/home/andy|ru", hex[0]);
	check_s("  output of the gcc one", buf[0], want);
	snprintf(want, sizeof want, "3|argsv|%s|~|/home/andy|ru", hex[1]);
	check_s("  output of the vbcc one", buf[1], want);
	check("  no child left: MV_ESRCH", mv_proc_wait(-1, &code, 0), MV_ESRCH);

	/* a child of higher priority runs at once: it must own its block from its first instruction */
	a = start("args", 2, "two words", 5);
	check("higher priority child: started", a > 0, 1);
	check("  ended with its code", mv_proc_wait(a, &code, 2000000) == a && code == 43, 1);
	snprintf(want, sizeof want, "3|args|%s|two words|/home/andy|ru", hex[2]);
	check_s("  its output", buf[2], want);
	check("  memory back", sram_free(), m0);

	/* another task of the parent process waits for the child */
	waited = start("args", 3, "~", MV_PRI_NORMAL);
	int32_t wcode = 0, wr;
	struct mv_spawn sp = { sizeof sp, waiter, &wcode, 0, MV_PRI_NORMAL, { 0 }, "waiter" };
	mv_tid_t wt = mv_task_spawn(&sp);
	check("a thread waits for the child: its result", mv_task_wait(wt, &wr, 2000000) == 0 && wr == waited, 1);
	check("  the child's code", wcode, 43);

	/* the task that started a child is gone (reaped): the process still gets the child's code */
	struct mv_spawn s1 = { sizeof s1, starter, 0, 0, MV_PRI_NORMAL, { 0 }, "starter" };
	mv_task_wait(mv_task_spawn(&s1), &wr, 2000000);
	check("child of a thread that ended: started", th_child > 0, 1);
	check("  the process reaps it with its code", mv_proc_wait(th_child, &code, 2000000) == th_child && code == 43, 1);

	/* a sibling polls mv_proc_wait(-1) while mv_exec waits for a quick child: the child (priority 5)
	 * ends before mv_exec runs again, the sibling (6) would reap it first */
	struct mv_spawn s2 = { sizeof s2, poller, 0, 0, 6, { 0 }, "poller" };
	mv_tid_t pt = mv_task_spawn(&s2);
	a = start("args", 2, "quick", 5);
	check("a sibling polls: mv_exec still gives the id", a > 0, 1);
	mv_task_wait(pt, &wr, 3000000);
	check("  then the sibling reaps it", polled == a && polled_code == 43, 1);

	/* two tasks need the same library at once: one loads it, the other waits; one load */
	struct op o1, o2;
	uint32_t l1 = loads();
	release = 0;
	mv_tid_t ta = run_opener(&o1, "slow"), tb = run_opener(&o2, "slow");
	mv_sleep_us(60000);
	check("two tasks open a loading library: one load", loads() - l1, 1);
	release = 1;
	mv_task_wait(ta, &wr, 2000000);
	mv_task_wait(tb, &wr, 2000000);
	check("  both got it", o1.result == 8 && o2.result == 8, 1);
	check("  unloaded after both closed", nlibs(), BUILTIN + 1);

	/* its loader is killed while another task waits: the waiter loads it */
	l1 = loads();
	release = 0;
	ta = run_opener(&o1, "slow");
	mv_sleep_us(5000);                      /* in its init now */
	tb = run_opener(&o2, "slow");
	mv_sleep_us(5000);
	check("loader killed: kill", mv_task_kill(ta), 0);
	mv_task_wait(ta, &wr, 2000000);
	mv_sleep_us(60000);
	check("  the waiter loaded it (one load done)", loads() - l1, 1);
	release = 1;
	mv_task_wait(tb, &wr, 2000000);
	check("  the waiter got it", o2.result, 8);
	check("  unloaded", nlibs(), BUILTIN + 1);
	check("  memory back (the killed load too)", sram_free(), m0);

	/* two tasks load the two halves of a cycle: both refused, nobody hangs */
	release = 1;
	ta = run_opener(&o1, "cyca");
	tb = run_opener(&o2, "cycb");
	check("cycle across two loaders: both end", mv_task_wait(ta, &wr, 2000000) == 0 && mv_task_wait(tb, &wr, 2000000) == 0, 1);
	check("  both refused", o1.result == -1 && o2.result == -1, 1);
	check("  nothing loaded or loading", nlibs(), BUILTIN + 1);
	check("  memory back", sram_free(), m0);

	/* a crash: the code says so; everything goes */
	a = start("argsv", 0, "!", MV_PRI_NORMAL);
	check("crashing child: started", a > 0, 1);
	mv_proc_wait(a, &code, 2000000);
	check("  crashed, illegal instruction", code, (long)(MV_EXIT_CRASHED | 4 << 16));

	/* refusals: no child left behind, nothing loaded */
	check("no file: MV_ENOENT", exec_err("nothere", 0, 0), MV_ENOENT);
	check("not MVX2: MV_ENOEXEC", exec_err("junk", 0, 0), MV_ENOEXEC);
	check("a library: MV_ENOEXEC", exec_err("c.lib", 0, 0), MV_ENOEXEC);
	check("damaged (found by the child): MV_ENOEXEC", exec_err("trunc", 0, 0), MV_ENOEXEC);
	check("library missing: MV_ELIBBAD", exec_err("neednolib", 0, 0), MV_ELIBBAD);
	check("library init crashes the child: MV_ENOEXEC", exec_err("needbad", 0, 0), MV_ENOEXEC);
	check("libraries in a cycle: MV_ELIBBAD", exec_err("needcyc", 0, 0), MV_ELIBBAD);
	check("cwd without the fs task: MV_ENOSYS", exec_err("args", "/disk", 0), MV_ENOSYS);
	int32_t det = exec_err("args", 0, MV_EXEC_DETACH);
	check("MV_EXEC_DETACH: it runs (О3.5)", det > 0, 1);
	mv_sleep_us(50000);
	check("  ended, nobody to reap it: mv_proc_wait MV_ESRCH", mv_proc_wait(det, 0, 0), MV_ESRCH);
	check("  nothing loaded or loading", nlibs(), BUILTIN + 1);

	/* the libc state of a process (os/libc), sio of gcc and of vbcc; the console lines: run.sh */
	check("dos: read / write / close / seek of the console", dos[3] && dos[4] && dos[2] && dos[5], 1);
	const char *sio[2] = { "sio", "siov" };
	for (int i = 0; i < 2; i++) {
		char what[64];
		mv_tid_t x = run2(sio[i], "line", i ? "C" : "A"), y = run2(sio[i], "line", i ? "D" : "B");
		snprintf(what, sizeof what, "%s: two print half lines at once", sio[i]);
		check(what, code_of(x) == 0 && code_of(y) == 0, 1);
		x = run2(sio[i], "nonl", i ? "Q" : "P"), y = run2(sio[i], "nonl", i ? "S" : "R");
		check("  exit flushes, its own atexit: codes 7", code_of(x) == 7 && code_of(y) == 7, 1);
		check("  a thread's malloc outlives the thread", code_of(run2(sio[i], "thread", "T")), 0);
		check("  exit() in a thread ends the process", code_of(run2(sio[i], "texit", "X")), 57);
		check("  main returns -1: code 255 (POSIX)", code_of(run2(sio[i], "neg", "N")), 255);
		check("  the first touch of stderr keeps errno", code_of(run2(sio[i], "errno", "E")), 0);
		check("  heap: 200 random calls, bytes checked", code_of(run2(sio[i], "heap", "H")), 0);
		check("  memory back", sram_free(), m0);
		check("  tasks back", ntasks(), t0);
	}

	/* the full table of c (lt.c: the code is the number of failed checks) */
	static const char *const lt_env[] = { "TZ=MSK-3", "LT=hello", 0 };
	check("lt (gcc): the table of c, failed checks", code_of(run_env("lt", lt_env)), 0);
	check("ltv (vbcc): the table of c, failed checks", code_of(run_env("ltv", lt_env)), 0);
	check("  memory back", sram_free(), m0);

	/* the start of a program with c resident (137 ms in the emulator when it was loaded each time) */
	uint64_t us0 = mv_time_us();
	int32_t ca = code_of(run2("args", "x", "y"));
	us0 = mv_time_us() - us0;
	say("exec of args with c resident (%lu slots): %lu us\n", (unsigned long)C_NSLOTS, (unsigned long)us0);
	check("a program starts and ends in under 20 ms", ca >= 0 && us0 < 20000, 1);

	/* mv_lib_open by this (the first) process */
	mv_lib_t *l = mv_lib_open("c", 7);
	check("mv_lib_open(c, 7)", l != 0, 1);
	unsigned long (*len)(const char *) = l ? (unsigned long (*)(const char *))mv_lib_slot(l, C_SLOT_strlen) : 0;
	check("  slot C_SLOT_strlen = strlen", len ? (long)len("Malvina") : -1, 7);
	check("  a slot past the end: NULL", l && !mv_lib_slot(l, C_NSLOTS + 1), 1);
	check("  mv_lib_open(c, 1000): too old, NULL", mv_lib_open("c", 1000) == 0, 1);
	check("  mv_lib_open(nothere): NULL", mv_lib_open("nothere", 1) == 0, 1);
	mv_lib_t *l2 = mv_lib_open("c", 1);
	check("  opened twice: the same", l2 == l, 1);
	mv_lib_close(l2);
	mv_lib_close(l);
	check("  closed twice: c stays (resident)", nlibs(), BUILTIN + 1);

	check("tasks: none left", ntasks(), t0);
	check("memory: all back", sram_free(), m0);
	say("O2PROC END %d WRONG\n", bad);
	return bad;
}
