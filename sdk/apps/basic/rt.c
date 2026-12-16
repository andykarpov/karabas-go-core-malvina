/* Malvina OS BASIC: the runtime of the translated programs (docs/BASIC.md 2-7) and their run. Lua's C API; the
 * machine through bsys_* (basic.h). Arrays: tables filled from lo to hi, their bounds in a side table; a missing
 * index (outside) reaches the metatable and is an error. Maps: tables whose missing key gives their default.
 * Errors: a table { code, text, line } (line: BASIC's); Lua's own messages are turned into such tables. */
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "basic.h"

#define T(id, en) basic_text(id, en)
#define NFILES 16
#define ZONE 14                         /* PRINT a, b: the columns */

static char K_ARR, K_MAP, K_BOUNDS, K_DEFS, K_FILES, K_MAPS, K_STATE, K_R;   /* registry keys (their addresses) */

struct bfile { FILE *f; int mode; };    /* mode: 'r' 'w' 'a' 'b'; f NULL: free */
struct state {
	struct bfile files[NFILES + 1];
	int col;                        /* the terminal's column after our PRINTs */
	uint32_t rnd;
	uint32_t t0;
	const char *name;               /* the program's file */
};
static struct state *st(lua_State *L)
{
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_STATE);
	struct state *s = lua_touserdata(L, -1);
	lua_pop(L, 1);
	return s;
}

/* ---------------------------------------------------------------------------------------------------- errors */
/* the BASIC line of the Lua code running at `level` (0: none known) */
static int basic_line(lua_State *L, int level)
{
	lua_Debug ar;
	for (; lua_getstack(L, level, &ar); level++) {
		if (!lua_getinfo(L, "Sl", &ar) || ar.currentline <= 0 || ar.source[0] != '=') continue;
		lua_rawgetp(L, LUA_REGISTRYINDEX, &K_MAPS);
		lua_getfield(L, -1, ar.source);
		int *m = lua_touserdata(L, -1);
		int line = 0;
		if (m && ar.currentline <= m[0]) line = m[ar.currentline];
		lua_pop(L, 2);
		if (line) return line;
	}
	return 0;
}
static int raise_at(lua_State *L, int code, const char *text, int line)
{
	lua_createtable(L, 0, 3);
	lua_pushinteger(L, code);
	lua_setfield(L, -2, "code");
	lua_pushstring(L, text);
	lua_setfield(L, -2, "text");
	lua_pushinteger(L, line);
	lua_setfield(L, -2, "line");
	return lua_error(L);
}
/* an error of the program at the BASIC line now running (a builtin's caller) */
static int fail(lua_State *L, int code, const char *fmt, ...)
{
	char b[200];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(b, sizeof b, fmt, ap);
	va_end(ap);
	return raise_at(L, code, b, basic_line(L, 1));
}
#define E_ARG(L) fail(L, 5, "%s", T(1, "a bad argument"))
#define E_TYPE(L) fail(L, 13, "%s", T(2, "the types do not match"))

/* Lua's name of a variable back to BASIC's: v_top_S -> top$, v__XD0_XB0 -> а */
static void demangle(char *o, size_t n, const char *s)
{
	if (s[0] && s[1] == '_' && (s[0] == 'v' || s[0] == 'f' || s[0] == 'b')) s += 2;
	size_t k = 0;
	while (*s && k + 2 < n) {
		if (s[0] == '_' && s[1] == 'S' && (!s[2] || s[2] == '_')) { o[k++] = '$'; s += 2; continue; }
		if (s[0] == '_' && s[1] == 'X' && isxdigit((unsigned char)s[2]) && isxdigit((unsigned char)s[3])) {
			char h[3] = { s[2], s[3], 0 };
			o[k++] = (char)strtol(h, NULL, 16);
			s += 4;
			continue;
		}
		o[k++] = *s++;
	}
	o[k] = 0;
}

/* the message handler: any error value -> { code, text, line } (an exit stays as it is) */
static int msgh(lua_State *L)
{
	if (lua_istable(L, 1)) {
		lua_getfield(L, 1, "exit");
		int ex = !lua_isnil(L, -1);
		lua_pop(L, 1);
		if (ex) return 1;
		lua_getfield(L, 1, "line");
		if (!lua_tointeger(L, -1)) { lua_pushinteger(L, basic_line(L, 1)); lua_setfield(L, 1, "line"); }
		lua_pop(L, 1);
		return 1;
	}
	const char *m = lua_tostring(L, 1);
	if (!m) m = "?";
	int line = 0;
	/* "=prog:12: text": Lua's position; the line is Lua's */
	if (m[0] != '=' && strchr(m, ':')) {
		const char *c = strchr(m, ':');
		if (c[1] >= '0' && c[1] <= '9') {
			char src[64];
			size_t n = (size_t)(c - m);
			if (n < sizeof src - 1) {
				src[0] = '=';
				memcpy(src + 1, m, n);
				src[n + 1] = 0;
				int ll = atoi(c + 1);
				lua_rawgetp(L, LUA_REGISTRYINDEX, &K_MAPS);
				lua_getfield(L, -1, src);
				int *mp = lua_touserdata(L, -1);
				if (mp && ll > 0 && ll <= mp[0]) line = mp[ll];
				lua_pop(L, 2);
				const char *e = strchr(c + 1, ':');
				if (e) { m = e + 1; while (*m == ' ') m++; }
			}
		}
	}
	if (!line) line = basic_line(L, 1);
	int code = 51;
	char text[200];
	char nm[64] = "";
	const char *q;
	if ((q = strstr(m, "(local '")) || (q = strstr(m, "(global '")) || (q = strstr(m, "(upvalue '")) || (q = strstr(m, "(field '"))) {
		const char *a = strchr(q, '\'') + 1, *b = strchr(a, '\'');
		char raw[64];
		size_t n = b ? (size_t)(b - a) : 0;
		if (n >= sizeof raw) n = sizeof raw - 1;
		memcpy(raw, a, n);
		raw[n] = 0;
		demangle(nm, sizeof nm, raw);
	}
	if ((code = bas_ui_message(m, text, sizeof text)) != 0) ;   /* the windows' (os/script) */
	else if (code = 51, strstr(m, "attempt to perform arithmetic") || strstr(m, "attempt to compare") || strstr(m, "attempt to concatenate")
	    || strstr(m, "attempt to get length")) {
		code = 13;
		snprintf(text, sizeof text, "%s", T(2, "the types do not match"));
	} else if (strstr(m, "attempt to index") || strstr(m, "attempt to call")) {
		code = 13;
		if (nm[0]) snprintf(text, sizeof text, T(3, "%s is not an array, a map or an element"), nm);
		else snprintf(text, sizeof text, "%s", T(2, "the types do not match"));
	} else if (strstr(m, "divide by zero") || strstr(m, "'n//0'") || strstr(m, "'n%0'")) {
		code = 11;
		snprintf(text, sizeof text, "%s", T(4, "division by zero"));
	} else if (strstr(m, "stack overflow") || strstr(m, "C stack overflow")) {
		code = 28;
		snprintf(text, sizeof text, "%s", T(5, "the calls are nested too deep"));
	} else if (strstr(m, "not enough memory")) {
		code = 7;
		snprintf(text, sizeof text, "%s", T(6, "out of memory"));
	} else if (strstr(m, "'for' step is zero")) {
		code = 5;
		snprintf(text, sizeof text, "%s", T(7, "STEP 0 in FOR"));
	} else if (strstr(m, "'for'")) {
		code = 13;
		snprintf(text, sizeof text, "%s", T(8, "FOR needs numbers"));
	} else if (strstr(m, "no integer representation")) {
		code = 6;
		snprintf(text, sizeof text, "%s", T(9, "the number does not fit in 32 bits"));
	} else if (strstr(m, "index is NaN") || strstr(m, "index is nil")) {
		code = 5;
		snprintf(text, sizeof text, "%s", T(10, "a bad key"));
	} else snprintf(text, sizeof text, "%s", m);
	lua_settop(L, 0);
	lua_createtable(L, 0, 3);
	lua_pushinteger(L, code);
	lua_setfield(L, -2, "code");
	lua_pushstring(L, text);
	lua_setfield(L, -2, "text");
	lua_pushinteger(L, line);
	lua_setfield(L, -2, "line");
	return 1;
}

/* ------------------------------------------------------------------------------------------------- values */
static int is_arr(lua_State *L, int i)
{
	if (!lua_getmetatable(L, i)) return 0;
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_ARR);
	int r = lua_rawequal(L, -1, -2);
	lua_pop(L, 2);
	return r;
}
static int is_map(lua_State *L, int i)
{
	if (!lua_getmetatable(L, i)) return 0;
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_MAP);
	int r = lua_rawequal(L, -1, -2);
	lua_pop(L, 2);
	return r;
}
static int bounds(lua_State *L, int i, lua_Integer *lo, lua_Integer *hi)
{
	i = lua_absindex(L, i);
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_BOUNDS);
	lua_pushvalue(L, i);
	lua_rawget(L, -2);
	int ok = lua_istable(L, -1);
	if (ok) {
		lua_rawgeti(L, -1, 1); *lo = lua_tointeger(L, -1);
		lua_rawgeti(L, -2, 2); *hi = lua_tointeger(L, -1);
		lua_pop(L, 2);
	}
	lua_pop(L, 2);
	return ok;
}

/* numbers, booleans and strings as BASIC shows them */
static const char *fmt_num(lua_State *L, int i, char *b, size_t n)
{
	if (lua_isinteger(L, i)) snprintf(b, n, LUA_INTEGER_FMT, (LUAI_UACINT)lua_tointeger(L, i));
	else {
		double d = (double)lua_tonumber(L, i);
		if (isnan(d)) snprintf(b, n, "nan");
		else if (isinf(d)) snprintf(b, n, d < 0 ? "-inf" : "inf");
		else {
			snprintf(b, n, "%.14g", d);
			if (!strcmp(b, "-0")) snprintf(b, n, "0");
		}
	}
	return b;
}
static const char *show(lua_State *L, int i, char *b, size_t n, size_t *len)
{
	switch (lua_type(L, i)) {
	case LUA_TSTRING: return lua_tolstring(L, i, len);
	case LUA_TNUMBER: fmt_num(L, i, b, n); break;
	case LUA_TBOOLEAN: snprintf(b, n, "%s", lua_toboolean(L, i) ? "TRUE" : "FALSE"); break;
	default: E_TYPE(L);
	}
	*len = strlen(b);
	return b;
}

static int utf8_chars(const char *s, size_t n)
{
	int c = 0;
	for (size_t i = 0; i < n; i++) if (((unsigned char)s[i] & 0xC0) != 0x80) c++;
	return c;
}
/* the byte offset of character k (0..) of s, n at the end */
static size_t utf8_off(const char *s, size_t n, lua_Integer k)
{
	size_t i = 0;
	if (k <= 0) return 0;
	while (i < n) {
		if (((unsigned char)s[i] & 0xC0) != 0x80) { if (k == 0) return i; k--; }
		i++;
	}
	return n;
}

/* --------------------------------------------------------------------------------------------- operators */
static int r_t(lua_State *L)                    /* the truth of a value */
{
	int r;
	switch (lua_type(L, 1)) {
	case LUA_TNIL: r = 0; break;
	case LUA_TBOOLEAN: r = lua_toboolean(L, 1); break;
	case LUA_TNUMBER: r = lua_tonumber(L, 1) != 0; break;
	case LUA_TSTRING: r = lua_rawlen(L, 1) != 0; break;
	default: r = 1;
	}
	lua_pushboolean(L, r);
	return 1;
}
static int r_cat(lua_State *L)
{
	luaL_Buffer b;
	int n = lua_gettop(L);
	luaL_buffinit(L, &b);
	for (int i = 1; i <= n; i++) {
		char s[40];
		size_t len;
		const char *p = show(L, i, s, sizeof s, &len);
		luaL_addlstring(&b, p, len);
	}
	luaL_pushresult(&b);
	return 1;
}
static int str_add(lua_State *L)                /* "a" + "b": text; a string with a number: an error */
{
	if (lua_type(L, 1) == LUA_TSTRING && lua_type(L, 2) == LUA_TSTRING) { lua_concat(L, 2); return 1; }
	return E_TYPE(L);
}
static int str_arith(lua_State *L) { return E_TYPE(L); }

/* ------------------------------------------------------------------------------------------ the terminal */
static void out(lua_State *L, FILE *f, const char *s, size_t n)
{
	fwrite(s, 1, n, f);
	if (f == stdout) {
		struct state *S = st(L);
		for (size_t i = 0; i < n; i++) {
			if (s[i] == '\n' || s[i] == '\r') S->col = 0;
			else if (((unsigned char)s[i] & 0xC0) != 0x80) S->col++;
		}
	}
}
static void print_items(lua_State *L, FILE *f, int col0, const char *pat, int first)
{
	int n = lua_gettop(L) - first + 1;
	int col = col0;
	for (int i = 0; i < n; i++) {
		char s[40];
		size_t len;
		const char *p = show(L, first + i, s, sizeof s, &len);
		out(L, f, p, len);
		col += utf8_chars(p, len);
		if (pat[i] == ',') {
			int to = (col / ZONE + 1) * ZONE;
			while (col < to) { out(L, f, " ", 1); col++; }
		}
		if (!pat[i]) break;
	}
	if (strchr(pat, 'n')) out(L, f, "\n", 1);
}
static int r_pr(lua_State *L)
{
	const char *pat = luaL_checkstring(L, 1);
	print_items(L, stdout, st(L)->col, pat, 2);
	fflush(stdout);
	return 0;
}

/* --------------------------------------------------------------------------------------------- files */
static struct bfile *file_of(lua_State *L, int i, int must_open)
{
	lua_Integer n = lua_tointeger(L, i);
	if (!lua_isnumber(L, i) || n < 1 || n > NFILES) { fail(L, 52, "%s", T(11, "a bad file number")); return NULL; }
	struct bfile *f = &st(L)->files[n];
	if (must_open && !f->f) fail(L, 52, T(12, "file #%d is not open"), (int)n);
	return f;
}
static int r_fpr(lua_State *L)
{
	struct bfile *f = file_of(L, 1, 1);
	if (f->mode == 'r') return fail(L, 54, "%s", T(13, "the file is open for reading"));
	const char *pat = luaL_checkstring(L, 2);
	print_items(L, f->f, 0, pat, 3);
	return 0;
}
static int r_fopen(lua_State *L)
{
	const char *path = luaL_checkstring(L, 1);
	const char *mode = luaL_checkstring(L, 2);
	struct bfile *f = file_of(L, 3, 0);
	if (f->f) return fail(L, 55, T(14, "file #%d is open already"), (int)lua_tointeger(L, 3));
	const char *m = mode[0] == 'r' ? "r" : mode[0] == 'w' ? "w" : mode[0] == 'a' ? "a" : "r+";
	FILE *h = fopen(path, m);
	if (!h && mode[0] == 'b') h = fopen(path, "w+");
	if (!h) {
		int isdir;
		long size;
		if (mode[0] == 'r' && bsys_stat(path, &isdir, &size) < 0) return fail(L, 53, T(15, "no file \"%s\""), path);
		return fail(L, 75, T(16, "cannot open \"%s\""), path);
	}
	f->f = h;
	f->mode = mode[0];
	return 0;
}
static int r_fclose(lua_State *L)
{
	struct state *S = st(L);
	int n = lua_gettop(L);
	if (!n) {
		for (int i = 1; i <= NFILES; i++) if (S->files[i].f) { fclose(S->files[i].f); S->files[i].f = NULL; }
	bas_ui_end(L);                               /* its windows closed */
		return 0;
	}
	for (int i = 1; i <= n; i++) {
		struct bfile *f = file_of(L, i, 0);
		if (f->f) { fclose(f->f); f->f = NULL; }
	}
	return 0;
}
static int r_freefile(lua_State *L)
{
	struct state *S = st(L);
	for (int i = 1; i <= NFILES; i++) if (!S->files[i].f) { lua_pushinteger(L, i); return 1; }
	return fail(L, 67, "%s", T(17, "too many files open"));
}
static int r_eof(lua_State *L)
{
	struct bfile *f = file_of(L, 1, 1);
	int c = getc(f->f);
	if (c != EOF) ungetc(c, f->f);
	lua_pushboolean(L, c == EOF);
	return 1;
}
/* a line of a file / the terminal without its end; 0 at the end of the input */
/* Ctrl+C: an error that TRY does not catch, its line the running one */
static int break_error(lua_State *L)
{
	lua_createtable(L, 0, 2);
	lua_pushinteger(L, -2);
	lua_setfield(L, -2, "exit");
	lua_pushinteger(L, basic_line(L, 0));
	lua_setfield(L, -2, "line");
	return lua_error(L);
}
static int read_line(lua_State *L, FILE *f)
{
	luaL_Buffer b;
	luaL_buffinit(L, &b);
	int c, any = 0;
	while ((c = getc(f)) != EOF) {
		any = 1;
		if (c == '\n') break;
		if (c != '\r') luaL_addchar(&b, (char)c);
	}
	if (c == EOF && ferror(f)) {                /* a read cut by Ctrl+C (EINTR) */
		clearerr(f);
		if (bsys_break()) break_error(L);
	}
	luaL_pushresult(&b);
	return any;
}
/* a number from a text: VAL's rules (leading spaces, the longest number at the start, else 0) */
static void push_val(lua_State *L, const char *s, int *ok)
{
	while (*s == ' ' || *s == '\t') s++;
	char *e;
	if (s[0] == '&' && (s[1] == 'h' || s[1] == 'H' || s[1] == 'b' || s[1] == 'B')) {
		unsigned long v = strtoul(s + 2, &e, (s[1] | 32) == 'h' ? 16 : 2);
		if (ok) *ok = e > s + 2 && !*e;
		lua_pushinteger(L, (lua_Integer)(int32_t)(uint32_t)v);
		return;
	}
	double d = strtod(s, &e);
	if (e == s) { if (ok) *ok = 0; lua_pushinteger(L, 0); return; }
	const char *q = e;
	while (*q == ' ' || *q == '\t') q++;
	if (ok) *ok = !*q;
	int isint = 1;
	for (const char *p = s; p < e; p++) if (*p == '.' || *p == 'e' || *p == 'E' || *p == 'n' || *p == 'N' || *p == 'i' || *p == 'I') isint = 0;
	if (isint && d >= -2147483648.0 && d <= 2147483647.0) lua_pushinteger(L, (lua_Integer)d);
	else lua_pushnumber(L, d);
}
/* the fields of a line for kinds[from..] ('n' a number: up to a comma, a blank or the end; 's' a text: up to a
 * comma or the end, "…" quoted): pushed; the kinds done. *bad: a number field is not a number */
static int fields(lua_State *L, const char *p, const char *kinds, int from, int *bad)
{
	int i = from;
	*bad = 0;
	while (kinds[i]) {
		while (*p == ' ' || *p == '\t') p++;
		if (!*p) break;
		const char *a = p, *z;
		if (kinds[i] == 's') {
			if (*p == '"') {
				a = ++p;
				while (*p && *p != '"') p++;
				z = p;
				if (*p) p++;
				while (*p && *p != ',') p++;
			} else {
				while (*p && *p != ',') p++;
				z = p;
				while (z > a && (z[-1] == ' ' || z[-1] == '\t')) z--;
			}
			lua_pushlstring(L, a, (size_t)(z - a));
		} else {
			while (*p && *p != ',' && *p != ' ' && *p != '\t') p++;
			char b[64];
			size_t k = (size_t)(p - a) < sizeof b - 1 ? (size_t)(p - a) : sizeof b - 1;
			memcpy(b, a, k);
			b[k] = 0;
			int ok;
			push_val(L, b, &ok);
			if (!ok) { lua_pop(L, 1); *bad = 1; return i; }
		}
		i++;
		while (*p == ' ' || *p == '\t') p++;
		if (*p == ',') p++;
	}
	return i;
}
static int r_inp(lua_State *L)
{
	const char *prompt = lua_tostring(L, 1);
	int semi = lua_toboolean(L, 2);
	const char *kinds = luaL_checkstring(L, 3);
	bsys_cooked();                          /* after INKEY$: the line with its echo */
	for (;;) {
		if (prompt) out(L, stdout, prompt, strlen(prompt));
		if (semi || !prompt) out(L, stdout, "? ", 2);
		fflush(stdout);
		if (!read_line(L, stdin)) return fail(L, 62, "%s", T(18, "the input has ended"));
		st(L)->col = 0;
		int top = lua_gettop(L), bad, n = (int)strlen(kinds);
		int k = fields(L, lua_tostring(L, top), kinds, 0, &bad);
		for (; !bad && k < n; k++) {           /* fields missing: texts empty, a number is wanted */
			if (kinds[k] == 'n') bad = 1;
			else lua_pushliteral(L, "");
		}
		if (!bad) return n;
		lua_settop(L, 3);
		const char *m = T(19, "A number is needed");
		out(L, stdout, m, strlen(m));
		out(L, stdout, "\n", 1);
	}
}
static int r_linp(lua_State *L)
{
	const char *prompt = lua_tostring(L, 1);
	bsys_cooked();
	if (prompt) { out(L, stdout, prompt, strlen(prompt)); fflush(stdout); }
	if (!read_line(L, stdin)) return fail(L, 62, "%s", T(18, "the input has ended"));
	st(L)->col = 0;
	return 1;
}
static int r_finp(lua_State *L)
{
	struct bfile *f = file_of(L, 1, 1);
	const char *kinds = luaL_checkstring(L, 2);
	int n = (int)strlen(kinds), k = 0;
	while (k < n) {                             /* the fields may go on in the next lines */
		if (!read_line(L, f->f)) return fail(L, 62, "%s", T(20, "past the end of the file"));
		int li = lua_gettop(L), bad;
		int k2 = fields(L, lua_tostring(L, li), kinds, k, &bad);
		lua_remove(L, li);                      /* the line; its values stay above the earlier ones */
		if (bad) return fail(L, 13, "%s", T(21, "a number expected in the file"));
		k = k2;
	}
	return n;
}
static int r_flinp(lua_State *L)
{
	struct bfile *f = file_of(L, 1, 1);
	if (!read_line(L, f->f)) return fail(L, 62, "%s", T(20, "past the end of the file"));
	return 1;
}

/* ----------------------------------------------------------------------------------- arrays and maps */
static int arr_index(lua_State *L)
{
	if (lua_type(L, 2) == LUA_TSTRING) return fail(L, 9, T(22, "an array has no field \"%s\""), lua_tostring(L, 2));
	char b[40];
	size_t len;
	lua_settop(L, 2);
	if (lua_type(L, 2) == LUA_TNUMBER) show(L, 2, b, sizeof b, &len); else snprintf(b, sizeof b, "?");
	return fail(L, 9, T(23, "the index %s is outside the array"), b);
}
static int map_index(lua_State *L)
{
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_DEFS);
	lua_pushvalue(L, 1);
	lua_rawget(L, -2);
	return 1;
}
static void set_bounds(lua_State *L, int t, lua_Integer lo, lua_Integer hi)
{
	t = lua_absindex(L, t);
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_BOUNDS);
	lua_pushvalue(L, t);
	lua_createtable(L, 2, 0);
	lua_pushinteger(L, lo); lua_rawseti(L, -2, 1);
	lua_pushinteger(L, hi); lua_rawseti(L, -2, 2);
	lua_rawset(L, -3);
	lua_pop(L, 1);
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_ARR);
	lua_setmetatable(L, t);
}
/* a new array lo..hi of the dimensions from argument `d` (pairs lo, hi), filled with the value at `init` */
static void new_array(lua_State *L, int init, int d, int nd)
{
	lua_Integer lo = luaL_checkinteger(L, d), hi = luaL_checkinteger(L, d + 1);
	if (hi < lo - 1 || hi - lo > 4000000) { fail(L, 9, T(24, "bad bounds %d TO %d"), (int)lo, (int)hi); return; }
	lua_createtable(L, (int)(hi - lo + 1 > 0 ? hi - lo + 1 : 0), 0);
	for (lua_Integer i = lo; i <= hi; i++) {
		if (nd > 1) new_array(L, init, d + 2, nd - 1);
		else lua_pushvalue(L, init);
		lua_rawseti(L, -2, i);
	}
	set_bounds(L, -1, lo, hi);
}
static int r_dim(lua_State *L)
{
	int n = lua_gettop(L);
	if (n < 3 || (n - 1) % 2) return E_ARG(L);
	new_array(L, 1, 2, (n - 1) / 2);
	return 1;
}
static int r_redim(lua_State *L)            /* old, preserve, init, bounds... */
{
	int n = lua_gettop(L);
	int keep = lua_toboolean(L, 2) && lua_istable(L, 1) && is_arr(L, 1);
	new_array(L, 3, 4, (n - 3) / 2);
	if (keep && (n - 3) / 2 == 1) {         /* PRESERVE: the elements of the old in the new bounds */
		lua_Integer lo, hi, nlo = lua_tointeger(L, 4), nhi = lua_tointeger(L, 5);
		if (bounds(L, 1, &lo, &hi))
			for (lua_Integer i = lo > nlo ? lo : nlo; i <= (hi < nhi ? hi : nhi); i++) {
				lua_rawgeti(L, 1, i);
				lua_rawseti(L, -2, i);
			}
	}
	return 1;
}
static int r_map(lua_State *L)
{
	lua_newtable(L);
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_DEFS);
	lua_pushvalue(L, -2);
	if (lua_gettop(L) >= 4 && !lua_isnone(L, 1)) lua_pushvalue(L, 1); else lua_pushinteger(L, 0);
	lua_rawset(L, -3);
	lua_pop(L, 1);
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_MAP);
	lua_setmetatable(L, -2);
	return 1;
}
static int arr_next(lua_State *L)               /* FOR EACH over an array: (index, value) up to hi */
{
	lua_Integer i = lua_tointeger(L, 2) + 1, hi = lua_tointeger(L, lua_upvalueindex(1));
	if (i > hi) return 0;
	lua_pushinteger(L, i);
	lua_rawgeti(L, 1, i);
	return 2;
}
static int map_next(lua_State *L)               /* over a map: (key, key) */
{
	lua_settop(L, 2);
	if (!lua_next(L, 1)) return 0;
	lua_pop(L, 1);
	lua_pushvalue(L, -1);
	return 2;
}
static int r_each(lua_State *L)
{
	lua_Integer lo, hi;
	if (lua_istable(L, 1) && is_arr(L, 1) && bounds(L, 1, &lo, &hi)) {
		lua_pushinteger(L, hi);
		lua_pushcclosure(L, arr_next, 1);
		lua_pushvalue(L, 1);
		lua_pushinteger(L, lo - 1);
		return 3;
	}
	if (lua_istable(L, 1)) {
		lua_pushcfunction(L, map_next);
		lua_pushvalue(L, 1);
		lua_pushnil(L);
		return 3;
	}
	return fail(L, 13, "%s", T(25, "FOR EACH needs an array or a map"));
}
static int r_len(lua_State *L)
{
	if (lua_type(L, 1) == LUA_TSTRING) {
		size_t n;
		const char *s = lua_tolstring(L, 1, &n);
		lua_pushinteger(L, utf8_chars(s, n));
		return 1;
	}
	if (lua_istable(L, 1)) {
		lua_Integer lo, hi;
		if (is_arr(L, 1) && bounds(L, 1, &lo, &hi)) { lua_pushinteger(L, hi - lo + 1); return 1; }
		lua_Integer c = 0;
		lua_pushnil(L);
		while (lua_next(L, 1)) { c++; lua_pop(L, 1); }
		lua_pushinteger(L, c);
		return 1;
	}
	if (lua_type(L, 1) == LUA_TNUMBER) {        /* LEN(5): the length of its text */
		char b[40];
		size_t n;
		show(L, 1, b, sizeof b, &n);
		lua_pushinteger(L, (lua_Integer)n);
		return 1;
	}
	return E_TYPE(L);
}
static int bound(lua_State *L, int upper)
{
	if (!lua_istable(L, 1) || !is_arr(L, 1)) return fail(L, 13, "%s", T(26, "not an array"));
	lua_Integer d = luaL_optinteger(L, 2, 1), lo, hi;
	lua_pushvalue(L, 1);
	for (lua_Integer k = 1; k < d; k++) {
		if (!bounds(L, -1, &lo, &hi) || hi < lo) return E_ARG(L);
		lua_rawgeti(L, -1, lo);
		if (!lua_istable(L, -1) || !is_arr(L, -1)) return E_ARG(L);
	}
	if (d < 1 || !bounds(L, -1, &lo, &hi)) return E_ARG(L);
	lua_pushinteger(L, upper ? hi : lo);
	return 1;
}
static int r_lbound(lua_State *L) { return bound(L, 0); }
static int r_ubound(lua_State *L) { return bound(L, 1); }

/* the keys of a map in order: numbers first (up), then strings (bytes) */
static int key_cmp(lua_State *L, int a, int b)
{
	int ta = lua_type(L, a), tb = lua_type(L, b);
	if (ta != tb) return ta == LUA_TNUMBER ? -1 : 1;
	if (ta == LUA_TNUMBER) return lua_compare(L, a, b, LUA_OPLT) ? -1 : lua_compare(L, b, a, LUA_OPLT) ? 1 : 0;
	if (ta == LUA_TSTRING) return strcmp(lua_tostring(L, a), lua_tostring(L, b));
	return 0;
}
/* sort the array at index t (1-based Lua sequence 1..n in a work table) by cmp of the values or of map[value] */
static int g_desc, g_by;                       /* for the comparisons below (one sort at a time) */
static int g_map;
static int val_cmp(lua_State *L, int a, int b)
{
	int ta = lua_type(L, a), tb = lua_type(L, b);
	if (ta != tb || (ta != LUA_TNUMBER && ta != LUA_TSTRING)) { E_TYPE(L); return 0; }
	return key_cmp(L, a, b);
}
static void msort(lua_State *L, int w, lua_Integer n)   /* insertion merge: stable, small arrays */
{
	/* a bottom-up merge sort over w[1..n] using a second table */
	lua_createtable(L, (int)n, 0);
	int tmp = lua_gettop(L);
	for (lua_Integer width = 1; width < n; width *= 2) {
		for (lua_Integer i = 1; i <= n; i += 2 * width) {
			lua_Integer m = i + width, e = i + 2 * width;
			if (m > n + 1) m = n + 1;
			if (e > n + 1) e = n + 1;
			lua_Integer a = i, b = m, k = i;
			while (a < m || b < e) {
				int take_a;
				if (a >= m) take_a = 0;
				else if (b >= e) take_a = 1;
				else {
					lua_rawgeti(L, w, a);
					lua_rawgeti(L, w, b);
					if (g_by) {                 /* by the map's values */
						lua_pushvalue(L, -2); lua_gettable(L, g_map);
						lua_pushvalue(L, -2); lua_gettable(L, g_map);
						int c = val_cmp(L, -2, -1);
						if (!c) c = key_cmp(L, -4, -3);
						else if (g_desc) c = -c;
						take_a = c <= 0;
						lua_pop(L, 4);
					} else {
						int c = val_cmp(L, -2, -1);
						if (g_desc) c = -c;
						take_a = c <= 0;
						lua_pop(L, 2);
					}
				}
				lua_rawgeti(L, w, take_a ? a++ : b++);
				lua_rawseti(L, tmp, k++);
			}
		}
		for (lua_Integer i = 1; i <= n; i++) { lua_rawgeti(L, tmp, i); lua_rawseti(L, w, i); }
	}
	lua_pop(L, 1);
}
static int keys_of(lua_State *L, int by_value)
{
	if (!lua_istable(L, 1) || is_arr(L, 1)) return fail(L, 13, "%s", T(27, "not a map"));
	g_desc = !strcmp(luaL_optstring(L, 2, "asc"), "desc");
	lua_newtable(L);
	int w = lua_gettop(L);
	lua_Integer n = 0;
	lua_pushnil(L);
	while (lua_next(L, 1)) { lua_pop(L, 1); lua_pushvalue(L, -1); lua_rawseti(L, w, ++n); }
	g_by = 0;
	if (!by_value) {                            /* by the keys: numbers first */
		int d = g_desc;
		g_desc = 0;
		for (lua_Integer i = 2; i <= n; i++)  /* keys of mixed kinds: insertion sort with key_cmp */
			for (lua_Integer j = i; j > 1; j--) {
				lua_rawgeti(L, w, j - 1);
				lua_rawgeti(L, w, j);
				int c = key_cmp(L, -2, -1);
				if (c <= 0) { lua_pop(L, 2); break; }
				lua_rawseti(L, w, j - 1);
				lua_rawseti(L, w, j);
			}
		g_desc = d;
	} else {
		g_by = 1;
		g_map = 1;
		msort(L, w, n);
		g_by = 0;
	}
	lua_createtable(L, (int)n, 0);
	for (lua_Integer i = 1; i <= n; i++) { lua_rawgeti(L, w, i); lua_rawseti(L, -2, i - 1); }
	set_bounds(L, -1, 0, n - 1);
	return 1;
}
static int r_keys(lua_State *L) { return keys_of(L, 0); }
static int r_sortkeys(lua_State *L) { return keys_of(L, 1); }
static int r_haskey(lua_State *L)
{
	if (!lua_istable(L, 1)) return fail(L, 13, "%s", T(27, "not a map"));
	lua_settop(L, 2);
	lua_rawget(L, 1);
	lua_pushboolean(L, !lua_isnil(L, -1));
	return 1;
}
static int r_remove(lua_State *L)
{
	if (!lua_istable(L, 1) || is_arr(L, 1)) return fail(L, 13, "%s", T(27, "not a map"));
	lua_settop(L, 2);
	lua_pushnil(L);
	lua_rawset(L, 1);
	return 0;
}
static int r_sort(lua_State *L)
{
	lua_Integer lo, hi;
	if (!lua_istable(L, 1) || !is_arr(L, 1) || !bounds(L, 1, &lo, &hi)) return fail(L, 13, "%s", T(26, "not an array"));
	g_desc = !strcmp(luaL_optstring(L, 2, "asc"), "desc");
	g_by = 0;
	lua_newtable(L);
	int w = lua_gettop(L);
	for (lua_Integer i = lo; i <= hi; i++) { lua_rawgeti(L, 1, i); lua_rawseti(L, w, i - lo + 1); }
	msort(L, w, hi - lo + 1);
	for (lua_Integer i = lo; i <= hi; i++) { lua_rawgeti(L, w, i - lo + 1); lua_rawseti(L, 1, i); }
	return 0;
}
static void copy_of(lua_State *L, int i)
{
	i = lua_absindex(L, i);
	lua_Integer lo, hi;
	if (is_arr(L, i) && bounds(L, i, &lo, &hi)) {
		lua_createtable(L, (int)(hi - lo + 1), 0);
		for (lua_Integer k = lo; k <= hi; k++) {
			lua_rawgeti(L, i, k);
			if (lua_istable(L, -1) && is_arr(L, -1)) { copy_of(L, -1); lua_remove(L, -2); }
			lua_rawseti(L, -2, k);
		}
		set_bounds(L, -1, lo, hi);
		return;
	}
	lua_newtable(L);
	lua_pushnil(L);
	while (lua_next(L, i)) { lua_pushvalue(L, -2); lua_insert(L, -2); lua_rawset(L, -4); }
	if (is_map(L, i)) {
		lua_rawgetp(L, LUA_REGISTRYINDEX, &K_DEFS);
		lua_pushvalue(L, -2);
		lua_pushvalue(L, i);
		lua_rawget(L, -3);
		lua_rawset(L, -3);
		lua_pop(L, 1);
		lua_rawgetp(L, LUA_REGISTRYINDEX, &K_MAP);
		lua_setmetatable(L, -2);
	}
}
static int r_copy(lua_State *L)
{
	if (!lua_istable(L, 1)) { lua_settop(L, 1); return 1; }
	copy_of(L, 1);
	return 1;
}

/* ---------------------------------------------------------------------------------------------- strings */
static const char *sarg(lua_State *L, int i, size_t *n)
{
	if (lua_type(L, i) != LUA_TSTRING) { E_TYPE(L); return NULL; }
	return lua_tolstring(L, i, n);
}
static lua_Integer iarg(lua_State *L, int i)
{
	if (lua_type(L, i) != LUA_TNUMBER) { E_TYPE(L); return 0; }
	lua_Integer v;
	if (lua_isinteger(L, i)) return lua_tointeger(L, i);
	double d = (double)lua_tonumber(L, i);
	if (d != d || d < -2147483648.0 || d > 2147483647.0) { fail(L, 6, "%s", T(9, "the number does not fit in 32 bits")); return 0; }
	v = (lua_Integer)floor(d + 0.5);
	return v;
}
static double narg(lua_State *L, int i)
{
	if (lua_type(L, i) != LUA_TNUMBER) { E_TYPE(L); return 0; }
	return (double)lua_tonumber(L, i);
}
static int r_left(lua_State *L)
{
	size_t n;
	const char *s = sarg(L, 1, &n);
	lua_Integer k = iarg(L, 2);
	if (k < 0) return E_ARG(L);
	lua_pushlstring(L, s, utf8_off(s, n, k));
	return 1;
}
static int r_right(lua_State *L)
{
	size_t n;
	const char *s = sarg(L, 1, &n);
	lua_Integer k = iarg(L, 2), c = utf8_chars(s, n);
	if (k < 0) return E_ARG(L);
	size_t o = k >= c ? 0 : utf8_off(s, n, c - k);
	lua_pushlstring(L, s + o, n - o);
	return 1;
}
static int r_mid(lua_State *L)
{
	size_t n;
	const char *s = sarg(L, 1, &n);
	lua_Integer a = iarg(L, 2);
	if (a < 1) return E_ARG(L);
	size_t o = utf8_off(s, n, a - 1), e = n;
	if (!lua_isnoneornil(L, 3)) {
		lua_Integer k = iarg(L, 3);
		if (k < 0) return E_ARG(L);
		e = o + utf8_off(s + o, n - o, k);
	}
	lua_pushlstring(L, s + o, e - o);
	return 1;
}
static int r_instr(lua_State *L)
{
	int base = 1;
	lua_Integer from = 1;
	if (lua_type(L, 1) == LUA_TNUMBER) { from = iarg(L, 1); base = 2; if (from < 1) return E_ARG(L); }
	size_t n, m;
	const char *s = sarg(L, base, &n), *w = sarg(L, base + 1, &m);
	size_t o = utf8_off(s, n, from - 1);
	const char *f = NULL;
	for (size_t i = o; i + m <= n; i++) if (!memcmp(s + i, w, m)) { f = s + i; break; }
	lua_pushinteger(L, f ? utf8_chars(s, (size_t)(f - s)) + 1 : 0);
	return 1;
}
static int r_case(lua_State *L, int up)
{
	size_t n;
	const char *s = sarg(L, 1, &n);
	luaL_Buffer b;
	char *o = luaL_buffinitsize(L, &b, n);
	for (size_t i = 0; i < n; i++) {
		unsigned char c = (unsigned char)s[i];
		if (c < 0x80) { o[i] = (char)(up ? toupper(c) : tolower(c)); continue; }
		o[i] = (char)c;
		if (i + 1 >= n) continue;
		unsigned char d = (unsigned char)s[i + 1];
		unsigned a = c, z = d;
		if (up) {                               /* а-п D0 B0-BF -> D0 90-9F; р-я D1 80-8F -> D0 A0-AF; ё D1 91 -> D0 81 */
			if (c == 0xD0 && d >= 0xB0) { z = d - 0x20; }
			else if (c == 0xD1 && d <= 0x8F && d >= 0x80) { a = 0xD0; z = d + 0x20; }
			else if (c == 0xD1 && d == 0x91) { a = 0xD0; z = 0x81; }
		} else {
			if (c == 0xD0 && d >= 0x90 && d <= 0x9F) z = d + 0x20;
			else if (c == 0xD0 && d >= 0xA0 && d <= 0xAF) { a = 0xD1; z = d - 0x20; }
			else if (c == 0xD0 && d == 0x81) { a = 0xD1; z = 0x91; }
		}
		o[i] = (char)a;
		o[i + 1] = (char)z;
		i++;
	}
	luaL_pushresultsize(&b, n);
	return 1;
}
static int r_ucase(lua_State *L) { return r_case(L, 1); }
static int r_lcase(lua_State *L) { return r_case(L, 0); }
static int r_trim_(lua_State *L, int l, int r)
{
	size_t n;
	const char *s = sarg(L, 1, &n);
	size_t a = 0, e = n;
	if (l) while (a < e && (s[a] == ' ' || s[a] == '\t')) a++;
	if (r) while (e > a && (s[e - 1] == ' ' || s[e - 1] == '\t')) e--;
	lua_pushlstring(L, s + a, e - a);
	return 1;
}
static int r_trim(lua_State *L) { return r_trim_(L, 1, 1); }
static int r_ltrim(lua_State *L) { return r_trim_(L, 1, 0); }
static int r_rtrim(lua_State *L) { return r_trim_(L, 0, 1); }
static void push_rep(lua_State *L, const char *s, size_t n, lua_Integer k)
{
	if (k < 0) { E_ARG(L); return; }
	if ((size_t)k * n > 1000000) { fail(L, 7, "%s", T(6, "out of memory")); return; }
	luaL_Buffer b;
	luaL_buffinit(L, &b);
	for (lua_Integer i = 0; i < k; i++) luaL_addlstring(&b, s, n);
	luaL_pushresult(&b);
}
static int r_space(lua_State *L) { push_rep(L, " ", 1, iarg(L, 1)); return 1; }
static void utf8_enc(lua_State *L, lua_Integer c)
{
	char b[4];
	int n;
	if (c < 0 || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) { E_ARG(L); return; }
	if (c < 0x80) { b[0] = (char)c; n = 1; }
	else if (c < 0x800) { b[0] = (char)(0xC0 | c >> 6); b[1] = (char)(0x80 | (c & 63)); n = 2; }
	else if (c < 0x10000) { b[0] = (char)(0xE0 | c >> 12); b[1] = (char)(0x80 | (c >> 6 & 63)); b[2] = (char)(0x80 | (c & 63)); n = 3; }
	else { b[0] = (char)(0xF0 | c >> 18); b[1] = (char)(0x80 | (c >> 12 & 63)); b[2] = (char)(0x80 | (c >> 6 & 63)); b[3] = (char)(0x80 | (c & 63)); n = 4; }
	lua_pushlstring(L, b, (size_t)n);
}
static int r_string(lua_State *L)
{
	lua_Integer k = iarg(L, 1);
	if (lua_type(L, 2) == LUA_TNUMBER) { utf8_enc(L, iarg(L, 2)); lua_replace(L, 2); }
	size_t n;
	const char *s = sarg(L, 2, &n);
	if (!n) return E_ARG(L);
	push_rep(L, s, utf8_off(s, n, 1), k);
	return 1;
}
static int r_chr(lua_State *L) { utf8_enc(L, iarg(L, 1)); return 1; }
static int r_asc(lua_State *L)
{
	size_t n;
	const unsigned char *s = (const unsigned char *)sarg(L, 1, &n);
	if (!n) return E_ARG(L);
	lua_Integer c = s[0];
	int k = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
	if (k) c &= 0x3F >> k;
	for (int i = 1; i <= k && (size_t)i < n; i++) c = c << 6 | (s[i] & 63);
	lua_pushinteger(L, c);
	return 1;
}
static int r_replace(lua_State *L)
{
	size_t n, a, b2;
	const char *s = sarg(L, 1, &n), *f = sarg(L, 2, &a), *to = sarg(L, 3, &b2);
	if (!a) { lua_settop(L, 1); return 1; }
	luaL_Buffer b;
	luaL_buffinit(L, &b);
	for (size_t i = 0; i < n; ) {
		if (i + a <= n && !memcmp(s + i, f, a)) { luaL_addlstring(&b, to, b2); i += a; }
		else luaL_addchar(&b, s[i++]);
	}
	luaL_pushresult(&b);
	return 1;
}
static int r_pad(lua_State *L)
{
	size_t n;
	char nb[40];
	const char *s = lua_type(L, 1) == LUA_TSTRING ? lua_tolstring(L, 1, &n) : show(L, 1, nb, sizeof nb, &n);
	lua_Integer w = iarg(L, 2), c = utf8_chars(s, n), a = w < 0 ? -w : w;
	luaL_Buffer b;
	luaL_buffinit(L, &b);
	if (w < 0) for (lua_Integer i = c; i < a; i++) luaL_addchar(&b, ' ');
	luaL_addlstring(&b, s, n);
	if (w > 0) for (lua_Integer i = c; i < a; i++) luaL_addchar(&b, ' ');
	luaL_pushresult(&b);
	return 1;
}
static int r_split(lua_State *L)
{
	size_t n, m = 1;
	const char *s = sarg(L, 1, &n), *sep = " ";
	if (!lua_isnoneornil(L, 2)) sep = sarg(L, 2, &m);
	int k = 0;
	lua_newtable(L);
	int t = lua_gettop(L);
	size_t a = 0;
	for (size_t i = 0; i <= n; ) {
		size_t cl = 0;
		if (i < n) {                            /* is the character at i one of sep's? */
			unsigned char c = (unsigned char)s[i];
			size_t l = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
			for (size_t j = 0; j < m; ) {
				unsigned char d = (unsigned char)sep[j];
				size_t dl = d < 0x80 ? 1 : d < 0xE0 ? 2 : d < 0xF0 ? 3 : 4;
				if (dl == l && i + l <= n && !memcmp(s + i, sep + j, l)) { cl = l; break; }
				j += dl;
			}
			if (!cl) { i += l; continue; }
		}
		lua_pushlstring(L, s + a, i - a);
		lua_rawseti(L, t, k++);
		if (i >= n) break;
		i += cl;
		a = i;
	}
	set_bounds(L, t, 0, k - 1);
	return 1;
}
static int r_join(lua_State *L)
{
	lua_Integer lo, hi;
	if (!lua_istable(L, 1) || !is_arr(L, 1) || !bounds(L, 1, &lo, &hi)) return fail(L, 13, "%s", T(26, "not an array"));
	size_t m = 0;
	const char *sep = lua_isnoneornil(L, 2) ? "" : sarg(L, 2, &m);
	luaL_Buffer b;
	luaL_buffinit(L, &b);
	for (lua_Integer i = lo; i <= hi; i++) {
		lua_rawgeti(L, 1, i);
		char nb[40];
		size_t n;
		const char *s = show(L, -1, nb, sizeof nb, &n);
		lua_pop(L, 1);
		if (i > lo) luaL_addlstring(&b, sep, m);
		luaL_addlstring(&b, s, n);
	}
	luaL_pushresult(&b);
	return 1;
}
static int r_val(lua_State *L)
{
	size_t n;
	const char *s = sarg(L, 1, &n);
	push_val(L, s, NULL);
	return 1;
}
static int r_str(lua_State *L)
{
	char b[40];
	size_t n;
	if (lua_type(L, 1) != LUA_TNUMBER) return E_TYPE(L);
	const char *s = show(L, 1, b, sizeof b, &n);
	lua_pushlstring(L, s, n);
	return 1;
}
static int radix(lua_State *L, int base)
{
	uint32_t v = (uint32_t)iarg(L, 1);
	lua_Integer w = luaL_optinteger(L, 2, 0);
	char b[40];
	int n = 0;
	do { b[n++] = "0123456789ABCDEF"[v % (uint32_t)base]; v /= (uint32_t)base; } while (v);
	while (n < w && n < 32) b[n++] = '0';
	char o[40];
	for (int i = 0; i < n; i++) o[i] = b[n - 1 - i];
	lua_pushlstring(L, o, (size_t)n);
	return 1;
}
static int r_hex(lua_State *L) { return radix(L, 16); }
static int r_bin(lua_State *L) { return radix(L, 2); }
static int r_oct(lua_State *L) { return radix(L, 8); }

/* USING$: # digits, . point, , thousands by spaces, + sign, & a whole text, ! its first character; else as is */
static int r_using(lua_State *L)
{
	size_t fl;
	const char *f = sarg(L, 1, &fl);
	int n = lua_gettop(L), arg = 2;
	luaL_Buffer b;
	luaL_buffinit(L, &b);
	int used = 0;
	for (size_t i = 0; ; ) {
		if (i >= fl) {
			if (arg > n || !used) break;            /* values left: the format again */
			i = 0;
			used = 0;
			continue;
		}
		char c = f[i];
		if (c == '&' || c == '!') {
			if (arg > n) break;
			char nb[40];
			size_t len;
			const char *s = show(L, arg++, nb, sizeof nb, &len);
			luaL_addlstring(&b, s, c == '!' ? utf8_off(s, len, 1) : len);
			i++;
			used = 1;
			continue;
		}
		if (c == '#' || c == '+' || (c == '.' && i + 1 < fl && f[i + 1] == '#')) {
			int plus = 0, before = 0, after = 0, comma = 0;
			if (f[i] == '+') { plus = 1; i++; }
			while (i < fl && (f[i] == '#' || f[i] == ',')) { if (f[i] == ',') comma = 1; else before++; i++; }
			if (i < fl && f[i] == '.') { i++; while (i < fl && f[i] == '#') { after++; i++; } }
			if (arg > n) break;
			double d = narg(L, arg++);
			used = 1;
			char num[64];
			snprintf(num, sizeof num, "%.*f", after, fabs(d) + 0.0);
			/* digits before the point, thousands */
			char *pt = strchr(num, '.');
			int intlen = pt ? (int)(pt - num) : (int)strlen(num);
			char o[96];
			int k = 0;
			const char *sign = d < 0 && strtod(num, NULL) != 0 ? "-" : plus ? "+" : "";
			for (int j = 0; j < intlen; j++) {
				o[k++] = num[j];
				if (comma && (intlen - j - 1) % 3 == 0 && j < intlen - 1) o[k++] = ' ';
			}
			if (pt) { int r = (int)strlen(pt); memcpy(o + k, pt, (size_t)r); k += r; }
			o[k] = 0;
			int width = before + (after ? after + 1 : 0) + plus + (comma ? (before - 1) / 3 : 0);
			int have = k + (int)strlen(sign);
			if (have > width) luaL_addchar(&b, '%');
			for (int j = have; j < width; j++) luaL_addchar(&b, ' ');
			luaL_addstring(&b, sign);
			luaL_addlstring(&b, o, (size_t)k);
			continue;
		}
		luaL_addchar(&b, c);
		i++;
	}
	luaL_pushresult(&b);
	return 1;
}

/* ------------------------------------------------------------------------------------------------ numbers */
static int r_abs(lua_State *L)
{
	if (lua_isinteger(L, 1)) { lua_Integer v = lua_tointeger(L, 1); lua_pushinteger(L, v < 0 ? (lua_Integer)(0u - (lua_Unsigned)v) : v); }
	else lua_pushnumber(L, fabs(narg(L, 1)));
	return 1;
}
static int r_sgn(lua_State *L) { double d = narg(L, 1); lua_pushinteger(L, d > 0 ? 1 : d < 0 ? -1 : 0); return 1; }
static void push_whole(lua_State *L, double d)
{
	if (d >= -2147483648.0 && d <= 2147483647.0) lua_pushinteger(L, (lua_Integer)d);
	else lua_pushnumber(L, d);
}
static int r_int(lua_State *L) { if (lua_isinteger(L, 1)) { lua_settop(L, 1); return 1; } push_whole(L, floor(narg(L, 1))); return 1; }
static int r_fix(lua_State *L) { if (lua_isinteger(L, 1)) { lua_settop(L, 1); return 1; } push_whole(L, trunc(narg(L, 1))); return 1; }
static int r_round(lua_State *L)
{
	double d = narg(L, 1);
	lua_Integer k = luaL_optinteger(L, 2, 0);
	if (lua_isinteger(L, 1) && k >= 0) { lua_settop(L, 1); return 1; }
	if (k <= 0) {
		double p = pow(10.0, (double)-k);
		push_whole(L, round(d / p) * p);
	} else {
		double p = pow(10.0, (double)k);
		lua_pushnumber(L, round(d * p) / p);
	}
	return 1;
}
static int r_sqr(lua_State *L) { double d = narg(L, 1); if (d < 0) return E_ARG(L); lua_pushnumber(L, sqrt(d)); return 1; }
static int r_sin(lua_State *L) { lua_pushnumber(L, sin(narg(L, 1))); return 1; }
static int r_cos(lua_State *L) { lua_pushnumber(L, cos(narg(L, 1))); return 1; }
static int r_tan(lua_State *L) { lua_pushnumber(L, tan(narg(L, 1))); return 1; }
static int r_atn(lua_State *L) { lua_pushnumber(L, atan(narg(L, 1))); return 1; }
static int r_atn2(lua_State *L) { lua_pushnumber(L, atan2(narg(L, 1), narg(L, 2))); return 1; }
static int r_exp(lua_State *L) { lua_pushnumber(L, exp(narg(L, 1))); return 1; }
static int r_log(lua_State *L) { double d = narg(L, 1); if (d <= 0) return E_ARG(L); lua_pushnumber(L, log(d)); return 1; }
static int r_log10(lua_State *L) { double d = narg(L, 1); if (d <= 0) return E_ARG(L); lua_pushnumber(L, log10(d)); return 1; }
static int minmax(lua_State *L, int max)
{
	int n = lua_gettop(L), best = 1;
	if (lua_istable(L, 1) && is_arr(L, 1) && n == 1) {   /* MIN(array) */
		lua_Integer lo, hi;
		bounds(L, 1, &lo, &hi);
		if (hi < lo) return E_ARG(L);
		lua_settop(L, 1);
		for (lua_Integer i = lo; i <= hi; i++) lua_rawgeti(L, 1, i);
		lua_remove(L, 1);
		n = lua_gettop(L);
	}
	for (int i = 1; i <= n; i++) if (lua_type(L, i) != LUA_TNUMBER && lua_type(L, i) != LUA_TSTRING) return E_TYPE(L);
	for (int i = 2; i <= n; i++) {
		if (lua_type(L, i) != lua_type(L, best)) return E_TYPE(L);
		if (max ? lua_compare(L, best, i, LUA_OPLT) : lua_compare(L, i, best, LUA_OPLT)) best = i;
	}
	lua_pushvalue(L, best);
	return 1;
}
static int r_min(lua_State *L) { return minmax(L, 0); }
static int r_max(lua_State *L) { return minmax(L, 1); }
static int bits(lua_State *L, int op)
{
	int n = lua_gettop(L);
	uint32_t v = (uint32_t)iarg(L, 1);
	for (int i = 2; i <= n; i++) {
		uint32_t w = (uint32_t)iarg(L, i);
		v = op == 0 ? v & w : op == 1 ? v | w : v ^ w;
	}
	lua_pushinteger(L, (lua_Integer)(int32_t)v);
	return 1;
}
static int r_band(lua_State *L) { return bits(L, 0); }
static int r_bor(lua_State *L) { return bits(L, 1); }
static int r_bxor(lua_State *L) { return bits(L, 2); }
static int r_bnot(lua_State *L) { lua_pushinteger(L, (lua_Integer)(int32_t)~(uint32_t)iarg(L, 1)); return 1; }
static int r_shl(lua_State *L)
{
	uint32_t v = (uint32_t)iarg(L, 1);
	lua_Integer k = iarg(L, 2);
	lua_pushinteger(L, (lua_Integer)(int32_t)(k >= 32 || k <= -32 ? 0 : k >= 0 ? v << k : v >> -k));
	return 1;
}
static int r_shr(lua_State *L)
{
	uint32_t v = (uint32_t)iarg(L, 1);
	lua_Integer k = iarg(L, 2);
	lua_pushinteger(L, (lua_Integer)(int32_t)(k >= 32 || k <= -32 ? 0 : k >= 0 ? v >> k : v << -k));
	return 1;
}
static uint32_t rnd32(struct state *S)          /* xorshift32: the same numbers on the PC and the machine */
{
	uint32_t x = S->rnd;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return S->rnd = x;
}
static int r_rnd(lua_State *L)
{
	struct state *S = st(L);
	if (lua_isnoneornil(L, 1)) { lua_pushnumber(L, (double)(rnd32(S) >> 8) / 16777216.0); return 1; }
	lua_Integer n = iarg(L, 1);
	if (n < 1) return E_ARG(L);
	lua_pushinteger(L, (lua_Integer)(rnd32(S) % (uint32_t)n) + 1);
	return 1;
}
static int r_randomize(lua_State *L)
{
	struct state *S = st(L);
	uint32_t s = lua_isnoneornil(L, 1) ? bsys_ticks() * 2654435761u ^ (uint32_t)time(NULL) : (uint32_t)(lua_isinteger(L, 1) ? lua_tointeger(L, 1) : (lua_Integer)(narg(L, 1) * 1000));
	S->rnd = s ? s : 0x9E3779B9u;
	for (int i = 0; i < 4; i++) rnd32(S);
	return 0;
}

/* ------------------------------------------------------------------------------------------------- system */
static int r_timer(lua_State *L)
{
	time_t now = time(NULL);
	struct tm *tm = localtime(&now);
	double s = tm ? tm->tm_hour * 3600 + tm->tm_min * 60 + tm->tm_sec : (double)(now % 86400);
	lua_pushnumber(L, s + (double)(bsys_ticks() % 1000) / 1000.0);
	return 1;
}
static int r_ticks(lua_State *L) { lua_pushinteger(L, (lua_Integer)(bsys_ticks() - st(L)->t0)); return 1; }
static int r_date(lua_State *L)
{
	time_t now = time(NULL);
	struct tm *tm = localtime(&now);
	lua_pushfstring(L, "%d-%s%d-%s%d", tm->tm_year + 1900, tm->tm_mon < 9 ? "0" : "", tm->tm_mon + 1, tm->tm_mday < 10 ? "0" : "", tm->tm_mday);
	return 1;
}
static int r_time(lua_State *L)
{
	time_t now = time(NULL);
	struct tm *tm = localtime(&now);
	char b[16];
	snprintf(b, sizeof b, "%02d:%02d:%02d", tm->tm_hour, tm->tm_min, tm->tm_sec);
	lua_pushstring(L, b);
	return 1;
}
static int r_sleep(lua_State *L)
{
	double s = narg(L, 1);
	bas_ui_sync(L);                              /* a program that changes its window and sleeps: shown */
	if (s > 0 && bsys_sleep((uint32_t)(s * 1000))) break_error(L);
	return 0;
}
static int r_argc(lua_State *L)
{
	lua_getfield(L, LUA_REGISTRYINDEX, "bas.argv");
	lua_pushinteger(L, (lua_Integer)lua_rawlen(L, -1) - 1);
	return 1;
}
static int r_argv(lua_State *L)
{
	lua_Integer i = iarg(L, 1);
	lua_getfield(L, LUA_REGISTRYINDEX, "bas.argv");
	lua_rawgeti(L, -1, i + 1);
	if (lua_isnil(L, -1)) lua_pushliteral(L, "");
	return 1;
}
static int r_env(lua_State *L)
{
	const char *v = getenv(sarg(L, 1, NULL));
	lua_pushstring(L, v ? v : "");
	return 1;
}
static int r_shell(lua_State *L)
{
	fflush(stdout);
	lua_pushinteger(L, bsys_shell(sarg(L, 1, NULL)));
	return 1;
}
static int r_inkey(lua_State *L)
{
	char b[16];
	int n = bsys_inkey(b, sizeof b);
	lua_pushlstring(L, b, n > 0 ? (size_t)n : 0);
	return 1;
}
static int r_cls(lua_State *L) { out(L, stdout, "\033[2J\033[H", 7); fflush(stdout); return 0; }
static int r_locate(lua_State *L)
{
	char b[32];
	snprintf(b, sizeof b, "\033[%d;%dH", (int)iarg(L, 1), (int)iarg(L, 2));
	fputs(b, stdout);
	st(L)->col = (int)iarg(L, 2) - 1;
	return 0;
}
static int r_color(lua_State *L)
{
	lua_Integer f = iarg(L, 1);
	if (f < 0 || f > 15) return E_ARG(L);
	char b[32];
	int n = snprintf(b, sizeof b, "\033[%dm", (int)(f < 8 ? 30 + f : 90 + f - 8));
	if (!lua_isnoneornil(L, 2)) {
		lua_Integer g = iarg(L, 2);
		if (g < 0 || g > 15) return E_ARG(L);
		snprintf(b + n, sizeof b - (size_t)n, "\033[%dm", (int)(g < 8 ? 40 + g : 100 + g - 8));
	}
	fputs(b, stdout);
	return 0;
}
static int r_width(lua_State *L) { int w = 80, h = 25; bsys_term_size(&w, &h); lua_pushinteger(L, w); return 1; }
static int r_height(lua_State *L) { int w = 80, h = 25; bsys_term_size(&w, &h); lua_pushinteger(L, h); return 1; }
static int r_exists(lua_State *L) { int d; long s; lua_pushboolean(L, bsys_stat(sarg(L, 1, NULL), &d, &s) == 0); return 1; }
static int r_isdir(lua_State *L) { int d = 0; long s; lua_pushboolean(L, bsys_stat(sarg(L, 1, NULL), &d, &s) == 0 && d); return 1; }
static int r_filelen(lua_State *L)
{
	int d;
	long s;
	const char *p = sarg(L, 1, NULL);
	if (bsys_stat(p, &d, &s) < 0) return fail(L, 53, T(15, "no file \"%s\""), p);
	lua_pushinteger(L, (lua_Integer)s);
	return 1;
}
static int dir_add(void *u, const char *name, int isdir)
{
	lua_State *L = u;
	(void)isdir;
	lua_Integer n = (lua_Integer)lua_rawlen(L, -1);
	lua_pushstring(L, name);
	lua_rawseti(L, -2, n + 1);
	return 0;
}
static int wild(const char *p, const char *s)   /* * and ? (no case for Latin) */
{
	if (!*p) return !*s;
	if (*p == '*') { for (;;) { if (wild(p + 1, s)) return 1; if (!*s) return 0; s++; } }
	if (!*s) return 0;
	if (*p != '?' && tolower((unsigned char)*p) != tolower((unsigned char)*s)) return 0;
	return wild(p + 1, s + 1);
}
static int r_dir(lua_State *L)
{
	const char *pat = luaL_optstring(L, 1, "*");
	char dir[256];
	const char *slash = strrchr(pat, '/');
	const char *mask = slash ? slash + 1 : pat;
	if (slash) snprintf(dir, sizeof dir, "%.*s", (int)(slash - pat) ? (int)(slash - pat) : 1, pat);
	else snprintf(dir, sizeof dir, ".");
	lua_newtable(L);
	int all = lua_gettop(L);
	if (bsys_dir(dir, dir_add, L) < 0) return fail(L, 76, T(28, "no folder \"%s\""), dir);
	lua_newtable(L);
	lua_Integer k = 0, n = (lua_Integer)lua_rawlen(L, all);
	for (lua_Integer i = 1; i <= n; i++) {
		lua_rawgeti(L, all, i);
		if (wild(*mask ? mask : "*", lua_tostring(L, -1))) lua_rawseti(L, -2, ++k); else lua_pop(L, 1);
	}
	/* in order of the names */
	for (lua_Integer i = 2; i <= k; i++)
		for (lua_Integer j = i; j > 1; j--) {
			lua_rawgeti(L, -1, j - 1);
			lua_rawgeti(L, -2, j);
			if (strcmp(lua_tostring(L, -2), lua_tostring(L, -1)) <= 0) { lua_pop(L, 2); break; }
			lua_rawseti(L, -3, j - 1);
			lua_rawseti(L, -2, j);
		}
	lua_createtable(L, (int)k, 0);
	for (lua_Integer i = 1; i <= k; i++) { lua_rawgeti(L, -2, i); lua_rawseti(L, -2, i - 1); }
	set_bounds(L, -1, 0, k - 1);
	return 1;
}
static int path_op(lua_State *L, int (*f)(const char *))
{
	const char *p = sarg(L, 1, NULL);
	if (f(p) < 0) return fail(L, 75, T(29, "cannot do it with \"%s\""), p);
	return 0;
}
static int r_kill(lua_State *L)
{
	int d;
	long n;
	const char *p = sarg(L, 1, NULL);
	if (bsys_stat(p, &d, &n) < 0) return fail(L, 53, T(15, "no file \"%s\""), p);
	return path_op(L, bsys_remove);
}
static int r_mkdir(lua_State *L) { return path_op(L, bsys_mkdir); }
static int r_rmdir(lua_State *L) { return path_op(L, bsys_rmdir); }
static int r_chdir(lua_State *L) { return path_op(L, bsys_chdir); }
static int r_curdir(lua_State *L)
{
	char b[256];
	if (bsys_getcwd(b, sizeof b) < 0) b[0] = 0;
	lua_pushstring(L, b);
	return 1;
}
static int r_rename(lua_State *L)
{
	const char *a = sarg(L, 1, NULL), *b = sarg(L, 2, NULL);
	if (bsys_rename(a, b) < 0) return fail(L, 75, T(29, "cannot do it with \"%s\""), a);
	return 0;
}
static int r_readfile(lua_State *L)
{
	const char *p = sarg(L, 1, NULL);
	FILE *f = fopen(p, "rb");
	if (!f) return fail(L, 53, T(15, "no file \"%s\""), p);
	luaL_Buffer b;
	luaL_buffinit(L, &b);
	char t[512];
	size_t n;
	while ((n = fread(t, 1, sizeof t, f)) > 0) luaL_addlstring(&b, t, n);
	fclose(f);
	luaL_pushresult(&b);
	return 1;
}
static int put_file(lua_State *L, const char *mode)
{
	const char *p = sarg(L, 1, NULL);
	char nb[40];
	size_t n;
	const char *s = show(L, 2, nb, sizeof nb, &n);
	FILE *f = fopen(p, mode);
	if (!f) return fail(L, 75, T(16, "cannot open \"%s\""), p);
	int ok = fwrite(s, 1, n, f) == n;
	if (fclose(f) || !ok) return fail(L, 75, T(30, "cannot write \"%s\""), p);
	return 0;
}
static int r_writefile(lua_State *L) { return put_file(L, "wb"); }
static int r_appendfile(lua_State *L) { return put_file(L, "ab"); }

/* --------------------------------------------------------------------------------------- errors, flow */
static int r_try(lua_State *L)               /* (true, code or 0, value) / (false, the error) */
{
	luaL_checktype(L, 1, LUA_TFUNCTION);
	lua_settop(L, 1);
	lua_pushcfunction(L, msgh);
	lua_insert(L, 1);                           /* 1 msgh, 2 f */
	lua_pushvalue(L, 2);
	if (lua_pcall(L, 0, LUA_MULTRET, 1) != LUA_OK) {
		if (!lua_istable(L, -1)) {              /* out of memory: Lua did not call msgh */
			lua_pushcfunction(L, msgh);
			lua_insert(L, -2);
			lua_call(L, 1, 1);
		}
		lua_getfield(L, -1, "exit");            /* an END or a Ctrl+C goes on up */
		int pass = !lua_isnil(L, -1);
		lua_pop(L, 1);
		if (pass) return lua_error(L);
		lua_pushboolean(L, 0);
		lua_insert(L, -2);
		return 2;
	}
	lua_pushboolean(L, 1);
	lua_insert(L, 3);
	if (lua_gettop(L) < 4) lua_pushinteger(L, 0);
	else if (lua_isnil(L, 4)) { lua_pushinteger(L, 0); lua_replace(L, 4); }
	return lua_gettop(L) - 2;
}
static int r_caught(lua_State *L)
{
	luaL_checktype(L, 1, LUA_TTABLE);
	lua_getfield(L, 1, "code");
	lua_setfield(L, lua_upvalueindex(1), "err");
	lua_getfield(L, 1, "line");
	lua_setfield(L, lua_upvalueindex(1), "erl");
	return 0;
}
static int r_rethrow(lua_State *L) { lua_settop(L, 1); return lua_error(L); }
static int r_raise(lua_State *L)
{
	lua_Integer n = iarg(L, 1);
	const char *m = lua_isnoneornil(L, 2) ? NULL : lua_tostring(L, 2);
	char b[64];
	if (!m) { snprintf(b, sizeof b, T(31, "error %d"), (int)n); m = b; }
	return raise_at(L, (int)n, m, basic_line(L, 1));
}
static int r_finish(lua_State *L)
{
	lua_Integer code = lua_isnoneornil(L, 1) ? 0 : iarg(L, 1);
	lua_createtable(L, 0, 1);
	lua_pushinteger(L, code);
	lua_setfield(L, -2, "exit");
	return lua_error(L);
}
int bas_break(lua_State *L) { return break_error(L); }
/* the sequence 1..n on the top made an array 0..n-1 (an element's rows: basui.c) */
int bas_array(lua_State *L)
{
	lua_Integer n = (lua_Integer)lua_rawlen(L, -1);
	for (lua_Integer i = 0; i < n; i++) { lua_rawgeti(L, -1, i + 1); lua_rawseti(L, -2, i); }
	if (n) { lua_pushnil(L); lua_rawseti(L, -2, n); }
	set_bounds(L, -1, 0, n - 1);
	return 1;
}

/* Ctrl+C: a hook every 1000 VM instructions */
static void hook(lua_State *L, lua_Debug *ar)
{
	(void)ar;
	lua_sethook(L, NULL, 0, 0);                 /* once: the watch arms it again */
	if (bsys_break()) break_error(L);
}

static void arm(lua_State *L) { lua_sethook(L, hook, LUA_MASKCOUNT, 1); }

static const luaL_Reg FN[] = {
	{ "t", r_t }, { "cat", r_cat }, { "pr", r_pr }, { "fpr", r_fpr }, { "inp", r_inp }, { "finp", r_finp },
	{ "linp", r_linp }, { "flinp", r_flinp }, { "fopen", r_fopen }, { "fclose", r_fclose }, { "dim", r_dim },
	{ "redim", r_redim }, { "each", r_each }, { "try", r_try }, { "rethrow", r_rethrow }, { "finish", r_finish },
	{ "raise", r_raise }, { "rename", r_rename },
	{ "abs", r_abs }, { "appendfile", r_appendfile }, { "argc", r_argc }, { "argv$", r_argv }, { "asc", r_asc },
	{ "atn", r_atn }, { "atn2", r_atn2 }, { "band", r_band }, { "bin$", r_bin }, { "bnot", r_bnot }, { "bor", r_bor },
	{ "bxor", r_bxor }, { "chdir", r_chdir }, { "chr$", r_chr }, { "cls", r_cls }, { "color", r_color },
	{ "copy", r_copy }, { "cos", r_cos }, { "curdir$", r_curdir }, { "date$", r_date }, { "dir", r_dir },
	{ "env$", r_env }, { "eof", r_eof }, { "exists", r_exists }, { "exp", r_exp }, { "filelen", r_filelen },
	{ "fix", r_fix }, { "freefile", r_freefile }, { "haskey", r_haskey }, { "height", r_height }, { "hex$", r_hex },
	{ "inkey$", r_inkey }, { "instr", r_instr }, { "int", r_int }, { "isdir", r_isdir }, { "join$", r_join },
	{ "keys", r_keys }, { "kill", r_kill }, { "lbound", r_lbound }, { "lcase$", r_lcase }, { "left$", r_left },
	{ "len", r_len }, { "locate", r_locate }, { "log", r_log }, { "log10", r_log10 }, { "ltrim$", r_ltrim },
	{ "map", r_map }, { "max", r_max }, { "mid$", r_mid }, { "min", r_min }, { "mkdir", r_mkdir }, { "oct$", r_oct },
	{ "pad$", r_pad }, { "randomize", r_randomize }, { "readfile$", r_readfile }, { "remove", r_remove },
	{ "replace$", r_replace }, { "right$", r_right }, { "rmdir", r_rmdir }, { "rnd", r_rnd }, { "round", r_round },
	{ "rtrim$", r_rtrim }, { "sgn", r_sgn }, { "shell", r_shell }, { "shl", r_shl }, { "shr", r_shr },
	{ "sin", r_sin }, { "sleep", r_sleep }, { "sort", r_sort }, { "sortkeys", r_sortkeys }, { "space$", r_space },
	{ "split", r_split }, { "sqr", r_sqr }, { "str$", r_str }, { "string$", r_string }, { "tan", r_tan },
	{ "ticks", r_ticks }, { "time$", r_time }, { "timer", r_timer }, { "trim$", r_trim }, { "ubound", r_ubound },
	{ "ucase$", r_ucase }, { "using$", r_using }, { "val", r_val }, { "width", r_width }, { "writefile", r_writefile },
	{ NULL, NULL },
};

static void weak_table(lua_State *L, void *key)
{
	lua_newtable(L);
	lua_createtable(L, 0, 1);
	lua_pushliteral(L, "k");
	lua_setfield(L, -2, "__mode");
	lua_setmetatable(L, -2);
	lua_rawsetp(L, LUA_REGISTRYINDEX, key);
}

/* the runtime table R on the stack */
static void open_rt(lua_State *L)
{
	struct state *S = lua_newuserdatauv(L, sizeof *S, 0);
	memset(S, 0, sizeof *S);
	S->rnd = 0x2545F491u;
	S->t0 = bsys_ticks();
	lua_rawsetp(L, LUA_REGISTRYINDEX, &K_STATE);
	lua_newtable(L);                            /* arrays' metatable */
	lua_pushcfunction(L, arr_index);
	lua_setfield(L, -2, "__index");
	lua_pushcfunction(L, arr_index);
	lua_setfield(L, -2, "__newindex");
	lua_rawsetp(L, LUA_REGISTRYINDEX, &K_ARR);
	lua_newtable(L);                            /* maps' */
	lua_pushcfunction(L, map_index);
	lua_setfield(L, -2, "__index");
	lua_rawsetp(L, LUA_REGISTRYINDEX, &K_MAP);
	weak_table(L, &K_BOUNDS);
	weak_table(L, &K_DEFS);
	lua_newtable(L);
	lua_rawsetp(L, LUA_REGISTRYINDEX, &K_MAPS);
	(void)K_FILES;
	/* strings: + joins two, other arithmetic is an error (no "10" * 2) */
	lua_pushliteral(L, "");
	lua_getmetatable(L, -1);
	lua_pushcfunction(L, str_add);
	lua_setfield(L, -2, "__add");
	static const char *const ar[] = { "__sub", "__mul", "__div", "__mod", "__pow", "__unm", "__idiv" };
	for (unsigned i = 0; i < sizeof ar / sizeof ar[0]; i++) { lua_pushcfunction(L, str_arith); lua_setfield(L, -2, ar[i]); }
	lua_pop(L, 2);
	lua_newtable(L);                            /* R */
	luaL_setfuncs(L, FN, 0);
	lua_pushnumber(L, 3.14159265358979323846);
	lua_setfield(L, -2, "pi");
	lua_pushinteger(L, 0);
	lua_setfield(L, -2, "err");
	lua_pushinteger(L, 0);
	lua_setfield(L, -2, "erl");
	lua_newtable(L);
	lua_setfield(L, -2, "g");
	lua_pushvalue(L, -1);
	lua_pushcclosure(L, r_caught, 1);
	lua_setfield(L, -2, "caught");
	bas_ui_open(L);                             /* the windows (basui.c) */
}

static void say_error(lua_State *L, const char *name, int line, const char *text)
{
	fflush(stdout);
	if (st(L)->col) { fputc('\n', stdout); fflush(stdout); st(L)->col = 0; }
	if (name && line > 0) fprintf(stderr, "%s:%d: %s\n", name, line, text);
	else if (name) fprintf(stderr, "%s: %s\n", name, text);
	else if (line > 0) fprintf(stderr, "%d: %s\n", line, text);
	else fprintf(stderr, "%s\n", text);
}

void bas_open(lua_State *L, int argc, char **argv)
{
	open_rt(L);
	lua_rawsetp(L, LUA_REGISTRYINDEX, &K_R);
	lua_createtable(L, argc, 0);
	for (int i = 0; i < argc; i++) { lua_pushstring(L, argv[i]); lua_rawseti(L, -2, i + 1); }
	lua_setfield(L, LUA_REGISTRYINDEX, "bas.argv");
}

int bas_exec(lua_State *L, const char *name, const struct tr_out *o, int line0, int *ended)
{
	int top = lua_gettop(L);
	*ended = 0;
	/* the line map: [0] its size, then BASIC's line of each Lua line */
	int *m = lua_newuserdatauv(L, ((size_t)o->nlines + 1) * sizeof *m, 0);
	memcpy(m + 1, o->lines + 1, (size_t)o->nlines * sizeof *m);
	m[0] = o->nlines;
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_MAPS);
	lua_insert(L, -2);
	lua_setfield(L, -2, "=prog");
	lua_pop(L, 1);
	if (getenv("BASIC_LUA")) fputs(o->lua, stderr);
	if (luaL_loadbuffer(L, o->lua, o->len, "=prog") != LUA_OK) {
		say_error(L, name, 0, lua_tostring(L, -1));
		lua_settop(L, top);
		return 1;
	}
	lua_pushcfunction(L, msgh);
	lua_insert(L, -2);
	lua_rawgetp(L, LUA_REGISTRYINDEX, &K_R);
	bsys_watch_start(L, arm);
	int r = lua_pcall(L, 1, 0, -3);
	bsys_watch_stop();
	lua_sethook(L, NULL, 0, 0);
	int code = 0;
	if (r != LUA_OK) {
		if (!lua_istable(L, -1)) {              /* out of memory: Lua did not call msgh (the line is lost) */
			lua_pushcfunction(L, msgh);
			lua_insert(L, -2);
			if (lua_pcall(L, 1, 1, 0) != LUA_OK) { lua_pop(L, 1); lua_pushstring(L, T(6, "out of memory")); }
		}
		const char *text = NULL;
		int line = 0, ctrl_c = 0;
		if (lua_istable(L, -1)) {
			lua_getfield(L, -1, "exit");
			if (!lua_isnil(L, -1)) {
				code = (int)lua_tointeger(L, -1);
				if (code == -2) {               /* Ctrl+C */
					text = T(33, "stopped (Ctrl+C)");
					ctrl_c = 1;
					lua_getfield(L, -2, "line");
					line = (int)lua_tointeger(L, -1);
					code = 1;
				} else *ended = 1;
			} else {
				lua_getfield(L, -2, "text");
				lua_getfield(L, -3, "line");
				text = lua_tostring(L, -2);
				line = (int)lua_tointeger(L, -1);
				code = 1;
			}
		} else {
			text = lua_tostring(L, -1) ? lua_tostring(L, -1) : "?";
			code = 1;
		}
		if (text) say_error(L, name, line > line0 ? line - line0 : 0, text);
		if (text && !ctrl_c) bas_ui_error(L, name, line > line0 ? line - line0 : 0, text);   /* over its windows too */
	}
	if (!name && st(L)->col) { fputc('\n', stdout); st(L)->col = 0; }   /* the dialogue: its prompt on a line of its own */
	fflush(stdout);
	lua_settop(L, top);
	return code;
}

int bas_run(lua_State *L, const char *name, const char *src, int argc, char **argv)
{
	struct tr_out o;
	const char *base = strrchr(name, '/');
	base = base ? base + 1 : name;
	if (tr_translate(src, 0, NULL, &o) < 0) {
		fprintf(stderr, "%s:%d: %s\n", base, o.err_line, o.err);
		return 1;
	}
	bas_open(L, argc, argv);
	int ended, code = bas_exec(L, base, &o, 0, &ended);
	tr_free(&o);
	bas_close_files(L);
	return code;
}
void bas_close_files(lua_State *L)
{
	struct state *S = st(L);
	for (int i = 1; i <= NFILES; i++) if (S->files[i].f) { fclose(S->files[i].f); S->files[i].f = NULL; }
	bas_ui_end(L);                               /* its windows closed */
}
