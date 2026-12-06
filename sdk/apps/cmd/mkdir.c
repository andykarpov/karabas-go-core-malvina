/* mkdir [-p] DIR...: -p makes the missing parents too and is quiet about a directory already there */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "cmd.h"

static int make(const char *p, int parents)
{
	if (!parents) return mkdir(p, 0755) < 0 ? err(p, errno) : 0;
	char *s = xmalloc(strlen(p) + 1);
	strcpy(s, p);
	for (char *c = s + 1;; c++) {
		if (*c == '/' || !*c) {
			char keep = *c;
			*c = 0;
			if (mkdir(s, 0755) < 0 && !(errno == EEXIST && is_dir(s))) {
				int e = errno == EEXIST ? ENOTDIR : errno;
				int r = err(s, e);
				free(s);
				return r;
			}
			*c = keep;
			if (!keep) break;
			while (c[1] == '/') c++;
			if (!c[1]) break;
		}
	}
	free(s);
	return 0;
}

int main(int argc, char **argv)
{
	cmd_name = "mkdir";
	unsigned char on[128];
	char *val[128];
	const char *usage = "mkdir [-p] DIR...";
	int i = cmd_opts(argc, argv, "p", usage, on, val), bad = 0;
	if (i == argc) cmd_usage(usage);
	for (; i < argc; i++) bad |= make(argv[i], on['p']);
	return bad;
}
