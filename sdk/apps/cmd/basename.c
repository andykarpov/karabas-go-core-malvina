/* basename NAME [SUFFIX]: the last part of a path, the suffix cut (not the whole of it); "/" stays "/" (О9.6а) */
#include <string.h>
#include "cmd.h"

#define USAGE "basename NAME [SUFFIX]"

int main(int argc, char **argv)
{
	cmd_name = "basename";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "", USAGE, on, val);
	if (argc - i < 1 || argc - i > 2) cmd_usage(USAGE);
	char *p = argv[i];
	size_t n = strlen(p);
	while (n > 1 && p[n - 1] == '/') p[--n] = 0;      /* "a/b/" -> "a/b" */
	if (!strcmp(p, "/")) { outs("/\n"); out_flush(); return 0; }
	char *b = strrchr(p, '/');
	b = b ? b + 1 : p;
	n = strlen(b);
	if (argc - i == 2) {
		size_t s = strlen(argv[i + 1]);
		if (s < n && !strcmp(b + n - s, argv[i + 1])) b[n - s] = 0;
	}
	outs(b);
	outc('\n');
	out_flush();
	return 0;
}
