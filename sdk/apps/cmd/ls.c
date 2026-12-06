/* ls [-al1d] [PATH...]: the names in each directory, sorted; files given first, then each directory under
 * "name:" when more than one was given. -a: also the names starting with '.'; -l: one per line with
 * type and rights, size, modification time (the clock's, as the top bar shows it); -1: one per line
 * (also when not to a terminal); -d: a directory itself, not its contents. To a terminal: columns. */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "cmd.h"
#include "tree.h"

static unsigned char on[128];
static int cols;

static void long_line(const char *path, const char *name)
{
	struct stat st;
	if (stat(path, &st) < 0) { err(path, errno); return; }
	char m[11] = "----------";
	if (S_ISDIR(st.st_mode)) m[0] = 'd';
	const char *rwx = "rwxrwxrwx";
	for (int i = 0; i < 9; i++) if (st.st_mode & (0400 >> i)) m[i + 1] = rwx[i];
	time_t t = st.st_mtime;
	struct tm tm;
	char when[20] = "?";
	if (gmtime_r(&t, &tm)) strftime(when, sizeof when, "%Y-%m-%d %H:%M", &tm);
	outf("%s %9lld %s %s\n", m, (long long)st.st_size, when, name);
}

/* names of dir (path prefix, or NULL: the names are paths themselves) */
static void show(char **v, int n, const char *dir)
{
	if (!n) return;
	if (on['l']) {
		for (int i = 0; i < n; i++) {
			char *p = dir ? path_join(dir, v[i]) : v[i];
			long_line(p, v[i]);
			if (dir) free(p);
		}
		return;
	}
	if (!cols || on['1']) {
		for (int i = 0; i < n; i++) { outs(v[i]); outc('\n'); }
		return;
	}
	size_t w = 0;
	for (int i = 0; i < n; i++) if (u8_cols(v[i]) > w) w = u8_cols(v[i]);
	w += 2;
	int per = (int)((size_t)cols / w);
	if (per < 1) per = 1;
	int rows = (n + per - 1) / per;
	for (int r = 0; r < rows; r++) {
		for (int c = 0; c < per; c++) {
			int k = c * rows + r;
			if (k >= n) break;
			outs(v[k]);
			if ((c + 1) * rows + r < n) for (size_t s = u8_cols(v[k]); s < w; s++) outc(' ');
		}
		outc('\n');
	}
}

static int by_name(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

int main(int argc, char **argv)
{
	cmd_name = "ls";
	char *val[128];
	int i = cmd_opts(argc, argv, "al1d", "ls [-al1d] [PATH...]", on, val), bad = 0;
	cols = term_cols(1);
	static char *dot[] = { ".", 0 };
	char **ops = i < argc ? argv + i : dot;
	int nops = i < argc ? argc - i : 1;
	qsort(ops, (size_t)nops, sizeof *ops, by_name);
	/* files (and -d directories) first, together */
	char **files = xmalloc(sizeof *files * (size_t)nops);
	int nf = 0, nd = 0;
	for (int k = 0; k < nops; k++) {
		struct stat st;
		if (stat(ops[k], &st) < 0) { bad = err(ops[k], errno); ops[k] = 0; continue; }
		if (!S_ISDIR(st.st_mode) || on['d']) { files[nf++] = ops[k]; ops[k] = 0; }
		else nd++;
	}
	show(files, nf, 0);
	free(files);
	int shown = nf > 0;
	for (int k = 0; k < nops; k++) {
		if (!ops[k]) continue;
		int n;
		char **v = dir_names(ops[k], on['a'], &n);
		if (!v) { bad = err(ops[k], errno); continue; }
		if (nops > 1) outf("%s%s:\n", shown ? "\n" : "", ops[k]);
		shown = 1;
		show(v, n, ops[k]);
		free_names(v, n);
		if (cmd_break()) cmd_stop();
	}
	(void)nd;
	out_flush();
	return bad;
}
