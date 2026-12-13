/* The ZiFi32 (ESP32-S3) of the board on the SPI of NET (Н1.4), as its firmware answers (Korochinskiy's ZIFI32--ESP32-
 * c056ba8 = karabas-go 2026.12.08: doc/esp32-spi-wifi.md, src/main/spi_slave.cpp, stream_client.cpp, helper.cpp).
 * Byte level: net.c gives every byte of a transfer and the CS edges.
 *
 * Transactions (one per CS low): 01 WRITE_REGS addr dummy bytes...; 02 READ_REGS addr dummy bytes...;
 * 04 READ_DATA dummy x2 bytes...; (the doc's "two" / "three" dummies count TS-Conf port reads, which return the byte
 * of the previous exchange: on the wire one / two, as the board showed 2026-12-13); 03 WRITE_DATA dummy x2 bytes...; 08 R_END dummy; 07 W_END dummy. 64 registers,
 * COMMAND 00, STATUS 01 (00 IDLE, 01 READY, 02 BUSY, 03 DATA_M2S, 04 DATA_S2M, 7E RESET, 80.. errors), parameters
 * from 02, DATA_SIZE 03 (4 bytes, little-endian). A WRITE_REGS that leaves COMMAND non-zero starts the command at
 * CS high: COMMAND = 0 at once, STATUS = BUSY, the answer after the command's time (machine time).
 *
 * Commands: GET_VER 02 (API 1, FEAT 10, 0.6.4); GET_NETSTATE 11; WSCAN 12 (S2M table: n, then auth rssi chan len
 * ssid: --zifi-net and two more); SET_AP_NAME 13 / SET_AP_PWD 14 (len at 02, string at 03); AP_CONNECT 16 (2 s;
 * the network of --zifi-net with any password but "bad": READY, else B0); AP_DISCONNECT 17; SET_URL 18 (DATA_SIZE,
 * M2S, the URL, W_END, READY); GET_IP 19 (IP 2C, OWN_IP 30, MASK 34, GATE 38); HTTP_STREAM_START 23 /
 * HTTPS_STREAM_START 24 / GOPHER_STREAM_START 25: a socket of this PC: http(s)://host[:port]/path - an HTTP/1.0 GET
 * (User-Agent ZiFi/1.0; https:// is plain HTTP to that port: the TLS is the ESP's, not the machine's - the tests'
 * servers speak plain HTTP), only 2xx (else B3, no code), no redirects; DATA_SIZE = Content-Length or FFFFFFFF;
 * gopher://host[:port]/<type><selector>; a refused / unknown host: B2, no network: B0, URL wrong: 81, a stream open:
 * the old one closed first; STREAM_READ 26: up to 512 bytes (S2M, DATA_SIZE = n, READ_DATA, R_END, READY), the end
 * and 30 s without data alike: READY with DATA_SIZE 0, no stream: 82; STREAM_CLOSE 27; RESET EE / REBOOT ED: a
 * restart (1 s, then STATUS 7E; the Wi-Fi and the stream are gone). Others: 80.
 *
 * After R_END the status stays DATA_S2M 3 ms, after W_END BUSY 3 ms (the firmware's DMA tasks), then READY.
 * GET_NETSTATE: 2 joined. AP_CONNECT without SET_AP_NAME since the start joins the network the module keeps (NVS);
 * GET_IP gives the address 1 s after AP_CONNECT (0 before, as the bench: the karabas-audius client polls for it).
 * --zifi-state 1: joined at the start (another core joined it; not kept), 2: keeps --zifi-net, not joined.
 * Present only with --zifi (else MISO reads FF, as a board without the module). --zifi-faults 1: the module restarts
 * itself at the 5th STREAM_READ of a stream, once (as F12 of the TS-Conf BIOS may restart it). --zifi-log: the commands. */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include "net.h"
double machine_now_us(void);

enum { ST_IDLE, ST_READY, ST_BUSY, ST_M2S, ST_S2M, ST_RESET = 0x7E };

static struct {
	int on, faults;
	FILE *log;
	char net[64];                   /* --zifi-net: the network there is */
	uint8_t r[64];
	/* the transfer */
	int cs, n, code, addr;
	int wrote_cmd;
	/* the command in flight */
	int cmd;                        /* 0 none */
	double due;                     /* its answer then */
	double start;                   /* STREAM_READ: since */
	uint8_t data[16384];            /* S2M out / M2S in */
	int dlen, dpos, dsize;
	int data_cmd;                   /* the command the data belong to */
	/* the state */
	char ssid[40], pwd[64], url[1024];
	int joined;
	char saved[64];                 /* the network the module keeps (NVS): AP_CONNECT without SET_AP_NAME joins it */
	double ip_at;                   /* the address comes 1 s after AP_CONNECT (as the bench: Audius Ф7) */
	int after_end;                  /* 08 / 07 done: READY a little later (the sender / receiver task) */
	int sock;                       /* the stream's, -1 none */
	uint8_t pend[4096];             /* stream bytes read with the headers */
	int pend_n, pend_pos;
	int reads;                      /* STREAM_READs of this stream (the fault) */
	int booting;
} Z = { .net = "simnet", .sock = -1 };

void zifi_set(int on) { Z.on = on; }
void zifi_set_faults(int f) { Z.faults = f; }
void zifi_set_log(FILE *f) { Z.log = f; }
void zifi_set_net(const char *ssid) { snprintf(Z.net, sizeof Z.net, "%s", ssid); }
static int start_state;
void zifi_set_state(int st) { start_state = st; }   /* --zifi-state: 1 joined at the start (not kept), 2 keeps --zifi-net */
int zifi_present(void) { return Z.on; }

static void w32(int a, uint32_t v) { for (int i = 0; i < 4; i++) Z.r[a + i] = (uint8_t)(v >> 8 * i); }
static uint32_t r32(int a) { return (uint32_t)Z.r[a] | (uint32_t)Z.r[a + 1] << 8 | (uint32_t)Z.r[a + 2] << 16 | (uint32_t)Z.r[a + 3] << 24; }
static void status(int s) { Z.r[1] = (uint8_t)s; }
static void later(int cmd, double us) { Z.cmd = cmd; Z.due = machine_now_us() + us; status(ST_BUSY); }

static void stream_close(void)
{
	if (Z.sock >= 0) close(Z.sock);
	Z.sock = -1;
	Z.pend_n = Z.pend_pos = 0;
}

void zifi_reset(void)
{
	stream_close();
	memset(Z.r, 0, sizeof Z.r);
	Z.cs = Z.n = 0;
	Z.cmd = 0;
	Z.joined = start_state == 1;
	Z.ip_at = 0;
	Z.ssid[0] = Z.pwd[0] = Z.url[0] = 0;
	Z.saved[0] = 0;
	if (start_state == 2) snprintf(Z.saved, sizeof Z.saved, "%s", Z.net);
	status(ST_RESET);
}

static void restart(void)                /* RESET / REBOOT / the fault: gone for 1 s, then 7E */
{
	stream_close();
	Z.joined = 0;
	Z.ssid[0] = Z.pwd[0] = 0;
	Z.cmd = 0;
	Z.booting = 1;
	Z.due = machine_now_us() + 1000000;
	memset(Z.r, 0, sizeof Z.r);
	status(ST_BUSY);
}

/* ---------------------------------------------------------------- streams through this PC */
static int url_split(const char *u, const char *scheme, char *host, int *port, const char **path)
{
	size_t k = strlen(scheme);
	if (strncmp(u, scheme, k)) return 0;
	u += k;
	int n = 0;
	while (*u && *u != '/' && *u != ':' && n < 255) host[n++] = *u++;
	host[n] = 0;
	if (!n) return 0;
	if (*u == ':') { u++; *port = atoi(u); while (*u >= '0' && *u <= '9') u++; }
	*path = *u ? u : "/";
	return *port > 0 && *port < 65536;
}

static int dial(const char *host, int port)
{
	struct addrinfo hints = { 0 }, *ai;
	char ps[8];
	snprintf(ps, sizeof ps, "%d", port);
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	if (getaddrinfo(host, ps, &hints, &ai)) return -1;
	int s = socket(AF_INET, SOCK_STREAM, 0);
	struct timeval tv = { 10, 0 };
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
	setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
	if (connect(s, ai->ai_addr, ai->ai_addrlen)) { close(s); s = -1; }
	freeaddrinfo(ai);
	return s;
}

static int stream_start(int cmd)         /* the status */
{
	stream_close();
	if (!Z.url[0]) return 0x81;
	const char *scheme = cmd == 0x23 ? "http://" : cmd == 0x24 ? "https://" : "gopher://";
	char host[256];
	int port = cmd == 0x23 ? 80 : cmd == 0x24 ? 443 : 70;
	const char *path;
	if (!url_split(Z.url, scheme, host, &port, &path)) return 0x81;
	if (!Z.joined) return 0xB0;
	int s = dial(host, port);
	if (s < 0) return 0xB2;
	char q[1400];
	uint32_t size = 0xFFFFFFFF;
	if (cmd == 0x25) {
		const char *sel = path[0] == '/' && path[1] ? path + 2 : "";   /* /<type><selector> */
		snprintf(q, sizeof q, "%s\r\n", sel);
		if (write(s, q, strlen(q)) < 0) { close(s); return 0xB2; }
	} else {
		snprintf(q, sizeof q, "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: ZiFi/1.0\r\n\r\n", path, host);
		if (write(s, q, strlen(q)) < 0) { close(s); return 0xB2; }
		int n = 0, hend = -1;
		while (hend < 0 && n < (int)sizeof Z.pend) {
			size_t room = sizeof Z.pend - (size_t)n;
			int k = (int)recv(s, Z.pend + n, room, 0);
			if (k <= 0) break;
			n += k;
			for (int i = 3; i < n && hend < 0; i++) if (!memcmp(Z.pend + i - 3, "\r\n\r\n", 4)) hend = i + 1;
		}
		if (hend < 0) { close(s); return 0xB2; }
		int code = n > 12 && !memcmp(Z.pend, "HTTP/1.", 7) ? atoi((char *)Z.pend + 9) : 0;
		if (code < 200 || code > 299) { close(s); return 0xB3; }
		for (int i = 0; i < hend; i++) {   /* Content-Length (any case) */
			if ((i == 0 || Z.pend[i - 1] == '\n') && !strncasecmp((char *)Z.pend + i, "content-length:", 15)) size = (uint32_t)strtoul((char *)Z.pend + i + 15, 0, 10);
		}
		memmove(Z.pend, Z.pend + hend, n - hend);
		Z.pend_n = n - hend;
	}
	Z.pend_pos = 0;
	fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK);
	Z.sock = s;
	Z.reads = 0;
	w32(3, size);
	return ST_READY;
}

/* STREAM_READ: 1 = answered (S2M or READY with 0), 0 = still waiting */
static int stream_read(void)
{
	int n = 0;
	if (Z.pend_pos < Z.pend_n) {
		n = Z.pend_n - Z.pend_pos < 512 ? Z.pend_n - Z.pend_pos : 512;
		memcpy(Z.data, Z.pend + Z.pend_pos, n);
		Z.pend_pos += n;
	} else {
		n = (int)read(Z.sock, Z.data, 512);
		if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
			if (machine_now_us() - Z.start < 30000000) return 0;
			n = 0;                       /* 30 s without data: as the end */
		}
		if (n < 0) n = 0;
	}
	if (!n) { w32(3, 0); status(ST_READY); return 1; }
	Z.dlen = n; Z.dpos = 0; Z.data_cmd = 0x26;
	w32(3, (uint32_t)n);
	status(ST_S2M);
	return 1;
}

/* ---------------------------------------------------------------- commands */
static const char *ssid_more[2] = { "neighbour", "cafe-free" };

static void command(int c)
{
	if (Z.log) fprintf(Z.log, "ZIFI %02X\n", c), fflush(Z.log);
	Z.r[0] = 0;
	switch (c) {
	case 0x02: later(c, 200); break;
	case 0x11: case 0x13: case 0x14: case 0x17: case 0x19: case 0x27: later(c, 300); break;
	case 0x12: later(c, 1000000); break;
	case 0x16: later(c, 2000000); break;
	case 0x18: {
		uint32_t n = r32(3);
		if (!n || n > 16384) { status(0x84); break; }
		Z.dsize = (int)n; Z.dlen = (int)((n + 3) & ~3u); Z.dpos = 0; Z.data_cmd = 0x18;
		status(ST_M2S);
		break;
	}
	case 0x23: case 0x24: case 0x25: later(c, 20000); break;
	case 0x26:
		if (Z.sock < 0) { status(0x82); break; }
		if (Z.faults & 1 && ++Z.reads == 5) { Z.faults &= ~1; restart(); break; }   /* once a run */
		Z.start = machine_now_us();
		later(c, 500);
		break;
	case 0xED: case 0xEE: restart(); break;
	default: status(0x80); break;
	}
}

static void answer(void)                  /* the command's time has come */
{
	int c = Z.cmd;
	Z.cmd = 0;
	switch (c) {
	case 0x02: Z.r[2] = 1; Z.r[3] = 10; Z.r[4] = 0; Z.r[5] = 0; Z.r[6] = 6; Z.r[7] = 4; status(ST_READY); break;
	case 0x11: Z.r[2] = Z.joined ? 2 : 0; status(ST_READY); break;
	case 0x12: {
		int n = 1;
		Z.data[0] = 3;
		const char *s[3] = { Z.net, ssid_more[0], ssid_more[1] };
		for (int i = 0; i < 3; i++) {
			int k = (int)strlen(s[i]);
			Z.data[n++] = i == 1 ? 0 : 3;                    /* auth: the second is open */
			Z.data[n++] = (uint8_t)(int8_t)(-40 - 15 * i);
			Z.data[n++] = (uint8_t)(1 + 5 * i);
			Z.data[n++] = (uint8_t)k;
			memcpy(Z.data + n, s[i], k);
			n += k;
		}
		Z.dlen = n; Z.dpos = 0; Z.data_cmd = 0x12;
		w32(3, (uint32_t)n);
		status(ST_S2M);
		break;
	}
	case 0x13: {
		int k = Z.r[2];
		if (!k || k > 32) { Z.ssid[0] = 0; status(0x83); break; }
		memcpy(Z.ssid, Z.r + 3, k); Z.ssid[k] = 0;
		status(ST_READY);
		break;
	}
	case 0x14: {
		int k = Z.r[2];
		if (k > 61) { status(0x83); break; }
		memcpy(Z.pwd, Z.r + 3, k); Z.pwd[k] = 0;
		status(ST_READY);
		break;
	}
	case 0x16:
		if (Z.ssid[0]) Z.joined = Z.net[0] && !strcmp(Z.ssid, Z.net) && strcmp(Z.pwd, "bad");
		else Z.joined = Z.net[0] && !strcmp(Z.saved, Z.net);   /* no SSID set: the kept one */
		if (Z.joined) { snprintf(Z.saved, sizeof Z.saved, "%s", Z.net); Z.ip_at = machine_now_us() + 1000000; }
		status(Z.joined ? ST_READY : 0xB0);
		break;
	case 0x17: Z.joined = 0; stream_close(); status(ST_READY); break;
	case 0x19: {
		static const uint8_t ip[16] = { 0, 0, 0, 0, 192, 168, 1, 101, 255, 255, 255, 0, 192, 168, 1, 1 };
		memcpy(Z.r + 0x2C, ip, 16);
		if (!Z.joined || machine_now_us() < Z.ip_at) memset(Z.r + 0x30, 0, 12);
		status(ST_READY);
		break;
	}
	case 0x23: case 0x24: case 0x25: status(stream_start(c)); break;
	case 0x26: if (!stream_read()) Z.cmd = c; break;   /* waits on */
	case 0x27: stream_close(); status(ST_READY); break;
	case 0x100: status(ST_READY); break;                 /* after an *_END */
	}
}

void zifi_poll(void)
{
	if (!Z.on) return;
	double now = machine_now_us();
	if (Z.booting) {
		if (now >= Z.due) { Z.booting = 0; status(ST_RESET); }
		return;
	}
	if (Z.cmd && now >= Z.due) answer();
}

/* ---------------------------------------------------------------- the wire */
void zifi_cs(int low)
{
	if (!Z.on) return;
	if (low) { Z.cs = 1; Z.n = 0; Z.wrote_cmd = 0; return; }
	if (!Z.cs) return;
	Z.cs = 0;
	if (Z.booting) return;
	if (Z.code == 0x01 && Z.wrote_cmd && Z.r[0]) command(Z.r[0]);
	else if (Z.code == 0x08 && Z.n >= 1 && Z.r[1] == ST_S2M && !Z.cmd) {
		/* S2M stays until the sender task sees the DMA done (spi_slave.cpp sender_task): READY 3 ms later */
		if (Z.data_cmd == 0x12 || Z.data_cmd == 0x26) later(0x100, 3000), status(ST_S2M);
	} else if (Z.code == 0x07 && Z.n >= 1 && Z.r[1] == ST_M2S && Z.data_cmd == 0x18 && Z.dpos == Z.dlen) {   /* all of it, padded to 4 (the DMA) */
		int k = Z.dsize < 1023 ? Z.dsize : 1023;
		memcpy(Z.url, Z.data, k);
		Z.url[k] = 0;
		if (Z.log) fprintf(Z.log, "ZIFI URL %s\n", Z.url), fflush(Z.log);
		later(0x100, 3000);                                  /* cb_cmd7: BUSY at once, READY when processed */
	}
}

uint8_t zifi_byte(uint8_t out)
{
	if (!Z.on) return 0xFF;
	if (!Z.cs || Z.booting) return 0xFF;
	int i = Z.n++;
	if (i == 0) { Z.code = out; return 0xFF; }
	switch (Z.code) {
	case 0x01:
		if (i == 1) { Z.addr = out & 63; return 0xFF; }
		if (i == 2) return 0xFF;
		if (Z.addr == 0) Z.wrote_cmd = 1;
		Z.r[Z.addr] = out;
		Z.addr = (Z.addr + 1) & 63;
		return 0xFF;
	case 0x02:
		if (i == 1) { Z.addr = out & 63; return 0xFF; }
		if (i < 3) return 0xFF;
		{ uint8_t v = Z.r[Z.addr]; Z.addr = (Z.addr + 1) & 63; return v; }
	case 0x04:
		if (i < 3) return 0xFF;
		return Z.r[1] == ST_S2M && Z.dpos < Z.dlen ? Z.data[Z.dpos++] : 0xFF;
	case 0x03:
		if (i < 3) return 0xFF;
		if (Z.r[1] == ST_M2S && Z.dpos < Z.dlen) Z.data[Z.dpos++] = out;
		return 0xFF;
	}
	return 0xFF;
}
