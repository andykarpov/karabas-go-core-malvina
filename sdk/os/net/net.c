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
 * with a Content-Length, fewer bytes = MV_ECONNRESET.
 *
 * Н2.2 (user 2026-12-13, OS-API correction 79): the ZiFi32's sound (its firmware's doc/esp32-audio.md): mv_net_play
 * is a socket of type MV_NET_PLAY, one at a time. A file the program writes goes to the module in pieces (AUDIO_PUSH:
 * not over FREE, padded to 4; a refused one = FREE read again); a tracker module is written into an object
 * (MAKE_OBJECT, WRITE_OBJECT in multiples of 4, TRACK_INIT, TRACK_SET_PARAMS: one pass, TRACK_PLAY); the radio and a
 * file of a URL are the module's (SET_URL, AUDIO_URL / AUDIO_URL_FILE). The state, the spectrum and the radio's texts
 * are read here (every 100 ms, every 20 ms while asked, at a new META_SEQ) and given from that copy. The sound and a
 * fetch's reads take turns (the firmware takes one command at a time: a STREAM_READ that waits holds the pushes). At
 * the module found: the sound of a run before is stopped, then the mixing of SND E0300E on once its frames come.
 *
 * Н3.1: while the sound is open, an http(s) fetch goes by the firmware's asynchronous HTTP (doc/http-async.md; asked
 * once by HTTP_ASYNC_INFO 33): HTTP_ASYNC_START 30, POLL 31 every 100 ms, the body an object read by READ_OBJECT E2
 * into the ring, then DELETE_OBJECT E3 (a fetch closed before: CANCEL 32 / the object deleted). Over 2 MiB (B4), no
 * memory (A0): by the stream after all. Without the sound, gopher, an older firmware: by the stream. */
#include "exec.h"
#include "dos.h"
#include "net.h"
#include "../kernel/kernel.h"
#include "../exec/sock.h"
#include <string.h>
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
enum { Z_NONE, Z_CHECK, Z_VER, Z_NAME, Z_PWD, Z_CONN, Z_IP, Z_DISC, Z_SCAN, Z_URL, Z_START, Z_READ, Z_CLOSE, Z_IDLE,
       /* Н2.2: the sound */
       Z_PSTART, Z_PURL, Z_PRADIO, Z_PPUSH, Z_PEND, Z_PMAKE, Z_PWOBJ, Z_PINIT, Z_PPARAMS, Z_PPLAY,
       Z_PSTATE, Z_PINFO, Z_PVIS, Z_PMETA, Z_PCTL, Z_PQUIET1, Z_PQUIET2, Z_PCLOSE,
       /* Н3.1: a fetch by the asynchronous HTTP */
       Z_AINFO, Z_ASTART, Z_APOLL, Z_ACANCEL, Z_AREAD, Z_ADEL,
       /* О70: a program's module */
       Z_MSWEEP, Z_MMAKE, Z_MWRITE, Z_MLOAD, Z_MSTATE, Z_MCONN, Z_MIP, Z_MSTART, Z_MALIVE, Z_MSTOP, Z_MDRAIN, Z_MDEL,
       Z_MPOLL, Z_MGET, Z_MPUT };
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
	/* Н3.1: the firmware's asynchronous HTTP (HTTP_ASYNC_INFO 33 answered): a fetch while the sound is open */
	uint8_t ainfo, async;           /* asked; it has it */
	uint8_t arun, acancel;          /* a download running at the module; CANCEL sent */
	uint8_t ahave, aobj;            /* its object at the module (read, then deleted) */
	uint8_t aforce;                 /* this fetch by the stream (the object failed: too big, no memory) */
	uint32_t asize, aoff, an;       /* the object's size, read so far, the piece in flight */
	uint64_t anext;                 /* POLL then */
	uint8_t buf[2048];
	uint8_t scan[2400];             /* WSCAN: 64 networks at most (5 + 32 bytes each) */
} Z;

/* the ZiFi32's sound (Н2.2) */
#define P_STATE_US 100000               /* the state read again */
#define P_VIS_US 20000                  /* the spectrum: the firmware analyses every 20 ms */
#define P_PIECE 16384                   /* a PUSH / WRITE_OBJECT at most */
#define P_FIRST 16384                   /* the file's first piece: at least (or all of it) */
static struct {
	int8_t sock;                    /* the socket of mv_net_play (its mode, a module's size: k_sock), -1 none */
	uint8_t fmt;                    /* asked (mv_net_play writes it); a module's: found by its header */
	uint8_t started;                /* the module has it: AUDIO_START / AUDIO_URL done, a module's object made */
	uint8_t inited;                 /* a module: TRACK_INIT done (TRACK_STOP at the close) */
	uint8_t handle;                 /* a module's object */
	uint8_t paused, played, end_sent, turn;
	uint8_t primed;                 /* the file: its first piece (from the start, after a seek) went */
	uint8_t quiet;                  /* the sound of a run before stopped (at the module found) */
	uint8_t meta_want, meta_which;  /* bits: the station / the title to read */
	uint8_t ctl_op, ctl_abandoned;  /* mv_net_play_ctl: the op, its state Q_*, its result */
	volatile uint8_t ctl_state;
	int32_t ctl_arg, ctl_result;
	uint32_t sent;                  /* a module: bytes in its object */
	uint32_t free;                  /* FREE of the firmware, as read last */
	uint32_t n;                     /* the piece in flight */
	uint64_t next_state, vis_until, next_vis;
	int vis_read;                           /* О15.8: the program read P.vis since the module's last answer */
	struct mv_net_play st;          /* mv_net_play_state */
	uint8_t vis[20];
	char meta[2][57];
	char url[1024];                 /* the radio's / the file's (mv_net_play writes it) */
} P;

/* О70: a module of a program in the ESP32 (OS-API 104): its ELF an object there, loaded (LOAD_ELF drops the Wi-Fi: joined
 * again), started with a word, asked every few ms for its requests (VFS_POLL / GET_REQUEST_DATA), which the program
 * answers (SUBMIT_RESULT). At the end SERVER_STOP, its last requests refused until it is idle, DELETE_OBJECT. The
 * socket's one buffer holds a request, then its answer (k_sock.mode: K_MQ_*) */
enum { M_OFF, M_WRITE, M_LOAD, M_STATE, M_CONN, M_IP, M_START, M_RUN, M_STOP, M_DRAIN, M_DEL };
#define M_HANDLES 32                    /* objects of the firmware at most: an orphan's handle is not known */
static struct {
	int8_t sock;                    /* the socket of mv_net_module, -1 none */
	uint8_t phase;                  /* M_* */
	uint8_t swept;                  /* no module of a run before is there (looked at when the ZiFi32 is found) */
	uint8_t orphan;                 /* the one being stopped is of a run before: every handle deleted */
	uint8_t have, handle;           /* its object */
	uint8_t tries;                  /* AP_CONNECT */
	uint8_t reask;                  /* M_DRAIN: a request may wait: refused */
	int32_t err;                    /* why it did not start */
	const uint8_t *elf;             /* the caller's, until it runs */
	uint32_t size, sent, n;
	uint64_t next, until, last, alive;
	char arg[33];
} M;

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
		if (s->state == K_SK_FREE || s->type >= MV_NET_FETCH) continue;   /* the ZiFi32's */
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
/* О70: the same by words from / to an even address (the high byte first on the wire): 16 KB in half the time */
static void z_rwords(uint8_t *b, uint32_t n)
{
	uint16_t *w = (uint16_t *)b;
	zcs(1); zx(0x04); zx(0xFF); zx(0xFF);
	for (uint32_t i = n >> 1; i; i--) { NET_SPI_DATA16 = 0xFFFF; *w++ = NET_SPI_DATA16; }
	if (n & 1) *(uint8_t *)w = zx(0xFF);
	zcs(0);
	z_end(0x08);
	Z.moved = 1;
}
static void z_wwords(const uint8_t *b, uint32_t n)
{
	const uint16_t *w = (const uint16_t *)b;
	zcs(1); zx(0x03); zx(0xFF); zx(0xFF);
	for (uint32_t i = n >> 1; i; i--) NET_SPI_DATA16 = *w++;
	if (n & 1) zx(*(const uint8_t *)w);
	for (uint32_t i = n; i & 3; i++) zx(0);
	(void)NET_SPI_DATA;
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

/* ---------------------------------------------------------------- the ZiFi32's sound (Н2.2) */
static struct k_sock *p_sock(void) { return P.sock >= 0 ? &__mv_socks[P.sock] : 0; }
static uint32_t le32(const uint8_t *b) { return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }
static void put32(uint8_t *b, uint32_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); b[2] = (uint8_t)(v >> 16); b[3] = (uint8_t)(v >> 24); }

/* WRITE_DATA of n bytes of the socket's out ring (not taken yet: p_take), padded to 4 (the DMA), W_END. Words through
 * SPI_DATA16 (the high byte first) where the ring is even, a byte through SPI_DATA at an odd start (the 68000 reads no
 * word there) and at the end */
static void z_wring(const struct k_sock *k, uint32_t n)
{
	const uint8_t *o = k->buf + K_SOCK_RING;   /* its out ring: K_PLAY_RING */
	uint32_t h = k->out_head, left = n, pad = ((n + 3) & ~3u) - n;
	zcs(1); zx(0x03); zx(0xFF); zx(0xFF);
	while (left) {
		uint32_t run = K_PLAY_RING - h < left ? K_PLAY_RING - h : left;   /* to the ring's end */
		const uint8_t *p = o + h;
		left -= run;
		h = (h + run) & (K_PLAY_RING - 1);
		if ((uint32_t)p & 1) { NET_SPI_DATA = *p++; run--; }
		const uint16_t *w = (const uint16_t *)p;
		for (uint32_t i = run >> 1; i; i--) NET_SPI_DATA16 = *w++;
		if (run & 1) NET_SPI_DATA = *(const uint8_t *)w;
	}
	while (pad--) NET_SPI_DATA = 0;
	(void)NET_SPI_DATA;
	zcs(0);
	z_end(0x07);
	Z.moved = 1;
}

static void p_take(struct k_sock *k, uint32_t n)   /* the piece is at the module: its bytes leave the ring */
{
	mv_forbid();
	if (n > k->out_len) n = k->out_len;
	k->out_head = (uint16_t)((k->out_head + n) & (K_PLAY_RING - 1));
	k->out_len = (uint16_t)(k->out_len - n);
	__mv_sock_wake(k);
	mv_permit();
}

static void p_down(int32_t err)         /* the play failed: its writes and its state tell */
{
	struct k_sock *k = p_sock();
	mv_forbid();
	if (k && k->state != K_SK_DOWN && k->state != K_SK_FREE) sock_set(k, K_SK_DOWN, (int16_t)err);
	if (P.st.state != MV_PLAY_S_ENDED) { P.st.state = MV_PLAY_S_ERROR; P.st.error = (int16_t)err; }
	mv_permit();
}

static void p_open(void)                /* started: mv_net_play returns */
{
	struct k_sock *k = p_sock();
	mv_forbid();
	if (k && k->state == K_SK_CONNECTING) sock_set(k, K_SK_OPEN, 0);
	mv_permit();
}

static void p_ctl_done(int32_t r)
{
	mv_forbid();
	P.ctl_result = r;
	P.ctl_state = P.ctl_abandoned ? Q_FREE : Q_DONE;
	P.ctl_abandoned = 0;
	struct k_sock *k = p_sock();
	if (k) __mv_sock_wake(k);
	mv_permit();
}

static void p_lost(int32_t err)         /* the module restarted / is gone: its stream and objects with it */
{
	P.quiet = 0;
	if (P.sock < 0) return;
	P.started = P.inited = 0;
	p_down(err);
}

static int32_t p_err(uint8_t e) { return e == 0xC0 ? MV_ENOEXEC : e == 0xC2 ? MV_EHOSTUNREACH : MV_EIO; }   /* AUDIO_ERROR */

static void p_state_regs(void)          /* the AUDIO state registers 10..38 (GET_STATE, PUSH, a refused PUSH, START) */
{
	uint8_t b[41];
	z_regs(0x10, b, sizeof b);
	struct mv_net_play t = { sizeof t };
	t.state = b[0]; t.fmt = b[1]; t.channels = b[2]; t.flags = b[3];
	P.free = le32(b + 4);
	t.rate = le32(b + 8); t.played = le32(b + 12); t.total = le32(b + 16); t.buffered = le32(b + 20);
	t.underruns = (uint16_t)(b[24] | b[25] << 8);
	t.bits = b[27];
	t.bitrate = le32(b + 28);
	t.meta_seq = b[32];
	if (t.flags & MV_PLAY_F_FILE) { t.length = le32(b + 33); t.pos = le32(b + 37); }
	if (t.state == MV_PLAY_S_ERROR) t.error = (int16_t)p_err(b[26]);
	if (t.meta_seq != P.st.meta_seq && (t.flags & (MV_PLAY_F_URL | MV_PLAY_F_FILE)) == MV_PLAY_F_URL) P.meta_want = 3;
	mv_forbid();
	P.st = t;
	mv_permit();
	if (t.state == MV_PLAY_S_ERROR) p_down(t.error);
}

static void p_info_regs(void)           /* a module: TRACK_GET_INFO 28..3A */
{
	uint8_t b[19];
	z_regs(0x28, b, sizeof b);
	int playing = b[0] == 0x21;
	if (playing) P.played = 1;
	struct mv_net_play t = P.st;
	t.played = le32(b + 5);
	t.total = le32(b + 14);
	t.rate = 44100;
	t.channels = 2;
	t.flags = P.paused ? MV_PLAY_F_PAUSED : 0;
	t.state = !playing && !P.paused && (P.played || b[13]) ? MV_PLAY_S_ENDED : MV_PLAY_S_PLAY;
	mv_forbid();
	P.st = t;
	mv_permit();
}

static uint8_t p_sniff(const struct k_sock *k)  /* a module's format by its header (XM, S3M, else MOD) */
{
	static const char xm[] = "Extended Module: ";
	const uint8_t *o = k->buf + K_SOCK_RING;
	uint32_t h = k->out_head, n = k->out_len, i;
	for (i = 0; i < 17 && i < n && o[(h + i) & (K_PLAY_RING - 1)] == (uint8_t)xm[i]; i++) ;
	if (i == 17) return MV_PLAY_XM;
	if (n >= 48) {
		static const char scrm[] = "SCRM";
		for (i = 0; i < 4 && o[(h + 44 + i) & (K_PLAY_RING - 1)] == (uint8_t)scrm[i]; i++) ;
		if (i == 4) return MV_PLAY_S3M;
	}
	return MV_PLAY_MOD;
}

static void p_handle_cmd(uint8_t op, uint8_t cmd, uint32_t limit)   /* OBJ_HANDLE at 0B */
{
	uint8_t a[10] = { 0 };
	a[9] = P.handle;
	z_cmd(op, cmd, a, sizeof a, limit);
}

/* the file / the module: the next piece, END, the module's start (1: a command sent) */
static int p_data(struct k_sock *k)
{
	mv_forbid();
	uint32_t len = k->out_len, size = k->total;
	uint8_t st = k->state, fin = k->fin, mode = k->mode;
	mv_permit();
	if (st != K_SK_OPEN) return 0;
	if (mode == MV_PLAY_STREAM && P.started) {
		if (len && P.free && (P.primed || len >= P_FIRST || fin)) {   /* the first piece whole: no gap at once */
			uint32_t n = len < P.free ? len : P.free;
			P.n = n < P_PIECE ? n : P_PIECE;
			z_size(Z_PPUSH, 0x91, P.n, 5000000);
			return 1;
		}
		if (fin && !len && !P.end_sent) { z_cmd(Z_PEND, 0x92, 0, 0, 2000000); return 1; }
		return 0;
	}
	if (mode != MV_PLAY_MODULE) return 0;
	if (!P.started) {                               /* the object, once its header is here */
		if (len < (size < 48 ? size : 48)) return 0;
		if (!P.fmt) P.fmt = p_sniff(k);
		uint8_t a[5] = { P.fmt == MV_PLAY_XM ? 5 : P.fmt == MV_PLAY_S3M ? 12 : 10 };   /* OBJ_TYPE_XM / S3M / MOD */
		put32(a + 1, (size + 3) & ~3u);
		mv_forbid();
		P.st.fmt = P.fmt;
		mv_permit();
		z_cmd(Z_PMAKE, 0xE0, a, sizeof a, 5000000);
		return 1;
	}
	if (P.sent < size && len) {
		uint32_t n = size - P.sent;
		if (n > len) n = len;
		if (n > P_PIECE) n = P_PIECE;
		if (P.sent + n < size) n &= ~3u;            /* the DMA: whole words; the last piece padded */
		if (n) {
			uint8_t a[10] = { 0 };
			put32(a + 1, (n + 3) & ~3u);
			put32(a + 5, P.sent);
			a[9] = P.handle;
			P.n = n;
			z_cmd(Z_PWOBJ, 0xE1, a, sizeof a, 5000000);
			return 1;
		}
	}
	if (P.sent == size && !P.inited) { p_handle_cmd(Z_PINIT, 0xA0, 30000000); return 1; }   /* an XM is parsed: seconds */
	return 0;
}

/* the state, the spectrum, the radio's texts (1: a command sent) */
static int p_poll(const struct k_sock *k, uint64_t now)
{
	if (P.meta_want) {
		P.meta_which = P.meta_want & 1 ? 0 : 1;
		z_cmd(Z_PMETA, 0x99, &P.meta_which, 1, 2000000);
		return 1;
	}
	if (now < P.vis_until && now >= P.next_vis) { P.next_vis = now + P_VIS_US; z_cmd(Z_PVIS, 0x9B, 0, 0, 2000000); return 1; }
	if (now < P.next_state || k->state != K_SK_OPEN) return 0;
	if (k->mode == MV_PLAY_MODULE ? !P.inited : !P.started) return 0;
	P.next_state = now + P_STATE_US;
	if (k->mode == MV_PLAY_MODULE) p_handle_cmd(Z_PINFO, 0xA8, 2000000);
	else z_cmd(Z_PSTATE, 0x97, 0, 0, 2000000);
	return 1;
}

/* mv_net_play_ctl's command (1: sent) */
static int p_ctl(struct k_sock *k)
{
	mv_forbid();
	P.ctl_state = Q_RUNNING;
	uint8_t st = k ? k->state : K_SK_FREE;
	int32_t e = k ? k->err : MV_EBADF;
	mv_permit();
	if (st != K_SK_OPEN) { p_ctl_done(e ? e : MV_EIO); return 0; }
	uint8_t a[9] = { (uint8_t)P.ctl_arg };
	switch (P.ctl_op) {
	case MV_PLAY_PAUSE:
		if (k->mode != MV_PLAY_MODULE) { z_cmd(Z_PCTL, 0x94, a, 1, 2000000); return 1; }
		if (!P.inited) { P.paused = (uint8_t)P.ctl_arg; p_ctl_done(0); return 0; }   /* at its TRACK_PLAY */
		if (P.ctl_arg) z_cmd(Z_PCTL, 0xA2, 0, 0, 2000000);
		else p_handle_cmd(Z_PCTL, 0xA1, 2000000);
		return 1;
	case MV_PLAY_VOLUME: z_cmd(Z_PCTL, 0x95, a, 1, 2000000); return 1;
	case MV_PLAY_SEEK:
		if (k->mode == MV_PLAY_STREAM) {                /* what was written before: not played */
			mv_forbid();
			k->out_head = (uint16_t)((k->out_head + k->out_len) & (K_PLAY_RING - 1));
			k->out_len = 0;
			__mv_sock_wake(k);
			mv_permit();
		}
		a[0] = 0;
		put32(a + 5, (uint32_t)P.ctl_arg);
		z_cmd(Z_PCTL, 0x93, a, 9, 5000000);
		return 1;
	}
	p_ctl_done(MV_EINVAL);
	return 0;
}

static void p_ctl_answer(uint8_t s)
{
	struct k_sock *k = p_sock();
	int32_t r = s == 0x01 ? 0 : P.ctl_op == MV_PLAY_SEEK && s == 0x82 ? MV_ESPIPE : z_err(s);
	if (!r && P.ctl_op == MV_PLAY_PAUSE) {
		P.paused = (uint8_t)P.ctl_arg;
		if (k && k->mode != MV_PLAY_MODULE) p_state_regs();   /* AUDIO_PAUSE wrote the state */
		else {
			mv_forbid();
			P.st.flags = (uint8_t)((P.st.flags & ~MV_PLAY_F_PAUSED) | (P.paused ? MV_PLAY_F_PAUSED : 0));
			mv_permit();
		}
	}
	if (!r && P.ctl_op == MV_PLAY_SEEK) {
		if (k && k->mode == MV_PLAY_STREAM) {            /* the firmware forgets END at a FLUSH */
			mv_forbid();
			k->fin = 0;
			mv_permit();
			P.end_sent = 0;
			P.primed = 0;
		}
		p_state_regs();
	}
	P.next_state = 0;
	p_ctl_done(r);
}

static void z_unjoined(void);

/* ---------------------------------------------------------------- О70: a program's module */
static struct k_sock *m_sock(void) { return M.sock >= 0 ? &__mv_socks[M.sock] : 0; }

static void m_end(int32_t err)          /* nothing of it at the ESP32: its socket ends (closed: freed) */
{
	struct k_sock *k = m_sock();
	mv_forbid();
	if (k && k->state != K_SK_FREE) {
		if (k->state != K_SK_DOWN) sock_set(k, K_SK_DOWN, (int16_t)err);
		if (k->gone) __mv_sock_free(k);
	}
	M.sock = -1;
	M.phase = M_OFF;
	M.have = M.orphan = 0;
	mv_permit();
}

static void m_fail(int32_t err)         /* it does not start: its object deleted first */
{
	M.err = err;
	if (M.phase >= M_LOAD && M.phase <= M_START) z_unjoined();   /* D0 left the network: joined again */
	if (M.have) { M.phase = M_DEL; M.sent = 0; }
	else m_end(err);
}

static void m_lost(int32_t err)         /* the ESP32 restarted / is gone, its objects with it */
{
	M.swept = 0;
	if (M.phase != M_OFF) m_end(err);
}

static void m_answer(uint8_t status, uint32_t n)
{
	uint8_t a[5] = { status };
	put32(a + 1, n);
	M.n = n;
	z_cmd(Z_MPUT, 0x2C, a, sizeof a, 5000000);
}

static void m_handle_cmd(uint8_t op, uint8_t cmd, uint32_t limit)   /* OBJ_HANDLE at 0B */
{
	uint8_t a[10] = { 0 };
	a[9] = M.handle;
	z_cmd(op, cmd, a, sizeof a, limit);
}

/* its next step (1: a command sent, or nothing else may be sent now) */
static int m_schedule(uint64_t now)
{
	struct k_sock *k = m_sock();
	int gone = k && k->gone;
	if (M.phase == M_OFF) {
		uint32_t i;
		mv_forbid();
		for (i = 0; i < K_NSOCK; i++) {
			struct k_sock *o = &__mv_socks[i];
			if (o->type != MV_NET_MODULE || o->state == K_SK_FREE) continue;
			if (o->gone) __mv_sock_free(o);
			else if (o->state == K_SK_CONNECTING && Z.joined && !Z.adopt) break;   /* not joined yet: later */
		}
		mv_permit();
		if (i == K_NSOCK) return 0;
		M.sock = (int8_t)i;
		M.have = M.sent = M.tries = 0;
		uint8_t a[5] = { 3 };                           /* OBJ_TYPE_ELF */
		put32(a + 1, M.size);
		M.phase = M_WRITE;
		z_cmd(Z_MMAKE, 0xE0, a, sizeof a, 5000000);
		return 1;
	}
	if (gone && M.phase < M_RUN) m_fail(0);                 /* closed while it was being loaded */
	switch (M.phase) {
	case M_OFF: return 0;                                   /* m_fail: there was no object */
	case M_WRITE: {
		uint8_t a[10] = { 0 };
		M.n = M.size - M.sent < P_PIECE ? M.size - M.sent : P_PIECE;
		put32(a + 1, M.n);
		put32(a + 5, M.sent);
		a[9] = M.handle;
		z_cmd(Z_MWRITE, 0xE1, a, sizeof a, 5000000);
		return 1;
	}
	case M_LOAD: m_handle_cmd(Z_MLOAD, 0xD0, 60000000); return 1;   /* D0: the Wi-Fi stays (D1's EXCLUSIVE parks it) */
	case M_STATE: z_cmd(Z_MSTATE, 0x2E, 0, 0, 2000000); return 1;
	case M_CONN:
		if (now >= M.next) z_cmd(Z_MCONN, 0x16, 0, 0, 35000000);
		return 1;
	case M_IP:
		if (now >= M.next) z_cmd(Z_MIP, 0x19, 0, 0, 2000000);
		return 1;
	case M_START: z_str(Z_MSTART, 0x28, M.arg); return 1;
	case M_RUN:
		if (gone) {
			if (k->mode != K_MQ_NONE) { k->mode = K_MQ_NONE; k->in_len = 0; m_answer(1, 0); return 1; }
			M.phase = M_STOP;
			return m_schedule(now);
		}
		if (k->mode == K_MQ_REPLY) { M.last = now; m_answer((uint8_t)k->port, k->out_len); return 1; }
		if (k->mode != K_MQ_NONE || now < M.next) return 0;
		if (now - M.alive > 1000000) { M.alive = now; z_cmd(Z_MALIVE, 0x2E, 0, 0, 2000000); return 1; }
		M.next = now + (now - M.last < 300000 ? 1000 : 10000);
		z_cmd(Z_MPOLL, 0x2A, 0, 0, 2000000);
		return 1;
	case M_STOP: M.until = now + 30000000; z_cmd(Z_MSTOP, 0x29, 0, 0, 5000000); return 1;
	case M_DRAIN:                                           /* until it is idle: what it still asks is refused */
		if (M.reask) { M.reask = 0; z_cmd(Z_MPOLL, 0x2A, 0, 0, 2000000); return 1; }
		if (now < M.next) return 1;
		M.next = now + 10000;
		z_cmd(Z_MDRAIN, 0x2E, 0, 0, 2000000);
		return 1;
	case M_DEL:
		if (M.orphan) M.handle = (uint8_t)M.sent++;
		m_handle_cmd(Z_MDEL, 0xE3, 5000000);
		return 1;
	}
	return 0;
}

static void m_done(uint8_t op, uint8_t s)      /* the answer to one of its commands */
{
	int ok = s == 0x01;
	struct k_sock *k = m_sock();
	uint64_t now = mv_time_us();
	switch (op) {
	case Z_MSWEEP:                                          /* an older firmware (80): none */
		M.swept = 1;
		if (ok && (z_r32(3) & 1)) { M.orphan = M.have = 1; M.sent = 0; M.err = 0; M.phase = M_STOP; }
		break;
	case Z_MMAKE:
		if (!ok) { m_end(z_err(s)); break; }
		z_regs(0x0B, &M.handle, 1);
		M.have = 1;
		break;
	case Z_MWRITE:
		if (!ok) { m_fail(z_err(s)); break; }
		M.sent += M.n;
		if (M.sent >= M.size) M.phase = M_LOAD;
		break;
	case Z_MLOAD:
		if (!ok) { m_fail(s == 0x99 ? MV_ENOMEM : MV_ENOEXEC); break; }
		M.phase = M_STATE;
		break;
	case Z_MSTATE:                                          /* bit 0: the firmware took it as its module */
		if (!ok || !(z_r32(3) & 1)) { m_fail(MV_ENOEXEC); break; }
		M.phase = M_CONN;
		M.next = 0;
		break;
	case Z_MCONN:
		if (ok) { M.phase = M_IP; M.next = 0; M.until = now + 20000000; }
		else if (++M.tries >= 5) { z_unjoined(); m_fail(MV_ENETDOWN); }
		else M.next = now + 1000000;
		break;
	case Z_MIP: {
		uint8_t a[4];
		z_regs(0x30, a, 4);
		uint32_t ip = (uint32_t)a[0] << 24 | (uint32_t)a[1] << 16 | (uint32_t)a[2] << 8 | a[3];
		if (ok && ip) { Z.ip = ip; Z.joined = 1; M.phase = M_START; }
		else if (now > M.until) { z_unjoined(); m_fail(MV_ENETDOWN); }
		else M.next = now + 200000;
		break;
	}
	case Z_MSTART:
		if (!ok) { m_fail(MV_ENOEXEC); break; }
		M.phase = M_RUN;
		M.next = 0;
		M.last = M.alive = now;
		M.elf = 0;
		mv_forbid();
		if (k && k->state == K_SK_CONNECTING) sock_set(k, K_SK_OPEN, 0);
		mv_permit();
		break;
	case Z_MALIVE:                                          /* bit 1: it runs */
		if (ok && !(z_r32(3) & 2)) { M.err = 0; M.phase = M_DEL; }
		break;
	case Z_MPOLL: {
		uint8_t v[5];
		z_regs(0x02, v, 5);
		if (!ok || !v[0]) break;
		uint32_t n = le32(v + 1);
		M.last = now;
		if (M.phase != M_RUN || !n || n > MV_NET_MODULE_REQ || !k || k->gone) { M.reask = 1; m_answer(1, 0); break; }
		M.n = 0;
		z_cmd(Z_MGET, 0x2B, 0, 0, 5000000);
		break;
	}
	case Z_MGET:                                            /* no data: it has given up meanwhile */
		if (!ok || !M.n || !k) break;
		{
			uint8_t v;
			z_regs(0x36, &v, 1);                    /* VFS_OP: the request's number */
			mv_forbid();
			k->buf[0] = v;
			k->in_len = (uint16_t)M.n;
			k->mode = K_MQ_HERE;
			__mv_sock_wake(k);
			mv_permit();
		}
		break;
	case Z_MPUT:
		M.next = 0;                                     /* the next request comes at once, most likely */
		if (M.phase == M_RUN && k && k->mode == K_MQ_REPLY) k->mode = K_MQ_NONE;
		break;
	case Z_MSTOP: M.phase = M_DRAIN; M.next = 0; M.reask = 1; break;
	case Z_MDRAIN:
		if (!ok || !(z_r32(3) & 2) || now > M.until) M.phase = M_DEL;
		else M.reask = 1;
		break;
	case Z_MDEL:
		if (M.orphan && M.sent < M_HANDLES) break;
		if (!ok && !M.orphan) M.swept = 0;              /* it stays (still at work): looked at again */
		m_end(M.err);
		break;
	}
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
	Z.arun = Z.acancel = Z.ahave = 0;      /* Н3.1: a restart loses the module's objects */
}

static void z_unjoined(void) { Z.joined = 0; Z.ip = 0; Z.ip_until = 0; Z.next_join = mv_time_us(); }

static void z_restarted(void)           /* STATUS 7E: the Wi-Fi and the stream are gone (the network kept: joined again) */
{
	z_unjoined();
	Z.tried_saved = 0;
	Z.op = Z_NONE;
	z_lost(MV_ECONNRESET);
	p_lost(MV_ECONNRESET);
	m_lost(MV_ECONNRESET);
	if (Z.req) { req_end(Z.req, MV_EIO); Z.req = 0; }
}

static void z_gone(void)                /* no answer: no module */
{
	Z.present = 0;
	z_unjoined();
	Z.op = Z_NONE;
	z_lost(MV_ECONNRESET);
	p_lost(MV_ENODEV);
	m_lost(MV_ENODEV);
	SND_ESP = 0;                            /* its inputs: not mixed */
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
	if (op == Z_START || op == Z_URL || op == Z_ASTART || op == Z_APOLL) { mv_forbid(); if (k && k->state == K_SK_CONNECTING) sock_set(k, K_SK_DOWN, MV_ETIMEDOUT); mv_permit(); }
	if (op == Z_READ || op == Z_START || op == Z_CLOSE || (op >= Z_ASTART && op <= Z_ADEL)) z_lost(MV_ETIMEDOUT);
	if (op == Z_NAME || op == Z_PWD || op == Z_CONN || op == Z_IP) z_join_failed(MV_ETIMEDOUT);
	if (op == Z_PCTL) p_ctl_done(MV_ETIMEDOUT);
	else if (op >= Z_PSTART && op <= Z_PPLAY) p_down(MV_ETIMEDOUT);
	if (op == Z_MSWEEP) M.swept = 1;
	else if (op >= Z_MMAKE && op <= Z_MSTART) m_fail(MV_ETIMEDOUT);
	else if (op == Z_MSTOP || op == Z_MDRAIN) M.phase = M_DEL;
	else if (op == Z_MDEL) { M.swept = 0; m_end(MV_ETIMEDOUT); }
	else if (op == Z_MPUT || op == Z_MGET) { struct k_sock *mk = m_sock(); if (mk && M.phase == M_RUN) mk->mode = K_MQ_NONE; }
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
	if (s == 0x03) {                                         /* DATA_M2S: a URL, a piece of the sound */
		struct k_sock *pk = p_sock();
		if (op == Z_URL) z_wdata((const uint8_t *)Z.url, slen(Z.url));
		else if (op == Z_PURL) z_wdata((const uint8_t *)P.url, slen(P.url));
		else if ((op == Z_PPUSH || op == Z_PWOBJ) && pk) z_wring(pk, P.n);
		else if (op == Z_MWRITE && M.elf) z_wwords(M.elf + M.sent, M.n);
		else if (op == Z_MPUT) {                             /* no bytes: a word all the same (the firmware waits for its DMA) */
			struct k_sock *mk = m_sock();
			if (M.n && mk && mk->buf) z_wwords(mk->buf, M.n);
			else z_wdata((const uint8_t *)"\0\0\0", 4);
		}
		else z_wdata(Z.buf, 0);
		return;
	}
	if (s == 0x04) {                                         /* DATA_S2M: all of it is read */
		uint32_t n = z_r32(3);
		if (op == Z_READ || op == Z_AREAD) {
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
		} else if (op == Z_MGET) {
			struct k_sock *mk = m_sock();
			M.n = mk && mk->buf && n <= K_MOD_BUF ? n : 0;
			if (M.n) z_rwords(mk->buf, n);
			else z_rdata(Z.buf, n, 0);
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
		Z.ainfo = Z.async = 0;                               /* Н3.1: its firmware asked again */
		break;
	case Z_AINFO: {                                          /* Н3.1: 02 = the protocol's version (1) */
		uint8_t v;
		z_regs(0x02, &v, 1);
		Z.async = ok && v >= 1;
		break;
	}
	case Z_ASTART:
		mv_forbid();
		if (ok) { Z.arun = 1; Z.acancel = 0; Z.anext = mv_time_us() + 100000; }
		else if (k && k->state == K_SK_CONNECTING) Z.aforce = 1;   /* by the stream then */
		mv_permit();
		break;
	case Z_APOLL: {                                          /* 02: 0 none, 1 running, 2 an object (0B, 03), 3 an error (0C) */
		uint8_t v[11];
		z_regs(0x02, v, 11);
		uint32_t size = (uint32_t)v[1] | (uint32_t)v[2] << 8 | (uint32_t)v[3] << 16 | (uint32_t)v[4] << 24;
		mv_forbid();
		int want = k && !k->gone && k->state == K_SK_CONNECTING && !Z.acancel;
		if (ok && v[0] == 1) Z.anext = mv_time_us() + 100000;
		else {
			Z.arun = 0;
			if (ok && v[0] == 2) {
				Z.ahave = 1; Z.aobj = v[9]; Z.asize = size; Z.aoff = 0;
				if (want) { k->total = size; k->got = 0; sock_set(k, K_SK_OPEN, 0); }
			} else if (want) {
				if (ok && v[0] == 3 && v[10] != 0xB4 && v[10] != 0xA0) sock_set(k, K_SK_DOWN, z_err(v[10]));
				else Z.aforce = 1;                           /* too big for an object, no memory, gone: by the stream */
			}
			Z.acancel = 0;
		}
		mv_permit();
		break;
	}
	case Z_ACANCEL: break;                                   /* POLL until it is free */
	case Z_AREAD:
		mv_forbid();
		if (!ok) { if (k && k->state == K_SK_OPEN) sock_set(k, K_SK_DOWN, z_err(s)); }
		else if ((Z.aoff += Z.an) >= Z.asize && k && k->state == K_SK_OPEN) sock_set(k, K_SK_DOWN, 0);   /* all of it */
		mv_permit();
		break;
	case Z_ADEL: break;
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
			Z.tried_saved = 0;                           /* it works: dropped, tried again */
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
		if (Z.async && !Z.aforce && P.sock >= 0 && Z.url[0] == 'h') {   /* Н3.1: the sound open: STREAM_READ would hold it */
			z_cmd(Z_ASTART, 0x30, 0, 0, 5000000);
			break;
		}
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
	/* Н2.2: the sound */
	case Z_PSTART:
	case Z_PRADIO:
		if (!ok) { p_down(z_err(s)); break; }
		P.started = 1;
		P.next_state = 0;
		p_state_regs();
		p_open();
		break;
	case Z_PURL:
		if (!ok) { p_down(z_err(s)); break; }
		{
			struct k_sock *pk = p_sock();
			uint8_t a[9] = { P.fmt };                    /* FORMAT; DATA_OFFSET 0: from the start */
			z_cmd(Z_PRADIO, pk && pk->mode == MV_PLAY_RADIO ? 0x98 : 0x9A, a, sizeof a, 5000000);
		}
		break;
	case Z_PPUSH: {
		struct k_sock *pk = p_sock();
		if (ok) { if (pk) p_take(pk, P.n); P.primed = 1; p_state_regs(); }
		else if (s == 0x82 || s == 0x84) { p_state_regs(); if (s == 0x82) P.free = 0; }   /* FREE again (the state poll) */
		else p_down(z_err(s));
		break;
	}
	case Z_PEND: P.end_sent = 1; break;
	case Z_PSTATE: if (ok) p_state_regs(); break;
	case Z_PINFO: if (ok) p_info_regs(); break;
	case Z_PVIS:
		if (ok) {
			uint8_t v[20];
			z_regs(0x10, v, sizeof v);
			mv_forbid();
			for (uint32_t i = 0; i < sizeof v; i++)   /* О15.8: the peaks since the program's last read (it may read every 40-100 ms) */
				P.vis[i] = P.vis_read || i >= 18 || v[i] > P.vis[i] ? v[i] : P.vis[i];   /* 16 bands, L, R; flags, seq as they are */
			P.vis_read = 0;
			mv_permit();
		}
		break;
	case Z_PMETA:
		if (ok) {
			uint8_t len;
			char m[57];
			z_regs(0x02, &len, 1);
			if (len > 56) len = 56;
			z_regs(0x03, (uint8_t *)m, len);
			mv_forbid();
			for (uint32_t i = 0; i < len; i++) P.meta[P.meta_which][i] = m[i];
			P.meta[P.meta_which][len] = 0;
			mv_permit();
		}
		P.meta_want &= (uint8_t)~(1u << P.meta_which);
		break;
	case Z_PMAKE:
		if (!ok) { p_down(z_err(s)); break; }
		z_regs(0x0B, &P.handle, 1);
		P.started = 1;
		P.sent = 0;
		break;
	case Z_PWOBJ: {
		struct k_sock *pk = p_sock();
		if (!ok) { p_down(z_err(s)); break; }
		if (pk) p_take(pk, P.n);
		P.sent += P.n;
		break;
	}
	case Z_PINIT:
		if (!ok) { p_down(MV_ENOEXEC); break; }      /* not a module the tracker takes */
		P.inited = 1;
		{
			uint8_t a[57] = { 0 };                      /* OBJ_HANDLE 0B, TRACK_MAX_LOOP_COUNT 3A = 1: one pass */
			a[0x0B - 2] = P.handle;
			a[0x3A - 2] = 1;
			z_cmd(Z_PPARAMS, 0xA6, a, sizeof a, 2000000);
		}
		break;
	case Z_PPARAMS:
		if (P.paused) { P.next_state = 0; break; }      /* paused before: TRACK_PLAY at the pause off */
		p_handle_cmd(Z_PPLAY, 0xA1, 2000000);
		break;
	case Z_PPLAY:
		if (!ok) { p_down(z_err(s)); break; }
		P.next_state = 0;                            /* PLAY, its length: TRACK_GET_INFO at once */
		break;
	case Z_PCTL: p_ctl_answer(s); break;
	default: if (op >= Z_MSWEEP) m_done(op, s); break;
	case Z_PQUIET1: z_cmd(Z_PQUIET2, 0xA2, 0, 0, 2000000); break;   /* TRACK_STOP */
	case Z_PQUIET2: P.quiet = 1; break;
	case Z_PCLOSE: break;
	}
}

static void p_reset(void)                /* a new play adopted */
{
	P.started = P.inited = P.paused = P.played = P.end_sent = P.primed = 0;
	P.meta_want = 0;
	P.sent = P.free = 0;
	P.next_state = P.vis_until = P.next_vis = 0;
	mv_forbid();
	P.ctl_state = Q_FREE;
	P.ctl_abandoned = 0;
	for (uint32_t i = 0; i < sizeof P.st; i++) ((uint8_t *)&P.st)[i] = 0;
	P.st.size = sizeof P.st;
	P.st.state = MV_PLAY_S_WAIT;
	for (uint32_t i = 0; i < sizeof P.vis; i++) P.vis[i] = 0;
	P.meta[0][0] = P.meta[1][0] = 0;
	mv_permit();
}

/* the sound's own work before the rest: a closed play stopped and freed, the sound of a run before stopped, a new
 * play started, a ctl (1: a command sent) */
static int p_schedule(void)
{
	struct k_sock *k = p_sock();
	mv_forbid();
	for (int i = 0; i < K_NSOCK; i++) {                 /* closed before the task took it */
		struct k_sock *o = &__mv_socks[i];
		if (o->type == MV_NET_PLAY && o->state != K_SK_FREE && o->gone && i != P.sock) __mv_sock_free(o);
	}
	int gone = k && k->gone;
	mv_permit();
	if (gone) {
		if (k->mode == MV_PLAY_MODULE) {
			if (P.inited) { P.inited = 0; z_cmd(Z_PCLOSE, 0xA2, 0, 0, 2000000); return 1; }      /* TRACK_STOP */
			if (P.started) { P.started = 0; p_handle_cmd(Z_PCLOSE, 0xE3, 2000000); return 1; }   /* DELETE_OBJECT */
		} else if (P.started) { P.started = 0; z_cmd(Z_PCLOSE, 0x96, 0, 0, 2000000); return 1; }   /* AUDIO_STOP */
		mv_forbid();
		__mv_sock_free(k);
		P.sock = -1;
		P.ctl_state = Q_FREE;
		mv_permit();
		k = 0;
	}
	if (!k) {
		mv_forbid();
		for (int i = 0; i < K_NSOCK && !k; i++) {
			struct k_sock *o = &__mv_socks[i];
			if (o->type == MV_NET_PLAY && o->state == K_SK_CONNECTING && !o->gone) { P.sock = (int8_t)i; k = o; }
		}
		mv_permit();
		if (!k) return 0;
		p_reset();
		switch (k->mode) {
		case MV_PLAY_STREAM: z_cmd(Z_PSTART, 0x90, &P.fmt, 1, 5000000); return 1;
		case MV_PLAY_MODULE: p_open(); return 0;     /* its object once its header is written */
		default:
			if (!Z.joined) { p_down(MV_ENETDOWN); return 0; }
			z_size(Z_PURL, 0x18, slen(P.url), 5000000);
			return 1;
		}
	}
	if (P.ctl_state == Q_QUEUED) return p_ctl(k);
	return 0;
}

static int p_step(uint64_t now)         /* the play's pieces and polls (1: a command sent) */
{
	struct k_sock *k = p_sock();
	return k && !k->gone && (p_data(k) || p_poll(k, now));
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
	/* Н2.2: the sound of a run before (the module keeps playing over an OS restart) stopped first: AUDIO_STOP, then
	 * TRACK_STOP; then it is mixed (z_step) */
	if (!P.quiet) { z_cmd(Z_PQUIET1, 0x96, 0, 0, 2000000); return; }
	if (!M.swept && M.phase == M_OFF) { z_cmd(Z_MSWEEP, 0x2E, 0, 0, 2000000); return; }   /* О70: a module of a run before? */
	if (M.phase != M_RUN && m_schedule(now)) return;
	/* fetch sockets: a gone one is freed once nothing of it is at the module; a new connecting one taken */
	mv_forbid();
	for (int i = 0; i < K_NSOCK; i++) {
		struct k_sock *o = &__mv_socks[i];
		if (o->type != MV_NET_FETCH || o->state == K_SK_FREE || !o->gone) continue;
		if (i == Z.fetch && (Z.stream || Z.arun || Z.ahave)) continue;
		__mv_sock_free(o);
		if (i == Z.fetch) Z.fetch = -1;
	}
	struct k_sock *k = z_fetch_sock();
	if (k && k->state == K_SK_FREE) { Z.fetch = -1; k = 0; }
	if (!k || k->state == K_SK_DOWN) for (int i = 0; i < K_NSOCK; i++)
		if (__mv_socks[i].type == MV_NET_FETCH && __mv_socks[i].state == K_SK_CONNECTING && !Z.stream && !Z.arun && !Z.ahave) {
			Z.fetch = (int8_t)i; k = &__mv_socks[i]; Z.aforce = 0; break;
		}
	uint32_t room = k ? ring_room(k) : 0;
	int gone = k && k->gone, connecting = k && k->state == K_SK_CONNECTING, open = k && k->state == K_SK_OPEN;
	mv_permit();
	if (Z.stream && (gone || Z.ended || !k || !open)) { z_cmd(Z_CLOSE, 0x27, 0, 0, 5000000); return; }
	if (Z.ahave && (gone || !k || !open)) {                 /* Н3.1: read (or not wanted): the object deleted */
		uint8_t a[10] = { 0 };
		a[9] = Z.aobj;
		Z.ahave = 0;
		z_cmd(Z_ADEL, 0xE3, a, sizeof a, 2000000);
		return;
	}
	if (Z.arun && (gone || !k) && !Z.acancel) { Z.acancel = 1; z_cmd(Z_ACANCEL, 0x32, 0, 0, 2000000); return; }
	/* a look now and then: joined (by another core, kept over a core load)? still? */
	if (Z.adopt || now - Z.last_check > 1000000) { Z.last_check = now; z_cmd(Z_CHECK, 0x11, 0, 0, 2000000); return; }
	if (M.phase == M_RUN && m_schedule(now)) return;         /* О70: its requests first */
	if (!Z.ainfo) { Z.ainfo = 1; z_cmd(Z_AINFO, 0x33, 0, 0, 2000000); return; }   /* Н3.1: the asynchronous HTTP? */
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
	if (p_schedule()) return;
	if (Z.arun && now >= Z.anext) { z_cmd(Z_APOLL, 0x31, 0, 0, 2000000); return; }   /* Н3.1: a POLL every 100 ms */
	if ((P.turn ^= 1) && p_step(now)) return;        /* the sound and a fetch take turns */
	if (Z.ahave && open && !gone && room >= 512) {          /* Н3.1: the object read into the ring */
		uint32_t n = Z.asize - Z.aoff;
		if (n > sizeof Z.buf) n = sizeof Z.buf;
		if (n > room) n = room;
		uint8_t a[10] = { 0 };                               /* DATA_SIZE 03, DATA_OFFSET 07, OBJ_HANDLE 0B */
		put32(a + 1, n); put32(a + 5, Z.aoff); a[9] = Z.aobj;
		Z.an = n;
		z_cmd(Z_AREAD, 0xE2, a, sizeof a, 5000000);
		return;
	}
	if (connecting && !gone && !Z.arun) {
		if (!Z.joined) { mv_forbid(); sock_set(k, K_SK_DOWN, MV_ENETDOWN); mv_permit(); return; }
		z_size(Z_URL, 0x18, slen(Z.url), 5000000);
		return;
	}
	if (open && !gone && Z.stream && room >= 512) { z_cmd(Z_READ, 0x26, 0, 0, 35000000); return; }
	p_step(now);
}

static void z_step(void)
{
	if (Z.op != Z_NONE) z_progress();
	if (Z.op == Z_NONE) z_schedule();
	for (uint64_t t = mv_time_us(); M.phase == M_RUN && Z.op >= Z_MPOLL && mv_time_us() - t < 3000;) {   /* О70: answered at once: no sleep between */
		z_progress();
		if (Z.op == Z_NONE) { z_schedule(); t = mv_time_us(); }
	}
	if (Z.op == Z_NONE && !Z.present) {      /* none: its requests and fetches fail */
		Z.probing = 0;
		mv_forbid();
		for (int i = 0; i < NREQ; i++) if (reqs[i].state == Q_QUEUED && reqs[i].mod == MV_NET_ESP32) req_end(&reqs[i], MV_ENODEV);
		for (int i = 0; i < K_NSOCK; i++) {
			struct k_sock *s = &__mv_socks[i];
			if (s->type < MV_NET_FETCH || s->state == K_SK_FREE) continue;
			if (s->state == K_SK_CONNECTING) sock_set(s, K_SK_DOWN, MV_ENODEV);
			if (s->gone) { __mv_sock_free(s); if (Z.fetch == i) Z.fetch = -1; if (P.sock == i) P.sock = -1; if (M.sock == i) M.sock = -1; }
		}
		mv_permit();
		if (P.ctl_state == Q_QUEUED) p_ctl_done(MV_ENODEV);
	} else if (Z.present && !Z.adopt && Z.op != Z_IP && !Z.ip_until) Z.probing = 0;   /* found, its own join looked at */
	if (Z.present && P.quiet) {             /* Н2.2: mixed while its frames come (HW.md SND 0E) */
		uint16_t e = SND_ESP;
		if ((e & 0x8001) == 0x8000) SND_ESP = 1;
		else if ((e & 0x8001) == 0x0001) SND_ESP = 0;
	}
}

static int32_t task_main(void *arg)
{
	(void)arg;
	for (int i = 0; i < NLINK; i++) L[i].sock = -1;
	for (int i = 0; i < K_NSOCK; i++) link_of[i] = -1;
	for (uint32_t i = 0; i < sizeof Z; i++) ((volatile uint8_t *)&Z)[i] = 0;   /* a restart of the task: all again */
	Z.fetch = -1;
	Z.probing = 1;
	for (uint32_t i = 0; i < sizeof P; i++) ((volatile uint8_t *)&P)[i] = 0;
	P.sock = -1;
	for (uint32_t i = 0; i < sizeof M; i++) ((volatile uint8_t *)&M)[i] = 0;
	M.sock = -1;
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
				if (s->type >= MV_NET_FETCH) continue;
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
		if (P.sock >= 0 && us > 10000) us = 10000;    /* Н2.2: its state and spectrum read now and then */
		if (M.phase != M_OFF && us > 10000) us = 10000;
		if (M.phase == M_RUN && us > 1000 && mv_time_us() - M.last < 300000) us = 1000;   /* О70: at work */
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
			busy += link_of[k] >= 0 || ((o->type == MV_NET_TCP || o->type == MV_NET_UDP) && o->state == K_SK_CONNECTING && !o->gone);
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

/* О39 (the user: «Норка» asked the DNS on every page): the names resolved lately, for every program: a page of the
 * same host takes no AT+CIPDOMAIN (a UART round trip, the module's DNS). 10 minutes, while the module keeps its IP
 * (another network: asked again); failures not kept. */
#define DNS_N 8
#define DNS_US 600000000ull
static struct { char name[65]; uint32_t ip, via; uint64_t at; } dns[DNS_N];
static uint32_t dns_next;

static int dns_eq(const char *a, const char *b)         /* names: case does not matter */
{
	for (;; a++, b++) {
		char x = *a >= 'A' && *a <= 'Z' ? (char)(*a + 32) : *a, y = *b >= 'A' && *b <= 'Z' ? (char)(*b + 32) : *b;
		if (x != y) return 0;
		if (!x) return 1;
	}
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
	uint64_t now = mv_time_us();
	int hit = 0;
	mv_forbid();
	for (int i = 0; i < DNS_N && !hit; i++)
		if (dns[i].ip && dns[i].via == N.ip && N.ip && now - dns[i].at < DNS_US && dns_eq(dns[i].name, name)) { *ip = dns[i].ip; hit = 1; }
	mv_permit();
	if (hit) return 0;
	uint32_t via = N.ip;
	mv_err_t r = request(R_RESOLVE, name, 0, 0, ip, 0, 0);
	if (r == 0 && *ip && via && via == N.ip) {
		mv_forbid();
		uint32_t k = dns_next++ % DNS_N;
		for (uint32_t i = 0; i <= n; i++) dns[k].name[i] = name[i];
		dns[k].ip = *ip;
		dns[k].via = via;
		dns[k].at = now;
		mv_permit();
	}
	return r;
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
			if ((o->type != MV_NET_FETCH && o->type != MV_NET_MODULE) || o->state == K_SK_FREE) continue;   /* О70: a module has the ZiFi32 alone */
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
	for (int i = 0; i < K_NSOCK; i++) busy += &__mv_socks[i] != s && (__mv_socks[i].type == MV_NET_FETCH || __mv_socks[i].type == MV_NET_MODULE) && __mv_socks[i].state != K_SK_FREE;
	if (busy) { mv_permit(); mv_close(fd); return MV_EBUSY; }
	for (uint32_t i = 0; i <= n; i++) Z.url[i] = url[i];
	s->total = MV_NET_FETCH_UNKNOWN;
	s->state = K_SK_CONNECTING;
	__mv_net_kick();
	for (;;) {
		if (s->state != K_SK_CONNECTING) {   /* DOWN with no error: all of it came before the caller ran (Н3.3) */
			int32_t r = s->state == K_SK_OPEN || (s->state == K_SK_DOWN && !s->err) ? 0 : s->err ? s->err : MV_EIO;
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

/* ---------------------------------------------------------------- Н2.2: the ZiFi32's sound */
static struct k_sock *play_of(int32_t fd)       /* forbidden: the caller's play socket, NULL: not one */
{
	struct k_sock *s = __mv_sock_of(fd, 0);
	return s && s->type == MV_NET_PLAY ? s : 0;
}

static int play_others(const struct k_sock *self)   /* forbidden: 1 one open, 2 one being closed, 0 none */
{
	int r = 0;
	for (int i = 0; i < K_NSOCK; i++) {
		const struct k_sock *o = &__mv_socks[i];
		if (o == self || (o->type != MV_NET_PLAY && o->type != MV_NET_MODULE) || o->state == K_SK_FREE) continue;   /* О70: a module has the ZiFi32 alone */
		if (!o->gone) return 1;
		r = 2;
	}
	return r;
}

int32_t mv_net_play(uint32_t how, const char *url, uint32_t size)
{
	uint32_t mode = how & 0xFF, fmt = how >> 8, n = 0;
	if (mode < MV_PLAY_STREAM || mode > MV_PLAY_URL) return MV_EINVAL;
	if (mode == MV_PLAY_MODULE ? fmt && (fmt < MV_PLAY_XM || fmt > MV_PLAY_S3M) : fmt > MV_PLAY_M4A) return MV_EINVAL;
	if (mode >= MV_PLAY_RADIO) {
		if (!url) return MV_EFAULT;
		n = slen(url);
		if (!n || n > 1023 || !(sbegins(url, "https://") || sbegins(url, "http://"))) return MV_EINVAL;
		for (uint32_t i = 0; i < n; i++) if ((uint8_t)url[i] <= ' ') return MV_EINVAL;
	} else if (url) return MV_EINVAL;
	if (mode == MV_PLAY_MODULE ? !size || size > 16u << 20 : size != 0) return MV_EINVAL;
	if (!K_PUB->net_task) return MV_ENOSYS;
	settle();
	if (!Z.present) return MV_ENODEV;
	if (mode >= MV_PLAY_RADIO && !Z.joined) return MV_ENETDOWN;
	for (int t = 0;; t++) {                 /* one closed just now: its sound is being stopped (up to 5 s) */
		mv_forbid();
		int b = play_others(0);
		mv_permit();
		if (b == 1) return MV_EBUSY;
		if (!b || t >= 500) break;
		mv_sleep_us(10000);
	}
	int32_t fd = __mv_sock_new(MV_NET_PLAY);
	if (fd < 0) return fd;
	mv_forbid();
	struct k_sock *s = __mv_sock_of(fd, 0);
	if (play_others(s)) { mv_permit(); mv_close(fd); return MV_EBUSY; }
	for (uint32_t i = 0; i < n; i++) P.url[i] = url[i];
	P.url[n] = 0;
	P.fmt = (uint8_t)fmt;
	s->mode = (uint8_t)mode;
	s->total = mode == MV_PLAY_MODULE ? size : 0xFFFFFFFFu;
	s->got = 0;
	s->state = K_SK_CONNECTING;
	__mv_net_kick();
	for (;;) {
		if (s->state != K_SK_CONNECTING) {
			int32_t r = s->state == K_SK_OPEN ? 0 : s->err ? s->err : MV_EIO;
			mv_permit();
			if (r) { mv_close(fd); return r; }
			return fd;
		}
		if (__mv_sock_wait(s, 20000)) { mv_close(fd); return MV_EINTR; }
		mv_forbid();
		s = __mv_sock_of(fd, 0);
		if (!s) { mv_permit(); return MV_EBADF; }
	}
}

mv_err_t mv_net_play_ctl(int32_t fd, uint32_t op, int32_t arg)
{
	mv_forbid();
	struct k_sock *s = play_of(fd);
	mv_err_t r = 0;
	if (!s) { mv_permit(); return MV_EBADF; }
	switch (op) {
	case MV_PLAY_END:                       /* the file: AUDIO_END once all of it went; a module ends by its size */
		if (s->mode == MV_PLAY_STREAM) { s->fin = 1; __mv_net_kick(); }
		else if (s->mode != MV_PLAY_MODULE) r = MV_EINVAL;
		mv_permit();
		return r;
	case MV_PLAY_PAUSE: if (arg != 0 && arg != 1) r = MV_EINVAL; break;
	case MV_PLAY_VOLUME: r = arg < 0 || arg > 254 ? MV_EINVAL : s->mode == MV_PLAY_MODULE ? MV_ENOSYS : 0; break;
	case MV_PLAY_SEEK: r = arg < 0 ? MV_EINVAL : s->mode == MV_PLAY_MODULE || s->mode == MV_PLAY_RADIO ? MV_ESPIPE : 0; break;
	default: r = MV_EINVAL; break;
	}
	if (!r && s->state != K_SK_OPEN) r = s->state == K_SK_DOWN && s->err ? s->err : MV_EIO;
	if (r) { mv_permit(); return r; }
	while (P.ctl_state != Q_FREE) {         /* another task's ctl */
		if (__mv_sock_wait(s, 20000)) return MV_EINTR;
		mv_forbid();
		s = play_of(fd);
		if (!s) { mv_permit(); return MV_EBADF; }
	}
	P.ctl_op = (uint8_t)op;
	P.ctl_arg = arg;
	P.ctl_abandoned = 0;
	P.ctl_state = Q_QUEUED;
	__mv_net_kick();
	for (;;) {
		if (P.ctl_state == Q_DONE) {
			r = P.ctl_result;
			P.ctl_state = Q_FREE;
			__mv_sock_wake(s);              /* a ctl of another task waits */
			mv_permit();
			return r;
		}
		if (__mv_sock_wait(s, 20000)) {
			mv_forbid();
			if (P.ctl_state == Q_DONE) P.ctl_state = Q_FREE; else P.ctl_abandoned = 1;   /* its answer dropped */
			mv_permit();
			return MV_EINTR;
		}
		mv_forbid();
		s = play_of(fd);
		if (!s) {                               /* closed meanwhile (another task): the answer is dropped */
			if (P.ctl_state == Q_DONE) P.ctl_state = Q_FREE; else P.ctl_abandoned = 1;
			mv_permit();
			return MV_EBADF;
		}
	}
}

mv_err_t mv_net_play_state(int32_t fd, struct mv_net_play *u)
{
	if (!u) return MV_EFAULT;
	if (u->size < 8) return MV_EINVAL;
	mv_forbid();
	struct k_sock *s = play_of(fd);
	if (!s) { mv_permit(); return MV_EBADF; }
	struct mv_net_play c = P.st;
	c.buffered += s->out_len;               /* written, still here */
	uint32_t m = u->size < sizeof c ? u->size : sizeof c;
	c.size = m;
	for (uint32_t i = 0; i < m; i++) ((uint8_t *)u)[i] = ((uint8_t *)&c)[i];
	mv_permit();
	return 0;
}

int32_t mv_net_play_meta(int32_t fd, uint32_t which, char *buf, uint32_t n)
{
	if (which > 1) return MV_EINVAL;
	if (n && !buf) return MV_EFAULT;
	mv_forbid();
	if (!play_of(fd)) { mv_permit(); return MV_EBADF; }
	const char *m = P.meta[which];
	uint32_t len = slen(m);
	if (n) {
		uint32_t k = len < n - 1 ? len : n - 1;
		for (uint32_t i = 0; i < k; i++) buf[i] = m[i];
		buf[k] = 0;
	}
	mv_permit();
	return (int32_t)len;
}

mv_err_t mv_net_play_vis(int32_t fd, uint8_t *lv)
{
	if (!lv) return MV_EFAULT;
	mv_forbid();
	if (!play_of(fd)) { mv_permit(); return MV_EBADF; }
	for (uint32_t i = 0; i < sizeof P.vis; i++) lv[i] = P.vis[i];
	P.vis_read = 1;
	uint64_t now = mv_time_us();
	int idle = now >= P.vis_until;
	P.vis_until = now + 1000000;            /* polled while asked: the firmware's analysis runs 1 s after the last */
	mv_permit();
	if (idle) __mv_net_kick();
	return 0;
}

/* ---------------------------------------------------------------- О70: a module of the program in the ZiFi32 */
static struct k_sock *module_of(int32_t fd)     /* forbidden: the caller's module socket, NULL: not one */
{
	struct k_sock *s = __mv_sock_of(fd, 0);
	return s && s->type == MV_NET_MODULE ? s : 0;
}

static int zifi_users(const struct k_sock *self)    /* forbidden: 1 a fetch, a sound or a module open, 2 one being closed */
{
	int r = 0;
	for (int i = 0; i < K_NSOCK; i++) {
		const struct k_sock *o = &__mv_socks[i];
		if (o == self || o->type < MV_NET_FETCH || o->state == K_SK_FREE) continue;
		if (!o->gone) return 1;
		r = 2;
	}
	return r;
}

int32_t mv_net_module(const void *elf, uint32_t size, const char *arg)
{
	if (!elf || !arg) return MV_EFAULT;
	const uint8_t *e = elf;
	uint32_t n = slen(arg);
	if (!n || n > 32 || (uint32_t)e & 1) return MV_EINVAL;
	if (size < 52 || size > 1u << 20 || e[0] != 0x7F || e[1] != 'E' || e[2] != 'L' || e[3] != 'F') return MV_ENOEXEC;
	if (!K_PUB->net_task) return MV_ENOSYS;
	settle();
	if (!Z.present) return MV_ENODEV;
	if (!Z.joined) return MV_ENETDOWN;
	for (int t = 0;; t++) {                 /* one closed just now: being stopped (a module: up to 30 s) */
		mv_forbid();
		int b = zifi_users(0);
		mv_permit();
		if (b == 1) return MV_EBUSY;
		if (!b || t >= 3500) break;
		mv_sleep_us(10000);
	}
	int32_t fd = __mv_sock_new(MV_NET_MODULE);
	if (fd < 0) return fd;
	mv_forbid();
	struct k_sock *s = __mv_sock_of(fd, 0);
	if (zifi_users(s)) { mv_permit(); mv_close(fd); return MV_EBUSY; }
	M.elf = e;
	M.size = size;
	for (uint32_t i = 0; i <= n; i++) M.arg[i] = arg[i];
	s->state = K_SK_CONNECTING;
	__mv_net_kick();
	for (;;) {                              /* a break: closed; the task sees it before its next piece */
		if (s->state != K_SK_CONNECTING) {
			int32_t r = s->state == K_SK_OPEN ? 0 : s->err ? s->err : MV_EIO;
			mv_permit();
			if (r) { mv_close(fd); return r; }
			return fd;
		}
		if (__mv_sock_wait(s, 20000)) { mv_close(fd); return MV_EINTR; }
		mv_forbid();
		s = module_of(fd);
		if (!s) { mv_permit(); return MV_EBADF; }
	}
}

int32_t mv_net_module_next(int32_t fd, void *buf, uint32_t cap, uint32_t ms)
{
	if (!buf) return MV_EFAULT;
	uint64_t end = mv_time_us() + (uint64_t)ms * 1000;
	for (;;) {
		mv_forbid();
		struct k_sock *s = module_of(fd);
		int32_t r = MV_EAGAIN;                                  /* nothing yet */
		if (!s) r = MV_EBADF;
		else if (s->state == K_SK_DOWN) r = s->err;             /* 0: it has ended */
		else if (s->mode == K_MQ_TAKEN) r = MV_EINVAL;
		else if (s->mode == K_MQ_HERE) {
			r = (int32_t)s->in_len;
			if ((uint32_t)r > cap) r = MV_EMSGSIZE;
			else {
				s->mode = K_MQ_TAKEN;
				s->in_len = 0;
				memcpy(buf, s->buf, (uint32_t)r);
			}
		}
		if (r != MV_EAGAIN) { mv_permit(); return r; }
		uint64_t now = mv_time_us();
		if (now >= end) { mv_permit(); return MV_ETIMEDOUT; }
		if (__mv_sock_wait(s, end - now < 20000 ? (uint32_t)(end - now) : 20000)) return MV_EINTR;
	}
}

mv_err_t mv_net_module_reply(int32_t fd, uint32_t status, const void *buf, uint32_t n)
{
	if (n && !buf) return MV_EFAULT;
	if (status > 255 || n > MV_NET_MODULE_REPLY) return MV_EINVAL;
	mv_forbid();
	struct k_sock *s = module_of(fd);
	mv_err_t r = !s ? MV_EBADF : s->state == K_SK_DOWN ? (s->err ? s->err : MV_EPIPE) : s->mode != K_MQ_TAKEN ? MV_EINVAL : 0;
	if (!r) {
		memcpy(s->buf, buf, n);
		s->out_len = (uint16_t)n;
		s->port = (uint16_t)status;
		s->mode = K_MQ_REPLY;
		__mv_net_kick();
	}
	mv_permit();
	return r;
}
