/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О65: fujinet-network.h on Malvina OS: the ESP8266's sockets with lib tls, or the ZiFi32's own fetch (https: it first, its TLS
 * is many times quicker). HTTP/1.0, a connection for each answer; a TLS session is kept and resumed. Built on the PC too, http only
 * (tests/o65fuji). */
#include <errno.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>
#include "fujinet-network.h"
#ifdef __MALVINA_OS
#include "exec.h"
#include "dos.h"
#include "net.h"
#include "tls.h"
#endif

#define UNITS 8
#define HOPS 3                          /* redirections followed */
#ifndef FN_WAIT_S
#define FN_WAIT_S 60                    /* an answer that says nothing */
#endif
#define BUF 2048

NetworkStatus nw_status;
volatile int fn_malvina_stage;
int fn_malvina_tls;
static volatile int stop;

struct chan {
	int fd, fetch;                  /* fetch: the ZiFi32's stream */
#ifdef __MALVINA_OS
	mv_tls_t *tls;
#endif
	uint8_t trans, end, err;        /* end: nothing more from the server; err: 0, NETWORK_ERROR_* */
	int told;                       /* Content-Length told: left counts */
	int chunked, size_line;         /* left: of the chunk; size_line: the line of the next one comes */
	uint32_t left;
	int cr;                         /* OPEN_TRANS_CRLF: a \r kept back */
	int at, n;                      /* b[at..n): came, not given yet */
	char b[BUF + 1];
};
static struct chan *unit[UNITS];

void fn_malvina_break(int on) { stop = on; }

uint8_t network_unit(const char *s)
{
	return s && (s[0] == 'N' || s[0] == 'n') && s[1] >= '1' && s[1] <= '8' && s[2] == ':' ? (uint8_t)(s[1] - '0') : 1;
}
static const char *spec_url(const char *s)      /* after N: / N1:; 0 not a device */
{
	if (!s || (s[0] != 'N' && s[0] != 'n')) return 0;
	if (s[1] == ':') return s + 2;
	return s[1] >= '1' && s[1] <= '8' && s[2] == ':' ? s + 3 : 0;
}

struct url { int tls; char host[128], port[6]; char path[1024]; };
static int split(const char *s, struct url *u)  /* 0; -1 wrong, -2 another protocol */
{
	const char *p = strstr(s, "://");
	if (!p) return -1;
	if (p - s == 5 && !strncasecmp(s, "https", 5)) u->tls = 1;
	else if (p - s == 4 && !strncasecmp(s, "http", 4)) u->tls = 0;
	else return -2;
	strcpy(u->port, u->tls ? "443" : "80");
	size_t n = strcspn(p += 3, "/:?#");
	if (!n || n >= sizeof u->host) return -1;
	memcpy(u->host, p, n);
	u->host[n] = 0;
	p += n;
	if (*p == ':') {
		n = strspn(++p, "0123456789");
		if (!n || n > 5) return -1;
		memcpy(u->port, p, n);
		u->port[n] = 0;
		p += n;
	}
	if (*p && !strchr("/?#", *p)) return -1;
	n = strcspn(p, "#");
	if (n + 2 > sizeof u->path) return -1;
	for (size_t i = 0; i < n; i++) if ((unsigned char)p[i] <= ' ') return -1;
	snprintf(u->path, sizeof u->path, "%s%.*s", *p == '/' ? "" : "/", (int)n, p);
	return 0;
}

/* ---- bytes */
static int32_t raw(struct chan *c, char *b, int n)      /* waits; 0 the end, -1 c->err */
{
#ifdef __MALVINA_OS
	int ready = c->tls && mv_tls_pending(c->tls) > 0;
#else
	int ready = 0;
#endif
	for (int t = 0; !ready;) {
		struct pollfd p = { c->fd, POLLIN, 0 };
		if (stop) { c->err = NETWORK_ERROR_CONNECTION_ABORTED; return -1; }
		if (poll(&p, 1, 200) > 0) break;
		if (++t >= FN_WAIT_S * 5) { c->err = NETWORK_ERROR_GENERAL_TIMEOUT; return -1; }
	}
	int32_t k;
#ifdef __MALVINA_OS
	if (c->tls) {
		k = mv_tls_read(c->tls, b, (uint32_t)n);
		if (k < 0) {                    /* closed without close_notify: the length tells if it is whole */
			struct mv_tls_info i = { .size = sizeof i };
			mv_tls_info(c->tls, &i);
			if (i.reason == MV_TLS_TRUNCATED) k = 0;
		}
	} else if (c->fetch) k = mv_read(c->fd, b, (uint32_t)n);
	else
#endif
	k = (int32_t)recv(c->fd, b, (size_t)n, 0);
	if (k < 0) { c->err = stop ? NETWORK_ERROR_CONNECTION_ABORTED : NETWORK_ERROR_CONNECTION_RESET; return -1; }
	return k;
}
static int fill(struct chan *c)         /* more of the server's bytes: 1; 0: the end or an error */
{
	if (c->at < c->n) return 1;
	if (c->end || c->err) return 0;
	c->at = c->n = 0;
	int32_t k = raw(c, c->b, BUF);
	if (k > 0) { c->n = k; return 1; }
	if (k == 0) {
		c->end = 1;
		if (c->told || c->chunked) c->err = NETWORK_ERROR_CONNECTION_RESET;     /* the ends of those are seen before */
	}
	return 0;
}
static int chunk(struct chan *c)        /* the line with the next chunk's size taken: 1; 0: the end, an error */
{
	char l[40];
	int n = 0;
	for (;;) {
		if (!fill(c)) return 0;
		char k = c->b[c->at++];
		if (k == '\r') continue;
		if (k != '\n') { if (n < (int)sizeof l - 1) l[n++] = k; continue; }
		if (n) break;                   /* else the end of the chunk before */
	}
	l[n] = 0;
	char *e;
	unsigned long v = strtoul(l, &e, 16);
	if (e == l) { c->err = NETWORK_ERROR_GENERAL; return 0; }
	c->left = (uint32_t)v;
	c->size_line = 0;
	if (!v) c->end = 1, c->at = c->n = 0;
	return v != 0;
}
static int32_t body(struct chan *c, char *b, int n)     /* up to n of the body, at least one waited for; 0: the end, an error */
{
	if (c->chunked && c->size_line && !c->end && !c->err && !chunk(c)) return 0;
	if ((c->told && !c->left) || !fill(c)) { if (c->told && !c->left) c->end = 1; return 0; }
	int k = c->n - c->at;
	if (k > n) k = n;
	if ((c->told || c->chunked) && (uint32_t)k > c->left) k = (int)c->left;
	memcpy(b, c->b + c->at, (size_t)k);
	c->at += k;
	if (c->told || c->chunked) c->left -= (uint32_t)k;
	if (c->chunked && !c->left) c->size_line = 1;
	return k;
}
static int32_t give(struct chan *c, char *b, int n)     /* body by the program's line ends */
{
	if (c->trans == OPEN_TRANS_NONE || c->trans == OPEN_TRANS_LF) return body(c, b, n);
	for (;;) {
		int at = 0;
		if (c->cr && n < 2) {           /* the one kept back and what follows it do not fit */
			char k;
			if (body(c, &k, 1) <= 0) { c->cr = 0; *b = '\r'; return 1; }
			if (k == '\n') c->cr = 0;       /* else: it stays, k is \r's follower */
			else { c->at--; if (c->told || c->chunked) { c->left++; c->size_line = 0; } c->cr = 0; *b = '\r'; return 1; }
			*b = '\n';
			return 1;
		}
		int32_t k = body(c, b + c->cr, n - c->cr);
		if (k <= 0) { if (!c->cr) return 0; c->cr = 0; *b = '\r'; return 1; }
		if (c->cr) *b = '\r';
		k += c->cr;
		c->cr = 0;
		for (int i = 0; i < k; i++) {
			if (b[i] != '\r') b[at++] = b[i];
			else if (c->trans == OPEN_TRANS_CR) b[at++] = '\n';
			else if (i + 1 == k) c->cr = 1;
			else if (b[i + 1] != '\n') b[at++] = '\r';
		}
		if (at) return at;
	}
}

/* ---- a connection */
static void drop(struct chan *c)
{
#ifdef __MALVINA_OS
	if (c->tls) mv_tls_close(c->tls);
	if (c->fetch) mv_close(c->fd); else
#endif
	if (c->fd >= 0) close(c->fd);
#ifdef __MALVINA_OS
	c->tls = 0;
#endif
	c->fd = -1;
	c->fetch = 0;
}
#ifdef __MALVINA_OS
static uint32_t joined(void)
{
	struct mv_net_status s = { .size = sizeof s };
	return mv_net_status(&s) ? 0 : s.joined;
}
static int put(struct chan *c, const char *b, size_t n) { return c->tls ? mv_tls_write(c->tls, b, (uint32_t)n) : (int)send(c->fd, b, n, 0); }
static struct { char port[6]; struct mv_tls_session s; } sess[4];
static int secure(struct chan *c, const struct url *u)
{
	static int next;
	int k = 0;
	fn_malvina_stage = FN_TLS;
	while (k < 4 && (strcmp(sess[k].s.host, u->host) || strcmp(sess[k].port, u->port))) k++;
	if (k == 4) {
		k = next;
		next = (next + 1) & 3;
		memset(&sess[k], 0, sizeof sess[k]);
		strcpy(sess[k].port, u->port);
	}
	sess[k].s.size = sizeof sess[k].s;
	int32_t r = mv_tls_open(&c->tls, c->fd, u->host, MV_TLS_MONO, &sess[k].s);
	if (r == 0) return 0;
	struct mv_tls_info i = { .size = sizeof i };
	if (c->tls) mv_tls_info(c->tls, &i);
	fn_malvina_tls = (int)i.reason;
	return stop ? NETWORK_ERROR_CONNECTION_ABORTED : r == MV_ENOMEM ? NETWORK_ERROR_COULD_NOT_ALLOCATE_BUFFERS : NETWORK_ERROR_ACCESS_DENIED;
}
#else
static int put(struct chan *c, const char *b, size_t n) { return (int)send(c->fd, b, n, MSG_NOSIGNAL); }
static int secure(struct chan *c, const struct url *u) { (void)c; (void)u; return NETWORK_ERROR_NOT_IMPLEMENTED; }
#endif
static int dial(struct chan *c, const struct url *u)    /* 0, NETWORK_ERROR_* */
{
	struct addrinfo h = { 0 }, *ai = 0;
	h.ai_family = AF_INET;
	h.ai_socktype = SOCK_STREAM;
	fn_malvina_stage = FN_NAME;
	if (getaddrinfo(u->host, u->port, &h, &ai) || !ai) return stop ? NETWORK_ERROR_CONNECTION_ABORTED : NETWORK_ERROR_SERVICE_NOT_AVAILABLE;
	fn_malvina_stage = FN_CONNECT;
	int r = 0;
	c->fd = stop ? -1 : socket(AF_INET, SOCK_STREAM, 0);
	if (c->fd < 0 || connect(c->fd, ai->ai_addr, ai->ai_addrlen) < 0) r = stop ? NETWORK_ERROR_CONNECTION_ABORTED : NETWORK_ERROR_CONNECTION_REFUSED;
	freeaddrinfo(ai);
	return r ? r : u->tls ? secure(c, u) : 0;
}
static int head(struct chan *c, char *to, size_t tn)    /* the answer's head: its status, 0 none (c->err); to: Location */
{
	char l[1100];
	int code = 0;
	to[0] = 0;
	for (;;) {
		size_t n = 0;
		for (;;) {
			if (!fill(c)) { if (!c->err) c->err = NETWORK_ERROR_CONNECTION_RESET; return 0; }
			char k = c->b[c->at++];
			if (k == '\n') break;
			if (k != '\r' && n < sizeof l - 1) l[n++] = k;
		}
		l[n] = 0;
		if (!code) {
			if (sscanf(l, "HTTP/%*d.%*d %d", &code) != 1 || code < 100) { c->err = NETWORK_ERROR_GENERAL; return 0; }
			continue;
		}
		if (!n) return code;
		char *v = strchr(l, ':');
		if (!v) continue;
		*v++ = 0;
		while (*v == ' ') v++;
		if (!strcasecmp(l, "Content-Length")) { c->told = 1; c->left = (uint32_t)strtoul(v, 0, 10); }
		else if (!strcasecmp(l, "Transfer-Encoding") && strstr(v, "chunked")) c->chunked = c->size_line = 1;
		else if (!strcasecmp(l, "Location")) snprintf(to, tn, "%s", v);
	}
}
static int get(struct chan *c, const char *s)           /* the answer to s ready to be read: 0, NETWORK_ERROR_* */
{
	static struct url u;
	static char q[1400], to[1024];
	for (int hop = 0; hop <= HOPS; hop++) {
		int r = split(s, &u);
		if (r) return r == -2 ? NETWORK_ERROR_NOT_IMPLEMENTED : NETWORK_ERROR_INVALID_DEVICESPEC;
#ifdef __MALVINA_OS
		uint32_t j = joined(), esp = j >> MV_NET_ESP8266 & 1;
		if (!j) return NETWORK_ERROR_NETWORK_DOWN;
		if ((j >> MV_NET_ESP32 & 1) && (u.tls || !esp)) {
			char pt[8] = "";
			if (strcmp(u.port, u.tls ? "443" : "80")) snprintf(pt, sizeof pt, ":%s", u.port);
			snprintf(q, sizeof q, "%s://%s%s%s", u.tls ? "https" : "http", u.host, pt, u.path);
			fn_malvina_stage = FN_CONNECT;
			int32_t f = mv_net_fetch(q, 0);
			if (f >= 0) { c->fd = f; c->fetch = 1; return 0; }
			if (stop) return NETWORK_ERROR_CONNECTION_ABORTED;
			if (!esp) return f == MV_ENOENT ? NETWORK_ERROR_FILE_NOT_FOUND : f == MV_ENETDOWN ? NETWORK_ERROR_NETWORK_DOWN : NETWORK_ERROR_CONNECTION_REFUSED;
		}                               /* busy (music), a redirection, a refusal: by the ESP8266 */
#endif
		if ((r = dial(c, &u))) return r;
		int n = snprintf(q, sizeof q, "GET %s HTTP/1.0\r\nHost: %s%s%s\r\nUser-Agent: Malvina-FujiNet/1\r\nAccept: */*\r\nConnection: close\r\n\r\n",
		                 u.path, u.host, strcmp(u.port, u.tls ? "443" : "80") ? ":" : "", strcmp(u.port, u.tls ? "443" : "80") ? u.port : "");
		for (int at = 0; at < n;) {
			int k = put(c, q + at, (size_t)(n - at));
			if (k <= 0) return stop ? NETWORK_ERROR_CONNECTION_ABORTED : NETWORK_ERROR_CONNECTION_RESET;
			at += k;
		}
		fn_malvina_stage = FN_ANSWER;
		int code = head(c, to, sizeof to);
		if (!code) return c->err;
		if (code / 100 == 2) {
			if (c->chunked) c->told = 0;
			return 0;
		}
		if (code / 100 != 3 || !to[0]) return code == 401 || code == 403 ? NETWORK_ERROR_ACCESS_DENIED : code == 404 || code == 410 ? NETWORK_ERROR_FILE_NOT_FOUND
		                                      : code / 100 == 5 ? NETWORK_ERROR_SERVER_GENERAL : NETWORK_ERROR_CLIENT_GENERAL;
		drop(c);
		memset(c, 0, offsetof(struct chan, b));
		c->fd = -1;
		if (to[0] == '/' && to[1] != '/') {     /* on the same server */
			snprintf(q, sizeof q, "%s://%s:%s%s", u.tls ? "https" : "http", u.host, u.port, to);
			if (strlen(q) >= sizeof to) return NETWORK_ERROR_INVALID_DEVICESPEC;
			strcpy(to, q);
		}
		if (u.tls && strncasecmp(to, "https:", 6)) return NETWORK_ERROR_ACCESS_DENIED;          /* not down to http */
		s = to;
	}
	return NETWORK_ERROR_CLIENT_GENERAL;
}

static int all(struct chan *c, const char *b, int n)
{
	for (int at = 0; at < n;) {
		int k = stop ? -1 : put(c, b + at, (size_t)(n - at));
		if (k <= 0) return stop ? NETWORK_ERROR_CONNECTION_ABORTED : NETWORK_ERROR_CONNECTION_RESET;
		at += k;
	}
	return 0;
}
static int post(struct chan *c, const char *s, uint32_t size, int32_t (*more)(char *, uint32_t))
{
	static struct url u;
	static char q[BUF], to[64];
	int r = split(s, &u);
	if (r) return r == -2 ? NETWORK_ERROR_NOT_IMPLEMENTED : NETWORK_ERROR_INVALID_DEVICESPEC;
#ifdef __MALVINA_OS
	uint32_t j = joined();
	if (!j) return NETWORK_ERROR_NETWORK_DOWN;
	if (!(j >> MV_NET_ESP8266 & 1)) return NETWORK_ERROR_NOT_IMPLEMENTED;   /* the ZiFi32's fetch only reads */
#endif
	if (u.tls) return NETWORK_ERROR_NOT_IMPLEMENTED;
	if ((r = dial(c, &u))) return r;
	int n = snprintf(q, sizeof q, "POST %s HTTP/1.0\r\nHost: %s:%s\r\nUser-Agent: Malvina-FujiNet/1\r\nContent-Type: application/octet-stream\r\nContent-Length: %lu\r\nConnection: close\r\n\r\n",
	                 u.path, u.host, u.port, (unsigned long)size);
	if ((r = all(c, q, n))) return r;
	while (size) {
		int32_t k = more(q, size < sizeof q ? size : sizeof q);
		if (k <= 0) return NETWORK_ERROR_CLIENT_GENERAL;
		if ((r = all(c, q, (int)k))) return r;
		size -= (uint32_t)k;
	}
	fn_malvina_stage = FN_ANSWER;
	int code = head(c, to, sizeof to);
	if (!code) return c->err;
	if (c->chunked) c->told = 0;
	return code / 100 == 2 ? 0 : code / 100 == 5 ? NETWORK_ERROR_SERVER_GENERAL : NETWORK_ERROR_CLIENT_GENERAL;
}

/* ---- the calls */
static FN_ERR said(const struct chan *c)        /* nw_status from the channel */
{
	int n = c->n - c->at;
	if ((c->told || c->chunked) && (uint32_t)n > c->left) n = (int)c->left;
	nw_status.avail = (uint16_t)(n + c->cr);
	nw_status.status = !c->end && !c->err && !(c->told && !c->left);
	nw_status.errcode = c->err ? c->err : nw_status.status || nw_status.avail ? NETWORK_SUCCESS : NETWORK_ERROR_END_OF_FILE;
	return c->err ? FN_ERR_IO_ERROR : FN_ERR_OK;
}
static FN_ERR fails(uint8_t code, FN_ERR r)
{
	nw_status.avail = 0;
	nw_status.status = 0;
	nw_status.errcode = code;
	return r;
}
FN_ERR network_init(void)
{
#ifdef __MALVINA_OS
	if (!joined()) return fails(NETWORK_ERROR_NETWORK_DOWN, FN_ERR_OFFLINE);
#endif
	fails(NETWORK_SUCCESS, FN_ERR_OK);
	return FN_ERR_OK;
}
FN_ERR network_close(const char *s)
{
	if (!spec_url(s)) return fails(NETWORK_ERROR_INVALID_DEVICESPEC, FN_ERR_BAD_CMD);
	struct chan **c = &unit[network_unit(s) - 1];
	if (*c) { drop(*c); free(*c); *c = 0; }
	return FN_ERR_OK;
}
FN_ERR network_open(const char *s, uint8_t mode, uint8_t trans)
{
	const char *url = spec_url(s);
	if (!url) return fails(NETWORK_ERROR_INVALID_DEVICESPEC, FN_ERR_BAD_CMD);
	if ((mode != OPEN_MODE_HTTP_GET && mode != OPEN_MODE_HTTP_GET_H) || trans > OPEN_TRANS_CRLF) return fails(NETWORK_ERROR_NOT_IMPLEMENTED, FN_ERR_BAD_CMD);
	network_close(s);
	struct chan *c = calloc(1, sizeof *c);
	if (!c) return fails(NETWORK_ERROR_COULD_NOT_ALLOCATE_BUFFERS, FN_ERR_IO_ERROR);
	c->fd = -1;
	fn_malvina_tls = 0;
	int r = stop ? NETWORK_ERROR_CONNECTION_ABORTED : get(c, url);
	fn_malvina_stage = r ? FN_IDLE : FN_ANSWER;
	if (r) { drop(c); free(c); return fails((uint8_t)r, r == NETWORK_ERROR_NETWORK_DOWN ? FN_ERR_OFFLINE : FN_ERR_IO_ERROR); }
	c->trans = trans;
	unit[network_unit(s) - 1] = c;
	return said(c);
}
FN_ERR fn_malvina_post(const char *s, uint32_t size, int32_t (*more)(char *b, uint32_t n))
{
	const char *url = spec_url(s);
	if (!url) return fails(NETWORK_ERROR_INVALID_DEVICESPEC, FN_ERR_BAD_CMD);
	network_close(s);
	struct chan *c = calloc(1, sizeof *c);
	if (!c) return fails(NETWORK_ERROR_COULD_NOT_ALLOCATE_BUFFERS, FN_ERR_IO_ERROR);
	c->fd = -1;
	int r = stop ? NETWORK_ERROR_CONNECTION_ABORTED : post(c, url, size, more);
	fn_malvina_stage = r ? FN_IDLE : FN_ANSWER;
	if (r) { drop(c); free(c); return fails((uint8_t)r, FN_ERR_IO_ERROR); }
	c->trans = OPEN_TRANS_NONE;
	unit[network_unit(s) - 1] = c;
	return said(c);
}
static struct chan *of(const char *s) { return spec_url(s) ? unit[network_unit(s) - 1] : 0; }
FN_ERR network_status(const char *s, uint16_t *bw, uint8_t *conn, uint8_t *err)
{
	struct chan *c = of(s);
	FN_ERR r;
	if (!c) r = fails(NETWORK_ERROR_NOT_CONNECTED, FN_ERR_IO_ERROR);
	else {
		if (c->chunked && c->size_line && !c->end && !c->err && c->at < c->n) chunk(c);
		if (c->at >= c->n && !c->end && !c->err && !(c->told && !c->left)) {
			struct pollfd p = { c->fd, POLLIN, 0 };
#ifdef __MALVINA_OS
			if ((c->tls && mv_tls_pending(c->tls) > 0) || poll(&p, 1, 0) > 0) { fill(c); if (c->chunked && c->size_line && c->at < c->n) chunk(c); }
#else
			if (poll(&p, 1, 0) > 0) { fill(c); if (c->chunked && c->size_line && c->at < c->n) chunk(c); }
#endif
		}
		r = said(c);
	}
	if (bw) *bw = nw_status.avail;
	if (conn) *conn = nw_status.status;
	if (err) *err = nw_status.errcode;
	return r;
}
int16_t network_read_nb(const char *s, void *b, uint16_t len)
{
	struct chan *c = of(s);
	if (!c) { fails(NETWORK_ERROR_NOT_CONNECTED, 0); return -FN_ERR_IO_ERROR; }
	if (!b || !len || len > 32767) { fails(NETWORK_ERROR_GENERAL, 0); return -FN_ERR_BAD_CMD; }
	int32_t k = give(c, b, len);
	said(c);
	return (int16_t)(k > 0 ? k : c->err ? -FN_ERR_IO_ERROR : 0);
}
int16_t network_read(const char *s, void *b, uint16_t len)
{
	uint16_t n = 0;
	do {
		int16_t k = network_read_nb(s, (char *)b + n, (uint16_t)(len - n));
		if (k <= 0) return n ? (int16_t)n : k;
		n = (uint16_t)(n + k);
	} while (n < len);
	return (int16_t)n;
}
