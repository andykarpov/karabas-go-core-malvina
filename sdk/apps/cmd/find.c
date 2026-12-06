/* find [PATH...] [TEST...]: PATH (.) and everything under it, sorted, that passes all the tests:
 *   -name PATTERN / -iname PATTERN   the last part of the name (* ? [...]; -iname: case of A-Z ignored)
 *   -type f / -type d                a file / a directory
 *   -maxdepth N                      not deeper than N below PATH (0: PATH itself)
 *   ! TEST / -not TEST               the test's opposite */
#include <ctype.h>
#include <errno.h>
#include <fnmatch.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "cmd.h"
#include "tree.h"

#define USAGE "find [PATH...] [-name P] [-iname P] [-type f|d] [-maxdepth N] [! TEST]"
enum { T_NAME, T_INAME, T_FILE, T_DIR };
struct test { int kind, not; const char *arg; };
static struct test tests[32];
static int ntests;
static long maxdepth = -1;

static int lower_match(const char *pat, const char *s)
{
	size_t np = strlen(pat), ns = strlen(s);
	char *a = xmalloc(np + 1), *b = xmalloc(ns + 1);
	for (size_t i = 0; i <= np; i++) a[i] = (char)tolower((unsigned char)pat[i]);
	for (size_t i = 0; i <= ns; i++) b[i] = (char)tolower((unsigned char)s[i]);
	int r = fnmatch(a, b, 0) == 0;
	free(a);
	free(b);
	return r;
}

static int passes(const char *path, int dir)
{
	const char *base = path_base(path);
	for (int i = 0; i < ntests; i++) {
		const struct test *t = &tests[i];
		int ok;
		switch (t->kind) {
		case T_NAME: ok = fnmatch(t->arg, base, 0) == 0; break;
		case T_INAME: ok = lower_match(t->arg, base); break;
		case T_FILE: ok = !dir; break;
		default: ok = dir; break;
		}
		if (ok == t->not) return 0;
	}
	return 1;
}

static int walk(const char *path, long depth)
{
	if (cmd_break()) cmd_stop();
	struct stat st;
	if (stat(path, &st) < 0) return err(path, errno);
	int dir = S_ISDIR(st.st_mode);
	if (passes(path, dir)) { outs(path); outc('\n'); }
	if (!dir || (maxdepth >= 0 && depth >= maxdepth)) return 0;
	int n, bad = 0;
	char **v = dir_names(path, 1, &n);
	if (!v) return err(path, errno);
	for (int i = 0; i < n; i++) {
		char *p = path_join(path, v[i]);
		bad |= walk(p, depth + 1);
		free(p);
	}
	free_names(v, n);
	return bad;
}

int main(int argc, char **argv)
{
	cmd_name = "find";
	int i = 1;
	while (i < argc && argv[i][0] != '-' && strcmp(argv[i], "!")) i++;
	int npaths = i - 1;
	for (int not = 0; i < argc; i++) {
		const char *a = argv[i];
		if (!strcmp(a, "!") || !strcmp(a, "-not")) { not = !not; continue; }
		if (i + 1 >= argc) { errs(a, "needs a value"); cmd_usage(USAGE); }
		const char *v = argv[++i];
		if (!strcmp(a, "-maxdepth")) {
			char *e;
			maxdepth = strtol(v, &e, 10);
			if (*e || maxdepth < 0 || not) { errs(v, "not a depth"); cmd_usage(USAGE); }
			continue;
		}
		if (ntests == 32) { errs(a, "too many tests"); return 2; }
		struct test *t = &tests[ntests++];
		t->not = not;
		t->arg = v;
		not = 0;
		if (!strcmp(a, "-name")) t->kind = T_NAME;
		else if (!strcmp(a, "-iname")) t->kind = T_INAME;
		else if (!strcmp(a, "-type") && !strcmp(v, "f")) t->kind = T_FILE;
		else if (!strcmp(a, "-type") && !strcmp(v, "d")) t->kind = T_DIR;
		else { errs(a, "unknown test"); cmd_usage(USAGE); }
	}
	int bad = 0;
	if (!npaths) bad = walk(".", 0);
	for (int k = 1; k <= npaths; k++) bad |= walk(argv[k], 0);
	out_flush();
	return bad;
}
