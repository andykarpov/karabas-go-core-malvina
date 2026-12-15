/* Malvina OS BASIC: windows (О10.3, docs/BASIC.md 8) - the Lua module mv (os/script/lmv.c) in the runtime's table
 * under BASIC's names; the error box; the end of a run. No OS call: under mvscript is the machine (msb_mv.c) or the
 * PC's fake (tests/o10lang/msb_fake.c). */
#include <stdio.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"
#include "mvscript.h"
#include "lmv.h"
#include "basic.h"

#define T(id, en) basic_text(id, en)

/* the module's name -> BASIC's key in R */
static const char *const NAMES[][2] = {
	{ "window", "window" }, { "label", "label" }, { "button", "button" }, { "field", "field" }, { "check", "check" },
	{ "radio", "radio" }, { "list", "list" }, { "tabs", "tabs" }, { "drop", "drop" }, { "table", "table" },
	{ "number", "number" }, { "progress", "progress" }, { "slider", "slider" }, { "canvas", "canvas" },
	{ "close", "close_window" }, { "page", "page" }, { "column", "column" }, { "addrow", "addrow" },
	{ "clear", "clear" }, { "focus", "focus" }, { "menu", "menu" }, { "msgbox", "msgbox" }, { "ask", "ask" },
	{ "openfile", "openfile$" }, { "savefile", "savefile$" },
	{ "pset", "pset" }, { "line", "line" }, { "box", "box" }, { "circle", "circle" }, { "text", "text" },   /* О10.4 */
	{ "image", "image" }, { "saveimage", "saveimage" }, { "rgb", "rgb" }, { "hsv", "hsv" }, { "beep", "beep" },
	{ "play", "play" }, { "playstop", "play_stop" },
};

static int b_cls(lua_State *L)          /* CLS: the terminal's; CLS c [, colour]: the canvas's (О10.4) */
{
	lua_pushvalue(L, lua_upvalueindex(lua_gettop(L) ? 2 : 1));
	lua_insert(L, 1);
	lua_call(L, lua_gettop(L) - 1, 0);
	return 0;
}
static int b_wait(lua_State *L)         /* WAIT EVENT e: mv's event, its key also as e.key$ */
{
	lua_pushvalue(L, lua_upvalueindex(1));
	lua_insert(L, 1);
	lua_call(L, lua_gettop(L) - 1, 1);
	lua_getfield(L, -1, "key");
	lua_setfield(L, -2, "key_S");
	return 1;
}

void bas_ui_open(lua_State *L)          /* R on the top */
{
	luaL_requiref(L, "mv", luaopen_mv, 0);
	for (unsigned i = 0; i < sizeof NAMES / sizeof NAMES[0]; i++) {
		lua_getfield(L, -1, NAMES[i][0]);
		lua_setfield(L, -3, NAMES[i][1]);
	}
	lua_getfield(L, -2, "cls");
	lua_getfield(L, -2, "cls");
	lua_pushcclosure(L, b_cls, 2);
	lua_setfield(L, -3, "cls");
	lua_getfield(L, -1, "wait");
	lua_pushcclosure(L, b_wait, 1);
	lua_setfield(L, -3, "wait_event");
	lua_pop(L, 1);
	lmv_hooks(L, bas_break, bas_array);
}
/* О11.2: through the module's calls in the registry (lmv.h): the library script has no other slot */
void bas_ui_sync(lua_State *L) { if (lmv_call(L, "windows", 0)) lmv_call(L, "sync", 0); }
void bas_ui_end(lua_State *L) { lmv_call(L, "freeall", 0); }

/* a runtime error of a program with windows: in a box over them too (the user may have no terminal) */
void bas_ui_error(lua_State *L, const char *name, int line, const char *text)
{
	if (!lmv_call(L, "windows", 0)) return;
	char m[400];
	if (name && line > 0) snprintf(m, sizeof m, T(51, "%s, line %d:\n%s\nThe program is stopped."), name, line, text);
	else snprintf(m, sizeof m, T(52, "%s\nThe program is stopped."), text);
	lua_pushstring(L, T(50, "An error in the program"));
	lua_pushstring(L, m);
	lua_pushstring(L, T(53, "Close"));
	lmv_call(L, "errorbox", 3);
}

/* the module's English errors ("mv: ...", lmv.c, mvscript.c ms_error) in the language: its BASIC code, 0 not one */
int bas_ui_message(const char *m, char *out, size_t size)
{
	if (strncmp(m, "mv: ", 4)) return 0;
	m += 4;
	const char *t = m;
	int code = 5;
	if (!strncmp(m, "no property ", 12)) { snprintf(out, size, T(60, "an element has no property %s"), m + 12); return 13; }
	if (!strcmp(m, "no such window or element")) t = T(54, "no such window or element");
	else if (!strcmp(m, "not for this kind of element")) { t = T(55, "not for this kind of element"); code = 13; }
	else if (!strcmp(m, "too many windows or elements")) t = T(56, "too many windows or elements");
	else if (!strcmp(m, "out of memory")) { t = T(6, "out of memory"); code = 7; }
	else if (!strcmp(m, "this program has no windows")) t = T(32, "this program has no windows");
	else if (!strcmp(m, "a bad argument")) t = T(1, "a bad argument");
	else if (!strcmp(m, "the window cannot be opened")) t = T(57, "the window cannot be opened");
	else if (!strcmp(m, "a window or an element expected")) { t = T(58, "a window or an element expected"); code = 13; }
	else if (!strcmp(m, "a number expected") || !strcmp(m, "a text expected")) { t = T(2, "the types do not match"); code = 13; }
	else if (!strcmp(m, "too many arguments")) t = T(59, "too many arguments");
	else if (!strcmp(m, "the file cannot be read or written")) { t = T(61, "the file cannot be read or written"); code = 53; }
	else if (!strcmp(m, "a colour is 0..&HFFFFFF")) t = T(62, "a colour is 0..&HFFFFFF");
	snprintf(out, size, "%s", t);
	return code;
}
