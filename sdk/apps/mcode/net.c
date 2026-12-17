/* Malvina Code (О18.2): one question to the server (http://karabas.uk/api/malvina/code, karabas-go-api) in a task of
 * its own (a thread on the host), so the spinner turns while it waits. The ZiFi32: mv_net_fetch; else a TCP socket (the
 * ESP8266 on Malvina, the host's own in the test), HTTP/1.0 GET. One question at a time: a dropped one (Esc, the time
 * out) runs on alone and its reply is thrown away; a new question meanwhile is answered offline. The reply is plain
 * HTTP, so untrusted: at most MC_RMAX bytes, parsed by mc_net_parse into known tags only, the text cleaned to the
 * characters of the Malvina Mono font (no control bytes: no escape sequences reach the terminal). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <netdb.h>
#include <sys/socket.h>
#include <poll.h>
#include "mcode.h"
#ifdef __MALVINA_OS
#include "exec.h"
#include "dos.h"
#include "net.h"
#else
#include <pthread.h>
#endif

enum { J_IDLE, J_RUN, J_DONE, J_FAIL };
static struct {
	int state;                      /* J_*, __atomic: the task and the main loop */
	int drop;                       /* the main loop gave up on it: the task just ends */
	char url[1024];
	char body[MC_RMAX + 1];
	int len;
	int tmo_ms;
} J;

static int get(int *p) { return __atomic_load_n(p, __ATOMIC_SEQ_CST); }
static void set(int *p, int v) { __atomic_store_n(p, v, __ATOMIC_SEQ_CST); }

/* http://host[:port]/path -> its parts; 0 bad */
static int split(const char *url, char *host, size_t hn, char *port, char *path, size_t pn)
{
	if (strncmp(url, "http://", 7)) return 0;
	const char *h = url + 7, *e = h;
	while (*e && *e != '/' && *e != ':') e++;
	if (e == h || (size_t)(e - h) >= hn) return 0;
	memcpy(host, h, (size_t)(e - h));
	host[e - h] = 0;
	strcpy(port, "80");
	if (*e == ':') {
		const char *p = ++e;
		while (*e >= '0' && *e <= '9') e++;
		if (e == p || e - p > 5) return 0;
		memcpy(port, p, (size_t)(e - p));
		port[e - p] = 0;
	}
	if (*e != '/' || strlen(e) >= pn) return 0;
	strcpy(path, e);
	return 1;
}

/* over a socket: the body into J.body; 0 got (status 200), -1 failed */
static int by_socket(void)
{
	static char host[128], port[8], path[1024], req[1280];
	if (!split(J.url, host, sizeof host, port, path, sizeof path)) return -1;
	struct addrinfo h, *ai = 0;
	memset(&h, 0, sizeof h);
	h.ai_family = AF_INET;
	h.ai_socktype = SOCK_STREAM;
	if (getaddrinfo(host, port, &h, &ai) || !ai) return -1;
	int fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0) { freeaddrinfo(ai); return -1; }
	int c = connect(fd, ai->ai_addr, ai->ai_addrlen);
	freeaddrinfo(ai);
	int n = snprintf(req, sizeof req, "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: Malvina-Code/0.2\r\nConnection: close\r\n\r\n", path, host);
	if (c < 0 || n >= (int)sizeof req) { close(fd); return -1; }
	for (int at = 0; at < n;) {
		ssize_t k = send(fd, req + at, (size_t)(n - at), 0);
		if (k <= 0) { close(fd); return -1; }
		at += (int)k;
	}
	static char raw[MC_RMAX + 1024];
	size_t got = 0;
	for (int waited = 0;;) {           /* polled a second at a time: a dropped question ends its task soon */
		if (get(&J.drop) || waited >= J.tmo_ms) { close(fd); return -1; }
		if (got >= sizeof raw - 1) break;       /* more than MC_RMAX of body: cut (the parser drops the rest) */
		struct pollfd p = { fd, POLLIN, 0 };
		int pr = poll(&p, 1, 1000);
		if (pr == 0) { waited += 1000; continue; }
		if (pr < 0 && errno == EINTR) continue;
		ssize_t k = recv(fd, raw + got, sizeof raw - 1 - got, 0);
		if (k == 0) break;
		if (k < 0) { if (errno == EINTR) continue; close(fd); return -1; }
		got += (size_t)k;
	}
	close(fd);
	raw[got] = 0;
	int code = 0;
	if (sscanf(raw, "HTTP/%*d.%*d %d", &code) != 1 || code != 200) return -1;
	char *b = strstr(raw, "\r\n\r\n");
	if (!b) return -1;
	b += 4;
	size_t bl = got - (size_t)(b - raw);
	if (bl > MC_RMAX) bl = MC_RMAX;
	memcpy(J.body, b, bl);
	J.len = (int)bl;
	return 0;
}

#ifdef __MALVINA_OS
static int zifi(void)                   /* the ZiFi32 joined: mv_net_fetch */
{
	struct mv_net_status st = { .size = sizeof st };
	return mv_net_status(&st) == 0 && (st.joined >> MV_NET_ESP32 & 1);
}
static int by_fetch(void)
{
	struct mv_net_fetch f = { sizeof f, 0 };
	int32_t fd = mv_net_fetch(J.url, &f);
	if (fd < 0) return -1;
	int got = 0;
	for (;;) {
		if (get(&J.drop) || got >= MC_RMAX) break;
		int32_t k = mv_read(fd, J.body + got, (uint32_t)(MC_RMAX - got));
		if (k == 0) break;
		if (k < 0) { mv_close(fd); return -1; }
		got += k;
	}
	mv_close(fd);
	J.len = got;
	return 0;
}
static int32_t job(void *a)
#else
static void *job(void *a)
#endif
{
	(void)a;
	J.len = 0;
#ifdef __MALVINA_OS
	int r = zifi() ? by_fetch() : by_socket();
#else
	int r = by_socket();
#endif
	if (r == 0) J.body[J.len] = 0;
	if (get(&J.drop)) set(&J.state, J_IDLE);
	else set(&J.state, r == 0 ? J_DONE : J_FAIL);
	return 0;
}

static size_t u8char(const char *s)     /* the bytes of the UTF-8 character at s (1 for a bad byte) */
{
	unsigned char c = (unsigned char)*s;
	size_t n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
	for (size_t i = 1; i < n; i++) if (((unsigned char)s[i] & 0xC0) != 0x80) return 1;
	return n;
}

int mc_net_ask(const char *base, const char *lang, int model, const char *sid, const char *q, int tmo_ms)
{
	if (get(&J.state) == J_RUN) return -1;          /* the last one still runs (dropped or not) */
	static const char hx[] = "0123456789ABCDEF";
	int n = snprintf(J.url, sizeof J.url, "%s?v=1&l=%s&m=%d&s=%s&q=", base, lang, model, sid);
	if (n <= 0 || n >= (int)sizeof J.url) return -1;
	size_t at = (size_t)n;
	int chars = 0;
	for (const char *p = q; *p && chars < MC_QNET;) {      /* whole UTF-8 characters, %-encoded */
		size_t k = u8char(p);
		if (at + k * 3 >= sizeof J.url) break;
		for (size_t i = 0; i < k; i++, p++) {
			unsigned char c = (unsigned char)*p;
			if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') J.url[at++] = (char)c;
			else { J.url[at++] = '%'; J.url[at++] = hx[c >> 4]; J.url[at++] = hx[c & 15]; }
		}
		chars++;
	}
	J.url[at] = 0;
	J.tmo_ms = tmo_ms;
	set(&J.drop, 0);
	set(&J.state, J_RUN);
#ifdef __MALVINA_OS
	struct mv_spawn sp = { sizeof sp, job, 0, 8192, MV_PRI_NORMAL, { 0 }, "Malvina Code net" };
	if (mv_task_spawn(&sp) <= 0) { set(&J.state, J_IDLE); return -1; }
#else
	pthread_t t;
	if (pthread_create(&t, 0, job, 0)) { set(&J.state, J_IDLE); return -1; }
	pthread_detach(t);
#endif
	return 0;
}

int mc_net_state(void)                  /* 0 waiting, 1 the reply is in, -1 failed (no task: -1 too) */
{
	int s = get(&J.state);
	return s == J_RUN ? 0 : s == J_DONE ? 1 : -1;
}

const char *mc_net_body(int *n) { *n = J.len; return J.body; }

void mc_net_drop(void)                  /* done with it: a running one is left to end alone (its reply thrown away) */
{
	set(&J.drop, 1);
	if (get(&J.state) != J_RUN) set(&J.state, J_IDLE);
}

/* ---------------------------------------------------------------- the reply */
static const uint32_t font[][2] = {         /* Malvina Mono: tools/mkmvf.py CHARS that Liberation Mono has */
	{ 0x20, 0x7E }, { 0xA0, 0x17F }, { 0x2B8, 0x2B8 }, { 0x2E3, 0x2E3 }, { 0x3C0, 0x3C0 }, { 0x400, 0x45F },
	{ 0x490, 0x491 }, { 0x2010, 0x2010 }, { 0x2012, 0x2015 }, { 0x2017, 0x2022 }, { 0x2026, 0x2026 }, { 0x2030, 0x2030 },
	{ 0x2039, 0x203A }, { 0x2082, 0x2082 }, { 0x20AC, 0x20AC }, { 0x2116, 0x2116 }, { 0x2122, 0x2122 }, { 0x2190, 0x2195 },
	{ 0x2212, 0x2212 }, { 0x221A, 0x221A }, { 0x221E, 0x221E }, { 0x2260, 0x2260 }, { 0x2264, 0x2265 }, { 0x2500, 0x2500 },
	{ 0x2502, 0x2502 }, { 0x250C, 0x250C }, { 0x2510, 0x2510 }, { 0x2514, 0x2514 }, { 0x2518, 0x2518 }, { 0x251C, 0x251C },
	{ 0x2524, 0x2524 }, { 0x252C, 0x252C }, { 0x2534, 0x2534 }, { 0x253C, 0x253C }, { 0x2550, 0x256C }, { 0x2580, 0x2580 },
	{ 0x2584, 0x2584 }, { 0x2588, 0x2588 }, { 0x258C, 0x258C }, { 0x2590, 0x2593 },
};
static int in_font(uint32_t c)
{
	for (size_t i = 0; i < sizeof font / sizeof font[0]; i++) if (c >= font[i][0] && c <= font[i][1]) return 1;
	return 0;
}
static uint32_t decode(const char *s, size_t k)
{
	unsigned char c = (unsigned char)s[0];
	if (k == 1) return c < 0x80 ? c : 0xFFFD;
	uint32_t v = k == 2 ? c & 0x1F : k == 3 ? c & 0x0F : c & 0x07;
	for (size_t i = 1; i < k; i++) v = v << 6 | ((unsigned char)s[i] & 0x3F);
	return v;
}

/* the reply body (b, n) parsed into r: 0 a reply, -1 not one (no "MC1 " first line, no answer) */
int mc_net_parse(const char *b, int n, struct mc_reply *r)
{
	static const char *const tags[] = { "say", "tool", "res", "del", "add", "note" };
	static const char kinds[] = { MC_SAY, MC_TOOL, MC_RES, MC_DEL, MC_ADD, MC_NOTE };
	memset(r, 0, sizeof *r);
	int at = 0, first = 1, says = 0;
	while (at < n) {
		int e = at;
		while (e < n && b[e] != '\n') e++;
		int len = e - at;
		const char *l = b + at;
		if (len && l[len - 1] == '\r') len--;
		at = e + 1;
		if (first) {
			first = 0;
			if (len < 6 || strncmp(l, "MC1 ", 4)) return -1;
			r->limit = len == 9 && !strncmp(l + 4, "limit", 5);
			continue;
		}
		int kind = -1;
		const char *t = 0;
		for (int i = 0; i < 6; i++) {
			size_t tl = strlen(tags[i]);
			if ((size_t)len > tl && !strncmp(l, tags[i], tl) && l[tl] == ' ') { kind = kinds[i]; t = l + tl + 1; len -= (int)tl + 1; break; }
		}
		if (kind < 0 || r->n >= MC_RLINES) continue;
		char *o = r->line[r->n].text;
		size_t on = 0;
		for (int i = 0; i < len && on + 4 < sizeof r->line[0].text;) {
			size_t k = u8char(t + i);
			if (i + (int)k > len) k = 1;
			uint32_t c = decode(t + i, k);
			if (c >= 0x20 && c != 0x7F && in_font(c)) { memcpy(o + on, t + i, k); on += k; }
			else o[on++] = '?';
			i += (int)k;
		}
		o[on] = 0;
		r->line[r->n++].kind = (char)kind;
		if (kind == MC_SAY) says++;
	}
	return says ? 0 : -1;
}
