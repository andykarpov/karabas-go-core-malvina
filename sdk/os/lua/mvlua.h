/* Malvina OS, the library lua (spec correction 56): included before every file of Lua (sdk/lua/src, unchanged)
 * by -include. The first block is the ABI and goes into the SDK's luaconf.h too; the rest is the library's own. */
#ifndef MVLUA_H
#define MVLUA_H

/* ABI: lua_Integer is long (32 bits), lua_Number double: for good (2 GB, os.time to 2038) */
#ifndef LUA_USE_C89
#define LUA_USE_C89 1
#endif

#ifndef MVLUA_SDK
/* the C stack of a task: up to 1300 bytes a level (a recursive string.gsub, measured), so 100 levels in a
 * stack of 144 KB (lua.mvx; any program running Lua needs that much) */
#define LUAI_MAXCCALLS 100
#define LUA_PATH_DEFAULT "/disk/System/Lua/?.lua;/disk/System/Lua/?/init.lua;./?.lua;./?/init.lua"
#define LUA_CPATH_DEFAULT ""

/* os: tmpname in /ram; setlocale knows "C" only (the system's locale is C, correction 31); os.execute and
 * io.popen run /disk/System/Bin/sh -c (О5.5) */
#define LUA_TMPNAMBUFSIZE 32
int __mv_lua_tmpnam(char *b);
#define lua_tmpnam(b, e) { e = __mv_lua_tmpnam(b); }
#define setlocale __mv_lua_setlocale
int __mv_lua_system(const char *cmd);
#define l_system(cmd) __mv_lua_system(cmd)
struct lua_State;
void *__mv_lua_popen(struct lua_State *L, const char *cmd, const char *mode);
int __mv_lua_pclose(struct lua_State *L, void *f);
#define l_popen(L, c, m) ((FILE *)__mv_lua_popen(L, c, m))
#define l_pclose(L, f) __mv_lua_pclose(L, (void *)(f))

/* lua.c: a line of the terminal; Ctrl+C at the prompt gives a new one (the read ends with EINTR) */
int __mv_lua_readline(char *b, int n, const char *prompt);
#define lua_readline(L, b, p) ((void)L, __mv_lua_readline(b, LUA_MAXINPUT, p))
#define lua_initreadline(L) ((void)L)
#define lua_saveline(L, line) { (void)L; (void)line; }
#define lua_freeline(L, b) { (void)L; (void)b; }
/* lua.c (lua.mvx, built with MVLUA_PROG): its state is known to the Ctrl+C watch (os/lua/luaprog.c) */
#ifdef MVLUA_PROG
#define luaL_newstate __mv_lua_prog_newstate
#endif
/* О11.2 (OS-API 86): linit.c's luaL_openlibs is __mv_lua_openlibs; the library's slot luaL_openlibs (mvlua.c) calls
 * it, then puts the searcher of the OS's modules (require "mv": the library script) into package.searchers */
#ifndef MVLUA_PROG
#define luaL_openlibs __mv_lua_openlibs
#endif
#endif
#endif
