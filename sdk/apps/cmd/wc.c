/* wc [-lwc] [FILE...]: lines, words, bytes (all three, or those asked) of each, a total line for more than one */
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include "cmd.h"

static unsigned char on[128];

static void show(long l, long w, long c, const char *name)
{
	const char *sep = "";
	if (on['l']) { outf("%7ld", l); sep = " "; }
	if (on['w']) { outf("%s%7ld", sep, w); sep = " "; }
	if (on['c']) outf("%s%7ld", sep, c);
	if (name) outf(" %s", name);
	outc('\n');
}

static int count(int fd, long *l, long *w, long *c)
{
	char b[2048];
	ssize_t r;
	int in = 0;
	*l = *w = *c = 0;
	while ((r = cmd_read(fd, b, sizeof b)) > 0) {
		*c += r;
		if (!on['w']) {                 /* lines only: memchr is several times faster on the 68000 */
			for (const char *p = b, *e = b + r; (p = memchr(p, '\n', (size_t)(e - p))); p++) (*l)++;
			continue;
		}
		for (ssize_t i = 0; i < r; i++) {
			unsigned char ch = (unsigned char)b[i];
			if (ch == '\n') (*l)++;
			int sp = ch == ' ' || ch == '\n' || ch == '\t' || ch == '\r' || ch == '\v' || ch == '\f';
			if (!sp && !in) (*w)++;
			in = !sp;
		}
	}
	return r < 0 ? errno : 0;
}

int main(int argc, char **argv)
{
	cmd_name = "wc";
	char *val[128];
	int i = cmd_opts(argc, argv, "lwc", "wc [-lwc] [FILE...]", on, val), bad = 0;
	if (!on['l'] && !on['w'] && !on['c']) on['l'] = on['w'] = on['c'] = 1;
	long tl = 0, tw = 0, tc = 0, l, w, c;
	if (i == argc) {
		int e = count(0, &l, &w, &c);
		if (e) bad = err("stdin", e);
		else show(l, w, c, 0);
	}
	for (int k = i; k < argc; k++) {
		int fd = cmd_open_in(argv[k]);
		if (fd < 0) { bad = 1; continue; }
		int e = count(fd, &l, &w, &c);
		if (fd) close(fd);
		if (e) { bad = err(argv[k], e); continue; }
		show(l, w, c, argv[k]);
		tl += l; tw += w; tc += c;
	}
	if (argc - i > 1) show(tl, tw, tc, "total");
	out_flush();
	return bad;
}
