/* wget [-q] [-O FILE] URL | curl [-s] [-o FILE] URL (Н1.6; curl.c is this file): https://, http://, gopher://.
 * With the ZiFi32 joined: its stream (mv_net_fetch: the ESP32's TLS, GET only, no redirects, a non-2xx answer not
 * named; gopher://host/<type><selector> given to it as /<type>/<selector>, the form its firmware takes). Else over the ESP8266: an HTTP/1.0 GET on a socket (redirects followed, up to 5), https:// through lib tls
 * (slow: its handshake takes 9-60 s), gopher: the selector. wget writes to the URL's last name (index.html), -O -:
 * to stdout, and tells how it goes on stderr (-q: not); curl writes to stdout (-o FILE), says only errors (-s: none).
 * Exit 0: all of it came, 1: an error (the file may hold a part), 2: bad usage, 130: Ctrl+C. */
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "cmd.h"
#include "exec.h"
#include "net.h"
#include "tls.h"

#ifndef CURL
#define CURL 0
#endif
#define USAGE (CURL ? "curl [-s] [-o FILE] URL" : "wget [-q] [-O FILE] URL")
#define REDIRECTS 5

struct url { char scheme[8], host[128], path[512]; int port; };
static int quiet, talk;

static int say(const char *what, const char *why) { return quiet ? 1 : errs(what, why); }

/* scheme://host[:port][/path]: 1 parsed */
static int url_parse(const char *s, struct url *u)
{
	const char *p = strstr(s, "://");
	if (!p || (size_t)(p - s) >= sizeof u->scheme) return 0;
	memcpy(u->scheme, s, (size_t)(p - s));
	u->scheme[p - s] = 0;
	u->port = !strcmp(u->scheme, "http") ? 80 : !strcmp(u->scheme, "https") ? 443 : !strcmp(u->scheme, "gopher") ? 70 : 0;
	if (!u->port) return 0;
	p += 3;
	size_t n = 0;
	while (*p && *p != '/' && *p != ':') { if (n + 1 >= sizeof u->host) return 0; u->host[n++] = *p++; }
	u->host[n] = 0;
	if (!n) return 0;
	if (*p == ':') {
		long v = 0;
		p++;
		if (*p < '0' || *p > '9') return 0;
		while (*p >= '0' && *p <= '9') { v = v * 10 + (*p++ - '0'); if (v > 65535) return 0; }
		if (!v) return 0;
		u->port = (int)v;
	}
	if (*p && *p != '/') return 0;
	if (strlen(*p ? p : "/") >= sizeof u->path) return 0;
	strcpy(u->path, *p ? p : "/");
	for (const char *q = s; *q; q++) if ((unsigned char)*q <= ' ') return 0;
	return 1;
}

/* the source: a ZiFi32 stream (fd), or a socket (fd) with lib tls (t) or plain; pre: the body read with the header */
struct src { int fd; mv_tls_t *t; char pre[2048]; size_t npre, at; };

static void src_close(struct src *c)
{
	if (c->t) mv_tls_close(c->t);
	if (c->fd >= 0) close(c->fd);
	c->t = 0;
	c->fd = -1;
	c->npre = c->at = 0;
}
static ssize_t src_read(struct src *c, void *b, size_t n)   /* 0 the end, -1 an error (said) */
{
	if (c->at < c->npre) {
		size_t k = c->npre - c->at < n ? c->npre - c->at : n;
		memcpy(b, c->pre + c->at, k);
		c->at += k;
		return (ssize_t)k;
	}
	if (c->t) {
		int32_t r = mv_tls_read(c->t, b, (uint32_t)n);
		if (r == MV_EINTR || cmd_break()) cmd_stop();
		if (r >= 0) return r;
		struct mv_tls_info i = { .size = sizeof i };
		mv_tls_info(c->t, &i);
		if (i.reason == MV_TLS_TRUNCATED) return 0;   /* the server closed without close_notify: the length tells */
		errno = (int)-r;
		return -1;
	}
	return cmd_read(c->fd, b, n);
}
static int src_write(struct src *c, const char *s, size_t n)
{
	while (n) {
		ssize_t k = c->t ? mv_tls_write(c->t, s, (uint32_t)n) : send(c->fd, s, n, 0);
		if (k <= 0) { errno = c->t ? (int)-k : errno; return -1; }
		s += k;
		n -= (size_t)k;
	}
	return 0;
}

static int dial(const struct url *u)            /* a connected TCP socket, -1 said */
{
	char ps[8];
	snprintf(ps, sizeof ps, "%d", u->port);
	struct addrinfo h = { 0 }, *ai = 0;
	h.ai_family = AF_INET;
	h.ai_socktype = SOCK_STREAM;
	int e = getaddrinfo(u->host, ps, &h, &ai);
	if (cmd_break()) cmd_stop();
	if (e) { say(u->host, e == EAI_NONAME ? "not found" : gai_strerror(e)); return -1; }
	int fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0) { freeaddrinfo(ai); if (!quiet) err("a socket", errno); return -1; }
	if (connect(fd, ai->ai_addr, ai->ai_addrlen) < 0) {
		int k = errno;
		freeaddrinfo(ai);
		close(fd);
		if (k == EINTR) cmd_stop();
		if (!quiet) err(u->host, k);
		return -1;
	}
	freeaddrinfo(ai);
	return fd;
}

static const char *tls_why(uint32_t r)
{
	static const char *const w[] = { "TLS failed", "TLS: the certificate is not trusted", "TLS: the certificate is for another name",
		"TLS: the certificate has expired (or is not valid yet)", "TLS: the clock is not set", "TLS: a protocol error",
		"TLS: the connection was cut", "TLS: no roots (/disk/System/Certs/roots.ta)", "TLS: the socket failed", "TLS: the server refused" };
	return r < sizeof w / sizeof w[0] ? w[r] : w[0];
}

/* over the ESP8266: opens u (following redirects), the body ready in c; its length or -1 unknown; -2 failed (said) */
static long long own_open(struct url *u, struct src *c)
{
	for (int hop = 0;; hop++) {
		c->fd = dial(u);
		if (c->fd < 0) return -2;
		if (!strcmp(u->scheme, "https")) {
			int32_t r = mv_tls_open(&c->t, c->fd, u->host, MV_TLS_MONO, 0);
			if (r == MV_EINTR) cmd_stop();
			if (r < 0) {
				struct mv_tls_info i = { .size = sizeof i };
				if (c->t) { mv_tls_info(c->t, &i); say(u->host, tls_why(i.reason)); }   /* *t only on MV_EPROTO */
				else if (!quiet) err(u->host, (int)-r);
				src_close(c);
				return -2;
			}
		}
		if (!strcmp(u->scheme, "gopher")) {     /* /<type><selector> */
			const char *sel = u->path[1] ? u->path + 2 : "";
			if (src_write(c, sel, strlen(sel)) < 0 || src_write(c, "\r\n", 2) < 0) { if (!quiet) err(u->host, errno); src_close(c); return -2; }
			return -1;
		}
		static char q[768];
		int n = snprintf(q, sizeof q, "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: Malvina-%s\r\nAccept: */*\r\nConnection: close\r\n\r\n",
		                 u->path, u->host, CURL ? "curl" : "wget");
		if (n >= (int)sizeof q || src_write(c, q, (size_t)n) < 0) { if (!quiet) err(u->host, errno); src_close(c); return -2; }
		/* the header: up to its blank line, into pre (what follows it: the body's start) */
		size_t got = 0;
		char *end = 0;
		while (!(end = got >= 4 ? strstr(c->pre, "\r\n\r\n") : 0)) {
			if (got + 1 >= sizeof c->pre) { say(u->host, "the answer's header is too long"); src_close(c); return -2; }
			ssize_t k = src_read(c, c->pre + got, sizeof c->pre - 1 - got);
			if (k < 0) { if (!quiet) err(u->host, errno); src_close(c); return -2; }
			if (!k) { say(u->host, "no answer"); src_close(c); return -2; }
			got += (size_t)k;
			c->pre[got] = 0;
		}
		int code = 0;
		if (sscanf(c->pre, "HTTP/%*d.%*d %d", &code) != 1) { say(u->host, "not an HTTP answer"); src_close(c); return -2; }
		long long len = -1;
		static char loc[512];
		loc[0] = 0;
		for (char *l = strstr(c->pre, "\r\n") + 2; l < end; l = strstr(l, "\r\n") + 2) {
			if (!strncasecmp(l, "Content-Length:", 15)) len = strtoll(l + 15, 0, 10);
			else if (!strncasecmp(l, "Location:", 9)) {
				const char *v = l + 9;
				while (*v == ' ') v++;
				size_t k = (size_t)(strstr(v, "\r\n") - v);
				if (k < sizeof loc) { memcpy(loc, v, k); loc[k] = 0; }
			}
		}
		c->at = (size_t)(end + 4 - c->pre);
		c->npre = got;
		if (code >= 300 && code < 400 && loc[0]) {
			src_close(c);
			if (hop >= REDIRECTS) { say(u->host, "too many redirects"); return -2; }
			static struct url v;
			v = *u;
			if (loc[0] == '/') { if (strlen(loc) >= sizeof v.path) { say(loc, "too long"); return -2; } strcpy(v.path, loc); }
			else if (!url_parse(loc, &v)) { say(loc, "not a URL to follow"); return -2; }
			*u = v;
			if (talk) fprintf(stderr, "%s: redirected to %s://%s:%d%s\n", cmd_name, u->scheme, u->host, u->port, u->path);
			continue;
		}
		if (code < 200 || code >= 300) {
			char w[32];
			snprintf(w, sizeof w, "HTTP %d", code);
			say(u->host, w);
			src_close(c);
			return -2;
		}
		return len;
	}
}

static const char *last_name(const char *path)  /* the URL's last name, without ?query; "" none */
{
	static char b[128];
	const char *s = strrchr(path, '/');
	s = s ? s + 1 : path;
	size_t n = strcspn(s, "?#");
	if (n >= sizeof b) n = sizeof b - 1;
	memcpy(b, s, n);
	b[n] = 0;
	return b;
}

int main(int argc, char **argv)
{
	cmd_name = CURL ? "curl" : "wget";
	unsigned char on[128] = { 0 };
	char *val[128] = { 0 };
	int i = cmd_opts(argc, argv, CURL ? "so:" : "qO:", USAGE, on, val);
	if (argc - i != 1) cmd_usage(USAGE);
	quiet = CURL && on['s'];
	talk = !CURL && !on['q'];
	struct url u;
	if (!url_parse(argv[i], &u)) { errs(argv[i], "not a URL (https://, http://, gopher://)"); cmd_usage(USAGE); }
	const char *name = CURL ? (on['o'] ? val['o'] : "-") : on['O'] ? val['O'] : last_name(u.path)[0] ? last_name(u.path) : "index.html";
	int to_out = !strcmp(name, "-");

	static struct src c;
	c.fd = -1;
	long long len = -1;
	struct mv_net_status st = { .size = sizeof st };
	int zifi = mv_net_status(&st) == 0 && (st.joined >> MV_NET_ESP32 & 1);
	uint64_t t0 = mv_time_us();
	if (zifi) {
		struct mv_net_fetch fi = { .size = sizeof fi };
		static char gu[700];
		const char *fu = argv[i];
		if (!strcmp(u.scheme, "gopher")) {      /* the firmware's form: "/<type>/<selector>" ("<type>/" skipped, the rest sent as it is) */
			char ty = u.path[1] ? u.path[1] : '1';
			const char *sel = u.path[1] ? u.path + 2 : "";
			int skip = strchr("0123456789+gIihs", ty) != 0;
			snprintf(gu, sizeof gu, "gopher://%s:%d/%s%s%s", u.host, u.port, skip ? (char[]){ ty, 0 } : "", skip ? "/" : "", sel);
			fu = gu;
		}
		int32_t fd = mv_net_fetch(fu, &fi);
		if (fd == MV_EINTR || cmd_break()) cmd_stop();
		if (fd < 0) {
			say(argv[i], fd == MV_ENOENT ? "the server did not answer 2xx (the ZiFi32 does not say what)"
			           : fd == MV_EHOSTUNREACH ? "no connection (or no TLS) to the host" : fd == MV_EBUSY ? "the ZiFi32 is busy with another download"
			           : cmd_strerror((int)-fd));
			return 1;
		}
		c.fd = (int)fd;
		len = fi.length == MV_NET_FETCH_UNKNOWN ? -1 : (long long)fi.length;
	} else {
		if (!quiet && !strcmp(u.scheme, "https") && talk) fprintf(stderr, "%s: no ZiFi32: TLS here, the handshake takes up to a minute\n", cmd_name);
		len = own_open(&u, &c);
		if (len == -2) return 1;
	}
	int ofd = 1;
	if (!to_out) {
		ofd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if (ofd < 0) { int e = errno; src_close(&c); return quiet ? 1 : err(name, e); }
	}
	if (talk) { fprintf(stderr, "%s: %s -> %s\n", cmd_name, argv[i], to_out ? "stdout" : name); }
	static char b[2048];
	long long got = 0;
	uint64_t shown = 0;
	int bad = 0, term = talk && term_cols(2) > 0;
	for (;;) {
		ssize_t k = src_read(&c, b, sizeof b);
		if (k < 0) { if (!quiet) err(len >= 0 && got < len ? "cut" : u.host, errno); bad = 1; break; }
		if (!k) break;
		if (to_out) out(b, (size_t)k);
		else for (ssize_t w = 0; w < k;) {
			ssize_t m = write(ofd, b + w, (size_t)(k - w));
			if (m <= 0) { if (!quiet) err(name, errno); bad = 1; break; }
			w += m;
		}
		if (bad) break;
		got += k;
		if (term && mv_time_us() - shown > 500000) {
			shown = mv_time_us();
			if (len >= 0) fprintf(stderr, "\r  %lld of %lld bytes", got, len); else fprintf(stderr, "\r  %lld bytes", got);
		}
	}
	if (to_out) out_flush();
	if (!to_out && close(ofd) < 0 && !bad) { if (!quiet) err(name, errno); bad = 1; }
	src_close(&c);
	if (!bad && len >= 0 && got != len) {
		char w[64];
		snprintf(w, sizeof w, "%lld of %lld bytes came", got, len);
		say("cut", w);
		bad = 1;
	}
	if (term) fprintf(stderr, "\r%*s\r", 40, "");
	if (talk) {
		uint64_t ms = (mv_time_us() - t0) / 1000;
		unsigned long bps = (unsigned long)(ms ? (uint64_t)got * 1000 / ms : 0);   /* under 10 KB/s: in bytes */
		fprintf(stderr, "%s: %s: %lld bytes in %lu.%lu s (%lu %s/s)%s\n", cmd_name, to_out ? "stdout" : name, got,
		        (unsigned long)(ms / 1000), (unsigned long)(ms / 100 % 10), bps < 10240 ? bps : bps / 1024, bps < 10240 ? "B" : "KB",
		        zifi ? ", ZiFi32" : ", ESP8266");
	}
	return bad;
}
