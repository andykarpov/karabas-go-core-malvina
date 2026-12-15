/* Malvina OS: the part of lua.mvx beside Lua's lua.c (unchanged). lua.c sets a handler of SIGINT around a chunk;
 * libc has no signals (correction 29): the handler is kept here and called by the hook of the watch
 * (os/lua/luabreak.c) when Ctrl+C came while the chunk runs - lua.c stops it ("interrupted!"), as on a POSIX system.
 * Ctrl+C at the prompt gives a new line (__mv_lua_readline). */
#include <signal.h>
#include <stdio.h>
#include "lua.h"
#include "lauxlib.h"
#include "exec.h"
#include "luabreak.h"

static lua_State *the_L;                /* lua.c's state (its luaL_newstate is this one: mvlua.h, MVLUA_PROG) */
static _sig_func_ptr on_int;
lua_State *__mv_lua_prog_newstate(void) { return the_L = luaL_newstate(); }

static void hook(lua_State *L, lua_Debug *ar)
{
	(void)ar;
	lua_sethook(L, NULL, 0, 0);
	if (mv_signal_check(MV_SIG_BREAK) && on_int) on_int(SIGINT);   /* lua.c's laction: its own hook stops */
}
static void arm(lua_State *L) { lua_sethook(L, hook, LUA_MASKCOUNT, 1); }

_sig_func_ptr signal(int sig, _sig_func_ptr h)
{
	if (sig != SIGINT) return SIG_DFL;
	_sig_func_ptr old = on_int ? on_int : SIG_DFL;
	if (h == SIG_DFL || h == SIG_IGN) {
		on_int = 0;
		__mv_lua_break_stop();
	} else {
		on_int = h;
		if (the_L) __mv_lua_break_start(the_L, arm);
	}
	return old;
}

int __mv_lua_readline(char *b, int n, const char *prompt)
{
	for (;;) {
		fputs(prompt, stdout);
		fflush(stdout);
		if (fgets(b, n, stdin)) return 1;
		if (feof(stdin)) return 0;
		clearerr(stdin);                /* Ctrl+C: the read ended with EINTR */
		mv_wait(MV_SIG_BREAK, 0);       /* the terminal has echoed ^C and a new line */
	}
}
