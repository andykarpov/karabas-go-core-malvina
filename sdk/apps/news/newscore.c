/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О65: newscore.h. The server (fujinet.online/8bitnews/news.php, "t=lf"):
 *	a list: "1/76", then "id|2026-12-26 18:40:00|title" a line; not quite by the date, a title now and then twice;
 *	an article: the title, the date, the source, "1/1", then a paragraph a line, empty lines to the screen's height;
 *	an error: "ERROR: ..." with the status 200. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "newscore.h"

const char *const nw_topic[NW_TOPICS] = { "top", "world", "business", "science", "technology", "health", "entertainment", "politics", "sports" };

static int digit(char c) { return c >= '0' && c <= '9'; }
static int low(char c) { return c >= 'a' && c <= 'z'; }
static int up(char c) { return c >= 'A' && c <= 'Z'; }
static char *trim(char *s)
{
	size_t n = strlen(s);
	while (n && (unsigned char)s[n - 1] <= ' ') s[--n] = 0;
	while (*s && (unsigned char)*s <= ' ') s++;
	return s;
}
static char *line(char **at)            /* the next one, cut off; 0: no more */
{
	char *s = *at, *e;
	if (!s || !*s) return 0;
	if ((e = strchr(s, '\n'))) *e++ = 0;
	*at = e;
	return s;
}
static int lines(const char *s) { int n = 1; for (; *s; s++) n += *s == '\n'; return n; }

int nw_date(const char *s, int d[5])
{
	static const char form[] = "0000-00-00 00:00";
	static const uint8_t from[5] = { 0, 5, 8, 11, 14 }, most[5] = { 0, 12, 31, 23, 59 };
	for (int i = 0; form[i]; i++) if (form[i] == '0' ? !digit(s[i]) : s[i] != form[i]) return 0;
	for (int i = 0; i < 5; i++) {
		d[i] = (s[from[i]] - '0') * 10 + s[from[i] + 1] - '0';
		if (!i) d[0] = d[0] * 100 + (s[2] - '0') * 10 + s[3] - '0';
		else if (d[i] > most[i] || (i < 3 && !d[i])) return 0;
	}
	return 1;
}

/* ---- the list */
void nw_list_free(struct nw_list *l)
{
	free(l->text);
	free(l->it);
	memset(l, 0, sizeof *l);
}
int nw_list_read(struct nw_list *l, char *text)
{
	char *at = text, *s;
	memset(l, 0, sizeof *l);
	l->text = text;
	if (*at == '@') { l->got = strtoll(at + 1, 0, 10); line(&at); }
	s = line(&at);
	if (s && !strncmp(s, "ERROR", 5)) return NW_E_SERVER;
	int a, b;
	if (!s || sscanf(s, "%d/%d", &a, &b) != 2) return NW_E_FORMAT;
	if (!at) return NW_OK;
	if (!(l->it = malloc((size_t)lines(at) * sizeof *l->it))) return NW_E_MEM;
	while ((s = line(&at))) {
		char *e, *d, *t;
		int v[5], k;
		struct nw_item i;
		i.id = (uint32_t)strtoul(s, &e, 10);
		if (e == s || *e != '|') continue;
		d = e + 1;
		if (!(t = strchr(d, '|'))) continue;
		*t++ = 0;
		t = trim(t);
		if (!nw_date(d, v) || !*t) continue;
		i.date = d;
		i.title = t;
		for (k = 0; k < l->n && l->it[k].id != i.id && strcmp(l->it[k].title, t); k++) {}
		if (k < l->n) continue;                                 /* there already */
		for (k = l->n; k > 0 && strcmp(l->it[k - 1].date, d) < 0; k--) l->it[k] = l->it[k - 1];         /* the newest first */
		l->it[k] = i;
		l->n++;
	}
	return NW_OK;
}

/* ---- the article */
void nw_art_free(struct nw_art *a)
{
	free(a->text);
	free(a->par);
	memset(a, 0, sizeof *a);
}
static int caps(const char *s)          /* a heading: no small letters */
{
	int n = 0;
	if (strlen(s) > 90) return 0;
	for (; *s; s++) { if (low(*s) || (unsigned char)*s >= 0x80) return 0; n += up(*s); }
	return n > 2;
}
static int length(const char *s)        /* "4:14": of a video */
{
	int n = 0;
	while (digit(*s)) { s++; n++; }
	return n && n < 3 && *s == ':' && digit(s[1]) && digit(s[2]) && !s[3];
}
static int junk(const char *s)          /* what is left of a site's video player */
{
	return !strcmp(s, "Now Playing") || !strcmp(s, "UP NEXT") || !strcmp(s, "Up next") || (digit(*s) && strstr(s, " seconds of ") && strstr(s, " second"));
}
static void par(struct nw_art *a, int kind, char *s)
{
	s = trim(s);
	if (*s) a->par[a->n++] = (struct nw_par){ (uint8_t)kind, s };
}
int nw_art_read(struct nw_art *a, char *text)
{
	char *at = text, *s, *h[4];
	int many = 0;
	memset(a, 0, sizeof *a);
	a->text = text;
	for (int i = 0; i < 4; i++) {
		if (!(h[i] = line(&at))) return !strncmp(text, "ERROR", 5) ? NW_E_SERVER : NW_E_FORMAT;
		h[i] = trim(h[i]);
	}
	if (!strncmp(h[0], "ERROR", 5)) return NW_E_SERVER;
	int d[5], x, y;
	if (!nw_date(h[1], d) || sscanf(h[3], "%d/%d", &x, &y) != 2) return NW_E_FORMAT;
	a->title = h[0];
	a->date = h[1];
	a->source = h[2];
	if (!at) return NW_OK;
	for (s = at; *s; s++) many += *s == '\n' || (*s == '\t' && s[1] == '*');
	if (!(a->par = malloc((size_t)(many + 2) * sizeof *a->par))) return NW_E_MEM;
	while ((s = line(&at))) {
		char *b = strstr(s, "\t*");
		if (!b) {
			s = trim(s);
			if (junk(s)) continue;
			if (length(s)) {                                /* and the name of the video before it */
				if (a->n && a->par[a->n - 1].kind == NW_HEAD) a->n--;
				continue;
			}
			if (s[0] == '*' && s[1] == ' ') par(a, NW_BULLET, s + 1);
			else par(a, caps(s) ? NW_HEAD : NW_TEXT, s);
			continue;
		}
		*b = 0;
		par(a, NW_TEXT, s);
		for (s = b + 2; s; s = b) {                             /* "\t* one \t* two": the bullets of a list in one line */
			if ((b = strstr(s, "\t*"))) { *b = 0; b += 2; }
			par(a, NW_BULLET, s);
		}
	}
	return NW_OK;
}
int nw_art_text(const struct nw_art *a, char *b, int size)
{
	int n = snprintf(b, (size_t)size, "%s\n%s, %.16s\n", a->title, a->source, a->date);
	for (int i = 0; i < a->n; i++) {
		int dot = a->par[i].kind == NW_BULLET, on = dot && i && a->par[i - 1].kind == NW_BULLET;
		n += snprintf(n < size ? b + n : 0, n < size ? (size_t)(size - n) : 0, "%s%s%s\n", on ? "" : "\n", dot ? "* " : "", a->par[i].s);
	}
	return n;
}
void nw_name(const char *t, char *b, int size)
{
	int n = 0, gap = 0;
	for (; *t && n < size - 1; t++) {
		if (!low(*t) && !up(*t) && !digit(*t)) { if (*t != '\'') gap = n > 0; continue; }
		if (gap) { if (n >= size - 2) break; b[n++] = ' '; gap = 0; }
		b[n++] = *t;
	}
	if (!gap && (low(*t) || up(*t) || digit(*t))) while (n > 20 && b[n - 1] != ' ') n--;    /* cut inside a word: before it */
	while (n && b[n - 1] == ' ') n--;
	b[n] = 0;
	if (!n) snprintf(b, (size_t)size, "article");
}

/* ---- the rows */
int nw_wrap(const char *s, int32_t w, nw_width f, void *ctx, int kind, struct nw_row *r, int max)
{
	int32_t space = f(ctx, kind, " ", 1);
	int n = 0;
	while (*s == ' ') s++;
	while (*s) {
		const char *a = s, *end = s;
		int32_t x = 0;
		if (n + 1 == max) { r[n++] = (struct nw_row){ s, (int32_t)strlen(s) }; break; }
		for (;;) {
			const char *q = s;
			while (*q && *q != ' ') q++;
			int32_t ww = f(ctx, kind, s, (int32_t)(q - s));
			if (end > a && x + space + ww > w) break;
			if (end == a && ww > w) {                       /* a word longer than the row: cut, a letter at least */
				const char *z = s;
				for (q = s; *q && *q != ' '; q = z) {
					for (z = q + 1; ((unsigned char)*z & 0xC0) == 0x80; z++) {}
					if (q > s && f(ctx, kind, s, (int32_t)(z - s)) > w) break;
				}
				end = s = q;
				break;
			}
			x += (end > a ? space : 0) + ww;
			end = q;
			for (s = q; *s == ' '; s++) {}
			if (!*s) break;
		}
		r[n++] = (struct nw_row){ a, (int32_t)(end - a) };
		while (*s == ' ') s++;
	}
	return n;
}
void nw_page_free(struct nw_page *p)
{
	free(p->l);
	memset(p, 0, sizeof *p);
}
static int add(struct nw_page *p, int *cap, struct nw_line l)
{
	if (p->n == *cap) {
		int c = *cap ? *cap * 2 : 64;
		struct nw_line *t = realloc(p->l, (size_t)c * sizeof *t);
		if (!t) return 0;
		p->l = t;
		*cap = c;
	}
	p->l[p->n++] = l;
	return 1;
}
int nw_lay(struct nw_page *p, const struct nw_art *a, const struct nw_look *k)
{
	struct nw_row r[64];
	int cap = 0, was = NW_FROM;
	int32_t y = 2;
	memset(p, 0, sizeof *p);
	for (int i = -1; i < a->n; i++) {
		int kind = i < 0 ? NW_TITLE : a->par[i].kind;
		const char *s = i < 0 ? a->title : a->par[i].s;
		int32_t h = i < 0 ? k->title_h : k->h, w = kind == NW_BULLET ? k->w - k->indent : k->w;
		if (i > 0) y += kind == NW_BULLET && was == NW_BULLET ? 2 : 8;
		for (int first = 1; *s; first = 0) {                    /* 63 rows at a time */
			int n = nw_wrap(s, w, k->f, k->ctx, kind, r, 64), most = n == 64 ? 63 : n;
			for (int j = 0; j < most; j++) {
				y += h;
				if (!add(p, &cap, (struct nw_line){ r[j].s, r[j].n, y, (uint8_t)kind, (uint8_t)(first && !j) })) return NW_E_MEM;
			}
			if (most == n) break;
			s = r[63].s;
		}
		if (i < 0) {
			y += 20;
			if (!add(p, &cap, (struct nw_line){ 0, 0, y, NW_FROM, 1 })) return NW_E_MEM;
			y += 10;
		}
		was = kind;
	}
	p->h = y + 14;
	return NW_OK;
}

/* ---- what was read */
int nw_marked(const struct nw_marks *m, uint32_t id)
{
	for (int i = m->n; i--;) if (m->id[i] == id) return 1;
	return 0;
}
void nw_mark(struct nw_marks *m, uint32_t id)
{
	if (nw_marked(m, id)) return;
	if (m->n == NW_MARKS) memmove(m->id, m->id + 1, (size_t)--m->n * sizeof *m->id);
	m->id[m->n++] = id;
}
