/* Malvina OS: «Норка» (Burrow, О37): the part built on the PC too (burrowcore.h; tests/o37burrow) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "burrowcore.h"

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int prefix(const char *s, const char *p) { while (*p) if (lower(*s++) != *p++) return 0; return 1; }
static int hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
static void put(char *out, size_t n, const char *s, size_t k)       /* zero-ended, cut */
{
	if (!n) return;
	if (k >= n) k = n - 1;
	memcpy(out, s, k);
	out[k] = 0;
}
static void decode(char *d, size_t n, const char *s, size_t k)      /* %XX */
{
	size_t o = 0;
	for (size_t i = 0; i < k && o + 1 < n; i++) {
		if (s[i] == '%' && i + 2 < k + 0 && hexv(s[i + 1]) >= 0 && hexv(s[i + 2]) >= 0) { d[o++] = (char)(hexv(s[i + 1]) * 16 + hexv(s[i + 2])); i += 2; }
		else d[o++] = s[i];
	}
	if (n) d[o] = 0;
}
static size_t encode(char *d, size_t n, const char *s)              /* %, controls, spaces in a Gopher selector */
{
	size_t o = 0;
	for (; *s && o + 4 < n; s++) {
		unsigned char c = (unsigned char)*s;
		if (c == '%' || c <= ' ' || c == 127) o += (size_t)snprintf(d + o, n - o, "%%%02X", c);
		else d[o++] = (char)c;
	}
	if (n) d[o] = 0;
	return o;
}

int bu_parse(const char *s, struct bu_url *u)
{
	memset(u, 0, sizeof *u);
	while (*s == ' ' || *s == '\t') s++;
	size_t L = strlen(s);
	while (L && (s[L - 1] == ' ' || s[L - 1] == '\t' || s[L - 1] == '\r' || s[L - 1] == '\n')) L--;
	if (!L || (L == 11 && prefix(s, "about:start")) || (L == 6 && prefix(s, "about:"))) { u->scheme = BU_START; return 0; }
	const char *p = s;
	if (prefix(s, "gopher://")) { u->scheme = BU_GOPHER; u->port = 70; p += 9; }
	else if (prefix(s, "gemini://")) { u->scheme = BU_GEMINI; u->port = 1965; p += 9; }
	else if (prefix(s, "http://")) { u->scheme = BU_HTTP; u->port = 80; p += 7; }
	else if (prefix(s, "https://")) { u->scheme = BU_HTTPS; u->port = 443; p += 8; }
	else {
		const char *q = s;               /* "name:" not followed by a port's digit: another scheme (mailto:, ftp://) */
		while (q < s + L && ((lower(*q) >= 'a' && lower(*q) <= 'z') || *q == '+' || *q == '-' || *q == '.')) q++;
		if (q > s && q < s + L && *q == ':' && !(q + 1 < s + L && q[1] >= '0' && q[1] <= '9')) { u->scheme = BU_OTHER; return 0; }
		u->scheme = BU_GOPHER; u->port = 70;      /* "host/1/sel": Gopher, as most clients */
	}
	const char *e = s + L, *h = p;
	while (p < e && *p != '/' && *p != '?' && *p != ':') p++;
	if (p == h || (size_t)(p - h) >= sizeof u->host) return -1;
	put(u->host, sizeof u->host, h, (size_t)(p - h));
	for (char *c = u->host; *c; c++) { *c = (char)lower(*c); if (*c == ' ' || *c == '\t') return -1; }
	if (p < e && *p == ':') {
		int port = 0;
		for (p++; p < e && *p >= '0' && *p <= '9'; p++) { port = port * 10 + (*p - '0'); if (port > 65535) return -1; }
		if (!port || (p < e && *p != '/' && *p != '?')) return -1;
		u->port = port;
	}
	if (u->scheme == BU_GOPHER) {
		u->type = '1';
		if (p < e && *p == '/') p++;
		if (p < e) {
			u->type = *p++;
			const char *t = p;
			while (t + 2 < e && !(t[0] == '%' && t[1] == '0' && t[2] == '9')) t++;
			if (t + 2 < e) { decode(u->path, sizeof u->path, p, (size_t)(t - p)); decode(u->query, sizeof u->query, t + 3, (size_t)(e - t - 3)); }
			else decode(u->path, sizeof u->path, p, (size_t)(e - p));
		}
		return 0;
	}
	const char *q = p;
	while (q < e && *q != '?') q++;
	if (q == p) strcpy(u->path, "/");
	else { if (*p != '/') return -1; put(u->path, sizeof u->path, p, (size_t)(q - p)); }
	if (q < e) put(u->query, sizeof u->query, q + 1, (size_t)(e - q - 1));
	return 0;
}

void bu_format(const struct bu_url *u, char *out, size_t n)
{
	char port[8] = "";
	int def = u->scheme == BU_GOPHER ? 70 : u->scheme == BU_GEMINI ? 1965 : u->scheme == BU_HTTP ? 80 : 443;
	if (u->port && u->port != def) snprintf(port, sizeof port, ":%d", u->port);
	if (u->scheme == BU_START) { put(out, n, "", 0); return; }
	if (u->scheme == BU_GOPHER) {
		char sel[BU_URL * 3 / 2], qu[BU_URL * 3 / 2];
		encode(sel, sizeof sel, u->path);
		encode(qu, sizeof qu, u->query);
		if (u->type == '1' && !u->path[0] && !u->query[0]) snprintf(out, n, "gopher://%s%s/", u->host, port);
		else snprintf(out, n, "gopher://%s%s/%c%s%s%s", u->host, port, u->type, sel, u->query[0] ? "%09" : "", qu);
		return;
	}
	const char *sc = u->scheme == BU_GEMINI ? "gemini" : u->scheme == BU_HTTP ? "http" : "https";
	snprintf(out, n, "%s://%s%s%s%s%s", sc, u->host, port, u->path, u->query[0] ? "?" : "", u->query);
}

/* RFC 3986 5.2.4: the dots out of a path, in place */
static void dots(char *p)
{
	char *o = p, *i = p;
	while (*i) {
		if (!strncmp(i, "../", 3)) i += 3;
		else if (!strncmp(i, "./", 2)) i += 2;
		else if (!strncmp(i, "/./", 3)) i += 2;
		else if (!strcmp(i, "/.")) { i[1] = 0; }
		else if (!strncmp(i, "/../", 4) || !strcmp(i, "/..")) {
			i += 3;
			if (!*i) { *--i = '/'; }
			while (o > p && *--o != '/') {}
			*o = 0;
		} else if (!strcmp(i, ".") || !strcmp(i, "..")) i += strlen(i);
		else { do *o++ = *i++; while (*i && *i != '/'); }
	}
	*o = 0;
}
int bu_resolve(const char *base, const char *ref, char *out, size_t n)
{
	while (*ref == ' ' || *ref == '\t') ref++;
	for (const char *c = ref; *c && *c != '/' && *c != '?' && *c != '#'; c++)
		if (*c == ':') { put(out, n, ref, strlen(ref)); return 0; }        /* a scheme: as it is */
	struct bu_url b;
	if (bu_parse(base, &b) || (b.scheme != BU_GEMINI && b.scheme != BU_HTTP && b.scheme != BU_HTTPS)) return -1;
	const char *sc = b.scheme == BU_GEMINI ? "gemini" : b.scheme == BU_HTTP ? "http" : "https";
	char port[8] = "";
	int def = b.scheme == BU_GEMINI ? 1965 : b.scheme == BU_HTTP ? 80 : 443;
	if (b.port != def) snprintf(port, sizeof port, ":%d", b.port);
	if (ref[0] == '/' && ref[1] == '/') { snprintf(out, n, "%s:%s", sc, ref); return 0; }
	static char path[BU_URL * 2];
	const char *q = 0;
	size_t rl = strcspn(ref, "#");
	char r[BU_URL];
	put(r, sizeof r, ref, rl);
	if (!r[0]) { bu_format(&b, out, n); return 0; }
	if (r[0] == '?') { snprintf(out, n, "%s://%s%s%s%s", sc, b.host, port, b.path, r); return 0; }
	char *qm = strchr(r, '?');
	if (qm) { *qm = 0; q = qm + 1; }
	if (r[0] == '/') snprintf(path, sizeof path, "%s", r);
	else {
		snprintf(path, sizeof path, "%s", b.path);
		char *sl = strrchr(path, '/');
		if (sl) sl[1] = 0; else strcpy(path, "/");
		strncat(path, r, sizeof path - strlen(path) - 1);
	}
	dots(path);
	if (!path[0]) strcpy(path, "/");
	snprintf(out, n, "%s://%s%s%s%s%s", sc, b.host, port, path, q ? "?" : "", q ? q : "");
	return 0;
}

int bu_request(const struct bu_url *u, char *out, size_t n)
{
	if (u->scheme == BU_GOPHER) {
		if (u->query[0]) snprintf(out, n, "%s\t%s\r\n", u->path, u->query);
		else snprintf(out, n, "%s\r\n", u->path);
		return 0;
	}
	if (u->scheme != BU_GEMINI) return -1;
	char t[2 * BU_URL + 200];
	bu_format(u, t, sizeof t);
	if (strlen(t) > 1024) return -1;                 /* the protocol's limit */
	snprintf(out, n, "%s\r\n", t);
	return 0;
}

static char *field(char **p)                    /* up to the next tab (cut there) */
{
	char *s = *p, *t = s ? strchr(s, '\t') : 0;
	if (t) { *t = 0; *p = t + 1; } else *p = 0;
	return s ? s : (char *)"";
}
int bu_menu(char *b, uint32_t n, struct bu_item *it, int max)
{
	int k = 0;
	char *e = b + n;
	for (char *ln = b; ln < e && k < max;) {
		char *nl = memchr(ln, '\n', (size_t)(e - ln)), *end = nl ? nl : e;
		if (end > ln && end[-1] == '\r') end--;
		*end = 0;
		if (!strcmp(ln, ".")) break;
		struct bu_item *i = &it[k];
		if (!strchr(ln, '\t')) {               /* not a menu line: shown as text */
			i->type = 'i'; i->text = ln; i->sel = i->host = (char *)""; i->port = 0;
		} else {
			char *p = ln + 1;
			i->type = ln[0] ? ln[0] : 'i';
			i->text = field(&p);
			i->sel = field(&p);
			i->host = field(&p);
			char *pt = field(&p);
			i->port = atoi(pt);
			if (i->port <= 0 || i->port > 65535) i->port = 70;
		}
		k++;
		if (!nl) break;
		ln = nl + 1;
	}
	return k;
}
int bu_item_url(const struct bu_item *it, char *out, size_t n)
{
	if (it->type == 'i' || it->type == '3' || !it->host[0]) {
		if (it->type == 'h' && !strncmp(it->sel, "URL:", 4)) { put(out, n, it->sel + 4, strlen(it->sel + 4)); return 0; }
		return -1;
	}
	if (it->type == 'h' && !strncmp(it->sel, "URL:", 4)) { put(out, n, it->sel + 4, strlen(it->sel + 4)); return 0; }
	struct bu_url u;
	memset(&u, 0, sizeof u);
	u.scheme = BU_GOPHER;
	put(u.host, sizeof u.host, it->host, strlen(it->host));
	u.port = it->port;
	u.type = it->type;
	put(u.path, sizeof u.path, it->sel, strlen(it->sel));
	bu_format(&u, out, n);
	return 0;
}

int bu_gem_header(const char *b, uint32_t n, int *status, char *meta, size_t mn)
{
	uint32_t k = 0;
	while (k + 1 < n && !(b[k] == '\r' && b[k + 1] == '\n')) { if (k > 1029) return -1; k++; }
	if (k + 1 >= n) return n > 1031 ? -1 : 0;
	if (k < 2 || b[0] < '1' || b[0] > '6' || b[1] < '0' || b[1] > '9' || (k > 2 && b[2] != ' ')) return -1;
	*status = (b[0] - '0') * 10 + b[1] - '0';
	uint32_t m = k > 3 ? 3 : k;
	put(meta, mn, b + m, k - m);
	return (int)k + 2;
}

int bu_file_type(char t) { return t && strchr("95s;d46", t) != 0; }
int bu_file_meta(const char *meta) { return meta[0] && strncmp(meta, "text/", 5) && strncmp(meta, "image/", 6); }
uint32_t bu_meta_size(const char *meta)
{
	for (const char *s = meta; (s = strchr(s, ';')) != 0;) {
		s++;
		while (*s == ' ') s++;
		if (strncmp(s, "size=", 5)) continue;
		uint32_t v = 0;
		for (s += 5; *s >= '0' && *s <= '9'; s++) {
			if (v > 400000000u) return 0;           /* past FAT's 4 GB: not to be believed */
			v = v * 10 + (uint32_t)(*s - '0');
		}
		return *s == 0 || *s == ';' || *s == ' ' ? v : 0;
	}
	return 0;
}
static int hexd(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
void bu_file_name(const struct bu_url *u, char *out, size_t n)
{
	const char *s = strrchr(u->path, '/');
	size_t k = 0;
	for (s = s ? s + 1 : u->path; *s && k + 1 < n; s++) {
		unsigned char c = (unsigned char)*s;
		if (u->scheme == BU_GEMINI && c == '%' && hexd(s[1]) >= 0 && hexd(s[2]) >= 0) { c = (unsigned char)(hexd(s[1]) * 16 + hexd(s[2])); s += 2; }
		out[k++] = c < ' ' || c == 127 || strchr("/\\:*?\"<>|", c) ? '_' : (char)c;
	}
	while (k && ((unsigned char)out[k - 1] & 0xC0) == 0x80 && k + 1 >= n) k--;      /* cut: no half of a character */
	if (k && k + 1 >= n && (unsigned char)out[k - 1] >= 0xC0) k--;
	while (k && (out[k - 1] == ' ' || out[k - 1] == '.')) k--;                      /* FAT drops them */
	out[k] = 0;
	if (!k) snprintf(out, n, "file");
}

static char *trim(char *s) { while (*s == ' ' || *s == '\t') s++; return s; }
int bu_gemtext(char *b, uint32_t n, struct bu_gline *l, int max)
{
	int k = 0, pre = 0;
	char *e = b + n;
	for (char *ln = b; ln < e && k < max;) {
		char *nl = memchr(ln, '\n', (size_t)(e - ln)), *end = nl ? nl : e;
		if (end > ln && end[-1] == '\r') end--;
		*end = 0;
		struct bu_gline *g = &l[k];
		g->url = 0;
		if (!strncmp(ln, "```", 3)) pre = !pre;
		else if (pre) { g->kind = G_PRE; g->text = ln; k++; }
		else if (!strncmp(ln, "=>", 2)) {
			char *u = trim(ln + 2), *t = u;
			while (*t && *t != ' ' && *t != '\t') t++;
			if (*t) *t++ = 0;
			t = trim(t);
			if (*u) { g->kind = G_LINK; g->url = u; g->text = *t ? t : u; }
			else { g->kind = G_TEXT; g->text = ln; }
			k++;
		}
		else if (!strncmp(ln, "###", 3)) { g->kind = G_H3; g->text = trim(ln + 3); k++; }
		else if (!strncmp(ln, "##", 2)) { g->kind = G_H2; g->text = trim(ln + 2); k++; }
		else if (ln[0] == '#') { g->kind = G_H1; g->text = trim(ln + 1); k++; }
		else if (ln[0] == '*' && ln[1] == ' ') { g->kind = G_ITEM; g->text = trim(ln + 2); k++; }
		else if (ln[0] == '>') { g->kind = G_QUOTE; g->text = trim(ln + 1); k++; }
		else { g->kind = G_TEXT; g->text = ln; k++; }
		if (!nl) break;
		ln = nl + 1;
	}
	return k;
}

/* ---------------------------------------------------------------- rows */
static int row(struct bu_page *p, const char *s, int32_t len, int style, char icon, int link, int indent)
{
	if (p->nrow == p->cap) {
		int c = p->cap ? p->cap * 2 : 256;
		struct bu_row *r = realloc(p->row, sizeof *r * (size_t)c);
		if (!r) return -1;
		p->row = r;
		p->cap = c;
	}
	struct bu_row *r = &p->row[p->nrow++];
	r->s = s; r->len = (uint16_t)(len > 65535 ? 65535 : len); r->style = (uint8_t)style; r->icon = icon;
	r->link = (int16_t)link; r->indent = (int16_t)indent;
	return 0;
}
static int ulen(const char *s, int32_t n) { int c = 0; for (int32_t i = 0; i < n; i++) c += ((unsigned char)s[i] & 0xC0) != 0x80; return c; }
/* the bytes of s that fit in w pixels, broken at a space if it can (then the space skipped by the caller) */
static int32_t fit(const char *s, int32_t n, int32_t w, int style, bu_width_fn wf, void *ctx, int words)
{
	if (wf(ctx, style, s, n) <= w) return n;
	int32_t lo = 0, hi = n;                 /* the longest prefix that fits, on a character's start */
	while (lo < hi) {
		int32_t mid = (lo + hi + 1) / 2;
		while (mid < n && ((unsigned char)s[mid] & 0xC0) == 0x80) mid++;
		if (mid > hi) mid = hi;
		if (wf(ctx, style, s, mid) <= w) lo = mid;
		else { hi = mid - 1; while (hi > 0 && ((unsigned char)s[hi] & 0xC0) == 0x80) hi--; }
	}
	if (words) for (int32_t k = lo; k > 0; k--) if (s[k] == ' ') return k;
	if (!lo) { lo = 1; while (lo < n && ((unsigned char)s[lo] & 0xC0) == 0x80) lo++; }   /* at least a character */
	return lo;
}
static int wrap(struct bu_page *p, const char *s, int32_t width, int style, char icon, int link, int indent, bu_width_fn wf, void *ctx, int words)
{
	int32_t n = (int32_t)strlen(s);
	if (!n) return row(p, s, 0, style, icon, link, indent);
	int first = 1;
	while (n > 0) {
		int32_t k = fit(s, n, width - indent, style, wf, ctx, words);
		if (row(p, s, k, style, first ? icon : 0, link, indent)) return -1;
		first = 0;
		s += k; n -= k;
		if (words) while (n > 0 && *s == ' ') { s++; n--; }
	}
	return 0;
}
int bu_lay(struct bu_page *p, int32_t width, bu_width_fn wf, void *ctx)
{
	p->nrow = 0;
	p->nlink = 0;
	if (p->kind == BU_P_MENU) {
		for (int i = 0; i < p->nitem; i++) {
			struct bu_item *it = &p->it[i];
			char t = it->type;
			int link = t != 'i' && t != '3' ? i : -1;
			if (link >= 0) p->nlink++;
			const char *s = it->text;
			if (row(p, s, (int32_t)strlen(s), link < 0 ? S_INFO : S_MLINK, link < 0 ? 0 : t, link, 26)) return -1;
		}
		return 0;
	}
	if (p->kind == BU_P_TEXT) {             /* as it is; a line longer than the window: on the next rows */
		char *s = p->text;
		while (*s) {
			char *nl = strchr(s, '\n'), *end = nl ? nl : s + strlen(s);
			if (end > s && end[-1] == '\r') end[-1] = 0;
			if (nl) *nl = 0;
			if (!strcmp(s, ".") && (!nl || !nl[1 + strspn(nl + 1, "\r\n")])) break;   /* the end mark: the last line "." */
			for (char *c = s; *c; c++) if (*c == '\t') *c = ' ';
			if (wrap(p, s, width, S_MONO, 0, -1, 10, wf, ctx, 0)) return -1;
			if (!nl) break;
			s = nl + 1;
		}
		return 0;
	}
	for (int i = 0; i < p->nitem; i++) {
		struct bu_gline *g = &p->gl[i];
		int r = 0;
		switch (g->kind) {
		case G_LINK: r = wrap(p, g->text, width, S_LINK, '>', i, 24, wf, ctx, 1); p->nlink++; break;
		case G_H1: r = wrap(p, g->text, width, S_H1, 0, -1, 0, wf, ctx, 1); break;
		case G_H2: r = wrap(p, g->text, width, S_H2, 0, -1, 0, wf, ctx, 1); break;
		case G_H3: r = wrap(p, g->text, width, S_H3, 0, -1, 0, wf, ctx, 1); break;
		case G_ITEM: r = wrap(p, g->text, width, S_ITEM, '*', -1, 20, wf, ctx, 1); break;
		case G_QUOTE: r = wrap(p, g->text, width, S_QUOTE, 0, -1, 12, wf, ctx, 1); break;
		case G_PRE: r = row(p, g->text, (int32_t)strlen(g->text), S_MONO, 0, -1, 10); break;
		default: r = wrap(p, g->text, width, S_TEXT, 0, -1, 0, wf, ctx, 1);
		}
		if (r) return -1;
	}
	(void)ulen;
	return 0;
}
int bu_link_url(const struct bu_page *p, const char *base, int link, char *out, size_t n)
{
	if (link < 0 || link >= p->nitem) return -1;
	if (p->kind == BU_P_MENU) return bu_item_url(&p->it[link], out, n);
	if (p->kind == BU_P_GEMTEXT && p->gl[link].kind == G_LINK) return bu_resolve(base, p->gl[link].url, out, n);
	return -1;
}

int bu_gate(const char *s, char *o, size_t n)
{
	char t[100];
	struct bu_url g;
	while (*s == ' ') s++;
	if (!strncmp(s, "http://", 7)) s += 7;
	size_t l = strcspn(s, "/ ");
	o[0] = 0;
	if (!l) return *s ? -1 : 0;
	if (l > 70) return -1;
	snprintf(t, sizeof t, "http://%.*s%s", (int)l, s, memchr(s, ':', l) ? "" : ":8059");
	if (bu_parse(t, &g) || g.scheme != BU_HTTP || !g.host[0] || strlen(g.host) >= 64 || g.port < 1) return -1;
	snprintf(o, n, g.port == 80 ? "http://%s" : "http://%s:%d", g.host, g.port);
	return 0;
}
int bu_home(const char *s)
{
	const char *h = strstr(s, "://");
	int a, c, d, e, n = 0;
	h = h ? h + 3 : s;
	size_t l = strcspn(h, ":/");
	if (!l) return 0;
	if (sscanf(h, "%d.%d.%d.%d%n", &a, &c, &d, &e, &n) == 4 && (size_t)n == l)
		return a == 10 || a == 127 || (a == 192 && c == 168) || (a == 172 && c >= 16 && c < 32) || (a == 169 && c == 254);
	return !memchr(h, '.', l) || (l > 6 && !strncmp(h + l - 6, ".local", 6));       /* a name the router gives */
}
