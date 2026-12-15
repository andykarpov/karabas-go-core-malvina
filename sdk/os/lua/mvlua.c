/* Malvina OS, the library lua (spec correction 56): what Lua's files want of the OS beyond our libc
 * (os/lua/mvlua.h maps them here). No writable data: the library is shared, its state is the process's. */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "exec.h"
#include "dos.h"
#include "lua.h"

/* os.tmpname: /ram/lua_<process>_<time>, a name nobody has yet */
int __mv_lua_tmpnam(char *b)
{
	static const char hex[] = "0123456789abcdef";
	for (int k = 0; k < 16; k++) {
		uint32_t t = (uint32_t)mv_time_us() + (uint32_t)k * 7919u, p = (uint32_t)getpid();
		char *s = b;
		memcpy(s, "/ram/lua_", 9);
		s += 9;
		for (int i = 12; i >= 0; i -= 4) *s++ = hex[p >> i & 15];
		*s++ = '_';
		for (int i = 28; i >= 0; i -= 4) *s++ = hex[t >> i & 15];
		*s = 0;
		struct mv_stat st;
		memset(&st, 0, sizeof st);
		st.size = sizeof st;
		if (mv_stat(b, &st) < 0) return 0;
	}
	return 1;
}

char *__mv_lua_setlocale(int cat, const char *l)
{
	(void)cat;
	if (!l || !*l || !strcmp(l, "C") || !strcmp(l, "POSIX")) return (char *)"C";
	return NULL;
}

/* os.execute, io.popen: the shell runs the command. While Lua waits, Ctrl+C (MV_SIG_BREAK: mv_proc_wait takes it
 * and returns MV_EINTR) goes on to the shell,
 * which sends it to its command (a second one there: the terminal's shell kills this process; its children are
 * not killed with it - the OS has no process groups yet) */
#define SHELL "/disk/System/Bin/sh.mvx"
static mv_tid_t run_sh(const char *cmd, int32_t in, int32_t out)
{
	const char *av[] = { "sh", "-c", cmd, 0 };
	struct mv_exec x = { sizeof x, SHELL, av, 0, 0, { in, out, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&x);
}
static int wait_sh(mv_tid_t t)
{
	int32_t code = -1;
	for (;;) {
		mv_err_t r = mv_proc_wait(t, &code, 50000);
		if (r == t) return code;
		if (r == MV_EINTR || mv_signal_check(MV_SIG_BREAK)) mv_signal(t, MV_SIG_BREAK);
	}
}
int __mv_lua_system(const char *cmd)
{
	if (!cmd) {
		struct mv_stat st;
		memset(&st, 0, sizeof st);
		st.size = sizeof st;
		return mv_stat(SHELL, &st) >= 0;
	}
	fflush(NULL);
	mv_tid_t t = run_sh(cmd, -1, -1);
	if (t < 0) { errno = t == MV_ENOENT ? ENOENT : ENOEXEC; return -1; }
	return wait_sh(t);
}

/* the shell of each open popen: registry["mv.popen"][the FILE] = its process (the library has no data) */
static void popen_table(lua_State *L)
{
	if (lua_getfield(L, LUA_REGISTRYINDEX, "mv.popen") != LUA_TTABLE) {
		lua_pop(L, 1);
		lua_newtable(L);
		lua_pushvalue(L, -1);
		lua_setfield(L, LUA_REGISTRYINDEX, "mv.popen");
	}
}
void *__mv_lua_popen(lua_State *L, const char *cmd, const char *mode)
{
	popen_table(L);                         /* first: it may raise an error, nothing started yet */
	int32_t p[2];
	if (mv_pipe(p) < 0) { lua_pop(L, 1); errno = EMFILE; return 0; }
	int w = mode[0] == 'w';
	fflush(NULL);
	mv_tid_t t = run_sh(cmd, w ? p[0] : -1, w ? -1 : p[1]);
	mv_close(w ? p[0] : p[1]);
	FILE *f = t < 0 ? 0 : fdopen(w ? p[1] : p[0], w ? "w" : "r");
	if (!f) {
		mv_close(w ? p[1] : p[0]);
		if (t >= 0) wait_sh(t);
		lua_pop(L, 1);
		errno = t == MV_ENOENT ? ENOENT : t < 0 ? ENOEXEC : ENOMEM;
		return 0;
	}
	lua_pushinteger(L, t);
	lua_rawsetp(L, -2, f);
	lua_pop(L, 1);
	return f;
}
int __mv_lua_pclose(lua_State *L, void *f)
{
	mv_tid_t t = -1;
	popen_table(L);
	lua_rawgetp(L, -1, f);
	if (lua_isinteger(L, -1)) t = (mv_tid_t)lua_tointeger(L, -1);
	lua_pop(L, 1);
	lua_pushnil(L);
	lua_rawsetp(L, -2, f);
	lua_pop(L, 1);
	fclose(f);                              /* the shell sees the end of its input / of its readers */
	return t > 0 ? wait_sh(t) : -1;
}
