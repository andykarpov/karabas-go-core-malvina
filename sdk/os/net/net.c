/* Malvina OS net (Н1.2, user 2026-12-12): a built-in library of the kernel image and its task.
 *
 * The calls run in the caller's task: a socket is a stream object (os/exec/sock.h, stream.c), so read / write / poll
 * / close are dos's; connect, names, ping and the Wi-Fi are asked of the net task (a request slot, K_SIG_NET both
 * ways). The net task alone owns the NET registers and IRQ 6 and talks AT to the ESP8266 (NonOS AT 1.7.6), one
 * command at a time, never blocking on it: the parser is a byte state machine fed from the RX FIFO, the command in
 * flight ends on its OK / ERROR / SEND OK or its time.
 *
 * The module as the bench taught (karabas-go-core-linux kgnet.c, docs/PLAN.md Ф7): AT+CIPMUX=1 (links 0..4) and
 * passive receive (AT+CIPRECVMODE=1): the module keeps up to 2920 bytes a TCP link and closes its TCP window, says
 * +IPD,<id>,<total>, gives them on AT+CIPRECVDATA=<id>,<n> (a +IPD with the new total may come before the reply: the
 * count drops by n at the reply's header, in the order of the stream); so a slow reader stalls only its own link.
 * <id>,CLOSED may come with bytes still kept: they are read first, then the socket ends. AT+CIPRECVLEN? once a
 * second when idle (a lost +IPD stalls a link). UDP links stay active: +IPD,<id>,<n>:<bytes>, a datagram that does
 * not fit is dropped. The UART: 921600 with flow control (AT+UART_CUR=921600,8,1,0,2: the module stops while CTS is
 * high), not stored in the module; Mini G's firmware resets the module at every core load, so other cores find it at
 * 115200 again. At the start both speeds are tried (an OS restart without a core load finds 921600). No answer: no
 * module (MV_ENODEV / MV_ENETDOWN to the calls).
 *
 * Н1.4 (user 2026-12-12): the ZiFi32 (ESP32-S3) on the SPI of NET, its firmware's protocol (Korochinskiy's
 * ZIFI32--ESP32- c056ba8, doc/esp32-spi-wifi.md): register transfers, one command at a time, polled (no interrupt):
 * COMMAND + STATUS + parameters in one WRITE_REGS, then COMMAND = 0 and READY / DATA_M2S / DATA_S2M / an error
 * (80..FF) / RESET 7E (it restarted: the Wi-Fi and the stream are gone). There is one when GET_VER answers (looked
 * for at the start and every 30 s while none). Its Wi-Fi: SET_AP_NAME / SET_AP_PWD / AP_CONNECT / GET_IP, the
 * network and password in /disk/System/esp32.net (two lines; written by mv_net_join in the caller's task, read here
 * when the module is found: it has no join of its own, and a restart forgets it). mv_net_fetch: a socket of type
 * MV_NET_FETCH filled from the firmware's stream (SET_URL, HTTPS / HTTP / GOPHER_STREAM_START, STREAM_READ = up to
 * 512 bytes, STREAM_CLOSE): one at a time (the firmware has one); its end and 30 s without data look alike (0 bytes):
 * with a Content-Length, fewer bytes = MV_ECONNRESET. */
#include "exec.h"
#include "dos.h"
#include "net.h"
#include "../kernel/kernel.h"
#include "../exec/sock.h"
#include "mv/hw.h"

#define NLINK 5
#define CHUNK 2048                      /* CIPSEND / CIPRECVDATA at most */
#define NREQ 4
#define NAP 16
#define DIV_115200 217
#define DIV_921600 27

enum { C_NONE, C_SYNC, C_START, C_SEND, C_RECV, C_CLOSE, C_LEN, C_REQ, C_CWJAPQ, C_CIFSR };
enum { R_RESOLVE = 1, R_SCAN, R_JOIN, R_LEAVE, R_PING, R_TIME };
enum { Q_FREE, Q_QUEUED, Q_RUNNING, Q_DONE };

static struct req {
	uint8_t state, op, abandoned;
	uint8_t mod;                    /* MV_NET_ESP8266 / MV_NET_ESP32 (Н1.4) */
	mv_tid_t task;
	char a[72], b[72];              /* a name / ssid, a password */
	uint32_t ip;                    /* PING: the address */
	uint32_t got;                   /* RESOLVE: the address, PING: milliseconds, TIME: seconds since 1970 (0: not synced) */
	int32_t result;
	uint8_t naps;
	struct mv_net_ap aps[NAP];
} reqs[NREQ];

static struct link {
	int8_t sock;                    /* -1: none (a link held after a refused CIPSTART, until its CLOSED or hold) */
	uint8_t used, closed;
	uint16_t avail;
	uint64_t hold;                  /* a refused link's id: not given again before its late CLOSED, or this time */
} L[NLINK];
static int8_t link_of[K_NSOCK];         /* a socket's link, -1 none */

static struct {
	mv_tid_t task;
	volatile uint8_t probing;       /* the module being looked for: the calls wait for the answer */
	volatile uint8_t quit;          /* __mv_net_quit (the tests) */
	uint8_t present, joined, refresh, up_again;
	uint32_t ip, speed;
	char ssid[36];
	/* the parser */
	char line[600];
	uint16_t line_n;
	uint16_t raw_left;
	int8_t raw_link;
	uint8_t raw_udp, prompt, udp_keep;
	uint16_t udp_len;               /* the datagram coming (+IPD,<id>,<n>:): kept whole or dropped whole */
	/* the command in flight */
	uint8_t cmd, done, ok, busy;
	int8_t cmd_link;
	int16_t fail;                   /* an error line before ERROR: its MV_E* */
	struct req *req;
	uint64_t t0;
	uint32_t limit_us;
	uint16_t send_n, sent;
	uint8_t timeouts;
	uint8_t drain;                  /* Н1.6: a command timed out, the module still on it: its OK / ERROR awaited */
	uint64_t drain_until;
	/* to the module */
	uint8_t tx[CHUNK + 96];
	uint16_t tx_n, tx_pos;
	uint64_t last_len, last_probe;
	uint8_t rr;
} N;

/* ---------------------------------------------------------------- the ZiFi32 (Н1.4), its state */
#define Z_DIV 1                         /* SCK 6.25 MHz */
#define Z_PROBE_US 300000
enum { Z_NONE, Z_CHECK, Z_VER, Z_NAME, Z_PWD, Z_CONN, Z_IP, Z_DISC, Z_SCAN, Z_URL, Z_START, Z_READ, Z_CLOSE, Z_IDLE };
static struct {
	volatile uint8_t probing;       /* looked for (the start): the calls wait */
	uint8_t present, joined, have, tried_file, tried_saved, adopt, left;
	uint32_t ip;
	char ssid[36], pwd[68];
	uint8_t op, cmd;                /* the command in flight */
	uint8_t moved;                  /* its data moved (WRITE_DATA + W_END / READ_DATA + R_END): DATA_* = not yet READY */
	uint64_t t0, last_probe, last_check, next_join, ip_until, ip_next;   /* ip_until: GET_IP asked again until then */
	uint32_t limit;
	struct req *req;                /* a request it serves (join / scan / leave) */
	int8_t fetch;                   /* the socket of the stream, -1 none */
	uint8_t stream;                 /* the firmware's stream is open */
	uint8_t ended;                  /* the end seen: close it */
	char url[1024];                 /* the fetch's URL (one fetch at a time) */
	uint8_t buf[512];
	uint8_t scan[2400];             /* WSCAN: 64 networks at most (5 + 32 bytes each) */
} Z;

static void settle(void) { while (N.probing || Z.probing) mv_sleep_us(10000); }   /* the calls: the modules looked for */

/* ---------------------------------------------------------------- small text helpers (no stdio in the task) */
static uint32_t slen(const char *s) { uint32_t n = 0; while (s[n]) n++; return n; }
static int sbegins(const char *s, const char *p) { while (*p) if (*s++ != *p++) return 0; return 1; }
static int seq(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
static int32_t snum(const char **p)     /* a decimal number (a sign), advances */
{
	int neg = **p == '-';
	if (neg) (*p)++;
	int32_t v = 0;
	while (**p >= '0' && **p <= '9') v = v * 10 + (*(*p)++ - '0');
	return neg ? -v : v;
}
static int parse_ip(const char *s, uint32_t *ip)   /* "a.b.c.d" exactly */
{
	uint32_t v = 0;
	for (int i = 0; i < 4; i++) {
		if (*s < '0' || *s > '9') return 0;
		const char *p = s;
		int32_t x = snum(&p);
		if (x > 255 || p - s > 3) return 0;
		v = v << 8 | (uint32_t)x;
		s = p;
		if (i < 3 && *s++ != '.') return 0;
	}
	if (*s) return 0;
	*ip = v;
	return 1;
}

/* Н1.3: "Thu Dec 12 19:18:05 2026" (AT+CIPSNTPTIME?, UTC) -> seconds since 1970; 0: not synced (1970) or bad */
static uint32_t sntp_time(const char *s)
{
	static const char mon[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
	while (*s == ' ') s++;
	if (slen(s) < 24) return 0;
	int m = 0;
	while (m < 12 && !(s[4] == mon[m * 3] && s[5] == mon[m * 3 + 1] && s[6] == mon[m * 3 + 2])) m++;
	if (m == 12) return 0;
	const char *p = s + 8;
	while (*p == ' ') p++;
	int32_t d = snum(&p);
	if (*p++ != ' ') return 0;
	int32_t h = snum(&p);
	if (*p++ != ':') return 0;
	int32_t mi = snum(&p);
	if (*p++ != ':') return 0;
	int32_t se = snum(&p);
	if (*p++ != ' ') return 0;
	int32_t y = snum(&p);
	if (y < 2000 || y > 2105 || d < 1 || d > 31 || h > 23 || mi > 59 || se > 60) return 0;
	int32_t yy = m < 2 ? y - 1 : y, mm = m + 1;
	int32_t era = yy / 400, yoe = yy - era * 400;
	int32_t doy = (153 * (mm + (mm > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	int32_t days = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
	return (uint32_t)days * 86400u + (uint32_t)(h * 3600 + mi * 60 + se);
}

/* ---------------------------------------------------------------- the UART */
static void tx_add(const char *s, uint32_t n)
{
	if (N.tx_pos == N.tx_n) N.tx_pos = N.tx_n = 0;
	for (uint32_t i = 0; i < n && N.tx_n < sizeof N.tx; i++) N.tx[N.tx_n++] = (uint8_t)s[i];
}
static void tx_s(const char *s) { tx_add(s, slen(s)); }
static void tx_u(uint32_t v)
{
	char b[12];
	int i = 11;
	b[i] = 0;
	do b[--i] = (char)('0' + v % 10); while (v /= 10);
	tx_s(b + i);
}
static void tx_ip(uint32_t ip)
{
	for (int i = 3; i >= 0; i--) { tx_u(ip >> (8 * i) & 255); if (i) tx_s("."); }
}
static void tx_q(const char *s)         /* a quoted AT string: " , \ escaped */
{
	tx_s("\"");
	for (; *s; s++) {
		if (*s == '"' || *s == ',' || *s == '\\') tx_s("\\");
		tx_add(s, 1);
	}
	tx_s("\"");
}
static void tx_push(void)
{
	uint32_t room = 256u - NET_TX_COUNT;
	while (room-- && N.tx_pos < N.tx_n) NET_TX = N.tx[N.tx_pos++];
}

/* ---------------------------------------------------------------- requests and sockets, forbidden */
static void req_end(struct req *r, int32_t result)
{
	r->result = result;
	if (r->abandoned) { r->state = Q_FREE; return; }
	r->state = Q_DONE;
	mv_signal(r->task, K_SIG_NET);
}
static void sock_set(struct k_sock *s, uint8_t state, int16_t err)
{
	s->state = state;
	s->err = err;
	if (state == K_SK_DOWN) s->out_len = 0;   /* nothing more goes */
	__mv_sock_wake(s);
}
static void link_release(int id)
{
	if (L[id].sock >= 0) link_of[L[id].sock] = -1;
	L[id].sock = -1;
	L[id].used = L[id].closed = 0;
	L[id].avail = 0;
	L[id].hold = 0;
}
static uint32_t ring_room(const struct k_sock *s) { return K_SOCK_RING - s->in_len; }
static void ring_put(struct k_sock *s, uint8_t c)
{
	s->buf[(s->in_head + s->in_len) & (K_SOCK_RING - 1)] = c;
	s->in_len++;
}

/* ---------------------------------------------------------------- the parser */
static int link_id(const char *s, const char *tail)   /* "<id><tail>": the id, -1 not */
{
	if (s[0] < '0' || s[0] > '4' || !seq(s + 1, tail)) return -1;
	return s[0] - '0';
}

static void on_scan(const char *s)      /* +CWLAP:(ecn,"ssid",rssi,"mac",ch,...) */
{
	struct req *r = N.req;
	if (!r || r->op != R_SCAN || r->naps >= NAP) return;
	const char *p = s + 8;
	int32_t ecn = snum(&p);
	if (*p++ != ',' || *p++ != '"') return;
	struct mv_net_ap *a = &r->aps[r->naps];
	uint32_t n = 0;
	while (*p && *p != '"') { if (*p == '\\' && p[1]) p++; if (n < sizeof a->ssid - 1) a->ssid[n++] = *p; p++; }
	a->ssid[n] = 0;
	if (*p++ != '"' || *p++ != ',') return;
	a->rssi = (int16_t)snum(&p);
	if (*p++ != ',' || *p++ != '"') return;
	while (*p && *p != '"') p++;
	if (*p++ != '"' || *p++ != ',') return;
	a->channel = (uint8_t)snum(&p);
	a->secure = ecn != 0;
	r->naps++;
}

static void on_line(const char *s)
{
	int id;
	if (!*s) return;
	if (sbegins(s, "+IPD,")) {              /* passive: +IPD,<id>,<total> */
		const char *p = s + 5;
		id = (int)snum(&p);
		if (*p++ == ',' && id >= 0 && id < NLINK) L[id].avail = (uint16_t)snum(&p);
		return;
	}
	if ((id = link_id(s, ",CLOSED")) >= 0) {
		L[id].closed = 1;
		if (L[id].used && L[id].sock < 0) link_release(id);   /* a refused link's late CLOSED */
		if (N.cmd == C_START && N.cmd_link == id) { N.done = 1; N.ok = 0; }
		return;
	}
	if (link_id(s, ",CONNECT") >= 0 || sbegins(s, "+CIPRECVDATA") || sbegins(s, "Recv ") || seq(s, "WIFI CONNECTED")) return;
	if (sbegins(s, "+CIPRECVLEN:")) {
		const char *p = s + 12;
		for (int i = 0; i < NLINK; i++) {
			int32_t v = snum(&p);
			if (L[i].used) L[i].avail = (uint16_t)v;
			if (*p++ != ',') break;
		}
		return;
	}
	if (seq(s, "WIFI GOT IP")) { N.joined = 1; N.refresh = 1; return; }
	if (seq(s, "WIFI DISCONNECT")) { N.joined = 0; N.ip = 0; return; }
	if (seq(s, "ready")) { N.up_again = 1; return; }  /* the module reset itself: everything again */
	if (sbegins(s, "busy ")) { if (N.cmd != C_NONE && !N.prompt) { N.done = 1; N.ok = 0; N.busy = 1; } return; }
	if (sbegins(s, "STATUS:")) { const char *p = s + 7; int32_t v = snum(&p); N.joined = v >= 2 && v <= 4; return; }
	if (sbegins(s, "+CIFSR:STAIP,\"")) {
		uint32_t ip = 0;
		char b[20];
		uint32_t n = 0;
		for (const char *p = s + 14; *p && *p != '"' && n < sizeof b - 1; p++) b[n++] = *p;
		b[n] = 0;
		if (parse_ip(b, &ip)) N.ip = ip;
		return;
	}
	if (sbegins(s, "+CWJAP:\"") || sbegins(s, "+CWJAP_CUR:\"") || sbegins(s, "+CWJAP_DEF:\"")) {
		const char *p = s;
		while (*p != '"') p++;
		p++;
		uint32_t n = 0;
		while (*p && *p != '"' && n < sizeof N.ssid - 1) N.ssid[n++] = *p++;
		N.ssid[n] = 0;
		return;
	}
	if (sbegins(s, "+CWJAP:")) {            /* a join failed: 1 time, 2 password, 3 no network, 4 other */
		const char *p = s + 7;
		int32_t c = snum(&p);
		N.fail = (int16_t)(c == 2 ? MV_EACCES : c == 3 ? MV_ENOENT : c == 1 ? MV_ETIMEDOUT : MV_EIO);
		return;
	}
	if (seq(s, "No AP")) { N.ssid[0] = 0; return; }
	if (sbegins(s, "+CIPDOMAIN:")) {
		uint32_t ip;
		if (N.req && N.req->op == R_RESOLVE && parse_ip(s + 11, &ip)) N.req->got = ip;
		return;
	}
	if (sbegins(s, "+CWLAP:(")) { on_scan(s); return; }
	if (sbegins(s, "+CIPSNTPTIME:")) {
		if (N.req && N.req->op == R_TIME) N.req->got = sntp_time(s + 13);
		return;
	}
	if (s[0] == '+' && s[1] >= '0' && s[1] <= '9' && N.req && N.req->op == R_PING) {
		const char *p = s + 1;
		N.req->got = (uint32_t)snum(&p);
		return;
	}
	if (seq(s, "+timeout")) { N.fail = MV_ETIMEDOUT; return; }
	if (seq(s, "DNS Fail")) { N.fail = MV_EHOSTUNREACH; return; }
	if (seq(s, "no ip")) { N.fail = MV_ENETDOWN; return; }
	if (seq(s, "link is not valid")) { N.fail = MV_ECONNRESET; return; }
	if (N.cmd == C_NONE) {
		if (N.drain && (seq(s, "OK") || seq(s, "ERROR") || seq(s, "FAIL"))) N.drain = 0;   /* the timed-out one ended */
		return;
	}
	if (seq(s, "OK")) {
		if (N.cmd == C_SEND) return;        /* SEND OK ends it */
		N.done = 1; N.ok = 1;
	} else if (seq(s, "SEND OK")) {
		N.done = 1; N.ok = 1;
	} else if (seq(s, "ERROR") || seq(s, "SEND FAIL") || seq(s, "FAIL")) {
		N.done = 1; N.ok = 0;
	}
}

static void input(uint8_t c)            /* forbidden */
{
	if (N.raw_left) {
		N.raw_left--;
		int8_t k = N.raw_link >= 0 ? L[N.raw_link].sock : -1;
		struct k_sock *s = k >= 0 ? &__mv_socks[k] : 0;
		if (N.raw_udp) {
			if (N.raw_left + 1u == N.udp_len) {   /* its first byte: room for all of it, or none of it goes */
				N.udp_keep = s && !s->gone && N.udp_len + 2u <= ring_room(s);
				if (N.udp_keep) { ring_put(s, (uint8_t)(N.udp_len >> 8)); ring_put(s, (uint8_t)N.udp_len); }
			}
			if (N.udp_keep) ring_put(s, c);
		} else if (s && !s->gone && ring_room(s)) ring_put(s, c);
		if (!N.raw_left && s) __mv_sock_wake(s);
		return;
	}
	if (c == '\n') {
		while (N.line_n && N.line[N.line_n - 1] == '\r') N.line_n--;
		N.line[N.line_n] = 0;
		on_line(N.line);
		N.line_n = 0;
		return;
	}
	if (N.line_n < sizeof N.line - 1) N.line[N.line_n++] = (char)c;
	if (c == ' ' && N.line_n == 2 && N.line[0] == '>') { N.prompt = 1; N.line_n = 0; return; }
	if (c != ':') return;
	N.line[N.line_n - 1] = 0;
	if (N.cmd == C_RECV && sbegins(N.line, "+CIPRECVDATA,")) {
		const char *p = N.line + 13;
		int32_t n = snum(&p);
		N.line_n = 0;
		if (n <= 0 || n > CHUNK) return;
		N.raw_left = (uint16_t)n; N.raw_link = N.cmd_link; N.raw_udp = 0;
		struct link *l = &L[N.cmd_link];   /* here, in the order of the stream: a later +IPD counts what is left */
		l->avail = l->avail > n ? (uint16_t)(l->avail - n) : 0;
	} else if (sbegins(N.line, "+IPD,")) {  /* active (UDP): +IPD,<id>,<n>:<bytes> */
		const char *p = N.line + 5;
		int32_t id = snum(&p), n = *p == ',' ? (p++, snum(&p)) : 0;
		N.line_n = 0;
		if (n <= 0 || n > CHUNK) return;
		N.raw_left = (uint16_t)n; N.raw_link = id >= 0 && id < NLINK ? (int8_t)id : -1; N.raw_udp = 1; N.udp_len = (uint16_t)n;
	} else N.line[N.line_n - 1] = ':';
}

static uint32_t rx_drain(void)
{
	uint32_t n = 0;
	mv_forbid();
	for (; n < 1024; n++) {
		uint16_t v = NET_RX;
		if (!(v & 0x8000)) break;
		input((uint8_t)v);
	}
	mv_permit();
	return n;
}

/* the interrupt again (drv.c took it out of the mask): the status cleared, the FIFO drained, then the mask with
 * one or.w - a byte after the drain finds the status set and the mask on. 1: bytes came meanwhile */
static int arm(void)
{
	SYS_IRQ_STAT = IRQ_NET;
	if (rx_drain()) return 1;
	__asm__ volatile("or.w %0,0xE0000A" : : "i"(IRQ_NET) : "memory");
	return 0;
}

/* ---------------------------------------------------------------- the command in flight */
static void cmd_begin(uint8_t c, int8_t link, uint32_t limit_us)
{
	N.cmd = c; N.cmd_link = link; N.done = N.ok = N.busy = 0; N.fail = 0;
	N.prompt = 0; N.sent = 0;
	N.t0 = mv_time_us();
	N.limit_us = limit_us;
}
static void cmd_end_line(void) { tx_s("\r\n"); tx_push(); }

static uint32_t peek_out(const struct k_sock *s, uint32_t i) { return s->buf[K_SOCK_RING + ((s->out_head + i) & (K_SOCK_RING - 1))]; }

static void finish(void)
{
	uint8_t c = N.cmd;
	int8_t id = N.cmd_link;
	struct link *l = id >= 0 ? &L[id] : 0;
	struct k_sock *s = l && l->sock >= 0 ? &__mv_socks[l->sock] : 0;
	N.cmd = C_NONE;
	if (N.ok || N.busy) N.timeouts = 0;
	mv_forbid();
	switch (c) {
	case C_START:
		if (N.busy) { link_release(id); if (s) { /* again later */ } break; }
		if (!s) break;
		if (N.ok && !l->closed) sock_set(s, K_SK_OPEN, 0);
		else {
			sock_set(s, K_SK_DOWN, N.fail ? N.fail : MV_ECONNREFUSED);
			if (l->closed || N.fail == MV_ETIMEDOUT) link_release(id);
			else { link_of[l->sock] = -1; l->sock = -1; l->hold = mv_time_us() + 300000; }   /* its CLOSED may follow */
		}
		break;
	case C_RECV:
		if (!N.ok && !N.busy) l->avail = 0;
		break;
	case C_SEND:
		if (!s) break;
		if (N.ok) {
			uint32_t k = s->type == MV_NET_UDP ? N.send_n + 2u : N.send_n;
			if (k > s->out_len) k = s->out_len;
			s->out_head = (uint16_t)((s->out_head + k) & (K_SOCK_RING - 1));
			s->out_len = (uint16_t)(s->out_len - k);
			__mv_sock_wake(s);
		} else if (!N.busy && s->type == MV_NET_UDP) {   /* a datagram lost: the next one */
			uint32_t k = N.send_n + 2u;
			if (k > s->out_len) k = s->out_len;
			s->out_head = (uint16_t)((s->out_head + k) & (K_SOCK_RING - 1));
			s->out_len = (uint16_t)(s->out_len - k);
			__mv_sock_wake(s);
		} else if (!N.busy && s->state == K_SK_OPEN) sock_set(s, K_SK_DOWN, MV_ECONNRESET);
		break;
	case C_CLOSE:
		if (N.busy) break;
		if (s && s->gone) { link_of[l->sock] = -1; __mv_sock_free(s); l->sock = -1; }
		link_release(id);
		break;
	case C_REQ:
		if (N.busy) { N.req->state = Q_QUEUED; break; }
		switch (N.req->op) {
		case R_RESOLVE: req_end(N.req, N.ok && N.req->got ? 0 : N.fail ? N.fail : MV_EHOSTUNREACH); break;
		case R_PING: req_end(N.req, N.ok ? (int32_t)N.req->got : N.fail ? N.fail : MV_ETIMEDOUT); break;
		case R_TIME: req_end(N.req, !N.ok ? (N.fail ? N.fail : MV_EIO) : N.req->got ? 0 : MV_EAGAIN); break;
		case R_SCAN: req_end(N.req, N.ok ? N.req->naps : N.fail ? N.fail : MV_EIO); break;
		case R_JOIN:
			if (N.ok) { N.joined = 1; N.refresh = 1; }
			else { N.joined = 0; N.ip = 0; N.ssid[0] = 0; }
			req_end(N.req, N.ok ? 0 : N.fail ? N.fail : MV_EIO);
			break;
		case R_LEAVE: N.joined = 0; N.ip = 0; N.ssid[0] = 0; req_end(N.req, N.ok ? 0 : MV_EIO); break;
		}
		N.req = 0;
		break;
	case C_CIFSR:
		if (N.ok) N.refresh = 0;
		break;
	}
	mv_permit();
}

static void progress(void)
{
	if (N.cmd == C_NONE) return;
	if (N.cmd == C_SEND && N.prompt && !N.sent) {
		struct k_sock *s = &__mv_socks[L[N.cmd_link].sock];
		uint32_t off = s->type == MV_NET_UDP ? 2 : 0;
		mv_forbid();
		if (N.tx_pos == N.tx_n) N.tx_pos = N.tx_n = 0;
		for (uint32_t i = 0; i < N.send_n && N.tx_n < sizeof N.tx; i++) N.tx[N.tx_n++] = (uint8_t)peek_out(s, off + i);
		mv_permit();
		N.sent = 1;
		tx_push();
	}
	if (!N.done && mv_time_us() - N.t0 > N.limit_us) {
		N.done = 1; N.ok = 0; N.fail = MV_ETIMEDOUT;
		if (N.cmd == C_SEND && !N.sent) tx_s("\r\n");
		if (N.cmd == C_REQ) { N.drain = 1; N.drain_until = mv_time_us() + 20000000; }   /* a late DNS Fail / ERROR: not the next one's */
		if (++N.timeouts >= 3) N.up_again = 1;   /* the module went silent: find it again */
	}
	if (N.done && !N.raw_left) finish();
}

/* ---------------------------------------------------------------- what to do next */
static int free_link(void)
{
	for (int i = 0; i < NLINK; i++) if (!L[i].used) return i;
	return -1;
}

static int start_req(void)
{
	struct req *r = 0;
	mv_forbid();
	for (int i = 0; i < NREQ && !r; i++) if (reqs[i].state == Q_QUEUED && reqs[i].mod == MV_NET_ESP8266) r = &reqs[i];
	if (r) r->state = Q_RUNNING;
	mv_permit();
	if (!r) return 0;
	N.req = r;
	switch (r->op) {
	case R_RESOLVE: cmd_begin(C_REQ, -1, 10000000); r->got = 0; tx_s("AT+CIPDOMAIN="); tx_q(r->a); break;
	case R_PING: cmd_begin(C_REQ, -1, 10000000); r->got = 0; tx_s("AT+PING=\""); tx_ip(r->ip); tx_s("\""); break;
	case R_SCAN: cmd_begin(C_REQ, -1, 15000000); r->naps = 0; tx_s("AT+CWLAP"); break;
	case R_JOIN: cmd_begin(C_REQ, -1, 25000000); tx_s("AT+CWJAP_DEF="); tx_q(r->a); tx_s(","); tx_q(r->b); break;
	case R_LEAVE: cmd_begin(C_REQ, -1, 5000000); tx_s("AT+CWQAP"); break;
	case R_TIME: cmd_begin(C_REQ, -1, 3000000); r->got = 0; tx_s("AT+CIPSNTPTIME?"); break;
	}
	cmd_end_line();
	return 1;
}

static void schedule(void)
{
	if (N.refresh && N.joined) {
		if (N.refresh == 1) { N.refresh = 2; cmd_begin(C_CWJAPQ, -1, 5000000); tx_s("AT+CWJAP_CUR?"); }
		else { cmd_begin(C_CIFSR, -1, 5000000); tx_s("AT+CIFSR"); }
		cmd_end_line();
		return;
	}
	if (start_req()) return;
	for (int i = 0; i < NLINK; i++) if (L[i].used && L[i].sock < 0 && L[i].hold && mv_time_us() > L[i].hold) link_release(i);
	int any = 0, first = N.rr;
	for (int j = 0; j < K_NSOCK; j++) {
		int k = (first + j) % K_NSOCK;
		struct k_sock *s = &__mv_socks[k];
		if (s->state == K_SK_FREE || s->type == MV_NET_FETCH) continue;   /* the ZiFi32's */
		int id = link_of[k];
		struct link *l = id >= 0 ? &L[id] : 0;
		mv_forbid();
		if (s->gone && (!l || (l->closed && !l->avail))) {   /* nothing of it at the module */
			if (l) link_release(id);
			__mv_sock_free(s);
			mv_permit();
			continue;
		}
		if (l && l->closed && !l->avail && s->state != K_SK_DOWN && s->type == MV_NET_TCP) {
			sock_set(s, K_SK_DOWN, 0);      /* the peer closed and all of it is read */
			link_release(id);
			mv_permit();
			continue;
		}
		if (l && l->closed && !l->avail) { link_release(id); mv_permit(); continue; }
		uint32_t room = ring_room(s), out = s->out_len;
		mv_permit();
		N.rr = (uint8_t)(k + 1);
		if (s->gone && !l->closed && !(out && s->state == K_SK_OPEN)) {   /* what was written goes first */
			cmd_begin(C_CLOSE, (int8_t)id, 5000000);
			tx_s("AT+CIPCLOSE="); tx_u((uint32_t)id);
			cmd_end_line();
			return;
		}
		if (s->state == K_SK_CONNECTING && !l) {
			int f = free_link();
			if (f < 0) continue;
			L[f].used = 1; L[f].sock = (int8_t)k; L[f].closed = 0; L[f].avail = 0;
			link_of[k] = (int8_t)f;
			cmd_begin(C_START, (int8_t)f, 20000000);
			tx_s("AT+CIPSTART="); tx_u((uint32_t)f); tx_s(s->type == MV_NET_UDP ? ",\"UDP\",\"" : ",\"TCP\",\"");
			tx_ip(s->ip); tx_s("\","); tx_u(s->port);
			cmd_end_line();
			return;
		}
		if (!l) continue;
		if (s->type == MV_NET_TCP) any = 1;
		/* module -> the socket: a chunk that fits (a gone socket's rest is read to nothing) */
		if (l->avail && ((room && !s->gone) || (s->gone && l->closed))) {
			uint32_t n = l->avail;
			if (!s->gone && n > room) n = room;
			if (n > CHUNK) n = CHUNK;
			cmd_begin(C_RECV, (int8_t)id, 5000000);
			tx_s("AT+CIPRECVDATA="); tx_u((uint32_t)id); tx_s(","); tx_u(n);
			cmd_end_line();
			return;
		}
		/* the socket -> module */
		if (out && s->state == K_SK_OPEN && !l->closed) {
			uint32_t n;
			if (s->type == MV_NET_UDP) n = peek_out(s, 0) << 8 | peek_out(s, 1);
			else n = out < CHUNK ? out : CHUNK;
			N.send_n = (uint16_t)n;
			cmd_begin(C_SEND, (int8_t)id, 5000000);
			tx_s("AT+CIPSEND="); tx_u((uint32_t)id); tx_s(","); tx_u(n);
			cmd_end_line();
			return;
		}
	}
	if (any && mv_time_us() - N.last_len > 1000000) {
		N.last_len = mv_time_us();
		cmd_begin(C_LEN, -1, 5000000);
		tx_s("AT+CIPRECVLEN?");
		cmd_end_line();
	}
}

/* ---------------------------------------------------------------- the module up (the task, nothing else in flight) */
static void step(uint32_t us)
{
	tx_push();
	rx_drain();
	progress();
	if (N.cmd != C_NONE && !arm()) mv_wait(K_SIG_NET, us);
}
static int sync(const char *c, uint32_t us)
{
	for (int k = 0; k < 5; k++) {           /* "busy p...": the module was not ready for it, again */
		cmd_begin(C_SYNC, -1, us);
		tx_s(c);
		cmd_end_line();
		while (N.cmd != C_NONE) step(2000);
		if (!N.busy) break;
		mv_sleep_us(10000);
	}
	return N.ok;
}
static void speed(uint32_t div)
{
	while (NET_TX_COUNT) mv_sleep_us(500);
	NET_DIV = (uint16_t)div;
	NET_CTRL = 1;                           /* what came at the old speed: garbage */
	N.line_n = 0;
	N.speed = div == DIV_921600 ? 921600 : 115200;
}
static int probe(uint32_t div)
{
	speed(div);
	tx_s("\r\n");
	tx_push();
	mv_sleep_us(20000);
	NET_CTRL = 1;
	N.line_n = 0;
	return sync("AT", 300000) || sync("AT", 300000);
}

static void up_end(void) { N.up_again = 0; N.timeouts = 0; N.probing = 0; N.last_probe = mv_time_us(); }

/* quiet: the calls do not wait for it (the module looked for again, every 30 s while there is none) */
static void module_up(int quiet)
{
	N.probing = !quiet;
	N.present = 0;
	N.drain = 0;
	N.joined = 0;
	N.ip = 0;
	N.ssid[0] = 0;
	N.cmd = C_NONE;
	N.raw_left = 0;
	N.tx_n = N.tx_pos = 0;
	N.up_again = 0;
	N.timeouts = 0;
	mv_forbid();                            /* the links of the module are gone: so are the sockets' */
	for (int i = 0; i < NLINK; i++) {
		int8_t k = L[i].sock;
		if (k >= 0 && __mv_socks[k].state != K_SK_FREE && !__mv_socks[k].gone) sock_set(&__mv_socks[k], K_SK_DOWN, MV_ECONNRESET);
		link_release(i);
	}
	mv_permit();
	int found = 0;
	for (int k = 0; k < 2 && !found; k++) found = probe(DIV_115200) ? 1 : probe(DIV_921600) ? 2 : 0;
	if (!found) { speed(DIV_115200); up_end(); return; }
	sync("ATE0", 1000000);
	sync("AT+CIPCLOSE=5", 2000000);         /* the links of an OS before this one (a restart without a core load) */
	if (!sync("AT+CIPMUX=1", 1000000)) { sync("AT+CIPCLOSE", 2000000); sync("AT+CIPMUX=1", 1000000); }
	sync("AT+CIPRECVMODE=1", 1000000);
	sync("AT+CIPSNTPCFG=1,0,\"pool.ntp.org\",\"time.google.com\"", 1000000);   /* Н1.3: UTC; mv_net_time */
	if (sync("AT+UART_CUR=921600,8,1,0,2", 1000000)) {
		speed(DIV_921600);
		if (!sync("AT", 500000) && !sync("AT", 500000)) {   /* lost: back to where it answers */
			if (!probe(DIV_115200) && !probe(DIV_921600)) { speed(DIV_115200); up_end(); return; }
		}
	}
	N.present = 1;
	sync("AT+CIPSTATUS", 2000000);
	if (N.joined) { sync("AT+CWJAP_CUR?", 2000000); sync("AT+CIFSR", 2000000); }
	N.refresh = 0;
	up_end();
}


/* ---------------------------------------------------------------- the ZiFi32 (Н1.4): the wire */
static uint8_t zx(uint8_t b) { NET_SPI_DATA = b; return (uint8_t)NET_SPI_DATA; }
static void zcs(int on) { NET_SPI_CTRL = (uint16_t)(Z_DIV << 8 | (on ? 1 : 0)); }
static void z_regs(uint8_t addr, uint8_t *b, uint32_t n)        /* READ_REGS */
{
	zcs(1); zx(0x02); zx(addr); zx(0xFF);                          /* one dummy on the wire (see z_rdata) */
	for (uint32_t i = 0; i < n; i++) b[i] = zx(0xFF);
	zcs(0);
}
static uint32_t z_r32(uint8_t addr)
{
	uint8_t b[4];
	z_regs(addr, b, 4);
	return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}
static void z_end(uint8_t code) { zcs(1); zx(code); zx(0xFF); zcs(0); }   /* R_END 08 / W_END 07 */
/* READ_DATA of all n bytes the module offers (a part is not allowed), the first cap kept, then R_END */
static void z_rdata(uint8_t *b, uint32_t n, uint32_t cap)
{
	/* two dummies on the wire: the doc's "three" (READ_REGS "two") count TS-Conf port reads, which return the byte
	 * of the previous exchange (the board, 2026-12-13) */
	zcs(1); zx(0x04); zx(0xFF); zx(0xFF);
	for (uint32_t i = 0; i < n; i++) { uint8_t v = zx(0xFF); if (i < cap) b[i] = v; }
	zcs(0);
	z_end(0x08);
	Z.moved = 1;
}
static void z_wdata(const uint8_t *b, uint32_t n)                 /* WRITE_DATA (padded to 4), W_END */
{
	zcs(1); zx(0x03); zx(0xFF); zx(0xFF);
	for (uint32_t i = 0; i < n; i++) zx(b[i]);
	for (uint32_t i = n; i & 3; i++) zx(0);
	zcs(0);
	z_end(0x07);
	Z.moved = 1;
}
/* a command: COMMAND, STATUS = IDLE and the parameters from 02 in one transfer */
static void z_cmd(uint8_t op, uint8_t cmd, const uint8_t *a, uint32_t n, uint32_t limit_us)
{
	zcs(1); zx(0x01); zx(0x00); zx(0xFF); zx(cmd); zx(0x00);
	for (uint32_t i = 0; i < n; i++) zx(a[i]);
	zcs(0);
	Z.op = op; Z.cmd = cmd; Z.moved = 0;
	Z.t0 = mv_time_us(); Z.limit = limit_us;
}
static void z_str(uint8_t op, uint8_t cmd, const char *str)       /* length at 02, the string at 03 */
{
	uint8_t a[62];
	uint32_t n = slen(str);
	if (n > 61) n = 61;
	a[0] = (uint8_t)n;
	for (uint32_t i = 0; i < n; i++) a[1 + i] = (uint8_t)str[i];
	z_cmd(op, cmd, a, n + 1, 2000000);
}
static void z_size(uint8_t op, uint8_t cmd, uint32_t size, uint32_t limit_us)   /* DATA_SIZE at 03 */
{
	uint8_t a[5] = { 0, (uint8_t)size, (uint8_t)(size >> 8), (uint8_t)(size >> 16), (uint8_t)(size >> 24) };
	z_cmd(op, cmd, a, 5, limit_us);
}
static int32_t z_err(uint8_t st)                                  /* the firmware's error -> MV_E* */
{
	switch (st) {
	case 0x81: case 0x83: case 0x84: return MV_EINVAL;
	case 0xB0: return MV_ENETDOWN;
	case 0xB1: return MV_EBUSY;
	case 0xB2: return MV_EHOSTUNREACH;
	case 0xB3: return MV_ENOENT;
	case 0x99: case 0x9A: return MV_ENOMEM;
	}
	return MV_EIO;
}

/* ---------------------------------------------------------------- the ZiFi32: what is going on */
static struct k_sock *z_fetch_sock(void) { return Z.fetch >= 0 ? &__mv_socks[Z.fetch] : 0; }

static void z_lost(int32_t err)         /* the stream is gone (a restart, the module gone): its socket ends */
{
	struct k_sock *s = z_fetch_sock();
	mv_forbid();
	if (s && s->state != K_SK_DOWN && s->state != K_SK_FREE) sock_set(s, K_SK_DOWN, err);
	mv_permit();
	Z.stream = 0;
	Z.ended = 0;
}

static void z_unjoined(void) { Z.joined = 0; Z.ip = 0; Z.ip_until = 0; Z.next_join = mv_time_us(); }

static void z_restarted(void)           /* STATUS 7E: the Wi-Fi and the stream are gone (the network kept: joined again) */
{
	z_unjoined();
	Z.tried_saved = 0;
	Z.op = Z_NONE;
	z_lost(MV_ECONNRESET);
	if (Z.req) { req_end(Z.req, MV_EIO); Z.req = 0; }
}

static void z_gone(void)                /* no answer: no module */
{
	Z.present = 0;
	z_unjoined();
	Z.op = Z_NONE;
	z_lost(MV_ECONNRESET);
	if (Z.req) { req_end(Z.req, MV_ENODEV); Z.req = 0; }
	Z.last_probe = mv_time_us();
	Z.probing = 0;
}

static void z_read_file(void)           /* the network of the module (mv_net_join wrote it) */
{
	Z.tried_file = 1;
	int32_t fd = mv_open("/disk/System/esp32.net", MV_O_RDONLY, 0);
	if (fd < 0) return;
	char b[110];
	int32_t n = mv_read(fd, b, sizeof b - 1);
	mv_close(fd);
	if (n <= 0) return;
	b[n] = 0;
	uint32_t i = 0, k = 0;
	while (b[i] && b[i] != '\n' && k < sizeof Z.ssid - 1) Z.ssid[k++] = b[i++];
	Z.ssid[k] = 0;
	if (b[i] == '\n') i++;
	k = 0;
	while (b[i] && b[i] != '\n' && k < sizeof Z.pwd - 1) Z.pwd[k++] = b[i++];
	Z.pwd[k] = 0;
	Z.have = Z.ssid[0] != 0;
}

static void z_join_failed(int32_t err)
{
	z_unjoined();
	Z.next_join = mv_time_us() + 30000000;  /* again in 30 s (the file's network, or the one the module keeps) */
	if (Z.req) { req_end(Z.req, err); Z.req = 0; }
}

static void z_timeout(void)
{
	uint8_t op = Z.op;
	Z.op = Z_NONE;
	if (op == Z_VER || op == Z_CHECK || op == Z_IDLE) { z_gone(); return; }
	struct k_sock *k = z_fetch_sock();
	if (op == Z_START || op == Z_URL) { mv_forbid(); if (k && k->state == K_SK_CONNECTING) sock_set(k, K_SK_DOWN, MV_ETIMEDOUT); mv_permit(); }
	if (op == Z_READ || op == Z_START || op == Z_CLOSE) z_lost(MV_ETIMEDOUT);
	if (op == Z_NAME || op == Z_PWD || op == Z_CONN || op == Z_IP) z_join_failed(MV_ETIMEDOUT);
	if (Z.req) { req_end(Z.req, MV_ETIMEDOUT); Z.req = 0; }
	/* the module may still be at it: nothing over it until it is idle (or it is gone) */
	Z.op = Z_IDLE; Z.moved = 0; Z.t0 = mv_time_us(); Z.limit = 70000000;
}

/* the command in flight: answered? */
static void z_progress(void)
{
	uint8_t st[2];
	z_regs(0, st, 2);
	uint8_t s = st[1];
	int waiting = st[0] || s == 0x02 || s == 0x00 || (Z.moved && (s == 0x03 || s == 0x04));
	if (Z.op == Z_IDLE) {                                    /* after a time-out: until it is idle */
		if (st[0] || s == 0x02) { if (mv_time_us() - Z.t0 > Z.limit) z_gone(); return; }
		if (s == 0x04 && !Z.moved) { z_rdata(Z.buf, z_r32(3), 0); return; }   /* what it offers, to nothing */
		if (s == 0x03 && !Z.moved) { z_end(0x07); Z.moved = 1; return; }
		if (Z.moved && (s == 0x03 || s == 0x04)) return;
		Z.op = Z_NONE;
		if (s == 0x7E) z_restarted();
		return;
	}
	if (waiting) {
		if (mv_time_us() - Z.t0 > Z.limit) z_timeout();
		return;
	}
	if (s == 0x7E && Z.op != Z_VER && Z.op != Z_CHECK) { z_restarted(); return; }
	uint8_t op = Z.op;
	struct k_sock *k = z_fetch_sock();
	if (s == 0x03) {                                         /* DATA_M2S: the URL (nothing else is written) */
		if (op == Z_URL) z_wdata((const uint8_t *)Z.url, slen(Z.url));
		else z_wdata(Z.buf, 0);
		return;
	}
	if (s == 0x04) {                                         /* DATA_S2M: all of it is read */
		uint32_t n = z_r32(3);
		if (op == Z_READ) {
			uint32_t m = n < sizeof Z.buf ? n : sizeof Z.buf;
			z_rdata(Z.buf, n, m);
			mv_forbid();
			if (k && !k->gone && k->state == K_SK_OPEN) {
				for (uint32_t i = 0; i < m && ring_room(k); i++) ring_put(k, Z.buf[i]);
				k->got += m;
				__mv_sock_wake(k);
			}
			mv_permit();
		} else if (op == Z_SCAN) {
			z_rdata(Z.scan, n, sizeof Z.scan);
			struct req *r = Z.req;
			if (n > sizeof Z.scan) n = sizeof Z.scan;
			const uint8_t *t = Z.scan;
			if (r) {
				r->naps = 0;
				uint32_t p = 1, cnt = n ? t[0] : 0;
				for (uint32_t i = 0; i < cnt && p + 4 <= n; i++) {
					uint32_t auth = t[p], len = t[p + 3];
					if (p + 4 + len > n) break;
					if (r->naps < NAP) {
						struct mv_net_ap *a = &r->aps[r->naps++];
						uint32_t m = len < sizeof a->ssid - 1 ? len : sizeof a->ssid - 1;
						for (uint32_t j = 0; j < m; j++) a->ssid[j] = (char)t[p + 4 + j];
						a->ssid[m] = 0;
						a->rssi = (int8_t)t[p + 1];
						a->channel = t[p + 2];
						a->secure = auth != 0;
					}
					p += 4 + len;
				}
			}
		} else z_rdata(Z.buf, n, 0);
		Z.t0 = mv_time_us();                                 /* now READY */
		return;
	}
	Z.op = Z_NONE;
	int ok = s == 0x01;
	switch (op) {
	case Z_VER:
		Z.present = ok || s == 0x7E;                         /* an answer of any kind */
		if (!Z.present) { z_gone(); break; }
		Z.last_check = 0;                                    /* GET_NETSTATE next: joined already? (kept over a core load) */
		z_unjoined();
		Z.adopt = 1;
		break;
	case Z_CHECK: {                                          /* GET_NETSTATE: 02 = 2 open */
		uint8_t v;
		z_regs(0x02, &v, 1);
		if (ok && v == 2 && !Z.joined && !Z.left) { Z.ip_until = mv_time_us() + 2000000; z_cmd(Z_IP, 0x19, 0, 0, 2000000); }
		else if (ok && v != 2 && v != 1 && Z.joined) z_unjoined();   /* the network dropped it */
		Z.adopt = 0;
		break;
	}
	case Z_NAME:
		if (ok) z_str(Z_PWD, 0x14, Z.pwd);
		else z_join_failed(MV_EINVAL);
		break;
	case Z_PWD:
		if (ok) z_cmd(Z_CONN, 0x16, 0, 0, 25000000);
		else z_join_failed(MV_EINVAL);
		break;
	case Z_CONN:
		if (ok) { Z.ip_until = mv_time_us() + 20000000; z_cmd(Z_IP, 0x19, 0, 0, 2000000); }   /* the address may come later */
		else z_join_failed(s == 0xB0 ? MV_EACCES : z_err(s));
		break;
	case Z_IP: {
		uint8_t a[4];
		z_regs(0x30, a, 4);
		uint32_t ip = (uint32_t)a[0] << 24 | (uint32_t)a[1] << 16 | (uint32_t)a[2] << 8 | a[3];
		if (ok && ip) {
			Z.ip = ip;
			Z.joined = 1;
			Z.ip_until = 0;
			if (Z.req) { req_end(Z.req, 0); Z.req = 0; }
		} else if (mv_time_us() < Z.ip_until) Z.ip_next = mv_time_us() + 200000;   /* asked again (z_schedule) */
		else { Z.ip_until = 0; z_join_failed(MV_EIO); }
		break;
	}
	case Z_DISC:
		z_unjoined();
		Z.left = 1;                                          /* left: not again (nor the module's own) until a join */
		z_lost(MV_ENETDOWN);
		if (Z.req) { req_end(Z.req, ok ? 0 : z_err(s)); Z.req = 0; }
		break;
	case Z_SCAN:
		if (Z.req) { req_end(Z.req, ok ? Z.req->naps : z_err(s)); Z.req = 0; }
		break;
	case Z_URL:
		if (!ok) { mv_forbid(); if (k && k->state == K_SK_CONNECTING) sock_set(k, K_SK_DOWN, z_err(s)); mv_permit(); break; }
		{
			uint8_t c = Z.url[0] == 'h' && Z.url[4] == 's' ? 0x24 : Z.url[0] == 'h' ? 0x23 : 0x25;
			z_cmd(Z_START, c, 0, 0, 70000000);               /* the firmware: 30 s to open + 30 s for the headers */
		}
		break;
	case Z_START:
		mv_forbid();
		if (ok) {
			Z.stream = 1;
			if (k) { k->total = z_r32(3); k->got = 0; if (k->state == K_SK_CONNECTING) sock_set(k, K_SK_OPEN, 0); }
		} else if (k && k->state == K_SK_CONNECTING) sock_set(k, K_SK_DOWN, z_err(s));
		mv_permit();
		break;
	case Z_READ:
		if (!ok) { z_lost(z_err(s)); break; }
		if (!Z.moved) {                                      /* READY without data: the end (or 30 s of nothing) */
			mv_forbid();
			if (k && k->state == K_SK_OPEN)
				sock_set(k, K_SK_DOWN, k->total != MV_NET_FETCH_UNKNOWN && k->got < k->total ? MV_ECONNRESET : 0);
			mv_permit();
			Z.ended = 1;
		}
		break;
	case Z_CLOSE:
		Z.stream = 0;
		Z.ended = 0;
		break;
	}
}

/* what to do next (nothing in flight) */
static void z_schedule(void)
{
	uint64_t now = mv_time_us();
	if (!Z.present) {
		if (Z.probing || now - Z.last_probe > 30000000) {
			Z.last_probe = now;
			z_cmd(Z_VER, 0x02, 0, 0, Z_PROBE_US);
		}
		return;
	}
	{                                   /* it restarted? (7E shows only until the next command) */
		uint8_t st[2];
		z_regs(0, st, 2);
		if (st[0] == 0 && st[1] == 0x7E && !Z.adopt) z_restarted();
	}
	/* fetch sockets: a gone one is freed once nothing of it is at the module; a new connecting one taken */
	mv_forbid();
	for (int i = 0; i < K_NSOCK; i++) {
		struct k_sock *o = &__mv_socks[i];
		if (o->type != MV_NET_FETCH || o->state == K_SK_FREE || !o->gone) continue;
		if (i == Z.fetch && Z.stream) continue;
		__mv_sock_free(o);
		if (i == Z.fetch) Z.fetch = -1;
	}
	struct k_sock *k = z_fetch_sock();
	if (k && k->state == K_SK_FREE) { Z.fetch = -1; k = 0; }
	if (!k || k->state == K_SK_DOWN) for (int i = 0; i < K_NSOCK; i++)
		if (__mv_socks[i].type == MV_NET_FETCH && __mv_socks[i].state == K_SK_CONNECTING && !Z.stream) { Z.fetch = (int8_t)i; k = &__mv_socks[i]; break; }
	uint32_t room = k ? ring_room(k) : 0;
	int gone = k && k->gone, connecting = k && k->state == K_SK_CONNECTING, open = k && k->state == K_SK_OPEN;
	mv_permit();
	if (Z.stream && (gone || Z.ended || !k || !open)) { z_cmd(Z_CLOSE, 0x27, 0, 0, 5000000); return; }
	/* a look now and then: joined (by another core, kept over a core load)? still? */
	if (Z.adopt || now - Z.last_check > 1000000) { Z.last_check = now; z_cmd(Z_CHECK, 0x11, 0, 0, 2000000); return; }
	if (!Z.tried_file) z_read_file();
	struct req *r = 0;
	mv_forbid();
	for (int i = 0; i < NREQ && !r; i++) if (reqs[i].state == Q_QUEUED && reqs[i].mod == MV_NET_ESP32) r = &reqs[i];
	if (r) r->state = Q_RUNNING;
	mv_permit();
	if (r) {
		Z.req = r;
		switch (r->op) {
		case R_SCAN: r->naps = 0; z_cmd(Z_SCAN, 0x12, 0, 0, 15000000); break;
		case R_LEAVE: Z.have = 0; z_cmd(Z_DISC, 0x17, 0, 0, 5000000); break;
		case R_JOIN:
			for (uint32_t i = 0; i < sizeof Z.ssid - 1; i++) Z.ssid[i] = r->a[i];
			Z.ssid[sizeof Z.ssid - 1] = 0;
			for (uint32_t i = 0; i < sizeof Z.pwd - 1 && i < sizeof r->b; i++) Z.pwd[i] = r->b[i];
			Z.pwd[sizeof Z.pwd - 1] = 0;
			Z.have = 1;
			Z.left = 0;
			z_str(Z_NAME, 0x13, Z.ssid);
			break;
		default: Z.req = 0; req_end(r, MV_EINVAL); break;
		}
		return;
	}
	if (Z.ip_until && !Z.joined) {           /* joined, the address not yet there */
		if (now >= Z.ip_next) z_cmd(Z_IP, 0x19, 0, 0, 2000000);
		return;
	}
	if (!Z.joined && !Z.left && now >= Z.next_join) {
		if (Z.have) { z_str(Z_NAME, 0x13, Z.ssid); return; }
		if (!Z.tried_saved) { Z.tried_saved = 1; z_cmd(Z_CONN, 0x16, 0, 0, 25000000); return; }   /* the network it keeps */
	}
	if (connecting && !gone) {
		if (!Z.joined) { mv_forbid(); sock_set(k, K_SK_DOWN, MV_ENETDOWN); mv_permit(); return; }
		z_size(Z_URL, 0x18, slen(Z.url), 5000000);
		return;
	}
	if (open && !gone && Z.stream && room >= sizeof Z.buf) { z_cmd(Z_READ, 0x26, 0, 0, 35000000); return; }
}

static void z_step(void)
{
	if (Z.op != Z_NONE) z_progress();
	if (Z.op == Z_NONE) z_schedule();
	if (Z.op == Z_NONE && !Z.present) {      /* none: its requests and fetches fail */
		Z.probing = 0;
		mv_forbid();
		for (int i = 0; i < NREQ; i++) if (reqs[i].state == Q_QUEUED && reqs[i].mod == MV_NET_ESP32) req_end(&reqs[i], MV_ENODEV);
		for (int i = 0; i < K_NSOCK; i++) {
			struct k_sock *s = &__mv_socks[i];
			if (s->type != MV_NET_FETCH || s->state == K_SK_FREE) continue;
			if (s->state == K_SK_CONNECTING) sock_set(s, K_SK_DOWN, MV_ENODEV);
			if (s->gone) { __mv_sock_free(s); if (Z.fetch == i) Z.fetch = -1; }
		}
		mv_permit();
	} else if (Z.present && !Z.adopt && Z.op != Z_IP && !Z.ip_until) Z.probing = 0;   /* found, its own join looked at */
}

static int32_t task_main(void *arg)
{
	(void)arg;
	for (int i = 0; i < NLINK; i++) L[i].sock = -1;
	for (int i = 0; i < K_NSOCK; i++) link_of[i] = -1;
	for (uint32_t i = 0; i < sizeof Z; i++) ((volatile uint8_t *)&Z)[i] = 0;   /* a restart of the task: all again */
	Z.fetch = -1;
	Z.probing = 1;
	K_PUB->net_mask = K_SIG_NET;
	K_PUB->net_task = mv_task_self();
	N.task = K_PUB->net_task;
	NET_RX_THRESH = 1;
	SYS_IRQ_STAT = IRQ_NET;
	__asm__ volatile("or.w %0,0xE0000A" : : "i"(IRQ_NET) : "memory");
	module_up(0);
	while (!N.quit) {
		if (N.up_again) module_up(0);    /* it went silent: the calls wait for the answer */
		if (!N.present && mv_time_us() - N.last_probe > 30000000) module_up(1);
		tx_push();
		rx_drain();
		progress();
		if (N.drain && mv_time_us() > N.drain_until) N.drain = 0;
		if (N.cmd == C_NONE && N.present && !N.drain) schedule();
		if (!N.present) {                   /* no module: the requests fail, the sockets that were go */
			mv_forbid();
			for (int i = 0; i < NREQ; i++) if (reqs[i].state == Q_QUEUED && reqs[i].mod == MV_NET_ESP8266) req_end(&reqs[i], reqs[i].op == R_SCAN || reqs[i].op == R_JOIN || reqs[i].op == R_LEAVE ? MV_ENODEV : MV_ENETDOWN);
			for (int k = 0; k < K_NSOCK; k++) {
				struct k_sock *s = &__mv_socks[k];
				if (s->type == MV_NET_FETCH) continue;
				if (s->state == K_SK_CONNECTING) sock_set(s, K_SK_DOWN, MV_ENETDOWN);
				if (s->state != K_SK_FREE && s->gone) __mv_sock_free(s);
			}
			mv_permit();
		}
		z_step();                           /* Н1.4: the ZiFi32 */
		tx_push();
		uint32_t us = N.tx_pos < N.tx_n ? 1000 : N.cmd != C_NONE ? 5000 : 1000000;
		if (Z.op != Z_NONE) us = 2000;
		else if (Z.present && us > 200000) us = 200000;
		if (arm()) continue;
		mv_wait(K_SIG_NET, us);
	}
	__asm__ volatile("and.w %0,0xE0000A" : : "i"((uint16_t)~IRQ_NET) : "memory");
	NET_RX_THRESH = 0;
	K_PUB->net_task = 0;
	return 0;
}

/* the tests: the task ends (no socket may be open: they are not closed at the module) */
mv_err_t __mv_net_quit(void)
{
	if (!K_PUB->net_task) return MV_EINVAL;
	settle();
	N.quit = 1;
	__mv_net_kick();
	while (K_PUB->net_task) mv_sleep_us(1000);
	N.quit = 0;
	return 0;
}

/* the start does not wait for the module (up to 2.4 s without one): the calls do (settle) */
int32_t __mv_net_start(void)
{
	if (K_PUB->net_task) return 0;
	N.probing = 1;
	Z.probing = 1;
	struct mv_spawn sp = { sizeof sp, task_main, 0, 4096, MV_PRI_UI, { 3, 0, 0 }, "net" };   /* a system process */
	mv_tid_t t = mv_task_spawn(&sp);
	if (t < 0) return t;
	while (!K_PUB->net_task) mv_sleep_us(1000);
	return 0;
}

/* ---------------------------------------------------------------- the calls (the caller's task) */
static int32_t request_x(uint8_t mod, uint8_t op, const char *a, const char *b, uint32_t ip, uint32_t *ip_out, struct mv_net_ap *aps, uint32_t naps);
static int32_t request_m(uint8_t mod, uint8_t op, const char *a, const char *b, struct mv_net_ap *aps, uint32_t naps);
static int32_t request(uint8_t op, const char *a, const char *b, uint32_t ip, uint32_t *ip_out, struct mv_net_ap *aps, uint32_t naps)
{
	return request_x(MV_NET_ESP8266, op, a, b, ip, ip_out, aps, naps);
}
static int32_t request_m(uint8_t mod, uint8_t op, const char *a, const char *b, struct mv_net_ap *aps, uint32_t naps)
{
	return request_x(mod, op, a, b, 0, 0, aps, naps);
}
static int32_t request_x(uint8_t mod, uint8_t op, const char *a, const char *b, uint32_t ip, uint32_t *ip_out, struct mv_net_ap *aps, uint32_t naps)
{
	if (!K_PUB->net_task) return MV_ENOSYS;
	struct req *r = 0;
	for (;;) {
		mv_forbid();
		for (int i = 0; i < NREQ && !r; i++) if (reqs[i].state == Q_FREE) r = &reqs[i];
		if (r) break;
		mv_permit();
		mv_sleep_us(10000);
	}
	r->state = Q_QUEUED;
	r->op = op;
	r->mod = mod;
	r->abandoned = 0;
	r->task = mv_task_self();
	r->ip = ip;
	uint32_t i = 0;
	for (; a && a[i] && i < sizeof r->a - 1; i++) r->a[i] = a[i];
	r->a[i] = 0;
	for (i = 0; b && b[i] && i < sizeof r->b - 1; i++) r->b[i] = b[i];
	r->b[i] = 0;
	__mv_net_kick();
	for (;;) {
		if (r->state == Q_DONE) {
			int32_t res = r->result;
			if ((op == R_RESOLVE || op == R_TIME) && res == 0) *ip_out = r->got;
			if (op == R_SCAN && res > 0) for (uint32_t k = 0; k < naps && k < (uint32_t)res; k++) aps[k] = r->aps[k];
			r->state = Q_FREE;
			mv_permit();
			return res;
		}
		mv_permit();
		uint32_t sg = mv_wait(K_SIG_NET | MV_SIG_BREAK, 100000);
		mv_forbid();
		if ((sg & MV_SIG_BREAK) && r->state != Q_DONE) {
			if (r->state == Q_QUEUED) r->state = Q_FREE; else r->abandoned = 1;
			mv_permit();
			mv_signal(mv_task_self(), MV_SIG_BREAK);
			return MV_EINTR;
		}
	}
}

int32_t mv_net_socket(uint32_t type)
{
	if (!K_PUB->net_task) return MV_ENOSYS;
	if (type != MV_NET_TCP && type != MV_NET_UDP) return MV_EINVAL;
	return __mv_sock_new(type);
}

mv_err_t mv_net_connect(int32_t fd, uint32_t ip, uint32_t port)
{
	if (port == 0 || port > 65535) return MV_EINVAL;
	mv_forbid();
	int nb;
	struct k_sock *s = __mv_sock_of(fd, &nb);
	mv_err_t r = 0;
	if (!s) r = MV_ENOTSOCK;
	else if (s->state == K_SK_CONNECTING) r = MV_EALREADY;
	else if (s->state != K_SK_NEW) r = MV_EISCONN;
	else if (N.probing) { mv_permit(); settle(); mv_forbid(); s = __mv_sock_of(fd, &nb); r = !s ? MV_EBADF : !N.present ? MV_ENETDOWN : 0; }
	else if (!N.present) r = MV_ENETDOWN;
	if (!r) {
		int busy = 0;                   /* links taken or about to be */
		for (int k = 0; k < K_NSOCK; k++) {
			const struct k_sock *o = &__mv_socks[k];
			busy += link_of[k] >= 0 || (o->state == K_SK_CONNECTING && !o->gone);
		}
		if (busy >= NLINK) r = MV_ENFILE;
	}
	if (r) { mv_permit(); return r; }
	s->ip = ip;
	s->port = (uint16_t)port;
	s->err = 0;
	s->state = K_SK_CONNECTING;
	__mv_net_kick();
	if (nb) { mv_permit(); return MV_EINPROGRESS; }
	for (;;) {
		if (s->state != K_SK_CONNECTING) { r = s->state == K_SK_OPEN ? 0 : s->err; mv_permit(); return r; }
		if (__mv_sock_wait(s, 20000)) return MV_EINTR;   /* the connect goes on (mv_net_error) */
		mv_forbid();
		s = __mv_sock_of(fd, 0);
		if (!s) { mv_permit(); return MV_EBADF; }
	}
}

mv_err_t mv_net_error(int32_t fd)
{
	mv_forbid();
	struct k_sock *s = __mv_sock_of(fd, 0);
	mv_err_t r = !s ? MV_ENOTSOCK : s->state == K_SK_CONNECTING ? MV_EINPROGRESS : s->state == K_SK_NEW ? MV_ENOTCONN
	           : s->state == K_SK_DOWN ? s->err : 0;
	mv_permit();
	return r;
}

mv_err_t mv_net_peer(int32_t fd, uint32_t *ip, uint32_t *port)
{
	mv_forbid();
	struct k_sock *s = __mv_sock_of(fd, 0);
	mv_err_t r = !s ? MV_ENOTSOCK : s->state == K_SK_OPEN ? 0 : MV_ENOTCONN;
	if (!r) { if (ip) *ip = s->ip; if (port) *port = s->port; }
	mv_permit();
	return r;
}

mv_err_t mv_net_resolve(const char *name, uint32_t *ip)
{
	if (!name || !ip) return MV_EFAULT;
	if (parse_ip(name, ip)) return 0;
	uint32_t n = slen(name);
	if (!n || n > 64) return MV_EINVAL;
	for (uint32_t i = 0; i < n; i++) if ((uint8_t)name[i] <= ' ' || name[i] == '"' || name[i] == '\\' || name[i] == ',') return MV_EINVAL;
	settle();
	if (K_PUB->net_task && !N.present) return MV_ENETDOWN;
	return request(R_RESOLVE, name, 0, 0, ip, 0, 0);
}

mv_err_t mv_net_status(struct mv_net_status *u)
{
	if (!u || u->size < 8) return MV_EINVAL;
	struct mv_net_status c = { sizeof c, 0, 0, { 0, 0 }, { "", "" }, 0, 0 };
	mv_forbid();
	if (N.present && !N.probing) {
		c.modules = 1u << MV_NET_ESP8266;
		c.joined = N.joined && N.ip ? 1u << MV_NET_ESP8266 : 0;
		c.ip[MV_NET_ESP8266] = N.ip;
		for (uint32_t i = 0; i < sizeof N.ssid; i++) c.ssid[MV_NET_ESP8266][i] = N.ssid[i];
		for (int i = 0; i < NLINK; i++) c.links += L[i].used;
		c.speed = N.speed;
	}
	if (Z.present && !Z.probing) {          /* Н1.4 */
		c.modules |= 1u << MV_NET_ESP32;
		c.joined |= Z.joined && Z.ip ? 1u << MV_NET_ESP32 : 0;
		c.ip[MV_NET_ESP32] = Z.joined ? Z.ip : 0;
		if (Z.joined) for (uint32_t i = 0; i < sizeof Z.ssid && i < sizeof c.ssid[1]; i++) c.ssid[MV_NET_ESP32][i] = Z.ssid[i];
	}
	mv_permit();
	uint32_t n = u->size < sizeof c ? u->size : sizeof c;
	c.size = n;
	for (uint32_t i = 0; i < n; i++) ((uint8_t *)u)[i] = ((uint8_t *)&c)[i];
	return K_PUB->net_task ? 0 : MV_ENOSYS;
}

int32_t mv_net_scan(uint32_t module, struct mv_net_ap *ap, uint32_t n)
{
	if (module != MV_NET_ESP8266 && module != MV_NET_ESP32) return MV_EINVAL;
	if (!ap && n) return MV_EFAULT;
	settle();
	if (module == MV_NET_ESP32) {
		if (K_PUB->net_task && !Z.present) return MV_ENODEV;
		return request_m(MV_NET_ESP32, R_SCAN, 0, 0, ap, n);
	}
	if (K_PUB->net_task && !N.present) return MV_ENODEV;
	return request(R_SCAN, 0, 0, 0, 0, ap, n);
}

/* Н1.4: the ESP32's network goes to /disk/System/esp32.net (the module keeps none), in the caller's task */
static mv_err_t z_store(const char *ssid, const char *pwd)
{
	if (!ssid) { mv_err_t r = mv_unlink("/disk/System/esp32.net"); return r == MV_ENOENT ? 0 : r; }
	int32_t fd = mv_open("/disk/System/esp32.net", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0600);
	if (fd < 0) return fd;
	int32_t r = mv_write(fd, ssid, slen(ssid));
	if (r >= 0) r = mv_write(fd, "\n", 1);
	if (r >= 0) r = mv_write(fd, pwd, slen(pwd));
	if (r >= 0) r = mv_write(fd, "\n", 1);
	mv_close(fd);
	return r < 0 ? r : 0;
}

mv_err_t mv_net_join(uint32_t module, const char *ssid, const char *pwd)
{
	if (module != MV_NET_ESP8266 && module != MV_NET_ESP32) return MV_EINVAL;
	settle();
	if (module == MV_NET_ESP32) {
		if (K_PUB->net_task && !Z.present) return MV_ENODEV;
		if (!ssid) { z_store(0, 0); return request_m(MV_NET_ESP32, R_LEAVE, 0, 0, 0, 0); }
		uint32_t a = slen(ssid), b = pwd ? slen(pwd) : 0;
		if (!a || a > 32 || b > 61) return MV_EINVAL;
		for (uint32_t i = 0; i < a; i++) if (ssid[i] == '\n') return MV_EINVAL;
		for (uint32_t i = 0; i < b; i++) if (pwd[i] == '\n') return MV_EINVAL;
		int32_t r = request_m(MV_NET_ESP32, R_JOIN, ssid, pwd ? pwd : "", 0, 0);
		if (r == 0) z_store(ssid, pwd ? pwd : "");   /* joined: the next start joins it again */
		return r;
	}
	if (K_PUB->net_task && !N.present) return MV_ENODEV;
	if (!ssid) return request(R_LEAVE, 0, 0, 0, 0, 0, 0);
	uint32_t a = slen(ssid), b = pwd ? slen(pwd) : 0;
	if (!a || a > 32 || b > 64) return MV_EINVAL;
	return request(R_JOIN, ssid, pwd ? pwd : "", 0, 0, 0, 0);
}

int32_t mv_net_ping(uint32_t ip)
{
	settle();
	if (K_PUB->net_task && !N.present) return MV_ENETDOWN;
	return request(R_PING, 0, 0, ip, 0, 0, 0);
}

/* Н1.3: the time from the module's SNTP (UTC, set up at the module's start); waits up to 6 s for its first sync */
mv_err_t mv_net_time(int64_t *t)
{
	if (!t) return MV_EFAULT;
	settle();
	if (K_PUB->net_task && (!N.present || !N.joined)) return MV_ENETDOWN;
	uint64_t end = mv_time_us() + 6000000;
	for (;;) {
		uint32_t v = 0;
		int32_t r = request(R_TIME, 0, 0, 0, &v, 0, 0);
		if (r == 0) { *t = (int64_t)v; return 0; }
		if (r != MV_EAGAIN || mv_time_us() > end) return r == MV_EAGAIN ? MV_ETIMEDOUT : r;
		mv_sleep_us(500000);
	}
}

/* Н1.4: a GET through the ZiFi32 as a read-only stream descriptor (one at a time) */
int32_t mv_net_fetch(const char *url, struct mv_net_fetch *f)
{
	if (!url) return MV_EFAULT;
	if (f && f->size < 8) return MV_EINVAL;
	uint32_t n = slen(url);
	if (!n || n > 1023 || !(sbegins(url, "https://") || sbegins(url, "http://") || sbegins(url, "gopher://"))) return MV_EINVAL;
	for (uint32_t i = 0; i < n; i++) if ((uint8_t)url[i] <= ' ') return MV_EINVAL;
	if (!K_PUB->net_task) return MV_ENOSYS;
	settle();
	if (!Z.present) return MV_ENODEV;
	if (!Z.joined) return MV_ENETDOWN;
	for (int t = 0;; t++) {                 /* a fetch closed just now: its stream is being closed (up to 5 s) */
		int open = 0, closing = 0;
		mv_forbid();
		for (int i = 0; i < K_NSOCK; i++) {
			const struct k_sock *o = &__mv_socks[i];
			if (o->type != MV_NET_FETCH || o->state == K_SK_FREE) continue;
			if (o->gone) closing = 1; else open = 1;
		}
		mv_permit();
		if (open) return MV_EBUSY;
		if (!closing || t >= 500) break;
		mv_sleep_us(10000);
	}
	int32_t fd = __mv_sock_new(MV_NET_FETCH);
	if (fd < 0) return fd;
	mv_forbid();
	int busy = 0;
	struct k_sock *s = __mv_sock_of(fd, 0);
	for (int i = 0; i < K_NSOCK; i++) busy += &__mv_socks[i] != s && __mv_socks[i].type == MV_NET_FETCH && __mv_socks[i].state != K_SK_FREE;
	if (busy) { mv_permit(); mv_close(fd); return MV_EBUSY; }
	for (uint32_t i = 0; i <= n; i++) Z.url[i] = url[i];
	s->total = MV_NET_FETCH_UNKNOWN;
	s->state = K_SK_CONNECTING;
	__mv_net_kick();
	for (;;) {
		if (s->state != K_SK_CONNECTING) {
			int32_t r = s->state == K_SK_OPEN ? 0 : s->err ? s->err : MV_EIO;
			uint32_t len = s->total;
			mv_permit();
			if (r) { mv_close(fd); return r; }
			if (f) { struct mv_net_fetch c = { sizeof c, len }; uint32_t m = f->size < sizeof c ? f->size : sizeof c; c.size = m; for (uint32_t i = 0; i < m; i++) ((uint8_t *)f)[i] = ((uint8_t *)&c)[i]; }
			return fd;
		}
		if (__mv_sock_wait(s, 20000)) { mv_close(fd); return MV_EINTR; }
		mv_forbid();
		s = __mv_sock_of(fd, 0);
		if (!s) { mv_permit(); return MV_EBADF; }
	}
}
