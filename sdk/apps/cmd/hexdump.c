/* hexdump [-C] [-v] [-s OFFSET] [-n LENGTH] [FILE...]: the bytes, 16 a line: the offset, the bytes in hex in two
 * eights, the printable ASCII between | | (others '.'); a line as the one before: "*" once (-v: all shown); the end
 * offset last. -C is the same (the one format, for the habit). The files one after another; numbers: decimal, 0x
 * hex, with K (1024). (О9.6а; od is not made: this covers it) */
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include "cmd.h"

#define USAGE "hexdump [-Cv] [-s OFFSET] [-n LENGTH] [FILE...]"

static unsigned char line[16], prev[16];
static int ln, have_prev, starred, all;
static unsigned long long off;

static void flush_line(void)
{
	if (!ln) return;
	if (!all && have_prev && ln == 16 && !memcmp(line, prev, 16)) {
		if (!starred) outs("*\n");
		starred = 1;
	} else {
		starred = 0;
		outf("%08llx ", off);
		for (int k = 0; k < 16; k++) {
			if (k == 8) outc(' ');
			if (k < ln) outf(" %02x", line[k]);
			else outs("   ");
		}
		outs("  |");
		for (int k = 0; k < ln; k++) outc(line[k] >= 32 && line[k] < 127 ? (char)line[k] : '.');
		outs("|\n");
	}
	memcpy(prev, line, 16);
	have_prev = ln == 16;
	off += (unsigned long long)ln;
	ln = 0;
}
static int number(const char *s, unsigned long long *v)
{
	char *e;
	*v = strtoull(s, &e, 0);
	if (e == s || *s == '-') return 0;
	if (*e == 'K' || *e == 'k') { *v *= 1024; e++; }
	return !*e;
}

int main(int argc, char **argv)
{
	cmd_name = "hexdump";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "Cvs:n:", USAGE, on, val), bad = 0;
	all = on['v'];
	unsigned long long skip = 0, left = ~0ULL;
	if (on['s'] && !number(val['s'], &skip)) { errs(val['s'], "not a number"); cmd_usage(USAGE); }
	if (on['n'] && !number(val['n'], &left)) { errs(val['n'], "not a number"); cmd_usage(USAGE); }
	off = skip;
	int nf = argc - i;
	static unsigned char b[4096];
	for (int f = 0; f < (nf ? nf : 1) && left; f++) {
		const char *name = nf ? argv[i + f] : "-";
		int fd = cmd_open_in(name);
		if (fd < 0) { bad = 1; continue; }
		if (skip && fd && lseek(fd, 0, SEEK_END) >= 0) {   /* a file: skipped by seeking, as far as it goes */
			off_t end = lseek(fd, 0, SEEK_END);
			off_t to = (unsigned long long)end < skip ? end : (off_t)skip;
			lseek(fd, to, SEEK_SET);
			skip -= (unsigned long long)to;
		}
		ssize_t r = 0;
		while (left && (r = cmd_read(fd, b, sizeof b)) > 0) {
			size_t k = 0, n = (size_t)r;
			if (skip) { size_t s = skip < n ? (size_t)skip : n; k = s; skip -= s; }
			for (; k < n && left; k++, left--) {
				line[ln++] = b[k];
				if (ln == 16) flush_line();
			}
		}
		if (r < 0) bad |= err(name, errno);
		if (fd) close(fd);
	}
	flush_line();
	if (off) outf("%08llx\n", off);       /* an empty input: nothing (as util-linux) */
	out_flush();
	return bad;
}
