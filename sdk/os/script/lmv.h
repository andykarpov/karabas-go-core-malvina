/* Malvina OS: the Lua module mv (О10.3) over mvscript: windows, elements, events. BASIC's runtime takes its
 * functions (apps/basic/basui.c); Lua programs in О11 as require "mv". */
#ifndef OS_SCRIPT_LMV_H
#define OS_SCRIPT_LMV_H
#include "lua.h"

#include "mvscript.h"

int luaopen_mv(lua_State *L);           /* the module's table */
ms_t *lmv_ctx(lua_State *L);            /* О11.2: the state's mvscript context (luaopen_mv made it), NULL: none */
/* a language's own: on_break raises its Ctrl+C (NULL: the error "interrupted!"); to_array turns the sequence on the
 * stack's top (1..n) into its array, in place (NULL: left as it is) */
void lmv_hooks(lua_State *L, lua_CFunction on_break, lua_CFunction to_array);
#endif
