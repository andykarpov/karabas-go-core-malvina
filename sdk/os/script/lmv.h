/* Malvina OS: the Lua module mv (О10.3) over mvscript: windows, elements, events. Lua programs: require "mv"
 * (О11); BASIC's runtime takes its functions under its names (apps/basic/basui.c).
 * О11.2: luaopen_mv is the one slot of the library script (OS-API 86); what a language's runtime needs besides the
 * module is in the registry's table LMV_SYS (string keys), reached by the inline calls below - no other slot:
 *   onbreak, toarray   the language's own (set by lmv_hooks): onbreak raises its Ctrl+C (none: the error
 *                      "interrupted!"); toarray turns the sequence on the stack's top (1..n) into its array, in place
 *   windows()          the windows open; sync() what changed shown; freeall() every window closed, PLAY stopped;
 *   errorbox(title, text, button)   a box over the current window: 0 answered, < 0 none shown
 * О11.3: require "mv" gives Lua's module (docs/LUA.md); BASIC's calls by position (docs/BASIC.md 8: window(title,
 * w, h [, flags]), button(win, x, y, w, h [, text] [, flags]) ...) are the table of lmv_basic, which also switches
 * the state's values to BASIC's (lists from 0, check boxes 0 / 1, rows as its arrays) */
#ifndef OS_SCRIPT_LMV_H
#define OS_SCRIPT_LMV_H
#include "lua.h"
#include "lauxlib.h"

#define LMV_SYS "mvscript"

int luaopen_mv(lua_State *L);           /* the module's table */

static inline void lmv_hooks(lua_State *L, lua_CFunction on_break, lua_CFunction to_array)
{
	luaL_getsubtable(L, LUA_REGISTRYINDEX, LMV_SYS);
	if (on_break) lua_pushcfunction(L, on_break); else lua_pushnil(L);
	lua_setfield(L, -2, "onbreak");
	if (to_array) lua_pushcfunction(L, to_array); else lua_pushnil(L);
	lua_setfield(L, -2, "toarray");
	lua_pop(L, 1);
}
static inline void lmv_basic(lua_State *L)     /* pushes BASIC's table */
{
	luaL_requiref(L, "mv", luaopen_mv, 0);
	lua_pop(L, 1);
	lua_getfield(L, LUA_REGISTRYINDEX, LMV_SYS);
	lua_getfield(L, -1, "basic");
	lua_remove(L, -2);
	lua_call(L, 0, 1);
}
/* LMV_SYS's fn with the nargs values on the top (taken): its integer result; 0 when the module is not open */
static inline lua_Integer lmv_call(lua_State *L, const char *fn, int nargs)
{
	if (lua_getfield(L, LUA_REGISTRYINDEX, LMV_SYS) == LUA_TTABLE) lua_getfield(L, -1, fn); else lua_pushnil(L);
	lua_remove(L, -2);
	if (!lua_isfunction(L, -1)) { lua_pop(L, nargs + 1); return 0; }
	lua_insert(L, -nargs - 1);
	lua_call(L, nargs, 1);
	lua_Integer r = lua_tointeger(L, -1);
	lua_pop(L, 1);
	return r;
}
#endif
