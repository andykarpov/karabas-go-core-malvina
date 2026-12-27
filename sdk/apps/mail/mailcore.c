/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: mailcore.h: IMAP, SMTP, the letters */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "mailcore.h"

#define CHUNK 16384u                    /* a part is asked for by these: a stop waits for one at most */
#define LINE_MAX (512u * 1024)          /* an answer of the server */

/* ---------------------------------------------------------------- charsets, words */
static char *put8(char *o, uint32_t v)
{
	if (v < 0x80) *o++ = (char)v;
	else if (v < 0x800) { *o++ = (char)(0xC0 | v >> 6); *o++ = (char)(0x80 | (v & 63)); }
	else if (v < 0x10000) { *o++ = (char)(0xE0 | v >> 12); *o++ = (char)(0x80 | (v >> 6 & 63)); *o++ = (char)(0x80 | (v & 63)); }
	else { *o++ = (char)(0xF0 | v >> 18); *o++ = (char)(0x80 | (v >> 12 & 63)); *o++ = (char)(0x80 | (v >> 6 & 63)); *o++ = (char)(0x80 | (v & 63)); }
	return o;
}
char *mc_utf8(const char *b, uint32_t n, const char *cs, uint32_t *on)
{
	int iso = !strcasecmp(cs, "iso-8859-5"), dos = !strcasecmp(cs, "cp866") || !strcasecmp(cs, "ibm866");
	if (!iso && !dos) {
		int k = bh_charset(cs);
		return bh_utf8(b, n, k != BC_NONE && strcasecmp(cs, "us-ascii") ? k : bh_sniff("", b, n), on);
	}
	char *r = malloc(n * 3 + 1), *o = r;
	if (!r) return 0;
	for (uint32_t i = 0; i < n; i++) {
		uint32_t c = (uint8_t)b[i];
		if (iso) c = c < 0xA1 || c == 0xAD ? c : c == 0xF0 ? 0x2116 : c == 0xFD ? 0xA7 : c + 0x360;
		else if (c >= 0x80) c = c < 0xB0 ? c + 0x390 : c >= 0xE0 && c < 0xF0 ? c + 0x360 : c == 0xF0 ? 0x401 : c == 0xF1 ? 0x451 : 0xFFFD;
		o = put8(o, c);
	}
	*o = 0;
	*on = (uint32_t)(o - r);
	return r;
}
static int hexd(int c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
static int b64d(int c)
{
	return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
}
struct out { char *o; size_t n, max; };
static void out_text(struct out *w, const char *s, size_t n)    /* UTF-8: whole characters, controls as spaces */
{
	for (size_t i = 0; i < n;) {
		uint8_t c = (uint8_t)s[i];
		size_t k = c < 0xC0 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
		if (i + k > n || w->n + k >= w->max) break;
		if (c < 32 || c == 127) w->o[w->n++] = ' ';
		else { memcpy(w->o + w->n, s + i, k); w->n += k; }
		i += k;
	}
	w->o[w->n] = 0;
}
static void out_raw(struct out *w, const char *b, size_t n, const char *cs)
{
	uint32_t k;
	char *u = n ? mc_utf8(b, (uint32_t)n, cs, &k) : 0;
	if (u) out_text(w, u, k);
	free(u);
}
static const char *guess(const char *b, size_t n)        /* of a bare header: too short for bh_sniff */
{
	size_t cyr = 0, low = 0, run = 0, most = 0;
	int bad = 0;
	for (size_t i = 0; i < n; i++) {
		uint8_t c = (uint8_t)b[i];
		size_t k = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : 9;
		for (size_t j = 1; j <= k && !bad; j++) if (i + j >= n || ((uint8_t)b[i + j] & 0xC0) != 0x80) bad = 1;
		if (!bad) { i += k; continue; }
		run = c >= 0xC0 ? run + 1 : 0;
		if (run > most) most = run;
		cyr += c >= 0xC0;
		low += c >= 0xC0 && c < 0xE0;
	}
	return !bad ? "utf-8" : most < 3 ? "windows-1252" : low * 2 > cyr ? "koi8-r" : "windows-1251";     /* where most letters, the small ones, are */
}
void mc_words(const char *s, char *o, size_t max)
{
	struct out w = { o, 0, max };
	char cs[24] = "", *raw = malloc(strlen(s) + 1);         /* the bytes of words side by side: a character may be cut between them */
	size_t n = 0;
	o[0] = 0;
	if (!raw) return;
	while (*s) {
		const char *a = s;
		while (*a == ' ' || *a == '\t') a++;
		const char *q1 = !strncmp(a, "=?", 2) ? strchr(a + 2, '?') : 0, *q2 = q1 && q1[1] ? strchr(q1 + 2, '?') : 0, *e = q2 && q2 == q1 + 2 ? strstr(q2 + 1, "?=") : 0;
		int b64 = e && (q1[1] | 32) == 'b', ok = e && (b64 || (q1[1] | 32) == 'q') && q1 - a - 2 < (int)sizeof cs;
		if (ok) {
			char c2[24];
			int k = (int)strcspn(a + 2, "?*");
			memcpy(c2, a + 2, (size_t)k);
			c2[k] = 0;
			if (n && strcasecmp(c2, cs)) { out_raw(&w, raw, n, cs); n = 0; }
			else if (!n && a > s) out_text(&w, " ", 1);
			strcpy(cs, c2);
			uint32_t v = 0;
			int bits = 0;
			for (const char *p = q2 + 1; p < e; p++) {
				if (b64) {
					int d = b64d(*p);
					if (d < 0) continue;
					v = v << 6 | (uint32_t)d;
					if ((bits += 6) >= 8) { bits -= 8; raw[n++] = (char)(v >> bits); }
				} else if (*p == '=' && e - p > 2 && hexd(p[1]) >= 0 && hexd(p[2]) >= 0) { raw[n++] = (char)(hexd(p[1]) << 4 | hexd(p[2])); p += 2; }
				else raw[n++] = *p == '_' ? ' ' : *p;
			}
			s = e + 2;
			continue;
		}
		if (n) { out_raw(&w, raw, n, cs); n = 0; }
		const char *z = *a ? strstr(a + 1, "=?") : a;   /* bare text: whole, its charset is guessed by it */
		if (!z) z = a + strlen(a);
		out_raw(&w, s, (size_t)(z - s), guess(s, (size_t)(z - s)));
		s = z;
	}
	out_raw(&w, raw, n, cs);
	free(raw);
}
int mc_header(const char *b, uint32_t n, const char *name, char *o, size_t max)
{
	const char *e = b + n;
	size_t l = strlen(name);
	while (b < e) {
		const char *z = memchr(b, '\n', (size_t)(e - b));
		if (!z) z = e;
		if ((size_t)(z - b) > l && b[l] == ':' && !strncasecmp(b, name, l)) {
			size_t k = 0;
			const char *s = b + l + 1;
			for (;;) {
				while (s < z && (*s == ' ' || *s == '\t')) s++;
				for (; s < z; s++) if (*s != '\r' && *s && k + 1 < max) o[k++] = *s;
				if (z + 1 >= e || (z[1] != ' ' && z[1] != '\t')) break;
				if (k + 1 < max) o[k++] = ' ';
				s = z + 1;
				if (!(z = memchr(s, '\n', (size_t)(e - s)))) z = e;
			}
			while (k && o[k - 1] == ' ') k--;
			o[k] = 0;
			return (int)k;
		}
		b = z + 1;
	}
	o[0] = 0;
	return -1;
}
static void trim(char *s)
{
	size_t k = strlen(s), a = strspn(s, " \t");
	while (k > a && (s[k - 1] == ' ' || s[k - 1] == '\t')) k--;
	memmove(s, s + a, k - a);
	s[k - a] = 0;
}
int mc_addr(const char **sp, char *name, size_t nn, char *addr, size_t na)
{
	const char *s = *sp;
	char w[400], a[200], c[200];            /* the words, <...>, (...) */
	size_t nw = 0, k = 0, nc = 0;
	int angle = 0, q = 0, par = 0;
	while (*s == ' ' || *s == ',' || *s == ';' || *s == '\t') s++;
	if (!*s) { *sp = s; return 0; }
	for (; *s; s++) {
		if (q) {
			if (*s == '\\' && s[1]) s++;
			else if (*s == '"') { q = 0; continue; }
			if (nw + 1 < sizeof w) w[nw++] = *s;
			continue;
		}
		if (par) {
			if (*s == '(') par++;
			else if (*s == ')' && !--par) continue;
			if (nc + 1 < sizeof c) c[nc++] = *s;
			continue;
		}
		if (angle == 1) { if (*s == '>') angle = 2; else if (k + 1 < sizeof a) a[k++] = *s; continue; }
		if (*s == ',' || *s == ';') break;
		if (*s == '"') q = 1;
		else if (*s == '(') par = 1;
		else if (*s == '<') { angle = 1; k = 0; }
		else if (*s == ':' && !memchr(w, '@', nw)) nw = 0;      /* a group's name */
		else if (nw + 1 < sizeof w) w[nw++] = *s;
	}
	w[nw] = a[k] = c[nc] = 0;
	trim(w);
	trim(a);
	if (!angle) { snprintf(a, sizeof a, "%.*s", (int)sizeof a - 1, w); w[0] = 0; }
	if (!w[0]) strcpy(w, c);
	snprintf(addr, na, "%.*s", (int)na - 1, a);
	mc_words(w, name, nn);
	*sp = s;
	return 1;
}
int mc_addr_ok(const char *a)
{
	const char *d = strchr(a, '@');
	if (!d || d == a || !d[1] || strchr(d + 1, '@') || strlen(a) > 190) return 0;
	for (; *a; a++) if ((uint8_t)*a <= 32 || (uint8_t)*a > 126 || strchr("<>()[],;:\\\"", *a)) return 0;
	return 1;
}
uint32_t mc_date(const char *s)
{
	static const char mon[] = "janfebmaraprmayjunjulaugsepoctnovdec";
	int v[6] = { 0 }, m = -1, k = 0;
	long z = 0;
	const char *p = s;
	while (*p && (*p < '0' || *p > '9')) p++;       /* past the day's name */
	v[0] = (int)strtol(p, (char **)&p, 10);
	while (*p == ' ' || *p == '-') p++;
	for (int i = 0; i < 12; i++) if (!strncasecmp(p, mon + 3 * i, 3)) m = i + 1;
	if (m < 0) return 0;
	while ((*p | 32) >= 'a' && (*p | 32) <= 'z') p++;
	while (*p == ' ' || *p == '-' || *p == '.') p++;
	int y = (int)strtol(p, (char **)&p, 10);
	if (y < 50) y += 2000; else if (y < 100) y += 1900;
	for (k = 1; k < 4; k++) {
		while (*p == ' ' || *p == ':') p++;
		if (*p < '0' || *p > '9') break;
		v[k] = (int)strtol(p, (char **)&p, 10);
		if (k > 1 && *p != ':') break;
	}
	while (*p == ' ') p++;
	if ((*p == '+' || *p == '-') && strlen(p) >= 5) {
		long h = strtol(p + 1, 0, 10);
		z = (h / 100 * 60 + h % 100) * 60 * (*p == '-' ? -1 : 1);
	}
	if (v[0] < 1 || v[0] > 31 || y < 1970 || y > 2105 || v[1] > 23 || v[2] > 59 || v[3] > 60) return 0;
	int a = m <= 2, yy = y - a, mm = m + (a ? 9 : -3);      /* the days from 1 March of year 0 */
	int64_t days = 365 * (int64_t)yy + yy / 4 - yy / 100 + yy / 400 + (153 * mm + 2) / 5 + v[0] - 1 - 719468;
	int64_t t = days * 86400 + v[1] * 3600 + v[2] * 60 + v[3] - z;
	return t < 0 || t > 0xFFFFFFFFll ? 0 : (uint32_t)t;
}
void mc_local(char *o, int max, const char *s)
{
	int n = 0;
	while (*s && n < max - 1) {
		uint8_t c = (uint8_t)*s;
		int k = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
		if (n + k > max - 1) break;
		if (c < 32 || c == 127 || strchr("\\/:*?\"<>|", c)) { o[n++] = '_'; s++; continue; }
		while (k-- && *s) o[n++] = *s++;
	}
	o[n] = 0;
	for (int k = n; k-- && (o[k] == '.' || o[k] == ' ');) o[k] = '_';
	if (!n) strcpy(o, "_");
}
void mc_box_shown(const char *s, char *o, size_t max)
{
	size_t n = 0;
	char t[4];
	while (*s && n + 5 < max) {
		if (*s != '&') { o[n++] = *s++; continue; }
		if (*++s == '-') { o[n++] = '&'; s++; continue; }
		uint32_t v = 0, hi = 0;
		int bits = 0;
		for (; *s && *s != '-'; s++) {
			int d = b64d(*s == ',' ? '/' : *s);
			if (d < 0) break;
			v = v << 6 | (uint32_t)d;
			if ((bits += 6) < 16) continue;
			bits -= 16;
			uint32_t u = v >> bits & 0xFFFF;
			if (u >= 0xD800 && u < 0xDC00) { hi = u; continue; }
			if (u >= 0xDC00 && u < 0xE000) { if (!hi) continue; u = 0x10000 + ((hi - 0xD800) << 10) + (u - 0xDC00); }
			hi = 0;
			size_t k = (size_t)(put8(t, u) - t);
			if (n + k >= max) break;
			memcpy(o + n, t, k);
			n += k;
		}
		if (*s == '-') s++;
	}
	o[n] = 0;
}

/* ---------------------------------------------------------------- a part's bytes, texts */
int mc_decode(struct mc_dec *d, const char *b, int n, mc_sink put, void *c)
{
	char o[512];
	int k = 0, r;
	if (d->enc == MC_7BIT) return n ? put(c, b, n) : 0;
	for (int i = 0; i < n; i++) {
		if (k > (int)sizeof o - 4) { if ((r = put(c, o, k))) return r; k = 0; }
		if (d->enc == MC_B64) {
			int v = b64d(b[i]);
			if (b[i] == '=') { d->n = 0; d->v = 0; }        /* the end of a text (some send several one after another) */
			if (v < 0) continue;
			d->v = d->v << 6 | (uint32_t)v;
			if ((d->n += 6) >= 8) { d->n -= 8; o[k++] = (char)(d->v >> d->n); }
			continue;
		}
		if (!d->n) { if (b[i] == '=') d->q[d->n++] = '='; else o[k++] = b[i]; continue; }
		if (d->n == 1) {
			if (b[i] == '\n') { d->n = 0; continue; }       /* a soft end of a line */
			if (b[i] == '\r' || b[i] == ' ' || b[i] == '\t') continue;
			if (hexd(b[i]) < 0) { o[k++] = '='; o[k++] = b[i]; d->n = 0; continue; }
			d->q[d->n++] = b[i];
			continue;
		}
		if (hexd(b[i]) < 0) { o[k++] = '='; o[k++] = d->q[1]; o[k++] = b[i]; }
		else o[k++] = (char)(hexd(d->q[1]) << 4 | hexd(b[i]));
		d->n = 0;
	}
	return k ? put(c, o, k) : 0;
}
struct grow { char *b; size_t n, cap; int bad; };
static void add(struct grow *g, const char *s, size_t n)
{
	if (g->bad) return;
	if (g->n + n + 1 > g->cap) {
		size_t cap = g->cap * 2 + n + 256;
		char *q = realloc(g->b, cap);
		if (!q) { g->bad = 1; return; }
		g->b = q;
		g->cap = cap;
	}
	memcpy(g->b + g->n, s, n);
	g->n += n;
	g->b[g->n] = 0;
}
static void adds(struct grow *g, const char *s) { add(g, s, strlen(s)); }
static char *grown(struct grow *g) { if (g->bad || !g->b) { free(g->b); return 0; } return g->b; }
static void add_esc(struct grow *g, const char *s, size_t n)
{
	int sp = 1;                             /* spaces side by side, at a line's start: kept */
	for (size_t i = 0; i < n; i++) {
		char c = s[i];
		if (c == ' ' || c == '\t') { for (int k = c == ' ' ? 1 : 4; k--; sp = 1) adds(g, sp ? "&nbsp;" : " "); continue; }
		sp = 0;
		if (c == '<') adds(g, "&lt;");
		else if (c == '>') adds(g, "&gt;");
		else if (c == '&') adds(g, "&amp;");
		else if (c == '"') adds(g, "&quot;");
		else if ((uint8_t)c >= 32) add(g, &c, 1);
	}
}
char *mc_text_html(const char *b, uint32_t n)
{
	struct grow g = { 0 };
	const char *e = b + n;
	adds(&g, "<p>");
	while (b < e) {
		const char *z = memchr(b, '\n', (size_t)(e - b)), *t;
		if (!z) z = e;
		for (const char *s = b; s < z; s = t) {
			const char *h = s;
			while (h < z && !((*h | 32) == 'h' && z - h > 8 && (!strncasecmp(h, "http://", 7) || !strncasecmp(h, "https://", 8)))) h++;
			add_esc(&g, s, (size_t)(h - s));
			t = h;
			if (h == z) break;
			while (t < z && (uint8_t)*t > 32 && !strchr("<>\"", *t)) t++;
			while (t > h + 8 && strchr(".,;:!?)'", t[-1])) t--;
			adds(&g, "<a href=\"");
			add_esc(&g, h, (size_t)(t - h));
			adds(&g, "\">");
			add_esc(&g, h, (size_t)(t - h));
			adds(&g, "</a>");
		}
		adds(&g, "<br>");
		b = z + 1;
	}
	return grown(&g);
}
char *mc_doc_text(const struct bh_doc *d)
{
	struct grow g = { 0 };
	adds(&g, "");
	for (int32_t i = 0; i < d->nbl; i++) {
		const struct bh_block *b = &d->bl[i];
		char q[20];
		int k = b->quote > 8 ? 8 : b->quote;
		for (int j = 0; j < k; j++) q[j] = '>';
		if (k) q[k++] = ' ';
		q[k] = 0;
		if (b->gap && g.n) { adds(&g, q); adds(&g, "\n"); }
		adds(&g, q);
		if (b->kind == BB_RULE) adds(&g, "----");
		if (b->num == 0) adds(&g, "- ");
		if (b->num > 0) { char t[12]; snprintf(t, sizeof t, "%d. ", b->num); adds(&g, t); }
		for (int32_t r = b->run; r < b->run + b->nrun; r++) {
			const struct bh_run *u = &d->run[r];
			if (u->kind == BR_TEXT) add(&g, u->s, (size_t)u->len);
			if (u->kind == BR_GAP) adds(&g, "  ");
			if (u->kind == BR_BR && r + 1 < b->run + b->nrun) { adds(&g, "\n"); adds(&g, q); }
		}
		adds(&g, "\n");
	}
	return grown(&g);
}
char *mc_quote(const char *t, const char *head)
{
	struct grow g = { 0 };
	adds(&g, "\n\n");
	adds(&g, head);
	adds(&g, "\n");
	size_t n = strlen(t);
	while (n && (t[n - 1] == '\n' || t[n - 1] == '\r' || t[n - 1] == ' ')) n--;
	for (const char *e = t + n; t < e;) {
		const char *z = memchr(t, '\n', (size_t)(e - t));
		if (!z) z = e;
		size_t k = (size_t)(z - t);
		if (k && t[k - 1] == '\r') k--;
		adds(&g, *t == '>' ? ">" : k ? "> " : ">");
		add(&g, t, k);
		adds(&g, "\n");
		t = z + 1;
	}
	return grown(&g);
}

/* ---------------------------------------------------------------- the folder */
void mc_box_free(struct mc_box *b)
{
	for (uint32_t k = 0; k < b->n; k++) free(b->l[k].who);
	free(b->l);
	memset(b, 0, sizeof *b);
}
struct mc_letter *mc_by_uid(struct mc_box *b, uint32_t uid)
{
	for (uint32_t k = b->n; uid && k--;) if (b->l[k].uid == uid) return &b->l[k];
	return 0;
}
static int room(struct mc_box *b, uint32_t n)
{
	if (b->n + n <= b->cap) return 0;
	struct mc_letter *q = realloc(b->l, (b->n + n + 64) * sizeof *q);
	if (!q) return MC_EMEM;
	b->l = q;
	b->cap = b->n + n + 64;
	return 0;
}
int mc_apply(struct mc_box *b, const struct mc_ev *e)
{
	uint32_t k;
	struct mc_letter *l = b->n && e->n >= b->first && e->n - b->first < b->n ? &b->l[e->n - b->first] : 0;
	switch (e->what) {
	case ME_SELECTED:
		mc_box_free(b);
		b->exists = e->n;
		b->first = e->n + 1;
		break;
	case ME_ROOM:
		if (e->n >= b->first) break;
		k = b->first - e->n;
		if (room(b, k)) return MC_EMEM;
		memmove(b->l + k, b->l, b->n * sizeof *b->l);
		memset(b->l, 0, k * sizeof *b->l);
		b->n += k;
		b->first = e->n;
		break;
	case ME_EXISTS:
		if (e->n <= b->exists) break;
		k = e->n - b->exists;
		if (room(b, k)) return MC_EMEM;
		memset(b->l + b->n, 0, k * sizeof *b->l);
		b->n += k;
		b->exists = e->n;
		break;
	case ME_GONE:
		if (!e->n || e->n > b->exists) break;
		b->exists--;
		if (e->n < b->first) { b->first--; break; }
		if (!l) break;
		free(l->who);
		memmove(l, l + 1, (b->n - (size_t)(l - b->l) - 1) * sizeof *l);
		b->n--;
		break;
	case ME_FLAGS: if (l) l->flags = e->flags; break;
	case ME_LETTER: {
		if (!l) break;
		size_t a = strlen(e->s) + 1, c = strlen(e->s2) + 1, d = strlen(e->s3) + 1;
		char *q = malloc(a + c + d);
		if (!q) return MC_EMEM;
		free(l->who);
		*l = (struct mc_letter){ e->uid, e->date, q, q + a, q + a + c, e->flags, e->file };
		memcpy(q, e->s, a);
		memcpy(q + a, e->s2, c);
		memcpy(q + a + c, e->s3, d);
	}
	}
	return 0;
}

/* ---------------------------------------------------------------- the server's lines */
static int ch(struct mc_imap *m)
{
	if (m->ip == m->in_n) {
		int r = m->io.recv(m->io.c, m->in, sizeof m->in);
		if (r <= 0) return r ? r : MC_ENET;
		m->ip = 0;
		m->in_n = r;
	}
	return (uint8_t)m->in[m->ip++];
}
static int push(struct mc_imap *m, int c)
{
	if (m->n + 2 > m->cap) {
		uint32_t cap = m->cap * 2 + 1024;
		char *q = cap > LINE_MAX ? 0 : realloc(m->b, cap);
		if (!q) return MC_EMEM;
		m->b = q;
		m->cap = cap;
	}
	m->b[m->n++] = (char)c;
	m->b[m->n] = 0;
	return 0;
}
static int line(struct mc_imap *m)      /* an answer with its literals ("{5}" CR LF, 5 bytes), without its CR LF */
{
	uint32_t from = 0;
	m->n = 0;
	for (;;) {
		int c = ch(m), r;
		if (c < 0) return c;
		if ((r = push(m, c))) return r;
		if (c != '\n') continue;
		uint32_t e = m->n - 1, k, v = 0;
		if (e > from && m->b[e - 1] == '\r') e--;
		k = e;
		if (k > from && m->b[k - 1] == '}') {
			for (k--; k > from && m->b[k - 1] >= '0' && m->b[k - 1] <= '9';) k--;
			if (k > from && m->b[k - 1] == '{' && k < e - 1) {
				v = (uint32_t)strtoul(m->b + k, 0, 10);
				if (v > LINE_MAX) return MC_EMEM;
				while (v--) { if ((c = ch(m)) < 0) return c; if ((r = push(m, c))) return r; }
				from = m->n;
				continue;
			}
		}
		m->n = e;
		m->b[e] = 0;
		return 0;
	}
}
struct tk { char k; char *s; uint32_t n; };     /* k: ( ) s a string, a an atom, 0 the end; s is zero-ended once the next is read */
struct cur { char *s, *e; };
static struct tk next(struct cur *c)
{
	struct tk t = { 0, c->s, 0 };
	while (c->s < c->e && *c->s == ' ') c->s++;
	if (c->s >= c->e) return t;
	char *s = c->s;
	t.s = s;
	if (*s == '(' || *s == ')') { t.k = *s; c->s++; return t; }
	if (*s == '"') {
		char *o = ++s;
		t.k = 's';
		t.s = s;
		while (s < c->e && *s != '"') { if (*s == '\\' && s + 1 < c->e) s++; *o++ = *s++; }
		t.n = (uint32_t)(o - t.s);
		c->s = s < c->e ? s + 1 : s;
		if (o < c->e) *o = 0;
		return t;
	}
	if (*s == '{') {
		uint32_t v = (uint32_t)strtoul(s + 1, 0, 10);
		char *q = memchr(s, '\n', (size_t)(c->e - s));
		if (q && v <= (uint32_t)(c->e - q - 1)) { t.k = 's'; t.s = q + 1; t.n = v; c->s = q + 1 + v; return t; }
	}
	int br = 0;
	while (s < c->e && (br || (*s != ' ' && *s != '(' && *s != ')'))) { if (*s == '[') br = 1; else if (*s == ']') br = 0; s++; }
	t.k = 'a';
	t.n = (uint32_t)(s - t.s);
	c->s = s;
	return t;
}
static int is(const struct tk *t, const char *s) { return t->k == 'a' && t->n == strlen(s) && !strncasecmp(t->s, s, t->n); }
static void copy(char *o, size_t max, const struct tk *t)       /* NIL: "" */
{
	size_t n = t->k == 's' || (t->k == 'a' && !is(t, "NIL")) ? t->n : 0;
	if (n >= max) n = max - 1;
	memcpy(o, t->s, n);
	o[n] = 0;
}
static void skip(struct cur *c, struct tk t)    /* the rest of the thing t starts */
{
	for (int d = t.k == '('; d > 0;) { t = next(c); if (!t.k) return; d += t.k == '(' ? 1 : t.k == ')' ? -1 : 0; }
}

/* ---------------------------------------------------------------- BODYSTRUCTURE */
struct pname { char raw[300]; size_t n; int ext; };     /* RFC 2231: name*0*=utf-8''%D0.. name*1*=.. */
static void param(struct pname *q, const char *key, const char *want, const char *v)
{
	size_t l = strlen(want);
	if (strncasecmp(key, want, l) || (key[l] && key[l] != '*')) return;
	if (!key[l] && q->ext) return;
	if (key[l] && !q->ext) { q->ext = 1; q->n = 0; }
	int pct = key[l] && key[strlen(key) - 1] == '*';
	for (; *v && q->n + 1 < sizeof q->raw; v++) {
		if (pct && *v == '%' && hexd(v[1]) >= 0 && hexd(v[2]) >= 0) { q->raw[q->n++] = (char)(hexd(v[1]) << 4 | hexd(v[2])); v += 2; }
		else q->raw[q->n++] = *v;
	}
	q->raw[q->n] = 0;
}
static void params(struct cur *c, struct pname *q, const char *want, char *cs, size_t ncs)      /* a list of pairs, or NIL */
{
	struct tk t = next(c);
	if (t.k != '(') return;
	for (;;) {
		char k[40], v[300];
		t = next(c);
		if (t.k == ')' || !t.k) return;
		if (t.k == '(') { skip(c, t); continue; }
		copy(k, sizeof k, &t);
		t = next(c);
		if (t.k == ')' || !t.k) return;
		if (t.k == '(') { skip(c, t); continue; }
		copy(v, sizeof v, &t);
		param(q, k, want, v);
		if (cs && !strcasecmp(k, "charset")) snprintf(cs, ncs, "%.*s", (int)ncs - 1, v);
	}
}
static void pname_shown(struct pname *q, char *o, size_t max)
{
	if (!q->n) return;
	char *a = q->ext ? strchr(q->raw, '\'') : 0, *b = a ? strchr(a + 1, '\'') : 0;
	if (!b) { mc_words(q->raw, o, max); return; }
	*a = 0;
	struct out w = { o, 0, max };
	out_raw(&w, b + 1, q->n - (size_t)(b + 1 - q->raw), q->raw);
}
static void low(char *s) { for (; *s; s++) if (*s >= 'A' && *s <= 'Z') *s = (char)(*s + 32); }
static int body(struct cur *c, struct mc_struct *st, const char *id, int depth)         /* after its "(": to its ")" */
{
	struct tk t = next(c);
	char sub[24];
	if (depth > 12) return MC_EBAD;
	if (t.k == '(') {                       /* several */
		for (int k = 1; t.k == '('; k++, t = next(c)) {
			int n = snprintf(sub, sizeof sub, "%s%s%d", id, *id ? "." : "", k), r;
			if (n >= (int)sizeof sub) return MC_EBAD;
			if ((r = body(c, st, sub, depth + 1))) return r;
		}
		while (t.k && t.k != ')') { skip(c, t); t = next(c); }
		return t.k ? 0 : MC_EBAD;
	}
	struct mc_part over, *p = st->n < MC_PARTS ? &st->p[st->n++] : &over;
	struct pname nm = { .n = 0 }, fn = { .n = 0 };
	char a[24], b[24];
	memset(p, 0, sizeof *p);
	if (t.k != 's' && t.k != 'a') return MC_EBAD;
	snprintf(p->id, sizeof p->id, "%s", *id ? id : "1");
	copy(a, sizeof a, &t);
	t = next(c);
	copy(b, sizeof b, &t);
	snprintf(p->type, sizeof p->type, "%s/%s", a, b);
	low(p->type);
	params(c, &nm, "name", p->charset, sizeof p->charset);
	skip(c, next(c));                       /* id, description */
	skip(c, next(c));
	t = next(c);
	copy(a, sizeof a, &t);
	p->enc = !strcasecmp(a, "base64") ? MC_B64 : !strcasecmp(a, "quoted-printable") ? MC_QP : MC_7BIT;
	t = next(c);
	copy(a, sizeof a, &t);
	p->size = (uint32_t)strtoul(a, 0, 10);
	if (!strncmp(p->type, "text/", 5)) skip(c, next(c));    /* lines */
	if (!strcmp(p->type, "message/rfc822")) {               /* its envelope, body, lines */
		t = next(c);
		if (t.k == '(') { skip(c, t); skip(c, next(c)); skip(c, next(c)); }
	}
	t = next(c);                            /* MD5, then the disposition, if they are there */
	if (t.k == ')') goto end;
	skip(c, t);
	t = next(c);
	if (t.k == '(') {
		t = next(c);
		copy(a, sizeof a, &t);
		p->attach = !strcasecmp(a, "attachment");
		if (t.k != ')') { params(c, &fn, "filename", 0, 0); do skip(c, t = next(c)); while (t.k && t.k != ')'); }
		t = next(c);
	}
	while (t.k && t.k != ')') { skip(c, t); t = next(c); }
end:
	pname_shown(&nm, p->name, sizeof p->name);
	pname_shown(&fn, p->name, sizeof p->name);
	if (!t.k) return MC_EBAD;
	if (p == &over || p->attach) return 0;
	int k = (int)(p - st->p);
	if (st->plain < 0 && !strcmp(p->type, "text/plain")) st->plain = k;
	if (st->html < 0 && !strcmp(p->type, "text/html")) st->html = k;
	return 0;
}

/* ---------------------------------------------------------------- the untagged answers */
static int role_of(const char *attr, const char *shown)
{
	static const struct { const char *s; int r; } a[] = {
		{ "\\Inbox", MR_INBOX }, { "\\Sent", MR_SENT }, { "\\Drafts", MR_DRAFTS }, { "\\Junk", MR_SPAM }, { "\\Spam", MR_SPAM }, { "\\Trash", MR_TRASH }, { "\\Archive", MR_ARCHIVE } },
	n[] = {
		{ "Sent", MR_SENT }, { "Sent Items", MR_SENT }, { "Sent Messages", MR_SENT }, { "Sent Mail", MR_SENT }, { "Отправленные", MR_SENT }, { "Надіслані", MR_SENT },
		{ "Drafts", MR_DRAFTS }, { "Черновики", MR_DRAFTS }, { "Чернетки", MR_DRAFTS },
		{ "Spam", MR_SPAM }, { "Junk", MR_SPAM }, { "Junk E-mail", MR_SPAM }, { "Bulk Mail", MR_SPAM }, { "Спам", MR_SPAM },
		{ "Trash", MR_TRASH }, { "Deleted Messages", MR_TRASH }, { "Deleted Items", MR_TRASH }, { "Корзина", MR_TRASH }, { "Удаленные", MR_TRASH }, { "Кошик", MR_TRASH }, { "Видалені", MR_TRASH },
		{ "Archive", MR_ARCHIVE }, { "Архив", MR_ARCHIVE }, { "Архів", MR_ARCHIVE } };
	if (attr) { for (unsigned k = 0; k < sizeof a / sizeof *a; k++) if (!strcasecmp(attr, a[k].s)) return a[k].r; return MR_NONE; }
	if (!strcasecmp(shown, "INBOX")) return MR_INBOX;
	for (unsigned k = 0; k < sizeof n / sizeof *n; k++) if (!strcasecmp(shown, n[k].s)) return n[k].r;
	return MR_NONE;
}
static int flags(struct cur *c)
{
	int f = 0;
	struct tk t = next(c);
	if (t.k != '(') return 0;
	while ((t = next(c)).k && t.k != ')')
		f |= is(&t, "\\Seen") ? MC_SEEN : is(&t, "\\Answered") ? MC_ANSWERED : is(&t, "\\Flagged") ? MC_FLAGGED : is(&t, "\\Deleted") ? MC_DELETED : 0;
	return f;
}
static int fetched(struct mc_imap *m, struct cur *c, uint32_t n)
{
	struct mc_ev e = { .what = ME_FLAGS, .n = n };
	char date[40] = "", raw[900], who[160], addr[200], subj[300];
	int fl = 0, letter = 0, r;
	if (next(c).k != '(') return 0;
	for (;;) {
		struct tk t = next(c);
		if (!t.k || t.k == ')') break;
		if (is(&t, "FLAGS")) { e.flags = (uint8_t)flags(c); fl = 1; continue; }
		if (is(&t, "UID")) { t = next(c); e.uid = (uint32_t)strtoul(t.s, 0, 10); continue; }
		if (is(&t, "INTERNALDATE")) { t = next(c); copy(date, sizeof date, &t); continue; }
		if (is(&t, "BODYSTRUCTURE") && m->st) {
			if (next(c).k != '(') return MC_EBAD;
			m->st->n = 0;
			m->st->plain = m->st->html = -1;
			if ((r = body(c, m->st, "", 0))) return r;
			m->found = 1;
			continue;
		}
		if (t.k == 'a' && t.n > 5 && !strncasecmp(t.s, "BODY[", 5)) {
			int head = !strncasecmp(t.s + 5, "HEADER", 6);
			t = next(c);
			uint32_t k = t.k == 's' ? t.n : 0;
			if (head && m->hd) {
				k = k < m->hmax ? k : m->hmax - 1;
				memcpy(m->hd, t.s, k);
				m->hd[k] = 0;
			} else if (head) {
				const char *p = raw;
				letter = 1;
				who[0] = addr[0] = 0;
				if (mc_header(t.s, k, "Date", raw, sizeof raw) > 0) e.date = mc_date(raw);
				e.file = mc_header(t.s, k, "Content-Type", raw, sizeof raw) > 0 && !strncasecmp(raw, "multipart/mixed", 15);
				if (mc_header(t.s, k, m->sel == MR_SENT ? "To" : "From", raw, sizeof raw) > 0) mc_addr(&p, who, sizeof who, addr, sizeof addr);
				mc_header(t.s, k, "Subject", raw, sizeof raw);
				mc_words(raw, subj, sizeof subj);
			} else if (m->put) {
				m->found = 1;
				m->got += k;
				if (k && (r = m->put(m->pc, t.s, (int)k))) return r;
			}
			continue;
		}
		skip(c, next(c));
	}
	if (letter) {
		e.what = ME_LETTER;
		if (!e.date) e.date = mc_date(date);
		e.s = who;
		e.s2 = addr;
		e.s3 = subj;
	}
	return letter || fl ? m->ev(m->c, &e) : 0;
}
static void caps(struct mc_imap *m, const char *s)
{
	static const struct { const char *s; uint32_t c; } k[] = { { "IDLE", MC_IDLE }, { "MOVE", MC_MOVE }, { "UIDPLUS", MC_UIDPLUS }, { "SPECIAL-USE", MC_SPECIAL },
		{ "XLIST", MC_XLIST }, { "AUTH=PLAIN", MC_PLAIN }, { "LOGINDISABLED", MC_NOLOGIN } };
	m->caps = 0x80000000u;
	while (*s && *s != ']') {
		size_t l = strcspn(s, " ]");
		for (unsigned i = 0; i < sizeof k / sizeof *k; i++) if (l == strlen(k[i].s) && !strncasecmp(s, k[i].s, l)) m->caps |= k[i].c;
		s += l;
		s += strspn(s, " ");
	}
}
static void words(struct mc_imap *m, const char *s)     /* the server's own ones, without its [CODE] */
{
	const char *e;
	if (*s == '[' && (e = strchr(s, ']'))) s = e + 1;
	mc_words(s + strspn(s, " "), m->said, sizeof m->said);
}
static int untagged(struct mc_imap *m)
{
	char *s = m->b + 2, *p, raw[200], shown[200];
	struct cur c = { s, m->b + m->n };
	struct tk t = next(&c);
	struct mc_ev e = { 0 };
	int r;
	if (t.k != 'a') return 0;
	if (*t.s >= '0' && *t.s <= '9') {
		uint32_t n = (uint32_t)strtoul(t.s, 0, 10);
		t = next(&c);
		if (is(&t, "FETCH")) return fetched(m, &c, n);
		e.n = n;
		if (is(&t, "EXISTS")) {
			int more = n > m->exists;
			m->exists = n;
			e.what = ME_EXISTS;
			return m->sel >= 0 && more ? m->ev(m->c, &e) : 0;
		}
		if (is(&t, "EXPUNGE")) {
			if (!n || n > m->exists) return 0;
			m->exists--;
			if (n < m->first) m->first--;
			if (n <= m->have) m->have--;
			e.what = ME_GONE;
			return m->ev(m->c, &e);
		}
		return 0;
	}
	if (is(&t, "CAPABILITY")) { caps(m, c.s + strspn(c.s, " ")); return 0; }
	if (is(&t, "BYE")) { words(m, c.s + strspn(c.s, " ")); return 0; }
	if (is(&t, "OK")) {
		if ((p = strstr(c.s, "[CAPABILITY "))) caps(m, p + 12);
		if ((p = strstr(c.s, "[UIDVALIDITY "))) m->valid = (uint32_t)strtoul(p + 13, 0, 10);
		return 0;
	}
	if (is(&t, "LIST") || is(&t, "XLIST")) {
		int role = MR_NONE, k, no = 0;
		char sep[4], a[32];
		if (next(&c).k != '(') return MC_EBAD;
		while ((t = next(&c)).k && t.k != ')') {
			copy(a, sizeof a, &t);
			if (!strcasecmp(a, "\\Noselect") || !strcasecmp(a, "\\NonExistent")) no = 1;
			if ((k = role_of(a, 0))) role = k;
		}
		t = next(&c);
		copy(sep, sizeof sep, &t);
		t = next(&c);
		if (t.n >= sizeof raw) return 0;
		copy(raw, sizeof raw, &t);
		if (no || !raw[0]) return 0;
		if (role == MR_INBOX) strcpy(raw, "INBOX");     /* XLIST: the name in the user's language */
		mc_box_shown(raw, shown, sizeof shown);
		p = sep[0] ? strrchr(shown, sep[0]) : 0;
		p = p && p[1] ? p + 1 : shown;
		e.what = ME_FOLDER;
		e.role = (uint8_t)(role ? role : role_of(0, p == shown || role_of(0, p) != MR_INBOX ? p : ""));
		e.file = (uint8_t)!role;                /* the role by its name only */
		e.s = raw;
		e.s2 = p;
		return m->ev(m->c, &e);
	}
	if (is(&t, "STATUS")) {
		t = next(&c);
		if (t.n >= sizeof raw) return 0;
		copy(raw, sizeof raw, &t);
		if (next(&c).k != '(') return 0;
		while ((t = next(&c)).k && t.k != ')') {
			r = is(&t, "UNSEEN");
			t = next(&c);
			if (r) { e.what = ME_UNSEEN; e.s = raw; e.n = (uint32_t)strtoul(t.s, 0, 10); return m->ev(m->c, &e); }
		}
	}
	return 0;
}

/* ---------------------------------------------------------------- the commands */
static int sends(struct mc_io *io, const char *s) { return io->send(io->c, s, (int)strlen(s)); }
static int cmd(struct mc_imap *m, const char *f, ...)
{
	char b[1200];
	va_list ap;
	int n = snprintf(b, sizeof b, "A%d ", ++m->tag);
	va_start(ap, f);
	n += vsnprintf(b + n, sizeof b - (size_t)n, f, ap);
	va_end(ap);
	if (n > (int)sizeof b - 3) return MC_EBAD;
	strcpy(b + n, "\r\n");
	m->said[0] = 0;
	return m->io.send(m->io.c, b, n + 2);
}
static int answer(struct mc_imap *m, int go)    /* go: 1 when it says "+" */
{
	char tag[16];
	int l = snprintf(tag, sizeof tag, "A%d ", m->tag), r;
	for (;;) {
		if ((r = line(m))) return r;
		if (m->b[0] == '+') { if (go) return 1; continue; }
		if (!strncmp(m->b, "* ", 2)) { if ((r = untagged(m))) return r; continue; }
		if (strncmp(m->b, tag, (size_t)l)) return MC_EBAD;
		char *s = m->b + l, *p;
		if (!strncasecmp(s, "OK", 2)) { if ((p = strstr(s, "[CAPABILITY "))) caps(m, p + 12); return 0; }
		if (strncasecmp(s, "NO", 2) && strncasecmp(s, "BAD", 3)) return MC_EBAD;
		s += strcspn(s, " ");
		words(m, s + strspn(s, " "));
		return MC_ENO;
	}
}
static int run(struct mc_imap *m, int r) { return r ? r : answer(m, 0); }
static char *quoted(const char *s, char *o, size_t max)
{
	size_t n = 0;
	o[n++] = '"';
	for (; *s && n + 3 < max; s++) { if (*s == '"' || *s == '\\') o[n++] = '\\'; o[n++] = *s; }
	o[n++] = '"';
	o[n] = 0;
	return o;
}
static void b64(const char *s, size_t n, char *o)
{
	static const char d[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	for (; n; s += 3) {
		uint32_t v = (uint32_t)(uint8_t)s[0] << 16 | (n > 1 ? (uint32_t)(uint8_t)s[1] << 8 : 0) | (n > 2 ? (uint8_t)s[2] : 0);
		*o++ = d[v >> 18];
		*o++ = d[v >> 12 & 63];
		*o++ = n > 1 ? d[v >> 6 & 63] : '=';
		*o++ = n > 2 ? d[v & 63] : '=';
		n -= n > 3 ? 3 : n;
	}
	*o = 0;
}
static int plain(const char *user, const char *pass, char *o, size_t max)      /* SASL PLAIN */
{
	char t[300];
	size_t a = strlen(user), b = strlen(pass);
	if (a + b + 2 > sizeof t || (a + b + 4) / 3 * 4 + 1 > max) return MC_EBAD;
	t[0] = 0;
	memcpy(t + 1, user, a);
	t[a + 1] = 0;
	memcpy(t + a + 2, pass, b);
	b64(t, a + b + 2, o);
	memset(t, 0, sizeof t);
	return 0;
}
int im_hello(struct mc_imap *m)
{
	int r;
	m->sel = -1;
	m->caps = 0;
	if ((r = line(m))) return r;
	if (strncasecmp(m->b, "* OK", 4)) { if (!strncasecmp(m->b, "* BYE", 5)) { untagged(m); return MC_ENO; } return MC_EBAD; }
	untagged(m);
	return m->caps ? 0 : run(m, cmd(m, "CAPABILITY"));
}
int im_login(struct mc_imap *m, const char *user, const char *pass)
{
	char a[420], b[420];
	int r;
	uint32_t was = m->caps;
	m->caps = 0;
	if (was & MC_PLAIN) {
		if ((r = plain(user, pass, a, sizeof a))) return r;
		if ((r = cmd(m, "AUTHENTICATE PLAIN"))) return r;
		if ((r = answer(m, 1)) == 1) {
			strcat(a, "\r\n");
			if (!(r = sends(&m->io, a))) r = answer(m, 0);
		}
	} else if (was & MC_NOLOGIN) return MC_EPLAIN;
	else r = run(m, cmd(m, "LOGIN %s %s", quoted(user, a, sizeof a), quoted(pass, b, sizeof b)));
	memset(a, 0, sizeof a);
	memset(b, 0, sizeof b);
	if (r == MC_ENO) return MC_EAUTH;
	if (r) return r;
	return m->caps ? 0 : run(m, cmd(m, "CAPABILITY"));      /* others after the entrance */
}
int im_folders(struct mc_imap *m)
{
	struct mc_ev e = { .what = ME_FOLDERS };
	int r = run(m, cmd(m, m->caps & MC_SPECIAL ? "LIST \"\" \"*\" RETURN (SPECIAL-USE)" : m->caps & MC_XLIST ? "XLIST \"\" \"*\"" : "LIST \"\" \"*\""));
	if (r == MC_ENO) r = run(m, cmd(m, "LIST \"\" \"*\""));
	return r ? r : m->ev(m->c, &e);
}
int im_unseen(struct mc_imap *m, const char *box)
{
	char q[420];
	int r = run(m, cmd(m, "STATUS %s (UNSEEN)", quoted(box, q, sizeof q)));
	return r == MC_ENO ? 0 : r;
}
int im_select(struct mc_imap *m, const char *box, int role)
{
	char q[420];
	struct mc_ev e = { .what = ME_SELECTED, .s = box };
	m->sel = -1;
	m->exists = 0;
	int r = run(m, cmd(m, "SELECT %s", quoted(box, q, sizeof q)));
	if (r) return r;
	m->sel = role;
	m->have = e.n = m->exists;
	m->first = m->exists + 1;
	return m->ev(m->c, &e);
}
static int heads(struct mc_imap *m, uint32_t a, uint32_t b)
{
	return run(m, cmd(m, "FETCH %lu:%lu (UID FLAGS INTERNALDATE BODY.PEEK[HEADER.FIELDS (FROM TO SUBJECT DATE CONTENT-TYPE)])", (unsigned long)a, (unsigned long)b));
}
int im_older(struct mc_imap *m, uint32_t n)
{
	struct mc_ev e = { .what = ME_ROOM };
	uint32_t b = m->first - 1;
	int r;
	if (!b) return 0;
	m->first = e.n = b > n ? b - n + 1 : 1;
	if ((r = m->ev(m->c, &e))) return r;
	return heads(m, m->first, b);
}
int im_check(struct mc_imap *m)
{
	int r = run(m, cmd(m, "NOOP"));
	if (r || m->exists <= m->have) return r;
	uint32_t a = m->have + 1;
	m->have = m->exists;
	return heads(m, a, m->exists);
}
int im_open(struct mc_imap *m, uint32_t uid, struct mc_struct *st, char *head, uint32_t max)
{
	m->st = st;
	m->hd = head;
	m->hmax = max;
	m->found = 0;
	head[0] = 0;
	int r = run(m, cmd(m, "UID FETCH %lu (BODYSTRUCTURE BODY.PEEK[HEADER.FIELDS (FROM REPLY-TO TO CC MESSAGE-ID REFERENCES)])", (unsigned long)uid));
	m->st = 0;
	m->hd = 0;
	return r ? r : m->found ? 0 : MC_EGONE;
}
struct dec { struct mc_dec d; mc_sink put; void *c; };
static int dec_put(void *c, const char *b, int n) { struct dec *d = c; return mc_decode(&d->d, b, n, d->put, d->c); }
int im_part(struct mc_imap *m, uint32_t uid, const struct mc_part *p, uint32_t max, mc_sink put, void *c)
{
	struct dec d = { { .enc = p->enc }, put, c };
	int r = 0;
	if (!max) max = 0xFFFF0000u;
	m->put = dec_put;
	m->pc = &d;
	for (uint32_t at = 0; at < max;) {
		if (m->halt) { r = MC_ESTOP; break; }
		m->found = 0;
		m->got = 0;
		if ((r = run(m, cmd(m, "UID FETCH %lu (BODY.PEEK[%s]<%lu.%lu>)", (unsigned long)uid, p->id, (unsigned long)at, (unsigned long)CHUNK)))) break;
		if (!m->found) { r = MC_EGONE; break; }
		at += m->got;
		if (m->got < CHUNK && (at >= p->size || !m->got)) break;        /* the size told may be wrong */
	}
	m->put = 0;
	return r;
}
int im_flag(struct mc_imap *m, uint32_t uid, const char *flag, int on)
{
	return run(m, cmd(m, "UID STORE %lu %cFLAGS (%s)", (unsigned long)uid, on ? '+' : '-', flag));
}
int im_move(struct mc_imap *m, uint32_t uid, const char *box)
{
	char q[420];
	int r;
	if (box) {
		quoted(box, q, sizeof q);
		if (m->caps & MC_MOVE) return run(m, cmd(m, "UID MOVE %lu %s", (unsigned long)uid, q));
		if ((r = run(m, cmd(m, "UID COPY %lu %s", (unsigned long)uid, q)))) return r;
	}
	if ((r = im_flag(m, uid, "\\Deleted", 1))) return r;
	/* without UIDPLUS a bare EXPUNGE would take the letters other programs marked: it stays marked, the program hides it */
	return m->caps & MC_UIDPLUS ? run(m, cmd(m, "UID EXPUNGE %lu", (unsigned long)uid)) : 0;
}
int im_append(struct mc_imap *m, const char *box, uint32_t size)
{
	char q[420];
	int r = cmd(m, "APPEND %s (\\Seen) {%lu}", quoted(box, q, sizeof q), (unsigned long)size);
	if (!r) r = answer(m, 1);
	return r == 1 ? 0 : r ? r : MC_EBAD;
}
int im_append_end(struct mc_imap *m) { return run(m, sends(&m->io, "\r\n")); }
void im_logout(struct mc_imap *m) { cmd(m, "LOGOUT"); }
void im_free(struct mc_imap *m) { free(m->b); m->b = 0; m->n = m->cap = 0; }

/* ---------------------------------------------------------------- a letter composed */
struct cw { mc_sink put; void *c; int r; };
static void wr(struct cw *w, const char *s) { if (!w->r) w->r = w->put(w->c, s, (int)strlen(s)); }
static int ascii(const char *s) { for (; *s; s++) if ((uint8_t)*s >= 127 || ((uint8_t)*s < 32 && *s != '\n' && *s != '\t')) return 0; return 1; }
static void wr_words(struct cw *w, const char *s, int name)     /* name: before an <address> */
{
	char b[80];
	if (ascii(s) && !strstr(s, "=?") && strlen(s) < 200 && !strpbrk(s, "\r\n")) {
		if (!name) { wr(w, s); return; }
		wr(w, "\"");
		for (; *s; s++) { b[0] = *s; b[1] = 0; if (*s == '"' || *s == '\\') wr(w, "\\"); wr(w, b); }
		wr(w, "\"");
		return;
	}
	for (int first = 1; *s; first = 0) {
		size_t n = strlen(s);
		if (n > 42) { n = 42; while (n > 38 && ((uint8_t)s[n] & 0xC0) == 0x80) n--; }
		if (!first) wr(w, "\r\n ");
		b64(s, n, b);
		wr(w, "=?UTF-8?B?");
		wr(w, b);
		wr(w, "?=");
		s += n;
	}
}
static void wr_b64(struct cw *w, int (*rd)(void *c, char *b, int max), void *rc)        /* by lines of 76; its reader gives 0 at the end */
{
	char in[57 * 8], o[80];
	int n = 0, r = 1;
	while (!w->r && r > 0) {
		while (n < (int)sizeof in && (r = rd(rc, in + n, (int)sizeof in - n)) > 0) n += r;
		if (r < 0) { w->r = r; return; }
		for (int k = 0; k < n; k += 57) {
			b64(in + k, (size_t)(n - k > 57 ? 57 : n - k), o);
			strcat(o, "\r\n");
			wr(w, o);
		}
		n = 0;
	}
}
struct rtext { const char *s; int lf; };
static int text_read(void *c, char *b, int max)         /* the text with CR LF */
{
	struct rtext *t = c;
	int n = 0;
	while (n < max && (*t->s || t->lf)) {
		if (t->lf) { b[n++] = '\n'; t->lf = 0; t->s++; continue; }
		if (*t->s == '\n') { b[n++] = '\r'; t->lf = 1; continue; }
		b[n++] = *t->s++;
	}
	return n;
}
static const char *type_of(const char *name)
{
	static const char *const t[][2] = { { "txt", "text/plain" }, { "png", "image/png" }, { "jpg", "image/jpeg" }, { "jpeg", "image/jpeg" }, { "gif", "image/gif" }, { "bmp", "image/bmp" },
		{ "pdf", "application/pdf" }, { "zip", "application/zip" }, { "mp3", "audio/mpeg" }, { "wav", "audio/x-wav" } };
	const char *e = strrchr(name, '.');
	for (unsigned k = 1; e && k < sizeof t / sizeof *t; k++) if (!strcasecmp(e + 1, t[k][0])) return t[k][1];
	return "application/octet-stream";      /* a .txt too: its charset is not known */
}
int mc_compose(const struct mc_msg *m, mc_sink put, void *c)
{
	static const char day[] = "ThuFriSatSunMonTueWed", mon[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
	struct cw w = { put, c, 0 };
	char b[320], nm[160], ad[200], bd[40];
	const char *s = m->to, *at = strchr(m->from, '@');
	uint32_t t = m->date + (uint32_t)m->zone, z = t / 86400, dw = z % 7, y, k;
	int32_t zm = (m->zone < 0 ? -m->zone : m->zone) / 60;
	z += 719468;
	uint32_t era = z / 146097, d = z % 146097;
	y = (d - d / 1460 + d / 36524 - d / 146096) / 365;
	d -= 365 * y + y / 4 - y / 100;
	k = (5 * d + 2) / 153;
	d -= (153 * k + 2) / 5;
	uint32_t mo = k < 10 ? k + 3 : k - 9;
	y += era * 400 + (mo <= 2);
	snprintf(b, sizeof b, "Date: %.3s, %lu %.3s %lu %02lu:%02lu:%02lu %c%02ld%02ld\r\nFrom: <", day + 3 * dw, (unsigned long)d + 1, mon + 3 * (mo - 1), (unsigned long)y,
	         (unsigned long)(t / 3600 % 24), (unsigned long)(t / 60 % 60), (unsigned long)(t % 60), m->zone < 0 ? '-' : '+', (long)zm / 60, (long)zm % 60);
	wr(&w, b);
	wr(&w, m->from);
	wr(&w, ">\r\nTo: ");
	for (int first = 1; mc_addr(&s, nm, sizeof nm, ad, sizeof ad); first = 0) {
		if (!first) wr(&w, ",\r\n ");
		if (nm[0]) { wr_words(&w, nm, 1); wr(&w, "\r\n "); }
		wr(&w, "<");
		wr(&w, ad);
		wr(&w, ">");
	}
	wr(&w, "\r\nSubject: ");
	wr_words(&w, m->subj, 0);
	snprintf(b, sizeof b, "\r\nMessage-ID: <%08lx.%08lx%.200s>\r\n", (unsigned long)m->date, (unsigned long)m->salt, at ? at : "@malvina");
	wr(&w, b);
	if (m->irt && m->irt[0]) {
		wr(&w, "In-Reply-To: ");
		wr(&w, m->irt);
		wr(&w, "\r\nReferences:");
		for (const char *p = m->refs ? m->refs : ""; *(p += strspn(p, " \t"));) {      /* each on a line of its own */
			snprintf(b, sizeof b, "\r\n %.*s", (int)(strcspn(p, " \t") < 250 ? strcspn(p, " \t") : 250), p);
			wr(&w, b);
			p += strcspn(p, " \t");
		}
		wr(&w, "\r\n ");
		wr(&w, m->irt);
		wr(&w, "\r\n");
	}
	wr(&w, "MIME-Version: 1.0\r\nUser-Agent: Malvina Mail\r\n");
	snprintf(bd, sizeof bd, "=_malvina_%08lx%08lx", (unsigned long)m->salt, (unsigned long)m->date);
	if (m->nf) {
		snprintf(b, sizeof b, "Content-Type: multipart/mixed; boundary=\"%s\"\r\n\r\n--%s\r\n", bd, bd);
		wr(&w, b);
	}
	int simple = ascii(m->text), len = 0;
	for (const char *p = m->text; simple && *p; p++) if (*p == '\n') len = 0; else if (++len > 900) simple = 0;
	struct rtext rt = { m->text, 0 };
	if (simple) {
		wr(&w, "Content-Type: text/plain; charset=us-ascii\r\nContent-Transfer-Encoding: 7bit\r\n\r\n");
		for (int n; !w.r && (n = text_read(&rt, b, sizeof b)) > 0;) w.r = put(c, b, n);
		wr(&w, "\r\n");
	} else {
		wr(&w, "Content-Type: text/plain; charset=utf-8\r\nContent-Transfer-Encoding: base64\r\n\r\n");
		wr_b64(&w, text_read, &rt);
	}
	for (int i = 0; i < m->nf && !w.r; i++) {
		const char *n = m->f[i].name;
		snprintf(b, sizeof b, "\r\n--%s\r\nContent-Type: %s\r\nContent-Transfer-Encoding: base64\r\nContent-Disposition: attachment", bd, type_of(n));
		wr(&w, b);
		if (ascii(n) && !strpbrk(n, "\"\\\r\n")) { wr(&w, ";\r\n filename=\""); wr(&w, n); wr(&w, "\""); }
		else {                                  /* RFC 2231, by pieces */
			for (int part = 0; *n; part++) {
				snprintf(b, sizeof b, part ? ";\r\n filename*%d*=" : ";\r\n filename*%d*=utf-8''", part);
				wr(&w, b);
				for (int q = 0; *n && q < 15; q++, n++) {
					uint8_t h = (uint8_t)*n;
					int safe = (h >= '0' && h <= '9') || ((h | 32) >= 'a' && (h | 32) <= 'z') || h == '.' || h == '-' || h == '_';
					snprintf(b, sizeof b, safe ? "%c" : "%%%02X", h);
					wr(&w, b);
				}
			}
		}
		wr(&w, "\r\n\r\n");
		if (!w.r) w.r = m->open(m->fc, m->f[i].path);
		wr_b64(&w, m->read, m->fc);
	}
	if (m->nf) { snprintf(b, sizeof b, "\r\n--%s--\r\n", bd); wr(&w, b); }
	return w.r;
}

/* ---------------------------------------------------------------- SMTP */
struct smtp { struct mc_io *io; char in[512]; int ip, n; char l[600]; char *said; size_t max; int auth, tls; };
static int sline(struct smtp *s)
{
	for (int k = 0;;) {
		if (s->ip == s->n) {
			int r = s->io->recv(s->io->c, s->in, sizeof s->in);
			if (r <= 0) return r ? r : MC_ENET;
			s->ip = 0;
			s->n = r;
		}
		char c = s->in[s->ip++];
		if (c == '\n') { s->l[k] = 0; return 0; }
		if (c != '\r' && c && k + 1 < (int)sizeof s->l) s->l[k++] = c;
	}
}
static int reply(struct smtp *s)        /* the code, or an error; the last line's words in said */
{
	for (;;) {
		int r = sline(s);
		if (r) return r;
		if (strspn(s->l, "0123456789") != 3 || (s->l[3] && s->l[3] != ' ' && s->l[3] != '-')) return MC_EBAD;
		char *t = s->l[3] ? s->l + 4 : s->l + 3;
		if (!strncasecmp(t, "AUTH", 4)) s->auth |= (strstr(t, "PLAIN") ? 1 : 0) | (strstr(t, "LOGIN") ? 2 : 0);
		if (!strcasecmp(t, "STARTTLS")) s->tls = 1;
		if (s->l[3] == '-') continue;
		mc_words(t, s->said, s->max);
		return atoi(s->l);
	}
}
static int ask(struct smtp *s, const char *c)
{
	int r = sends(s->io, c);
	return r ? r : reply(s);
}
struct dots { struct mc_io *io; char b[1024]; int n, bol; };
static int dots_out(struct dots *d) { int r = d->n ? d->io->send(d->io->c, d->b, d->n) : 0; d->n = 0; return r; }
static int dots_put(void *c, const char *b, int n)      /* a line's first dot doubled */
{
	struct dots *d = c;
	int r;
	for (int k = 0; k < n; k++) {
		if (d->n + 2 > (int)sizeof d->b && (r = dots_out(d))) return r;
		if (d->bol && b[k] == '.') d->b[d->n++] = '.';
		d->b[d->n++] = b[k];
		d->bol = b[k] == '\n';
	}
	return 0;
}
int sm_send(struct mc_io *io, int starttls, const char *user, const char *pass, const struct mc_msg *m, char *said, size_t max)
{
	static const char hello[] = "EHLO [127.0.0.1]\r\n";
	struct smtp s = { .io = io, .said = said, .max = max };
	char a[420], b[460], nm[160];
	const char *to = m->to;
	int r;
	#define NEED(e, code, err) do { r = (e); if (r < 0) return r; if (r / 100 != (code)) return err; } while (0)
	said[0] = 0;
	NEED(reply(&s), 2, MC_ENO);
	NEED(ask(&s, hello), 2, MC_ENO);
	if (starttls) {
		if (!s.tls) return MC_EPLAIN;           /* no password without encryption */
		NEED(ask(&s, "STARTTLS\r\n"), 2, MC_ENO);
		if (s.ip != s.n) return MC_EBAD;        /* words put in before the encryption */
		if ((r = io->tls(io->c))) return r;
		s.auth = 0;
		NEED(ask(&s, hello), 2, MC_ENO);
	}
	if (s.auth & 1) {
		if ((r = plain(user, pass, a, sizeof a))) return r;
		snprintf(b, sizeof b, "AUTH PLAIN %s\r\n", a);
		r = ask(&s, b);
	} else if (s.auth & 2) {
		if (strlen(user) > 250 || strlen(pass) > 250) return MC_EBAD;
		NEED(ask(&s, "AUTH LOGIN\r\n"), 3, MC_EAUTH);
		b64(user, strlen(user), a);
		strcat(a, "\r\n");
		NEED(ask(&s, a), 3, MC_EAUTH);
		b64(pass, strlen(pass), a);
		strcat(a, "\r\n");
		r = ask(&s, a);
	} else return MC_EPLAIN;
	memset(a, 0, sizeof a);
	memset(b, 0, sizeof b);
	NEED(r, 2, MC_EAUTH);
	snprintf(b, sizeof b, "MAIL FROM:<%s>\r\n", m->from);
	NEED(ask(&s, b), 2, MC_ENO);
	for (int n = 0; ; n++) {
		if (!mc_addr(&to, nm, sizeof nm, a, sizeof a)) { if (!n) return MC_ERCPT; break; }
		if (!mc_addr_ok(a)) { snprintf(said, max, "%.100s", a); return MC_ERCPT; }
		snprintf(b, sizeof b, "RCPT TO:<%s>\r\n", a);
		NEED(ask(&s, b), 2, MC_ERCPT);          /* one refused: the letter goes to nobody */
	}
	NEED(ask(&s, "DATA\r\n"), 3, MC_ENO);
	struct dots *d = calloc(1, sizeof *d);
	if (!d) return MC_EMEM;
	d->io = io;
	d->bol = 1;
	r = mc_compose(m, dots_put, d);
	if (!r) r = dots_out(d);
	int bol = d->bol;
	free(d);
	if (r) return r;
	r = ask(&s, bol ? ".\r\n" : "\r\n.\r\n");
	if (r < 0) return MC_EMAYBE;
	if (r / 100 != 2) return MC_ENO;
	sends(io, "QUIT\r\n");
	return 0;
	#undef NEED
}
