/* О5.4 o5lua suite: files of the official tests (lua-5.4.9-tests, in /disk/t) with _soft, _port, _nomsg, one
 * process each, the names in /disk/suite.txt; a line "SUITE <file> <code> <ms>" each (run.sh checks the codes) */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "libs.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);

static void say(const char *f, ...)
{
	char b[300];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static uint32_t sram_free(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m.sram_free; }

int32_t k_init_task(void *arg)
{
	(void)arg;
	static char list[2048];
	int bad = 0;
	__mv_lib_preload("c");
	__mv_fs_start();
	mv_sleep_us(50000);
	uint32_t m0 = sram_free();
	int32_t f = mv_open("/disk/suite.txt", MV_O_RDONLY, 0);
	int32_t n = 0;
	for (int32_t r; f >= 0 && n < (int32_t)sizeof list - 1 && (r = mv_read(f, list + n, sizeof list - 1 - (uint32_t)n)) > 0; ) n += r;
	if (f >= 0) mv_close(f);
	list[n > 0 ? n : 0] = 0;
	for (char *p = list, *e; *p; p = e) {
		e = strchr(p, '\n');
		if (!e) e = p + strlen(p); else *e++ = 0;
		if (!*p || *p == '#') continue;
		const char *av[] = { "lua", "-e", "_soft = true _port = true _nomsg = true", p, 0 };
		static const char *const env[] = { "PATH=/disk", 0 };
		struct mv_exec x = { sizeof x, "/disk/lua.mvx", av, env, "/disk/t", { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
		uint64_t t0 = mv_time_us();
		mv_tid_t t = mv_exec(&x);
		int32_t code = -1000;
		uint32_t most = 0;
		for (int k = 0; t > 0; k++) {
			struct mv_task_info ti;
			memset(&ti, 0, sizeof ti);
			ti.size = sizeof ti;
			if (mv_task_info(t, &ti) >= 0 && ti.stack_used > most) most = ti.stack_used;
			if (mv_proc_wait(t, &code, 200000) == t) break;   /* stack_used: the deepest so far (guard words) */
			if (k > 1500) { mv_task_kill(t); mv_proc_wait(t, 0, 1000000); code = -1000; break; }
		}
		say("SUITE %s %ld %lu ms, stack %lu\n", p, (long)code, (unsigned long)((mv_time_us() - t0) / 1000), (unsigned long)most);
		bad += code != 0;
	}
	mv_sleep_us(50000);
	say("SUITE memory %ld\n", (long)m0 - (long)sram_free());
	say("O5LUA SUITE END %d WRONG\n", bad);
	__mv_fs_quit();
	return bad;
}
