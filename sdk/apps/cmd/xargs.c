/* xargs [-n N] [-I S] [-t] [COMMAND [ARG...]]: COMMAND (echo) run with the words of the input added (blanks and
 * new lines split them; '...' "..." and \ quote), as many as fit (-n: up to N) a time; -I S: once per input line
 * (its blanks at the ends dropped), each S inside the ARGs the line; -t: each command line to stderr first.
 * The code: 123 when some run failed, 127 / 126 not found / not run (stops there), 130 Ctrl+C (О9.6а) */
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include "cmd.h"

#define USAGE "xargs [-n N] [-I S] [-t] [COMMAND [ARG...]]"
#define MAXARGS 128
#define MAXBYTES 4096

static char *av[MAXARGS + 64];
static int base, ac, trace, status, freeable;
static size_t bytes;

static void say(const char *s) { size_t n = strlen(s); while (n) { ssize_t w = write(2, s, n); if (w <= 0) return; s += w; n -= (size_t)w; } }
static void run(void)
{
	av[ac] = 0;
	if (trace) for (int k = 0; k < ac; k++) { say(av[k]); say(k + 1 < ac ? " " : "\n"); }
	int c = cmd_run(av, 0);
	if (c == 127 || c == 126 || c == 130) exit(c);
	if (c) status = 123;
	for (int k = freeable; k < ac; k++) free(av[k]);
	ac = base;
	bytes = 0;
}

/* the input, by bytes, with its own small buffer */
static char ib[4096];
static ssize_t in_n, in_at;
static int get(void)
{
	if (in_at == in_n) {
		in_n = cmd_read(0, ib, sizeof ib);
		in_at = 0;
		if (in_n < 0) { err("stdin", errno); exit(1); }
		if (!in_n) return -1;
	}
	return (unsigned char)ib[in_at++];
}
static char *w;
static size_t wn, wcap;
static void put(int c)
{
	if (wn + 2 > wcap) {
		wcap = wcap ? wcap * 2 : 128;
		char *q = realloc(w, wcap);
		if (!q) { errs("stdin", "out of memory"); exit(1); }
		w = q;
	}
	w[wn++] = (char)c;
	w[wn] = 0;
}
static int word(void)    /* the next word into w; 0: none left */
{
	int c, q = 0, any = 0;
	wn = 0;
	while ((c = get()) == ' ' || c == '\t' || c == '\n') ;
	for (; c >= 0; c = get()) {
		if (q) { if (c == q) q = 0; else put(c); continue; }
		if (c == ' ' || c == '\t' || c == '\n') break;
		any = 1;
		if (c == '\'' || c == '"') { q = c; continue; }
		if (c == '\\') { c = get(); if (c < 0) break; }
		put(c);
	}
	if (q) { errs("stdin", "a quote not closed"); exit(1); }
	if (!wn) put(0), wn = 0;
	return any;
}
static int line(void)    /* -I: the next line into w (blanks at its ends dropped); 0 at the end */
{
	int c, any = 0;
	wn = 0;
	put(0); wn = 0;
	while ((c = get()) >= 0 && c != '\n') { any = 1; put(c); }
	if (!any && c < 0) return 0;
	size_t a = 0;
	while (a < wn && (w[a] == ' ' || w[a] == '\t')) a++;
	while (wn > a && (w[wn - 1] == ' ' || w[wn - 1] == '\t')) wn--;
	w[wn] = 0;
	if (a) { memmove(w, w + a, wn - a + 1); wn -= a; }
	return 1;
}
static char *subst(const char *a, const char *s, const char *by)
{
	size_t ls = strlen(s), lb = strlen(by), n = 0;
	for (const char *p = a; (p = strstr(p, s)); p += ls) n++;
	char *r = xmalloc(strlen(a) + n * lb + 1), *o = r;
	for (const char *p = a, *f; ; p = f + ls) {
		f = strstr(p, s);
		if (!f) { strcpy(o, p); break; }
		memcpy(o, p, (size_t)(f - p)); o += f - p;
		memcpy(o, by, lb); o += lb;
	}
	return r;
}

int main(int argc, char **argv)
{
	cmd_name = "xargs";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "n:I:t", USAGE, on, val);
	trace = on['t'];
	long max = MAXARGS;
	if (on['n']) {
		char *e;
		max = strtol(val['n'], &e, 10);
		if (*e || max < 1) { errs(val['n'], "not a count"); cmd_usage(USAGE); }
		if (max > MAXARGS) max = MAXARGS;
	}
	if (on['I'] && !*val['I']) cmd_usage(USAGE);
	static char *echo[] = { "echo" };
	char **cmd = i < argc ? argv + i : echo;
	int nc = i < argc ? argc - i : 1;
	if (nc > 63) { errs(cmd[0], "too many arguments"); return 2; }
	if (on['I']) {
		while (line()) {
			if (cmd_break()) cmd_stop();
			if (!wn) continue;                      /* a blank line: nothing run */
			for (ac = 0; ac < nc; ac++) av[ac] = ac ? subst(cmd[ac], val['I'], w) : cmd[ac];
			base = 0;
			freeable = 1;
			run();
		}
		return status;
	}
	for (ac = 0; ac < nc; ac++) av[ac] = cmd[ac];
	base = freeable = nc;
	while (word()) {
		if (cmd_break()) cmd_stop();
		if (ac > base && (ac - base >= max || bytes + wn + 1 > MAXBYTES)) run();
		av[ac] = xmalloc(wn + 1);
		memcpy(av[ac++], w, wn + 1);
		bytes += wn + 1;
	}
	if (ac > base) run();
	return status;
}
