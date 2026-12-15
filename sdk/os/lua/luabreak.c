/* Malvina OS: Ctrl+C for a program running Lua (lua.mvx, basic.mvx; linked into the program: it keeps data).
 * The terminal sends MV_SIG_BREAK to the program's task; Lua must look at it between its instructions. A count
 * hook does that but makes Lua 5.4 trap every instruction (a loop 2-4x slower, measured О10.2), so a task of the
 * process (the watch) arms a hook for one instruction every 100 ms; the hook, in the task running Lua, unsets itself
 * and looks at the signal (only that task can: signals are per task). lua_sethook may be called from elsewhere
 * (Lua's own lua.c calls it from a signal handler). */
#include "lua.h"
#include "exec.h"
#include "luabreak.h"

static struct watch {
	volatile int stop;
	lua_State *L;
	void (*arm)(lua_State *L);
	mv_tid_t task;
} w = { 0, 0, 0, -1 };

static int32_t watch_task(void *arg)
{
	(void)arg;
	while (!w.stop) {
		mv_wait(1u << 15, 100000);              /* bit 15: never the OS's; __mv_lua_break_stop sends it */
		if (!w.stop && !lua_gethook(w.L)) w.arm(w.L);
	}
	return 0;
}
void __mv_lua_break_start(lua_State *L, void (*arm)(lua_State *L))
{
	if (w.task >= 0) return;
	w.stop = 0;
	w.L = L;
	w.arm = arm;
	struct mv_spawn sp = { sizeof sp, watch_task, 0, 2048, MV_PRI_NORMAL, { 0 }, "lua-break" };
	w.task = mv_task_spawn(&sp);
	if (w.task < 0) arm(L);                 /* no task: the hook once at least */
}
void __mv_lua_break_stop(void)
{
	if (w.task < 0) return;
	w.stop = 1;
	mv_signal(w.task, 1u << 15);
	int32_t code;
	mv_task_wait(w.task, &code, MV_FOREVER);
	w.task = -1;
}
