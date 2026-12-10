/* cmp [-l | -s] FILE1 FILE2: whether two files are the same: "FILE1 FILE2 differ: byte N, line L" at the first
 * difference, "cmp: EOF on FILE after byte N" when one is the other's start; -l every differing byte (its number,
 * both in octal), -s nothing said. "-": stdin. The code: 0 same, 1 differ, 2 trouble (О9.6а) */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include "cmd.h"

#define USAGE "cmp [-l | -s] FILE1 FILE2"

static ssize_t fill(int fd, char *b, size_t n)  /* n bytes unless the end */
{
	size_t got = 0;
	while (got < n) {
		ssize_t r = cmd_read(fd, b + got, n - got);
		if (r < 0) return -1;
		if (!r) break;
		got += (size_t)r;
	}
	return (ssize_t)got;
}

int main(int argc, char **argv)
{
	cmd_name = "cmp";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "ls", USAGE, on, val);
	if (argc - i != 2 || (on['l'] && on['s'])) cmd_usage(USAGE);
	const char *na = argv[i], *nb = argv[i + 1];
	int a = cmd_open_in(na), b = a < 0 ? -1 : cmd_open_in(nb);
	if (a < 0 || b < 0) return 2;
	static char x[4096], y[4096];
	unsigned long long at = 0, ln = 1;
	int differ = 0;
	for (;;) {
		ssize_t ra = fill(a, x, sizeof x), rb = fill(b, y, sizeof y);
		if (ra < 0) { err(na, errno); return 2; }
		if (rb < 0) { err(nb, errno); return 2; }
		ssize_t n = ra < rb ? ra : rb;
		for (ssize_t k = 0; k < n; k++) {
			if (x[k] != y[k]) {
				if (on['s']) return 1;
				if (!on['l']) { outf("%s %s differ: byte %llu, line %llu\n", na, nb, at + (unsigned long long)k + 1, ln); out_flush(); return 1; }
				outf("%llu %3o %3o\n", at + (unsigned long long)k + 1, (unsigned char)x[k], (unsigned char)y[k]);
				differ = 1;
			}
			if (x[k] == '\n') ln++;
		}
		at += (unsigned long long)n;
		if (ra != rb) {                 /* one ended: the shorter is the other's start */
			out_flush();
			if (!on['s']) {
				char w[320];
				int l = snprintf(w, sizeof w, "cmp: EOF on %s after byte %llu\n", ra < rb ? na : nb, at);
				if (l > 0 && write(2, w, (size_t)l < sizeof w ? (size_t)l : sizeof w - 1) < 0) { /* nowhere to tell */ }
			}
			return 1;
		}
		if (!ra) break;
	}
	out_flush();
	return differ;
}
