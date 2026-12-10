/* cut -f LIST [-d C] [-s] | -c LIST | -b LIST [FILE...]: of each line the fields (split by C, a tab when not
 * given; -s: lines without C dropped, else whole), the characters (UTF-8) or the bytes in LIST: N, N-M, N-, -M,
 * with commas; in the line's order, each once (О9.6а) */
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include "cmd.h"

#define USAGE "cut -f LIST [-d C] [-s] | -c LIST | -b LIST [FILE...]"

static struct { long a, b; } R[64];
static int nr;
static int in_list(long n) { for (int k = 0; k < nr; k++) if (n >= R[k].a && n <= R[k].b) return 1; return 0; }
static int list(const char *s)
{
	while (*s) {
		char *e;
		long a = 1, b = 0x7FFFFFFF;
		if (*s != '-') { a = strtol(s, &e, 10); if (e == s || a < 1) return 0; s = e; b = a; }
		if (*s == '-') {
			s++;
			b = 0x7FFFFFFF;
			if (*s >= '0' && *s <= '9') { b = strtol(s, &e, 10); s = e; if (b < a) return 0; }
		}
		if (nr == 64) return 0;
		R[nr].a = a; R[nr++].b = b;
		if (*s == ',') { s++; if (!*s) return 0; } else if (*s) return 0;
	}
	return nr > 0;
}

int main(int argc, char **argv)
{
	cmd_name = "cut";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "f:d:c:b:s", USAGE, on, val), bad = 0;
	int mode = (on['f'] ? 1 : 0) + (on['c'] ? 2 : 0) + (on['b'] ? 4 : 0);
	if (mode != 1 && mode != 2 && mode != 4) cmd_usage(USAGE);
	const char *spec = val[mode == 1 ? 'f' : mode == 2 ? 'c' : 'b'];
	if (!list(spec)) { errs(spec, "bad list"); cmd_usage(USAGE); }
	char d = '\t';
	if (on['d']) {
		if (mode != 1 || strlen(val['d']) != 1) { errs(val['d'], "a delimiter is one character, with -f"); cmd_usage(USAGE); }
		d = val['d'][0];
	}
	if (on['s'] && mode != 1) cmd_usage(USAGE);
	int nf = argc - i;
	for (int f = 0; f < (nf ? nf : 1); f++) {
		const char *name = nf ? argv[i + f] : "-";
		int fd = cmd_open_in(name);
		if (fd < 0) { bad = 1; continue; }
		struct lines l;
		lines_open(&l, fd);
		char *s;
		ssize_t r;
		while ((r = lines_next(&l, &s)) > 0) {
			if (cmd_break()) cmd_stop();
			size_t n = (size_t)r - (s[r - 1] == '\n');
			if (mode == 1) {
				if (!memchr(s, d, n)) { if (!on['s']) { out(s, n); outc('\n'); } continue; }
				long fn = 1;
				int first = 1;
				for (size_t p = 0; p <= n; fn++) {
					size_t q = p;
					while (q < n && s[q] != d) q++;
					if (in_list(fn)) { if (!first) outc(d); out(s + p, q - p); first = 0; }
					p = q + 1;
				}
			} else {
				long cn = 0;
				for (size_t p = 0; p < n; ) {
					size_t q = p + 1;
					if (mode == 2 && (unsigned char)s[p] >= 0xC0) while (q < n && ((unsigned char)s[q] & 0xC0) == 0x80) q++;
					if (in_list(++cn)) out(s + p, q - p);
					p = q;
				}
			}
			outc('\n');
		}
		if (r < 0) bad |= err(name, errno);
		lines_close(&l);
		if (fd) close(fd);
	}
	out_flush();
	return bad;
}
