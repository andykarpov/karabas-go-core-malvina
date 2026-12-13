/* The ESP8266 of the board with its NonOS AT 1.7.6 firmware, at byte level (net.c moves the bytes). From the model of
 * karabas-go-core-term src/sim/esp_model.h (the same authors; answers as the bench module gave them: that core's
 * src/tools/esp_probe.py, esp_mux_probe.py), in C, with the commands Malvina's net server uses besides:
 * the echo (ATE1 after a reset, ATE0 off); CIPMUX 0 (+IPD,n:, CONNECT, CLOSED) and 1 (links 0..4: +IPD,id,n:,
 * id,CONNECT, id,CLOSED); AT+CIPSTART "TCP" / "UDP" = a socket of this PC (UDP: connected, the remote port);
 * AT+CIPSEND -> "> " -> n bytes -> "Recv n bytes" "SEND OK" (+IPD frames may come between "> " and SEND OK, as on
 * the bench); AT+CIPCLOSE; AT+CIPDOMAIN (+CIPDOMAIN:a.b.c.d; a name *.slow: DNS Fail 15 s later, "busy p..." meanwhile, as the
 * real module on a name unknown); AT+PING (+t, 1 ms for this PC); AT+CWLAP (the network
 * of --esp-net and two more), AT+CWJAP_CUR / _DEF ("ssid","pwd": any password but "bad" joins; WIFI CONNECTED,
 * WIFI GOT IP), AT+CWQAP (WIFI DISCONNECT), AT+CWJAP? (+CWJAP:"ssid",…, or No AP); AT+CIFSR; AT+UART_CUR (OK at the
 * old speed, then the new; its 5th number 2 or 3 = the module stops while CTS is high, net.c); AT+RST (OK, then
 * "ready" at 115200 after the reset). Without a network the links fail (no IP: ERROR). Lines are logged to --esp-log.
 * Н1.2: passive receive (AT+CIPRECVMODE=1, TCP only, as the bench module: karabas-go-core-linux docs/PLAN.md Ф7):
 * up to 2920 bytes kept per link (the socket is not read further), +IPD,<id>,<total> when data comes,
 * AT+CIPRECVDATA=<id>,<n> -> (new data counted by a +IPD first, as the module does) +CIPRECVDATA,<n>:<bytes> OK,
 * empty: ERROR; AT+CIPRECVLEN? -> +CIPRECVLEN:a,b,c,d,e; a remote close: <id>,CLOSED, the rest still readable,
 * the link free once it is read. UDP stays active (+IPD,<id>,<n>:<bytes>). Faults (--esp-faults, the tests of the
 * net server): 1 = every 5th command after the start answers "busy p..." and is dropped; 2 = no module (silent);
 * 4 = SNTP never syncs. Н1.3: AT+CIPSNTPCFG=1,... (OK), AT+CIPSNTPTIME? -> +CIPSNTPTIME:<asctime, UTC> OK: this PC's
 * time once joined and 1 s after the CFG; before that, as the module, 1970. */
#include <arpa/inet.h>
#include <time.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "net.h"
double machine_now_us(void);   /* malvina.h */

#define LINKS 5
#define OUTSZ 65536

static struct {
	uint8_t out[OUTSZ];
	int out_head, out_count;
	char line[600];
	int line_n;
	int echo, mux;
	int sock[LINKS], udp[LINKS];
	int send_left, send_link, send_n;
	uint8_t send_buf[2048];
	int rr;
	long baud, new_baud;
	char ssid[64];            /* joined to ("" none) */
	char def_ssid[64];        /* --esp-net: the network of the flash, joined after a reset */
	int flow;                 /* AT+UART_CUR with flow control 2 / 3: CTS stops the module */
	int passive;              /* AT+CIPRECVMODE=1 */
	uint8_t pbuf[LINKS][2920];/* passive: what a link keeps */
	int plen[LINKS], pclosed[LINKS];
	int faults, ncmd;
	int sntp;                 /* AT+CIPSNTPCFG=1 given */
	double sntp_us;           /* then (machine time) */
	FILE *log;
	double late_us;           /* Н1.6: a name *.slow answers DNS Fail this late (machine time): busy p... until then */
} E = { .def_ssid = "simnet" };

static void say_n(const void *p, int n)
{
	const uint8_t *b = p;
	for (int i = 0; i < n && E.out_count < OUTSZ; i++) E.out[(E.out_head + E.out_count++) % OUTSZ] = b[i];
}
static void say(const char *s) { say_n(s, (int)strlen(s)); }
static void sayf(const char *f, ...) __attribute__((format(printf, 1, 2)));
#include <stdarg.h>
static void sayf(const char *f, ...)
{
	char b[700];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	say(b);
}

static void pre(int id, char *b) { if (E.mux) sprintf(b, "%d,", id); else b[0] = 0; }

static void close_link(int id)
{
	char p[8];
	if (E.sock[id] >= 0) close(E.sock[id]);
	E.sock[id] = -1;
	E.plen[id] = E.pclosed[id] = 0;
	pre(id, p);
	sayf("%sCLOSED\r\n", p);
}
static int link_used(int id) { return E.sock[id] >= 0 || E.pclosed[id]; }

void esp_set_log(FILE *f) { E.log = f; }
void esp_set_net(const char *ssid) { snprintf(E.def_ssid, sizeof E.def_ssid, "%s", ssid); }
void esp_set_faults(int f) { E.faults = f; }
long esp_baud(void) { return E.baud; }
int esp_flow(void) { return E.flow; }

void esp_reset(void)
{
	for (int i = 0; i < LINKS; i++) {
		if (E.sock[i] > 0) close(E.sock[i]);
		E.sock[i] = -1;
		E.plen[i] = E.pclosed[i] = 0;
	}
	E.flow = E.passive = 0;
	E.sntp = 0;
	E.late_us = 0;
	E.ncmd = 0;
	E.out_head = E.out_count = 0;
	E.line_n = 0;
	E.echo = 1;
	E.mux = 0;
	E.send_left = 0;
	E.rr = 0;
	E.baud = 115200;
	E.new_baud = 0;
	snprintf(E.ssid, sizeof E.ssid, "%s", E.def_ssid);
}

static int resolve(const char *host, struct in_addr *a)
{
	struct addrinfo hints = { .ai_family = AF_INET }, *res = NULL;
	if (getaddrinfo(host, NULL, &hints, &res) != 0 || !res) return -1;
	*a = ((struct sockaddr_in *)res->ai_addr)->sin_addr;
	freeaddrinfo(res);
	return 0;
}

/* "TCP","host",port[,...] or "UDP","host",port[,...] */
static void start(int id, const char *args)
{
	char p[8], host[256];
	pre(id, p);
	int udp;
	if (!strncmp(args, "\"TCP\",\"", 7)) udp = 0;
	else if (!strncmp(args, "\"UDP\",\"", 7)) udp = 1;
	else { say("\r\nERROR\r\n"); return; }
	const char *a = args + 7, *b = strchr(a, '"');
	if (!b || b[1] != ',' || b - a >= (long)sizeof host) { say("\r\nERROR\r\n"); return; }
	memcpy(host, a, (size_t)(b - a));
	host[b - a] = 0;
	int port = atoi(b + 2);
	if (link_used(id)) { say("ALREADY CONNECTED\r\n\r\nERROR\r\n"); return; }
	if (!E.ssid[0]) { say("no ip\r\n\r\nERROR\r\n"); return; }
	struct in_addr ia;
	if (resolve(host, &ia)) { say("DNS Fail\r\n\r\nERROR\r\n"); return; }
	struct sockaddr_in sa = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr = ia };
	int s = socket(AF_INET, udp ? SOCK_DGRAM : SOCK_STREAM, 0);
	if (connect(s, (struct sockaddr *)&sa, sizeof sa) != 0) {
		close(s);
		sayf("\r\nERROR\r\n%sCLOSED\r\n", p);
		return;
	}
	fcntl(s, F_SETFL, O_NONBLOCK);
	E.sock[id] = s;
	E.udp[id] = udp;
	sayf("%sCONNECT\r\n\r\nOK\r\n", p);
}

static int open_links(void) { int n = 0; for (int i = 0; i < LINKS; i++) n += link_used(i); return n; }

/* passive: read what the socket has, up to the room of the link; 1 = new bytes (+IPD said) */
static int fill(int id)
{
	if (E.sock[id] < 0 || E.udp[id] || E.plen[id] >= 2920) return 0;
	ssize_t n = read(E.sock[id], E.pbuf[id] + E.plen[id], (size_t)(2920 - E.plen[id]));
	if (n > 0) { E.plen[id] += (int)n; sayf("+IPD,%d,%d\r\n", id, E.plen[id]); return 1; }
	if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) {
		close(E.sock[id]);
		E.sock[id] = -1;
		sayf("%d,CLOSED\r\n", id);
		if (E.plen[id]) E.pclosed[id] = 1;   /* the rest still readable */
		return 1;
	}
	return 0;
}
static int starts(const char *c, const char *p) { return !strncmp(c, p, strlen(p)); }

/* "a","b" -> a, b (no escapes) */
static int two_strings(const char *s, char *a, size_t na, char *b, size_t nb)
{
	const char *p = strchr(s, '"'), *q;
	if (!p || !(q = strchr(p + 1, '"')) || (size_t)(q - p - 1) >= na) return -1;
	memcpy(a, p + 1, (size_t)(q - p - 1)); a[q - p - 1] = 0;
	p = strchr(q + 1, '"');
	if (!p || !(q = strchr(p + 1, '"')) || (size_t)(q - p - 1) >= nb) return -1;
	memcpy(b, p + 1, (size_t)(q - p - 1)); b[q - p - 1] = 0;
	return 0;
}

static void command(const char *c)
{
	if (E.log) { fprintf(E.log, "%s\n", c); fflush(E.log); }
	if (E.echo) sayf("%s\r\n", c);
	if ((E.faults & 1) && E.mux && ++E.ncmd % 5 == 0) { say("busy p...\r\n"); return; }
	if (E.late_us) { say("busy p...\r\n"); return; }   /* still looking a name up (as the real module) */
	if (!strcmp(c, "AT+CIPRECVMODE=0") || !strcmp(c, "AT+CIPRECVMODE=1")) {
		if (open_links()) { say("link is builded\r\n\r\nERROR\r\n"); return; }
		E.passive = c[15] == '1';
		say("\r\nOK\r\n");
		return;
	}
	if (!strcmp(c, "AT+CIPRECVLEN?")) {
		if (!E.mux) { say("\r\nERROR\r\n"); return; }
		sayf("+CIPRECVLEN:%d,%d,%d,%d,%d\r\n\r\nOK\r\n", E.plen[0], E.plen[1], E.plen[2], E.plen[3], E.plen[4]);
		return;
	}
	if (starts(c, "AT+CIPRECVDATA=")) {
		const char *q = strchr(c + 15, ',');
		int id = atoi(c + 15), n = q ? atoi(q + 1) : 0;
		if (!E.mux || !E.passive || !q || id < 0 || id >= LINKS || n < 1 || !E.plen[id]) { say("\r\nERROR\r\n"); return; }
		fill(id);                                   /* as the module: new data counted before the reply */
		if (n > E.plen[id]) n = E.plen[id];
		sayf("\r\n+CIPRECVDATA,%d:", n);
		say_n(E.pbuf[id], n);
		say("\r\nOK\r\n");
		memmove(E.pbuf[id], E.pbuf[id] + n, (size_t)(E.plen[id] - n));
		E.plen[id] -= n;
		if (E.pclosed[id] && !E.plen[id]) E.pclosed[id] = 0;   /* read out: the link is free */
		return;
	}
	if (!strcmp(c, "AT") || starts(c, "AT+CIPMODE=0") || starts(c, "AT+CWMODE")) { say("\r\nOK\r\n"); return; }
	if (!strcmp(c, "ATE0") || !strcmp(c, "ATE1")) { E.echo = c[3] == '1'; say("\r\nOK\r\n"); return; }
	if (!strcmp(c, "AT+RST")) { esp_reset(); say("\r\nOK\r\n"); say("\r\n ets Jan  8 2013,rst cause:2, boot mode:(3,7)\r\n\r\nready\r\n"); return; }
	if (!strcmp(c, "AT+CIPMUX=0") || !strcmp(c, "AT+CIPMUX=1")) {
		if (open_links()) { say("link is builded\r\n\r\nERROR\r\n"); return; }
		E.mux = c[10] - '0';
		say("\r\nOK\r\n");
		return;
	}
	if (starts(c, "AT+UART_CUR=")) {
		long b = atol(c + 12);
		if (b < 9600 || b > 4608000) { say("\r\nERROR\r\n"); return; }
		const char *f = c;
		for (int k = 0; k < 4 && f; k++) f = strchr(f + 1, ',');
		E.flow = f && (atoi(f + 1) & 2);
		say("\r\nOK\r\n");
		E.new_baud = b;
		return;
	}
	if (!strcmp(c, "AT+CIPMUX?")) { sayf("+CIPMUX:%d\r\n\r\nOK\r\n", E.mux); return; }
	if (!strcmp(c, "AT+GMR")) { say("AT version:1.7.6.0(emu)\r\nSDK version:3.0.6-dev\r\ncompile time:Dec 12 2026 00:00:00\r\nOK\r\n"); return; }
	if (!strcmp(c, "AT+CIFSR")) {
		sayf("+CIFSR:STAIP,\"%s\"\r\n+CIFSR:STAMAC,\"e8:68:e7:00:00:01\"\r\n\r\nOK\r\n", E.ssid[0] ? "192.168.1.114" : "0.0.0.0");
		return;
	}
	if (!strcmp(c, "AT+CWJAP_CUR?") || !strcmp(c, "AT+CWJAP?") || !strcmp(c, "AT+CWJAP_DEF?")) {
		if (!E.ssid[0]) say("No AP\r\n\r\nOK\r\n");
		else sayf("+%s:\"%s\",\"00:11:22:33:44:55\",6,-50\r\n\r\nOK\r\n", c[8] == '?' ? "CWJAP" : c[9] == 'C' ? "CWJAP_CUR" : "CWJAP_DEF", E.ssid);
		return;
	}
	if (starts(c, "AT+CWJAP=") || starts(c, "AT+CWJAP_CUR=") || starts(c, "AT+CWJAP_DEF=")) {
		char s[64], p[128];
		if (two_strings(strchr(c, '='), s, sizeof s, p, sizeof p)) { say("\r\nERROR\r\n"); return; }
		if (E.ssid[0]) say("WIFI DISCONNECT\r\n");
		E.ssid[0] = 0;
		if (!strcmp(p, "bad")) { say("+CWJAP:2\r\n\r\nFAIL\r\n"); return; }
		snprintf(E.ssid, sizeof E.ssid, "%s", s);
		if (!starts(c, "AT+CWJAP_CUR=")) snprintf(E.def_ssid, sizeof E.def_ssid, "%s", s);
		say("WIFI CONNECTED\r\nWIFI GOT IP\r\n\r\nOK\r\n");
		return;
	}
	if (!strcmp(c, "AT+CWQAP")) {
		if (E.ssid[0]) say("\r\nOK\r\nWIFI DISCONNECT\r\n"); else say("\r\nOK\r\n");
		E.ssid[0] = 0;
		return;
	}
	if (!strcmp(c, "AT+CWLAP")) {
		if (E.def_ssid[0]) sayf("+CWLAP:(3,\"%s\",-50,\"00:11:22:33:44:55\",6,-14,0)\r\n", E.def_ssid);
		say("+CWLAP:(4,\"Соседи 5G\",-71,\"00:11:22:33:44:66\",11,-8,0)\r\n"
		    "+CWLAP:(0,\"open-cafe\",-85,\"00:11:22:33:44:77\",1,3,0)\r\n\r\nOK\r\n");
		return;
	}
	if (starts(c, "AT+CIPSNTPCFG=")) {
		E.sntp = c[14] == '1';
		E.sntp_us = machine_now_us();
		say("\r\nOK\r\n");
		return;
	}
	if (!strcmp(c, "AT+CIPSNTPTIME?")) {
		time_t t = 8;
		if (E.sntp && E.ssid[0] && !(E.faults & 4) && machine_now_us() - E.sntp_us >= 1e6) t = time(0);
		struct tm tm;
		char b[64];
		gmtime_r(&t, &tm);
		strftime(b, sizeof b, "%a %b %d %H:%M:%S %Y", &tm);
		sayf("+CIPSNTPTIME:%s\r\nOK\r\n", b);
		return;
	}
	if (starts(c, "AT+CIPDOMAIN=\"")) {
		char h[256];
		const char *a = c + 14, *b = strchr(a, '"');
		struct in_addr ia;
		if (!b || b - a >= (long)sizeof h || !E.ssid[0]) { say("DNS Fail\r\n\r\nERROR\r\n"); return; }
		memcpy(h, a, (size_t)(b - a)); h[b - a] = 0;
		size_t hn = strlen(h);
		if (hn > 5 && !strcmp(h + hn - 5, ".slow")) { E.late_us = machine_now_us() + 15e6; return; }   /* Н1.6: past net.c's 10 s */
		if (resolve(h, &ia)) { say("DNS Fail\r\n\r\nERROR\r\n"); return; }
		sayf("+CIPDOMAIN:%s\r\n\r\nOK\r\n", inet_ntoa(ia));
		return;
	}
	if (starts(c, "AT+PING=\"")) {
		char h[256];
		const char *a = c + 9, *b = strchr(a, '"');
		struct in_addr ia;
		if (!b || b - a >= (long)sizeof h || !E.ssid[0]) { say("+timeout\r\n\r\nERROR\r\n"); return; }
		memcpy(h, a, (size_t)(b - a)); h[b - a] = 0;
		if (resolve(h, &ia)) { say("+timeout\r\n\r\nERROR\r\n"); return; }
		say((ntohl(ia.s_addr) >> 24) == 127 ? "+1\r\n\r\nOK\r\n" : "+20\r\n\r\nOK\r\n");
		return;
	}
	if (!strcmp(c, "AT+CIPSTATUS")) {
		say(open_links() ? "STATUS:3\r\n" : E.ssid[0] ? "STATUS:2\r\n" : "STATUS:5\r\n");
		for (int i = 0; i < LINKS; i++)
			if (E.sock[i] >= 0) sayf("+CIPSTATUS:%d,\"%s\",\"127.0.0.1\",0,0,0\r\n", i, E.udp[i] ? "UDP" : "TCP");
		say("\r\nOK\r\n");
		return;
	}
	if (!strcmp(c, "AT+CIPCLOSE")) {
		if (E.mux) { say("MUX=1\r\n\r\nERROR\r\n"); return; }
		if (E.sock[0] >= 0) { close_link(0); say("\r\nOK\r\n"); } else say("\r\nERROR\r\n");
		return;
	}
	if (starts(c, "AT+CIPCLOSE=")) {
		if (!E.mux) { say("MUX=0\r\n\r\nERROR\r\n"); return; }
		int id = atoi(c + 12);
		if (id == 5) { for (int i = 0; i < LINKS; i++) if (link_used(i)) close_link(i); say("\r\nOK\r\n"); return; }
		if (id < 0 || id >= LINKS || !link_used(id)) { say("UNLINK\r\n\r\nERROR\r\n"); return; }
		close_link(id);
		say("\r\nOK\r\n");
		return;
	}
	if (starts(c, "AT+CIPSTART=")) {
		const char *a = c + 12;
		if (E.mux) {
			if (a[0] < '0' || a[0] > '4' || a[1] != ',') { say("\r\nERROR\r\n"); return; }
			start(a[0] - '0', a + 2);
		} else {
			if (a[0] != '"') { say("\r\nERROR\r\n"); return; }
			start(0, a);
		}
		return;
	}
	if (starts(c, "AT+CIPSEND=")) {
		int id = 0, n;
		const char *p = c + 11;
		if (E.mux) {
			const char *q = strchr(p, ',');
			id = atoi(p);
			if (!q) { say("\r\nERROR\r\n"); return; }
			n = atoi(q + 1);
		} else n = atoi(p);
		if (id < 0 || id >= LINKS || E.sock[id] < 0) { say("link is not valid\r\n\r\nERROR\r\n"); return; }
		if (n < 1 || n > 2048) { say("\r\nERROR\r\n"); return; }
		E.send_left = n; E.send_link = id; E.send_n = 0;
		say("\r\nOK\r\n> ");
		return;
	}
	say("\r\nERROR\r\n");
}

void esp_in(uint8_t b)
{
	if (E.faults & 2) return;
	if (E.send_left > 0) {
		E.send_buf[E.send_n++] = b;
		if (--E.send_left == 0) {
			if (E.sock[E.send_link] >= 0) { ssize_t w = write(E.sock[E.send_link], E.send_buf, (size_t)E.send_n); (void)w; }
			sayf("\r\nRecv %d bytes\r\n\r\nSEND OK\r\n", E.send_n);
		}
		return;
	}
	if (b == '\n') {
		if (E.line_n && E.line[E.line_n - 1] == '\r') E.line_n--;
		E.line[E.line_n] = 0;
		if (E.line_n) command(E.line);
		E.line_n = 0;
	} else if (E.line_n < (int)sizeof E.line - 1) E.line[E.line_n++] = (char)b;
}

int esp_out(uint8_t *b)
{
	if (!E.out_count) {
		/* AT+UART_CUR: the new speed once its OK is out */
		if (E.new_baud) { E.baud = E.new_baud; E.new_baud = 0; }
		return 0;
	}
	*b = E.out[E.out_head];
	E.out_head = (E.out_head + 1) % OUTSZ;
	E.out_count--;
	return 1;
}

/* +IPD frames when nothing is queued and no command is being typed; a link a turn */
void esp_poll(void)
{
	if (E.faults & 2) return;
	if (E.late_us && machine_now_us() >= E.late_us) { E.late_us = 0; say("DNS Fail\r\n\r\nERROR\r\n"); return; }
	if (E.out_count || E.line_n || E.new_baud) return;
	for (int j = 0; j < LINKS; j++) {
		int id = (E.rr + j) % LINKS;
		if (E.sock[id] < 0) continue;
		if (E.passive && !E.udp[id]) {
			if (fill(id)) { E.rr = id + 1; return; }
			continue;
		}
		uint8_t buf[1460];
		ssize_t n = read(E.sock[id], buf, sizeof buf);
		char p[8];
		pre(id, p);
		if (n > 0) {
			sayf("\r\n+IPD,%s%d:", p, (int)n);
			say_n(buf, (int)n);
			E.rr = id + 1;
			return;
		}
		if (n == 0 && !E.udp[id]) { close_link(id); E.rr = id + 1; return; }
		if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && !E.udp[id]) { close_link(id); E.rr = id + 1; return; }
	}
}
