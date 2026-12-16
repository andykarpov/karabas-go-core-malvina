/* О11.3 o11lang: Lua's module mv on the PC (os/script lmv.c, lmvl.c, mvscript.c over tests/o10lang/msb_fake.c;
 * Lua 5.4.9 with 32-bit integers as on the machine): luahost file.lua [args] runs it with require "mv" as on
 * Malvina (the library's slot through package.preload here). An error: "lua: <text>" with Lua's traceback's
 * first line, exit 1. */
#include <stdio.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "lmv.h"

static int report(lua_State *L)
{
	const char *m = lua_tostring(L, 1);
	fprintf(stderr, "lua: %s\n", m ? m : "(an error object)");
	return 1;
}
int main(int argc, char **argv)
{
	if (argc < 2) { fprintf(stderr, "luahost file.lua\n"); return 2; }
	lua_State *L = luaL_newstate();
	luaL_openlibs(L);
	luaL_getsubtable(L, LUA_REGISTRYINDEX, LUA_PRELOAD_TABLE);
	lua_pushcfunction(L, luaopen_mv);
	lua_setfield(L, -2, "mv");
	lua_pop(L, 1);
	lua_createtable(L, argc, 0);
	for (int i = 1; i < argc; i++) { lua_pushstring(L, argv[i]); lua_rawseti(L, -2, i - 1); }
	lua_setglobal(L, "arg");
	lua_pushcfunction(L, report);
	int r = luaL_loadfile(L, argv[1]);
	if (r == LUA_OK) r = lua_pcall(L, 0, 0, 1);
	else report(L);
	fflush(stdout);
	lua_close(L);                           /* the module's context goes (its __gc): the windows closed */
	return r != LUA_OK;
}
