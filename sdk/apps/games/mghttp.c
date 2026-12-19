/* Malvina OS (О21): HTTP GET for MG1 (mghttp.h). */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <errno.h>
#include <netdb.h>
#include <sys/socket.h>
#include <poll.h>
#include "mghttp.h"
#ifdef __MALVINA_OS
#include "exec.h"
#include "dos.h"
#include "net.h"
#endif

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

static int stopped(const struct mg_http_ctx *c) { return c && c->stop && *c->stop; }

static int by_socket(const struct mg_http_ctx *c, int tmo, const char *url, char *body, int max)
{
	static char host[128], port[8], path[1100], req[1300], raw[16384 + 1024];
	if (!split(url, host, sizeof host, port, path, sizeof path)) return -1;
	static char ahost[128], aport[8];       /* the last address found: asked again only after a failed connect */
	static struct sockaddr_storage addr;
	static socklen_t alen;
	if (!alen || strcmp(host, ahost) || strcmp(port, aport)) {
		struct addrinfo h, *ai = 0;
		memset(&h, 0, sizeof h);
		h.ai_family = AF_INET;
		h.ai_socktype = SOCK_STREAM;
		if (getaddrinfo(host, port, &h, &ai) || !ai) return -1;
		alen = ai->ai_addrlen <= sizeof addr ? ai->ai_addrlen : 0;
		memcpy(&addr, ai->ai_addr, alen);
		freeaddrinfo(ai);
		strcpy(ahost, host);
		strcpy(aport, port);
	}
	int fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0) return -1;
	int cn = connect(fd, (struct sockaddr *)&addr, alen);
	if (cn < 0) alen = 0;
	int n = snprintf(req, sizeof req, "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: Malvina-Games/1\r\nConnection: close\r\n\r\n", path, host);
	if (cn < 0 || n >= (int)sizeof req) { close(fd); return -1; }
	for (int at = 0; at < n;) {
		ssize_t k = send(fd, req + at, (size_t)(n - at), 0);
		if (k <= 0) { close(fd); return -1; }
		at += (int)k;
	}
	size_t got = 0, cap = sizeof raw - 1;
	int whole = 0;
	if (cap > (size_t)max + 1024) cap = (size_t)max + 1024;
	for (int waited = 0;;) {
		if (stopped(c) || waited >= tmo) { close(fd); return -1; }
		if (got >= cap) break;
		struct pollfd p = { fd, POLLIN, 0 };
		int pr = poll(&p, 1, 1000);
		if (pr == 0) { waited += 1000; continue; }
		if (pr < 0 && errno == EINTR) continue;
		ssize_t k = recv(fd, raw + got, cap - got, 0);
		if (k == 0) break;
		if (k < 0) { if (errno == EINTR) continue; close(fd); return -1; }
		got += (size_t)k;
		raw[got] = 0;
		char *he = whole ? 0 : strstr(raw, "\r\n\r\n");    /* the length told: no wait for the server to close */
		if (he) {
			whole = 1;
			for (char *l = strstr(raw, "\r\n"); l && l < he; l = strstr(l + 2, "\r\n")) {
				unsigned long cl;
				if (!strncasecmp(l + 2, "Content-Length:", 15) && sscanf(l + 17, "%lu", &cl) == 1 && cl < cap && (size_t)(he + 4 - raw) + cl < cap) cap = (size_t)(he + 4 - raw) + cl;
			}
		}
	}
	close(fd);
	raw[got] = 0;
	int code = 0;
	if (sscanf(raw, "HTTP/%*d.%*d %d", &code) != 1 || code != 200) return -1;
	char *b = strstr(raw, "\r\n\r\n");
	if (!b) return -1;
	b += 4;
	int bl = (int)(got - (size_t)(b - raw));
	if (bl > max) bl = max;
	memcpy(body, b, (size_t)bl);
	return bl;
}

#ifdef __MALVINA_OS
/* the ZiFi32 only when the ESP8266 has no network: a game polls every few seconds, and a fetch holds the ZiFi32's
 * other work (its radio, Audius: OS-API 79) while it waits */
static int zifi(void)
{
	struct mv_net_status st = { .size = sizeof st };
	return mv_net_status(&st) == 0 && !(st.joined >> MV_NET_ESP8266 & 1) && (st.joined >> MV_NET_ESP32 & 1);
}

static int by_fetch(const struct mg_http_ctx *c, const char *url, char *body, int max)
{
	struct mv_net_fetch f = { sizeof f, 0 };
	int32_t fd = mv_net_fetch(url, &f);
	if (fd < 0) return -1;
	int got = 0;
	for (;;) {
		if (stopped(c)) { mv_close(fd); return -1; }
		if (got >= max) break;
		int32_t k = mv_read(fd, body + got, (uint32_t)(max - got));
		if (k == 0) break;
		if (k < 0) { mv_close(fd); return -1; }
		got += k;
	}
	mv_close(fd);
	return got;
}
#endif

int mg_http(void *ctx, const char *url, char *body, int max)
{
	const struct mg_http_ctx *c = ctx;
	int tmo = c && c->tmo_ms > 0 ? c->tmo_ms : 15000;
#ifdef __MALVINA_OS
	if (zifi()) return by_fetch(c, url, body, max);
#endif
	return by_socket(c, tmo, url, body, max);
}
