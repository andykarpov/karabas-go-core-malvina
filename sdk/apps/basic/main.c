/* Malvina OS: basic (О10, docs/BASIC.md 9): basic file.bas [args] runs it; basic alone: the dialogue;
 * basic -c file.bas: the translation only (its errors); basic -l file.bas: the Lua it becomes. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lua.h"
#include "l10n.h"
#include "basic.h"

mv_catalog_t *l10n_cat;
const char *basic_text(int id, const char *en) { return mv_str(l10n_cat, (uint32_t)id, en); }

static char *slurp(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	size_t n = 0, cap = 4096;
	char *s = malloc(cap);
	size_t k;
	while (s && (k = fread(s + n, 1, cap - n - 1, f)) > 0) {
		n += k;
		if (n + 1 == cap) {
			char *q = realloc(s, cap *= 2);
			if (!q) { free(s); s = NULL; }
			else s = q;
		}
	}
	fclose(f);
	if (s) s[n] = 0;
	return s;
}

int main(int argc, char **argv)
{
	l10n_cat = mv_cat_open("basic");
	int mode = 0;                           /* 'c' check, 'l' the Lua */
	int a = 1;
	if (a < argc && (!strcmp(argv[a], "-c") || !strcmp(argv[a], "-l"))) mode = argv[a++][1];
	if (a < argc && (!strcmp(argv[a], "-h") || !strcmp(argv[a], "--help"))) {
		fputs(T(301, "basic file.bas [args]   run it\n"
		           "basic                   the dialogue: a line runs at once (EXIT, Ctrl+D: out)\n"
		           "basic -c file.bas       check it only\n"
		           "basic -l file.bas       show its Lua\n"), stdout);
		return 0;
	}
	if (a >= argc) {
		if (mode) { fputs(T(302, "basic: a file is needed\n"), stderr); return 2; }
		lua_State *L = bsys_newstate();
		if (!L) { fputs(T(303, "basic: out of memory\n"), stderr); return 1; }
		int r = bas_repl(L);
		bsys_close(L);
		return r;
	}
	char *s = slurp(argv[a]);
	if (!s) { fprintf(stderr, T(304, "basic: no file \"%s\"\n"), argv[a]); return 2; }
	if (mode) {
		struct tr_out o;
		const char *base = strrchr(argv[a], '/');
		base = base ? base + 1 : argv[a];
		int r = tr_translate(s, 0, NULL, &o);
		free(s);
		if (r < 0) { fprintf(stderr, "%s:%d: %s\n", base, o.err_line, o.err); return 1; }
		if (mode == 'l') fputs(o.lua, stdout);
		tr_free(&o);
		return 0;
	}
	lua_State *L = bsys_newstate();
	if (!L) { free(s); fputs(T(303, "basic: out of memory\n"), stderr); return 1; }
	int r = bas_run(L, argv[a], s, argc - a, argv + a);
	bsys_close(L);
	free(s);
	return r;
}
