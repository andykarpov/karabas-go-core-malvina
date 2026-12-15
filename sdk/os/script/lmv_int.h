/* Malvina OS: the Lua module mv, inside (О11.3): lmv.c (the handles, the properties, BASIC's calls by position) and
 * lmvl.c (Lua's own: descriptors, methods, handlers, mv.run, timers, the system's calls of docs/LUA.md) */
#ifndef OS_SCRIPT_LMV_INT_H
#define OS_SCRIPT_LMV_INT_H
#include "lua.h"
#include "lauxlib.h"
#include "mvscript.h"

struct lctx {                           /* the state's context: a full userdata in the registry, every function's
                                         * upvalue 1 */
	ms_t *S;
	uint8_t basic;                  /* BASIC's runtime took the module (lmv.h lmv_basic): its values (lists from 0,
	                                 * check boxes 0 / 1), no methods */
	uint8_t quit;                   /* mv.quit() inside mv.run */
};
extern const char K_META, K_CACHE, K_CTX;
struct lctx *lmv_x(lua_State *L);       /* the running function's context */
ms_t *lmv_S(lua_State *L);              /* its mvscript (an error once freed) */
void lmv_push_obj(lua_State *L, ms_h h);
ms_h lmv_obj(lua_State *L, int i);
int32_t lmv_num(lua_State *L, int i);
const char *lmv_str(lua_State *L, int i);
int lmv_check(lua_State *L, int r);     /* r, or raises mv's error */
int lmv_fail(lua_State *L, int e);

/* lmv.c's calls that are methods too (c:cls ...) */
int l_cls(lua_State *L);
int l_pset(lua_State *L);
int l_line(lua_State *L);
int l_box(lua_State *L);
int l_circle(lua_State *L);
int l_text(lua_State *L);
int l_image(lua_State *L);
int l_saveimage(lua_State *L);
int l_clear(lua_State *L);
int l_focus(lua_State *L);
int l_rgb(lua_State *L);
int l_hsv(lua_State *L);
int l_beep(lua_State *L);
int l_play(lua_State *L);
int l_playstop(lua_State *L);
int l_file(lua_State *L, int save, int lua);

/* lmvl.c */
void lmvl_module(lua_State *L);         /* Lua's functions into the table on the top (the context below it) */
int lmvl_index(lua_State *L, ms_h h, int kind, const char *k);     /* a method, a handler, w / h: 1 pushed; 0 none */
int lmvl_newindex(lua_State *L, ms_h h, const char *k);            /* a handler set (the value at 3): 1; 0 none */
#endif
