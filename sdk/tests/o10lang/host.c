/* О10.1 o10lang: BASIC on the PC (apps/basic lex.c, tr.c, rt.c with Lua 5.4.9 of sdk/lua, 32-bit integers as on
 * the machine). basic_text: the catalog of $BASIC_CAT (apps/basic/ru.cat) when set, else the English.
 *   basichost file.bas [args]     run it (BASIC_LUA=1: the Lua text to stderr)
 *   basichost -t file.bas         only translate: the Lua text, or the error */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "basic.h"

static char *cat[1000];
static void load_cat(void)
{
	const char *p = getenv("BASIC_CAT");
	if (!p) return;
	FILE *f = fopen(p, "r");
	if (!f) return;
	char b[512];
	while (fgets(b, sizeof b, f)) {
		if (b[0] < '0' || b[0] > '9') continue;
		char *e;
		long id = strtol(b, &e, 10);
		if (id < 0 || id >= 1000 || *e != ' ') continue;
		e++;
		e[strcspn(e, "\n")] = 0;
		/* the catalog's escapes: \s a space at an end */
		char *o = malloc(strlen(e) + 1), *q = o;
		for (char *s = e; *s; s++) {
			if (s[0] == '\\' && s[1] == 's') { *q++ = ' '; s++; }
			else if (s[0] == '\\' && s[1] == 'n') { *q++ = '\n'; s++; }
			else *q++ = *s;
		}
		*q = 0;
		cat[id] = o;
	}
	fclose(f);
}
const char *basic_text(int id, const char *en) { return id >= 0 && id < 1000 && cat[id] ? cat[id] : en; }

static char *slurp(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	char *s = malloc((size_t)n + 1);
	if (s && fread(s, 1, (size_t)n, f) != (size_t)n) { free(s); s = NULL; }
	if (s) s[n] = 0;
	fclose(f);
	return s;
}

/* BASIC_MEM=n: Lua gets n bytes at most (the machine's memory is small: its "out of memory" on the PC) */
static size_t mem_used, mem_max;
static void *lim_alloc(void *ud, void *p, size_t osize, size_t nsize)
{
	(void)ud;
	if (!p) osize = 0;
	if (!nsize) { mem_used -= osize; free(p); return NULL; }
	if (nsize > osize && mem_used + (nsize - osize) > mem_max) return NULL;
	void *q = realloc(p, nsize);
	if (q) mem_used += nsize - osize;
	return q;
}

int main(int argc, char **argv)
{
	load_cat();
	if (argc >= 3 && !strcmp(argv[1], "-t")) {
		char *s = slurp(argv[2]);
		if (!s) { fprintf(stderr, "no file\n"); return 2; }
		struct tr_out o;
		if (tr_translate(s, 0, NULL, &o) < 0) { printf("%d: %s\n", o.err_line, o.err); free(s); return 1; }
		fputs(o.lua, stdout);
		for (int i = 1; i <= o.nlines; i++) fprintf(stderr, "%d%c", o.lines[i], i == o.nlines ? '\n' : ' ');
		tr_free(&o);
		free(s);
		return 0;
	}
	if (argc >= 3 && !strcmp(argv[1], "-s")) {     /* snippets split by "@@" lines: each one's error */
		char *s = slurp(argv[2]);
		if (!s) return 2;
		int k = 1;
		for (char *p = s; p; k++) {
			char *e = strstr(p, "\n@@");
			if (e) *e = 0;
			struct tr_out o;
			if (tr_translate(p, 0, NULL, &o) < 0) printf("%d %d: %s\n", k, o.err_line, o.err);
			else { printf("%d ok\n", k); tr_free(&o); }
			p = e ? strchr(e + 1, '\n') : NULL;
			if (p) p++;
		}
		free(s);
		return 0;
	}
	if (argc < 2) {                         /* the dialogue */
		lua_State *L = luaL_newstate();
		luaL_openlibs(L);
		int r = bas_repl(L);
		lua_close(L);
		for (int i = 0; i < 1000; i++) free(cat[i]);
		return r;
	}
	char *s = slurp(argv[1]);
	if (!s) { fprintf(stderr, "%s: no file\n", argv[1]); return 2; }
	const char *mem = getenv("BASIC_MEM");
	mem_max = mem ? (size_t)atol(mem) : 0;
	lua_State *L = mem_max ? lua_newstate(lim_alloc, NULL) : luaL_newstate();
	luaL_openlibs(L);
	int r = bas_run(L, argv[1], s, argc - 1, argv + 1);
	lua_close(L);
	free(s);
	for (int i = 0; i < 1000; i++) free(cat[i]);
	return r;
}
