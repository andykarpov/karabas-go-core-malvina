/* Malvina OS (О21): MG1 requests and replies (mg1.h). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mg1.h"

static const char CODE_ABC[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";

int mg_url(char *out, int size, const char *base, const char *op, ...)
{
	static const char hx[] = "0123456789ABCDEF";
	int n = snprintf(out, (size_t)size, "%s%s?v=1", base, op);
	if (n < 0 || n >= size) return 0;
	va_list ap;
	va_start(ap, op);
	for (const char *k; (k = va_arg(ap, const char *));) {
		const char *v = va_arg(ap, const char *);
		int m = snprintf(out + n, (size_t)(size - n), "&%s=", k);
		if (m < 0 || n + m >= size) { va_end(ap); return 0; }
		n += m;
		for (const unsigned char *p = (const unsigned char *)(v ? v : ""); *p; p++) {
			int c = *p, plain = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_';
			if (n + (plain ? 1 : 3) >= size) { va_end(ap); return 0; }
			if (plain) out[n++] = (char)c;
			else { out[n++] = '%'; out[n++] = hx[c >> 4]; out[n++] = hx[c & 15]; }
		}
		out[n] = 0;
	}
	va_end(ap);
	return 1;
}

int mg_code(char out[8], const char *in)
{
	int k = 0;
	for (; *in; in++) {
		char c = *in;
		if (c == '-' || c == ' ') continue;
		if (c >= 'a' && c <= 'z') c = (char)(c - 32);
		if (!c || !strchr(CODE_ABC, c) || k >= 6) return 0;
		out[k < 3 ? k : k + 1] = c;
		k++;
	}
	if (k != 6) return 0;
	out[3] = '-';
	out[7] = 0;
	return 1;
}

/* the bytes of the UTF-8 character at s, 0 a bad one */
static int u8len(const unsigned char *s)
{
	int n = s[0] < 0x80 ? 1 : (s[0] & 0xE0) == 0xC0 ? 2 : (s[0] & 0xF0) == 0xE0 ? 3 : (s[0] & 0xF8) == 0xF0 ? 4 : 0;
	for (int i = 1; i < n; i++) if ((s[i] & 0xC0) != 0x80) return 0;
	return n;
}

/* copy printable UTF-8 (no control bytes, no broken sequences) of s[0..len) into out (size), whole characters */
static void clean(char *out, int size, const char *s, int len)
{
	int o = 0;
	for (int i = 0; i < len;) {
		const unsigned char *p = (const unsigned char *)s + i;
		int n = u8len(p);
		if (n == 0 || i + n > len) { i++; continue; }
		if (n == 1 && (p[0] < 0x20 || p[0] == 0x7F)) { i++; continue; }
		if (n == 2 && p[0] == 0xC2 && p[1] < 0xA0) { i += 2; continue; }     /* C1 controls */
		if (o + n >= size) break;
		memcpy(out + o, p, (size_t)n);
		o += n;
		i += n;
	}
	out[o] = 0;
}

void mg_nick(char out[MG_NICK + 1], const char *in)
{
	char t[MG_NICK * 4 + 1];
	clean(t, sizeof t, in, (int)strlen(in));
	const char *s = t;
	while (*s == ' ') s++;
	int o = 0, chars = 0;
	for (const char *p = s; *p && chars < 16;) {
		int n = u8len((const unsigned char *)p);
		if (o + n > MG_NICK) break;
		memcpy(out + o, p, (size_t)n);
		o += n;
		p += n;
		chars++;
	}
	while (o && out[o - 1] == ' ') o--;
	out[o] = 0;
	if (!o) strcpy(out, "player");
}

/* the next word of a line (separated by one space); its length */
static const char *word(const char **p, const char *end, int *wl)
{
	const char *s = *p, *e = s;
	while (e < end && *e != ' ') e++;
	*wl = (int)(e - s);
	*p = e < end ? e + 1 : e;
	return s;
}

static int64_t num(const char *s, int n, int *ok)
{
	int64_t v = 0;
	int neg = n > 0 && s[0] == '-', i = neg;
	if (i >= n || n - i > 18) { *ok = 0; return 0; }
	for (; i < n; i++) {
		if (s[i] < '0' || s[i] > '9') { *ok = 0; return 0; }
		v = v * 10 + (s[i] - '0');
	}
	return neg ? -v : v;
}

static int is(const char *s, int n, const char *w) { return (int)strlen(w) == n && !memcmp(s, w, (size_t)n); }

static void codefield(char out[8], const char *s, int n)
{
	char t[16];
	if (n > 15) { out[0] = 0; return; }
	memcpy(t, s, (size_t)n);
	t[n] = 0;
	if (!mg_code(out, t)) out[0] = 0;
}

static int state_of(const char *s, int n, char *res)
{
	if (is(s, n, "wait")) return MG_WAIT;
	if (is(s, n, "play")) return MG_PLAY;
	if (n == 5 && !memcmp(s, "end:", 4)) { *res = s[4]; return MG_END; }
	if (is(s, n, "end")) return MG_END;
	return -1;
}

int mg_parse(const char *body, int len, struct mg_reply *r)
{
	struct mg_item *items = r->items;
	int max = r->max_items;
	memset(r, 0, sizeof *r);
	r->items = items;
	r->max_items = max;
	r->turn = -1;
	r->status = MG_BAD;
	int first = 1, ok = 1;
	for (const char *ln = body, *end = body + len; ln < end;) {
		const char *nl = memchr(ln, '\n', (size_t)(end - ln));
		const char *le = nl ? nl : end;
		const char *p = ln;
		int tl, wl;
		const char *tag = word(&p, le, &tl);
		ln = nl ? nl + 1 : end;
		if (first) {
			first = 0;
			if (!is(tag, tl, "MG1")) return r->status = MG_BAD;
			const char *w = word(&p, le, &wl);
			if (is(w, wl, "ok")) r->status = MG_OK;
			else if (is(w, wl, "limit")) r->status = MG_LIMIT;
			else if (is(w, wl, "err")) { r->status = MG_ERR; w = word(&p, le, &wl); clean(r->why, sizeof r->why, w, wl); }
			else return r->status = MG_BAD;
			continue;
		}
		int rest = (int)(le - p);
		if (is(tag, tl, "time")) r->time = num(p, rest, &ok);
		else if (is(tag, tl, "token")) { if (rest == 32) { memcpy(r->token, p, 32); r->token[32] = 0; } }
		else if (is(tag, tl, "nick")) clean(r->nick, sizeof r->nick, p, rest);
		else if (is(tag, tl, "by")) clean(r->by, sizeof r->by, p, rest);
		else if (is(tag, tl, "code")) { codefield(r->code, p, rest); r->game_in = 1; }
		else if (is(tag, tl, "game")) clean(r->game, sizeof r->game, p, rest);
		else if (is(tag, tl, "rules")) { if (!is(p, rest, "-")) clean(r->rules, sizeof r->rules, p, rest); }
		else if (is(tag, tl, "state")) { int s = state_of(p, rest, &r->res); if (s >= 0) r->state = s; }
		else if (is(tag, tl, "side")) r->side = (int)num(p, rest, &ok) & 1;
		else if (is(tag, tl, "opp")) {
			const char *w = word(&p, le, &wl);
			if (wl == 8) { memcpy(r->opp_id, w, 8); r->opp_id[8] = 0; }
			clean(r->opp, sizeof r->opp, p, (int)(le - p));
		}
		else if (is(tag, tl, "turn")) r->turn = is(p, rest, "-") ? -1 : (int)num(p, rest, &ok) & 1;
		else if (is(tag, tl, "res")) { if (rest == 1 && strchr("01d", p[0])) r->res = p[0]; }
		else if (is(tag, tl, "next")) codefield(r->next, p, rest);
		else if (is(tag, tl, "deck")) {
			const char *a = word(&p, le, &wl);
			int al = wl;
			const char *b = word(&p, le, &wl);
			r->deck = (int)num(a, al, &ok);
			r->deck_n = (int)num(b, wl, &ok);
		}
		else if (is(tag, tl, "note")) clean(r->note, sizeof r->note, p, rest);
		else if (is(tag, tl, "last")) r->last = num(p, rest, &ok);
		else if (is(tag, tl, "n")) r->n = (int32_t)num(p, rest, &ok);
		else if (is(tag, tl, "more")) r->more = 1;
		else if (is(tag, tl, "ev") && r->nev < MG_MAXEV) {
			struct mg_ev *e = &r->ev[r->nev];
			const char *a = word(&p, le, &wl);
			e->i = (int32_t)num(a, wl, &ok);
			a = word(&p, le, &wl);
			e->side = (int)num(a, wl, &ok) & 1;
			a = word(&p, le, &wl);
			e->t = num(a, wl, &ok);
			clean(e->x, sizeof e->x, p, (int)(le - p));
			if (ok) r->nev++;
		}
		else if (is(tag, tl, "g") && r->items && r->nitems < r->max_items) {
			struct mg_item *it = &r->items[r->nitems];
			memset(it, 0, sizeof *it);
			const char *w = word(&p, le, &wl);
			codefield(it->code, w, wl);
			w = word(&p, le, &wl);
			clean(it->game, sizeof it->game, w, wl);
			w = word(&p, le, &wl);
			it->state = state_of(w, wl, &it->res);
			w = word(&p, le, &wl);
			it->mine = is(w, wl, "1");
			w = word(&p, le, &wl);
			it->last = num(w, wl, &ok);
			w = word(&p, le, &wl);
			it->side = (int)num(w, wl, &ok) & 1;
			w = word(&p, le, &wl);
			if (wl == 8) { memcpy(it->opp_id, w, 8); it->opp_id[8] = 0; }
			if (!is(p, (int)(le - p), "-")) clean(it->opp, sizeof it->opp, p, (int)(le - p));
			if (ok && it->code[0] && it->state >= 0) r->nitems++;
		}
		if (!ok) return r->status = MG_BAD;
	}
	return r->status;
}
