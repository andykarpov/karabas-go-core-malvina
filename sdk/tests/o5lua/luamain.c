/* О5.4 o5lua, the first task of the OS image (correction 56): the library lua (lua.lib in the pack, id 9) and
 * /disk/lua.mvx running scripts of the disk; their lines go to the debug console (run.sh reads them). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "libs.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);

static int bad;
static void say(const char *f, ...)
{
	char b[300];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-52s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
/* the free SRAM once the ends of dead processes are let go (os/exec/stream.c does it at the next call: the shell of
 * an io.popen of smoke.lua may die after lua's last call), as tests/o5sh */
static uint32_t sram_free(void)
{
	int32_t p[2];
	if (mv_pipe(p) == 0) { mv_close(p[0]); mv_close(p[1]); }
	struct mv_mem_info m = { sizeof m };
	mv_mem_info(&m);
	return m.sram_free;
}

static mv_tid_t lua(const char *a1, const char *a2, const char *a3)
{
	const char *av[] = { "lua", a1, a2, a3, 0 };
	struct mv_exec x = { sizeof x, "/disk/lua.mvx", av, 0, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&x);
}
static int32_t ends(mv_tid_t t, uint32_t us)
{
	int32_t code = -1000;
	return mv_proc_wait(t, &code, us) == t ? code : -1000;
}
static uint32_t stack_of(mv_tid_t t, uint32_t *size)
{
	struct mv_task_info i;
	memset(&i, 0, sizeof i);
	i.size = sizeof i;
	if (mv_task_info(t, &i) < 0) return 0;
	*size = i.stack_size;
	return i.stack_used;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	check("the fs task", __mv_fs_start(), 0);
	mv_sleep_us(50000);
	uint32_t m0 = sram_free();

	uint64_t t0 = mv_time_us();
	check("lua -e '' (the library loaded)", ends(lua("-e", "", 0), 5000000), 0);
	uint64_t t1 = mv_time_us();
	check("  again (loaded again: nobody held it)", ends(lua("-e", "", 0), 5000000), 0);
	say("cost: lua -e '' %lu us, again %lu us\n", (unsigned long)(t1 - t0), (unsigned long)(mv_time_us() - t1));
	check("  memory back, the library gone", (long)m0 - (long)sram_free(), 0);

	check("print", ends(lua("-e", "print('hi from lua')", 0), 5000000), 0);
	/* О11.2 (OS-API 86): the searcher of the OS's modules second; require "mv" without the library script in the
	 * pack: an error of require, not a fall */
	check("require 'mv', no script in the pack: an error", ends(lua("-e", "assert(#package.searchers == 5)"
	      " local ok, e = pcall(require, 'mv') assert(not ok and e:find(\"no library 'script' in the system\", 1, true))", 0),
	      5000000), 0);
	check("a file", ends(lua("/disk/mini.lua", 0, 0), 5000000), 0);
	check("smoke.lua", ends(lua("/disk/smoke.lua", 0, 0), 30000000), 0);

	/* Ctrl+C (MV_SIG_BREAK as the terminal sends it): a running chunk stops ("interrupted!", code 1); during
	 * os.execute it goes on to the command, lua goes on; a hook of the program stays its own */
	{
		mv_tid_t c = lua("-e", "while true do end", 0);
		mv_sleep_us(800000);
		uint64_t tb = mv_time_us();
		mv_signal(c, MV_SIG_BREAK);
		check("Ctrl+C stops a loop (code 1)", ends(c, 3000000), 1);
		say("cost: Ctrl+C stopped a loop in %lu ms\n", (unsigned long)((mv_time_us() - tb) / 1000));
		c = lua("-e", "local ok, how, code = os.execute([[/disk/lua.mvx -e 'while true do end']]) "
		              "os.exit(how == 'exit' and code == 1 and 7 or 3)", 0);
		mv_sleep_us(1500000);
		mv_signal(c, MV_SIG_BREAK);
		check("Ctrl+C in os.execute: to the command, lua goes on", ends(c, 5000000), 7);
		c = lua("-e", "local n = 0 debug.sethook(function() n = n + 1 end, '', 100) "
		              "for i = 1, 60000 do end debug.sethook() "           /* ~0.6 s: the watch looks 6 times */
		              "os.exit(n >= 600 and 0 or 3)", 0);
		check("debug.sethook of a program: still called", ends(c, 5000000), 0);
		/* os.clock: one mv_proc_cpu (correction 83; before ~100 ms a call: 6 in 0.6 s) */
		c = lua("-e", "local t, k = os.clock(), 0 while os.clock() - t < 0.3 do k = k + 1 end os.exit(math.min(k // 10, 250))", 0);
		int32_t k10 = ends(c, 5000000);
		say("cost: os.clock: %ld calls in 0.3 s\n", (long)k10 * 10);
		check("os.clock is cheap (100 calls in 0.3 s at least)", k10 >= 10, 1);
	}

	/* the C stack: the deepest of deep.lua (each limit an error, no crash) */
	mv_tid_t t = lua("/disk/deep.lua", 0, 0);
	uint32_t most = 0, size = 0;
	int32_t code = -1000;
	for (int k = 0; k < 3000; k++) {
		uint32_t u = stack_of(t, &size);
		if (u > most) most = u;
		if (mv_proc_wait(t, &code, 10000) == t) break;
	}
	check("deep.lua ends well", code, 0);
	say("stack: deep.lua used %lu bytes of %lu\n", (unsigned long)most, (unsigned long)size);
	check("  the stack: 144 KB", (long)size, 147456);
	check("  at least 4 KB left", most + 4096 <= size, 1);

	check("cost.lua", ends(lua("/disk/cost.lua", 0, 0), 60000000), 0);

	/* two processes, one library: the second costs its state only; one killed without lua_close */
	const char *busy = "local t = os.clock() while os.clock() - t < 1.5 do end";
	uint32_t f0 = sram_free();
	mv_tid_t a = lua("-e", busy, 0);
	mv_sleep_us(400000);
	uint32_t f1 = sram_free();
	mv_tid_t b = lua("-e", busy, 0);
	mv_sleep_us(400000);
	uint32_t f2 = sram_free();
	say("memory: the first lua %lu bytes, the second %lu\n", (unsigned long)(f0 - f1), (unsigned long)(f1 - f2));
	check("  the library once: the first costs 140 KB more", (long)(f0 - f1) - (long)(f1 - f2) > 140000, 1);
	check("kill the first", mv_task_kill(a), 0);
	check("  reaped", ends(a, 1000000) != -1000, 1);
	check("the second ends well", ends(b, 5000000), 0);
	mv_sleep_us(50000);
	check("memory back, the library gone", (long)m0 - (long)sram_free(), 0);

	say("O5LUA END %d WRONG\n", bad);
	__mv_fs_quit();
	return bad;
}
