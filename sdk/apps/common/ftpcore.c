/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О70.3 the FTP client's core (ftpcore.h). The data connection goes to the control connection's host (the port from PASV's answer, its
 * address not used: a server behind NAT names its own private one). */
#include <errno.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>
#include "ftpcore.h"

#define SILENCE 600                     /* 60 s without a byte: the connection is taken as gone */

void ftp_init(struct ftp *f) { memset(f, 0, sizeof *f); f->fd = -1; }
static int stopped(struct ftp *f) { return f->tick && f->tick(f->ctx); }

/* until fd is ready for ev; tenths: how long at most */
static int ready(struct ftp *f, int fd, int ev, int tenths, int deaf)
{
	for (int k = 0; k < tenths; k++) {
		struct pollfd p = { fd, (short)ev, 0 };
		int r = poll(&p, 1, 100);
		if (r > 0) return 0;
		if (r < 0 && errno != EINTR) { f->err = errno; return FTP_LOST; }
		if (!deaf && stopped(f)) return FTP_STOP;
	}
	f->err = ETIMEDOUT;
	return FTP_LOST;
}
static int dial(struct ftp *f, const char *port)
{
	struct addrinfo hi, *ai = 0;
	memset(&hi, 0, sizeof hi);
	hi.ai_family = AF_INET;
	hi.ai_socktype = SOCK_STREAM;
	int e = getaddrinfo(f->host, port, &hi, &ai);
	if (stopped(f)) { if (!e) freeaddrinfo(ai); return FTP_STOP; }
	if (e) { f->err = e; return FTP_NOHOST; }
	int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0), r = 0;
	if (fd < 0) { f->err = errno; freeaddrinfo(ai); return FTP_NOLINK; }
	if (connect(fd, ai->ai_addr, ai->ai_addrlen) < 0) {
		f->err = errno;
		if (errno == EINPROGRESS) {
			r = ready(f, fd, POLLOUT, 300, 0);
			int k = 0;
			socklen_t n = sizeof k;
			if (!r && getsockopt(fd, SOL_SOCKET, SO_ERROR, &k, &n) < 0) k = errno;
			if (!r && k) { f->err = k; r = FTP_NOLINK; }
			if (r == FTP_LOST) r = FTP_NOLINK;
		} else r = FTP_NOLINK;
	}
	freeaddrinfo(ai);
	if (r) { close(fd); return r; }
	return fd;
}
static long take(struct ftp *f, int fd, char *b, size_t n, int tenths, int deaf)       /* bytes, 0 the end, FTP_* */
{
	for (;;) {
		ssize_t r = recv(fd, b, n, MSG_DONTWAIT);
		if (r >= 0) return (long)r;
		if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) { f->err = errno; return FTP_LOST; }
		int k = ready(f, fd, POLLIN, tenths, deaf);
		if (k) return k;
	}
}
static int give(struct ftp *f, int fd, const char *b, size_t n)
{
	while (n) {
		ssize_t r = send(fd, b, n, MSG_DONTWAIT);
		if (r > 0) { b += r; n -= (size_t)r; continue; }
		if (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) { f->err = errno; return FTP_LOST; }
		int k = ready(f, fd, POLLOUT, SILENCE, 0);
		if (k) return k;
	}
	return 0;
}
static int gone(struct ftp *f, int r)           /* a control connection cut in the middle of an answer is of no more use */
{
	if (f->fd >= 0) close(f->fd);
	f->fd = -1;
	f->rn = 0;
	return r;
}

/* ---------------------------------------------------------------- the control connection */
static int ctl_line(struct ftp *f, char *b, size_t n, int tenths, int deaf)
{
	for (;;) {
		char *e = memchr(f->rb, '\n', f->rn);
		if (e) {
			size_t k = (size_t)(e - f->rb), c = k < n - 1 ? k : n - 1;
			memcpy(b, f->rb, c);
			b[c] = 0;
			if (c && b[c - 1] == '\r') b[c - 1] = 0;
			memmove(f->rb, e + 1, f->rn - k - 1);
			f->rn -= k + 1;
			return 0;
		}
		if (f->rn == sizeof f->rb) f->rn = 0;           /* a line too long: dropped */
		long r = take(f, f->fd, f->rb + f->rn, sizeof f->rb - f->rn, tenths, deaf);
		if (r <= 0) { if (!r) f->err = 0; return gone(f, r ? (int)r : FTP_LOST); }
		f->rn += (size_t)r;
	}
}
static int answer(struct ftp *f, int tenths, int deaf)
{
	char l[512];
	int r = ctl_line(f, l, sizeof l, tenths, deaf);
	if (r) return r;
	if (f->say) f->say(f->ctx, l);
	int code = atoi(l);
	if (strlen(l) > 3 && l[3] == '-') {             /* "123-" ... "123 " */
		char end[5];
		memcpy(end, l, 3);
		end[3] = ' ';
		end[4] = 0;
		do {
			if ((r = ctl_line(f, l, sizeof l, tenths, deaf)) != 0) return r;
			if (f->say) f->say(f->ctx, l);
		} while (strncmp(l, end, 4));
	}
	snprintf(f->last, sizeof f->last, "%s", l);
	return code;
}
static int to_1251(char *o, size_t n, const char *s);
int ftp_cmd(struct ftp *f, const char *verb, const char *arg)
{
	char b[700], a[600];
	if (f->fd < 0) { f->err = 0; return FTP_LOST; }
	if (arg && f->cp1251) { if (!to_1251(a, sizeof a, arg)) return FTP_BAD; arg = a; }
	if (strpbrk(verb, "\r\n") || (arg && strpbrk(arg, "\r\n"))) return FTP_BAD;
	int n = snprintf(b, sizeof b, arg ? "%s %s\r\n" : "%s\r\n", verb, arg);
	if (n >= (int)sizeof b) return FTP_BAD;
	int r = give(f, f->fd, b, (size_t)n);
	return r ? gone(f, r) : answer(f, SILENCE, 0);
}
int ftp_open(struct ftp *f)
{
	f->rn = 0;
	f->mlsd = f->cp1251 = 0;
	f->last[0] = 0;
	int fd = dial(f, f->port[0] ? f->port : "21");
	if (fd < 0) return fd;
	f->fd = fd;
	int c;
	while ((c = answer(f, SILENCE, 0)) == 120) ;            /* "ready in a few minutes" */
	if (c == 220) return 0;
	return gone(f, c < 0 ? c : FTP_NO);
}
int ftp_login(struct ftp *f, const char *user, const char *pass)
{
	int c = ftp_cmd(f, "USER", user);
	if (c == 331) {
		if (!pass) return 1;
		c = ftp_cmd(f, "PASS", pass);
	}
	if (c < 0) return c;
	if (c != 230 && c != 202) return FTP_LOGIN;
	c = ftp_cmd(f, "TYPE", "I");
	return c < 0 ? c : 0;
}
static void feature(void *ctx, const char *l)
{
	int *k = ctx;
	while (*l == ' ') l++;
	if (!strncasecmp(l, "MLST", 4) || !strncasecmp(l, "MLSD", 4)) *k |= 1;
	if (!strncasecmp(l, "UTF8", 4)) *k |= 2;
}
int ftp_ask(struct ftp *f)
{
	void (*say)(void *, const char *) = f->say;
	int (*tick)(void *) = f->tick;
	void *ctx = f->ctx;
	int k = 0;
	f->say = feature;                               /* its lines looked at, not shown: no tick meanwhile (it has another ctx) */
	f->tick = 0;
	f->ctx = &k;
	int c = ftp_cmd(f, "FEAT", 0);
	f->say = 0;
	if (c == 211 && k & 2) c = ftp_cmd(f, "OPTS", "UTF8 ON");
	f->say = say;
	f->tick = tick;
	f->ctx = ctx;
	f->mlsd = k & 1;
	return c < 0 ? c : 0;
}
void ftp_close(struct ftp *f, int bye)
{
	if (bye && f->fd >= 0 && give(f, f->fd, "QUIT\r\n", 6) == 0) answer(f, 20, 1);
	gone(f, 0);
}

/* ---------------------------------------------------------------- the data connection */
static int pasv(struct ftp *f)
{
	int c = ftp_cmd(f, "PASV", 0);
	if (c < 0) return c;
	const char *p = strchr(f->last, '(');
	unsigned a[6];
	if (c != 227) return FTP_NO;
	if (!p || sscanf(p + 1, "%u,%u,%u,%u,%u,%u", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]) != 6 || a[4] > 255 || a[5] > 255) return FTP_NO;
	char port[8];
	snprintf(port, sizeof port, "%u", a[4] * 256 + a[5]);
	return dial(f, port);
}
static int start(struct ftp *f, const char *verb, const char *path)    /* the data connection, the server is ready to use it */
{
	int d = pasv(f);
	if (d < 0) return d;
	int c = ftp_cmd(f, verb, path);
	if (c == 150 || c == 125) return d;
	close(d);
	return c < 0 ? c : FTP_NO;
}
static void cut(struct ftp *f) { if (f->fd >= 0) answer(f, 50, 1); }   /* a transfer left in the middle: its answer read (5 s), not to be taken for the next one's */

int64_t ftp_get(struct ftp *f, const char *verb, const char *path, int (*put)(void *c, const char *b, size_t n), void *c, int64_t want)
{
	static char b[4096];
	int64_t n = 0;
	int d = start(f, verb, path);
	f->took = 0;
	if (d < 0) return d;
	for (;;) {
		long k = take(f, d, b, sizeof b, SILENCE, 0);
		if (k == 0) break;
		int r = k < 0 ? (int)k : put(c, b, (size_t)k) ? FTP_DISK : stopped(f) ? FTP_STOP : 0;
		if (r) { int e = f->err; close(d); cut(f); f->err = e; return r; }
		n += k;
	}
	close(d);
	int code = answer(f, SILENCE, 0);
	if (code < 0) return code;
	/* the ESP8266 in its passive receive closes a link with bytes still kept in it by a reset, not a FIN: a server may call it a failure */
	if (code == 426 && want >= 0 && n == want) { f->took = 1; return n; }
	return code < 200 || code >= 300 ? FTP_NO : n;
}
int64_t ftp_put(struct ftp *f, const char *path, long (*get)(void *c, char *b, size_t n), void *c)
{
	static char b[4096];
	int64_t n = 0;
	int d = start(f, "STOR", path);
	if (d < 0) return d;
	for (;;) {
		long k = get(c, b, sizeof b);
		if (k == 0) break;
		int r = k < 0 ? FTP_DISK : give(f, d, b, (size_t)k);
		if (!r && stopped(f)) r = FTP_STOP;
		if (r) { int e = f->err; close(d); cut(f); f->err = e; return r; }
		n += k;
	}
	close(d);
	int code = answer(f, SILENCE, 0);
	return code < 0 ? code : code < 200 || code >= 300 ? FTP_NO : n;
}
int64_t ftp_size(struct ftp *f, const char *path)       /* -1: not told (no such file, or the server does not say); below: FTP_* - 100 */
{
	int c = ftp_cmd(f, "SIZE", path);
	if (c < 0) return c - 100;
	return c == 213 && strlen(f->last) > 4 ? atoll(f->last + 4) : -1;
}

/* ---------------------------------------------------------------- names */
static uint32_t of_1251(uint8_t c)
{
	static const uint16_t t[64] = {
		0x402,0x403,0x201A,0x453,0x201E,0x2026,0x2020,0x2021,0x20AC,0x2030,0x409,0x2039,0x40A,0x40C,0x40B,0x40F,
		0x452,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,0xFFFD,0x2122,0x459,0x203A,0x45A,0x45C,0x45B,0x45F,
		0xA0,0x40E,0x45E,0x408,0xA4,0x490,0xA6,0xA7,0x401,0xA9,0x404,0xAB,0xAC,0xAD,0xAE,0x407,
		0xB0,0xB1,0x406,0x456,0x491,0xB5,0xB6,0xB7,0x451,0x2116,0x454,0xBB,0x458,0x405,0x455,0x457 };
	return c < 0x80 ? c : c >= 0xC0 ? 0x410u + (c - 0xC0u) : t[c - 0x80];
}
int ftp_1251(char *o, size_t n, const char *s)
{
	size_t k = 0;
	for (; *s; s++) {
		uint32_t c = of_1251((uint8_t)*s);
		if (k + 4 > n) return 0;
		if (c < 0x80) o[k++] = (char)c;
		else if (c < 0x800) { o[k++] = (char)(0xC0 | c >> 6); o[k++] = (char)(0x80 | (c & 63)); }
		else { o[k++] = (char)(0xE0 | c >> 12); o[k++] = (char)(0x80 | (c >> 6 & 63)); o[k++] = (char)(0x80 | (c & 63)); }
	}
	o[k] = 0;
	return 1;
}
static uint32_t uni(const uint8_t **s)          /* a character, 0xFFFFFFFF not UTF-8 */
{
	const uint8_t *p = *s;
	uint32_t c = *p++;
	int n = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
	if (n < 0) return 0xFFFFFFFFu;
	if (n) c &= 0x3Fu >> n;
	while (n--) { if ((*p & 0xC0) != 0x80) return 0xFFFFFFFFu; c = c << 6 | (*p++ & 63); }
	*s = p;
	return c;
}
int ftp_utf8(const char *s)
{
	const uint8_t *p = (const uint8_t *)s;
	while (*p) if (uni(&p) == 0xFFFFFFFFu) return 0;
	return 1;
}
static int to_1251(char *o, size_t n, const char *s)
{
	const uint8_t *p = (const uint8_t *)s;
	size_t k = 0;
	while (*p) {
		uint32_t c = uni(&p), b = 0;
		while (b < 256 && of_1251((uint8_t)b) != c) b++;
		if (b == 256 || k + 1 >= n) return 0;
		o[k++] = (char)b;
	}
	o[k] = 0;
	return 1;
}

/* ---------------------------------------------------------------- a listing */
static int64_t when(int y, int m, int d, int hh, int mm, int ss)
{
	if (y < 1970 || y > 2107 || m < 1 || m > 12 || d < 1 || d > 31 || hh > 23 || mm > 59 || ss > 60) return 0;
	y -= m <= 2;
	int e = y / 400, yo = y - e * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	return ((int64_t)e * 146097 + yo * 365 + yo / 4 - yo / 100 + doy - 719468) * 86400 + hh * 3600L + mm * 60 + ss;
}
static int year_of(int64_t t) { int y = (int)(1970 + t / 31556952); while (when(y + 1, 1, 1, 0, 0, 0) <= t) y++; while (y > 1970 && when(y, 1, 1, 0, 0, 0) > t) y--; return y; }
static int name_of(struct ftp_ent *e, const char *s)    /* a plain name, never a path: a server's word goes into our folders */
{
	size_t n = strlen(s);
	if (!n || n >= sizeof e->name || !strcmp(s, ".") || !strcmp(s, "..") || strchr(s, '/')) return 0;
	for (size_t i = 0; i < n; i++) if ((uint8_t)s[i] < 32) return 0;
	memcpy(e->name, s, n + 1);
	return 1;
}
static int num(const char *s, int n)            /* n digits */
{
	int v = 0;
	for (int i = 0; i < n; i++) { if (s[i] < '0' || s[i] > '9') return -1; v = v * 10 + s[i] - '0'; }
	return v;
}
static int mlsd_line(const char *l, struct ftp_ent *e)
{
	const char *nm = strchr(l, ' ');
	int ok = 1;
	if (!nm) return 0;
	for (const char *p = l; p < nm; ) {
		const char *end = memchr(p, ';', (size_t)(nm - p)), *eq;
		if (!end) end = nm;
		eq = memchr(p, '=', (size_t)(end - p));
		if (eq) {
			size_t k = (size_t)(eq - p), v = (size_t)(end - eq - 1);
			const char *x = eq + 1;
			if (k == 4 && !strncasecmp(p, "type", 4)) {
				if (v == 3 && !strncasecmp(x, "dir", 3)) e->dir = 1;
				else if (v == 4 && (!strncasecmp(x, "cdir", 4) || !strncasecmp(x, "pdir", 4))) ok = 0;
				else if (v >= 6 && !strncasecmp(x, "OS.unix=s", v < 9 ? v : 9)) e->link = 1;
			} else if (k == 4 && !strncasecmp(p, "size", 4)) e->bytes = strtoull(x, 0, 10);
			else if (k == 6 && !strncasecmp(p, "modify", 6) && v >= 14)
				e->mtime = when(num(x, 4), num(x + 4, 2), num(x + 6, 2), num(x + 8, 2), num(x + 10, 2), num(x + 12, 2));
		}
		p = end + 1;
	}
	return ok && name_of(e, nm + 1);
}
#define WORDS 16
int ftp_line(const char *l, int mlsd, int64_t now, struct ftp_ent *e)
{
	static const char mon[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
	memset(e, 0, sizeof *e);
	if (mlsd) return mlsd_line(l, e);
	const char *w[WORDS], *p = l;                   /* where the words begin */
	int nw = 0;
	while (nw < WORDS) {
		while (*p == ' ') p++;
		if (!*p) break;
		w[nw++] = p;
		while (*p && *p != ' ') p++;
	}
	/* DOS: 12-31-24  03:04PM  <DIR> name; the year may have 4 digits */
	if (nw >= 4 && num(l, 2) > 0 && l[2] == '-' && num(l + 3, 2) > 0 && l[5] == '-') {
		int y = num(l + 6, 4);
		if (y < 0 && (y = num(l + 6, 2)) >= 0) y += y < 70 ? 2000 : 1900;
		int hh = num(w[1], 2), mm = num(w[1] + 3 * (hh >= 0), 2);
		if (hh < 0 || mm < 0) return 0;
		if (w[1][5] == 'P' && hh < 12) hh += 12;
		if (w[1][5] == 'A' && hh == 12) hh = 0;
		e->mtime = when(y, num(l, 2), num(l + 3, 2), hh, mm, 0);
		if (!strncmp(w[2], "<DIR>", 5)) e->dir = 1;
		else e->bytes = strtoull(w[2], 0, 10);
		return name_of(e, w[3]);
	}
	/* Unix: the date is looked for (the owner and the group may be missing, or have spaces); the size is before it */
	if (!strchr("-dl", l[0]) || nw < 5 || w[1] - w[0] < 10) return 0;
	e->dir = l[0] == 'd';
	e->link = l[0] == 'l';
	for (int i = 2; i + 3 < nw + 1 && i + 2 < nw; i++) {
		const char *at = 0;
		int day, y, hh = 0, mm = 0, m = 0;
		if (w[i - 1][0] < '0' || w[i - 1][0] > '9') continue;
		for (int k = 0; k < 12 && !at; k++) if (!strncasecmp(w[i], mon + 3 * k, 3) && w[i][3] == ' ') { at = w[i]; m = k + 1; }
		if (at) {
			day = atoi(w[i + 1]);
			const char *t = w[i + 2];
			const char *c = strchr(t, ':');
			if (c && c - t <= 2) {                  /* within half a year: no year told */
				hh = atoi(t); mm = atoi(c + 1);
				y = year_of(now);
				if (when(y, m, day, hh, mm, 0) > now + 86400) y--;
			} else y = num(t, 4);
			p = t;
		} else if (num(w[i], 4) > 0 && w[i][4] == '-' && w[i][7] == '-') {      /* 2024-12-31 15:04 */
			y = num(w[i], 4); m = num(w[i] + 5, 2); day = num(w[i] + 8, 2);
			hh = num(w[i + 1], 2); mm = hh < 0 ? -1 : num(w[i + 1] + 3, 2);
			p = w[i + 1];
		} else continue;
		if (y < 0 || day < 1 || hh < 0 || mm < 0) continue;
		e->mtime = when(y, m, day, hh, mm, 0);
		e->bytes = e->dir ? 0 : strtoull(w[i - 1], 0, 10);
		while (*p && *p != ' ') p++;
		if (*p) p++;                            /* one space, the name's own ones after it */
		char b[600];
		snprintf(b, sizeof b, "%s", p);
		char *arrow = e->link ? strstr(b, " -> ") : 0;
		if (arrow) *arrow = 0;
		return name_of(e, b);
	}
	return 0;
}
struct lst { struct ftp *f; int64_t now; int (*one)(void *, const struct ftp_ent *); void *c; char l[700]; size_t n; int mlsd; };
static int lines(void *ctx, const char *b, size_t n)
{
	struct lst *L = ctx;
	for (size_t i = 0; i < n; i++) {
		if (b[i] != '\n') { if (L->n < sizeof L->l - 1) L->l[L->n++] = b[i]; continue; }
		while (L->n && L->l[L->n - 1] == '\r') L->n--;
		L->l[L->n] = 0;
		L->n = 0;
		static struct ftp_ent e;
		static char u[768];
		if (!ftp_line(L->l, L->mlsd, L->now, &e)) continue;
		if (!ftp_utf8(e.name)) L->f->cp1251 = 1;
		if (L->f->cp1251) { if (!ftp_1251(u, sizeof u, e.name) || strlen(u) >= sizeof e.name) continue; strcpy(e.name, u); }
		if (L->one(L->c, &e)) return 1;
	}
	return 0;
}
int ftp_list(struct ftp *f, const char *path, int64_t now, int (*one)(void *c, const struct ftp_ent *e), void *c)
{
	static struct lst L;
	int r = ftp_cmd(f, "CWD", path);                /* LIST with a path: a space or a "-" in it is taken for options by some */
	if (r < 0) return r;
	if (r != 250 && r != 200) return FTP_NO;
	for (;;) {
		L = (struct lst){ .f = f, .now = now, .one = one, .c = c, .mlsd = f->mlsd };
		int64_t k = ftp_get(f, f->mlsd ? "MLSD" : "LIST", 0, lines, &L, -1);
		if (k == FTP_NO && f->mlsd && f->last[0] == '5' && f->last[1] == '0') { f->mlsd = 0; continue; }  /* said it can, cannot */
		if (k >= 0 && L.n) lines(&L, "\n", 1);
		if (k == FTP_NO && !strncmp(f->last, "426", 3)) return 0;      /* the reset of an ESP8266's link (above) */
		return k < 0 ? (int)k : 0;
	}
}
