/* du [-s] [-a] [-h] [-b] [-d N] [PATH...]: the size of each directory with all inside it (each directory inside
 * too; -s only the given; -a files too; -d down to N levels), by the files' bytes (not the clusters: on FAT the
 * same files take more on a bigger cluster). Units: K (1024, rounded up), -b bytes, -h K / M / G with one
 * decimal under 10. A directory not read: a message, the rest counted. (О9.6а) */
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include "cmd.h"
#include "tree.h"

#define USAGE "du [-sahb] [-d N] [PATH...]"

static int all, human, bytes, summ, depth = -1, bad;

static void size(unsigned long long n)
{
	if (bytes) { outf("%llu", n); return; }
	if (!human) { outf("%llu", (n + 1023) / 1024); return; }
	static const char u[] = "KMG";
	unsigned long long k = 1024;
	int i = 0;
	while (i < 2 && n >= k * 1024) { k *= 1024; i++; }
	unsigned long long t = (n * 10 + k - 1) / k;   /* tenths, up */
	if (t < 100) outf("%llu.%llu%c", t / 10, t % 10, u[i]);
	else outf("%llu%c", (n + k - 1) / k, u[i]);
}
static void line(unsigned long long n, const char *p)
{
	size(n);
	outc('\t');
	outs(p);
	outc('\n');
}
static unsigned long long walk(const char *p, int level, int top)
{
	if (cmd_break()) cmd_stop();
	struct stat st;
	if (lstat(p, &st) != 0) { bad |= err(p, errno); return 0; }
	if (!S_ISDIR(st.st_mode)) {
		unsigned long long n = (unsigned long long)st.st_size;
		if (top || (all && !summ && (depth < 0 || level <= depth))) line(n, p);
		return n;
	}
	int k;
	char **v = dir_names(p, 1, &k);
	unsigned long long sum = 0;
	if (!v) bad |= err(p, errno);
	else {
		for (int i = 0; i < k; i++) {
			char *q = path_join(p, v[i]);
			sum += walk(q, level + 1, 0);
			free(q);
		}
		free_names(v, k);
	}
	if (top || (summ ? 0 : depth < 0 || level <= depth)) line(sum, p);
	return sum;
}

int main(int argc, char **argv)
{
	cmd_name = "du";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "sahbd:", USAGE, on, val);
	summ = on['s']; all = on['a']; human = on['h']; bytes = on['b'];
	if (on['d']) {
		char *e;
		long d = strtol(val['d'], &e, 10);
		if (*e || d < 0 || e == val['d']) { errs(val['d'], "not a depth"); cmd_usage(USAGE); }
		depth = (int)d;
	}
	if (summ && (all || on['d'])) cmd_usage(USAGE);
	if (i == argc) walk(".", 0, 1);
	for (; i < argc; i++) walk(argv[i], 0, 1);
	out_flush();
	return bad;
}
