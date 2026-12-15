/* Malvina OS: the Lua module mv (О10.3, lmv.h). A window or an element is a userdata holding its handle, one per
 * handle while it is referenced (a == b holds); its properties through the dot: text, value, rows, count, min, max,
 * enabled, visible. The calls take the arguments in BASIC's order (docs/BASIC.md 8): window(title, w, h [, flags]),
 * button(win, x, y, w, h [, text] [, flags]) ... Errors: "mv: ..." (English; a language translates them).
 * О11.2: no static state (the library script): mvscript's context is a userdata in the registry (K_CTX), freed by
 * its __gc when the state closes; every function has it as its upvalue 1.
 * О11.3: the module's table is Lua's (docs/LUA.md, lmvl.c); BASIC's calls by position are the table that the
 * registry's mvscript.basic() gives (lmv.h lmv_basic), and they switch the context to BASIC's values. */
#include <math.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"
#include "mvscript.h"
#include "lmv.h"
#include "lmv_int.h"

const char K_META = 'm', K_CACHE = 'c', K_CTX = 'x';   /* the registry's keys: their addresses */
struct lctx *lmv_x(lua_State *L) { return lua_touserdata(L, lua_upvalueindex(1)); }
static ms_t *C(lua_State *L)            /* the context, the running function's upvalue 1 */
{
	ms_t *S = lmv_x(L)->S;
	if (!S) luaL_error(L, "mv: the module is closed");   /* a finalizer's call while the state closes */
	return S;
}
ms_t *lmv_S(lua_State *L) { return C(L); }

static int fail(lua_State *L, int e)
{
	if (e == MS_EBREAK) {
		lua_getfield(L, LUA_REGISTRYINDEX, LMV_SYS);   /* the language's (lmv.h) */
		lua_getfield(L, -1, "onbreak");
		lua_remove(L, -2);
		lua_CFunction f = lua_tocfunction(L, -1);
		lua_pop(L, 1);
		if (f) return f(L);
		return luaL_error(L, "interrupted!");
	}
	return luaL_error(L, "mv: %s", ms_error(e));
}
static void push_obj(lua_State *L, ms_h h)
{
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_CACHE);
	if (lua_rawgeti(L, -1, h) == LUA_TUSERDATA) { lua_remove(L, -2); return; }
	lua_pop(L, 1);
	ms_h *u = lua_newuserdatauv(L, sizeof *u, 0);
	*u = h;
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_META);
	lua_setmetatable(L, -2);
	lua_pushvalue(L, -1);
	lua_rawseti(L, -3, h);
	lua_remove(L, -2);
}
static ms_h obj(lua_State *L, int i)
{
	ms_h *u = lua_touserdata(L, i);
	if (u && lua_getmetatable(L, i)) {
		lua_rawgetp(L, LUA_REGISTRYINDEX, &K_META);
		int ok = lua_rawequal(L, -1, -2);
		lua_pop(L, 2);
		if (ok) return *u;
	}
	return luaL_error(L, "mv: a window or an element expected");
}
static int32_t num(lua_State *L, int i)          /* an integer; a fraction rounded */
{
	int ok;
	lua_Integer v = lua_tointegerx(L, i, &ok);
	if (ok && v >= INT32_MIN && v <= INT32_MAX) return (int32_t)v;
	lua_Number d = lua_tonumberx(L, i, &ok);
	if (!ok || lua_type(L, i) != LUA_TNUMBER) return luaL_error(L, "mv: a number expected");
	d = floor(d + 0.5);
	if (!(d >= -2147483648.0 && d <= 2147483647.0)) return luaL_error(L, "mv: a bad argument");
	return (int32_t)d;
}
static const char *str(lua_State *L, int i)      /* a text; a number as its text */
{
	int t = lua_type(L, i);
	if (t != LUA_TSTRING && t != LUA_TNUMBER) luaL_error(L, "mv: a text expected");
	return lua_tostring(L, i);
}
static int truth(lua_State *L, int i)
{
	if (lua_type(L, i) == LUA_TNUMBER) return lua_tonumber(L, i) != 0;
	if (lua_type(L, i) == LUA_TSTRING) return lua_rawlen(L, i) != 0;
	return lua_toboolean(L, i);
}
static int check(lua_State *L, int r) { if (r < 0) fail(L, r); return r; }
void lmv_push_obj(lua_State *L, ms_h h) { push_obj(L, h); }
ms_h lmv_obj(lua_State *L, int i) { return obj(L, i); }
int32_t lmv_num(lua_State *L, int i) { return num(L, i); }
const char *lmv_str(lua_State *L, int i) { return str(L, i); }
int lmv_check(lua_State *L, int r) { return check(L, r); }
int lmv_fail(lua_State *L, int e) { return fail(L, e); }
static void args_end(lua_State *L, int i) { if (!lua_isnone(L, i)) luaL_error(L, "mv: too many arguments"); }

/* ----------------------------------------------------------------------------------------------- creation */
static int l_window(lua_State *L)
{
	const char *t = str(L, 1);
	int32_t w = num(L, 2), h = num(L, 3);
	uint32_t f = lua_isnoneornil(L, 4) ? 0 : (uint32_t)num(L, 4);
	args_end(L, 5);
	push_obj(L, check(L, ms_window(C(L), t, w, h, f)));
	return 1;
}
/* button(win, x, y, w, h, ...): the kind is the closure's upvalue 2 */
static int l_element(lua_State *L)
{
	int kind = (int)lua_tointeger(L, lua_upvalueindex(2));
	ms_h win = obj(L, 1);
	struct ms_item it = { num(L, 2), num(L, 3), num(L, 4), num(L, 5), 0, 0, 0, 0, 0, 0 };
	int i = 6;
	switch (kind) {
	case MS_NUMBER: case MS_SLIDER:
		it.value = num(L, i); it.min = num(L, i + 1); it.max = num(L, i + 2);
		i += 3;
		break;
	case MS_PROGRESS: it.max = num(L, i++); break;
	case MS_FIELD:
		if (lua_type(L, i) == LUA_TSTRING) it.text = lua_tostring(L, i++);
		if (lua_type(L, i) == LUA_TSTRING) it.hint = lua_tostring(L, i++);
		break;
	case MS_TABLE: case MS_CANVAS: break;
	default: if (lua_type(L, i) == LUA_TSTRING) it.text = lua_tostring(L, i++);
	}
	if (!lua_isnoneornil(L, i)) it.flags = (uint32_t)num(L, i);
	args_end(L, i + 1);
	push_obj(L, check(L, ms_add(C(L), win, kind, &it)));
	return 1;
}
static int l_close(lua_State *L) { check(L, ms_close(C(L), obj(L, 1))); return 0; }
static int l_page(lua_State *L)
{
	ms_h t = obj(L, 1);
	check(L, ms_page(C(L), t, lua_isnoneornil(L, 2) ? 0 : num(L, 2)));
	return 0;
}
static int l_column(lua_State *L)
{
	ms_h t = obj(L, 1);
	const char *s = str(L, 2);
	int32_t w = lua_isnoneornil(L, 3) ? 0 : num(L, 3);
	uint32_t f = lua_isnoneornil(L, 4) ? 0 : (uint32_t)num(L, 4);
	args_end(L, 5);
	check(L, ms_column(C(L), t, s, w, f));
	return 0;
}
static int l_addrow(lua_State *L)                /* addrow(el, a [, b ...]): a table's cells by '\t' */
{
	ms_h h = obj(L, 1);
	int n = lua_gettop(L);
	if (n < 2) return luaL_error(L, "mv: a bad argument");
	luaL_Buffer b;
	luaL_buffinit(L, &b);
	for (int i = 2; i <= n; i++) {
		size_t m;
		str(L, i);
		const char *s = lua_tolstring(L, i, &m);
		if (i > 2) luaL_addchar(&b, '\t');
		luaL_addlstring(&b, s, m);
	}
	luaL_pushresult(&b);
	check(L, ms_add_row(C(L), h, lua_tostring(L, -1)));
	return 0;
}
int l_clear(lua_State *L) { check(L, ms_clear(C(L), obj(L, 1))); return 0; }
int l_focus(lua_State *L) { check(L, ms_focus(C(L), obj(L, 1))); return 0; }
static int l_menu(lua_State *L)                  /* menu(win, title, item ...) */
{
	ms_h w = obj(L, 1);
	const char *t = str(L, 2);
	int n = lua_gettop(L) - 2;
	if (n < 1 || n > 64) return luaL_error(L, "mv: a bad argument");
	const char *it[64];
	for (int i = 0; i < n; i++) it[i] = str(L, i + 3);
	check(L, ms_menu(C(L), w, t, it, n));
	return 0;
}
static int l_sync(lua_State *L) { ms_sync(C(L)); return 0; }

/* ---------------------------------------------------------------------------------------------- dialogs */
static int l_msgbox(lua_State *L)
{
	const char *t = str(L, 1), *s = str(L, 2), *ok = "OK";
	args_end(L, 3);
	check(L, ms_ask(C(L), t, s, &ok, 1));
	return 0;
}
static int l_ask(lua_State *L)                   /* ask(title, text, button, ...): its number (1..) */
{
	const char *t = str(L, 1), *s = str(L, 2), *b[3];
	int n = lua_gettop(L) - 2;
	if (n < 1 || n > 3) return luaL_error(L, "mv: a bad argument");
	for (int i = 0; i < n; i++) b[i] = str(L, i + 3);
	lua_pushinteger(L, check(L, ms_ask(C(L), t, s, b, n)));
	return 1;
}
/* openfile([path [, types]]), savefile: the path, "" cancelled; types "Name|ext ext;Name2|ext" */
int l_file(lua_State *L, int save, int lua)   /* lua: Lua's (docs/LUA.md 5): nil when cancelled */
{
	const char *p = lua_isnoneornil(L, 1) ? NULL : str(L, 1);
	char types[256], *tp = NULL;
	if (!lua_isnoneornil(L, 2)) {
		const char *t = str(L, 2);
		size_t n = strlen(t);
		if (n >= sizeof types) return luaL_error(L, "mv: a bad argument");
		for (size_t i = 0; i <= n; i++) types[i] = t[i] == '|' ? '\t' : t[i] == ';' ? '\n' : t[i];
		tp = types;
	}
	args_end(L, 3);
	char out[256];
	int r = check(L, ms_file(C(L), save, p, tp, out, sizeof out));
	if (lua && !r) lua_pushnil(L); else lua_pushstring(L, r ? out : "");
	return 1;
}
static int l_openfile(lua_State *L) { return l_file(L, 0, 0); }
static int l_savefile(lua_State *L) { return l_file(L, 1, 0); }

/* ---------------------------------------------------------------------------------------------- events */
static int l_wait(lua_State *L)                  /* wait([ms]): { kind, source, value, x, y }; ms <= 0: no limit */
{
	int32_t ms = lua_isnoneornil(L, 1) ? -1 : num(L, 1);
	if (ms <= 0) ms = -1;
	struct ms_event e;
	check(L, ms_wait(C(L), ms, &e));
	lua_createtable(L, 0, 5);
	lua_pushinteger(L, e.kind);
	lua_setfield(L, -2, "kind");
	if (e.source) { push_obj(L, e.source); lua_setfield(L, -2, "source"); }
	if (e.kind == MS_MENU) lua_pushstring(L, e.text);
	else lua_pushinteger(L, e.value);
	lua_setfield(L, -2, "value");
	lua_pushinteger(L, e.x);
	lua_setfield(L, -2, "x");
	lua_pushinteger(L, e.y);
	lua_setfield(L, -2, "y");
	lua_pushstring(L, e.kind == MS_KEY ? e.text : "");   /* О10.4: the key's letter or name */
	lua_setfield(L, -2, "key");
	return 1;
}

/* ---------------------------------------------------------------------------------------------- drawing (О10.4) */
#define FILL_FLAG (-1)                          /* mv.FILL: BASIC's FILL (no colour is negative) */
static uint32_t colour(lua_State *L, int i, uint32_t def, int fill)   /* absent (or FILL where it may stand): def */
{
	if (lua_isnoneornil(L, i) || (fill && lua_type(L, i) == LUA_TBOOLEAN)) return def;
	lua_Integer c = num(L, i);
	if (fill && c == FILL_FLAG) return def;
	if (c < 0 || c > 0xFFFFFF) luaL_error(L, "mv: a colour is 0..&HFFFFFF");
	return (uint32_t)c;
}
static int fill_at(lua_State *L, int i)                /* [colour] [, FILL] from i: FILL given */
{
	if (lua_type(L, i) == LUA_TBOOLEAN) return lua_toboolean(L, i);
	if (lua_isinteger(L, i) && lua_tointeger(L, i) == FILL_FLAG) return 1;
	if (lua_isnoneornil(L, i + 1)) return 0;
	if (lua_type(L, i + 1) == LUA_TBOOLEAN) return lua_toboolean(L, i + 1);
	if (num(L, i + 1) != FILL_FLAG) luaL_error(L, "mv: a bad argument");   /* after the colour: FILL only */
	return 1;
}
int l_cls(lua_State *L)                   /* cls(c [, colour]): white without one */
{
	ms_h c = obj(L, 1);
	uint32_t rgb = colour(L, 2, 0xFFFFFF, 0);
	args_end(L, 3);
	check(L, ms_cls(C(L), c, rgb));
	return 0;
}
int l_pset(lua_State *L)
{
	ms_h c = obj(L, 1);
	int32_t x = num(L, 2), y = num(L, 3);
	uint32_t rgb = colour(L, 4, 0, 0);
	args_end(L, 5);
	check(L, ms_pset(C(L), c, x, y, rgb));
	return 0;
}
int l_line(lua_State *L)
{
	ms_h c = obj(L, 1);
	int32_t x1 = num(L, 2), y1 = num(L, 3), x2 = num(L, 4), y2 = num(L, 5);
	uint32_t rgb = colour(L, 6, 0, 0);
	args_end(L, 7);
	check(L, ms_line(C(L), c, x1, y1, x2, y2, rgb));
	return 0;
}
int l_box(lua_State *L)                   /* box(c, x, y, w, h [, colour] [, FILL]) */
{
	ms_h c = obj(L, 1);
	int32_t x = num(L, 2), y = num(L, 3), w = num(L, 4), h = num(L, 5);
	uint32_t rgb = colour(L, 6, 0, 1);
	int f = fill_at(L, 6);
	args_end(L, 8);
	check(L, ms_box(C(L), c, x, y, w, h, rgb, f));
	return 0;
}
int l_circle(lua_State *L)                /* circle(c, x, y, r [, colour] [, FILL]) */
{
	ms_h c = obj(L, 1);
	int32_t x = num(L, 2), y = num(L, 3), r = num(L, 4);
	uint32_t rgb = colour(L, 5, 0, 1);
	int f = fill_at(L, 5);
	args_end(L, 7);
	check(L, ms_circle(C(L), c, x, y, r, rgb, f));
	return 0;
}
int l_text(lua_State *L)                  /* text(c, x, y, s [, colour [, size]]) */
{
	ms_h c = obj(L, 1);
	int32_t x = num(L, 2), y = num(L, 3);
	const char *t = str(L, 4);
	uint32_t rgb = colour(L, 5, 0, 0);
	int32_t px = lua_isnoneornil(L, 6) ? 0 : num(L, 6);
	args_end(L, 7);
	check(L, ms_draw_text(C(L), c, x, y, t, rgb, px));
	return 0;
}
int l_image(lua_State *L)                 /* image(c, x, y, path) */
{
	ms_h c = obj(L, 1);
	int32_t x = num(L, 2), y = num(L, 3);
	const char *p = str(L, 4);
	args_end(L, 5);
	check(L, ms_image(C(L), c, x, y, p));
	return 0;
}
int l_saveimage(lua_State *L)
{
	ms_h c = obj(L, 1);
	const char *p = str(L, 2);
	args_end(L, 3);
	check(L, ms_save_image(C(L), c, p));
	return 0;
}
static int byte(lua_State *L, int i, int max)
{
	lua_Integer v = num(L, i);
	return v < 0 ? 0 : v > max ? max : (int)v;
}
int l_rgb(lua_State *L)                   /* rgb(r, g, b): 0..255 each (cut) */
{
	int r = byte(L, 1, 255), g = byte(L, 2, 255), b = byte(L, 3, 255);
	args_end(L, 4);
	lua_pushinteger(L, (lua_Integer)(r << 16 | g << 8 | b));
	return 1;
}
int l_hsv(lua_State *L)                   /* hsv(h, s, v): h 0..360 (round), s, v 0..100 */
{
	double h = luaL_checknumber(L, 1), sat = byte(L, 2, 100) / 100.0, val = byte(L, 3, 100) / 100.0;
	args_end(L, 4);
	h = fmod(h, 360.0);
	if (h < 0) h += 360.0;
	double c = val * sat, x = c * (1 - fabs(fmod(h / 60.0, 2.0) - 1)), m = val - c, r, g, b;
	int part = (int)(h / 60.0);
	switch (part) {
	case 0: r = c; g = x; b = 0; break;
	case 1: r = x; g = c; b = 0; break;
	case 2: r = 0; g = c; b = x; break;
	case 3: r = 0; g = x; b = c; break;
	case 4: r = x; g = 0; b = c; break;
	default: r = c; g = 0; b = x;
	}
	int R = (int)((r + m) * 255 + 0.5), G = (int)((g + m) * 255 + 0.5), B = (int)((b + m) * 255 + 0.5);
	lua_pushinteger(L, (lua_Integer)(R << 16 | G << 8 | B));
	return 1;
}

/* ---------------------------------------------------------------------------------------------- sound (О10.4) */
int l_beep(lua_State *L)                  /* beep(hz, ms): waits */
{
	int32_t hz = num(L, 1), ms = num(L, 2);
	args_end(L, 3);
	check(L, ms_beep(C(L), hz, ms));
	return 0;
}
int l_play(lua_State *L)
{
	const char *p = str(L, 1);
	args_end(L, 2);
	check(L, ms_play(C(L), p));
	return 0;
}
int l_playstop(lua_State *L) { args_end(L, 1); ms_play_stop(C(L)); return 0; }

/* ---------------------------------------------------------------------------------------------- properties */
static void push_text(lua_State *L, ms_h h)
{
	char b[256];
	int n = check(L, ms_text(C(L), h, b, sizeof b));
	if (n < (int)sizeof b) { lua_pushlstring(L, b, (size_t)n); return; }
	luaL_Buffer lb;
	char *p = luaL_buffinitsize(L, &lb, (size_t)n + 1);
	ms_text(C(L), h, p, n + 1);
	luaL_pushresultsize(&lb, (size_t)n);
}
static int prop_int(lua_State *L, ms_h h, int p)
{
	int32_t v;
	check(L, ms_get(C(L), h, p, &v));
	lua_pushinteger(L, v);
	return 1;
}
static int rows_kind(int k) { return k == MS_LIST || k == MS_TABLE || k == MS_DROP || k == MS_TABS; }
static int l_index(lua_State *L)
{
	ms_h h = obj(L, 1);
	const char *k = luaL_checkstring(L, 2);
	int basic = lmv_x(L)->basic, kind = ms_kind_of(C(L), h);
	if (!basic && lmvl_index(L, h, kind, k)) return 1;   /* О11.3: Lua's methods, handlers, w, h */
	if (!strcmp(k, "text") || !strcmp(k, "title")) { push_text(L, h); return 1; }
	if (!strcmp(k, "value") && !basic) {    /* Lua's: a check box true / false, a row from 1 (0 none) */
		int32_t v;
		check(L, ms_get(C(L), h, MS_P_VALUE, &v));
		if (kind == MS_CHECK || kind == MS_RADIO) lua_pushboolean(L, v);
		else lua_pushinteger(L, rows_kind(kind) ? v + 1 : v);
		return 1;
	}
	if (!strcmp(k, "value")) return prop_int(L, h, MS_P_VALUE);
	if (!strcmp(k, "count")) return prop_int(L, h, MS_P_COUNT);
	if (!strcmp(k, "min")) return prop_int(L, h, MS_P_MIN);
	if (!strcmp(k, "max")) return prop_int(L, h, MS_P_MAX);
	if (!strcmp(k, "enabled") || !strcmp(k, "visible")) {
		int32_t v;
		check(L, ms_get(C(L), h, k[0] == 'e' ? MS_P_ENABLED : MS_P_VISIBLE, &v));
		lua_pushboolean(L, v);
		return 1;
	}
	if (!strcmp(k, "rows")) {
		int32_t n;
		check(L, ms_get(C(L), h, MS_P_COUNT, &n));
		lua_createtable(L, n, 0);
		for (int32_t i = 0; i < n; i++) {
			const char *s;
			ms_row(C(L), h, i, &s);
			lua_pushstring(L, s);
			lua_rawseti(L, -2, i + 1);
		}
		if (!basic) return 1;           /* Lua's: from 1 */
		lua_getfield(L, LUA_REGISTRYINDEX, LMV_SYS);   /* the language's (lmv.h) */
		lua_getfield(L, -1, "toarray");
		lua_remove(L, -2);
		lua_CFunction f = lua_tocfunction(L, -1);
		lua_pop(L, 1);
		if (f) f(L);
		return 1;
	}
	if (ms_kind_of(C(L), h) < 0) return fail(L, MS_EHANDLE);
	return luaL_error(L, "mv: no property %s", k);
}
static int l_newindex(lua_State *L)
{
	ms_h h = obj(L, 1);
	const char *k = luaL_checkstring(L, 2);
	int basic = lmv_x(L)->basic;
	if (!basic && lmvl_newindex(L, h, k)) return 0;   /* О11.3: a handler */
	if (!strcmp(k, "text") || !strcmp(k, "title")) check(L, ms_set_text(C(L), h, str(L, 3)));
	else if (!strcmp(k, "value") && !basic && rows_kind(ms_kind_of(C(L), h)))   /* Lua's rows from 1 (0 none) */
		check(L, ms_set(C(L), h, MS_P_VALUE, num(L, 3) - 1));
	else if (!strcmp(k, "value")) check(L, ms_set(C(L), h, MS_P_VALUE, lua_type(L, 3) == LUA_TBOOLEAN ? lua_toboolean(L, 3) : num(L, 3)));
	else if (!strcmp(k, "enabled")) check(L, ms_set(C(L), h, MS_P_ENABLED, truth(L, 3)));
	else if (!strcmp(k, "visible")) check(L, ms_set(C(L), h, MS_P_VISIBLE, truth(L, 3)));
	else if (!strcmp(k, "rows")) {          /* a table: from [0] if it has one (BASIC's arrays), else from [1] */
		luaL_checktype(L, 3, LUA_TTABLE);
		check(L, ms_clear(C(L), h));
		lua_Integer i = lua_rawgeti(L, 3, 0) != LUA_TNIL ? 0 : 1;
		lua_pop(L, 1);
		for (;; i++) {
			if (lua_rawgeti(L, 3, i) == LUA_TNIL) { lua_pop(L, 1); break; }
			check(L, ms_add_row(C(L), h, str(L, -1)));
			lua_pop(L, 1);
		}
	} else {
		if (ms_kind_of(C(L), h) < 0) return fail(L, MS_EHANDLE);
		return luaL_error(L, "mv: no property %s", k);
	}
	return 0;
}
static int l_tostring(lua_State *L)
{
	ms_h h = obj(L, 1);
	int k = ms_kind_of(C(L), h);
	lua_pushfstring(L, k == MS_WINDOW ? "window %d" : k < 0 ? "closed %d" : "element %d", (int)h);
	return 1;
}

/* ---------------------------------------------------------------------------------------------- the module */
static const struct { const char *name; int kind; } KINDS[] = {
	{ "label", MS_LABEL }, { "button", MS_BUTTON }, { "field", MS_FIELD }, { "check", MS_CHECK }, { "radio", MS_RADIO },
	{ "list", MS_LIST }, { "tabs", MS_TABS }, { "drop", MS_DROP }, { "table", MS_TABLE }, { "number", MS_NUMBER },
	{ "progress", MS_PROGRESS }, { "slider", MS_SLIDER }, { "canvas", MS_CANVAS },
};
static const luaL_Reg FN[] = {
	{ "window", l_window }, { "close", l_close }, { "page", l_page }, { "column", l_column }, { "addrow", l_addrow },
	{ "clear", l_clear }, { "focus", l_focus }, { "menu", l_menu }, { "msgbox", l_msgbox }, { "ask", l_ask },
	{ "openfile", l_openfile }, { "savefile", l_savefile }, { "wait", l_wait }, { "sync", l_sync },
	{ "cls", l_cls }, { "pset", l_pset }, { "line", l_line }, { "box", l_box }, { "circle", l_circle }, { "text", l_text },
	{ "image", l_image }, { "saveimage", l_saveimage }, { "rgb", l_rgb }, { "hsv", l_hsv }, { "beep", l_beep },
	{ "play", l_play }, { "playstop", l_playstop }, { NULL, NULL },
};
static const struct { const char *name; int v; } CONSTS[] = {
	{ "RIGHT", MS_RIGHT }, { "BOTTOM", MS_BOTTOM }, { "WIDE", MS_WIDE }, { "TALL", MS_TALL }, { "OFF", MS_OFF },
	{ "DEFAULT", MS_DEFAULT }, { "CANCEL", MS_CANCEL }, { "HIDDEN", MS_HIDDEN }, { "MULTI", MS_MULTI },
	{ "RESIZE", MS_RESIZE }, { "FIXED", MS_FIXED }, { "PRESSED", MS_PRESSED }, { "CHANGED", MS_CHANGED },
	{ "EDITED", MS_EDITED }, { "ENTERED", MS_ENTERED }, { "SORTED", MS_SORTED }, { "CONTEXT", MS_CONTEXT },
	{ "MENU", MS_MENU }, { "KEY", MS_KEY }, { "RESIZED", MS_RESIZED }, { "CLOSED", MS_CLOSED }, { "TIMEOUT", MS_TIMEOUT },
	{ "DRAGGED", MS_DRAGGED }, { "RELEASED", MS_RELEASED }, { "FILL", FILL_FLAG },
};
static int ctx_gc(lua_State *L)
{
	struct lctx *u = lua_touserdata(L, 1);
	if (u->S) ms_delete(u->S);
	u->S = NULL;
	return 0;
}
static void push_ctx(lua_State *L)      /* the state's context userdata: made the first time */
{
	if (lua_rawgetp(L, LUA_REGISTRYINDEX, &K_CTX) == LUA_TUSERDATA) return;
	lua_pop(L, 1);
	struct lctx *u = lua_newuserdatauv(L, sizeof *u, 0);
	memset(u, 0, sizeof *u);
	lua_createtable(L, 0, 1);
	lua_pushcfunction(L, ctx_gc);
	lua_setfield(L, -2, "__gc");
	lua_setmetatable(L, -2);
	if (!(u->S = ms_new())) luaL_error(L, "mv: %s", ms_error(MS_ENOMEM));
	lua_pushvalue(L, -1);
	lua_rawsetp(L, LUA_REGISTRYINDEX, &K_CTX);
}
/* LMV_SYS's calls (lmv.h) */
static int s_windows(lua_State *L) { lua_pushinteger(L, ms_windows(C(L))); return 1; }
static int s_freeall(lua_State *L) { ms_free_all(C(L)); return 0; }
static int s_errorbox(lua_State *L)
{
	lua_pushinteger(L, ms_error_box(C(L), luaL_checkstring(L, 1), luaL_checkstring(L, 2), luaL_checkstring(L, 3)));
	return 1;
}
static int s_basic(lua_State *L)        /* BASIC's table: the calls by position, its constants; its values from now */
{
	lmv_x(L)->basic = 1;
	luaL_newlibtable(L, FN);
	lua_pushvalue(L, lua_upvalueindex(1));
	luaL_setfuncs(L, FN, 1);
	for (unsigned i = 0; i < sizeof KINDS / sizeof KINDS[0]; i++) {
		lua_pushvalue(L, lua_upvalueindex(1));
		lua_pushinteger(L, KINDS[i].kind);
		lua_pushcclosure(L, l_element, 2);
		lua_setfield(L, -2, KINDS[i].name);
	}
	for (unsigned i = 0; i < sizeof CONSTS / sizeof CONSTS[0]; i++) {
		lua_pushinteger(L, CONSTS[i].v);
		lua_setfield(L, -2, CONSTS[i].name);
	}
	return 1;
}
static const luaL_Reg SYS[] = { { "windows", s_windows }, { "sync", l_sync }, { "freeall", s_freeall },
                                { "errorbox", s_errorbox }, { "basic", s_basic }, { NULL, NULL } };
int luaopen_mv(lua_State *L)
{
	push_ctx(L);                            /* [ctx] */
	luaL_getsubtable(L, LUA_REGISTRYINDEX, LMV_SYS);
	lua_pushvalue(L, -2);
	luaL_setfuncs(L, SYS, 1);
	lua_pop(L, 1);
	if (lua_rawgetp(L, LUA_REGISTRYINDEX, &K_META) == LUA_TTABLE) goto table;   /* again: the state's handles stay */
	lua_pop(L, 1);
	lua_createtable(L, 0, 5);               /* the handles' metatable */
	lua_pushvalue(L, -2);
	lua_pushcclosure(L, l_index, 1);
	lua_setfield(L, -2, "__index");
	lua_pushvalue(L, -2);
	lua_pushcclosure(L, l_newindex, 1);
	lua_setfield(L, -2, "__newindex");
	lua_pushvalue(L, -2);
	lua_pushcclosure(L, l_tostring, 1);
	lua_setfield(L, -2, "__tostring");
	lua_pushliteral(L, "mv");
	lua_setfield(L, -2, "__metatable");
	lua_rawsetp(L, LUA_REGISTRYINDEX, &K_META);
	lua_newtable(L);                        /* handle -> its userdata, while referenced */
	lua_createtable(L, 0, 1);
	lua_pushliteral(L, "v");
	lua_setfield(L, -2, "__mode");
	lua_setmetatable(L, -2);
	lua_rawsetp(L, LUA_REGISTRYINDEX, &K_CACHE);
	lua_pushnil(L);
table:
	lua_pop(L, 1);
	lua_newtable(L);                        /* [ctx, mv]: Lua's (docs/LUA.md, lmvl.c) */
	lmvl_module(L);
	lua_remove(L, -2);
	return 1;
}
