/* head [-n N | -N] [FILE...]: the first N lines (10) of each; with more than one file "==> name <==" before each */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include "cmd.h"

#define USAGE "head [-n N] [FILE...]"

static int head(int fd, long n, const char *name)
{
	struct lines l;
	lines_open(&l, fd);
	char *s;
	ssize_t r = 0;
	while (n-- > 0 && (r = lines_next(&l, &s)) > 0) out(s, (size_t)r);
	int e = r < 0 ? errno : 0;
	lines_close(&l);
	return e ? err(name, e) : 0;
}

int main(int argc, char **argv)
{
	cmd_name = "head";
	long n = 10;
	char *nv = 0;
	if (argc > 1 && argv[1][0] == '-' && argv[1][1] >= '0' && argv[1][1] <= '9') {   /* -N */
		nv = argv[1] + 1;
		argv[1] = argv[0];
		argv++;
		argc--;
	}
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "n:", USAGE, on, val), bad = 0;
	if (val['n']) nv = val['n'];
	if (nv) {
		char *e;
		n = strtol(nv, &e, 10);
		if (*e || n < 0) { errs(nv, "not a number of lines"); cmd_usage(USAGE); }
	}
	int many = argc - i > 1;
	if (i == argc) bad |= head(0, n, "stdin");
	for (int k = i; k < argc; k++) {
		int fd = cmd_open_in(argv[k]);
		if (fd < 0) { bad = 1; continue; }
		if (many) outf("%s==> %s <==\n", k > i ? "\n" : "", argv[k]);
		bad |= head(fd, n, argv[k]);
		if (fd) close(fd);
	}
	out_flush();
	return bad;
}
