/* diff [-u | -U N] [-q] [-i] FILE1 FILE2: how FILE1 becomes FILE2, line by line: by default "2,3c2,4" / "< " /
 * "---" / "> " (POSIX), -u / -U N unified with 3 / N lines around ("--- FILE1", "+++ FILE2", "@@ -a,b +c,d @@"),
 * -q only "Files ... differ", -i case ignored (Latin and Cyrillic). A last line without '\n': "\ No newline at end of
 * file". "-": stdin. Myers' O(ND) in linear memory (the middle snake), lines as numbers. The code: 0 same, 1
 * differ, 2 trouble. (О9.6а) */
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include "cmd.h"

#define USAGE "diff [-u | -U N] [-q] [-i] FILE1 FILE2"

struct file { const char *name; char *buf, *cmpb; size_t size; long n; char **p; unsigned *len; int *id; int noeol; };
static struct file F[2];
static unsigned char *del, *ins;               /* marks: lines of FILE1 gone, of FILE2 new */
static long *v1, *v2;

static int load(struct file *f, int fold)
{
	int fd = cmd_open_in(f->name);
	if (fd < 0) return 0;
	size_t cap = 4096;
	f->buf = xmalloc(cap + 1);
	ssize_t r;
	for (;;) {
		if (f->size == cap) {
			char *q = realloc(f->buf, cap * 2 + 1);
			if (!q) { errs(f->name, "out of memory"); exit(2); }
			f->buf = q;
			cap *= 2;
		}
		if ((r = cmd_read(fd, f->buf + f->size, cap - f->size)) <= 0) break;
		f->size += (size_t)r;
	}
	if (fd) close(fd);
	if (r < 0) { err(f->name, errno); return 0; }
	f->noeol = f->size && f->buf[f->size - 1] != '\n';
	for (size_t k = 0; k < f->size; k++) f->n += f->buf[k] == '\n';
	f->n += f->noeol;
	f->p = xmalloc((size_t)(f->n + 1) * sizeof *f->p);
	f->len = xmalloc((size_t)(f->n + 1) * sizeof *f->len);
	f->id = xmalloc((size_t)(f->n + 1) * sizeof *f->id);
	f->cmpb = f->buf;
	if (fold) { f->cmpb = xmalloc(f->size + 1); memcpy(f->cmpb, f->buf, f->size); u8_fold(f->cmpb, f->size); }
	long i = 0;
	for (size_t at = 0; at < f->size; i++) {
		char *e = memchr(f->buf + at, '\n', f->size - at);
		size_t end = e ? (size_t)(e - f->buf) : f->size;
		f->p[i] = f->buf + at;
		f->len[i] = (unsigned)(end - at);
		at = end + 1;
	}
	return 1;
}

/* the lines as numbers: equal lines (a last one without '\n' is not equal to one with it), the same number */
static void number(void)
{
	long total = F[0].n + F[1].n, size = 64;
	while (size < total * 2) size *= 2;
	struct { const char *p; unsigned len; int ne; } *u = xmalloc((size_t)(total + 1) * sizeof *u);
	int *tab = xmalloc((size_t)size * sizeof *tab), nu = 0;
	for (long k = 0; k < size; k++) tab[k] = -1;
	for (int f = 0; f < 2; f++)
		for (long i = 0; i < F[f].n; i++) {
			const char *p = F[f].cmpb + (F[f].p[i] - F[f].buf);
			unsigned len = F[f].len[i];
			int ne = F[f].noeol && i == F[f].n - 1;
			unsigned long h = 5381u + (unsigned long)ne;
			for (unsigned k = 0; k < len; k++) h = h * 33u ^ (unsigned char)p[k];
			long s = (long)(h & (unsigned long)(size - 1));
			for (;; s = (s + 1) & (size - 1)) {
				int t = tab[s];
				if (t < 0) { tab[s] = nu; u[nu].p = p; u[nu].len = len; u[nu].ne = ne; F[f].id[i] = nu++; break; }
				if (u[t].len == len && u[t].ne == ne && !memcmp(u[t].p, p, len)) { F[f].id[i] = t; break; }
			}
		}
	free(tab);
	free(u);
}

static const int *A, *B;
static void mark(long a0, long a1, long b0, long b1);
/* the middle snake (as diff-match-patch's bisect): the split where the two halves are done alone */
static void bisect(long a0, long n, long b0, long m)
{
	long maxd = (n + m + 1) / 2, off = maxd, vl = 2 * maxd + 2;
	for (long k = 0; k < vl; k++) v1[k] = v2[k] = -1;
	v1[off + 1] = v2[off + 1] = 0;
	long delta = n - m, k1s = 0, k1e = 0, k2s = 0, k2e = 0;
	int front = delta & 1;
	const int *a = A + a0, *b = B + b0;
	for (long d = 0; d < maxd; d++) {
		if (cmd_break()) cmd_stop();
		for (long k1 = -d + k1s; k1 <= d - k1e; k1 += 2) {
			long ko = off + k1, x1;
			x1 = k1 == -d || (k1 != d && v1[ko - 1] < v1[ko + 1]) ? v1[ko + 1] : v1[ko - 1] + 1;
			long y1 = x1 - k1;
			while (x1 < n && y1 < m && a[x1] == b[y1]) x1++, y1++;
			v1[ko] = x1;
			if (x1 > n) k1e += 2;
			else if (y1 > m) k1s += 2;
			else if (front) {
				long k2o = off + delta - k1;
				if (k2o >= 0 && k2o < vl && v2[k2o] != -1 && x1 >= n - v2[k2o]) {
					mark(a0, a0 + x1, b0, b0 + y1);
					mark(a0 + x1, a0 + n, b0 + y1, b0 + m);
					return;
				}
			}
		}
		for (long k2 = -d + k2s; k2 <= d - k2e; k2 += 2) {
			long ko = off + k2, x2;
			x2 = k2 == -d || (k2 != d && v2[ko - 1] < v2[ko + 1]) ? v2[ko + 1] : v2[ko - 1] + 1;
			long y2 = x2 - k2;
			while (x2 < n && y2 < m && a[n - x2 - 1] == b[m - y2 - 1]) x2++, y2++;
			v2[ko] = x2;
			if (x2 > n) k2e += 2;
			else if (y2 > m) k2s += 2;
			else if (!front) {
				long k1o = off + delta - k2;
				if (k1o >= 0 && k1o < vl && v1[k1o] != -1) {
					long x1 = v1[k1o], y1 = off + x1 - k1o;
					if (x1 >= n - x2) {
						mark(a0, a0 + x1, b0, b0 + y1);
						mark(a0 + x1, a0 + n, b0 + y1, b0 + m);
						return;
					}
				}
			}
		}
	}
	for (long k = 0; k < n; k++) del[a0 + k] = 1;   /* nothing in common */
	for (long k = 0; k < m; k++) ins[b0 + k] = 1;
}
static void mark(long a0, long a1, long b0, long b1)
{
	while (a0 < a1 && b0 < b1 && A[a0] == B[b0]) a0++, b0++;
	while (a0 < a1 && b0 < b1 && A[a1 - 1] == B[b1 - 1]) a1--, b1--;
	if (a0 == a1) { for (long k = b0; k < b1; k++) ins[k] = 1; return; }
	if (b0 == b1) { for (long k = a0; k < a1; k++) del[k] = 1; return; }
	bisect(a0, a1 - a0, b0, b1 - b0);
}

struct ch { long a0, a1, b0, b1; };
static void put(char c, const struct file *f, long i)
{
	if (c) outc(c);
	out(f->p[i], f->len[i]);
	outc('\n');
	if (f->noeol && i == f->n - 1) outs("\\ No newline at end of file\n");
}
static void range(long s, long e)      /* 1-based, inclusive: "s" or "s,e"; empty: the line before */
{
	if (e - s <= 1) outf("%ld", e > s ? s + 1 : s);
	else outf("%ld,%ld", s + 1, e);
}
static void normal(const struct ch *c, long nc)
{
	for (long k = 0; k < nc; k++) {
		const struct ch *h = &c[k];
		range(h->a0, h->a1);
		outc(h->a0 == h->a1 ? 'a' : h->b0 == h->b1 ? 'd' : 'c');
		range(h->b0, h->b1);
		outc('\n');
		for (long i = h->a0; i < h->a1; i++) { outs("< "); put(0, &F[0], i); }
		if (h->a0 < h->a1 && h->b0 < h->b1) outs("---\n");
		for (long i = h->b0; i < h->b1; i++) { outs("> "); put(0, &F[1], i); }
	}
}
static void uhead(long s, long l)
{
	if (l == 1) outf("%ld", s + 1);
	else outf("%ld,%ld", l ? s + 1 : s, l);
}
static void unified(const struct ch *c, long nc, long ctx)
{
	outf("--- %s\n+++ %s\n", F[0].name, F[1].name);
	for (long k = 0; k < nc; ) {
		long m = k;
		while (m + 1 < nc && c[m + 1].a0 - c[m].a1 <= 2 * ctx) m++;
		long as = c[k].a0 - ctx < 0 ? 0 : c[k].a0 - ctx, ae = c[m].a1 + ctx > F[0].n ? F[0].n : c[m].a1 + ctx;
		long bs = c[k].b0 - (c[k].a0 - as), be = c[m].b1 + (ae - c[m].a1);
		outs("@@ -");
		uhead(as, ae - as);
		outs(" +");
		uhead(bs, be - bs);
		outs(" @@\n");
		long i = as;
		for (long q = k; q <= m; q++) {
			for (; i < c[q].a0; i++) put(' ', &F[0], i);
			for (long x = c[q].a0; x < c[q].a1; x++) put('-', &F[0], x);
			for (long x = c[q].b0; x < c[q].b1; x++) put('+', &F[1], x);
			i = c[q].a1;
		}
		for (; i < ae; i++) put(' ', &F[0], i);
		k = m + 1;
	}
}

int main(int argc, char **argv)
{
	cmd_name = "diff";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "uU:qi", USAGE, on, val);
	if (argc - i != 2) cmd_usage(USAGE);
	long ctx = 3;
	if (on['U']) {
		char *e;
		ctx = strtol(val['U'], &e, 10);
		if (*e || e == val['U'] || ctx < 0) { errs(val['U'], "not a number of lines"); cmd_usage(USAGE); }
	}
	F[0].name = argv[i];
	F[1].name = argv[i + 1];
	if (!load(&F[0], on['i']) || !load(&F[1], on['i'])) return 2;
	number();
	A = F[0].id;
	B = F[1].id;
	del = calloc((size_t)F[0].n + 1, 1);
	ins = calloc((size_t)F[1].n + 1, 1);
	long vn = (F[0].n + F[1].n + 1) / 2 * 2 + 4;
	v1 = xmalloc((size_t)vn * sizeof *v1);
	v2 = xmalloc((size_t)vn * sizeof *v2);
	if (!del || !ins) { errs("diff", "out of memory"); return 2; }
	mark(0, F[0].n, 0, F[1].n);
	/* the changes: runs of marked lines between lines in common */
	long nc = 0, cc = 16, a = 0, b = 0;
	struct ch *c = xmalloc((size_t)cc * sizeof *c);
	while (a < F[0].n || b < F[1].n) {
		if (a < F[0].n && b < F[1].n && !del[a] && !ins[b]) { a++; b++; continue; }
		long a0 = a, b0 = b;
		while ((a < F[0].n && del[a]) || (b < F[1].n && ins[b])) {
			while (a < F[0].n && del[a]) a++;
			while (b < F[1].n && ins[b]) b++;
		}
		if (nc == cc) {
			cc *= 2;
			struct ch *q = realloc(c, (size_t)cc * sizeof *c);
			if (!q) { errs("diff", "out of memory"); return 2; }
			c = q;
		}
		c[nc].a0 = a0; c[nc].a1 = a; c[nc].b0 = b0; c[nc].b1 = b;
		nc++;
	}
	if (!nc) return 0;
	if (on['q']) outf("Files %s and %s differ\n", F[0].name, F[1].name);
	else if (on['u'] || on['U']) unified(c, nc, ctx);
	else normal(c, nc);
	out_flush();
	return 1;
}
