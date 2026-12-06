/* cat [-n] [FILE...]: the files ("-" or none: stdin) one after another; -n numbers the lines */
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include "cmd.h"

static long line_no = 1;
static int at_start = 1;

static int copy(int fd, int number)
{
	char b[2048];
	ssize_t r;
	while ((r = cmd_read(fd, b, sizeof b)) > 0) {
		if (!number) { out(b, (size_t)r); continue; }
		for (ssize_t i = 0; i < r; i++) {
			if (at_start) { outf("%6ld\t", line_no++); at_start = 0; }
			outc(b[i]);
			if (b[i] == '\n') at_start = 1;
		}
	}
	return r < 0 ? errno : 0;
}

int main(int argc, char **argv)
{
	cmd_name = "cat";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "n", "cat [-n] [FILE...]", on, val), bad = 0;
	int e;
	if (i == argc && (e = copy(0, on['n']))) bad = err("stdin", e);
	for (; i < argc; i++) {
		int fd = cmd_open_in(argv[i]);
		if (fd < 0) { bad = 1; continue; }
		if ((e = copy(fd, on['n']))) bad = err(argv[i], e);
		if (fd) close(fd);
	}
	out_flush();
	return bad;
}
