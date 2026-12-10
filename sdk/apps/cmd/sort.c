/* sort [-r] [-n] [-f] [-u] [-t C] [-k N[,M]] [-o FILE] [FILE...]: the lines of all the files in order (by bytes:
 * UTF-8 goes by letter numbers, Cyrillic after Latin); -n by number, -f case ignored (Latin and Cyrillic), -r the
 * other way, -k from field N (to M), fields split by C or by blanks (those before a field skipped), -u one of
 * each equal key; equal keys go by the whole line (not with -u). Stable. -o: written after all is read (the input
 * itself may be the output). All in memory, one block. (О9.6а) */
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include "cmd.h"

#define USAGE "sort [-rnfu] [-t C] [-k N[,M]] [-o FILE] [FILE...]"

struct ln {                             /* the line (no '\n'), its key (folded with -f) */
	char *s; size_t n; char *k; size_t kn;
	const char *ip, *fp; unsigned short il, fl; char neg;  /* -n: the whole part (no zeros before), the fraction */
};
static int rev, num, fold, uniq, sep = -1, kf = 0, kl = 0;
static struct ln *L;
static size_t nl, cap;

static int blank(char c) { return c == ' ' || c == '\t'; }
static const char *field(const char *s, const char *e, int f)   /* the start of field f (1..) */
{
	for (int i = 1; i < f && s < e; i++) {
		if (sep >= 0) { while (s < e && *s != sep) s++; if (s < e) s++; }
		else { while (s < e && blank(*s)) s++; while (s < e && !blank(*s)) s++; }
	}
	return s;
}
static void key(struct ln *x, const char *ks)  /* ks: the line, or its folded copy (-f) */
{
	const char *s = ks, *e = ks + x->n;
	if (kf) {
		const char *a = field(s, e, kf);
		const char *b = e;
		if (kl) {
			b = field(s, e, kl);
			if (sep >= 0) { while (b < e && *b != sep) b++; }
			else { while (b < e && blank(*b)) b++; while (b < e && !blank(*b)) b++; }
		}
		if (sep < 0) while (a < b && blank(*a)) a++;
		s = a; e = b < a ? a : b;
	}
	x->k = (char *)s;
	x->kn = (size_t)(e - s);
}
static int bytes(const char *a, size_t an, const char *b, size_t bn)  /* no memcmp call: most keys differ early */
{
	const unsigned char *x = (const unsigned char *)a, *y = (const unsigned char *)b;
	for (size_t n = an < bn ? an : bn; n; n--, x++, y++) if (*x != *y) return *x < *y ? -1 : 1;
	return an < bn ? -1 : an > bn;
}
static void numkey(struct ln *x)        /* -n, read once: "-012.50" -> neg, "12", "5" (zeros at the ends dropped) */
{
	const char *a = x->k, *e = x->k + x->kn;
	while (a < e && blank(*a)) a++;
	x->neg = a < e && *a == '-';
	a += x->neg;
	while (a < e && *a == '0') a++;
	const char *i = a;
	while (i < e && *i >= '0' && *i <= '9') i++;
	x->ip = a;
	x->il = (unsigned short)(i - a);
	const char *f = i < e && *i == '.' ? i + 1 : i, *fe = f;
	if (f != i) while (fe < e && *fe >= '0' && *fe <= '9') fe++;
	while (fe > f && fe[-1] == '0') fe--;
	x->fp = f;
	x->fl = (unsigned short)(fe - f);
	if (!x->il && !x->fl) x->neg = 0;      /* -0 is 0 */
}
static int numcmp(const struct ln *a, const struct ln *b)
{
	if (a->neg != b->neg) return a->neg ? -1 : 1;
	int c = 0;
	if (a->il != b->il) c = a->il < b->il ? -1 : 1;
	else if ((c = memcmp(a->ip, b->ip, a->il))) c = c < 0 ? -1 : 1;
	else {
		unsigned short n = a->fl < b->fl ? a->fl : b->fl;
		if ((c = memcmp(a->fp, b->fp, n))) c = c < 0 ? -1 : 1;
		else c = a->fl < b->fl ? -1 : a->fl > b->fl;
	}
	return a->neg ? -c : c;
}
static int cmpk(const struct ln *a, const struct ln *b)
{
	int c = num ? numcmp(a, b) : bytes(a->k, a->kn, b->k, b->kn);
	return rev ? -c : c;
}
static int cmp(const struct ln *a, const struct ln *b)
{
	int c = cmpk(a, b);
	if (c || uniq || (!num && !fold && !kf)) return c;
	c = bytes(a->s, a->n, b->s, b->n);              /* the last resort: the whole line */
	return rev ? -c : c;
}
static void msort(struct ln **a, struct ln **t, size_t n)   /* stable; pointers moved, not the lines (4 bytes) */
{
	if (n < 2) return;
	size_t h = n / 2;
	msort(a, t, h);
	msort(a + h, t, n - h);
	if (cmp(a[h - 1], a[h]) <= 0) return;  /* already in order (a sorted input: no merge) */
	size_t i = 0, j = h, k = 0;
	while (i < h && j < n) t[k++] = cmp(a[j], a[i]) < 0 ? a[j++] : a[i++];
	while (i < h) t[k++] = a[i++];
	memcpy(a, t, k * sizeof *a);
}
/* all the input in one block (no malloc per line: on the machine that took most of the time), split later */
static char *D;
static size_t dn, dcap;
static int load(int fd, const char *name)
{
	ssize_t r;
	size_t at = dn;
	for (;;) {
		if (dn + 4096 + 1 > dcap) {
			dcap = dcap ? dcap * 2 : 16384;
			char *q = realloc(D, dcap);
			if (!q) { errs(name, "out of memory"); exit(1); }
			D = q;
		}
		if ((r = cmd_read(fd, D + dn, 4096)) <= 0) break;
		dn += (size_t)r;
	}
	if (dn > at && D[dn - 1] != '\n') D[dn++] = '\n';  /* the last line without its '\n' */
	return r < 0 ? err(name, errno) : 0;
}
static void split(void)                 /* counted first: one block for the lines (a realloc copies on the 68000) */
{
	for (const char *p = D, *e = D + dn; p < e && (p = memchr(p, '\n', (size_t)(e - p))); p++) cap++;
	L = xmalloc((cap ? cap : 1) * sizeof *L);
	for (size_t p = 0; p < dn; nl++) {
		char *e = memchr(D + p, '\n', dn - p);
		L[nl].s = D + p;
		L[nl].n = (size_t)(e - (D + p));     /* the '\n' stays after it: a line goes out in one piece */
		p = (size_t)(e - D) + 1;
	}
	char *F = 0;
	if (fold) { F = xmalloc(dn ? dn : 1); memcpy(F, D, dn); u8_fold(F, dn); }
	for (size_t k = 0; k < nl; k++) {
		key(&L[k], F ? F + (L[k].s - D) : L[k].s);
		if (num) numkey(&L[k]);
	}
}
static int keyspec(const char *v)
{
	char *e;
	long a = strtol(v, &e, 10), b = 0;
	if (a < 1) return 0;
	if (*e == ',') { b = strtol(e + 1, &e, 10); if (b < a) return 0; }
	if (*e) return 0;
	kf = (int)a; kl = (int)b;
	return 1;
}

int main(int argc, char **argv)
{
	cmd_name = "sort";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "rnfut:k:o:", USAGE, on, val), bad = 0;
	rev = on['r']; num = on['n']; fold = on['f']; uniq = on['u'];
	if (on['t']) { if (strlen(val['t']) != 1) { errs(val['t'], "a separator is one character"); cmd_usage(USAGE); } sep = (unsigned char)val['t'][0]; }
	if (on['k'] && !keyspec(val['k'])) { errs(val['k'], "bad key"); cmd_usage(USAGE); }
	if (i == argc) bad |= load(0, "stdin");
	for (; i < argc; i++) {
		int fd = cmd_open_in(argv[i]);
		if (fd < 0) { bad = 1; continue; }
		bad |= load(fd, argv[i]);
		if (fd) close(fd);
	}
	split();
	if (cmd_break()) cmd_stop();
	struct ln **P = xmalloc((nl ? nl : 1) * 2 * sizeof *P), **t = P + (nl ? nl : 1);
	for (size_t k = 0; k < nl; k++) P[k] = &L[k];
	msort(P, t, nl);
	if (on['o']) {
		int fd = open(val['o'], O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if (fd < 0) return err(val['o'], errno) | 2;
		if (dup2(fd, 1) < 0) return err(val['o'], errno);
		close(fd);
	}
	for (size_t k = 0; k < nl; k++) {
		if (uniq && k && !cmpk(P[k - 1], P[k])) continue;
		out(P[k]->s, P[k]->n + 1);
	}
	out_flush();
	return bad;
}
