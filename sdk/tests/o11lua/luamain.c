/* О11.2 o11lua, the first task of the OS image (OS-API 86): the library script (script.lib in the pack, id 16)
 * loaded by require "mv" of /disk/lua.mvx through the searcher of lib lua, and not before; its lines go to the debug
 * console (run.sh reads them). No window task here: the module's calls that need no window. */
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
	say("%-60s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static uint32_t sram_free(void)                 /* as tests/o5lua */
{
	int32_t p[2];
	if (mv_pipe(p) == 0) { mv_close(p[0]); mv_close(p[1]); }
	struct mv_mem_info m = { sizeof m };
	mv_mem_info(&m);
	return m.sram_free;
}
static int32_t lua(const char *chunk)           /* lua -e chunk: its exit code (-1000: did not end) */
{
	const char *av[] = { "lua", "-e", chunk, 0 };
	struct mv_exec x = { sizeof x, "/disk/lua.mvx", av, 0, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t t = mv_exec(&x);
	int32_t code = -1000;
	return t > 0 && mv_proc_wait(t, &code, 10000000) == t ? code : -1000;
}
static uint32_t loads(void)                     /* the libraries loaded so far */
{
	uint32_t n = 0;
	__mv_lib_loaded(&n);
	return n;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	check("the fs task", __mv_fs_start(), 0);
	mv_sleep_us(50000);
	uint32_t m0 = sram_free(), n0 = loads();

	check("lua -e '' ends well", lua(""), 0);
	check("  loaded: lua alone (script not before require)", (long)(loads() - n0), 1);

	n0 = loads();
	check("require 'mv': the module of the library script", lua("local mv = require 'mv'"
	      " assert(type(mv) == 'table' and package.loaded.mv == mv and require 'mv' == mv)"
	      " assert(mv.rgb(1, 2, 3) == 66051 and type(mv.window) == 'function' and type(mv.run) == 'function')"), 0);
	check("  loaded: lua and script", (long)(loads() - n0), 2);
	check("  memory back, the libraries gone", (long)m0 - (long)sram_free(), 0);

	check("the searchers: preload, the OS's, then Lua's", lua("assert(#package.searchers == 5)"
	      " assert(require 'hello' == 42)"), 0);
	check("require 'nosuch': an error naming the searchers", lua("local ok, e = pcall(require, 'nosuch')"
	      " assert(not ok and e:find(\"module 'nosuch' not found\", 1, true))"), 0);
	check("mv.wait without windows: an mv error, no fall", lua("local mv = require 'mv'"
	      " local ok, e = pcall(mv.wait, 10) assert(not ok and e:find('mv: this program has no windows', 1, true))"), 0);
	check("mv.window without the window server: an mv error", lua("local mv = require 'mv'"
	      " local ok, e = pcall(mv.window, { title = 'x', w = 100, h = 100 }) assert(not ok and e:find('mv: ', 1, true) == 1)"), 0);
	check("required again (loaded forgotten): a new table, the state's context", lua("local mv = require 'mv'"
	      " package.loaded.mv = nil local mv2 = require 'mv' assert(mv2 ~= mv and mv2.rgb(0, 0, 1) == 1)"), 0);
	check("memory back, the libraries gone", (long)m0 - (long)sram_free(), 0);

	/* О11.3: Lua's system calls on the machine (os/script/msb_sys.c, lmvl.c's libc), no window task */
	check("mv.ticks, mv.sleep", lua("local mv = require 'mv' local t = mv.ticks() mv.sleep(30)"
	      " local d = mv.ticks() - t assert(d >= 30 and d < 200, d)"), 0);
	check("mv.dir, mv.stat: hit and miss", lua("local mv = require 'mv' local d = mv.dir('/disk/System/Lua')"
	      " assert(#d == 1 and d[1] == 'hello.lua') local s = mv.stat('/disk/System/Lua/hello.lua')"
	      " assert(s.size > 0 and s.dir == false and type(s.time) == 'number') assert(mv.stat('/disk/System').dir)"
	      " local n, e = mv.stat('/disk/nosuch') assert(n == nil and e:find('/disk/nosuch: ', 1, true) == 1)"
	      " local n2, e2 = mv.dir('/disk/nosuch') assert(n2 == nil and #e2 > 14)"), 0);
	check("mv.mkdir, chdir, cwd, rmdir", lua("local mv = require 'mv' assert(mv.mkdir('/disk/o11'))"
	      " assert(mv.mkdir('/disk/o11') == nil) assert(mv.chdir('/disk/o11')) assert(mv.cwd() == '/disk/o11', mv.cwd())"
	      " assert(mv.chdir('/disk')) assert(mv.rmdir('/disk/o11')) assert(mv.stat('/disk/o11') == nil)"), 0);
	check("mv.termsize (no terminal), mv.sound", lua("local mv = require 'mv' local c, r = mv.termsize()"
	      " assert(c > 0 and r > 0) mv.sound('info') mv.sound('error')"), 0);
	check("mv.inkey without a terminal: \"\"", lua("local mv = require 'mv' assert(mv.inkey() == '')"), 0);
	check("mv.clipboard without the window server: no fall", lua("local mv = require 'mv'"
	      " local ok = pcall(mv.clipboard, 'x') local v = mv.clipboard() assert(v == nil or v == 'x')"), 0);
	check("mv.fetch without the net task: nil, a text", lua("local mv = require 'mv'"
	      " local b, e = mv.fetch('http://example.com/') assert(b == nil and type(e) == 'string' and #e > 0)"), 0);
	check("memory back after the system calls", (long)m0 - (long)sram_free(), 0);

	say("O11LUA END %d WRONG\n", bad);
	__mv_fs_quit();
	return bad;
}
