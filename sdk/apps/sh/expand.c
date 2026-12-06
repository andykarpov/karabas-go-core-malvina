/* Malvina OS sh (О5.5): a command's raw words -> its fields. No OS calls but glob.c's (opendir / readdir).
 *
 * Each character gets a flag as it is made: Q - written in quotes or after \ (kept as it is), E - the value of
 * an unquoted $ (may be split), B - a field break ("$@" between its arguments). Then, in POSIX's order:
 * variables (done while reading), field splitting (at E blanks only), names by pattern (at unquoted * ? [ only;
 * no match: the word stays), quote removal (the flags were all that was left of the quotes).
 * A word that had quotes but came out empty is one empty field ("" or ''), else it vanishes (an empty $X). */
#include <stdlib.h>
#include <string.h>
#include "sh.h"

#define FQ 1
#define FE 2
#define FB 4

struct buf {
	char *c;
	unsigned char *f;
	size_t n, cap;
	int nomem;
};

static void put(struct buf *b, char ch, unsigned char fl)
{
	if (b->n == b->cap) {
		size_t cap = b->cap ? b->cap * 2 : 64;
		char *c = realloc(b->c, cap);
		if (c) b->c = c;
		unsigned char *f = c ? realloc(b->f, cap) : 0;
		if (f) b->f = f;
		if (!c || !f) { b->nomem = 1; return; }
		b->cap = cap;
	}
	b->c[b->n] = ch;
	b->f[b->n++] = fl;
}
static void puts_(struct buf *b, const char *s, unsigned char fl) { while (s && *s) put(b, *s++, fl); }

static int nargs(const struct sh_env *e, const char *const **v)
{
	*v = 0;
	return e->args ? e->args(e->ctx, v) : 0;
}

/* one raw word into b; 1: it had quotes. *at: it had a "$@" / $@ / $* (an empty one makes no empty field) */
static int scan(const char *w, const struct sh_env *e, struct buf *b, int *at, const char **err)
{
	int dq = 0, hadq = 0;
	size_t i = 0;
	*at = 0;
	if (w[0] == '~' && (w[1] == '/' || !w[1])) {
		const char *h = e->get ? e->get(e->ctx, "HOME") : 0;
		puts_(b, h && *h ? h : "/", FQ);
		i = 1;
	}
	while (w[i]) {
		char c = w[i];
		if (c == '\'' && !dq) {
			hadq = 1;
			for (i++; w[i] && w[i] != '\''; i++) put(b, w[i], FQ);
			if (w[i]) i++;
			continue;
		}
		if (c == '"') { dq = !dq; hadq = 1; i++; continue; }
		if (c == '\\') {
			if (!w[i + 1]) { put(b, '\\', FQ); i++; continue; }
			if (dq && !strchr("$`\"\\", w[i + 1])) { put(b, '\\', FQ); i++; continue; }
			put(b, w[i + 1], FQ);
			i += 2;
			continue;
		}
		if (c == '$') {
			char name[64];
			size_t n = 0, j = i + 1;
			int brace = 0;
			if (w[j] == '{') {
				brace = 1;
				j++;
				while (w[j] && w[j] != '}' && n < sizeof name - 1) name[n++] = w[j++];
				if (w[j] != '}' || !n) { *err = "bad ${...}"; return -1; }
				j++;
			} else if (strchr("?#$@*0123456789", w[j]) && w[j]) name[n++] = w[j++];
			else while (n < sizeof name - 1 && sh_is_name(w + j, 1) | (n && w[j] >= '0' && w[j] <= '9')) name[n++] = w[j++];
			name[n] = 0;
			if (!n) { put(b, '$', dq ? FQ : 0); i++; continue; }
			unsigned char fl = dq ? FQ : FE;
			int digits = 1;
			for (size_t k = 0; k < n; k++) if (name[k] < '0' || name[k] > '9') digits = 0;
			if (brace && !digits && !(n == 1 && strchr("?#$@*", name[0])) && !sh_is_name(name, n)) { *err = "bad ${...}"; return -1; }
			if (name[0] == '@' || name[0] == '*') {
				const char *const *v;
				int k = nargs(e, &v);
				*at = 1;
				for (int a = 0; a < k; a++) {
					if (a) {
						if (name[0] == '@' && dq) put(b, ' ', FB);
						else put(b, ' ', fl);
					}
					puts_(b, v[a], fl);
				}
			} else if (digits && strcmp(name, "0")) {
				const char *const *v;
				int k = nargs(e, &v), a = atoi(name);
				if (a >= 1 && a <= k) puts_(b, v[a - 1], fl);
			} else if (name[0] == '#' && !name[1]) {
				const char *const *v;
				char num[12];
				int k = nargs(e, &v), m = 0;
				char t[12];
				do { t[m++] = (char)('0' + k % 10); k /= 10; } while (k);
				for (int q = 0; q < m; q++) num[q] = t[m - 1 - q];
				num[m] = 0;
				puts_(b, num, fl);
			} else puts_(b, e->get ? e->get(e->ctx, name) : 0, fl);
			i = j;
			continue;
		}
		put(b, c, dq ? FQ : 0);
		i++;
	}
	return hadq;
}

static int is_blank(char c) { return c == ' ' || c == '\t' || c == '\n'; }

/* a field [s, e) of b to out: by pattern, or as it is */
static int emit(struct buf *b, size_t s, size_t e, struct sh_arena *ar, char **out, int n)
{
	int pat = 0;
	for (size_t k = s; k < e; k++) if (!(b->f[k] & FQ) && strchr("*?[", b->c[k])) pat = 1;
	if (pat) {
		char *p = sh_alloc(ar, 2 * (e - s) + 1);
		if (!p) return -2;
		size_t m = 0;
		for (size_t k = s; k < e; k++) {
			if ((b->f[k] & FQ) && strchr("*?[]\\", b->c[k])) p[m++] = '\\';
			p[m++] = b->c[k];
		}
		p[m] = 0;
		int got = sh_glob(p, ar, out + n, SH_MAXARGS - n);
		if (got > 0) { for (int k = 0; k < got; k++) if (!out[n + k]) return -2; return n + got; }
	}
	if (n >= SH_MAXARGS) return -1;
	out[n] = sh_strndup(ar, b->c + s, e - s);
	return out[n] ? n + 1 : -2;
}

int sh_expand(const char *const *words, int nw, const struct sh_env *env, struct sh_arena *ar, char ***out, const char **err)
{
	char **v = sh_alloc(ar, sizeof *v * (SH_MAXARGS + 1));
	int n = 0;
	struct buf b = { 0, 0, 0, 0, 0 };
	*err = 0;
	if (!v) { *err = "out of memory"; return -1; }
	for (int w = 0; w < nw && n >= 0; w++) {
		int at;
		b.n = 0;
		int hadq = scan(words[w], env, &b, &at, err);
		if (hadq < 0) { n = -1; break; }
		if (b.nomem) { *err = "out of memory"; n = -1; break; }
		size_t s = 0;
		int made = 0, brk = 0;        /* brk: the field begun after a break of "$@" (one even if empty) */
		for (size_t k = 0; k <= b.n && n >= 0; k++) {
			int fb = k < b.n && (b.f[k] & FB);
			int end = k == b.n || fb || ((b.f[k] & FE) && is_blank(b.c[k]));
			if (!end) continue;
			if (k > s || fb || brk) { n = emit(&b, s, k, ar, v, n); made = 1; }
			brk = fb;
			s = k + 1;
		}
		if (n >= 0 && !made && hadq && !at) {
			if (n >= SH_MAXARGS) n = -1;
			else if (!(v[n++] = sh_strndup(ar, "", 0))) n = -2;
		}
		if (n == -2) *err = "out of memory";
		if (n < 0 && !*err) *err = "too many arguments";
	}
	free(b.c);
	free(b.f);
	if (n < 0) return -1;
	v[n] = 0;
	*out = v;
	return n;
}

char *sh_expand1(const char *word, const struct sh_env *env, struct sh_arena *ar, const char **err)
{
	struct buf b = { 0, 0, 0, 0, 0 };
	int at;
	*err = 0;
	char *r = 0;
	if (scan(word, env, &b, &at, err) >= 0) {
		if (b.nomem) *err = "out of memory";
		else if (!(r = sh_strndup(ar, b.c ? b.c : "", b.n))) *err = "out of memory";
	}
	free(b.c);
	free(b.f);
	return r;
}
