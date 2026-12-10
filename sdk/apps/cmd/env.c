/* env [-i] [-u NAME]... [NAME=VALUE]... [COMMAND [ARG...]]: without a command the environment, a line each;
 * with one, it runs in that environment (ours, -i: none, less -u's, with the NAME=VALUE's) (О9.6а; the list: OS-API
 * correction 69) */
#include <stdlib.h>
#include <string.h>
#include "cmd.h"

#define USAGE "env [-i] [-u NAME] [NAME=VALUE...] [COMMAND [ARG...]]"

static char **E;
static int en, ecap;
static void drop(const char *name, size_t l)
{
	for (int k = 0; k < en; k++)
		if (!strncmp(E[k], name, l) && E[k][l] == '=') { memmove(E + k, E + k + 1, (size_t)(en - k) * sizeof *E); en--; k--; }
}
static void add(char *s)                /* "NAME=VALUE": an old NAME replaced */
{
	drop(s, (size_t)(strchr(s, '=') - s));
	if (en + 1 >= ecap) {
		ecap = ecap ? ecap * 2 : 32;
		char **q = realloc(E, (size_t)ecap * sizeof *E);
		if (!q) { errs("memory", "out of memory"); exit(1); }
		E = q;
	}
	E[en++] = s;
	E[en] = 0;
}

int main(int argc, char **argv)
{
	cmd_name = "env";
	int i = 1, clear = 0;
	for (; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {   /* -i, -u NAME, -uNAME, -- */
		if (!strcmp(argv[i], "--")) { i++; break; }
		if (!strcmp(argv[i], "-i")) { clear = 1; continue; }
		if (!strncmp(argv[i], "-u", 2)) {
			const char *nmv = argv[i][2] ? argv[i] + 2 : i + 1 < argc ? argv[++i] : 0;
			if (!nmv) cmd_usage(USAGE);
			continue;
		}
		errs(argv[i], "bad option");
		cmd_usage(USAGE);
	}
	if (i < argc && !strcmp(argv[i], "-")) { clear = 1; i++; }
	if (!clear) for (char *const *e = cmd_environ(); e && *e; e++) if (strchr(*e, '=')) add(*e);
	if (!E) add("_=");                      /* an empty list, not NULL (NULL would be "ours" to cmd_run) */
	for (int k = 1; k < i; k++) {           /* the -u's, now that the list is there */
		if (strncmp(argv[k], "-u", 2)) continue;
		const char *nmv = argv[k][2] ? argv[k] + 2 : argv[++k];
		drop(nmv, strlen(nmv));
	}
	drop("_", 1);
	for (; i < argc && strchr(argv[i], '=') && argv[i][0] != '='; i++) add(argv[i]);
	if (i == argc) {
		for (int k = 0; k < en; k++) { outs(E[k]); outc('\n'); }
		out_flush();
		return 0;
	}
	return cmd_run(argv + i, E);
}
