/* tr [-c] [-d] [-s] SET1 [SET2]: the input's characters (UTF-8) of SET1 changed to those of SET2 at the same
 * place (SET2 shorter: its last one), -d deleted, -s a run of one character of the last set given squeezed to
 * one; -c: SET1 is all that is not in it. Sets: characters, a-z ranges (Cyrillic too), \n \t \\ \NNN (octal),
 * [:lower:] [:upper:] (Latin, then Cyrillic with Ё: they pair), [:digit:] [:alpha:] [:alnum:] [:space:]
 * [:blank:] [:punct:] (О9.6а) */
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "cmd.h"

#define USAGE "tr [-cds] SET1 [SET2]"
#define MAXS 2048

typedef unsigned long cp_t;
struct set { cp_t c[MAXS]; int n; };
static struct set S1, S2;

static int add(struct set *s, cp_t c)
{
	if (s->n == MAXS) return 0;
	s->c[s->n++] = c;
	return 1;
}
static cp_t dec(const unsigned char **p, const unsigned char *e)    /* one UTF-8 character (bad: the byte) */
{
	const unsigned char *s = *p;
	cp_t c = *s++;
	int k = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
	if (k && s + k <= e) {
		cp_t v = c & (0x3F >> k);
		int ok = 1;
		for (int i = 0; i < k; i++) { if ((s[i] & 0xC0) != 0x80) ok = 0; v = v << 6 | (s[i] & 0x3F); }
		if (ok) { c = v; s += k; }
	}
	*p = s;
	return c;
}
static void enc(cp_t c)
{
	char b[4];
	if (c < 0x80) { outc((char)c); return; }
	if (c < 0x800) { b[0] = (char)(0xC0 | c >> 6); b[1] = (char)(0x80 | (c & 0x3F)); out(b, 2); return; }
	if (c < 0x10000) { b[0] = (char)(0xE0 | c >> 12); b[1] = (char)(0x80 | (c >> 6 & 0x3F)); b[2] = (char)(0x80 | (c & 0x3F)); out(b, 3); return; }
	b[0] = (char)(0xF0 | c >> 18); b[1] = (char)(0x80 | (c >> 12 & 0x3F)); b[2] = (char)(0x80 | (c >> 6 & 0x3F)); b[3] = (char)(0x80 | (c & 0x3F));
	out(b, 4);
}
static int cls(struct set *s, const char *name)
{
	int ok = 1;
	if (!strcmp(name, "lower")) { for (cp_t c = 'a'; c <= 'z'; c++) ok &= add(s, c); for (cp_t c = 0x430; c <= 0x44F; c++) ok &= add(s, c); ok &= add(s, 0x451); }
	else if (!strcmp(name, "upper")) { for (cp_t c = 'A'; c <= 'Z'; c++) ok &= add(s, c); for (cp_t c = 0x410; c <= 0x42F; c++) ok &= add(s, c); ok &= add(s, 0x401); }
	else if (!strcmp(name, "digit")) for (cp_t c = '0'; c <= '9'; c++) ok &= add(s, c);
	else if (!strcmp(name, "alpha") || !strcmp(name, "alnum")) {
		if (name[2] == 'n') for (cp_t c = '0'; c <= '9'; c++) ok &= add(s, c);
		for (cp_t c = 'A'; c <= 'Z'; c++) ok &= add(s, c);
		for (cp_t c = 'a'; c <= 'z'; c++) ok &= add(s, c);
		for (cp_t c = 0x410; c <= 0x44F; c++) ok &= add(s, c);
		ok &= add(s, 0x401); ok &= add(s, 0x451);
	}
	else if (!strcmp(name, "space")) { const char *w = " \t\n\v\f\r"; while (*w) ok &= add(s, (cp_t)*w++); }
	else if (!strcmp(name, "blank")) { ok &= add(s, ' '); ok &= add(s, '\t'); }
	else if (!strcmp(name, "punct")) { for (cp_t c = 33; c < 127; c++) if (!(c >= '0' && c <= '9') && !((c | 32) >= 'a' && (c | 32) <= 'z')) ok &= add(s, c); }
	else return -1;
	return ok;
}
static int one(const unsigned char **p, const unsigned char *e, cp_t *c)   /* a character, \-escapes read */
{
	if (**p != '\\' || *p + 1 >= e) { *c = dec(p, e); return 1; }
	(*p)++;
	unsigned char x = **p;
	if (x >= '0' && x <= '7') {
		cp_t v = 0;
		for (int i = 0; i < 3 && *p < e && **p >= '0' && **p <= '7'; i++) v = v * 8 + (cp_t)(*(*p)++ - '0');
		*c = v;
		return 1;
	}
	(*p)++;
	*c = x == 'n' ? '\n' : x == 't' ? '\t' : x == 'r' ? '\r' : x == 'a' ? 7 : x == 'b' ? 8 : x == 'f' ? 12 : x == 'v' ? 11 : x;
	return 1;
}
static int parse(struct set *s, const char *txt)
{
	const unsigned char *p = (const unsigned char *)txt, *e = p + strlen(txt);
	while (p < e) {
		if (*p == '[' && p + 1 < e && p[1] == ':') {
			const char *q = strstr((const char *)p + 2, ":]");
			if (q) {
				char nm[16];
				size_t l = (size_t)(q - (const char *)p - 2);
				if (l < sizeof nm) {
					memcpy(nm, p + 2, l);
					nm[l] = 0;
					int r = cls(s, nm);
					if (r < 0) { errs(txt, "unknown class"); return 0; }
					if (!r) break;
					p = (const unsigned char *)q + 2;
					continue;
				}
			}
		}
		cp_t a, b;
		one(&p, e, &a);
		if (p + 1 < e && *p == '-') {
			const unsigned char *k = p + 1;
			one(&k, e, &b);
			if (b < a) { errs(txt, "a range backwards"); return 0; }
			p = k;
			for (cp_t c = a; c <= b; c++) if (!add(s, c)) break;
			continue;
		}
		if (!add(s, a)) break;
	}
	if (s->n == MAXS) { errs(txt, "a set too big"); return 0; }
	return 1;
}
static int find(const struct set *s, cp_t c)    /* its place, the last one (as the last pairs), -1 */
{
	for (int i = s->n - 1; i >= 0; i--) if (s->c[i] == c) return i;
	return -1;
}

int main(int argc, char **argv)
{
	cmd_name = "tr";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "cds", USAGE, on, val), del = on['d'], sq = on['s'], comp = on['c'];
	int n = argc - i;
	if (n < 1 || n > 2 || (del && !sq && n != 1) || (!del && !sq && n != 2)) cmd_usage(USAGE);
	if (!parse(&S1, argv[i]) || (n == 2 && !parse(&S2, argv[i + 1]))) return 1;
	if (n == 2 && !del && !S2.n) { errs(argv[i + 1], "SET2 is empty"); return 1; }
	const struct set *sqs = n == 2 && !del ? &S2 : n == 2 ? &S2 : &S1;   /* the set squeezed */
	int sqcomp = comp && sqs == &S1;
	/* the first 128: a table (index in S1, -1), the rest looked up */
	int asc[128];
	for (int c = 0; c < 128; c++) asc[c] = find(&S1, (cp_t)c);
	static char buf[4096 + 4];
	size_t have = 0;
	ssize_t r;
	cp_t last = (cp_t)-1;
	int eof = 0;
	while (!eof) {
		r = cmd_read(0, buf + have, 4096);
		if (r < 0) return err("stdin", errno);
		if (!r) eof = 1;
		have += (size_t)r;
		const unsigned char *p = (const unsigned char *)buf, *e = p + have;
		while (p < e) {
			if (!eof && *p >= 0xC0 && e - p < 4) {      /* a character cut by the read: the next time */
				int k = *p >= 0xF0 ? 4 : *p >= 0xE0 ? 3 : 2;
				if (e - p < k) break;
			}
			cp_t c = dec(&p, e);
			int at = c < 128 ? asc[c] : find(&S1, c);
			int in1 = comp ? at < 0 : at >= 0;
			if (del && in1) continue;
			if (!del && in1 && n == 2) c = comp ? S2.c[S2.n - 1] : S2.c[at < S2.n ? at : S2.n - 1];
			if (sq) {
				int ins = sqcomp ? find(sqs, c) < 0 : find(sqs, c) >= 0;
				if (ins && c == last) continue;
			}
			last = c;
			enc(c);
		}
		have = (size_t)(e - p);
		memmove(buf, p, have);
		if (cmd_break()) cmd_stop();
	}
	out_flush();
	return 0;
}
