/* Malvina OS: «Норка» (Burrow, О59): the web's part built on the PC too (webcore.h; tests/o59web) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "webcore.h"
#include "webtab.h"

static int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int ws(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }
static int same(const char *a, const char *b) { while (*a && low(*a) == low(*b)) { a++; b++; } return low(*a) == low(*b); }
static int starts(const char *s, const char *e, const char *p) { while (*p) if (s >= e || low(*s++) != *p++) return 0; return 1; }
static void put(char *o, size_t n, const char *s, size_t k) { if (k >= n) k = n - 1; memcpy(o, s, k); o[k] = 0; }
static int utf8(char *o, uint32_t c)
{
	if (c < 0x80) { o[0] = (char)c; return 1; }
	if (c < 0x800) { o[0] = (char)(0xC0 | c >> 6); o[1] = (char)(0x80 | (c & 63)); return 2; }
	if (c < 0x10000) { o[0] = (char)(0xE0 | c >> 12); o[1] = (char)(0x80 | (c >> 6 & 63)); o[2] = (char)(0x80 | (c & 63)); return 3; }
	o[0] = (char)(0xF0 | c >> 18); o[1] = (char)(0x80 | (c >> 12 & 63)); o[2] = (char)(0x80 | (c >> 6 & 63)); o[3] = (char)(0x80 | (c & 63));
	return 4;
}

/* ---------------------------------------------------------------- HTTP */
static void charset_of(const char *s, const char *e, char *o, size_t n)        /* charset=... in s..e */
{
	for (; s < e; s++) if (starts(s, e, "charset")) {
		s += 7;
		while (s < e && (ws(*s) || *s == '=' || *s == '"' || *s == '\'')) s++;
		const char *t = s;
		while (t < e && !ws(*t) && !strchr("\"';/>", *t)) t++;
		put(o, n, s, (size_t)(t - s));
		return;
	}
}
int bh_http(const char *b, uint32_t n, struct bh_head *h)
{
	memset(h, 0, sizeof *h);
	if (n < 5) return memcmp(b, "HTTP/", n) ? -1 : 0;
	if (memcmp(b, "HTTP/", 5)) return -1;
	const char *e = b + n, *l = b;
	for (int first = 1;; first = 0) {
		const char *nl = memchr(l, '\n', (size_t)(e - l));
		if (!nl) return n > 32768 ? -1 : 0;
		const char *t = nl;
		if (t > l && t[-1] == '\r') t--;
		if (t == l) return h->status ? (int)(nl + 1 - b) : -1;
		if (first) {
			const char *s = memchr(l, ' ', (size_t)(t - l));
			while (s && s < t && *s == ' ') s++;
			for (int k = 0; s && k < 3 && s < t && *s >= '0' && *s <= '9'; k++) h->status = h->status * 10 + *s++ - '0';
			if (h->status < 100) return -1;
		} else {
			const char *v = memchr(l, ':', (size_t)(t - l));
			if (v) {
				v++;
				while (v < t && ws(*v)) v++;
				if (starts(l, t, "content-type:")) {
					const char *s = v;
					while (s < t && *s != ';' && !ws(*s)) s++;
					put(h->type, sizeof h->type, v, (size_t)(s - v));
					for (char *c = h->type; *c; c++) *c = (char)low(*c);
					charset_of(s, t, h->charset, sizeof h->charset);
				} else if (starts(l, t, "location:")) put(h->location, sizeof h->location, v, (size_t)(t - v));
				else if (starts(l, t, "content-length:")) {
					uint32_t k = 0;
					for (; v < t && *v >= '0' && *v <= '9' && k < 400000000u; v++) k = k * 10 + (uint32_t)(*v - '0');
					h->length = k;
				} else if (starts(l, t, "transfer-encoding:") && starts(v, t, "chunked")) h->chunked = 1;
			}
		}
		l = nl + 1;
	}
}
int32_t bh_unchunk(char *b, uint32_t n)
{
	uint32_t i = 0, o = 0;
	while (i < n) {
		uint32_t k = 0;
		int d = 0;
		for (; i < n; i++, d++) {
			int c = low(b[i]), v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
			if (v < 0) break;
			if (d == 7) return -1;
			k = k * 16 + (uint32_t)v;
		}
		if (!d) return i >= n ? (int32_t)o : -1;
		while (i < n && b[i] != '\n') i++;
		i++;
		if (!k || i >= n) break;
		if (k > n - i) k = n - i;
		memmove(b + o, b + i, k);
		o += k;
		i += k;
		if (i < n && b[i] == '\r') i++;
		if (i < n && b[i] == '\n') i++;
	}
	return (int32_t)o;
}

/* ---------------------------------------------------------------- charsets */
int bh_charset(const char *s)
{
	if (same(s, "utf-8") || same(s, "utf8") || same(s, "us-ascii")) return BC_UTF8;
	if (same(s, "windows-1251") || same(s, "cp1251") || same(s, "cp-1251") || same(s, "win-1251")) return BC_1251;
	if (same(s, "koi8-r") || same(s, "koi8-u") || same(s, "koi8")) return BC_KOI8;
	if (same(s, "iso-8859-1") || same(s, "windows-1252") || same(s, "latin1") || same(s, "cp1252") || same(s, "iso-8859-15")) return BC_1252;
	return BC_NONE;
}
static int seq(const char *s, const char *e, uint32_t *cp)      /* a UTF-8 character: its length, 0 a bad one */
{
	unsigned char c = (unsigned char)*s;
	int k = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
	if (!k || e - s < k) return 0;
	uint32_t v = k == 1 ? c : k == 2 ? c & 31u : k == 3 ? c & 15u : c & 7u;
	for (int i = 1; i < k; i++) { if (((unsigned char)s[i] & 0xC0) != 0x80) return 0; v = v << 6 | ((unsigned char)s[i] & 63u); }
	if ((k == 3 && v < 0x800) || (k == 4 && (v < 0x10000 || v > 0x10FFFF)) || (v >= 0xD800 && v < 0xE000)) return 0;
	*cp = v;
	return k;
}
int bh_sniff(const char *told, const char *b, uint32_t n)
{
	int c;
	if (n >= 3 && !memcmp(b, "\xEF\xBB\xBF", 3)) return BC_UTF8;
	if (told && told[0] && (c = bh_charset(told)) != BC_NONE) return c;
	const char *e = b + n, *h = b + (n > 4096 ? 4096 : n);
	for (const char *s = b; s < h; s++) if (*s == '<' && starts(s, h, "<meta")) {
		const char *t = memchr(s, '>', (size_t)(h - s));
		if (!t) break;
		char nm[24] = "";
		charset_of(s, t, nm, sizeof nm);
		if (nm[0] && (c = bh_charset(nm)) != BC_NONE) return c;
		s = t;
	}
	uint32_t hi = 0, cyr = 0, low_koi = 0, bad = 0, cp;
	for (const char *s = b; s < e;) {
		unsigned char x = (unsigned char)*s;
		int k = seq(s, e, &cp);
		if (!k && e - s >= 4) bad++;    /* one cut at the end is not bad */
		if (x >= 0x80) { hi++; cyr += x >= 0xC0; low_koi += x >= 0xC0 && x < 0xE0; }
		s += k ? k : 1;
	}
	if (!bad) return BC_UTF8;
	if (hi <= 20 || cyr * 10 < hi * 8) return BC_1252;
	return low_koi * 2 > cyr ? BC_KOI8 : BC_1251;           /* Russian: where most of its letters, the small ones, are */
}
char *bh_utf8(const char *b, uint32_t n, int cs, uint32_t *on)
{
	const char *e = b + n;
	if (n >= 3 && !memcmp(b, "\xEF\xBB\xBF", 3)) b += 3;
	uint32_t len = 0;
	for (int pass = 0;; pass++) {   /* the length, then the bytes */
		static char *o;
		char t[4];
		uint32_t k = 0, c;
		if (pass) { o = malloc(len + 1); if (!o) return 0; }
		for (const char *s = b; s < e;) {
			unsigned char x = (unsigned char)*s;
			int m = 1;
			if (x < 0x80) c = x ? x : 0xFFFD;
			else if (cs == BC_1251) c = C1251[x - 128];
			else if (cs == BC_KOI8) c = KOI8[x - 128];
			else if (cs == BC_1252) c = x < 0xA0 ? C1252[x - 128] : x;
			else if (!(m = seq(s, e, &c))) { m = 1; c = 0xFFFD; }
			k += (uint32_t)utf8(pass ? o + k : t, c);
			s += m;
		}
		if (pass) { o[k] = 0; *on = k; return o; }
		len = k;
	}
}

/* ---------------------------------------------------------------- HTML */
static int room(void **p, int32_t n, int32_t *cap, size_t sz, int32_t max)      /* for one more */
{
	if (n < *cap) return 0;
	if (n >= max) return -1;
	int32_t c = *cap ? *cap * 2 : 32;
	void *q = realloc(*p, sz * (size_t)c);
	if (!q) return -1;
	*p = q;
	*cap = c;
	return 0;
}
#define ROOM(d, a) room((void **)&(d)->a, (d)->n##a, &(d)->c##a, sizeof *(d)->a, 32000)
static int entity(const char *s, const char *e, uint32_t *cp)   /* at '&': its bytes, 0 none */
{
	const char *p = s + 1;
	if (p < e && *p == '#') {
		uint32_t v = 0;
		int hex = p + 1 < e && low(p[1]) == 'x', nd = 0;
		for (p += 1 + hex; p < e; p++, nd++) {
			int c = low(*p), x = c >= '0' && c <= '9' ? c - '0' : hex && c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
			if (x < 0) break;
			if (v < 0x110000) v = v * (hex ? 16u : 10u) + (uint32_t)x;
		}
		if (!nd) return 0;
		if (p < e && *p == ';') p++;
		if (v >= 128 && v < 160) v = C1252[v - 128];
		if (!v || v > 0x10FFFF || (v >= 0xD800 && v < 0xE000)) v = 0xFFFD;
		*cp = v;
		/* "&#N" of 3 bytes gives one byte: never longer than it was, but for "&#1" .. of no use */
		return (int)(p - s);
	}
	char nm[8];
	int k = 0;
	while (p < e && k < 7 && ((low(*p) >= 'a' && low(*p) <= 'z') || (*p >= '0' && *p <= '9'))) nm[k++] = *p++;
	nm[k] = 0;
	int lo = 0, hi = (int)(sizeof ENT / sizeof ENT[0]) - 1;
	while (lo <= hi) {
		int m = (lo + hi) / 2, c = strcmp(nm, ENT[m].n);
		if (!c) {
			if (p < e && *p == ';') p++;
			else if (p < e && (*p == '=' || (low(*p) >= 'a' && low(*p) <= 'z'))) return 0;        /* "?a=1&copy=2" */
			*cp = ENT[m].c;
			return (int)(p - s);
		}
		if (c < 0) hi = m - 1; else lo = m + 1;
	}
	return 0;
}

#define TAGMAX 2048
#define NLIST 12
struct ps {
	struct bh_doc *d;
	char *o;                        /* where the next kept byte goes: never past what is read */
	int open, fresh;                /* a block is open; the next run is a new one */
	int pend, any;                  /* a space waits; the block has something */
	int kind, bold, mono, pre, quote, center, gap;
	int link, form, sel;            /* sel: the select's object, -1 */
	int th;                         /* in a <th>: bold till the next cell, its end or not */
	int nl;                         /* lists */
	struct { int16_t n; uint8_t num; } list[NLIST];
	int point;                      /* -1, else the number of the li to come */
	uint32_t divs; int ndiv;        /* a <div align=center>: a bit each */
	int fail;
	char tag[TAGMAX];
};
static char NONE[1] = "";
static void endb(struct ps *p, int gap)
{
	p->open = p->pend = p->any = 0;
	p->fresh = 1;
	if (gap) p->gap = 1;
}
static struct bh_run *run_new(struct ps *p, int kind)
{
	struct bh_doc *d = p->d;
	if (p->fail) return 0;
	if (!p->open) {
		if (ROOM(d, bl)) { p->fail = 1; return 0; }
		struct bh_block *b = &d->bl[d->nbl++];
		memset(b, 0, sizeof *b);
		b->run = d->nrun;
		b->kind = (uint8_t)(p->pre ? BB_PRE : p->kind);
		b->level = (uint8_t)p->nl;
		b->quote = (uint8_t)(p->quote > 8 ? 8 : p->quote);
		b->center = p->center > 0 || p->divs;
		b->num = (int16_t)p->point;
		b->gap = (uint8_t)(p->gap && d->nbl > 1);
		p->point = -1;
		p->gap = 0;
		p->open = 1;
	}
	if (ROOM(d, run)) { p->fail = 1; return 0; }
	struct bh_run *r = &d->run[d->nrun++];
	r->s = p->o;
	r->len = 0;
	r->kind = (uint8_t)kind;
	r->style = (uint8_t)(p->kind == BB_H1 ? BS_H1 : p->kind == BB_H2 ? BS_H2 : p->kind == BB_H3 ? BS_H3 : p->pre || p->mono > 0 ? BS_MONO : p->bold > 0 ? BS_BOLD : BS_TEXT);
	r->link = (int16_t)p->link;
	r->obj = -1;
	d->bl[d->nbl - 1].nrun++;
	p->fresh = kind != BR_TEXT;
	return r;
}
static void letter(struct ps *p, const char *s, int k)          /* a character (k bytes) to the page */
{
	if (p->pend && p->open && p->fresh) {   /* before a new run: a run of its own, in the link only when the link goes on */
		int32_t was = p->d->run[p->d->nrun - 1].link;
		int link = p->link;
		if (was != link) p->link = -1;
		struct bh_run *g = run_new(p, BR_TEXT);
		p->link = link;
		if (!g) return;
		*p->o++ = ' ';
		g->len = 1;
		p->pend = 0;
		p->fresh = 1;
	}
	struct bh_run *r = p->fresh || !p->open ? run_new(p, BR_TEXT) : &p->d->run[p->d->nrun - 1];
	if (!r) return;
	if (p->pend) { *p->o++ = ' '; r->len++; p->pend = 0; }
	memmove(p->o, s, (size_t)k);
	p->o += k;
	r->len += k;
	p->any = 1;
	p->d->chars++;
}
static int attr(struct ps *p, const char *name, char *o, size_t n)     /* an attribute of the tag, its entities read: 1; 0 none */
{
	const char *s = p->tag, *e = s + strlen(s);
	while (s < e && !ws(*s) && *s != '/') s++;
	while (s < e) {
		while (s < e && (ws(*s) || *s == '/')) s++;
		const char *a = s;
		while (s < e && !ws(*s) && *s != '=' && *s != '/') s++;
		size_t al = (size_t)(s - a);
		if (!al) { if (s < e) s++; continue; }
		const char *q = s;
		while (q < e && ws(*q)) q++;
		const char *v = s, *ve = s;
		if (q < e && *q == '=') {
			q++;
			while (q < e && ws(*q)) q++;
			if (q < e && (*q == '"' || *q == '\'')) { v = q + 1; ve = memchr(v, *q, (size_t)(e - v)); if (!ve) ve = e; s = ve < e ? ve + 1 : e; }
			else { v = q; while (q < e && !ws(*q)) q++; ve = s = q; }
		}
		if (al == strlen(name) && starts(a, a + al, name)) {
			size_t k = 0;
			while (v < ve && ws(*v)) v++;
			while (ve > v && ws(ve[-1])) ve--;
			while (v < ve && k + 5 < n) {
				uint32_t c;
				int m = *v == '&' ? entity(v, ve, &c) : 0;
				if (m) { k += (size_t)utf8(o + k, c); v += m; }
				else { if (*v != '\n' && *v != '\r') o[k++] = *v; v++; }
			}
			while (k && v < ve && ((unsigned char)*v & 0xC0) == 0x80 && ((unsigned char)o[k - 1] & 0x80)) if ((unsigned char)o[--k] >= 0xC0) break;
			o[k] = 0;
			return 1;
		}
	}
	if (n) o[0] = 0;
	return 0;
}
static char *keep(struct ps *p, const char *s)                  /* a string of the tag into the text (it is shorter than the tag) */
{
	size_t k = strlen(s) + 1;
	if (k == 1) return NONE;
	char *r = p->o;
	memcpy(r, s, k);
	p->o += k;
	p->fresh = 1;
	return r;
}
static int number(const char *s) { int v = 0; while (*s >= '0' && *s <= '9' && v < 3000) v = v * 10 + *s++ - '0'; return *s == '%' ? 0 : v; }
static struct bh_obj *object(struct ps *p, int kind)
{
	struct bh_doc *d = p->d;
	if (p->fail || ROOM(d, obj)) { p->fail = 1; return 0; }
	struct bh_obj *b = &d->obj[d->nobj];
	memset(b, 0, sizeof *b);
	b->kind = (uint8_t)kind;
	b->form = (int16_t)p->form;
	b->name = b->value = NONE;
	if (kind != BO_HIDDEN) {
		if (p->pend && p->any) { struct bh_run *g = run_new(p, BR_TEXT); if (g) { *p->o++ = ' '; g->len = 1; } }
		p->pend = 0;
		struct bh_run *r = run_new(p, BR_OBJ);
		if (!r) return 0;
		r->obj = (int16_t)d->nobj;
		p->any = 1;
	}
	d->nobj++;
	return b;
}
static int blocky(const char *t)
{
	static const char *const B[] = { "address", "article", "aside", "body", "center", "dd", "details", "dialog", "div", "dl", "dt", "fieldset", "figcaption", "figure",
		"footer", "form", "header", "html", "legend", "main", "nav", "section", "summary", "tbody", "tfoot", "thead", "caption" };
	for (size_t i = 0; i < sizeof B / sizeof B[0]; i++) if (!strcmp(B[i], t)) return 1;
	return 0;
}
static void select_end(struct ps *p)
{
	if (p->sel < 0) return;
	if (p->d->obj[p->sel].nopt) *p->o++ = 0;                /* the last label's end */
	p->sel = -1;
	p->pend = 0;
	p->fresh = 1;
}
static void tag_do(struct ps *p, const char *t, int end)
{
	struct bh_doc *d = p->d;
	char v[TAGMAX + 8];
	int h = t[0] == 'h' && t[1] >= '1' && t[1] <= '6' && !t[2] ? t[1] - '0' : 0;
	if (p->sel >= 0) {
		struct bh_obj *b = &d->obj[p->sel];
		if (!strcmp(t, "option") && !end) {
			if (b->nopt) *p->o++ = 0;
			if (attr(p, "selected", v, sizeof v)) b->opt = b->nopt;
			if (!attr(p, "value", v, sizeof v)) strcpy(v, "\1");
			size_t k = strlen(v) + 1;
			memcpy(p->o, v, k);
			p->o += k;
			b->nopt++;
			p->pend = p->any = 0;
			return;
		}
		if (strcmp(t, "select") && strcmp(t, "input") && strcmp(t, "textarea") && strcmp(t, "form") && strcmp(t, "table") && strcmp(t, "p") && strcmp(t, "body")) return;
		select_end(p);
		if (!strcmp(t, "select")) { p->any = 1; return; }
	}
	if (h) {
		endb(p, 1);
		p->kind = end ? BB_P : h == 1 ? BB_H1 : h == 2 ? BB_H2 : BB_H3;
		if (!end && attr(p, "align", v, sizeof v) && same(v, "center")) p->center += 100;       /* till its end */
		else if (end && p->center >= 100) p->center -= 100;
	} else if (!strcmp(t, "p")) {
		endb(p, 1);
		if (p->center >= 100) p->center -= 100;
		if (!end && attr(p, "align", v, sizeof v) && same(v, "center")) p->center += 100;
	} else if (!strcmp(t, "br")) {
		if (p->open) { p->pend = 0; run_new(p, BR_BR); p->any = 0; }
		else p->gap = 1;
	} else if (!strcmp(t, "hr")) {
		endb(p, 0);
		int k = p->kind, pr = p->pre;
		p->kind = BB_RULE; p->pre = 0;
		run_new(p, BR_BR);
		p->kind = k; p->pre = pr;
		endb(p, 0);
	} else if (!strcmp(t, "ul") || !strcmp(t, "ol") || !strcmp(t, "menu") || !strcmp(t, "dir")) {
		endb(p, p->nl == 0 || (end && p->nl == 1));
		if (end) { if (p->nl) p->nl--; }
		else if (p->nl < NLIST) {
			p->list[p->nl].num = t[0] == 'o';
			p->list[p->nl].n = (int16_t)(attr(p, "start", v, sizeof v) && number(v) ? number(v) - 1 : 0);
			p->nl++;
		}
	} else if (!strcmp(t, "li")) {
		endb(p, 0);
		p->point = -1;
		if (!end) p->point = p->nl && p->list[p->nl - 1].num ? ++p->list[p->nl - 1].n : 0;
	} else if (!strcmp(t, "blockquote")) {
		endb(p, 1);
		if (!end) p->quote++; else if (p->quote) p->quote--;
	} else if (!strcmp(t, "pre") || !strcmp(t, "listing") || !strcmp(t, "xmp")) {
		endb(p, 1);
		p->pre = !end;
	} else if (!strcmp(t, "td") || !strcmp(t, "th")) {
		if (!end && p->any) { p->pend = 0; run_new(p, BR_GAP); p->any = 0; }
		p->bold -= p->th && p->bold;
		p->th = !end && t[1] == 'h';
		p->bold += p->th;
		p->fresh = 1;
	} else if (!strcmp(t, "tr") || !strcmp(t, "table")) {
		p->bold -= p->th && p->bold;
		p->th = 0;
		endb(p, t[1] == 'a');
	} else if (!strcmp(t, "b") || !strcmp(t, "strong")) {
		if (!end) p->bold++; else if (p->bold) p->bold--;
		p->fresh = 1;
	} else if (!strcmp(t, "code") || !strcmp(t, "tt") || !strcmp(t, "kbd") || !strcmp(t, "samp")) {
		if (!end) p->mono++; else if (p->mono) p->mono--;
		p->fresh = 1;
	} else if (!strcmp(t, "a")) {
		p->link = -1;
		p->fresh = 1;
		if (!end && attr(p, "href", v, sizeof v) && v[0] && v[0] != '#' && !starts(v, v + strlen(v), "javascript:") && !ROOM(d, link)) {
			d->link[d->nlink] = keep(p, v);
			p->link = d->nlink++;
		}
	} else if (!strcmp(t, "img") && !end) {
		struct bh_obj *b;
		if (!attr(p, "src", v, sizeof v) || !v[0] || starts(v, v + strlen(v), "data:")) return;
		char x[16];
		int w = attr(p, "width", x, sizeof x) ? number(x) : 0, hh = attr(p, "height", x, sizeof x) ? number(x) : 0;
		if ((w && w < 3) || (hh && hh < 3)) return;     /* a counter's dot */
		if (!(b = object(p, BO_IMG))) return;
		b->w = (int16_t)w; b->h = (int16_t)hh;
		b->name = keep(p, v);
		if (attr(p, "alt", v, sizeof v)) b->value = keep(p, v);
	} else if (!strcmp(t, "form")) {
		endb(p, 0);
		p->form = -1;
		if (!end && !ROOM(d, form)) {
			struct bh_form *f = &d->form[d->nform];
			f->post = attr(p, "method", v, sizeof v) && same(v, "post");
			f->action = attr(p, "action", v, sizeof v) ? keep(p, v) : NONE;
			p->form = d->nform++;
		}
	} else if (!strcmp(t, "input") && !end) {
		char ty[16];
		attr(p, "type", ty, sizeof ty);
		int k = same(ty, "hidden") ? BO_HIDDEN : same(ty, "checkbox") ? BO_CHECK : same(ty, "radio") ? BO_RADIO : same(ty, "password") ? BO_PASS
			: same(ty, "submit") || same(ty, "image") ? BO_SUBMIT : same(ty, "button") || same(ty, "reset") || same(ty, "file") ? -1 : BO_FIELD;
		struct bh_obj *b = k < 0 ? 0 : object(p, k);
		if (!b) return;
		b->on = (uint8_t)attr(p, "checked", v, sizeof v);
		if (attr(p, "size", v, sizeof v)) b->w = (int16_t)number(v);
		if (attr(p, "name", v, sizeof v)) b->name = keep(p, v);
		if (attr(p, "value", v, sizeof v)) b->value = keep(p, v);
	} else if (!strcmp(t, "select") && !end) {
		struct bh_obj *b = object(p, BO_SELECT);
		if (!b) return;
		if (attr(p, "name", v, sizeof v)) b->name = keep(p, v);
		b->opts = p->o;
		p->sel = (int)(b - d->obj);
		p->pend = p->any = 0;
	} else if (!strcmp(t, "base") && !end) { if (attr(p, "href", v, sizeof v) && !d->base[0]) d->base = keep(p, v); }
	else if (blocky(t)) {
		if (!strcmp(t, "center")) { if (!end) p->center++; else if (p->center % 100) p->center--; }
		else if (!strcmp(t, "div")) {
			if (!end) { if (p->ndiv++ < 32) p->divs = p->divs << 1 | (attr(p, "align", v, sizeof v) && same(v, "center")); }
			else if (p->ndiv && p->ndiv-- <= 32) p->divs >>= 1;
		}
		endb(p, !strcmp(t, "dl"));
	}
}
/* the text of an element that holds no tags (title, textarea, button), or is dropped: its end tag's '<', e none */
static const char *until(const char *s, const char *e, const char *t)
{
	size_t k = strlen(t);
	for (; s < e; s++) if (*s == '<' && e - s > (int32_t)k + 1 && s[1] == '/' && starts(s + 2, e, t) && (s + 2 + k == e || !((low(s[2 + k]) >= 'a' && low(s[2 + k]) <= 'z')))) return s;
	return e;
}
static char *raw_text(struct ps *p, const char *s, const char *e, int tags, int lines)
{
	char *r = p->o;
	int sp = 0;
	while (s < e) {
		uint32_t c;
		int m;
		if (tags && *s == '<') { while (s < e && *s != '>') s++; if (s < e) s++; continue; }
		if (ws(*s) && !lines) { sp = p->o > r; s++; continue; }
		if (*s == '\r') { s++; continue; }
		if (sp) { *p->o++ = ' '; sp = 0; }
		if (*s == '&' && (m = entity(s, e, &c))) { p->o += utf8(p->o, c); s += m; }
		else *p->o++ = *s++;
	}
	p->fresh = 1;
	return r;
}
int bh_parse(struct bh_doc *d, char *b, uint32_t n)
{
	memset(d, 0, sizeof *d);
	d->title = d->base = NONE;
	struct ps *p = calloc(1, sizeof *p);
	if (!p) return -1;
	p->d = d;
	p->o = b;
	p->fresh = 1;
	p->link = p->form = p->sel = p->point = -1;
	const char *s = b, *e = b + n;
	while (s < e && !p->fail) {
#ifdef WEB_TEST
		if (p->o > s) { fprintf(stderr, "webcore: the text overtook its source\n"); abort(); }
#endif
		if (*s != '<') {
			if (ws(*s)) {
				if (p->pre && p->sel < 0) {
					if (*s == '\n') { if (p->open) run_new(p, BR_BR); else if (p->gap != 1) run_new(p, BR_BR); else p->gap = 2; }
					else if (*s != '\r') { char x = ' '; int c0 = p->d->chars; letter(p, &x, 1); p->d->chars = c0; }
				} else p->pend = p->any;
				s++;
				continue;
			}
			uint32_t c;
			char x[4];
			int k, m = 0;
			if (*s == '&' && (m = entity(s, e, &c))) k = utf8(x, c);
			else { k = 1; x[0] = *s; m = 1; while (m < 4 && s + m < e && ((unsigned char)s[m] & 0xC0) == 0x80) { x[k++] = s[m++]; } }
			s += m;
			if (p->sel >= 0) {
				if (!d->obj[p->sel].nopt) continue;
				if (p->pend) { *p->o++ = ' '; p->pend = 0; }
				memcpy(p->o, x, (size_t)k);
				p->o += k;
				p->any = 1;
			} else letter(p, x, k);
			continue;
		}
		if (e - s >= 4 && !memcmp(s, "<!--", 4)) {
			for (s += 4; s < e && !(e - s >= 3 && !memcmp(s, "-->", 3)); s++) {}
			s = e - s >= 3 ? s + 3 : e;
			continue;
		}
		const char *q = s + 1;
		int end = q < e && *q == '/';
		if (end) q++;
		if (q >= e || !((low(*q) >= 'a' && low(*q) <= 'z') || *q == '!' || *q == '?')) {        /* a mere '<' */
			char x = '<';
			s++;
			if (p->sel < 0) letter(p, &x, 1);
			continue;
		}
		const char *g = q;                      /* the tag's end, past the quoted values */
		for (char qu = 0; g < e; g++) {
			if (qu) { if (*g == qu) qu = 0; }
			else if (*g == '>') break;
			else if ((*g == '"' || *g == '\'') && g > q) { const char *w = g; while (w > q && ws(w[-1])) w--; if (w[-1] == '=') qu = *g; }
		}
		if (g == e) { g = memchr(q, '>', (size_t)(e - q)); if (!g) break; }        /* a quote never closed: the first '>' */
		size_t k = (size_t)(g - q);
		put(p->tag, TAGMAX, q, k);
		s = g + 1;
		char t[16];
		size_t tl = 0;
		while (tl < 15 && p->tag[tl] && !ws(p->tag[tl]) && p->tag[tl] != '/') { t[tl] = (char)low(p->tag[tl]); tl++; }
		t[tl] = 0;
		if (!end && p->sel < 0) {
			if (!strcmp(t, "script") || !strcmp(t, "style") || !strcmp(t, "svg") || !strcmp(t, "template") || !strcmp(t, "iframe") || !strcmp(t, "object")) {
				d->scripts += t[1] == 'c';
				if (k && g[-1] == '/' && t[1] != 'c') continue;
				s = until(s, e, t);
				continue;
			}
			if (!strcmp(t, "title")) {
				const char *x = until(s, e, t);
				if (!d->title[0] && x < e) { char *r = raw_text(p, s, x, 0, 0); *p->o++ = 0; d->title = r; }
				s = x;
				continue;
			}
			if (!strcmp(t, "textarea") || !strcmp(t, "button")) {
				const char *x = until(s, e, t);
				char v[TAGMAX + 8], ty[16];
				attr(p, "type", ty, sizeof ty);
				struct bh_obj *o = t[0] == 'b' && (same(ty, "button") || same(ty, "reset")) ? 0 : object(p, t[0] == 'b' ? BO_SUBMIT : BO_AREA);
				if (o && attr(p, "name", v, sizeof v)) o->name = keep(p, v);
				if (o && x < e) { char *r = raw_text(p, s, x, t[0] == 'b', t[0] == 't'); *p->o++ = 0; o->value = r; }
				s = x;
				continue;
			}
		}
		tag_do(p, t, end);
	}
	select_end(p);
	d->cut = p->fail;
	*p->o = 0;
	free(p);
	return 0;
}
void bh_free(struct bh_doc *d)
{
	free(d->bl); free(d->run); free(d->obj); free(d->form); free(d->link); free(d->row); free(d->seg);
	memset(d, 0, sizeof *d);
}
int bh_needs_scripts(const struct bh_doc *d) { return d->scripts > 0 && d->chars < 60 && d->nlink < 3; }

/* ---------------------------------------------------------------- rows */
static int32_t style_h(int st) { return st == BS_H1 ? 34 : st == BS_H2 ? 28 : st == BS_H3 ? 24 : st == BS_MONO ? 17 : 19; }
struct lay {
	struct bh_doc *d;
	const struct bh_block *b;
	int32_t width, x, h, y, indent;
	int first, fail;
	int32_t seg0;
};
static void row_end(struct lay *l, int force)                   /* the segments since seg0: a row */
{
	struct bh_doc *d = l->d;
	if (d->nseg == l->seg0 && !force) return;
	if (room((void **)&d->row, d->nrow, &d->crow, sizeof *d->row, 200000)) { l->fail = 1; return; }
	struct bh_row *r = &d->row[d->nrow++];
	int kind = l->b->kind;
	r->y = l->y;
	r->seg = l->seg0;
	r->nseg = (int16_t)(d->nseg - l->seg0);
	r->h = (int16_t)(l->h ? l->h : style_h(kind == BB_H1 ? BS_H1 : kind == BB_H2 ? BS_H2 : kind == BB_H3 ? BS_H3 : kind == BB_PRE ? BS_MONO : BS_TEXT));
	r->indent = (int16_t)l->indent;
	r->num = l->first ? l->b->num : -1;
	r->kind = (uint8_t)kind;
	r->quote = l->b->quote;
	if (l->b->center && r->nseg) {
		int32_t by = (l->width - l->x) / 2;
		if (by > 0) for (int32_t i = l->seg0; i < d->nseg; i++) d->seg[i].x = (int16_t)(d->seg[i].x + by);
	}
	l->y += r->h;
	l->first = 0;
	l->seg0 = d->nseg;
	l->x = l->indent;
	l->h = 0;
}
static void seg_add(struct lay *l, const struct bh_run *r, const char *s, int32_t n, int32_t w, int32_t h)
{
	struct bh_doc *d = l->d;
	struct bh_seg *g = d->nseg > l->seg0 ? &d->seg[d->nseg - 1] : 0;
	if (h > l->h) l->h = h;
	if (g && r->kind == BR_TEXT && g->obj < 0 && g->s + g->len == s && g->style == r->style && g->link == r->link && g->x + g->w == l->x) { g->len += n; g->w = (int16_t)(g->w + w); l->x += w; return; }
	if (room((void **)&d->seg, d->nseg, &d->cseg, sizeof *d->seg, 400000)) { l->fail = 1; return; }
	g = &d->seg[d->nseg++];
	g->s = s; g->len = n; g->x = (int16_t)l->x; g->w = (int16_t)w;
	g->link = r->link; g->obj = r->obj; g->style = r->style;
	l->x += w;
}
static void obj_size(struct bh_obj *o, int32_t max, bh_width_fn wf, void *ctx)
{
	int32_t w = o->w, h = 24;
	switch (o->kind) {
	case BO_IMG:
		h = o->h;
		if (!w || !h) { if (!w && !h) h = 24; if (!w) w = 160; if (!h) h = w * 3 / 4; }
		if (w > max) { h = h * max / w; w = max; }
		if (h < 3) h = 3;
		break;
	case BO_FIELD: case BO_PASS: w = (w ? w : 20) * 8 + 14; break;
	case BO_AREA: w = 400; h = 80; break;
	case BO_CHECK: case BO_RADIO: w = h = 16; break;
	case BO_SUBMIT: w = wf(ctx, BS_TEXT, o->value[0] ? o->value : "OK", o->value[0] ? (int32_t)strlen(o->value) : 2) + 30; break;
	case BO_SELECT:
		w = 40;
		for (int i = 0; i < o->nopt; i++) { const char *t = o->opts; for (int k = 0; k < 2 * i + 1; k++) t += strlen(t) + 1; int32_t x = wf(ctx, BS_TEXT, t, (int32_t)strlen(t)); if (x > w) w = x; if (i == 60) break; }
		w += 34;
		break;
	}
	o->dw = (int16_t)(w > max ? max : w);
	o->dh = (int16_t)h;
}
int bh_lay(struct bh_doc *d, int32_t width, bh_width_fn wf, void *ctx)
{
	struct lay l = { .d = d, .width = width };
	if (width < 40) width = l.width = 40;
	d->nrow = d->nseg = 0;
	for (int32_t bi = 0; bi < d->nbl && !l.fail; bi++) {
		const struct bh_block *b = &d->bl[bi];
		int lv = b->level > 8 ? 8 : b->level;
		l.b = b;
		l.indent = lv * 20 + b->quote * 14;
		if (l.indent > width / 2) l.indent = width / 2;
		l.x = l.indent;
		l.h = 0;
		l.first = 1;
		l.seg0 = d->nseg;
		if (b->gap) l.y += 8;
		if (b->kind == BB_RULE) { l.h = 13; row_end(&l, 1); continue; }
		int32_t ri = b->run, re = b->run + b->nrun, at = 0;     /* the place: a run, a byte in it */
		while (ri < re && !l.fail) {
			const struct bh_run *r = &d->run[ri];
			if (r->kind == BR_BR) { row_end(&l, 1); ri++; at = 0; continue; }
			if (r->kind == BR_GAP) { if (l.x > l.indent) l.x += 20; if (l.x > width) row_end(&l, 0); ri++; at = 0; continue; }
			if (r->kind == BR_OBJ) {
				struct bh_obj *o = &d->obj[r->obj];
				obj_size(o, width - l.indent, wf, ctx);
				if (l.x + o->dw > width && l.x > l.indent) row_end(&l, 0);
				seg_add(&l, r, "", 0, o->dw, o->dh + 6);
				ri++; at = 0;
				continue;
			}
			if (at >= r->len) { ri++; at = 0; continue; }
			if (b->kind == BB_PRE) {        /* as it is, cut by characters */
				int32_t n = r->len - at, w = wf(ctx, r->style, r->s + at, n);
				if (l.x + w > width) {
					int32_t k = 0, c1 = wf(ctx, r->style, "0", 1), left = c1 > 0 ? (width - l.x) / c1 : 1;
					if (left < 1 && l.x > l.indent) { row_end(&l, 0); continue; }
					if (left < 1) left = 1;
					while (k < n && left-- > 0) { k++; while (k < n && ((unsigned char)r->s[at + k] & 0xC0) == 0x80) k++; }
					n = k;
					w = wf(ctx, r->style, r->s + at, n);
				}
				seg_add(&l, r, r->s + at, n, w, style_h(r->style));
				at += n;
				if (at < r->len) row_end(&l, 0);
				continue;
			}
			/* a word: up to a space, over the runs it goes on in */
			int sp = r->s[at] == ' ';
			if (sp && l.x == l.indent) { at++; continue; }         /* none at a row's start */
			int32_t w = 0, i = ri, a = at + sp;
			if (sp && a >= r->len) {                        /* the space ends the run: with the next word, if it fits */
				int32_t w1 = wf(ctx, r->style, " ", 1);
				if (l.x + w1 > width) { row_end(&l, 0); at++; continue; }
				seg_add(&l, r, r->s + at, 1, w1, 0);
				at++;
				continue;
			}
			int32_t wsp = sp ? wf(ctx, r->style, " ", 1) : 0;
			for (; i < re && d->run[i].kind == BR_TEXT; i++, a = 0) {
				const struct bh_run *q = &d->run[i];
				int32_t z = a;
				while (z < q->len && q->s[z] != ' ') z++;
				if (z > a) w += wf(ctx, q->style, q->s + a, z - a);
				if (z < q->len) break;
			}
			if (l.x + wsp + w > width && l.x > l.indent) { row_end(&l, 0); at += sp; continue; }
			if (sp) { seg_add(&l, r, r->s + at, 1, wsp, style_h(r->style)); at++; }
			for (;;) {                                      /* its pieces */
				const struct bh_run *q = &d->run[ri];
				int32_t z = at;
				while (z < q->len && q->s[z] != ' ') z++;
				while (at < z && !l.fail) {
					int32_t n = z - at, pw = wf(ctx, q->style, q->s + at, n);
					if (l.x + pw > width) {         /* longer than a row: cut where it ends */
						int32_t lo = 0, k = 0;
						while (k < n) {
							int32_t m = k + 1;
							while (m < n && ((unsigned char)q->s[at + m] & 0xC0) == 0x80) m++;
							if (l.x + wf(ctx, q->style, q->s + at, m) > width) { if (!lo && l.x == l.indent) lo = m; break; }
							lo = k = m;
						}
						if (!lo) { row_end(&l, 0); continue; }
						n = lo;
						pw = wf(ctx, q->style, q->s + at, n);
					}
					seg_add(&l, q, q->s + at, n, pw, style_h(q->style));
					at += n;
					if (at < z) row_end(&l, 0);
				}
				if (z < q->len || ri + 1 >= re || d->run[ri + 1].kind != BR_TEXT) break;
				ri++;
				at = 0;
			}
			if (at >= d->run[ri].len) { ri++; at = 0; }
		}
		row_end(&l, 0);
	}
	d->height = l.y;
	return l.fail ? -1 : 0;
}
int32_t bh_row_at(const struct bh_doc *d, int32_t y)
{
	int32_t lo = 0, hi = d->nrow - 1, r = -1;
	while (lo <= hi) { int32_t m = (lo + hi) / 2; if (d->row[m].y <= y) { r = m; lo = m + 1; } else hi = m - 1; }
	return r;
}
const struct bh_seg *bh_seg_at(const struct bh_doc *d, int32_t x, int32_t y)
{
	int32_t i = bh_row_at(d, y);
	if (i < 0 || y >= d->row[i].y + d->row[i].h) return 0;
	for (int32_t k = d->row[i].seg; k < d->row[i].seg + d->row[i].nseg; k++) if (x >= d->seg[k].x && x < d->seg[k].x + d->seg[k].w) return &d->seg[k];
	return 0;
}

/* ---------------------------------------------------------------- a form's query */
const char *bh_option(const struct bh_obj *o, int k, const char **value)
{
	if (o->kind != BO_SELECT || k < 0 || k >= o->nopt) return 0;
	const char *t = o->opts;
	while (k--) { t += strlen(t) + 1; t += strlen(t) + 1; }
	const char *lb = t + strlen(t) + 1;
	if (value) *value = t[0] == 1 && !t[1] ? lb : t;
	return lb;
}
struct qs { char *p; size_t o, n; int cs, over; };
static void q_raw(struct qs *q, const char *s) { for (; *s; s++) if (q->o + 1 < q->n) q->p[q->o++] = *s; else q->over = 1; }
static void q_byte(struct qs *q, unsigned c)
{
	char t[4] = { (char)c, 0, 0, 0 };
	if (c == ' ') t[0] = '+';
	else if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '*')) {
		t[0] = '%'; t[1] = "0123456789ABCDEF"[c >> 4 & 15]; t[2] = "0123456789ABCDEF"[c & 15];
	}
	q_raw(q, t);
}
static void q_text(struct qs *q, const char *s)
{
	const char *e = s + strlen(s);
	uint32_t cp;
	for (int k; s < e; s += k) {
		if (!(k = seq(s, e, &cp))) { k = 1; continue; }
		if (cp == '\n') { q_byte(q, 13); q_byte(q, 10); continue; }
		if (cp < 0x80 || q->cs == BC_UTF8 || q->cs == BC_NONE) { for (int i = 0; i < k; i++) q_byte(q, (unsigned char)s[i]); continue; }
		unsigned c = q->cs == BC_1252 && cp >= 0xA0 && cp < 0x100 ? cp : 0;
		const uint16_t *t = q->cs == BC_1251 ? C1251 : q->cs == BC_KOI8 ? KOI8 : C1252;
		for (unsigned i = 0; !c && i < (q->cs == BC_1252 ? 32u : 128u); i++) if (t[i] == cp) c = 128 + i;
		if (c) { q_byte(q, c); continue; }
		char num[16], *w = num + sizeof num;            /* not in that charset: as the browsers do, &#1234; */
		*--w = 0;
		*--w = ';';
		do *--w = (char)('0' + cp % 10); while (cp /= 10);
		*--w = '#';
		*--w = '&';
		for (; *w; w++) q_byte(q, (unsigned char)*w);
	}
}
int bh_query(const struct bh_doc *d, int form, int submit, int cs, char *out, size_t n)
{
	struct qs q = { out, 0, n, cs, 0 };
	for (int i = 0; i < d->nobj; i++) {
		const struct bh_obj *o = &d->obj[i];
		const char *v = o->value;
		if (o->form != form || o->kind == BO_IMG || !o->name[0]) continue;
		if ((o->kind == BO_CHECK || o->kind == BO_RADIO) && !o->on) continue;
		if ((o->kind == BO_CHECK || o->kind == BO_RADIO) && !v[0]) v = "on";
		if (o->kind == BO_SUBMIT && i != submit) continue;
		if (o->kind == BO_SELECT && !bh_option(o, o->opt, &v)) continue;
		if (q.o) q_raw(&q, "&");
		q_text(&q, o->name);
		q_raw(&q, "=");
		q_text(&q, v);
	}
	if (n) out[q.o] = 0;
	return q.over ? -1 : (int)q.o;
}

/* ---------------------------------------------------------------- GIF */
struct lzw { uint16_t pre[4096]; uint8_t suf[4096], stk[4097]; };
struct sub { const uint8_t *b; uint32_t i, n, left, acc; int bits; };  /* the data sub-blocks as a stream of codes */
static int code_of(struct sub *s, int size)
{
	while (s->bits < size) {
		if (!s->left) { if (s->i >= s->n || !(s->left = s->b[s->i++])) return -1; }
		if (s->i >= s->n) return -1;
		s->acc |= (uint32_t)s->b[s->i++] << s->bits;
		s->bits += 8;
		s->left--;
	}
	int c = (int)(s->acc & ((1u << size) - 1));
	s->acc >>= size;
	s->bits -= size;
	return c;
}
int bh_gif(const uint8_t *b, uint32_t n, uint16_t bg, int *pw, int *ph, uint16_t **px)
{
	if (n < 13 || memcmp(b, "GIF8", 4)) return -1;
	uint32_t w = b[6] | (uint32_t)b[7] << 8, h = b[8] | (uint32_t)b[9] << 8, i = 13;
	const uint8_t *gct = 0, *ct;
	uint32_t ng = 0, nc;
	int clear = -1;                         /* the transparent colour */
	if (b[10] & 0x80) { ng = 2u << (b[10] & 7); gct = b + i; i += 3 * ng; }
	if (!w || !h || w > 4096 || h > 4096 || w * h > 1000000u) return -1;
	for (;;) {
		if (i + 10 > n) return -1;
		if (b[i] == 0x2C) break;
		if (b[i] != 0x21) return -1;
		if (b[i + 1] == 0xF9 && b[i + 2] >= 4) clear = b[i + 3] & 1 ? b[i + 6] : -1;
		for (i += 2; i < n && b[i]; i += b[i] + 1u) ;
		i++;
	}
	uint32_t x0 = b[i + 1] | (uint32_t)b[i + 2] << 8, y0 = b[i + 3] | (uint32_t)b[i + 4] << 8;
	uint32_t iw = b[i + 5] | (uint32_t)b[i + 6] << 8, ih = b[i + 7] | (uint32_t)b[i + 8] << 8;
	int fl = b[i + 9];
	i += 10;
	ct = gct;
	nc = ng;
	if (fl & 0x80) { nc = 2u << (fl & 7); ct = b + i; i += 3 * nc; }
	if (!ct || i >= n || !iw || !ih || b[i] < 1 || b[i] > 8) return -1;
	int min = b[i++], size = min + 1, cc = 1 << min, next = cc + 2, old = -1, first = 0, c;
	uint16_t *o = malloc(w * h * 2);
	struct lzw *z = malloc(sizeof *z);
	if (!o || !z) { free(o); free(z); return -1; }
	for (uint32_t k = 0; k < w * h; k++) o[k] = bg;
	uint16_t pal[256];
	for (uint32_t k = 0; k < 256; k++) { const uint8_t *q = ct + 3 * k; pal[k] = k < nc ? (uint16_t)((q[0] & 0xF8) << 8 | (q[1] & 0xFC) << 3 | q[2] >> 3) : 0; }
	struct sub s = { b, i, n, 0, 0, 0 };
	uint32_t x = 0, y = 0, step = fl & 0x40 ? 8 : 1, pass = 0;
	while ((c = code_of(&s, size)) >= 0 && c != cc + 1) {
		if (c == cc) { size = min + 1; next = cc + 2; old = -1; continue; }
		int in = c, sp = 0;
		if (c > next || (c == next && old < 0) || (old < 0 && c > cc)) break;   /* broken */
		if (c == next) { z->stk[sp++] = (uint8_t)first; c = old; }
		while (c > cc + 1) { z->stk[sp++] = z->suf[c]; c = z->pre[c]; }
		z->stk[sp++] = (uint8_t)(first = c);
		if (old >= 0 && next < 4096) {
			z->pre[next] = (uint16_t)old;
			z->suf[next++] = (uint8_t)first;
			if (next == 1 << size && size < 12) size++;
		}
		old = in;
		while (sp && y < ih) {
			int v = z->stk[--sp];
			if (v != clear && x0 + x < w && y0 + y < h) o[(y0 + y) * w + x0 + x] = pal[v];
			if (++x < iw) continue;
			x = 0;
			y += step;
			while (y >= ih && step > 1) { static const uint8_t from[] = { 4, 2, 1 }, by[] = { 8, 4, 2 }; if (pass > 2) break; y = from[pass]; step = by[pass++]; }
		}
		if (y >= ih) break;
	}
	free(z);
	*pw = (int)w;
	*ph = (int)h;
	*px = o;
	return 0;
}
