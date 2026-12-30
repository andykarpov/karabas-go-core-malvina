/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О72 «Телега»: telegacore.h */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "telegacore.h"

/* ---------------------------------------------------------------- the texts */
static uint32_t cp_at(const char *s, int *n)            /* a character, its bytes; wrong bytes: themselves */
{
	const unsigned char *p = (const unsigned char *)s;
	int k = p[0] < 0xC0 ? 1 : p[0] < 0xE0 ? 2 : p[0] < 0xF0 ? 3 : 4;
	uint32_t c = k == 1 ? p[0] : p[0] & (0x7Fu >> k);
	for (int i = 1; i < k; i++) {
		if ((p[i] & 0xC0) != 0x80) { *n = 1; return p[0]; }
		c = c << 6 | (p[i] & 0x3F);
	}
	*n = k;
	return c;
}
static uint32_t lower(uint32_t c)
{
	if ((c >= 'A' && c <= 'Z') || (c >= 0x410 && c <= 0x42F) || (c >= 0xC0 && c <= 0xDE && c != 0xD7)) return c + 32;
	if (c >= 0x400 && c <= 0x40F) return c + 80;
	return c == 0x490 ? 0x491 : c;
}
int tl_like(const char *s, const char *part)
{
	int a, b;
	for (;; s += a) {
		const char *p = s, *q = part;
		while (*q && *p && lower(cp_at(p, &a)) == lower(cp_at(q, &b))) { p += a; q += b; }
		if (!*q) return 1;
		if (!*s) return 0;
		cp_at(s, &a);
	}
}
const uint8_t *tl_emoji;
static uint32_t u16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static const char *sign_of(uint32_t c)          /* 0: a letter as any */
{
	static const struct { uint32_t c; const char *t; } as[] = {
		{ 0x1F642, ":)" }, { 0x1F60A, ":)" }, { 0x1F600, ":D" }, { 0x1F603, ":D" }, { 0x1F604, ":D" }, { 0x1F601, ":D" }, { 0x1F602, ":'D" }, { 0x1F923, ":'D" },
		{ 0x1F609, ";)" }, { 0x1F61C, ":P" }, { 0x1F61B, ":P" }, { 0x1F61E, ":(" }, { 0x1F614, ":(" }, { 0x1F641, ":(" }, { 0x1F622, ":'(" }, { 0x1F62D, ":'(" }, { 0x1F62E, ":O" },
		{ 0x1F60D, "<3" }, { 0x1F618, ":*" }, { 0x1F914, ":/" }, { 0x1F60E, "8)" }, { 0x2764, "<3" }, { 0x1F44D, "(+)" }, { 0x1F44E, "(-)" }, { 0x2705, "[v]" }, { 0x274C, "[x]" }, { 0x2B50, "*" } };
	for (size_t i = 0; i < sizeof as / sizeof *as; i++) if (as[i].c == c) return as[i].t;
	if (c >= 0x10000 || (c >= 0xE000 && c < 0xF900) || (c >= 0x2300 && c < 0x2400) || (c >= 0x2600 && c < 0x27C0) || (c >= 0x2B00 && c < 0x2C00)) return "\xE2\x80\xA2";
	return 0;
}
static int picture_of(uint32_t c)               /* its number in the table, -1 */
{
	int lo = 0, hi = tl_emoji ? (int)u16(tl_emoji) : 0;
	if (c < 0x2100 || (c >= 0xF000 && c < 0x1F000) || c > 0x1FFFF) return -1;
	while (lo < hi) {
		int m = (lo + hi) / 2;
		uint32_t k = u16(tl_emoji + 2 + 2 * m);
		if (k == (c & 0xFFFF)) return m;
		if (k < (c & 0xFFFF)) lo = m + 1; else hi = m;
	}
	return -1;
}
int tl_emoji_no(const char *s)
{
	int n;
	uint32_t c = cp_at(s, &n);
	return tl_emoji && n == 3 && c >= 0xE000 && c - 0xE000 < u16(tl_emoji) ? (int)(c - 0xE000) : -1;
}
void tl_plain(char *s)
{
	char *o = s, b[4];
	for (int n; *s; s += n) {
		uint32_t c = cp_at(s, &n);
		const char *t = 0;
		int k;
		if (c >= 0x2000) {
			if ((k = picture_of(c)) >= 0) {
				b[0] = (char)(0xE0 | (0xE000 + k) >> 12);
				b[1] = (char)(0x80 | ((0xE000 + k) >> 6 & 63));
				b[2] = (char)(0x80 | (k & 63));
				b[3] = 0;
				t = b;
			} else if (c >= 0x1F3FB && c <= 0x1F3FF) t = "";                /* a skin's tone */
			else if (c >= 0x1F1E6 && c <= 0x1F1FF) { *o++ = (char)('A' + (c - 0x1F1E6)); continue; }        /* a flag: its country's letters */
			else if (c == 0x200D || c == 0x20E3 || c == 0xFE0E || c == 0xFE0F || (c >= 0xE0000 && c < 0xE0080)) t = "";         /* what only joins the others */
			else t = sign_of(c);
		}
		if (t) { size_t l = strlen(t); memcpy(o, t, l); o += l; }
		else { memmove(o, s, (size_t)n); o += n; }
	}
	*o = 0;
}
void tl_true(char *o, size_t n, const char *s, int signs)
{
	size_t at = 0;
	for (int k; *s; s += k) {
		int i = tl_emoji_no(s);
		char b[5];
		const char *t = s;
		cp_at(s, &k);
		size_t l = (size_t)k;
		if (i >= 0) {
			uint32_t c = u16(tl_emoji + 2 + 2 * i);
			if (c >= 0xF000) c += 0x10000;
			if (signs) { t = sign_of(c); if (!t) t = "\xE2\x80\xA2"; }
			else if (c < 0x10000) { snprintf(b, sizeof b, "%c%c%c", (int)(0xE0 | c >> 12), (int)(0x80 | (c >> 6 & 63)), (int)(0x80 | (c & 63))); t = b; }
			else { snprintf(b, sizeof b, "%c%c%c%c", (int)(0xF0 | c >> 18), (int)(0x80 | (c >> 12 & 63)), (int)(0x80 | (c >> 6 & 63)), (int)(0x80 | (c & 63))); t = b; }
			l = strlen(t);
		}
		if (at + l >= n) break;
		memcpy(o + at, t, l);
		at += l;
	}
	o[at] = 0;
}
const char *tl_info(const char *info, uint32_t *n)
{
	char *e;
	*n = (uint32_t)strtoul(info, &e, 10);
	while (*e == ' ') e++;
	return e;
}
void tl_date(uint32_t wall, int *y, int *m, int *d)
{
	uint32_t z = wall / 86400 + 719468, era = z / 146097, doe = z % 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
	*d = (int)(doy - (153 * mp + 2) / 5 + 1);
	*m = (int)(mp < 10 ? mp + 3 : mp - 9);
	*y = (int)(yoe + era * 400) + (*m <= 2);
}

/* ---------------------------------------------------------------- a row: "c ID ..." <TAB> fields */
static int fields(char *s, char **f, int n)             /* cut at the tabs, the escapes undone; how many */
{
	int k = 0;
	while (k < n) {
		char *o = f[k++] = s, c;
		while (*s && *s != '\t') {
			if ((c = *s++) == '\\' && *s) { c = *s++; c = c == 'n' ? '\n' : c == 't' ? '\t' : c; }
			*o++ = c;
		}
		int end = !*s;
		*o = 0;
		tl_plain(f[k - 1]);
		if (end) break;
		s++;
	}
	return k;
}
static void chat_drop(struct tl_chat *c) { free(c->s); free(c->draft); free(c); }
static void msg_drop(struct tl *t, int i)
{
	t->bytes -= t->msg[i]->bytes;
	free(t->msg[i]->s);
	free(t->msg[i]);
	memmove(t->msg + i, t->msg + i + 1, (size_t)(--t->nmsgs - i) * sizeof *t->msg);
}
struct tl_chat *tl_find_chat(const struct tl *t, const char *id)
{
	for (int i = 0; i < t->nchats; i++) if (!strcmp(t->chat[i]->id, id)) return t->chat[i];
	return 0;
}
struct tl_msg *tl_find_msg(const struct tl *t, uint32_t id)
{
	for (int i = t->nmsgs - 1; i >= 0; i--) if (t->msg[i]->id == id) return t->msg[i];
	return 0;
}
static int above(const struct tl_chat *a, const struct tl_chat *b)
{
	if ((a->flags ^ b->flags) & TL_PINNED) return a->flags & TL_PINNED;
	return a->time > b->time;
}
static int chat_row(struct tl *t, char *ln)
{
	char *f[6], id[TL_ID], kind;
	unsigned flags;
	long unread;
	unsigned long time;
	char *s = strdup(ln);
	if (!s) return 0;
	if (fields(s, f, 6) != 6 || sscanf(f[0], "c %19s %c %u %ld %lu", id, &kind, &flags, &unread, &time) != 5) { free(s); return 0; }
	int i = 0;
	while (i < t->nchats && strcmp(t->chat[i]->id, id)) i++;
	struct tl_chat *c = i < t->nchats ? t->chat[i] : 0;
	if (c) memmove(t->chat + i, t->chat + i + 1, (size_t)(--t->nchats - i) * sizeof *t->chat);
	if (kind == '-' || (!c && t->nchats == TL_CHATS) || (!c && !(c = calloc(1, sizeof *c)))) {
		if (c) chat_drop(c);
		free(s);
		return 1;
	}
	free(c->s);
	c->s = s;
	strcpy(c->id, id);
	c->kind = kind;
	c->flags = (uint8_t)flags;
	c->unread = (int32_t)unread;
	c->time = (uint32_t)time;
	c->title = f[1]; c->who = f[2]; c->what = f[3]; c->info = f[4]; c->text = f[5];
	for (i = t->nchats++; i > 0 && above(c, t->chat[i - 1]); i--) t->chat[i] = t->chat[i - 1];
	t->chat[i] = c;
	return 1;
}
static int msg_row(struct tl *t, char *ln, int what)
{
	char *f[8];
	unsigned long id, time, reply;
	unsigned flags;
	uint32_t bytes = (uint32_t)strlen(ln) + 1;
	char *s = strdup(ln);
	if (!s) { t->full = 1; return 0; }
	if (fields(s, f, 8) != 8 || sscanf(f[0], "m %lu %u %lu %lu", &id, &flags, &time, &reply) != 4) { free(s); return 0; }
	int i = t->nmsgs;
	while (i > 0 && t->msg[i - 1]->id > id) i--;
	int old = i > 0 && t->msg[i - 1]->id == id;
	if (old) i--;
	else {
		if (what == TL_SINCE && i == 0 && t->nmsgs) { free(s); return 0; }     /* older than what is here: it comes when it is asked for */
		while (what != TL_OLDER && t->nmsgs && (t->nmsgs == TL_MSGS || t->bytes + bytes > TL_BYTES)) {
			msg_drop(t, 0);
			t->whole = t->full = 0;
			if (i) i--;
		}
		struct tl_msg *m = t->nmsgs == TL_MSGS || t->bytes + bytes > TL_BYTES ? 0 : calloc(1, sizeof *m);
		if (!m) { free(s); t->full = 1; return 0; }
		memmove(t->msg + i + 1, t->msg + i, (size_t)(t->nmsgs++ - i) * sizeof *t->msg);
		t->msg[i] = m;
	}
	struct tl_msg *m = t->msg[i];
	free(m->s);
	t->bytes += bytes - m->bytes;
	*m = (struct tl_msg){ .id = (uint32_t)id, .time = (uint32_t)time, .reply = (uint32_t)reply, .flags = (uint8_t)flags, .bytes = bytes, .s = s,
	                      .who = f[1], .what = f[2], .info = f[3], .rwho = f[4], .rwhat = f[5], .rtext = f[6], .text = f[7] };
	return 1;
}
void tl_open(struct tl *t, const char *chat)
{
	while (t->nmsgs) msg_drop(t, t->nmsgs - 1);
	t->whole = t->full = 0;
	snprintf(t->cur, sizeof t->cur, "%s", chat);
}
void tl_forget(struct tl *t)
{
	char id[TL_ID];
	strcpy(id, t->cur);
	tl_open(t, id);
	while (t->nchats) chat_drop(t->chat[--t->nchats]);
	t->epoch[0] = 0;
	t->seq = 0;
	t->more = 0;
}
static int word(struct tl *t, const char *b)            /* "TG something": why not */
{
	static const struct { const char *w; int e; } as[] = { { "token", TL_E_TOKEN }, { "code", TL_E_CODE }, { "again", TL_E_AGAIN }, { "login", TL_E_LOGIN }, { "off", TL_E_OFF }, { "net", TL_E_NET },
		{ "wait", TL_E_WAIT }, { "no", TL_E_NO }, { "gone", TL_E_GONE }, { "big", TL_E_BIG }, { "part", TL_E_PART }, { "busy", TL_E_BUSY }, { "bad", TL_E_BAD } };
	char w[12] = "", a[40] = "";
	sscanf(b, "TG %11s %39s", w, a);
	if (!strcmp(w, "sent")) { t->sent = (uint32_t)strtoul(a, 0, 10); return TL_OK; }
	if (!strcmp(w, "token") && a[0]) { strcpy(t->token, a); return TL_OK; }
	if (!strcmp(w, "wait")) t->wait = (uint32_t)strtoul(a, 0, 10);
	for (size_t i = 0; i < sizeof as / sizeof *as; i++) if (!strcmp(w, as[i].w)) return as[i].e;
	return TL_E_JUNK;
}
int tl_answer(struct tl *t, char *b, int what, const char *chat)
{
	char epoch[12] = "";
	unsigned long seq = 0, now = 0;
	int more = 0, ev = 0, n = 0;
	if (strncmp(b, "TG ", 3)) return TL_E_JUNK;
	if (strncmp(b, "TG ok ", 6)) return word(t, b);
	if (sscanf(b, "TG ok %11s %lu %*d %d %lu", epoch, &seq, &more, &now) != 4) return TL_E_JUNK;
	size_t len = strlen(b);
	if (b[len - 1] != '\n') return TL_E_NET;                /* cut on its way */
	if (t->epoch[0] && strcmp(t->epoch, epoch)) return TL_E_AGAIN;
	t->now = (uint32_t)now;
	if (what == TL_WORD) {
		char *i = strstr(b, "\ni ");
		t->ikind = 0;
		if (i && i[3] && i[4] == ' ') { t->ikind = i[3]; t->inum = (uint32_t)strtoul(i + 5, 0, 10); if (i[5] == '-') t->inum = TL_ONLINE; }
		return TL_OK;
	}
	int ours = chat && !strcmp(chat, t->cur);
	if (what == TL_LAST && ours) { char id[TL_ID]; strcpy(id, t->cur); tl_open(t, id); ev |= TL_EV_MSGS; }
	for (char *e, *ln = strchr(b, '\n') + 1; *ln; ln = e + 1) {
		e = strchr(ln, '\n');
		*e = 0;
		if (ln[0] == 'c' && what == TL_SINCE) { if (chat_row(t, ln)) ev |= TL_EV_CHATS; }
		else if (ln[0] == 'm' && ours) { n++; if (msg_row(t, ln, what)) ev |= TL_EV_MSGS; }
		else if (ln[0] == 'd' && ours) {
			uint32_t id = (uint32_t)strtoul(ln + 1, 0, 10);
			for (int i = 0; i < t->nmsgs; i++) if (t->msg[i]->id == id) { msg_drop(t, i); ev |= TL_EV_MSGS; break; }
		}
	}
	if (what != TL_SINCE) { if (ours && !n) { t->whole = 1; ev |= TL_EV_MSGS; } return ev; }
	strcpy(t->epoch, epoch);
	t->seq = (uint32_t)seq;
	t->more = more;
	return ev;
}

/* ---------------------------------------------------------------- the questions */
int tl_gate(const char *s, char *o, size_t n)
{
	char h[80];
	while (*s == ' ') s++;
	if (!strncmp(s, "http://", 7)) s += 7;
	size_t k = strcspn(s, " /:");
	const char *p = s + k;
	unsigned port = 8059;
	if (!k || k >= 64) return -1;
	memcpy(h, s, k);
	h[k] = 0;
	for (size_t i = 0; i < k; i++) if (!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_", h[i])) return -1;
	if (*p == ':') {
		char *e;
		port = (unsigned)strtoul(p + 1, &e, 10);
		if (e == p + 1 || !port || port > 65535) return -1;
		p = e;
	}
	while (*p == '/' || *p == ' ') p++;
	return *p || (size_t)snprintf(o, n, "http://%s:%u", h, port) >= n ? -1 : 0;
}
int tl_url_pair(char *o, size_t n, const char *gate, const char *typed)
{
	char c[9];
	int k = 0;
	for (; *typed; typed++) {
		if (*typed == ' ' || *typed == '-') continue;
		if (*typed < '0' || *typed > '9' || k == 8) return -1;
		c[k++] = *typed;
	}
	c[k] = 0;
	return k < 8 || (size_t)snprintf(o, n, "%s/g/pair?c=%s&w=Malvina", gate, c) >= n ? -1 : 0;
}
int tl_parts(size_t bytes) { return bytes ? (int)((bytes + TL_PART - 1) / TL_PART) : 1; }
int tl_url_part(char *o, size_t n, const char *gate, const char *token, const char *epoch, const char *chat, const char *nonce, uint32_t reply, const char *text, int part)
{
	static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
	size_t len = strlen(text), at = (size_t)(part - 1) * TL_PART, end = at + TL_PART < len ? at + TL_PART : len;
	int k = snprintf(o, n, "%s/g/m?k=%s&e=%s&c=%s&q=%s&r=%lu&i=%d&n=%d&d=", gate, token, epoch, chat, nonce, (unsigned long)reply, part, tl_parts(len));
	if (k < 0 || (size_t)k + (end - at + 2) / 3 * 4 + 1 > n) return -1;
	for (const unsigned char *p = (const unsigned char *)text + at; at < end; at += 3, p += 3) {
		uint32_t v = (uint32_t)p[0] << 16 | (at + 1 < end ? (uint32_t)p[1] << 8 : 0) | (at + 2 < end ? p[2] : 0);
		o[k++] = abc[v >> 18];
		o[k++] = abc[v >> 12 & 63];
		if (at + 1 < end) o[k++] = abc[v >> 6 & 63];
		if (at + 2 < end) o[k++] = abc[v & 63];
	}
	o[k] = 0;
	return k;
}

/* ---------------------------------------------------------------- files, pictures */
int tl_data(const char *b, size_t n, uint32_t *size)
{
	size_t i = 8;
	uint32_t v = 0;
	if (n < 10 || memcmp(b, "TG data ", 8)) return 0;
	for (; i < n && i < 18 && b[i] >= '0' && b[i] <= '9'; i++) v = v * 10 + (uint32_t)(b[i] - '0');
	if (i == 8 || i == n || b[i] != '\n') return 0;
	*size = v;
	return (int)i + 1;
}
void tl_name(char *o, const char *s)
{
	const char *dot = strrchr(s, '.');
	size_t ext = dot && dot > s ? strlen(dot) : 0, n = 0, most;
	if (ext > 12) ext = 0;                  /* no ending: a dot in a sentence */
	most = TL_NAME - ext;
	const char *end = s + strlen(s) - ext;
	for (int k; *s; s += k) {
		uint32_t c = cp_at(s, &k);
		if (s == end) most = TL_NAME;
		if (n + (size_t)k > most) { if (s >= end) break; s = end; k = 0; continue; }
		if (c < 32 || c == 127 || strchr("\\/:*?\"<>|", (int)(c < 128 ? c : 'a')) || (c >= 0x80 && c < 0xA0) || (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069)
		    || (c >= 0xE000 && c < 0xF900) || (k == 1 && c > 127)) o[n++] = '_';
		else { memcpy(o + n, s, (size_t)k); n += (size_t)k; }
	}
	o[n] = 0;
	while (n && (o[n - 1] == '.' || o[n - 1] == ' ')) o[--n] = 0;
	for (size_t i = 0; i < n && (o[i] == '.' || o[i] == ' '); i++) o[i] = '_';
	if (!n) strcpy(o, "file");
}
int tl_url_up(char *o, size_t n, const char *gate, const char *token, const char *epoch, const char *chat, const char *nonce, uint32_t reply, const char *name)
{
	char b[TL_NAME + 1];
	tl_name(b, name);
	int k = snprintf(o, n, "%s/g/u?k=%s&e=%s&c=%s&q=%s&r=%lu&w=", gate, token, epoch, chat, nonce, (unsigned long)reply);
	if (k < 0 || (size_t)k + strlen(b) * 3 + 1 > n) return -1;
	for (const unsigned char *p = (const unsigned char *)b; *p; p++) {
		if ((*p >= '0' && *p <= '9') || ((*p | 32) >= 'a' && (*p | 32) <= 'z') || *p == '.' || *p == '-' || *p == '_') o[k++] = (char)*p;
		else k += sprintf(o + k, "%%%02X", *p);
	}
	o[k] = 0;
	return k;
}
int tl_box(const char *info, int w, int h, int *bw, int *bh)
{
	uint32_t a, b;
	const char *s = tl_info(info, &a);
	tl_info(s, &b);
	if (!a || !b || a > 65535 || b > 65535) return 0;
	if (a <= (uint32_t)w && b <= (uint32_t)h) { *bw = (int)a; *bh = (int)b; return 1; }
	if (a * (uint32_t)h >= b * (uint32_t)w) { *bw = w; *bh = (int)(b * (uint32_t)w / a); }
	else { *bh = h; *bw = (int)(a * (uint32_t)h / b); }
	if (!*bw) *bw = 1;
	if (!*bh) *bh = 1;
	return 1;
}
