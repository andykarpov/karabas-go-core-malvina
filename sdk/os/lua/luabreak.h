/* Malvina OS: Ctrl+C for a program running Lua (os/lua/luabreak.c, linked into the program) */
#ifndef MV_LUABREAK_H
#define MV_LUABREAK_H
struct lua_State;
/* every 100 ms arm(L) from a task of this process, until stopped; arm sets a hook for one instruction (only when
 * no other hook is set: a debug.sethook of the program stays), the hook unsets itself and looks at MV_SIG_BREAK */
void __mv_lua_break_start(struct lua_State *L, void (*arm)(struct lua_State *L));
void __mv_lua_break_stop(void);
#endif
