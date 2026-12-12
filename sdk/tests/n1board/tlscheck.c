/* Н1.3 board: lib tls on the real network.
 *   tlscheck <host> [path]          HTTPS GET of https://<host><path> (port 443) twice: a full handshake, then a resumed
 *                                   one; prints the times, the suite, the status line, the bytes and KB/s
 *   tlscheck -k <PC address> <port> tests/n1tlsc/tlsserv.py on the PC (its RSA port; NOVERIFY: its CA is a test one):
 *                                   echo 3000 bytes, 256 KB down, KB/s
 * Ends with "TLSCHECK n WRONG". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "net.h"
#include "tls.h"

static int bad;
static void ok(const char *what, int good) { printf("%-36s %s\n", what, good ? "ok" : "WRONG"); if (!good) bad++; }
static const char *why(uint32_t r)
{
	static const char *n[] = { "ok", "untrusted", "name", "expired", "clock", "protocol", "truncated", "roots", "socket", "alert" };
	return r < sizeof n / sizeof n[0] ? n[r] : "?";
}
static uint8_t pat(uint32_t i) { return (uint8_t)((i * 7 + (i >> 8)) & 255); }

static void show(mv_tls_t *t, const char *what)
{
	struct mv_tls_info i;
	memset(&i, 0, sizeof i);
	i.size = sizeof i;
	mv_tls_info(t, &i);
	printf("%s: %lu ms, suite %04x, %s, reason %s (bearssl %ld, socket %ld), clock %s\n", what,
	       (unsigned long)i.handshake_ms, (unsigned)i.suite, i.resumed ? "resumed" : "full", why(i.reason),
	       (long)i.bearssl, (long)i.sockerr, i.time_from_net ? "from the module" : "own");
}

static int32_t tcp(uint32_t ip, uint32_t port)
{
	int32_t fd = mv_net_socket(MV_NET_TCP);
	if (fd < 0) return fd;
	int32_t r = mv_net_connect(fd, ip, port);
	if (r) { mv_close(fd); return r; }
	return fd;
}

static void https(const char *host, const char *path, struct mv_tls_session *s, const char *what)
{
	uint32_t ip;
	int32_t r = mv_net_resolve(host, &ip);
	if (r) { printf("%s: resolve %ld\n", what, (long)r); ok(what, 0); return; }
	int32_t fd = tcp(ip, 443);
	if (fd < 0) { printf("%s: connect %ld\n", what, (long)fd); ok(what, 0); return; }
	mv_tls_t *t = 0;
	r = mv_tls_open(&t, fd, host, MV_TLS_MONO, s);
	if (t) show(t, what);
	if (r) { printf("%s: mv_tls_open %ld\n", what, (long)r); ok(what, 0); if (t) mv_tls_close(t); mv_close(fd); return; }
	char req[256];
	int n = snprintf(req, sizeof req, "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: Malvina-tlscheck\r\nConnection: close\r\n\r\n", path, host);
	mv_tls_write(t, req, (uint32_t)n);
	static char buf[4096];
	uint32_t total = 0;
	char status[64] = "";
	uint64_t t0 = mv_time_us();
	for (;;) {
		r = mv_tls_read(t, buf, sizeof buf - 1);
		if (r <= 0) break;
		if (!total) { buf[r] = 0; char *e = strstr(buf, "\r\n"); if (e) *e = 0; snprintf(status, sizeof status, "%s", buf); }
		total += (uint32_t)r;
	}
	uint32_t ms = (uint32_t)((mv_time_us() - t0) / 1000);
	struct mv_tls_info i;
	memset(&i, 0, sizeof i);
	i.size = sizeof i;
	mv_tls_info(t, &i);
	printf("%s: '%s', %lu bytes in %lu ms (%lu KB/s), end %s\n", what, status, (unsigned long)total, (unsigned long)ms,
	       (unsigned long)(ms ? total / ms : 0), r == 0 ? "close_notify" : why(i.reason));
	ok(what, !strncmp(status, "HTTP/1.1 ", 9) && total > 0 && (r == 0 || i.reason == MV_TLS_TRUNCATED));
	mv_tls_close(t);
	mv_close(fd);
}

static void pc(const char *addr, uint32_t port)
{
	uint32_t ip;
	if (mv_net_resolve(addr, &ip)) { ok("PC address", 0); return; }
	int32_t fd = tcp(ip, port);
	if (fd < 0) { printf("connect %ld\n", (long)fd); ok("connect PC", 0); return; }
	mv_tls_t *t = 0;
	int32_t r = mv_tls_open(&t, fd, "test.malvina", MV_TLS_NOVERIFY, 0);
	if (t) show(t, "PC");
	ok("PC handshake", r == 0);
	if (r) { if (t) mv_tls_close(t); mv_close(fd); return; }
	static uint8_t out[3000], in[3000], big[4096];
	for (uint32_t k = 0; k < sizeof out; k++) out[k] = pat(k * 3 + 1);
	mv_tls_write(t, "ECHO 3000\n", 10);
	mv_tls_write(t, out, sizeof out);
	uint32_t got = 0;
	uint64_t t0 = mv_time_us();
	while (got < sizeof in) { r = mv_tls_read(t, in + got, sizeof in - got); if (r <= 0) break; got += (uint32_t)r; }
	printf("echo 3000: %lu back, %lu ms\n", (unsigned long)got, (unsigned long)((mv_time_us() - t0) / 1000));
	ok("echo the same", got == sizeof in && !memcmp(in, out, sizeof in));
	mv_tls_write(t, "BIG 262144\n", 11);
	uint32_t n = 0, wrong = 0;
	t0 = mv_time_us();
	while (n < 262144) {
		r = mv_tls_read(t, big, sizeof big);
		if (r <= 0) break;
		for (int32_t k = 0; k < r; k++) wrong += big[k] != pat(n + (uint32_t)k);
		n += (uint32_t)r;
	}
	uint32_t ms = (uint32_t)((mv_time_us() - t0) / 1000);
	printf("down: %lu bytes, %lu wrong, %lu ms = %lu KB/s\n", (unsigned long)n, (unsigned long)wrong, (unsigned long)ms,
	       (unsigned long)(ms ? n / ms : 0));
	ok("256 KB down over TLS, all right", n == 262144 && !wrong);
	mv_tls_write(t, "BYE\n", 4);
	mv_tls_close(t);
	mv_close(fd);
}

int main(int argc, char **argv)
{
	if (argc >= 4 && !strcmp(argv[1], "-k")) pc(argv[2], (uint32_t)strtoul(argv[3], 0, 10));
	else if (argc >= 2 && argv[1][0] != '-') {
		struct mv_tls_session s;
		memset(&s, 0, sizeof s);
		s.size = sizeof s;
		const char *path = argc >= 3 ? argv[2] : "/";
		https(argv[1], path, &s, "full");
		https(argv[1], path, &s, "resumed");
	} else { printf("usage: tlscheck <host> [path] | tlscheck -k <PC address> <port>\n"); return 2; }
	printf("TLSCHECK %d WRONG\n", bad);
	return bad;
}
