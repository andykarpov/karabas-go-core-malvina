/* grep [-ivnclqEF] PATTERN [FILE...]: the lines that match (a basic regular expression; -E extended, -F plain
 * text). -i: case ignored (A-Z and Cyrillic: both sides folded, cmd.c); -v: those that do not;
 * -n: with line numbers; -c: only how many; -l: only the names of files with one; -q: nothing, the exit
 * code only. More than one file: "name:" before each line. Exit: 0 a line found, 1 none, 2 an error. */
#include <errno.h>
#include <sys/types.h>             /* picolibc's regex.h needs size_t first */
#include <regex.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "cmd.h"

#define USAGE "grep [-ivnclqEF] PATTERN [FILE...]"
static unsigned char on[128];
static regex_t re;
static char *plain;                     /* -F: the text (lower-case with -i) */
static char *low;                       /* -i -F: a line in lower case */
static size_t lowcap;

static int match(char *s, size_t n)     /* s[n] is 0 */
{
	if (on['i']) {                          /* the line folded as the pattern was */
		if (n + 1 > lowcap) { free(low); low = xmalloc(lowcap = n + 64); }
		memcpy(low, s, n + 1);
		u8_fold(low, n);
		s = low;
	}
	if (!plain) return regexec(&re, s, 0, 0, 0) == 0;
	return strstr(s, plain) != 0;
}

/* the lines selected: their number; -1 after an error */
static long grep(int fd, const char *name, int prefix)
{
	struct lines l;
	lines_open(&l, fd);
	char *s;
	ssize_t r;
	long no = 0, found = 0;
	while ((r = lines_next(&l, &s)) > 0) {
		no++;
		size_t n = (size_t)r;
		int nl = s[n - 1] == '\n';
		char keep = s[n - nl];
		s[n - nl] = 0;                  /* the buffer has room: lines_next keeps one byte past a line ending without '\n' */
		int hit = match(s, n - nl) != (on['v'] != 0);
		s[n - nl] = keep;
		if (!hit) continue;
		found++;
		if (on['q']) { lines_close(&l); out_flush(); exit(0); }
		if (on['l']) { outs(name); outc('\n'); break; }
		if (on['c']) continue;
		if (prefix) { outs(name); outc(':'); }
		if (on['n']) outf("%ld:", no);
		out(s, n - nl);
		outc('\n');
	}
	int e = r < 0 ? errno : 0;
	lines_close(&l);
	if (e) { err(name, e); return -1; }
	if (on['c']) { if (prefix) { outs(name); outc(':'); } outf("%ld\n", found); }
	return found;
}

int main(int argc, char **argv)
{
	cmd_name = "grep";
	char *val[128];
	int i = cmd_opts(argc, argv, "ivnclqEF", USAGE, on, val);
	if (i == argc) cmd_usage(USAGE);
	const char *pat = argv[i++];
	if (on['F']) {
		plain = xmalloc(strlen(pat) + 1);
		strcpy(plain, pat);
		if (on['i']) u8_fold(plain, strlen(plain));
	} else {
		char *fp = xmalloc(strlen(pat) + 1);
		strcpy(fp, pat);
		if (on['i']) u8_fold(fp, strlen(fp));
		int e = regcomp(&re, fp, REG_NOSUB | (on['E'] ? REG_EXTENDED : 0) | (on['i'] ? REG_ICASE : 0));
		if (e) {
			char m[120];
			regerror(e, &re, m, sizeof m);
			errs(pat, m);
			return 2;
		}
	}
	int prefix = argc - i > 1, bad = 0;
	long found = 0;
	if (i == argc) { long r = grep(0, "(stdin)", 0); if (r < 0) bad = 1; else found += r; }
	for (; i < argc; i++) {
		int fd = cmd_open_in(argv[i]);
		if (fd < 0) { bad = 1; continue; }
		long r = grep(fd, argv[i], prefix);
		if (fd) close(fd);
		if (r < 0) bad = 1;
		else found += r;
	}
	out_flush();
	return bad ? 2 : found ? 0 : 1;
}
