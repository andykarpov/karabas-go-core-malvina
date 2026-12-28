/* О70.2 o70trace: apps/tracemod/trace.c on the PC behind the emulator's --zifi-module socket, on a made up net. host <socket> <log>.
 * The net: 1.1.1.1 / "near.test" three hops away (the second silent, the third request to the first one lost), 2.2.2.2 never answers after
 * hop 2 (two routers take turns there), 3.3.3.3 is refused by hop 2, 4.4.4.4 has no socket. Beside each answer: what others' pings, broken
 * packets and answers to another program look like. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

/* trace.c with its own names: those of the firmware */
#define poll fw_poll
#define read fw_read
#define write fw_write
#define close fw_close
#define addrinfo fw_addrinfo
#define pollfd fw_pollfd
#include TRACE_C
#undef poll
#undef read
#undef write
#undef close

static FILE *lg;
static int c = -1, seen_stop, sockets, conn;
static uint32_t to_net, raw_bad;
static int ttl_now;
struct pkt { int64_t at; int n; uint8_t b[128]; } q[64];
static int qn;

int64_t esp_timer_get_time(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000LL + t.tv_nsec / 1000; }
uint32_t esp_random(void) { return 0xABCD1234; }
int *smb_module_errno(void) { static int e = 105; return &e; }
static uint32_t net(const char *s) { unsigned a[4]; if (sscanf(s, "%u.%u.%u.%u", a, a + 1, a + 2, a + 3) != 4) return 0; uint8_t b[4] = { a[0], a[1], a[2], a[3] }; uint32_t v; memcpy(&v, b, 4); return v; }
int lwip_getaddrinfo(const char *h, const char *s, const struct fw_addrinfo *hint, struct fw_addrinfo **o)
{
	static struct fw_addrinfo a;
	static struct sin i;
	(void)s;
	if (hint->family != 2) abort();
	i.addr = net(!strcmp(h, "near.test") ? "1.1.1.1" : h);
	a.addr = &i;
	*o = &a;
	return i.addr ? 0 : 202;
}
void lwip_freeaddrinfo(struct fw_addrinfo *a) { (void)a; }
int lwip_socket(int f, int t, int p) { if (f != 2 || t != 3 || p != 1) abort(); if (sockets && to_net == net("4.4.4.4")) return -1; return 100 + sockets++; }
int lwip_connect(int fd, const void *a, uint32_t n) { const struct sin *s = a; if (n != 16 || s->len != 16 || s->family != 2) abort(); conn = fd; to_net = s->addr; return 0; }
int lwip_setsockopt(int fd, int l, int o, const void *v, uint32_t n) { if (fd != conn || l || o != 2 || n != 4) abort(); memcpy(&ttl_now, v, 4); return 0; }
int fw_close(int fd) { (void)fd; sockets--; return 0; }
static void come(int ms, const uint8_t *b, int n) { if (qn == 64) abort(); q[qn].at = esp_timer_get_time() + ms * 1000; q[qn].n = n; memcpy(q[qn++].b, b, (size_t)n); }
static int ip(uint8_t *b, const char *from, uint32_t to, int n) { memset(b, 0, 20); b[0] = 0x45; b[3] = (uint8_t)(20 + n); b[9] = 1; uint32_t f = net(from); memcpy(b + 12, &f, 4); memcpy(b + 16, &to, 4); return 20 + n; }
static void says(int ms, const char *from, int type, int code, const uint8_t *rq)      /* about our request */
{
	uint8_t b[128] = { 0 };
	if (type == 0) { memcpy(b + 20, rq, 40); b[20] = 0; come(ms, b, ip(b, from, net("192.168.1.50"), 40)); return; }
	b[20] = (uint8_t)type; b[21] = (uint8_t)code;
	ip(b + 28, "192.168.1.50", to_net, 40);
	memcpy(b + 48, rq, 8);
	come(ms, b, ip(b, from, net("192.168.1.50"), 36));
}
ptrdiff_t fw_write(int fd, const void *v, size_t n)
{
	const uint8_t *r = v;
	uint32_t s = 0;
	if (fd != conn) abort();
	for (size_t i = 0; i < n; i += 2) s += (uint32_t)(r[i] << 8 | r[i + 1]);
	while (s >> 16) s = (s & 0xFFFF) + (s >> 16);
	if (s != 0xFFFF || r[0] != 8 || r[1]) raw_bad++;
	int k = r[7] & 3;
	uint8_t o[40];
	memcpy(o, r, 40);
	/* what is not ours comes first: another id, another address, a request, a part of a packet, a TTL run out while put together */
	o[4] ^= 1; says(1, "9.9.9.9", 11, 0, o); says(1, "1.1.1.1", 0, 0, o); o[4] ^= 1;
	uint32_t t = to_net; to_net = net("8.8.8.8"); says(1, "9.9.9.9", 11, 0, o); to_net = t;
	says(1, "9.9.9.9", 0, 0, o);
	says(1, "9.9.9.9", 11, 1, o);
	says(1, "9.9.9.9", 8, 0, o);
	says(1, "9.9.9.9", 11, 0, o); q[qn - 1].n = 40 + (int)k;
	if (to_net == net("1.1.1.1")) {
		if (ttl_now == 1 && k != 2) says(3, "192.168.1.1", 11, 0, o);
		if (ttl_now >= 3) says(12 + 5 * k, "1.1.1.1", 0, 0, o);
	} else if (ttl_now == 1) says(3, "192.168.1.1", 11, 0, o);
	else if (ttl_now == 2 && to_net == net("3.3.3.3")) says(6, "10.0.0.1", 3, 13, o);
	else if (ttl_now == 2) says(8, k == 1 ? "10.0.0.2" : "10.0.0.1", 11, 0, o);
	return (ptrdiff_t)n;
}
static int first(void) { int j = -1; for (int i = 0; i < qn; i++) if (q[i].at <= esp_timer_get_time() && (j < 0 || q[i].at < q[j].at)) j = i; return j; }
int fw_poll(struct fw_pollfd *f, unsigned n, int ms)
{
	if (n != 1 || f->events != 1 || f->fd == conn) abort();
	int64_t end = esp_timer_get_time() + ms * 1000;
	uint8_t b[8];
	for (;; usleep(300)) {
		if (first() >= 0) { f->revents = 1; return 1; }
		if (!seen_stop && recv(c, b, 4, MSG_DONTWAIT) == 4) {    /* the stop: an empty frame, any time */
			seen_stop = 1;
			fprintf(lg, "stop\n");
			smb_module_entry()->stop();
		}
		if (esp_timer_get_time() >= end) return 0;
	}
}
ptrdiff_t fw_read(int fd, void *b, size_t cap)
{
	int i = first(), n;
	if (fd == conn || i < 0) abort();
	n = q[i].n < (int)cap ? q[i].n : (int)cap;
	memcpy(b, q[i].b, (size_t)n);
	q[i] = q[--qn];
	return n;
}
static int all(void *b, size_t n) { return !n || recv(c, b, n, MSG_WAITALL) == (ssize_t)n; }
_Bool smb_host_vfs_command(uint8_t op, const uint8_t *rq, uint32_t n, uint32_t ms, uint8_t *st, const uint8_t **d, uint32_t *l)
{
	static uint8_t b[20000];
	(void)ms;
	uint32_t k = n;
	if (!n || rq[0] != op) { fprintf(lg, "a request without its number\n"); return 0; }     /* the firmware adds none (the board, 2026-12-28) */
	b[0] = (uint8_t)k; b[1] = (uint8_t)(k >> 8); b[2] = b[3] = 0;
	memcpy(b + 4, rq, n);
	if (send(c, b, 4 + n, MSG_NOSIGNAL) != (ssize_t)(4 + n)) return 0;
	for (;;) {
		if (!all(b, 4)) return 0;
		k = b[0] | (uint32_t)b[1] << 8;
		if (k) break;
		if (!seen_stop) { seen_stop = 1; fprintf(lg, "stop\n"); smb_module_entry()->stop(); }
	}
	if (!all(b, k)) return 0;
	*st = b[0]; *d = b + 1; *l = k - 1;
	return 1;
}
int main(int argc, char **v)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	int s = socket(AF_UNIX, SOCK_STREAM, 0);
	if (argc < 3) return 2;
	lg = fopen(v[2], "w");
	setvbuf(lg, 0, _IOLBF, 0);
	snprintf(a.sun_path, sizeof a.sun_path, "%s", v[1]);
	if (bind(s, (void *)&a, sizeof a) || listen(s, 4)) { perror("host"); return 1; }
	printf("READY\n");
	fflush(stdout);
	while ((c = accept(s, 0, 0)) >= 0) {
		uint8_t b[5] = { 0 };
		char w[256] = "";
		seen_stop = sockets = qn = 0;
		conn = -1;
		if (!all(b, 4) || !all(w, b[0])) { close(c); continue; }
		fprintf(lg, "start %s\n", w);
		to_net = net(w);
		smb_module_entry()->prepare(w);
		smb_module_entry()->run();
		if (sockets) fprintf(lg, "%d sockets left\n", sockets);
		if (raw_bad) fprintf(lg, "%u wrong packets\n", raw_bad);
		if (!seen_stop && all(b, 4)) fprintf(lg, "stop\n");
		close(c);
		fprintf(lg, "end\n");
	}
	return 0;
}
