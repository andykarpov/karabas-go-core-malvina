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
 * gopher://host[:port]/[<type>/]<selector> (the firmware's: "<type>/" skipped, nothing decoded); a refused / unknown host: B2, no network: B0, URL wrong: 81, a stream open:
 * the old one closed first; STREAM_READ 26: up to 512 bytes (S2M, DATA_SIZE = n, READ_DATA, R_END, READY), the end
 * and 30 s without data alike: READY with DATA_SIZE 0, no stream: 82; STREAM_CLOSE 27; RESET EE / REBOOT ED: a
 * restart (1 s, then STATUS 7E; the Wi-Fi and the stream are gone). Others: 80.
 *
 * After R_END the status stays DATA_S2M 3 ms, after W_END BUSY 3 ms (the firmware's DMA tasks), then READY.
 * GET_NETSTATE: 2 joined. AP_CONNECT without SET_AP_NAME since the start joins the network the module keeps (NVS);
 * GET_IP gives the address 1 s after AP_CONNECT (0 before, as the bench: the karabas-audius client polls for it).
 * --zifi-state 1: joined at the start (another core joined it; not kept), 2: keeps --zifi-net, not joined.
 * Present only with --zifi (else MISO reads FF, as a board without the module). --zifi-faults 1: the module restarts
 * itself at the 5th STREAM_READ of a stream (Н3.1: or READ_OBJECT of a download), once (as F12 of the TS-Conf BIOS may restart it). --zifi-log: the commands.
 *
 * Н2.2 the sound (doc/esp32-audio.md, audio_stream.cpp, tracker.cpp of c056ba8): its I2S frames (snd_esp_src, 44.1 kHz,
 * silence while nothing plays) from the machine's time. AUDIO_START 90 / PUSH 91 (M2S, the DATA_SIZE bytes kept of the
 * padded data, a 512 KB input ring: FREE; refused 82 outside WAIT / PLAY or after END, 84 0 / over 16384 / over FREE;
 * the state registers written) / END 92 / FLUSH 93 / PAUSE 94 / VOLUME 95 / STOP 96 / GET_STATE 97 / GET_META 99 /
 * GET_VIS 9B (peaks of the frames since the last, every band the lower peak). WAV (PCM 8 / 16 bit, mono / stereo) is
 * decoded (another rate: nearest frame); its frames go to --zifi-pcm (16-bit stereo, after the volume). Other formats
 * (by the first bytes when FORMAT 0; none of them: ERROR C0) play silence and take 16000 bytes a second (128 kbit/s).
 * AUDIO_URL 98: the radio "Malvina FM", playing 0.5 s later (not joined: ERROR C2), a new title every 2 s;
 * AUDIO_URL_FILE 9A: a file of 600000 bytes read at 16000 a second, seekable. The tracker: MAKE_OBJECT E0 /
 * WRITE_OBJECT E1 (M2S) / DELETE_OBJECT E3; TRACK_INIT A0 (XM "Extended Module: ", S3M "SCRM" at 44, MOD of 1084
 * bytes at least: else 90 / 97 / 95), TRACK_SET_PARAMS A6 (max loops 3A), TRACK_PLAY A1, TRACK_STOP A2 (a pause),
 * TRACK_GET_INFO A8: a module plays 2 s of silence a pass. Н3.1: the asynchronous HTTP 30..33 and READ_OBJECT E2 (below).
 *
 * О70 a loadable module (smb_module_host.cpp, vfs_request.cpp, helper.cpp): LOAD_ELF D0 of an ELF object (type 3; with
 * "SMBABI02" in it, else 82): 300 ms, the Wi-Fi dropped (AP_CONNECT again), the module attached; one at a time (82).
 * VFS_SERVER_START 28 (len 02, name 03): the module runs = this PC's program at the Unix socket --zifi-module PATH
 * (connected here; none: 82); VFS_SERVER_STATE 2E: DATA_SIZE bits 1 attached, 2 running; 38 = 31; VFS_POLL 2A: PENDING 02,
 * DATA_SIZE 03, OP 36; VFS_GET_REQUEST_DATA 2B: S2M (none: READY); VFS_SUBMIT_RESULT 2C (status 02, DATA_SIZE 03): M2S (the
 * DMA must move a byte at least: logged when not); nobody waits: dropped; VFS_SERVER_STOP 29: the program is told. DELETE_OBJECT of a running one: 9B.
 * The wire of the socket, little-endian: to here [u32 n][op ... n bytes], one at a time; from here [u32 1 + n][status][n
 * bytes]; first [u32 n][name], at the stop [u32 0]. */
#include <arpa/inet.h>
#include <math.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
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


void zifi_set_faults(int f) { Z.faults = f; }
void zifi_set_log(FILE *f) { Z.log = f; }
void zifi_set_net(const char *ssid) { snprintf(Z.net, sizeof Z.net, "%s", ssid); }
static int start_state;
void zifi_set_state(int st) { start_state = st; }   /* --zifi-state: 1 joined at the start (not kept), 2 keeps --zifi-net */
int zifi_present(void) { return Z.on; }
static int esp_frame(int16_t *l, int16_t *r);
static void audio_reset(void);
extern int (*snd_esp_src)(int16_t *l, int16_t *r);
void zifi_set(int on) { Z.on = on; snd_esp_src = on ? esp_frame : 0; }
void snd_update(void);
static FILE *pcm_out;
void zifi_set_pcm(FILE *f) { pcm_out = f; }
/* О70: the module */
static struct {
	const char *path;               /* --zifi-module */
	int h;                          /* attached: its object's handle, 0 none */
	int sock;                       /* its program, -1: not running */
	uint8_t q[4 + 16384];           /* its request as it comes */
	uint32_t n;
	int pending;
} MD = { .sock = -1 };
void zifi_set_module(const char *path) { MD.path = path; }

static uint32_t md_len(void) { return (uint32_t)MD.q[0] | (uint32_t)MD.q[1] << 8 | (uint32_t)MD.q[2] << 16 | (uint32_t)MD.q[3] << 24; }
static void md_close(void) { if (MD.sock >= 0) close(MD.sock); MD.sock = -1; MD.n = 0; MD.pending = 0; }
static void md_send(const void *b, uint32_t n)
{
	uint8_t l[4] = { (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)(n >> 16), (uint8_t)(n >> 24) };
	if (MD.sock < 0) return;
	if (send(MD.sock, l, 4, MSG_NOSIGNAL) != 4) { md_close(); return; }
	for (uint32_t i = 0; i < n;) {
		ssize_t k = send(MD.sock, (const uint8_t *)b + i, n - i, MSG_NOSIGNAL);
		if (k <= 0) { md_close(); return; }
		i += (uint32_t)k;
	}
}
static void md_poll(void)                /* what its program asks */
{
	while (MD.sock >= 0 && !MD.pending) {
		uint32_t want = MD.n < 4 ? 4 : 4 + md_len();
		if (want > sizeof MD.q) { if (Z.log) fprintf(Z.log, "zifi: a module's request of %u bytes\n", want - 4); md_close(); return; }
		if (MD.n >= 4 && MD.n == want) { MD.pending = 1; return; }
		ssize_t k = recv(MD.sock, MD.q + MD.n, want - MD.n, MSG_DONTWAIT);
		if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
		if (k <= 0) { md_close(); return; }
		MD.n += (uint32_t)k;
	}
}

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
	audio_reset();
	status(ST_RESET);
}

static void ah_reset(void);
static void restart(void)                /* RESET / REBOOT / the fault: gone for 1 s, then 7E */
{
	stream_close();
	md_close();
	MD.h = 0;
	ah_reset();
	Z.joined = 0;
	Z.ssid[0] = Z.pwd[0] = 0;
	Z.cmd = 0;
	Z.booting = 1;
	audio_reset();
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
		/* the selector as the firmware takes it (stream_client.cpp stream_gopher_start): what follows the host's slash, a
		 * leading "<type>/" (one of 0-9 + g I i h s) skipped; not decoded (%XX stays) */
		const char *sel = path[0] == '/' ? path + 1 : path;
		if (sel[0] && sel[1] == '/' && strchr("0123456789+gIihs", sel[0])) sel += 2;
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

/* ---------------------------------------------------------------- the sound (Н2.2) */
#define AIN (512 * 1024)
static struct {
	int state, fmt, paused, end, radio, file, have, starved, over;
	uint8_t err, atten, meta_seq;
	uint32_t head, tail;                 /* bytes put / taken (the ring: mod AIN) */
	int channels, rate, bits;
	uint32_t total, played, bitrate, underruns;
	uint32_t data_at;                    /* WAV: the file offset of its samples */
	uint32_t in_base, in_count;          /* the file offset of the ring's first byte (a FLUSH), bytes put since */
	double acc;                          /* compressed: bytes due; another rate: source frames due */
	double play_at;                      /* the radio / a URL file: playing from then */
	uint32_t length, pos;
	char station[57], title[57];
	int song;
	int vis_on, peak_l, peak_r;
	uint8_t vis_seq;
	uint8_t in[AIN];                     /* the input ring: the last field (memsets stop before it) */
} A;
enum { AS_IDLE, AS_WAIT, AS_PLAY, AS_DRAIN, AS_ENDED, AS_ERROR };

static struct obj { int type; uint32_t size; uint8_t *data; } O[16];   /* handles 1..15 */
static struct { int h, playing, loops, max_loops; uint32_t samples; } T;
#define T_TOTAL 88200u                   /* a module: 2 s a pass */

static uint32_t a_used(void) { return A.head - A.tail; }
static uint8_t a_at(uint32_t i) { return A.in[(A.tail + i) % AIN]; }
static void a_reset_in(void) { A.head = A.tail = 0; A.in_count = 0; A.acc = 0; A.starved = 0; }

static void a_regs(void)                 /* audio_regs(): the state registers 10..38 */
{
	int flags = (A.have && (A.fmt == 1 || A.fmt == 2 || A.fmt == 4 || A.fmt == 5) && (!A.radio || A.file) ? 1 : 0)
	          | (A.paused ? 2 : 0) | (A.end ? 4 : 0) | (A.radio ? 8 : 0) | (A.radio && A.state == AS_WAIT ? 0x10 : 0) | (A.file ? 0x20 : 0);
	Z.r[0x10] = (uint8_t)A.state;
	Z.r[0x11] = (uint8_t)(A.have ? A.fmt : 0);
	Z.r[0x12] = (uint8_t)(A.have ? A.channels : 0);
	Z.r[0x13] = (uint8_t)flags;
	w32(0x14, A.state == AS_IDLE ? 0 : AIN - a_used());
	w32(0x18, A.have ? (uint32_t)A.rate : 0);
	w32(0x1C, A.played);
	w32(0x20, A.have ? A.total : 0);
	w32(0x24, A.radio && !A.file && A.state == AS_PLAY ? 36864 : a_used());   /* the radio: 3/4 of its 48 KB (no bytes here) */
	Z.r[0x28] = (uint8_t)(A.underruns > 0xFFFF ? 0xFF : A.underruns); Z.r[0x29] = (uint8_t)((A.underruns > 0xFFFF ? 0xFFFF : A.underruns) >> 8);
	Z.r[0x2A] = A.err;
	Z.r[0x2B] = (uint8_t)(A.have ? A.bits : 0);
	w32(0x2C, A.have ? A.bitrate : 0);
	Z.r[0x30] = A.meta_seq;
	w32(0x31, A.file ? A.length : 0);
	w32(0x35, A.file ? A.pos : A.in_base + (A.in_count > a_used() ? A.in_count - a_used() : 0));
}

static void a_error(uint8_t e) { A.state = AS_ERROR; A.err = e; }

static void a_meta(const char *station, const char *title)
{
	snprintf(A.station, sizeof A.station, "%s", station);
	snprintf(A.title, sizeof A.title, "%s", title);
	A.meta_seq++;
}

static void a_start(int fmt, int radio, uint32_t off)   /* START / URL / URL_FILE: a new stream */
{
	int atten = A.atten;
	memset(&A, 0, sizeof A - sizeof A.in);   /* the ring is not cleared, only emptied */
	A.atten = (uint8_t)atten;
	a_reset_in();
	A.fmt = fmt;
	A.state = AS_WAIT;
	A.in_base = off;
	A.radio = radio != 0;
	A.file = radio == 2;
	if (radio) A.play_at = machine_now_us() + 500000;
	if (A.file) { A.length = 600000; A.pos = off; }
	A.meta_seq++;
}

/* the decoder opens: the format, a WAV's header (1: playing) */
static int a_open(void)
{
	uint32_t n = a_used();
	if (!A.fmt) {                        /* from the first bytes */
		if (n < 12) return 0;
		uint8_t b[12];
		for (int i = 0; i < 12; i++) b[i] = a_at(i);
		if (!memcmp(b, "RIFF", 4)) A.fmt = 1;
		else if (!memcmp(b, "ID3", 3) || (b[0] == 0xFF && (b[1] & 0xE6) == 0xE2)) A.fmt = 2;
		else if (!memcmp(b, "OggS", 4)) A.fmt = 3;
		else if (!memcmp(b, "fLaC", 4)) A.fmt = 4;
		else if (b[0] == 0xFF && (b[1] & 0xF6) == 0xF0) A.fmt = 5;
		else if (!memcmp(b + 4, "ftyp", 4)) A.fmt = 6;
		else { a_error(0xC0); return 0; }
	}
	if (A.fmt != 1) {
		A.have = 1; A.channels = 2; A.rate = 44100; A.bits = 0; A.bitrate = 128000; A.total = 0;
		return 1;
	}
	/* RIFF WAVE: "fmt " and "data" within the first 4 KB */
	uint32_t lim = n < 4096 ? n : 4096, p = 12;
	if (lim < 12) return 0;
	int fmt_ok = 0;
	while (p + 8 <= lim) {
		uint32_t len = (uint32_t)a_at(p + 4) | (uint32_t)a_at(p + 5) << 8 | (uint32_t)a_at(p + 6) << 16 | (uint32_t)a_at(p + 7) << 24;
		char id[5] = { (char)a_at(p), (char)a_at(p + 1), (char)a_at(p + 2), (char)a_at(p + 3), 0 };
		if (!strcmp(id, "fmt ")) {
			if (p + 8 + 16 > lim) return 0;
			int tag = a_at(p + 8) | a_at(p + 9) << 8;
			A.channels = a_at(p + 10) | a_at(p + 11) << 8;
			A.rate = (int)((uint32_t)a_at(p + 12) | (uint32_t)a_at(p + 13) << 8 | (uint32_t)a_at(p + 14) << 16);
			A.bits = a_at(p + 22) | a_at(p + 23) << 8;
			if (tag != 1 || (A.bits != 8 && A.bits != 16) || A.channels < 1 || A.channels > 2 || A.rate <= 0) { a_error(0xC1); return 0; }
			fmt_ok = 1;
		} else if (!strcmp(id, "data")) {
			if (!fmt_ok) { a_error(0xC1); return 0; }
			A.tail += p + 8;             /* the header is not sound */
			A.data_at = A.in_base + p + 8;
			A.total = len / (uint32_t)(A.channels * A.bits / 8);
			A.bitrate = (uint32_t)(A.rate * A.channels * A.bits);
			A.have = 1;
			return 1;
		}
		p += 8 + len + (len & 1);
	}
	if (n >= 4096 || A.end) a_error(0xC1);
	return 0;
}

static int a_sample(uint32_t i)          /* a sample of the ring, 16 bit */
{
	if (A.bits == 8) return ((int)a_at(i) - 128) << 8;
	return (int16_t)(a_at(i) | a_at(i + 1) << 8);
}

/* one output frame of the stream (0: none came: silence) */
static int a_render(int *l, int *r)
{
	double now = machine_now_us();
	if (A.radio && A.state == AS_WAIT && now >= A.play_at) {
		if (!Z.joined) { a_error(0xC2); return 0; }
		A.state = AS_PLAY; A.have = 1; A.channels = 2; A.rate = 44100; A.bitrate = 128000;
		if (A.fmt == 0) A.fmt = 2;
		if (!A.file) { A.song = 1; a_meta("Malvina FM", "Song 1"); }
	}
	if (A.state == AS_WAIT && !A.radio && (A.have ? a_used() > 0 : a_open())) A.state = AS_PLAY;   /* after a FLUSH: on */
	if (A.state != AS_PLAY || A.paused) return 0;
	if (A.radio) {
		A.played++;
		if (A.file) {
			A.acc += 16000.0 / 44100.0;
			while (A.acc >= 1) { A.acc -= 1; if (A.pos < A.length) A.pos++; }
			if (A.pos >= A.length) { A.end = 1; A.state = AS_ENDED; }
		} else if (A.played % 88200 == 0) {
			char t[24];
			snprintf(t, sizeof t, "Song %d", ++A.song);
			a_meta("Malvina FM", t);
		}
		return 0;
	}
	if (A.fmt != 1) {                    /* compressed: silence, the bytes taken at 128 kbit/s */
		A.acc += 16000.0 / 44100.0;
		uint32_t k = (uint32_t)A.acc;
		if (k > a_used()) {
			if (A.end) { A.tail = A.head; A.state = AS_ENDED; return 0; }
			if (!A.starved) A.underruns++;
			A.starved = 1;
			return 0;
		}
		A.acc -= k;
		A.tail += k;
		A.starved = 0;
		A.played++;
		return 0;
	}
	uint32_t fb = (uint32_t)(A.channels * A.bits / 8);
	if (a_used() < fb) {
		if (A.end) { A.state = AS_ENDED; return 0; }
		if (!A.starved) A.underruns++;
		A.starved = 1;
		return 0;
	}
	A.starved = 0;
	*l = a_sample(0);
	*r = A.channels == 2 ? a_sample(A.bits / 8) : *l;
	A.acc += (double)A.rate / 44100.0;  /* the source frames this output frame took (another rate: nearest) */
	while (A.acc >= 1 && a_used() >= fb) { A.acc -= 1; A.tail += fb; A.played++; }
	return 1;
}

static void t_tick(void)                 /* the tracker: one frame */
{
	if (!T.playing) return;
	if (++T.samples < T_TOTAL) return;
	T.samples = 0;
	T.loops++;
	if (T.max_loops && T.loops >= T.max_loops) T.playing = 0;
}

static int esp_frame(int16_t *l, int16_t *r)
{
	if (!Z.on || Z.booting) return 0;    /* no frames while it restarts */
	int L = 0, R = 0, got = a_render(&L, &R);
	t_tick();
	if (abs(L) > A.peak_l) A.peak_l = abs(L);   /* the spectrum: before the volumes */
	if (abs(R) > A.peak_r) A.peak_r = abs(R);
	if (A.atten) {
		double g = A.atten >= 0xFE ? 0 : pow(10.0, -A.atten / 40.0);
		L = (int)(L * g); R = (int)(R * g);
	}
	*l = (int16_t)L; *r = (int16_t)R;
	if (got && pcm_out) { uint8_t b[4] = { (uint8_t)L, (uint8_t)(L >> 8), (uint8_t)R, (uint8_t)(R >> 8) }; fwrite(b, 1, 4, pcm_out); }
	return 1;
}

static uint8_t level(int peak)           /* 0.5 dB steps, 120 = 32767 */
{
	if (peak <= 0) return 0;
	double v = 120 + 40.0 * log10(peak / 32767.0);
	return (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v);
}

static void objs_free(void)
{
	for (int i = 0; i < 16; i++) { free(O[i].data); O[i].data = 0; O[i].type = 0; }
	memset(&T, 0, sizeof T);
}

static void audio_reset(void)            /* a restart: the player and the objects gone */
{
	memset(&A, 0, sizeof A - sizeof A.in);
	a_reset_in();
	objs_free();
}

static int obj_ok(int h) { return h >= 1 && h < 16 && O[h].type; }

/* ---------------------------------------------------------------- Н3.1 the asynchronous HTTP (doc/http-async.md, http_async.cpp)
 * HTTP_ASYNC_START 30 (after SET_URL; http:// https://, else 81; one at a time: 81 while one runs), POLL 31 (02: 0 none,
 * 1 running / cancelling, 2 an object: OBJ_HANDLE 0B, DATA_SIZE 03; 3 an error: 0C; once), CANCEL 32, INFO 33 (02 = 1).
 * The body (2xx only, else B3; Content-Length and the bytes differ, none, over 2 MiB: B4; no connection, no network: B2)
 * becomes an object read by READ_OBJECT E2 (OBJ_HANDLE, DATA_OFFSET 07, DATA_SIZE: up to 16384 here). Done no sooner than
 * 300 ms + 10 us a byte after the start (100 KB/s: the time is seen). --zifi-faults 2: an older firmware (30..33: 80). */
#define AH_MAX (2u << 20)
static struct { int state; int sock; uint8_t *b; size_t n, cap; double start, due; uint8_t err; int h, done; uint32_t len; } AH = { .sock = -1 };
enum { AH_IDLE, AH_RUN, AH_CANCEL, AH_OBJ, AH_ERR };

static void ah_close(void)
{
	if (AH.sock >= 0) close(AH.sock);
	AH.sock = -1;
	free(AH.b); AH.b = 0; AH.n = AH.cap = 0;
	AH.done = 0;
}
static void ah_reset(void) { ah_close(); AH.state = AH_IDLE; }
static void ah_fail(uint8_t e) { ah_close(); AH.state = AH_ERR; AH.err = e; }

static int ah_start(void)                /* the status of START */
{
	if (Z.faults & 2) return 0x80;
	if (AH.state == AH_RUN || AH.state == AH_CANCEL) return 0x81;
	int https = !strncmp(Z.url, "https://", 8);
	if (!https && strncmp(Z.url, "http://", 7)) return 0x81;
	if (AH.state == AH_OBJ && obj_ok(AH.h)) { free(O[AH.h].data); O[AH.h].data = 0; O[AH.h].type = 0; }   /* not polled: replaced */
	ah_reset();
	Z.reads = 0;
	AH.start = machine_now_us();
	AH.state = AH_RUN;
	char host[256];
	int port = https ? 443 : 80;
	const char *path;
	if (!url_split(Z.url, https ? "https://" : "http://", host, &port, &path) || !Z.joined) { ah_fail(0xB2); return ST_READY; }
	int s = dial(host, port);
	if (s < 0) { ah_fail(0xB2); return ST_READY; }
	char q[1400];
	snprintf(q, sizeof q, "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: ZiFi/1.0\r\n\r\n", path, host);
	if (write(s, q, strlen(q)) < 0) { close(s); ah_fail(0xB2); return ST_READY; }
	fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK);
	AH.sock = s;
	return ST_READY;
}

static void ah_poll(double now)          /* the worker: what came, the end */
{
	if (AH.state == AH_CANCEL && now >= AH.due) { ah_reset(); return; }
	if (AH.state != AH_RUN) return;
	if (AH.done) {
		if (now < AH.due) return;
		int h = 1;
		while (h < 16 && O[h].type) h++;
		if (h == 16) { ah_fail(0xA0); return; }
		O[h].type = 1; O[h].size = AH.len; O[h].data = AH.b;   /* the body moved to the front (ah_end) */
		AH.b = 0;
		ah_close();
		AH.h = h;
		AH.state = AH_OBJ;
		return;
	}
	for (;;) {
		if (AH.n == AH.cap) {
			if (AH.cap > AH_MAX + 8192) { ah_fail(0xB4); return; }
			size_t c = AH.cap ? AH.cap * 2 : 65536;
			uint8_t *nb = realloc(AH.b, c);
			if (!nb) { ah_fail(0xA0); return; }
			AH.b = nb; AH.cap = c;
		}
		ssize_t k = recv(AH.sock, AH.b + AH.n, AH.cap - AH.n, 0);
		if (k > 0) { AH.n += (size_t)k; continue; }
		if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
			if (now - AH.start > 120000000.0) ah_fail(0xB2);   /* the budget */
			return;
		}
		break;                               /* the end (or a reset: the same) */
	}
	int hend = -1;
	for (size_t i = 3; i < AH.n && hend < 0; i++) if (!memcmp(AH.b + i - 3, "\r\n\r\n", 4)) hend = (int)i + 1;
	if (hend < 0) { ah_fail(0xB2); return; }
	int code = AH.n > 12 && !memcmp(AH.b, "HTTP/1.", 7) ? atoi((char *)AH.b + 9) : 0;
	if (code < 200 || code > 299) { ah_fail(0xB3); return; }
	uint32_t want = 0xFFFFFFFF;
	for (int i = 0; i < hend; i++)
		if ((i == 0 || AH.b[i - 1] == '\n') && !strncasecmp((char *)AH.b + i, "content-length:", 15)) want = (uint32_t)strtoul((char *)AH.b + i + 15, 0, 10);
	size_t len = AH.n - (size_t)hend;
	if (!len || len > AH_MAX || (want != 0xFFFFFFFF && want != len)) { ah_fail(0xB4); return; }
	memmove(AH.b, AH.b + hend, len);
	close(AH.sock); AH.sock = -1;
	AH.len = (uint32_t)len;
	AH.done = 1;
	AH.due = AH.start + 300000.0 + 10.0 * (double)len;
	if (AH.due < now) AH.due = now;
}

/* ---------------------------------------------------------------- commands */
static const char *ssid_more[2] = { "neighbour", "cafe-free" };

static void command(int c)
{
	snd_update();                            /* the sound up to now (FREE, PLAYED) */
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
	case 0x30: status(ah_start()); break;          /* Н3.1 */
	case 0x31:
		if (Z.faults & 2) { status(0x80); break; }
		Z.r[2] = AH.state == AH_RUN || AH.state == AH_CANCEL ? 1 : AH.state == AH_OBJ ? 2 : AH.state == AH_ERR ? 3 : 0;
		Z.r[0x0B] = 0; w32(3, 0);
		if (AH.state == AH_OBJ) { Z.r[0x0B] = (uint8_t)AH.h; w32(3, AH.len); AH.state = AH_IDLE; }
		if (AH.state == AH_ERR) { Z.r[0x0C] = AH.err; AH.state = AH_IDLE; }
		status(ST_READY);
		break;
	case 0x32:
		if (Z.faults & 2) { status(0x80); break; }
		if (AH.state == AH_RUN) { ah_close(); AH.state = AH_CANCEL; AH.due = machine_now_us() + 10000; }
		status(ST_READY);
		break;
	case 0x33: if (Z.faults & 2) status(0x80); else { Z.r[2] = 1; status(ST_READY); } break;
	case 0xE2: {
		int h = Z.r[0x0B];
		uint32_t off = r32(7), n = r32(3);
		if (!obj_ok(h)) { status(0x87); break; }
		if (Z.faults & 1 && ++Z.reads == 5) { Z.faults &= ~1; restart(); break; }   /* the fault: in an object's reads too */
		if (!n || n > sizeof Z.data || off > O[h].size || n > O[h].size - off) { status(0x84); break; }
		memcpy(Z.data, O[h].data + off, n);
		Z.dlen = (int)n; Z.dpos = 0; Z.data_cmd = 0xE2;
		status(ST_S2M);
		break;
	}
	case 0x26:
		if (Z.sock < 0) { status(0x82); break; }
		if (Z.faults & 1 && ++Z.reads == 5) { Z.faults &= ~1; restart(); break; }   /* once a run */
		Z.start = machine_now_us();
		later(c, 500);
		break;
	case 0xED: case 0xEE: restart(); break;
	/* Н2.2 the sound */
	case 0x90: case 0x96: case 0x98: case 0x9A: later(c, 2000); break;   /* the decoder task takes them */
	case 0x91: {
		uint32_t n = r32(3);
		if (A.end || A.radio || (A.state != AS_WAIT && A.state != AS_PLAY)) { a_regs(); status(0x82); break; }
		if (!n || n > 16384 || n > AIN - a_used()) {   /* logged: the OS asks no more than FREE */
			if (Z.log) fprintf(Z.log, "zifi: PUSH %u refused (FREE %u)\n", n, (unsigned)(AIN - a_used())), fflush(Z.log);
			a_regs(); status(0x84); break;
		}
		Z.dsize = (int)n; Z.dlen = (int)((n + 3) & ~3u); Z.dpos = 0; Z.data_cmd = 0x91;
		status(ST_M2S);
		break;
	}
	case 0x92:
		if (A.state == AS_IDLE) { status(0x82); break; }
		A.end = 1; a_regs(); status(ST_READY);
		break;
	case 0x93:
		if (A.state == AS_IDLE || A.state == AS_ERROR || (A.radio && !(A.file && A.have))) { status(0x82); break; }
		later(c, 2000);
		break;
	case 0x94: A.paused = Z.r[2] != 0; a_regs(); status(ST_READY); break;
	case 0x95: A.atten = Z.r[2]; status(ST_READY); break;
	case 0x97: a_regs(); status(ST_READY); break;
	case 0x99: {
		const char *m = Z.r[2] ? A.title : A.station;
		int k = (int)strlen(m);
		memcpy(Z.r + 3, m, k);
		Z.r[2] = (uint8_t)k;
		status(ST_READY);
		break;
	}
	case 0x9B:
		if ((A.state == AS_PLAY && !A.paused && A.have && A.fmt != 1) || T.playing) {   /* no samples of its own (the
			 * compressed, the radio, the tracker): a fixed shape while it plays, the frames of tests the same each run */
			for (int i = 0; i < 16; i++) Z.r[0x10 + i] = (uint8_t)(116 - i * 3 - (i & 1) * 5);
			Z.r[0x20] = 117; Z.r[0x21] = 113;
		} else {
			for (int i = 0; i < 16; i++) Z.r[0x10 + i] = level(A.peak_l < A.peak_r ? A.peak_l : A.peak_r);
			Z.r[0x20] = level(A.peak_l); Z.r[0x21] = level(A.peak_r);
		}
		Z.r[0x22] = (uint8_t)A.vis_on; Z.r[0x23] = ++A.vis_seq;
		A.vis_on = 1; A.peak_l = A.peak_r = 0;
		status(ST_READY);
		break;
	case 0xD0: later(c, 300000); break;                  /* О70 */
	case 0x28: case 0x29: later(c, 2000); break;
	case 0x2E: md_poll(); Z.r[0x38] = 31; w32(3, (MD.h ? 1u : 0u) | (MD.sock >= 0 ? 2u : 0u)); status(ST_READY); break;
	case 0x2A:
		md_poll();
		Z.r[2] = (uint8_t)MD.pending;
		if (MD.pending) { Z.r[0x36] = MD.q[4]; w32(3, md_len()); }
		status(ST_READY);
		break;
	case 0x2B:
		if (!MD.pending) { w32(3, 0); status(ST_READY); break; }
		Z.dlen = (int)md_len(); Z.dpos = 0; Z.data_cmd = 0x2B;
		memcpy(Z.data, MD.q + 4, (size_t)Z.dlen);
		w32(3, (uint32_t)Z.dlen);
		status(ST_S2M);
		break;
	case 0x2C: {
		uint32_t n = r32(3);
		if (n > 16384) { status(0x84); break; }
		Z.dsize = (int)n; Z.dlen = n ? (int)((n + 3) & ~3u) : 4; Z.dpos = 0; Z.data_cmd = 0x2C;
		status(ST_M2S);
		break;
	}
	case 0xE0: later(c, 1000); break;
	case 0xE1: {
		int h = Z.r[0x0B];
		uint32_t n = r32(3), off = r32(7);
		if (!obj_ok(h)) { status(0x87); break; }
		if (!n || n > 16384 || off + n > O[h].size) { status(0x84); break; }
		Z.dsize = (int)n; Z.dlen = (int)((n + 3) & ~3u); Z.dpos = 0; Z.data_cmd = 0xE1;
		status(ST_M2S);
		break;
	}
	case 0xE3: later(c, 300); break;
	case 0xA0: later(c, 50000); break;   /* an XM is parsed */
	case 0xA1: case 0xA2: case 0xA6: case 0xA8: later(c, 300); break;
	default: status(0x80); break;
	}
}

static void answer(void)                  /* the command's time has come */
{
	snd_update();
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
	case 0x191: a_regs(); status(ST_READY); break;       /* a PUSH in: the state written */
	case 0x90: case 0x98: case 0x9A:
		a_start(Z.r[2], c == 0x90 ? 0 : c == 0x98 ? 1 : 2, c == 0x9A ? r32(7) : 0);
		if (c != 0x90 && !Z.url[0]) { A.state = AS_IDLE; status(0x82); break; }
		a_regs(); status(ST_READY);
		break;
	case 0x93:                                           /* FLUSH: on from that byte */
		A.in_base = r32(7);
		a_reset_in();
		A.end = 0; A.played = 0;
		if (A.file) { A.pos = A.in_base; A.play_at = machine_now_us() + 200000; }
		else if (A.have && A.fmt == 1) {                 /* WAV: the next whole frame */
			uint32_t fb = (uint32_t)(A.channels * A.bits / 8), d = A.in_base > A.data_at ? A.in_base - A.data_at : 0;
			A.over = (int)((fb - d % fb) % fb);
			if (A.in_base < A.data_at) A.over = (int)(A.data_at - A.in_base);
		}
		A.state = AS_WAIT;                               /* as the firmware: WAIT, the decoder resumes */
		a_regs(); status(ST_READY);
		break;
	case 0x96:
		memset(&A, 0, sizeof A - sizeof A.in);
		a_reset_in();
		A.meta_seq++;
		a_regs(); status(ST_READY);
		break;
	case 0xE0: {
		int type = Z.r[2], h = 1;
		uint32_t n = r32(3);
		while (h < 16 && O[h].type) h++;
		if (h == 16) { status(0x9A); break; }
		if (!n || n > 16u << 20 || (type != 5 && type != 10 && type != 12 && type != 1 && type != 3)) { status(n > 16u << 20 ? 0x99 : 0x81); break; }
		O[h].data = calloc(1, n);
		O[h].type = type; O[h].size = n;
		Z.r[0x0B] = (uint8_t)h;
		w32(7, 0); w32(3, n);
		status(ST_READY);
		break;
	}
	case 0xD0: {
		int h = Z.r[0x0B];
		if (!obj_ok(h) || O[h].type != 3) { status(0x8A); break; }
		if (MD.h || O[h].size < 64 || memcmp(O[h].data, "\177ELF", 4) || !memmem(O[h].data, O[h].size, "SMBABI02", 8)) { status(0x82); break; }
		O[h].type = 4;                               /* a library: its bytes are gone */
		MD.h = h;
		Z.joined = 0;
		status(ST_READY);
		break;
	}
	case 0x28: {
		int k = Z.r[2];
		if (!k || k > 32) { status(0x83); break; }
		struct sockaddr_un a = { .sun_family = AF_UNIX };
		snprintf(a.sun_path, sizeof a.sun_path, "%s", MD.path ? MD.path : "");
		md_close();
		MD.sock = MD.h ? socket(AF_UNIX, SOCK_STREAM, 0) : -1;
		if (MD.sock >= 0 && connect(MD.sock, (struct sockaddr *)&a, sizeof a)) md_close();
		md_send(Z.r + 3, (uint32_t)k);
		status(MD.sock >= 0 ? ST_READY : 0x82);
		break;
	}
	case 0x29: md_send("", 0); status(ST_READY); break;
	case 0x12C:                                          /* the answer in: its program goes on */
		if (MD.pending) {
			uint8_t b[1 + 16384];
			b[0] = Z.r[2];
			memcpy(b + 1, Z.data, (size_t)Z.dsize);
			MD.n = 0; MD.pending = 0;
			md_send(b, 1 + (uint32_t)Z.dsize);
		}
		status(ST_READY);
		break;
	case 0xE3: {
		int h = Z.r[0x0B];
		if (!obj_ok(h)) { status(0x87); break; }
		if (T.h == h && T.playing) {                 /* as the firmware: a playing module stays (OBJ_NOT_DELETED) */
			if (Z.log) fprintf(Z.log, "zifi: DELETE of a playing module refused\n"), fflush(Z.log);
			status(0x9B); break;
		}
		if (T.h == h) memset(&T, 0, sizeof T);
		if (MD.h == h) {
			md_poll();
			if (MD.sock >= 0) {
				if (Z.log) fprintf(Z.log, "zifi: DELETE_OBJECT of a running module\n"), fflush(Z.log);
				status(0x9B);
				break;
			}
			MD.h = 0;
		}
		free(O[h].data); O[h].data = 0; O[h].type = 0;
		status(ST_READY);
		break;
	}
	case 0xA0: {
		int h = Z.r[0x0B];
		if (!obj_ok(h) || (O[h].type != 5 && O[h].type != 10 && O[h].type != 12)) { status(0x87); break; }
		struct obj *o = &O[h];
		if (o->type == 5 && (o->size < 17 || memcmp(o->data, "Extended Module: ", 17))) { status(0x90); break; }
		if (o->type == 12 && (o->size < 48 || memcmp(o->data + 44, "SCRM", 4))) { status(0x97); break; }
		if (o->type == 10 && o->size < 1084) { status(0x95); break; }
		o->type = o->type == 5 ? 9 : o->type == 10 ? 11 : 13;   /* XMC / MDC / S3C */
		status(ST_READY);
		break;
	}
	case 0xA1: case 0xA6: case 0xA8: {
		int h = Z.r[0x0B];
		if (!obj_ok(h) || (O[h].type != 9 && O[h].type != 11 && O[h].type != 13)) { status(0x88); break; }
		if (c == 0xA6) T.max_loops = Z.r[0x3A];
		if (c == 0xA1) { if (T.h != h) { int m = T.max_loops; memset(&T, 0, sizeof T); T.max_loops = m; T.h = h; } T.playing = 1; }
		if (c == 0xA8) {
			Z.r[0x28] = T.h == h && T.playing ? 0x21 : 0x20;
			Z.r[0x29] = T.h == h;
			Z.r[0x2A] = Z.r[0x2B] = Z.r[0x2C] = 0;
			Z.r[0x2D] = (uint8_t)T.samples; Z.r[0x2E] = (uint8_t)(T.samples >> 8); Z.r[0x2F] = (uint8_t)(T.samples >> 16); Z.r[0x30] = (uint8_t)(T.samples >> 24);
			Z.r[0x31] = 125; Z.r[0x32] = 0; Z.r[0x33] = 6; Z.r[0x34] = 0;
			Z.r[0x35] = (uint8_t)T.loops;
			Z.r[0x36] = (uint8_t)T_TOTAL; Z.r[0x37] = (uint8_t)(T_TOTAL >> 8); Z.r[0x38] = (uint8_t)(T_TOTAL >> 16); Z.r[0x39] = 0;
		}
		status(ST_READY);
		break;
	}
	case 0xA2: T.playing = 0; status(ST_READY); break;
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
	ah_poll(now);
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
		if (Z.data_cmd == 0x12 || Z.data_cmd == 0x26 || Z.data_cmd == 0xE2 || Z.data_cmd == 0x2B) later(0x100, 3000), status(ST_S2M);
	} else if (Z.code == 0x07 && Z.n >= 1 && Z.r[1] == ST_M2S && Z.data_cmd == 0x18 && Z.dpos == Z.dlen) {   /* all of it, padded to 4 (the DMA) */
		int k = Z.dsize < 1023 ? Z.dsize : 1023;
		memcpy(Z.url, Z.data, k);
		Z.url[k] = 0;
		if (Z.log) fprintf(Z.log, "ZIFI URL %s\n", Z.url), fflush(Z.log);
		later(0x100, 3000);                                  /* cb_cmd7: BUSY at once, READY when processed */
	} else if (Z.code == 0x07 && Z.n >= 1 && Z.r[1] == ST_M2S && Z.data_cmd == 0x91 && Z.dpos == Z.dlen) {   /* a PUSH */
		int k = Z.dsize;
		if (A.over) { int d = A.over < k ? A.over : k; A.over -= d; memmove(Z.data, Z.data + d, k - d); k -= d; }   /* to a frame */
		for (int i = 0; i < k; i++) A.in[(A.head + i) % AIN] = Z.data[i];
		A.head += k;
		A.in_count += Z.dsize;
		later(0x191, 1000);
	} else if (Z.code == 0x07 && Z.n >= 1 && Z.r[1] == ST_M2S && Z.data_cmd == 0x2C) {   /* О70: SUBMIT_RESULT */
		if (Z.dpos == Z.dlen) later(0x12C, 1000);
		else if (Z.log) fprintf(Z.log, "zifi: SUBMIT_RESULT of %d bytes, %d came\n", Z.dlen, Z.dpos), fflush(Z.log);
	} else if (Z.code == 0x07 && Z.n >= 1 && Z.r[1] == ST_M2S && Z.data_cmd == 0xE1 && Z.dpos == Z.dlen) {   /* WRITE_OBJECT */
		int h = Z.r[0x0B];
		if (obj_ok(h)) memcpy(O[h].data + r32(7), Z.data, Z.dsize);
		later(0x100, 3000);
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
