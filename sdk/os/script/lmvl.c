/* Malvina OS: the Lua module mv, Lua's own (О11.3, docs/LUA.md): windows and elements from descriptors
 * (mv.window{...}, win:button{...}), methods through ':', handlers (ok.on_press = f) called by mv.run, timers
 * (mv.every, mv.after), mv.wait with the events' names, and the system's calls (files, time, the terminal's keys,
 * the clipboard, a fetch). The handles, the properties and the drawing are lmv.c's. No static state: the handlers
 * and the timers are tables in the registry. */
#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "lua.h"
#include "lauxlib.h"
#include "mvscript.h"
#include "msb.h"
#include "lmv_int.h"

static const char K_HAND = 'h', K_TIMERS = 't', K_TMETA = 'T', K_TABS = 'p', K_T0 = '0';   /* the registry's keys */
#define S_ (lmv_S(L))

static int tab_kind(int k) { return k == MS_LIST || k == MS_TABLE || k == MS_DROP || k == MS_TABS; }

/* ---------------------------------------------------------------------------------------------- descriptors */
static const struct { const char *name; int kind; } KINDS[] = {
	{ "label", MS_LABEL }, { "button", MS_BUTTON }, { "field", MS_FIELD }, { "check", MS_CHECK }, { "radio", MS_RADIO },
	{ "list", MS_LIST }, { "tabs", MS_TABS }, { "drop", MS_DROP }, { "table", MS_TABLE }, { "number", MS_NUMBER },
	{ "progress", MS_PROGRESS }, { "slider", MS_SLIDER }, { "canvas", MS_CANVAS },
};
static const struct { const char *name; uint32_t flag; } FLAGS[] = {
	{ "right", MS_RIGHT }, { "bottom", MS_BOTTOM }, { "wide", MS_WIDE }, { "tall", MS_TALL }, { "off", MS_OFF },
	{ "default", MS_DEFAULT }, { "cancel", MS_CANCEL }, { "hidden", MS_HIDDEN }, { "multi", MS_MULTI },
};
static int32_t field_num(lua_State *L, int t, const char *k, int32_t def)
{
	int32_t v = def;
	if (lua_getfield(L, t, k) != LUA_TNIL) {
		if (lua_type(L, -1) == LUA_TBOOLEAN) v = lua_toboolean(L, -1);
		else if (lua_type(L, -1) == LUA_TNUMBER) v = lmv_num(L, -1);
		else luaL_error(L, "mv: %s is a number", k);
	}
	lua_pop(L, 1);
	return v;
}
static const char *field_str(lua_State *L, int t, const char *k)   /* stays on the stack (the caller's top grows) */
{
	if (lua_getfield(L, t, k) == LUA_TNIL) return NULL;
	return lmv_str(L, -1);
}
static void only(lua_State *L, int t, const char *const *known)    /* a misspelt field: an error, not ignored */
{
	lua_pushnil(L);
	while (lua_next(L, t)) {
		lua_pop(L, 1);
		const char *k = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : NULL;
		int ok = 0;
		for (int i = 0; k && known[i] && !ok; i++) ok = !strcmp(k, known[i]);
		for (unsigned i = 0; k && !ok && i < sizeof FLAGS / sizeof FLAGS[0]; i++) ok = known == NULL || !strcmp(k, FLAGS[i].name);
		if (!ok) luaL_error(L, "mv: no field %s", k ? k : "(not a name)");
	}
}
static int l_window(lua_State *L)       /* mv.window{ title, w, h [, resize] } */
{
	static const char *const known[] = { "title", "w", "h", "resize", NULL };
	luaL_checktype(L, 1, LUA_TTABLE);
	only(L, 1, known);
	const char *t = field_str(L, 1, "title");
	int32_t w = field_num(L, 1, "w", -1), h = field_num(L, 1, "h", -1);
	if (!t || w < 0 || h < 0) return luaL_error(L, "mv: a window needs title, w, h");
	lmv_push_obj(L, lmv_check(L, ms_window(S_, t, w, h, field_num(L, 1, "resize", 0) ? MS_RESIZE : 0)));
	return 1;
}
static int l_add(lua_State *L)          /* win:button{ ... }: the kind is upvalue 2 */
{
	static const char *const known[] = { "x", "y", "w", "h", "text", "hint", "value", "min", "max", "page", NULL };
	int kind = (int)lua_tointeger(L, lua_upvalueindex(2));
	ms_h win = lmv_obj(L, 1);
	luaL_checktype(L, 2, LUA_TTABLE);
	lua_settop(L, 2);
	only(L, 2, known);
	struct ms_item it = { field_num(L, 2, "x", 0), field_num(L, 2, "y", 0), field_num(L, 2, "w", 0), field_num(L, 2, "h", 0),
	                      0, field_str(L, 2, "text"), field_str(L, 2, "hint"), field_num(L, 2, "value", 0),
	                      field_num(L, 2, "min", 0), field_num(L, 2, "max", kind == MS_PROGRESS ? 100 : 0) };
	if ((kind == MS_NUMBER || kind == MS_SLIDER) && it.max == 0 && it.min == 0) it.max = 100;
	if (tab_kind(kind) && it.value) it.value--;   /* Lua's rows from 1 (absent, 0: BASIC's 0, the first) */
	for (unsigned i = 0; i < sizeof FLAGS / sizeof FLAGS[0]; i++)
		if (field_num(L, 2, FLAGS[i].name, 0)) it.flags |= FLAGS[i].flag;
	int32_t page = field_num(L, 2, "page", 0);
	ms_h tabs = 0;
	if (page) {                             /* on the window's tabs' page */
		lua_rawgetp(L, LUA_REGISTRYINDEX, &K_TABS);
		lua_rawgeti(L, -1, win);
		tabs = (ms_h)lua_tointeger(L, -1);
		lua_pop(L, 2);
		if (!tabs) return luaL_error(L, "mv: page without tabs in the window");
		lmv_check(L, ms_page(S_, tabs, page));
	}
	ms_h h = ms_add(S_, win, kind, &it);
	if (page) ms_page(S_, tabs, 0);
	lmv_check(L, h);
	if (kind == MS_TABS) {
		lua_rawgetp(L, LUA_REGISTRYINDEX, &K_TABS);
		lua_pushinteger(L, h);
		lua_rawseti(L, -2, win);
		lua_pop(L, 1);
	}
	lmv_push_obj(L, h);
	return 1;
}
static void forget(lua_State *L)        /* the handlers of the handles no more (a window closed) */
{
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_HAND);
	lua_pushnil(L);
	while (lua_next(L, -2)) {
		lua_pop(L, 1);
		if (ms_kind_of(S_, (ms_h)lua_tointeger(L, -1)) < 0) {
			lua_pushvalue(L, -1);
			lua_pushnil(L);
			lua_rawset(L, -4);              /* clearing a field while traversing: allowed */
		}
	}
	lua_pop(L, 1);
}
static int l_close(lua_State *L)
{
	lmv_check(L, ms_close(S_, lmv_obj(L, 1)));
	forget(L);
	return 0;
}
static int l_menu(lua_State *L)         /* win:menu(title, { item, ... }) */
{
	ms_h w = lmv_obj(L, 1);
	const char *t = lmv_str(L, 2);
	luaL_checktype(L, 3, LUA_TTABLE);
	int n = (int)lua_rawlen(L, 3);
	if (n < 1 || n > 64) return luaL_error(L, "mv: a menu has 1..64 items");
	const char *it[64];
	for (int i = 0; i < n; i++) {
		lua_rawgeti(L, 3, i + 1);
		it[i] = lmv_str(L, -1);         /* the table holds them */
		lua_pop(L, 1);
	}
	lmv_check(L, ms_menu(S_, w, t, it, n));
	return 0;
}
static int l_column(lua_State *L)       /* t:column(title [, width] [, right]) */
{
	ms_h t = lmv_obj(L, 1);
	const char *s = lmv_str(L, 2);
	int32_t w = lua_isnoneornil(L, 3) ? 0 : lmv_num(L, 3);
	lmv_check(L, ms_column(S_, t, s, w, lua_toboolean(L, 4) ? MS_RIGHT : 0));
	return 0;
}
static int l_addrow(lua_State *L)       /* e:add(row) */
{
	ms_h h = lmv_obj(L, 1);
	lmv_check(L, ms_add_row(S_, h, lmv_str(L, 2)));
	return 0;
}

/* --------------------------------------------------------------------------------------------- methods */
static const luaL_Reg WIN_M[] = { { "close", l_close }, { "menu", l_menu }, { NULL, NULL } };
static const luaL_Reg EL_M[] = { { "add", l_addrow }, { "clear", l_clear }, { "focus", l_focus }, { NULL, NULL } };
static const luaL_Reg CANVAS_M[] = {
	{ "cls", l_cls }, { "pset", l_pset }, { "line", l_line }, { "box", l_box }, { "circle", l_circle },
	{ "text", l_text }, { "image", l_image }, { "save", l_saveimage }, { NULL, NULL },
};
static int method(lua_State *L, const luaL_Reg *r, const char *k)
{
	for (; r->name; r++)
		if (!strcmp(r->name, k)) {
			lua_pushvalue(L, lua_upvalueindex(1));
			lua_pushcclosure(L, r->func, 1);
			return 1;
		}
	return 0;
}
int lmvl_index(lua_State *L, ms_h h, int kind, const char *k)
{
	if (kind < 0) return 0;
	if (!strncmp(k, "on_", 3)) {
		lua_rawgetp(L, LUA_REGISTRYINDEX, &K_HAND);
		if (lua_rawgeti(L, -1, h) == LUA_TTABLE) lua_getfield(L, -1, k); else lua_pushnil(L);
		lua_replace(L, -3);
		lua_pop(L, 1);
		return 1;
	}
	if ((k[0] == 'w' || k[0] == 'h') && !k[1]) {
		int32_t v;
		lmv_check(L, ms_get(S_, h, k[0] == 'w' ? MS_P_W : MS_P_H, &v));
		lua_pushinteger(L, v);
		return 1;
	}
	if (kind == MS_WINDOW) {
		if (method(L, WIN_M, k)) return 1;
		for (unsigned i = 0; i < sizeof KINDS / sizeof KINDS[0]; i++)
			if (!strcmp(k, KINDS[i].name)) {
				lua_pushvalue(L, lua_upvalueindex(1));
				lua_pushinteger(L, KINDS[i].kind);
				lua_pushcclosure(L, l_add, 2);
				return 1;
			}
		return 0;
	}
	if (kind == MS_TABLE && !strcmp(k, "column")) {
		lua_pushvalue(L, lua_upvalueindex(1));
		lua_pushcclosure(L, l_column, 1);
		return 1;
	}
	if (kind == MS_CANVAS && method(L, CANVAS_M, k)) return 1;
	return method(L, EL_M, k);
}
int lmvl_newindex(lua_State *L, ms_h h, const char *k)
{
	if (strncmp(k, "on_", 3)) return 0;
	if (ms_kind_of(S_, h) < 0) lmv_fail(L, MS_EHANDLE);
	if (!lua_isnil(L, 3) && !lua_isfunction(L, 3)) luaL_error(L, "mv: %s is a function", k);
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_HAND);
	if (lua_rawgeti(L, -1, h) != LUA_TTABLE) {
		lua_pop(L, 1);
		lua_newtable(L);
		lua_pushvalue(L, -1);
		lua_rawseti(L, -3, h);
	}
	lua_pushvalue(L, 3);
	lua_setfield(L, -2, k);
	lua_pop(L, 2);
	return 1;
}

/* ---------------------------------------------------------------------------------------------- timers */
/* a timer: a table { f, due, every } in the registry's sequence K_TIMERS; its stop: f nil */
static uint32_t now_ms(lua_State *L) { return ms_ticks(S_); }
static int t_stop(lua_State *L)
{
	luaL_checktype(L, 1, LUA_TTABLE);
	lua_pushnil(L);
	lua_setfield(L, 1, "f");
	return 0;
}
static int timer(lua_State *L, int repeat)
{
	int32_t ms = lmv_num(L, 1);
	luaL_checktype(L, 2, LUA_TFUNCTION);
	if (ms < 1) ms = 1;
	lua_createtable(L, 0, 3);
	lua_pushvalue(L, 2);
	lua_setfield(L, -2, "f");
	lua_pushinteger(L, (lua_Integer)(uint32_t)(now_ms(L) + (uint32_t)ms));
	lua_setfield(L, -2, "due");
	lua_pushinteger(L, repeat ? ms : 0);
	lua_setfield(L, -2, "every");
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_TMETA);
	lua_setmetatable(L, -2);
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_TIMERS);
	lua_pushvalue(L, -2);
	lua_rawseti(L, -2, (lua_Integer)lua_rawlen(L, -2) + 1);
	lua_pop(L, 1);
	return 1;
}
static int l_every(lua_State *L) { return timer(L, 1); }
static int l_after(lua_State *L) { return timer(L, 0); }
/* the ms to the next timer (stopped ones dropped), -1 none */
static int32_t next_timer(lua_State *L)
{
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_TIMERS);
	int32_t best = -1;
	uint32_t now = now_ms(L);
	for (lua_Integer i = 1, n = (lua_Integer)lua_rawlen(L, -1); i <= n; ) {
		lua_rawgeti(L, -1, i);
		if (lua_getfield(L, -1, "f") == LUA_TNIL) {     /* stopped: out, the rest down */
			lua_pop(L, 2);
			for (lua_Integer j = i; j < n; j++) { lua_rawgeti(L, -1, j + 1); lua_rawseti(L, -2, j); }
			lua_pushnil(L);
			lua_rawseti(L, -2, n--);
			continue;
		}
		lua_getfield(L, -2, "due");
		int32_t d = (int32_t)((uint32_t)lua_tointeger(L, -1) - now);
		lua_pop(L, 3);
		if (d < 0) d = 0;
		if (best < 0 || d < best) best = d;
		i++;
	}
	lua_pop(L, 1);
	return best;
}
/* the timers due: called (one shot: stopped first); the pass ends at mv.quit() or when one closed the last window
 * (the others would draw into it) */
static void fire(lua_State *L)
{
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_TIMERS);
	uint32_t now = now_ms(L);
	int had = ms_windows(S_) > 0;
	for (lua_Integer i = 1, n = (lua_Integer)lua_rawlen(L, -1); i <= n && !lmv_x(L)->quit && !(had && !ms_windows(S_)); i++) {
		lua_rawgeti(L, -1, i);
		lua_getfield(L, -1, "due");
		int32_t d = (int32_t)((uint32_t)lua_tointeger(L, -1) - now);
		lua_pop(L, 1);
		if (d > 0 || lua_getfield(L, -1, "f") == LUA_TNIL) { lua_pop(L, lua_isnil(L, -1) ? 2 : 1); continue; }
		lua_pop(L, 1);
		lua_getfield(L, -1, "every");
		lua_Integer every = lua_tointeger(L, -1);
		lua_pop(L, 1);
		if (every) {
			lua_getfield(L, -1, "due");
			uint32_t nd = (uint32_t)lua_tointeger(L, -1) + (uint32_t)every;
			lua_pop(L, 1);
			if ((int32_t)(nd - now) <= 0) nd = now + (uint32_t)every;   /* late: no burst */
			lua_pushinteger(L, (lua_Integer)nd);
			lua_setfield(L, -2, "due");
			lua_getfield(L, -1, "f");
		} else {
			lua_getfield(L, -1, "f");
			lua_pushnil(L);
			lua_setfield(L, -3, "f");
		}
		lua_call(L, 0, 0);
		lua_pop(L, 1);
	}
	lua_pop(L, 1);
}

/* ---------------------------------------------------------------------------------------------- events */
static const char *const KIND_NAME[] = { "", "pressed", "changed", "edited", "entered", "sorted", "context", "menu",
                                         "key", "resized", "closed", "timeout", "dragged", "released" };
/* the event's values as the handler takes them, pushed: their number; *text: e.text of mv.wait */
static int values(lua_State *L, const struct ms_event *e, int kind)
{
	char buf[256];
	switch (e->kind) {
	case MS_PRESSED: case MS_RELEASED:
		if (kind != MS_CANVAS) return 0;
		lua_pushinteger(L, e->x); lua_pushinteger(L, e->y); lua_pushinteger(L, e->value);
		return 3;
	case MS_DRAGGED: lua_pushinteger(L, e->x); lua_pushinteger(L, e->y); return 2;
	case MS_CHANGED:
		if (kind == MS_CHECK || kind == MS_RADIO) lua_pushboolean(L, e->value);
		else lua_pushinteger(L, tab_kind(kind) ? e->value + 1 : e->value);
		return 1;
	case MS_EDITED: case MS_ENTERED:
		if (kind == MS_FIELD) {
			int32_t n = ms_text(S_, e->source, buf, sizeof buf);
			if (n < 0) n = 0;
			lua_pushlstring(L, buf, (size_t)(n < (int32_t)sizeof buf ? n : (int32_t)sizeof buf - 1));
		} else lua_pushinteger(L, e->value + 1);
		return 1;
	case MS_SORTED: lua_pushinteger(L, (e->value & 0xFF) + 1); lua_pushboolean(L, e->value & 0x100); return 2;
	case MS_CONTEXT: lua_pushinteger(L, e->value + 1); lua_pushinteger(L, e->x); lua_pushinteger(L, e->y); return 3;
	case MS_MENU: lua_pushstring(L, e->text); lua_pushinteger(L, e->item); return 2;
	case MS_KEY: lua_pushstring(L, e->text); lua_pushinteger(L, e->value); return 2;
	case MS_RESIZED: lua_pushinteger(L, e->x); lua_pushinteger(L, e->y); return 2;
	}
	return 0;
}
static const char *handler_name(int ev, int kind)
{
	switch (ev) {
	case MS_PRESSED: return "on_press";
	case MS_RELEASED: return "on_release";
	case MS_DRAGGED: return "on_drag";
	case MS_CHANGED: return "on_change";
	case MS_EDITED: return "on_edit";
	case MS_ENTERED: return "on_enter";
	case MS_SORTED: return "on_sort";
	case MS_CONTEXT: return "on_context";
	case MS_MENU: return "on_menu";
	case MS_KEY: return "on_key";
	case MS_RESIZED: return "on_resize";
	case MS_CLOSED: return "on_close";
	}
	(void)kind;
	return NULL;
}
/* the next event (timers called meanwhile); 0 got one, 1 the time ms passed, 2 nothing to wait for (run: no window
 * left either) */
static int next_event(lua_State *L, int32_t ms, struct ms_event *e, int run)
{
	uint32_t end = now_ms(L) + (uint32_t)(ms > 0 ? ms : 0);
	for (;;) {
		int32_t t = next_timer(L), left = ms < 0 ? -1 : (int32_t)(end - now_ms(L));
		if (ms >= 0 && left < 0) left = 0;
		int32_t w = t < 0 ? left : left < 0 || t < left ? t : left;
		if (!ms_windows(S_)) {
			if (t < 0 || run) return 2;            /* nothing can happen: an error, with a time too */
			lmv_check(L, ms_sleep(S_, w));
			e->kind = MS_TIMEOUT;
		} else lmv_check(L, ms_wait(S_, w < 0 ? -1 : w, e));
		if (e->kind != MS_TIMEOUT) return 0;
		fire(L);
		if (ms >= 0 && (int32_t)(end - now_ms(L)) <= 0) return 1;
		if (lmv_x(L)->quit) return 2;
	}
}
static int l_wait(lua_State *L)         /* mv.wait([ms]): { kind, source, value, x, y, text } */
{
	int32_t ms = lua_isnoneornil(L, 1) ? -1 : lmv_num(L, 1);
	if (ms <= 0) ms = -1;
	struct ms_event e;
	memset(&e, 0, sizeof e);
	int r = next_event(L, ms, &e, 0);
	if (r == 2) {
		if (lmv_x(L)->quit) { lmv_x(L)->quit = 0; lua_pushnil(L); return 1; }
		return lmv_fail(L, MS_ENOWIN);
	}
	lua_createtable(L, 0, 6);
	if (r == 1) e.kind = MS_TIMEOUT;
	lua_pushstring(L, KIND_NAME[e.kind]);
	lua_setfield(L, -2, "kind");
	if (r == 1) return 1;
	int kind = e.source ? ms_kind_of(S_, e.source) : -1;
	if (e.source) { lmv_push_obj(L, e.source); lua_setfield(L, -2, "source"); }
	int top = lua_gettop(L), n = values(L, &e, kind);
	const char *k1 = "value", *k2 = "x", *k3 = "y";
	switch (e.kind) {
	case MS_PRESSED: case MS_RELEASED: case MS_DRAGGED: k1 = "x"; k2 = "y"; k3 = "value"; break;
	case MS_EDITED: case MS_ENTERED: if (kind == MS_FIELD) k1 = "text"; break;
	case MS_SORTED: k2 = "down"; break;
	case MS_MENU: case MS_KEY: k1 = "text"; k2 = "value"; break;
	case MS_RESIZED: k1 = "x"; k2 = "y"; break;
	}
	const char *ks[3] = { k1, k2, k3 };
	for (int i = n; i > 0; i--) lua_setfield(L, top, ks[i - 1]);
	return 1;
}
/* the handler of the event, called; a close asked without one (or not refused): the window closed */
static void dispatch(lua_State *L, const struct ms_event *e)
{
	int kind = ms_kind_of(S_, e->source);
	if (kind < 0) return;
	const char *name = handler_name(e->kind, kind);
	if (!name) return;
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_HAND);
	if (lua_rawgeti(L, -1, e->source) == LUA_TTABLE) lua_getfield(L, -1, name); else lua_pushnil(L);
	lua_replace(L, -3);
	lua_pop(L, 1);
	int has = lua_isfunction(L, -1);
	if (!has) lua_pop(L, 1);
	if (has) {
		lmv_push_obj(L, e->source);
		int n = values(L, e, kind);
		lua_call(L, n + 1, 1);
		int keep = e->kind == MS_CLOSED && lua_type(L, -1) == LUA_TBOOLEAN && !lua_toboolean(L, -1);
		lua_pop(L, 1);
		if (e->kind != MS_CLOSED || keep) return;
	}
	if (e->kind == MS_CLOSED && ms_kind_of(S_, e->source) == MS_WINDOW) {
		ms_close(S_, e->source);
		forget(L);
	}
}
static int l_run(lua_State *L)          /* mv.run(): while a window is open, until mv.quit() */
{
	struct lctx *x = lmv_x(L);
	x->quit = 0;
	while (!x->quit && ms_windows(S_)) {
		struct ms_event e;
		memset(&e, 0, sizeof e);
		if (next_event(L, -1, &e, 1)) break;
		dispatch(L, &e);
	}
	x->quit = 0;
	return 0;
}
static int l_quit(lua_State *L) { lmv_x(L)->quit = 1; return 0; }

/* ---------------------------------------------------------------------------------------------- dialogs, sound */
static int l_ask(lua_State *L)          /* mv.ask(title, text, { buttons }) */
{
	const char *t = lmv_str(L, 1), *s = lmv_str(L, 2), *b[3];
	luaL_checktype(L, 3, LUA_TTABLE);
	int n = (int)lua_rawlen(L, 3);
	if (n < 1 || n > 3) return luaL_error(L, "mv: ask has 1..3 buttons");
	for (int i = 0; i < n; i++) {
		lua_rawgeti(L, 3, i + 1);
		b[i] = lmv_str(L, -1);
		lua_pop(L, 1);
	}
	lua_pushinteger(L, lmv_check(L, ms_ask(S_, t, s, b, n)));
	return 1;
}
static int l_msgbox(lua_State *L)
{
	const char *t = lmv_str(L, 1), *s = lmv_str(L, 2), *ok = "OK";
	lmv_check(L, ms_ask(S_, t, s, &ok, 1));
	return 0;
}
static int l_openfile(lua_State *L) { return l_file(L, 0, 1); }
static int l_savefile(lua_State *L) { return l_file(L, 1, 1); }
static int l_sound(lua_State *L)
{
	static const char *const kinds[] = { "info", "warning", "error", NULL };
	msb_sound(luaL_checkoption(L, 1, "info", kinds));
	return 0;
}

/* ---------------------------------------------------------------------------------------------- files */
static int nil_why(lua_State *L, const char *what)   /* as io.open's: nil, "name: the reason" */
{
	int e = errno;
	lua_pushnil(L);
	lua_pushfstring(L, "%s: %s", what, strerror(e));
	return 2;
}
static int l_dir(lua_State *L)
{
	const char *p = lua_isnoneornil(L, 1) ? "." : lmv_str(L, 1);
	DIR *d = opendir(p);
	if (!d) return nil_why(L, p);
	lua_newtable(L);
	lua_Integer n = 0;
	struct dirent *e;
	while ((e = readdir(d)) != NULL) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		lua_pushstring(L, e->d_name);
		lua_rawseti(L, -2, ++n);
	}
	closedir(d);
	return 1;
}
static int l_stat(lua_State *L)
{
	const char *p = lmv_str(L, 1);
	struct stat s;
	if (stat(p, &s) < 0) return nil_why(L, p);
	lua_createtable(L, 0, 3);
	lua_pushinteger(L, (lua_Integer)s.st_size);
	lua_setfield(L, -2, "size");
	lua_pushboolean(L, S_ISDIR(s.st_mode));
	lua_setfield(L, -2, "dir");
	lua_pushinteger(L, (lua_Integer)s.st_mtime);
	lua_setfield(L, -2, "time");
	return 1;
}
static int done(lua_State *L, int r, const char *p)
{
	if (r < 0) return nil_why(L, p);
	lua_pushboolean(L, 1);
	return 1;
}
static int l_mkdir(lua_State *L) { const char *p = lmv_str(L, 1); return done(L, mkdir(p, 0755), p); }
static int l_rmdir(lua_State *L) { const char *p = lmv_str(L, 1); return done(L, rmdir(p), p); }
static int l_chdir(lua_State *L) { const char *p = lmv_str(L, 1); return done(L, chdir(p), p); }
static int l_cwd(lua_State *L)
{
	char b[256];
	if (!getcwd(b, sizeof b)) return nil_why(L, ".");
	lua_pushstring(L, b);
	return 1;
}

/* ---------------------------------------------------------------------------------------------- time, terminal */
static int l_ticks(lua_State *L)
{
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_T0);
	uint32_t t0 = (uint32_t)lua_tointeger(L, -1);
	lua_pushinteger(L, (lua_Integer)(uint32_t)(now_ms(L) - t0));
	return 1;
}
static int l_sleep(lua_State *L) { lmv_check(L, ms_sleep(S_, lmv_num(L, 1))); return 0; }
/* io.read, os.exit while raw: the terminal cooked first (upvalue 2: the old one; os.exit skips the state's __gc) */
static int cook_call(lua_State *L)
{
	msb_cooked(ms_machine(S_));
	lua_pushvalue(L, lua_upvalueindex(2));
	lua_insert(L, 1);
	lua_call(L, lua_gettop(L) - 1, LUA_MULTRET);
	return lua_gettop(L);
}
static void cook_first(lua_State *L, const char *lib, const char *fn)   /* lib.fn wrapped by cook_call once */
{
	if (lua_getfield(L, LUA_REGISTRYINDEX, LUA_LOADED_TABLE) == LUA_TTABLE && lua_getfield(L, -1, lib) == LUA_TTABLE) {
		if (lua_getfield(L, -1, fn) == LUA_TFUNCTION && lua_tocfunction(L, -1) != cook_call) {
			lua_pushvalue(L, lua_upvalueindex(1));
			lua_insert(L, -2);
			lua_pushcclosure(L, cook_call, 2);
			lua_setfield(L, -2, fn);
		} else lua_pop(L, 1);
	}
	lua_settop(L, 0);
}
static int l_inkey(lua_State *L)
{
	cook_first(L, "io", "read");
	cook_first(L, "os", "exit");
	char b[16];
	int n = msb_inkey(ms_machine(S_), b, sizeof b);
	lua_pushlstring(L, b, (size_t)(n > 0 ? n : 0));
	return 1;
}
static int l_termsize(lua_State *L)
{
	int32_t c, r;
	msb_termsize(&c, &r);
	lua_pushinteger(L, c);
	lua_pushinteger(L, r);
	return 2;
}

/* ---------------------------------------------------------------------------------------------- clipboard, network */
static int l_clipboard(lua_State *L)
{
	if (!lua_isnone(L, 1)) {
		size_t n;
		lmv_str(L, 1);
		const char *s = lua_tolstring(L, 1, &n);
		if (msb_clip_put(s, (int32_t)n) < 0) return luaL_error(L, "mv: the clipboard did not take it");
		return 0;
	}
	char small[256];
	int32_t n = msb_clip_get(small, sizeof small);
	if (n < 0) { lua_pushnil(L); return 1; }
	if (n < (int32_t)sizeof small) { lua_pushlstring(L, small, (size_t)n); return 1; }
	char *b = lua_newuserdatauv(L, (size_t)n + 1, 0);
	int32_t m = msb_clip_get(b, n + 1);
	lua_pushlstring(L, b, (size_t)(m < 0 ? 0 : m > n ? n : m));
	return 1;
}
static int l_fetch(lua_State *L)
{
	const char *url = lmv_str(L, 1), *why = "the fetch failed";
	char *b;
	int32_t n;
	int r = msb_fetch(ms_machine(S_), url, &b, &n, &why);
	if (r == MS_EBREAK) return lmv_fail(L, r);
	if (r < 0) { lua_pushnil(L); lua_pushstring(L, why); return 2; }
	lua_pushlstring(L, b, (size_t)n);
	free(b);
	return 1;
}

/* ---------------------------------------------------------------------------------------------- the module */
static const luaL_Reg FN[] = {
	{ "window", l_window }, { "run", l_run }, { "quit", l_quit }, { "wait", l_wait }, { "every", l_every },
	{ "after", l_after }, { "msgbox", l_msgbox }, { "ask", l_ask }, { "openfile", l_openfile },
	{ "savefile", l_savefile }, { "rgb", l_rgb }, { "hsv", l_hsv }, { "beep", l_beep }, { "play", l_play },
	{ "stop", l_playstop }, { "sound", l_sound }, { "dir", l_dir }, { "stat", l_stat }, { "mkdir", l_mkdir },
	{ "rmdir", l_rmdir }, { "chdir", l_chdir }, { "cwd", l_cwd }, { "ticks", l_ticks }, { "sleep", l_sleep },
	{ "inkey", l_inkey }, { "termsize", l_termsize }, { "clipboard", l_clipboard }, { "fetch", l_fetch },
	{ NULL, NULL },
};
void lmvl_module(lua_State *L)          /* [ctx, mv]; the state's tables once (a second require: the same) */
{
	lua_pushvalue(L, -2);
	luaL_setfuncs(L, FN, 1);
	if (lua_rawgetp(L, LUA_REGISTRYINDEX, &K_HAND) == LUA_TTABLE) { lua_pop(L, 1); return; }
	lua_pop(L, 1);
	lua_newtable(L);
	lua_rawsetp(L, LUA_REGISTRYINDEX, &K_HAND);
	lua_newtable(L);
	lua_rawsetp(L, LUA_REGISTRYINDEX, &K_TIMERS);
	lua_newtable(L);
	lua_rawsetp(L, LUA_REGISTRYINDEX, &K_TABS);
	lua_createtable(L, 0, 1);               /* a timer's metatable: t:stop() */
	lua_createtable(L, 0, 1);
	lua_pushcfunction(L, t_stop);
	lua_setfield(L, -2, "stop");
	lua_setfield(L, -2, "__index");
	lua_rawsetp(L, LUA_REGISTRYINDEX, &K_TMETA);
	lua_pushinteger(L, (lua_Integer)ms_ticks(((struct lctx *)lua_touserdata(L, -2))->S));
	lua_rawsetp(L, LUA_REGISTRYINDEX, &K_T0);
}
