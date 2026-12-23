/* Malvina OS: the core of «Чат IRC» (Н1.6) without the OS; see irccore.h. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "irccore.h"

const char *irc_text[M_COUNT] = {
	[M_JOINED] = "you joined %s",
	[M_JOIN] = "%s joined",
	[M_PART] = "%s left",
	[M_QUIT] = "%s quit (%s)",
	[M_NICK] = "%s is now %s",
	[M_KICK] = "%s was kicked by %s (%s)",
	[M_TOPIC] = "Topic: %s",
	[M_TOPIC_SET] = "%s set the topic: %s",
	[M_NO_TOPIC] = "No topic",
	[M_MODE] = "%s sets mode %s",
	[M_NOT_CHAN] = "This is the server's talk: /join #channel, /msg nick text",
	[M_UNKNOWN] = "Unknown command: %s (/join, /part, /msg, /query, /me, /nick, /topic, /quit, /close)",
	[M_NICK_USED] = "The nick %s is taken, trying %s",
	[M_NOT_CONN] = "Not connected",
	[M_FULL] = "Too many talks open: close one (/close)",
	[M_USAGE] = "Usage: %s",
	[M_SELF_KICK] = "you were kicked by %s (%s)",
	[M_SELF_NICK] = "you are now %s",
	[M_NAMES] = "In the channel: %s",
	[M_DENIED] = "Not let in: a wrong nick or password",
};

/* ---------------------------------------------------------------- small things */
static void copy(char *d, const char *s, size_t n)
{
	size_t k = strlen(s);
	if (k >= n) {
		k = n - 1;
		while (k && ((unsigned char)s[k] & 0xC0) == 0x80) k--;   /* not inside a UTF-8 character */
	}
	memcpy(d, s, k);
	d[k] = 0;
}
static int low(int c)
{
	if (c >= 'A' && c <= 'Z') return c + 32;
	if (c == '[') return '{';
	if (c == ']') return '}';
	if (c == '\\') return '|';
	return c;
}
int irc_cmp(const char *a, const char *b)
{
	while (*a && low((unsigned char)*a) == low((unsigned char)*b)) { a++; b++; }
	return low((unsigned char)*a) - low((unsigned char)*b);
}
static int is_chan(const char *s) { return *s == '#' || *s == '&' || *s == '+' || *s == '!'; }
static void send(struct irc *c, const char *fmt, ...)
{
	char b[513];
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(b, sizeof b, fmt, ap);
	va_end(ap);
	if (n < 0) return;
	if (n > 510) {                          /* a line is 512 with CR LF: cut, not inside a character */
		n = 510;
		while (n && ((unsigned char)b[n] & 0xC0) == 0x80) n--;
		b[n] = 0;
	}
	if (c->out) c->out(c->ctx, b);
}
void irc_strip(char *s)
{
	char *d = s;
	for (char *p = s; *p;) {
		unsigned char k = (unsigned char)*p;
		if (k == 3) {                   /* ^C fg[,bg]: digits 1-2 each */
			p++;
			int n = 0;
			while (n < 2 && *p >= '0' && *p <= '9') { p++; n++; }
			if (n && *p == ',' && p[1] >= '0' && p[1] <= '9') {
				p += 2;
				if (*p >= '0' && *p <= '9') p++;
			}
			continue;
		}
		if (k == 2 || k == 0x0F || k == 0x16 || k == 0x1D || k == 0x1F || k == 0x1E || k == 0x11) { p++; continue; }
		if (k < 0x20 && k != 1) { *d++ = ' '; p++; continue; }
		*d++ = *p++;
	}
	*d = 0;
}

/* ---------------------------------------------------------------- the talks and their lines */
int irc_find(struct irc *c, const char *name)
{
	for (int i = 1; i < IRC_TALKS; i++)
		if (c->t[i] && !irc_cmp(c->t[i]->name, name)) return i;
	return -1;
}
int irc_open(struct irc *c, const char *name, int kind)
{
	int i = irc_find(c, name);
	if (i >= 0) return i;
	for (i = 1; i < IRC_TALKS; i++)
		if (!c->t[i]) break;
	if (i == IRC_TALKS || !(c->t[i] = calloc(1, sizeof *c->t[i]))) { irc_add(c, c->cur, IRC_L_ERR, 0, "%s", irc_text[M_FULL]); return -1; }
	copy(c->t[i]->name, name, sizeof c->t[i]->name);
	c->t[i]->kind = (uint8_t)kind;
	c->list_gen++;
	return i;
}
void irc_close(struct irc *c, int i)
{
	if (i <= 0 || i >= IRC_TALKS || !c->t[i]) return;
	free(c->t[i]);
	c->t[i] = 0;
	if (c->cur == i) {
		int k = i - 1;
		while (k > 0 && !c->t[k]) k--;
		c->cur = k;
	}
	c->list_gen++;
}
void irc_show(struct irc *c, int i)
{
	if (i < 0 || i >= IRC_TALKS || !c->t[i]) return;
	c->cur = i;
	if (c->t[i]->unread || c->t[i]->hl) { c->t[i]->unread = 0; c->t[i]->hl = 0; }
	c->list_gen++;
}
static void put(struct irc_talk *t, int kind, const char *now, const char *who, const char *text)
{
	size_t nw = who ? strlen(who) : 0, nt = strlen(text);
	if (nt > 1024) nt = 1024;
	uint32_t len = (uint32_t)(1 + 5 + nw + 1 + nt + 1 + 2);
	if (t->used + len > IRC_ARENA || t->nlines >= IRC_LINES) {   /* the oldest quarter (or more) out */
		uint32_t at = 0, n = 0, keep = t->nlines * 3 / 4;
		while (at < t->used && (t->nlines - n > keep || t->used - at + len > IRC_ARENA * 3 / 4)) {
			at += (uint32_t)(1 + 5) + (uint32_t)strlen((char *)t->arena + at + 6) + 1;
			at += (uint32_t)strlen((char *)t->arena + at) + 1 + 2;
			n++;
		}
		memmove(t->arena, t->arena + at, t->used - at);
		t->used -= at;
		t->nlines -= n;
	}
	uint8_t *p = t->arena + t->used;
	*p++ = (uint8_t)kind;
	memcpy(p, now, 5);
	p += 5;
	if (nw) memcpy(p, who, nw);
	p[nw] = 0;
	p += nw + 1;
	memcpy(p, text, nt);
	p[nt] = 0;
	p += nt + 1;
	*p++ = (uint8_t)(len >> 8);
	*p++ = (uint8_t)len;
	t->used += len;
	t->nlines++;
	t->gen++;
}
void irc_add(struct irc *c, int i, int kind, const char *who, const char *fmt, ...)
{
	if (i < 0 || i >= IRC_TALKS || !c->t[i]) i = 0;
	struct irc_talk *t = c->t[i];
	char b[1100];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(b, sizeof b, fmt, ap);
	va_end(ap);
	irc_strip(b);
	put(t, kind, c->now, who, b);
	int k = kind & 15;
	if (i != c->cur && (k == IRC_L_MSG || k == IRC_L_ACT || k == IRC_L_NOTICE) && !(kind & IRC_L_SELF)) {
		if (t->unread < 999) t->unread++;
		if (t->kind == IRC_PRIV || (kind & IRC_L_HL)) t->hl = 1;
		c->list_gen++;
	}
}
int irc_rec(const struct irc_talk *t, uint32_t k, struct irc_rec *r)
{
	if (k >= t->nlines) return 0;
	uint32_t end = t->used;
	for (uint32_t j = 0;; j++) {
		uint32_t len = (uint32_t)t->arena[end - 2] << 8 | t->arena[end - 1];
		uint32_t at = end - len;
		if (j == k) {
			const char *p = (const char *)t->arena + at;
			static char tm[6];
			r->kind = (uint8_t)p[0];
			memcpy(tm, p + 1, 5);
			tm[5] = 0;
			r->time = tm;
			r->who = p + 6;
			r->text = r->who + strlen(r->who) + 1;
			return 1;
		}
		end = at;
	}
}

/* ---------------------------------------------------------------- the nicks of a channel */
static int rank(const char *n) { return *n == '~' || *n == '&' || *n == '@' ? 0 : *n == '%' || *n == '+' ? 1 : 2; }
static const char *bare(const char *n) { while (*n == '~' || *n == '&' || *n == '@' || *n == '%' || *n == '+') n++; return n; }
static int by_rank(const void *a, const void *b)
{
	const char *x = *(const char *const *)a, *y = *(const char *const *)b;
	int d = rank(x) - rank(y);
	return d ? d : irc_cmp(bare(x), bare(y));
}
static void names_sort(struct irc_talk *t, const char *from)
{
	char b[IRC_NAMES];
	copy(b, from, sizeof b);
	const char *v[512];
	int n = 0;
	for (char *p = strtok(b, " "); p && n < 512; p = strtok(0, " ")) v[n++] = p;
	qsort(v, (size_t)n, sizeof v[0], by_rank);
	char o[IRC_NAMES];
	size_t k = 0;
	o[0] = 0;
	for (int j = 0; j < n; j++) {
		size_t l = strlen(v[j]);
		if (k + l + 2 > sizeof o) break;
		if (k) o[k++] = ' ';
		memcpy(o + k, v[j], l);
		k += l;
		o[k] = 0;
	}
	memcpy(t->names, o, k + 1);
	t->nnames = (uint16_t)n;
}
static int names_has(const struct irc_talk *t, const char *nick)    /* its offset in names, -1 none */
{
	const char *p = t->names;
	while (*p) {
		const char *e = strchr(p, ' ');
		size_t l = e ? (size_t)(e - p) : strlen(p);
		const char *b = bare(p);
		char x[IRC_NICK];
		size_t bl = l - (size_t)(b - p);
		if (bl < sizeof x) {
			memcpy(x, b, bl);
			x[bl] = 0;
			if (!irc_cmp(x, nick)) return (int)(p - t->names);
		}
		if (!e) break;
		p = e + 1;
	}
	return -1;
}
static void names_del(struct irc_talk *t, const char *nick)
{
	int at = names_has(t, nick);
	if (at < 0) return;
	char *p = t->names + at, *e = strchr(p, ' ');
	if (e) memmove(p, e + 1, strlen(e + 1) + 1);
	else if (p > t->names) p[-1] = 0;
	else *p = 0;
	if (t->nnames) t->nnames--;
}
static void names_add(struct irc_talk *t, const char *nick)
{
	if (names_has(t, nick) >= 0) return;
	char b[IRC_NAMES];
	size_t a = strlen(t->names), l = strlen(nick);
	if (a + 1 + l + 1 > sizeof b) return;   /* no room: not listed */
	memcpy(b, t->names, a);
	if (a) b[a++] = ' ';
	memcpy(b + a, nick, l + 1);
	names_sort(t, b);
}
static void names_rename(struct irc_talk *t, const char *from, const char *to)
{
	int at = names_has(t, from);
	if (at < 0) return;
	char pre[4] = "";
	const char *p = t->names + at;
	size_t k = (size_t)(bare(p) - p);
	if (k < sizeof pre) { memcpy(pre, p, k); pre[k] = 0; }
	names_del(t, from);
	char n[IRC_NICK + 4];
	snprintf(n, sizeof n, "%s%s", pre, to);
	names_add(t, n);
}

/* ---------------------------------------------------------------- the protocol */
void irc_init(struct irc *c, const char *server, const char *nick, const char *chans, void (*out)(void *, const char *), void *ctx)
{
	memset(c, 0, sizeof *c);
	c->t[0] = calloc(1, sizeof *c->t[0]);
	if (c->t[0]) copy(c->t[0]->name, server, sizeof c->t[0]->name);
	copy(c->want, nick, sizeof c->want);
	copy(c->nick, nick, sizeof c->nick);
	copy(c->user, nick, sizeof c->user);
	copy(c->real, "Malvina IRC", sizeof c->real);
	copy(c->chans, chans ? chans : "", sizeof c->chans);
	memcpy(c->now, "00:00", 6);
	c->out = out;
	c->ctx = ctx;
}
void irc_free(struct irc *c)
{
	for (int i = 0; i < IRC_TALKS; i++) free(c->t[i]);
	memset(c->t, 0, sizeof c->t);
}
void irc_register(struct irc *c, const char *pass)
{
	c->registered = 0;
	c->nin = 0;
	c->over = 0;
	c->quit = 0;
	c->denied = 0;
	copy(c->nick, c->want, sizeof c->nick);
	if (pass && *pass) send(c, "PASS %s", pass);
	send(c, "NICK %s", c->nick);
	send(c, "USER %s 0 * :%s", c->user, c->real);
}
void irc_lost(struct irc *c, const char *why)
{
	c->registered = 0;
	for (int i = 0; i < IRC_TALKS; i++) {
		if (!c->t[i]) continue;
		if (i == 0 || c->t[i]->joined) irc_add(c, i, IRC_L_ERR, 0, "%s", why);
		c->t[i]->joined = 0;
		c->t[i]->names[0] = 0;
		c->t[i]->nnames = 0;
	}
	c->list_gen++;
}
void irc_feed(struct irc *c, const char *b, uint32_t n)
{
	for (uint32_t i = 0; i < n; i++) {
		char k = b[i];
		if (k == '\n' || k == '\r') {
			if (c->nin || c->over) {
				c->in[c->nin] = 0;
				c->nin = 0;
				c->over = 0;
				irc_line(c, c->in);
			}
			continue;
		}
		if (c->nin < 510) c->in[c->nin++] = k;
		else c->over = 1;
	}
}

/* the message's parts: prefix's nick, the command, up to 15 parameters (the last may have spaces) */
struct msg { char *nick, *cmd, *p[16]; int n; };
static void parse(char *s, struct msg *m)
{
	memset(m, 0, sizeof *m);
	if (*s == '@') {                        /* IRCv3 tags: not used */
		s = strchr(s, ' ');
		if (!s) return;
		while (*s == ' ') s++;
	}
	if (*s == ':') {
		m->nick = s + 1;
		s = strchr(s, ' ');
		if (!s) return;
		*s++ = 0;
		char *e = strchr(m->nick, '!');
		if (e) *e = 0;
		e = strchr(m->nick, '@');
		if (e) *e = 0;
	}
	while (*s == ' ') s++;
	m->cmd = s;
	while (*s && *s != ' ') s++;
	while (*s) {
		*s++ = 0;
		while (*s == ' ') s++;
		if (!*s) break;
		if (*s == ':' || m->n == 15) { m->p[m->n++] = *s == ':' ? s + 1 : s; break; }
		m->p[m->n++] = s;
		while (*s && *s != ' ') s++;
	}
}
static int me(struct irc *c, const char *n) { return n && !irc_cmp(n, c->nick); }
static void each_chan_with(struct irc *c, const char *nick, int kind, const char *fmt, const char *a, const char *b, const char *to)
{
	for (int i = 1; i < IRC_TALKS; i++) {
		struct irc_talk *t = c->t[i];
		if (!t) continue;
		int has = t->kind == IRC_CHAN ? names_has(t, nick) >= 0 : t->kind == IRC_PRIV && !irc_cmp(t->name, nick);
		if (!has) continue;
		irc_add(c, i, kind, 0, fmt, a, b);
		if (t->kind == IRC_CHAN) {
			if (to) names_rename(t, nick, to);
			else names_del(t, nick);
		} else if (to) {
			copy(t->name, to, sizeof t->name);
			c->list_gen++;
		}
	}
}
static int mentions(struct irc *c, const char *text)    /* our nick as a word in it */
{
	size_t l = strlen(c->nick);
	for (const char *p = text; (p = strstr(p, c->nick)); p++) {
		int a = p == text || !(((unsigned char)p[-1] | 32) >= 'a' && ((unsigned char)p[-1] | 32) <= 'z');
		char e = p[l];
		int b = !((e | 32) >= 'a' && (e | 32) <= 'z') && !(e >= '0' && e <= '9');
		if (a && b) return 1;
	}
	return 0;
}
static void privmsg(struct irc *c, struct msg *m, int notice)
{
	if (m->n < 2 || !m->nick) {
		if (m->n >= 2) irc_add(c, 0, IRC_L_NOTICE, "", "%s", m->p[1]);   /* the server's own NOTICE */
		return;
	}
	const char *to = m->p[0];
	char *text = m->p[1];
	int action = 0;
	size_t tl = strlen(text);
	if (text[0] == 1) {                     /* CTCP */
		if (tl > 1 && text[tl - 1] == 1) text[--tl] = 0;
		text++;
		if (!strncmp(text, "ACTION", 6) && (text[6] == ' ' || !text[6])) { action = 1; text += text[6] ? 7 : 6; }
		else {
			if (!notice && !strncmp(text, "VERSION", 7)) send(c, "NOTICE %s :\001VERSION Malvina IRC 1.0 (Karabas Go)\001", m->nick);
			else if (!notice && !strncmp(text, "PING", 4)) send(c, "NOTICE %s :\001%s\001", m->nick, text);
			return;
		}
	}
	int i;
	int priv = !is_chan(to);
	if (priv && (!m->nick || strchr(m->nick, '.'))) i = 0;   /* from the server */
	else if (priv && notice && irc_find(c, m->nick) < 0) i = c->cur;     /* a notice: where we are (NickServ) */
	else i = irc_open(c, priv ? m->nick : to, priv ? IRC_PRIV : IRC_CHAN);
	if (i < 0) i = 0;
	int kind = action ? IRC_L_ACT : notice ? IRC_L_NOTICE : IRC_L_MSG;
	if (!priv && mentions(c, text)) kind |= IRC_L_HL;
	irc_add(c, i, kind, m->nick, "%s", text);
}
static void denied(struct irc *c)
{
	if (!c->denied) irc_add(c, 0, IRC_L_ERR, 0, "%s", irc_text[M_DENIED]);
	c->denied = 1;
}
static void numeric(struct irc *c, int code, struct msg *m)
{
	if (code == 464 && !c->registered) { denied(c); return; }
	switch (code) {
	case 1:                                 /* welcome: the nick as the server took it, the channels joined */
		c->registered = 1;
		if (m->n >= 1) copy(c->nick, m->p[0], sizeof c->nick);
		if (m->nick && c->t[0]) { copy(c->t[0]->name, m->nick, sizeof c->t[0]->name); c->list_gen++; }
		if (m->n >= 2) irc_add(c, 0, IRC_L_SYS, 0, "%s", m->p[m->n - 1]);
		if (*c->chans) {
			char b[256];
			copy(b, c->chans, sizeof b);
			for (char *p = b; *p; p++) if (*p == ' ') *p = ',';
			send(c, "JOIN %s", b);
		}
		for (int i = 1; i < IRC_TALKS; i++)     /* again after a reconnection */
			if (c->t[i] && c->t[i]->kind == IRC_CHAN && irc_find(c, c->t[i]->name) == i && !strstr(c->chans, c->t[i]->name))
				send(c, "JOIN %s", c->t[i]->name);
		break;
	case 332: {                             /* the topic: me #chan :topic */
		if (m->n < 3) break;
		int i = irc_find(c, m->p[1]);
		if (i < 0) break;
		copy(c->t[i]->topic, m->p[2], sizeof c->t[i]->topic);
		irc_strip(c->t[i]->topic);
		irc_add(c, i, IRC_L_SYS, 0, irc_text[M_TOPIC], m->p[2]);
		break;
	}
	case 331: {
		if (m->n < 2) break;
		int i = irc_find(c, m->p[1]);
		if (i >= 0) irc_add(c, i, IRC_L_SYS, 0, "%s", irc_text[M_NO_TOPIC]);
		break;
	}
	case 353: {                             /* me = #chan :names */
		if (m->n < 4) break;
		int i = irc_find(c, m->p[2]);
		if (i < 0) break;
		struct irc_talk *t = c->t[i];
		size_t k = strlen(t->names_new), l = strlen(m->p[3]);
		if (k + l + 2 < sizeof t->names_new) {
			if (k) t->names_new[k++] = ' ';
			memcpy(t->names_new + k, m->p[3], l + 1);
		}
		break;
	}
	case 366: {
		if (m->n < 2) break;
		int i = irc_find(c, m->p[1]);
		if (i < 0) break;
		names_sort(c->t[i], c->t[i]->names_new);
		c->t[i]->names_new[0] = 0;
		c->list_gen++;
		break;
	}
	case 433: case 432: case 436:           /* the nick taken (or bad): before 001 "_" added */
		if (!c->registered) {
			char n[IRC_NICK];
			size_t l = strlen(c->nick);
			if (l + 1 < sizeof n) { memcpy(n, c->nick, l); n[l] = '_'; n[l + 1] = 0; }
			else { copy(n, c->nick, sizeof n); n[l - 1] = n[l - 1] == '_' ? '-' : '_'; }
			irc_add(c, 0, IRC_L_ERR, 0, irc_text[M_NICK_USED], c->nick, n);
			copy(c->nick, n, sizeof c->nick);
			send(c, "NICK %s", n);
		} else irc_add(c, c->cur, IRC_L_ERR, 0, "%s: %s", m->n >= 2 ? m->p[1] : "", m->n >= 3 ? m->p[m->n - 1] : "");
		break;
	default: {                              /* the rest: their text in the server's talk (errors where we are) */
		char b[600];
		size_t k = 0;
		b[0] = 0;
		for (int j = 1; j < m->n && k < sizeof b - 2; j++)
			k += (size_t)snprintf(b + k, sizeof b - k, "%s%s", k ? " " : "", m->p[j]);
		if (code == 4 || code == 5 || code == 366 || code == 333 || code == 329) break;   /* nothing for people */
		irc_add(c, code >= 400 && code < 600 ? c->cur : 0, code >= 400 && code < 600 ? IRC_L_ERR : IRC_L_SYS, 0, "%s", b);
	}
	}
}
void irc_line(struct irc *c, char *line)
{
	struct msg m;
	parse(line, &m);
	if (!m.cmd || !*m.cmd) return;
	const char *cmd = m.cmd;
	if (cmd[0] >= '0' && cmd[0] <= '9') { numeric(c, atoi(cmd), &m); return; }
	if (!strcmp(cmd, "PING")) { send(c, "PONG :%s", m.n ? m.p[0] : ""); return; }
	if (!strcmp(cmd, "PRIVMSG")) { privmsg(c, &m, 0); return; }
	if (!strcmp(cmd, "NOTICE")) { privmsg(c, &m, 1); return; }
	if (!strcmp(cmd, "JOIN") && m.n >= 1 && m.nick) {
		if (me(c, m.nick)) {
			int i = irc_open(c, m.p[0], IRC_CHAN);
			if (i < 0) return;
			c->t[i]->joined = 1;
			c->t[i]->names[0] = c->t[i]->names_new[0] = 0;
			c->t[i]->nnames = 0;
			irc_add(c, i, IRC_L_SYS, 0, irc_text[M_JOINED], m.p[0]);
			if (c->cur == 0 || !irc_cmp(c->join_show, m.p[0])) { irc_show(c, i); c->join_show[0] = 0; }
		} else {
			int i = irc_find(c, m.p[0]);
			if (i < 0) return;
			names_add(c->t[i], m.nick);
			irc_add(c, i, IRC_L_SYS, 0, irc_text[M_JOIN], m.nick);
			c->list_gen++;
		}
		return;
	}
	if (!strcmp(cmd, "PART") && m.n >= 1 && m.nick) {
		int i = irc_find(c, m.p[0]);
		if (i < 0) return;
		if (me(c, m.nick)) { irc_close(c, i); return; }
		names_del(c->t[i], m.nick);
		irc_add(c, i, IRC_L_SYS, 0, irc_text[M_PART], m.nick);
		c->list_gen++;
		return;
	}
	if (!strcmp(cmd, "KICK") && m.n >= 2) {
		int i = irc_find(c, m.p[0]);
		if (i < 0) return;
		const char *why = m.n >= 3 ? m.p[2] : "";
		if (me(c, m.p[1])) {
			c->t[i]->joined = 0;
			c->t[i]->names[0] = 0;
			c->t[i]->nnames = 0;
			irc_add(c, i, IRC_L_ERR, 0, irc_text[M_SELF_KICK], m.nick ? m.nick : "", why);
		} else {
			names_del(c->t[i], m.p[1]);
			char b[600];
			snprintf(b, sizeof b, irc_text[M_KICK], m.p[1], m.nick ? m.nick : "", why);
			irc_add(c, i, IRC_L_SYS, 0, "%s", b);
		}
		c->list_gen++;
		return;
	}
	if (!strcmp(cmd, "QUIT") && m.nick) {
		each_chan_with(c, m.nick, IRC_L_SYS, irc_text[M_QUIT], m.nick, m.n ? m.p[0] : "", 0);
		c->list_gen++;
		return;
	}
	if (!strcmp(cmd, "NICK") && m.nick && m.n >= 1) {
		if (me(c, m.nick)) {
			copy(c->nick, m.p[0], sizeof c->nick);
			copy(c->want, m.p[0], sizeof c->want);
			irc_add(c, c->cur, IRC_L_SYS, 0, irc_text[M_SELF_NICK], m.p[0]);
			for (int i = 1; i < IRC_TALKS; i++)
				if (c->t[i] && c->t[i]->kind == IRC_CHAN) names_rename(c->t[i], m.nick, m.p[0]);
		} else each_chan_with(c, m.nick, IRC_L_SYS, irc_text[M_NICK], m.nick, m.p[0], m.p[0]);
		c->list_gen++;
		return;
	}
	if (!strcmp(cmd, "TOPIC") && m.n >= 2) {
		int i = irc_find(c, m.p[0]);
		if (i < 0) return;
		copy(c->t[i]->topic, m.p[1], sizeof c->t[i]->topic);
		irc_strip(c->t[i]->topic);
		irc_add(c, i, IRC_L_SYS, 0, irc_text[M_TOPIC_SET], m.nick ? m.nick : "", m.p[1]);
		return;
	}
	if (!strcmp(cmd, "MODE") && m.n >= 2) {
		if (!is_chan(m.p[0])) return;   /* our own modes: nothing for people */
		int i = irc_find(c, m.p[0]);
		if (i < 0) return;
		char b[300];
		size_t k = 0;
		b[0] = 0;
		for (int j = 1; j < m.n && k < sizeof b - 2; j++) k += (size_t)snprintf(b + k, sizeof b - k, "%s%s", k ? " " : "", m.p[j]);
		irc_add(c, i, IRC_L_SYS, 0, irc_text[M_MODE], m.nick ? m.nick : "", b);
		/* +o / +v / -o / -v nick: its mark in the list */
		const char *f = m.p[1];
		int plus = 1, a = 2;
		for (; *f && a < m.n; f++) {
			if (*f == '+' || *f == '-') { plus = *f == '+'; continue; }
			if (*f == 'o' || *f == 'v') {
				const char *n = m.p[a++];
				int at = names_has(c->t[i], n);
				if (at >= 0) {
					char x[IRC_NICK + 2];
					snprintf(x, sizeof x, "%s%s", plus ? (*f == 'o' ? "@" : "+") : "", n);
					names_del(c->t[i], n);
					names_add(c->t[i], x);
				}
			} else if (strchr("bkleIqah", *f)) {
				if (*f != 'l' || plus) a++;     /* the modes with a parameter */
			}
		}
		c->list_gen++;
		return;
	}
	if (!strcmp(cmd, "FAIL") && m.n >= 2) {         /* IRCv3: FAIL command code [context] :text (Ergo) */
		if (!c->registered && !strcmp(m.p[1], "ACCOUNT_REQUIRED")) denied(c);
		else irc_add(c, c->cur, IRC_L_ERR, 0, "%s", m.p[m.n - 1]);
		return;
	}
	if (!strcmp(cmd, "ERROR")) { irc_add(c, 0, IRC_L_ERR, 0, "%s", m.n ? m.p[0] : "ERROR"); return; }
}

/* ---------------------------------------------------------------- what is typed */
static char *word(char **s)                     /* the next word of *s, its rest after it */
{
	char *p = *s;
	while (*p == ' ') p++;
	if (!*p) { *s = p; return 0; }
	char *w = p;
	while (*p && *p != ' ') p++;
	if (*p) *p++ = 0;
	while (*p == ' ') p++;
	*s = p;
	return w;
}
static void say(struct irc *c, int i, const char *to, const char *text, int action)
{
	if (action) send(c, "PRIVMSG %s :\001ACTION %s\001", to, text);
	else send(c, "PRIVMSG %s :%s", to, text);
	if (i >= 0) irc_add(c, i, (action ? IRC_L_ACT : IRC_L_MSG) | IRC_L_SELF, c->nick, "%s", text);
}
int irc_input(struct irc *c, const char *text)
{
	char b[600];
	copy(b, text, sizeof b);
	char *s = b;
	if (!*s) return 0;
	struct irc_talk *t = c->t[c->cur];
	if (s[0] != '/' || s[1] == '/') {
		if (s[0] == '/') s++;
		if (!c->registered) { irc_add(c, c->cur, IRC_L_ERR, 0, "%s", irc_text[M_NOT_CONN]); return 1; }
		if (!t || t->kind == IRC_SRV) { irc_add(c, 0, IRC_L_ERR, 0, "%s", irc_text[M_NOT_CHAN]); return 0; }
		say(c, c->cur, t->name, s, 0);
		return 0;
	}
	s++;
	char *v = word(&s);
	if (!v) return 0;
	for (char *p = v; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
	if (!strcmp(v, "close")) {              /* local: no connection needed */
		if (c->cur == 0) return 0;
		if (t->kind == IRC_CHAN && t->joined && c->registered) send(c, "PART %s", t->name);
		irc_close(c, c->cur);
		return 0;
	}
	if (!strcmp(v, "query")) {
		char *n = word(&s);
		if (!n) { irc_add(c, c->cur, IRC_L_ERR, 0, irc_text[M_USAGE], "/query nick"); return 0; }
		int i = irc_open(c, n, is_chan(n) ? IRC_CHAN : IRC_PRIV);
		if (i >= 0) irc_show(c, i);
		return 0;
	}
	if (!c->registered) { irc_add(c, c->cur, IRC_L_ERR, 0, "%s", irc_text[M_NOT_CONN]); return 1; }
	if (!strcmp(v, "join") || !strcmp(v, "j")) {
		char *ch = word(&s);
		if (!ch) { irc_add(c, c->cur, IRC_L_ERR, 0, irc_text[M_USAGE], "/join #channel [key]"); return 0; }
		char *key = word(&s);
		char n[64];
		snprintf(n, sizeof n, "%s%s", is_chan(ch) ? "" : "#", ch);
		copy(c->join_show, n, sizeof c->join_show);
		if (key) send(c, "JOIN %s %s", n, key);
		else send(c, "JOIN %s", n);
	} else if (!strcmp(v, "part") || !strcmp(v, "leave")) {
		char *ch = *s && is_chan(s) ? word(&s) : (t && t->kind == IRC_CHAN ? t->name : 0);
		if (!ch) { irc_add(c, c->cur, IRC_L_ERR, 0, irc_text[M_USAGE], "/part [#channel] [message]"); return 0; }
		if (*s) send(c, "PART %s :%s", ch, s);
		else send(c, "PART %s", ch);
	} else if (!strcmp(v, "msg") || !strcmp(v, "m")) {
		char *n = word(&s);
		if (!n || !*s) { irc_add(c, c->cur, IRC_L_ERR, 0, irc_text[M_USAGE], "/msg nick text"); return 0; }
		int i = irc_find(c, n);
		if (i < 0 && !is_chan(n) && strcmp(n, "NickServ") && strcmp(n, "ChanServ")) i = irc_open(c, n, IRC_PRIV);
		if (i < 0) {                    /* to a service / a channel not open: said where we are */
			send(c, "PRIVMSG %s :%s", n, s);
			irc_add(c, c->cur, IRC_L_MSG | IRC_L_SELF, c->nick, "-> %s: %s", n, s);
		} else {
			say(c, i, n, s, 0);
			irc_show(c, i);
		}
	} else if (!strcmp(v, "me")) {
		if (!t || t->kind == IRC_SRV) { irc_add(c, 0, IRC_L_ERR, 0, "%s", irc_text[M_NOT_CHAN]); return 0; }
		say(c, c->cur, t->name, s, 1);
	} else if (!strcmp(v, "nick")) {
		char *n = word(&s);
		if (!n) { irc_add(c, c->cur, IRC_L_ERR, 0, irc_text[M_USAGE], "/nick name"); return 0; }
		send(c, "NICK %s", n);
	} else if (!strcmp(v, "topic")) {
		if (!t || t->kind != IRC_CHAN) { irc_add(c, c->cur, IRC_L_ERR, 0, irc_text[M_USAGE], "/topic [text] (in a channel)"); return 0; }
		if (*s) send(c, "TOPIC %s :%s", t->name, s);
		else send(c, "TOPIC %s", t->name);
	} else if (!strcmp(v, "quit")) {
		c->quit = 1;
		send(c, "QUIT :%s", *s ? s : "Malvina IRC");
	} else if (!strcmp(v, "quote") || !strcmp(v, "raw")) {
		if (*s) send(c, "%s", s);
	} else irc_add(c, c->cur, IRC_L_ERR, 0, irc_text[M_UNKNOWN], v);
	return 0;
}
