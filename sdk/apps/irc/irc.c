/* Malvina OS: /disk/Programs/IRC.mvx, «Чат IRC» (Н1.6, the approved sketch docs/sketches/n16-irc.png). One window:
 * the talks on the left (the server's, channels #, private @; unread: bold with a count, orange), the talk shown
 * (time, nick in its colour, the text wrapped), the channel's nicks on the right, the line to type at the bottom
 * (ui's field: Enter sends, Tab completes a nick, PgUp / PgDn scroll, Alt+1..9 / Ctrl+PgUp/PgDn the talks).
 * «Подключение» (a dialog: server, port, nick, its password, channels, TLS, remember) at the start and by Файл → Подключить….
 * irc.karabas.uk (О43, the sketch o43-irc.png): its permanent channels in the menu «Канал»; the password goes as PASS
 * nick:password (it lets in nobody else); not let in: said, no reconnecting.
 * The connection: a task of its own (irc net) does all that waits: the name, connect, the TLS handshake (lib tls,
 * seconds; ZiFi32 gives no sockets), reads and writes; it hands what came through a pipe and takes the lines to send
 * through another. Lost: said in the talks, again after 30 s (IRC_RECONNECT=<s> for the test). The protocol, the
 * talks, the lines: irccore.c (built on the PC: tests/n16irc). Settings: /disk/System/Settings/irc.cfg.
 * The texts: English, the catalog "irc" (ru: apps/irc/ru.cat). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "locale.h"
#include "tls.h"
#include "l10n.h"
#include "about.h"
#include "irccore.h"

static mv_catalog_t *l10n_cat;

#define CFG "/disk/System/Settings/irc.cfg"
#define CW 758                          /* the content (the sketch's window 760 x 500) */
#define CH 474
#define SIDE_W 160
#define NICKS_W 122
#define ROW_H 18
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_SIDE TH(0xFFE8EBF0u, TD_SIDE)
#define C_SEP TH(0xFFD2D6DCu, TD_SEP)
#define C_BOX TH(0xFFD6DAE0u, TD_SEP)
#define C_WHITE TH(0xFFFFFFFFu, TD_FIELD)
#define C_NICKBG TH(0xFFF8F9FBu, 0xFF182031u)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF606874u, TD_DIM)
#define C_OFF TH(0xFFA0A6B0u, TD_OFF)
#define C_SYS TH(0xFF787E88u, TD_DIM)
#define C_ERR TH(0xFFB4342Cu, 0xFFF08078u)
#define C_ACC 0xFF384E88u
#define C_BADGE 0xFFD65A28u
static const uint32_t NICK_D[6] = { 0xFF78B0F4u, 0xFFF09478u, 0xFF6CC88Au, 0xFFD08CE4u, 0xFFE6B45Au, 0xFF64C8D0u };
static const uint32_t NICK_C[6] = { 0xFF2E6EBEu, 0xFFB04628u, 0xFF288250u, 0xFF8C3CA0u, 0xFFB47814u, 0xFF1E828Cu };

static mv_win_t *w;
static mv_ui_t *u;
static mv_surface_t *os;                /* own drawing, composed here, copied to the window */
static mv_font_t *r11, *r12, *b12, *r13, *b13;
static int32_t ww = CW, wh = CH;
static int quit;
static int32_t e_field;
static struct irc C;
static int scroll;                      /* the talk shown: rows up from its end */
static uint32_t shown_gen = ~0u, shown_list = ~0u;
static int shown_cur = -1;

/* the settings */
static char s_host[64] = "irc.karabas.uk", s_nick[IRC_NICK] = "malvina", s_chans[200] = "#karabas #malvina #zx", s_pass[72] = "";
static int s_port = 6667, s_tls = 0, s_remember = 1;
/* irc.karabas.uk's permanent channels (karabas-go-irc: deploy/channels.txt); IRC_HOME=host:port: the test's server */
static char k_host[64] = "irc.karabas.uk";
static int k_port = 6667;
static const char *const PRE[] = { "#karabas", "#malvina", "#zx" };
#define NPRE ((int)(sizeof PRE / sizeof PRE[0]))

/* ---------------------------------------------------------------- the connection: its task */
static struct {
	char host[64], port[8];
	int tls;
	volatile int stage;             /* 0 the name, 1 connecting, 2 TLS, 3 up, 4 ended */
	volatile int stop;
	char why[160];                  /* ended: why (the catalog's text made by the task: no) — a code and a detail */
	volatile int code;              /* N_* */
	int in_w, out_r;                /* its ends of the pipes */
	mv_tid_t tid;
} N;
enum { N_OK, N_NAME, N_CONNECT, N_TLS, N_CLOSED, N_IO };
static int in_r = -1, out_w = -1;       /* ours */
static int connected, user_off, shown_stage = -1;
static uint64_t again_at;               /* a reconnection (0 none) */
static uint32_t again_s = 30;
static struct mv_tls_session sess = { sizeof sess, "", { 0 } };

static int32_t net_task(void *arg)
{
	(void)arg;
	int fd = -1;
	mv_tls_t *t = 0;
	struct addrinfo h = { 0 }, *ai = 0;
	h.ai_family = AF_INET;
	h.ai_socktype = SOCK_STREAM;
	N.stage = 0;
	int e = getaddrinfo(N.host, N.port, &h, &ai);
	if (e) { N.code = N_NAME; snprintf(N.why, sizeof N.why, "%s", N.host); goto end; }
	if (N.stop) goto end;
	N.stage = 1;
	fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0 || connect(fd, ai->ai_addr, ai->ai_addrlen) < 0) { N.code = N_CONNECT; snprintf(N.why, sizeof N.why, "%s:%s", N.host, N.port); goto end; }
	if (N.stop) goto end;
	if (N.tls) {
		N.stage = 2;
		int32_t r = mv_tls_open(&t, fd, N.host, 0, &sess);
		if (r < 0) {
			struct mv_tls_info i = { .size = sizeof i };
			N.code = N_TLS;
			N.why[0] = 0;
			if (t) { mv_tls_info(t, &i); snprintf(N.why, sizeof N.why, "%lu %ld", (unsigned long)i.reason, (long)i.bearssl); mv_tls_close(t); t = 0; }
			goto end;
		}
	}
	N.stage = 3;
	static char b[1024];
	for (;;) {
		if (N.stop) break;
		int ready = t && mv_tls_pending(t) > 0;
		struct pollfd p[2] = { { fd, POLLIN, 0 }, { N.out_r, POLLIN, 0 } };
		if (!ready && poll(p, 2, 200) < 0) continue;
		if (ready || p[0].revents) {
			int32_t k = t ? mv_tls_read(t, b, sizeof b) : (int32_t)recv(fd, b, sizeof b, 0);
			if (k <= 0) { N.code = k == 0 || (t && k < 0) ? N_CLOSED : N_IO; break; }
			for (int32_t at = 0; at < k;) {
				int32_t m = mv_write(N.in_w, b + at, (uint32_t)(k - at));
				if (m <= 0) { N.stop = 1; break; }
				at += m;
			}
		}
		if (p[1].revents) {
			int32_t k = mv_read(N.out_r, b, sizeof b);
			if (k <= 0) break;              /* the program closed its end: the end */
			for (int32_t at = 0; at < k;) {
				int32_t m = t ? mv_tls_write(t, b + at, (uint32_t)(k - at)) : (int32_t)send(fd, b + at, (size_t)(k - at), 0);
				if (m <= 0) { N.code = N_IO; goto out; }
				at += m;
			}
		}
	}
out:
	if (t) mv_tls_close(t);
end:
	if (ai) freeaddrinfo(ai);
	if (fd >= 0) close(fd);
	mv_close(N.in_w);
	mv_close(N.out_r);
	N.stage = 4;
	return 0;
}

/* ---------------------------------------------------------------- the texts */
static const char *tls_why(const char *w)       /* "reason bearssl" */
{
	static char b[96];
	char *e;
	int r = (int)strtol(w, &e, 10);
	long br = strtol(e, 0, 10);
	switch (r) {
	case MV_TLS_UNTRUSTED: return T(40, "the certificate is not trusted");
	case MV_TLS_NAME: return T(41, "the certificate is for another name");
	case MV_TLS_EXPIRED: return T(42, "the certificate has expired");
	case MV_TLS_CLOCK: return T(43, "the clock is not set");
	default:                                        /* the codes: what to look up */
		snprintf(b, sizeof b, "%s (%d, BearSSL %ld)", T(44, "the handshake failed"), r, br);
		return b;
	}
}
static void texts(void)
{
	irc_text[M_JOINED] = T(60, "→ you joined %s");
	irc_text[M_JOIN] = T(61, "→ %s joined");
	irc_text[M_PART] = T(62, "← %s left");
	irc_text[M_QUIT] = T(63, "← %s quit (%s)");
	irc_text[M_NICK] = T(64, "%s is now %s");
	irc_text[M_KICK] = T(65, "%s was kicked by %s (%s)");
	irc_text[M_TOPIC] = T(66, "Topic: %s");
	irc_text[M_TOPIC_SET] = T(67, "%s set the topic: %s");
	irc_text[M_NO_TOPIC] = T(68, "No topic");
	irc_text[M_MODE] = T(69, "%s sets mode %s");
	irc_text[M_NOT_CHAN] = T(70, "This is the server's talk: /join #channel, /msg nick text");
	irc_text[M_UNKNOWN] = T(71, "Unknown command: %s (/join, /part, /msg, /query, /me, /nick, /topic, /quit, /close)");
	irc_text[M_NICK_USED] = T(72, "The nick %s is taken, trying %s");
	irc_text[M_NOT_CONN] = T(73, "Not connected (File → Connect)");
	irc_text[M_FULL] = T(74, "Too many talks open: close one (/close)");
	irc_text[M_USAGE] = T(75, "Usage: %s");
	irc_text[M_SELF_KICK] = T(76, "× you were kicked by %s (%s)");
	irc_text[M_SELF_NICK] = T(77, "you are now %s");
	irc_text[M_NAMES] = T(78, "In the channel: %s");
	irc_text[M_DENIED] = T(79, "× not let in: a wrong nick or password (File → Connect)");
}

/* ---------------------------------------------------------------- the time of the lines */
static const char *fixed_clock;         /* IRC_CLOCK=hh:mm (the test's frames) */
static void now_set(void)
{
	if (fixed_clock) { snprintf(C.now, sizeof C.now, "%.5s", fixed_clock); return; }
	int64_t t = mv_clock();
	t += mv_tz_offset(t);
	long m = (long)((t / 60) % 1440);
	if (m < 0) m += 1440;
	snprintf(C.now, sizeof C.now, "%02ld:%02ld", m / 60, m % 60);
}

/* ---------------------------------------------------------------- connect, lose */
static void out_line(void *ctx, const char *l)
{
	(void)ctx;
	if (out_w < 0) return;
	char b[520];
	int n = snprintf(b, sizeof b, "%s\r\n", l);
	mv_write(out_w, b, (uint32_t)n);
}
static void net_stop(int flush)        /* flush: what was handed to it sent first (QUIT), up to 2 s */
{
	if (N.tid <= 0) return;
	if (out_w >= 0) { mv_close(out_w); out_w = -1; }      /* its poll wakes; the pipe's end after the lines in it */
	int32_t code;
	if (flush && N.stage == 3 && mv_task_wait(N.tid, &code, 2000000) == 0) {
		if (in_r >= 0) { mv_close(in_r); in_r = -1; }
		N.tid = 0;
		connected = 0;
		return;
	}
	N.stop = 1;
	if (in_r >= 0) { mv_close(in_r); in_r = -1; }         /* its write to us fails */
	mv_signal(N.tid, MV_SIG_BREAK);                         /* a name, a connection, a handshake waited for */
	mv_task_wait(N.tid, &code, 30000000);
	N.tid = 0;
	connected = 0;
}
static void title(void);
static void net_start(int fresh)        /* fresh: a new connection (the talks anew); else again (kept, channels joined again) */
{
	net_stop(0);
	int32_t pi[2], po[2];
	if (mv_pipe(pi) < 0) return;
	if (mv_pipe(po) < 0) { mv_close(pi[0]); mv_close(pi[1]); return; }
	memset(&N, 0, sizeof N);
	snprintf(N.host, sizeof N.host, "%s", s_host);
	snprintf(N.port, sizeof N.port, "%d", s_port);
	N.tls = s_tls;
	N.in_w = pi[1];
	N.out_r = po[0];
	in_r = pi[0];
	out_w = po[1];
	if (strcmp(sess.host, s_host)) sess.host[0] = 0;
	if (fresh) {
		irc_free(&C);
		irc_init(&C, s_host, s_nick, s_chans, out_line, 0);
		shown_cur = -1;
	}
	now_set();
	irc_add(&C, 0, IRC_L_SYS, 0, s_tls ? T(80, "Connecting to %s:%d (TLS)…") : T(81, "Connecting to %s:%d…"), s_host, s_port);
	struct mv_spawn sp = { sizeof sp, net_task, 0, 8192, MV_PRI_NORMAL, { 0 }, "irc net" };
	N.tid = mv_task_spawn(&sp);
	if (N.tid <= 0) { mv_close(pi[0]); mv_close(pi[1]); mv_close(po[0]); mv_close(po[1]); in_r = out_w = -1; N.tid = 0; return; }
	user_off = 0;
	again_at = 0;
	shown_stage = 0;
	scroll = 0;
	title();
}
static void lost(void)
{
	now_set();
	char why[200];
	switch (N.code) {
	case N_NAME: snprintf(why, sizeof why, T(82, "× %s: not found"), N.why); break;
	case N_CONNECT: snprintf(why, sizeof why, T(83, "× %s: no connection"), N.why); break;
	case N_TLS: snprintf(why, sizeof why, "× TLS: %s", N.why[0] ? tls_why(N.why) : T(44, "the handshake failed")); break;
	default: snprintf(why, sizeof why, "%s", connected && !C.denied ? T(84, "× the connection is lost") : T(85, "× the server closed the connection"));
	}
	int was = connected;
	int32_t code;
	mv_task_wait(N.tid, &code, 1000000);
	if (in_r >= 0) { mv_close(in_r); in_r = -1; }
	if (out_w >= 0) { mv_close(out_w); out_w = -1; }
	N.tid = 0;
	connected = 0;
	irc_lost(&C, why);
	if (!user_off && !C.quit && !C.denied && (was || N.code != N_TLS)) {
		again_at = mv_time_us() + (uint64_t)again_s * 1000000;
		irc_add(&C, 0, IRC_L_SYS, 0, T(86, "Reconnecting in %lu s… (File → Connect now)"), (unsigned long)again_s);
	}
	title();
}
static const char *pass(void)            /* PASS's text: nick:password (typed whole: as it is); 0 none */
{
	static char b[IRC_NICK + sizeof s_pass];
	size_t l = strlen(s_nick);
	if (!*s_pass) return 0;
	if (!strncmp(s_pass, s_nick, l) && s_pass[l] == ':') return s_pass;
	snprintf(b, sizeof b, "%s:%s", s_nick, s_pass);
	return b;
}
static void net_poll(void)
{
	if (!N.tid) return;
	if (N.stage != shown_stage) {
		shown_stage = N.stage;
		now_set();
		if (N.stage == 2) irc_add(&C, 0, IRC_L_SYS, 0, "%s", T(87, "TLS handshake (up to a minute)…"));
		if (N.stage == 3) { connected = 1; irc_register(&C, pass()); title(); }
	}
	if (in_r < 0) return;
	static char b[1024];
	for (int k = 0; k < 8; k++) {           /* at most 8 KB at a time: the window stays alive */
		struct mv_pollfd p = { in_r, MV_POLL_IN, 0 };
		if (mv_poll(&p, 1, 0) <= 0) break;
		int32_t n = mv_read(in_r, b, sizeof b);
		if (n <= 0) { lost(); return; }
		now_set();
		irc_feed(&C, b, (uint32_t)n);
	}
	if (C.quit && !connected) user_off = 1;
}

/* ---------------------------------------------------------------- the settings */
static void cfg_read(void)
{
	char b[700];
	int32_t fd = mv_open(CFG, MV_O_RDONLY, 0), n = fd < 0 ? fd : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	if (n <= 0) return;
	b[n] = 0;
	for (char *ln = b, *nl; *ln; ln = nl + 1) {
		if (!(nl = strchr(ln, '\n'))) nl = ln + strlen(ln) - 1;
		else *nl = 0;
		char *v = strstr(ln, " = ");
		if (!v) continue;
		*v = 0;
		v += 3;
		if (!strcmp(ln, "server")) snprintf(s_host, sizeof s_host, "%s", v);
		else if (!strcmp(ln, "port")) s_port = atoi(v) > 0 && atoi(v) < 65536 ? atoi(v) : s_port;
		else if (!strcmp(ln, "nick")) snprintf(s_nick, sizeof s_nick, "%s", v);
		else if (!strcmp(ln, "password")) snprintf(s_pass, sizeof s_pass, "%s", v);
		else if (!strcmp(ln, "channels")) snprintf(s_chans, sizeof s_chans, "%s", v);
		else if (!strcmp(ln, "tls")) s_tls = atoi(v) != 0;
	}
}
static void cfg_write(void)
{
	char b[700];
	int n = snprintf(b, sizeof b, "# «Чат IRC»: the connection (written when «Запомнить» is ticked)\nserver = %s\nport = %d\nnick = %s\n"
	                 "password = %s\nchannels = %s\ntls = %d\n", s_host, s_port, s_nick, s_pass, s_chans, s_tls);
	mv_mkdir("/disk/System/Settings", 0755);
	int32_t fd = mv_open(CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, b, (uint32_t)n); mv_close(fd); }
}

/* ---------------------------------------------------------------- drawing */
static void fill(int32_t x, int32_t y, int32_t cw, int32_t ch, uint32_t c) { mv_rect_t r = { x, y, cw, ch }; mv_fill(os, &r, c); }
static void box(int32_t x, int32_t y, int32_t cw, int32_t ch, uint32_t bg)
{
	fill(x, y, cw, ch, bg);
	mv_rect_t r = { x, y, cw, ch };
	mv_frame(os, &r, C_BOX);
}
static void show(int32_t x, int32_t y, int32_t cw, int32_t ch)
{
	mv_surface_t *s = mv_win_surface(w);
	mv_rect_t r = { x, y, cw, ch };
	if (s) mv_copy(s, x, y, os, &r);
	mv_win_update(w, &r);
}
static uint32_t nick_col(const char *n)
{
	unsigned k = 0;
	while (*n == '@' || *n == '+' || *n == '%' || *n == '~' || *n == '&') n++;
	for (; *n; n++) k += (unsigned char)*n;
	return (th_look.dark ? NICK_D : NICK_C)[k % 6];
}
static int talks_order[IRC_TALKS], ntalks;      /* the side list's rows: talk indexes (the server's, then as opened) */
static void order(void)
{
	ntalks = 0;
	for (int i = 0; i < IRC_TALKS; i++) if (C.t[i]) talks_order[ntalks++] = i;
}
static int has_nicks(void) { struct irc_talk *t = C.t[C.cur]; return t && t->kind == IRC_CHAN; }
static void draw_side(void)
{
	int32_t h = wh;
	fill(0, 0, SIDE_W - 1, h, C_SIDE);
	fill(SIDE_W - 1, 0, 1, h, C_SEP);
	order();
	for (int k = 0; k < ntalks; k++) {
		int i = talks_order[k];
		struct irc_talk *t = C.t[i];
		int32_t y = 8 + k * 24;
		if (y + 22 > h) break;
		int sel = i == C.cur;
		if (sel) fill(4, y, 151, 22, C_ACC);
		uint32_t mc = sel ? 0xFFFFFFFFu : C_DIM;
		if (t->kind == IRC_SRV) {               /* a house (the font has no ⌂) */
			for (int r = 0; r < 5; r++) fill(16 - r, y + 6 + r, 1 + 2 * r, 1, mc);
			fill(12, y + 11, 9, 6, mc);
			fill(15, y + 13, 3, 4, sel ? C_ACC : C_SIDE);
		} else mv_text(os, b13, 12, y + 16, t->kind == IRC_CHAN ? "#" : "@", -1, mc);
		const char *name = t->kind == IRC_CHAN && t->name[0] == '#' ? t->name + 1 : t->name;
		int bold = t->unread > 0;
		char badge[8] = "";
		int32_t bw = 0;
		if (t->unread) {
			snprintf(badge, sizeof badge, "%u", (unsigned)t->unread);
			bw = mv_text_width(b12, badge, -1) + 10;
		}
		mv_font_t *f = bold ? b13 : r13;
		int32_t room = 150 - 30 - (bw ? bw + 4 : 0);
		int32_t fit = mv_text_fit(f, name, -1, room);
		mv_text(os, f, 30, y + 16, name, fit, sel ? 0xFFFFFFFFu : C_TXT);
		if (bw) {
			fill(150 - bw, y + 4, bw, 15, C_BADGE);
			mv_text(os, b12, 155 - bw, y + 16, badge, -1, 0xFFFFFFFFu);
		}
	}
	show(0, 0, SIDE_W, h);
}
static void talk_box(int32_t *x, int32_t *y, int32_t *bw, int32_t *bh)
{
	*x = SIDE_W + 10;
	*y = 10;
	*bw = ww - SIDE_W - 20 - (has_nicks() ? NICKS_W + 8 : 0);
	*bh = wh - 56;
}
/* a record's rows: the first after its time / nick, the rest from the text's column; n rows (cuts in cut[]) */
struct lay { int32_t x0; mv_font_t *wf; uint32_t wc, tc; int rows; int32_t cut[64]; const char *pre; };
static void layout(const struct irc_rec *r, int32_t width, struct lay *L)
{
	int k = r->kind & 15;
	L->pre = 0;
	L->tc = k == IRC_L_SYS ? C_SYS : k == IRC_L_ERR ? C_ERR : C_TXT;
	L->wf = b12;
	L->wc = nick_col(r->who);
	int32_t x = 50;
	if (*r->who) {
		if (k == IRC_L_ACT) L->pre = "* ";
		else if (k == IRC_L_NOTICE) L->pre = "-";
		x += mv_text_width(b12, r->who, -1) + 8 + (L->pre ? mv_text_width(b12, L->pre, -1) : 0);
	}
	L->x0 = x;
	const char *s = r->text;
	int32_t left = (int32_t)strlen(s), at = 0, room = width - x - 8;
	L->rows = 0;
	while (left > 0 && L->rows < 64) {
		if (room < 40) room = 40;
		int32_t n = mv_text_fit(r12, s + at, left, room);
		if (n <= 0) n = 1;
		if (n < left) {                 /* at a space if there is one in the row */
			int32_t sp = n;
			while (sp > 0 && s[at + sp] != ' ') sp--;
			if (sp > 0) n = sp + 1;
			else while (n < left && ((unsigned char)s[at + n] & 0xC0) == 0x80) n++;
		}
		L->cut[L->rows++] = at + n;
		at += n;
		left -= n;
		room = width - 50 - 8;
	}
	if (!L->rows) L->cut[L->rows++] = 0;
}
static void draw_talk(void)
{
	int32_t x, y, bw, bh;
	talk_box(&x, &y, &bw, &bh);
	box(x, y, bw, bh, C_WHITE);
	struct irc_talk *t = C.t[C.cur];
	int32_t rows = (bh - 8) / ROW_H;
	if (t) {
		/* from the newest up: the visible rows are rows [scroll, scroll + rows) from the end */
		int32_t seen = 0;
		struct irc_rec r;
		static struct lay L;
		mv_rect_t clip = { x + 1, y + 1, bw - 2, bh - 2 };
		mv_clip(os, &clip);
		uint32_t k;
		for (k = 0; irc_rec(t, k, &r); k++) {
			layout(&r, bw, &L);
			int32_t first = seen, last = seen + L.rows;      /* rows from the end, this record's */
			seen = last;
			if (last <= scroll) continue;
			if (first >= scroll + rows) break;
			int k2 = r.kind & 15;
			for (int j = 0; j < L.rows; j++) {
				int32_t from_end = last - 1 - j;
				if (from_end < scroll || from_end >= scroll + rows) continue;
				int32_t by = y + bh - 4 - (from_end - scroll) * ROW_H - 5;
				int32_t s0 = j ? L.cut[j - 1] : 0, s1 = L.cut[j];
				int32_t len = s1 - s0;
				while (len > 0 && r.text[s0 + len - 1] == ' ') len--;
				if (!j) {
					mv_text(os, r12, x + 8, by, r.time, -1, C_OFF);
					if (*r.who) {
						int32_t nx = x + 50;
						if (L.pre) nx += mv_text(os, b12, nx, by, L.pre, -1, k2 == IRC_L_ACT ? L.wc : C_DIM);
						mv_text(os, b12, nx, by, r.who, -1, L.wc);
					}
				}
				mv_text(os, r12, x + (j ? 50 : L.x0), by, r.text + s0, len, (r.kind & IRC_L_HL) ? C_ERR : L.tc);
			}
		}
		if (!irc_rec(t, k, &r) && seen < scroll + rows && scroll > 0) {   /* scrolled past the top: as far as it goes */
			int32_t s = seen - rows;
			scroll = s > 0 ? s : 0;
			mv_clip(os, 0);
			draw_talk();
			return;
		}
		mv_clip(os, 0);
		if (scroll) {                   /* scrolled up: a mark at the bottom */
			const char *m = T(90, "▼ new lines below (PgDn)");
			int32_t mw = mv_text_width(r11, m, -1) + 12;
			fill(x + bw - mw - 6, y + bh - 22, mw, 17, C_ACC);
			mv_text(os, r11, x + bw - mw, y + bh - 9, m, -1, 0xFFFFFFFFu);
		}
		shown_gen = t->gen;
	}
	show(x, y, bw, bh);
	if (has_nicks()) {
		int32_t nx = x + bw + 8;
		box(nx, y, NICKS_W, bh, C_NICKBG);
		char b[32];
		snprintf(b, sizeof b, T(91, "%u in the channel"), (unsigned)t->nnames);
		mv_text(os, r11, nx + 8, y + 16, b, -1, C_OFF);
		const char *p = t->names;
		int32_t ny = y + 36;
		while (*p && ny < y + bh - 4) {
			const char *e = strchr(p, ' ');
			int32_t l = e ? (int32_t)(e - p) : (int32_t)strlen(p);
			mv_text(os, r12, nx + 8, ny, p, mv_text_fit(r12, p, l, NICKS_W - 14), nick_col(p));
			ny += ROW_H;
			p = e ? e + 1 : p + l;
		}
		show(nx, y, NICKS_W, bh);
	}
}
static void title(void)
{
	char b[120];
	struct irc_talk *t = C.t[C.cur];
	const char *what = !N.tid && !connected ? T(92, "not connected") : t ? t->name : "";
	snprintf(b, sizeof b, "%s — %s", T(0, "IRC Chat"), what);
	mv_win_title(w, b);
}
static void draw_all(void)               /* ui first (it paints the whole page, its field), then own drawing over it */
{
	mv_ui_draw(u);
	fill(0, 0, ww, wh, C_PAGE);
	draw_side();
	draw_talk();
	shown_list = C.list_gen;
	shown_cur = C.cur;
}
static void refresh(void)
{
	if (C.cur != shown_cur) {
		int was = shown_cur >= 0 && shown_cur < IRC_TALKS && C.t[shown_cur] && C.t[shown_cur]->kind == IRC_CHAN;
		shown_cur = C.cur;
		scroll = 0;
		irc_show(&C, C.cur);
		title();
		if (was != has_nicks()) { draw_all(); return; }
		draw_side();
		draw_talk();
		shown_list = C.list_gen;
		return;
	}
	struct irc_talk *t = C.t[C.cur];
	if (C.list_gen != shown_list) { shown_list = C.list_gen; draw_side(); if (has_nicks()) draw_talk(); }
	if (t && t->gen != shown_gen) draw_talk();
}

/* ---------------------------------------------------------------- «Подключение» */
static mv_win_t *dw;
static mv_ui_t *du;
static const char *d_pre;                /* opened by a channel of the menu: that one shown when joined */
static int32_t d_host, d_port, d_nick, d_pass, d_chans, d_tls, d_rem, d_ok, d_cancel;
static void dlg_close(void)
{
	if (du) mv_ui_free(du);
	if (dw) mv_win_close(dw);
	du = 0;
	dw = 0;
}
static void dlg_open(const char *pre)   /* pre: a channel of k_host: its server, port and the channel filled in */
{
	if (dw && !pre) return;
	dlg_close();
	d_pre = pre;
	int same = !irc_cmp(s_host, k_host), port = s_port, tls = s_tls;
	const char *host = s_host, *pw = s_pass;
	char chans[200];
	snprintf(chans, sizeof chans, "%s", s_chans);
	if (pre && !same) {                     /* another server: its password is not for this one */
		host = k_host;
		port = k_port;
		tls = 0;
		pw = "";
		snprintf(chans, sizeof chans, "%s", pre);
	} else if (pre) {
		size_t l = strlen(pre), at = strlen(chans);
		const char *p = chans;
		while ((p = strstr(p, pre)) && p[l] && p[l] != ' ' && p[l] != ',') p += l;
		if (!p) snprintf(chans + at, sizeof chans - at, "%s%s", at ? " " : "", pre);
	}
	const int32_t aw = 400, ah = 312;
	struct mv_win_new n = { sizeof n, T(1, "Connect"), MV_WIN_CENTER, MV_WIN_CENTER, aw, ah, MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_SHADOW,
	                        MV_FMT_RGB565, 255, 0, 0 };
	if (!(dw = mv_win_open(&n))) return;
	if (!(du = mv_ui_new(dw))) { dlg_close(); return; }
	struct mv_ui_item it = { .size = sizeof it };
	const char *labs[5] = { T(2, "Server:"), T(3, "Port:"), T(4, "Nick:"), T(12, "Password:"), T(5, "Channels:") };
	char ports[8];
	snprintf(ports, sizeof ports, "%d", port);
	const char *vals[5] = { host, ports, s_nick, pw, chans };
	int32_t *ids[5] = { &d_host, &d_port, &d_nick, &d_pass, &d_chans };
	for (int k = 0; k < 5; k++) {
		it.kind = MV_UI_LABEL; it.x = 15; it.y = 18 + 36 * k; it.w = 90; it.h = 0; it.text = labs[k]; it.flags = 0; it.max = 0;
		mv_ui_add(du, &it);
		it.kind = MV_UI_FIELD; it.x = 109; it.y = 12 + 36 * k; it.w = k == 1 ? 80 : aw - 128; it.text = vals[k];
		it.max = k == 1 ? 5 : k == 2 ? IRC_NICK - 1 : k == 0 ? 63 : k == 3 ? (int32_t)sizeof s_pass - 1 : 199;
		it.hint = k == 4 ? "#channel #other" : 0;
		it.flags = k == 3 ? MV_UI_SECRET : 0;
		*ids[k] = mv_ui_add(du, &it);
		it.hint = 0;
	}
	it.kind = MV_UI_CHECK; it.x = 109; it.y = 194; it.flags = 0; it.w = aw - 120; it.text = T(6, "TLS (port 6697; slow to start)"); it.value = tls; it.max = 0;
	d_tls = mv_ui_add(du, &it);
	it.y = 218; it.text = T(7, "Remember (the password too)"); it.value = s_remember;
	d_rem = mv_ui_add(du, &it);
	it.kind = MV_UI_LABEL; it.x = 15; it.y = 246; it.w = aw - 30; it.text = T(8, "No nick yet? Register it: https://irc.karabas.uk/"); it.value = 0;
	mv_ui_add(du, &it);
	it.kind = MV_UI_BUTTON; it.y = ah - 38; it.x = aw - 14 - 120; it.w = 120; it.flags = MV_UI_DEFAULT; it.text = T(9, "Connect");
	d_ok = mv_ui_add(du, &it);
	it.x = aw - 14 - 120 - 10 - 100; it.w = 100; it.flags = MV_UI_CANCEL; it.text = T(10, "Cancel");
	d_cancel = mv_ui_add(du, &it);
	mv_ui_focus(du, C.denied ? d_pass : d_nick);
	mv_ui_draw(du);
}
static void dlg_ok(void)
{
	char b[200];
	mv_ui_text_get(du, d_host, b, sizeof b);
	char *h = b;
	while (*h == ' ') h++;
	h[strcspn(h, " ")] = 0;
	if (!*h) { mv_ui_focus(du, d_host); return; }
	snprintf(s_host, sizeof s_host, "%s", h);
	mv_ui_text_get(du, d_port, b, sizeof b);
	int p = atoi(b);
	s_tls = mv_ui_get(du, d_tls) != 0;
	s_port = p > 0 && p < 65536 ? p : s_tls ? 6697 : 6667;
	mv_ui_text_get(du, d_nick, b, sizeof b);
	h = b;
	while (*h == ' ') h++;
	h[strcspn(h, " ")] = 0;
	if (!*h) { mv_ui_focus(du, d_nick); return; }
	snprintf(s_nick, sizeof s_nick, "%s", h);
	mv_ui_text_get(du, d_pass, s_pass, sizeof s_pass);
	mv_ui_text_get(du, d_chans, b, sizeof b);
	snprintf(s_chans, sizeof s_chans, "%s", b);
	s_remember = mv_ui_get(du, d_rem) != 0;
	if (s_remember) cfg_write();
	const char *pre = d_pre;
	dlg_close();
	net_start(1);
	if (pre) snprintf(C.join_show, sizeof C.join_show, "%s", pre);
	draw_all();
	mv_ui_focus(u, e_field);
}

/* ---------------------------------------------------------------- the menu */
enum { A_CONNECT = 1, A_OFF, A_QUIT, A_CUT, A_COPY, A_PASTE, A_JOIN, A_PART, A_TOPIC, A_CLOSE, A_HELP, A_ABOUT, A_PRE = 200 };
static struct mv_menu_item menu[32];
static int nmenu;
static unsigned menu_sig;
static void item(const char *t, uint32_t id, uint16_t fl, uint8_t lv, uint32_t key, uint32_t mods)
{
	struct mv_menu_item m = { t, id, fl, lv, 0, key, mods, 0, 0 };
	menu[nmenu++] = m;
}
static int at_home(void) { return connected && C.registered && !irc_cmp(N.host, k_host); }
static int pre_in(int k)                 /* in the k-th channel of k_host: its talk, else 0 */
{
	int i = at_home() ? irc_find(&C, PRE[k]) : -1;
	return i > 0 && C.t[i]->joined ? i : 0;
}
static unsigned menu_state(void)         /* what the menu depends on */
{
	unsigned s = (unsigned)(has_nicks() != 0) | (unsigned)(N.tid || again_at) << 1 | (unsigned)(C.cur != 0) << 2;
	for (int k = 0; k < NPRE; k++) s |= (unsigned)(pre_in(k) != 0) << (3 + k);
	return s;
}
static void menu_set(void)
{
	menu_sig = menu_state();
	nmenu = 0;
	item(T(20, "File"), 100, 0, 0, 0, 0);
	item(T(21, "Connect…"), A_CONNECT, 0, 1, 0x11, MV_MOD_CTRL);          /* Ctrl+N */
	item(T(22, "Disconnect"), A_OFF, N.tid || again_at ? 0 : MV_MENU_OFF, 1, 0, 0);
	item("", 101, MV_MENU_SEP, 1, 0, 0);
	item(T(23, "Close"), A_QUIT, 0, 1, 0x14, MV_MOD_CTRL);                 /* Ctrl+Q */
	item(T(24, "Edit"), 102, 0, 0, 0, 0);
	item(T(25, "Cut"), A_CUT, 0, 1, 0x1B, MV_MOD_CTRL);
	item(T(26, "Copy"), A_COPY, 0, 1, 0x06, MV_MOD_CTRL);
	item(T(27, "Paste"), A_PASTE, 0, 1, 0x19, MV_MOD_CTRL);
	item(T(28, "Channel"), 103, 0, 0, 0, 0);
	item(T(29, "Join…"), A_JOIN, 0, 1, 0x0D, MV_MOD_CTRL);                 /* Ctrl+J */
	item(T(30, "Leave"), A_PART, has_nicks() ? 0 : MV_MENU_OFF, 1, 0, 0);
	item(T(31, "Topic…"), A_TOPIC, has_nicks() ? 0 : MV_MENU_OFF, 1, 0, 0);
	item(T(32, "Close the talk"), A_CLOSE, C.cur ? 0 : MV_MENU_OFF, 1, 0x1A, MV_MOD_CTRL);   /* Ctrl+W */
	item("", 105, MV_MENU_SEP, 1, 0, 0);
	char head[72];
	snprintf(head, sizeof head, "%s:", k_host);
	item(head, 106, MV_MENU_OFF, 1, 0, 0);
	for (int k = 0; k < NPRE; k++) item(PRE[k], A_PRE + (uint32_t)k, pre_in(k) ? MV_MENU_CHECKED : 0, 1, 0, 0);
	item(T(33, "Help"), 104, 0, 0, 0, 0);
	item(T(34, "Commands"), A_HELP, 0, 1, 0x3A, 0);                         /* F1 */
	item(T(35, "About"), A_ABOUT, 0, 1, 0, 0);
	if (w) mv_win_menu(w, menu, (uint32_t)nmenu);
}
static void field_put(const char *s)
{
	mv_ui_text(u, e_field, s);
	mv_ui_focus(u, e_field);
}
static void help(void)
{
	const char *h[] = { T(50, "/join #channel [key] — join a channel"), T(51, "/part [message] — leave the channel"),
		T(52, "/msg nick text — a private message (its own talk)"), T(53, "/query nick — open a private talk"),
		T(54, "/me text — an action"), T(55, "/nick name — change the nick"), T(56, "/topic [text] — show or set the topic"),
		T(57, "/close — close the talk, /quit [message] — leave the server") };
	now_set();
	for (int k = 0; k < 8; k++) irc_add(&C, C.cur, IRC_L_SYS, 0, "%s", h[k]);
}
static void about(void)
{
	const char *const what[] = { T(37, "The channels of irc.karabas.uk and other servers"), 0 };
	mv_about_show(&(struct mv_about){ .title = T(35, "About"), .name = T(0, "IRC Chat"), .version = T(38, "Version %s"), .what = what });
}
static void pre_go(int k)                /* a channel of k_host: shown, joined, or «Подключение» for it */
{
	int i = pre_in(k);
	if (i) { irc_show(&C, i); return; }
	if (!at_home()) { dlg_open(PRE[k]); return; }
	char b[80];
	snprintf(b, sizeof b, "/join %s", PRE[k]);
	now_set();
	irc_input(&C, b);
}
static void act(uint32_t id)
{
	if (id >= A_PRE && id < A_PRE + (uint32_t)NPRE) pre_go((int)(id - A_PRE));
	switch (id) {
	case A_CONNECT:
		if (again_at) { again_at = 0; net_start(0); break; }   /* «Подключить сейчас» while waiting to reconnect */
		dlg_open(0);
		break;
	case A_OFF:
		user_off = 1;
		again_at = 0;
		if (connected) { now_set(); out_line(0, "QUIT :Malvina IRC"); }
		net_stop(connected);
		now_set();
		irc_lost(&C, T(88, "× disconnected"));
		title();
		break;
	case A_QUIT: quit = 1; break;
	case A_CUT: mv_ui_edit(u, MV_UI_CUT); break;
	case A_COPY: mv_ui_edit(u, MV_UI_COPY); break;
	case A_PASTE: mv_ui_edit(u, MV_UI_PASTE); break;
	case A_JOIN: field_put("/join #"); break;
	case A_PART: field_put("/part"); break;
	case A_TOPIC: field_put("/topic "); break;
	case A_CLOSE: now_set(); irc_input(&C, "/close"); break;
	case A_HELP: help(); break;
	case A_ABOUT: about(); break;
	}
	refresh();
	menu_set();
}

/* ---------------------------------------------------------------- the line typed */
static void send_line(void)
{
	char b[600];
	mv_ui_text_get(u, e_field, b, sizeof b);
	if (!b[0]) return;
	now_set();
	if (!strcmp(b, "/quit") || !strncmp(b, "/quit ", 6)) user_off = 1, again_at = 0;
	int r = irc_input(&C, b);
	(void)r;
	mv_ui_text(u, e_field, "");
	scroll = 0;
	refresh();
	draw_talk();
	menu_set();
}
static int ncase(const char *a, const char *b, size_t n)        /* 0: the same n bytes, without ASCII case */
{
	for (; n; n--, a++, b++) {
		int x = (unsigned char)*a, y = (unsigned char)*b;
		if (x >= 'A' && x <= 'Z') x += 32;
		if (y >= 'A' && y <= 'Z') y += 32;
		if (x != y || !x) return x - y;
	}
	return 0;
}
static void complete(void)                      /* Tab: the last word to a nick of the channel ("nick: " at the start) */
{
	struct irc_talk *t = C.t[C.cur];
	if (!t || t->kind == IRC_SRV) return;
	char b[600];
	int32_t n = mv_ui_text_get(u, e_field, b, sizeof b);
	if (n < 0) return;
	n = (int32_t)strlen(b);
	int32_t s = n;
	while (s > 0 && b[s - 1] != ' ') s--;
	if (s == n) return;
	const char *w0 = b + s;
	size_t wl = (size_t)(n - s);
	const char *cand = t->kind == IRC_PRIV ? t->name : 0;
	char one[IRC_NICK];
	if (t->kind == IRC_CHAN) {
		for (const char *p = t->names; *p;) {
			const char *e = strchr(p, ' ');
			size_t l = e ? (size_t)(e - p) : strlen(p);
			const char *q = p;
			while (*q == '@' || *q == '+' || *q == '%' || *q == '~' || *q == '&') q++;
			size_t ql = l - (size_t)(q - p);
			if (ql >= wl && ql < sizeof one && !ncase(q, w0, wl) && irc_cmp(q, C.nick)) {
				memcpy(one, q, ql);
				one[ql] = 0;
				cand = one;
				break;
			}
			if (!e) break;
			p = e + 1;
		}
	} else if (cand && ncase(cand, w0, wl)) cand = 0;
	if (!cand) return;
	snprintf(b + s, sizeof b - (size_t)s, "%s%s", cand, s == 0 ? ": " : " ");
	mv_ui_text(u, e_field, b);
}
static void go_talk(int d)                      /* the next / previous in the side list */
{
	order();
	int k = 0;
	while (k < ntalks && talks_order[k] != C.cur) k++;
	k = (k + d + ntalks) % ntalks;
	irc_show(&C, talks_order[k]);
	refresh();
	menu_set();
}

/* ---------------------------------------------------------------- the window */
static void build(void)
{
	struct mv_ui_item it = { .size = sizeof it };
	it.kind = MV_UI_FIELD; it.x = SIDE_W + 10; it.y = CH - 36; it.w = CW - SIDE_W - 20; it.h = 0;
	it.flags = MV_UI_WIDE | MV_UI_BOTTOM; it.max = 450; it.text = ""; it.hint = T(11, "/join #channel, /msg nick text, /me …");
	e_field = mv_ui_add(u, &it);
}
static void resize(int32_t nw, int32_t nh)
{
	if (os) mv_surface_free(os);
	ww = nw;
	wh = nh;
	os = mv_surface_new((uint32_t)ww, (uint32_t)wh, MV_FMT_RGB565, 0);
}
static uint32_t due(void)
{
	uint32_t t = u ? mv_ui_timeout(u) : MV_FOREVER, d = N.tid ? 50000 : again_at ? 250000 : MV_FOREVER;
	return t < d ? t : d;
}
static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&r11, 0, 11, 0);
	th_font(&r12, 0, 12, 0);
	th_font(&b12, 0, 12, MV_FONT_BOLD);
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
}
int main(int argc, char **argv)
{
	l10n_cat = mv_cat_open("irc");
	texts();
	cfg_read();
	const char *e = mv_getenv("IRC_RECONNECT");
	if (e && atoi(e) > 0) again_s = (uint32_t)atoi(e);
	if ((e = mv_getenv("IRC_CLOCK")) && strlen(e) == 5) fixed_clock = e;
	if ((e = mv_getenv("IRC_HOME"))) {
		snprintf(k_host, sizeof k_host, "%s", e);
		char *pt = strchr(k_host, ':');
		if (pt) { *pt++ = 0; k_port = atoi(pt); }
	}
	th_take();
	fonts();
	irc_init(&C, s_host, s_nick, s_chans, out_line, 0);
	now_set();
	struct mv_win_new n = { sizeof n, T(0, "IRC Chat"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR | MV_WIN_RESIZE,
	                        MV_FMT_RGB565, 255, 560, 320 };
	if (!(w = mv_win_open(&n)) || !(u = mv_ui_new(w))) return 1;
	resize(CW, CH);
	menu_set();
	build();
	title();
	draw_all();
	if (argc > 1 && !strncmp(argv[1], "irc://", 6)) {      /* irc://server[:port][/channel]: at once, no dialog */
		char b[200];
		snprintf(b, sizeof b, "%s", argv[1] + 6);
		char *ch = strchr(b, '/');
		if (ch) { *ch++ = 0; if (*ch) snprintf(s_chans, sizeof s_chans, "%s%s", *ch == '#' ? "" : "#", ch); }
		char *pt = strrchr(b, ':');
		if (pt) { *pt++ = 0; s_port = atoi(pt) > 0 ? atoi(pt) : s_port; }
		if (*b && irc_cmp(b, s_host)) {         /* another server: not our password to it */
			s_pass[0] = 0;
			snprintf(s_host, sizeof s_host, "%s", b);
		}
		net_start(1);
		draw_all();
		mv_ui_focus(u, e_field);
	} else dlg_open(0);
	struct mv_event ev = { .size = sizeof ev };
	struct mv_ui_act a = { .size = sizeof a };
	while (!quit) {
		int got = mv_event(&ev, due()) == 1;
		if (th_new()) { fonts(); mv_ui_draw(u); draw_all(); }
		net_poll();
		if (again_at && mv_time_us() >= again_at) { again_at = 0; net_start(0); refresh(); }
		if (N.tid && N.stage == 4 && in_r >= 0) {      /* ended: what it sent read first (net_poll), then said */
			struct mv_pollfd p = { in_r, MV_POLL_IN, 0 };
			if (mv_poll(&p, 1, 0) <= 0) lost();
		}
		if (!got) {
			if (mv_ui_event(u, 0, &a) == 1 && a.id == e_field && a.what == MV_UI_ENTER) send_line();
			if (du && mv_ui_event(du, 0, &a) == 1) { if (a.id == d_ok) dlg_ok(); else if (a.id == d_cancel) dlg_close(); }
			refresh();
			if (menu_state() != menu_sig) menu_set();
			continue;
		}
		if (dw && ev.win == dw) {
			if (ev.type == MV_EV_CLOSE) { dlg_close(); continue; }
			if (mv_ui_event(du, &ev, &a) == 1) {
				if (a.what == MV_UI_PRESS && a.id == d_ok) dlg_ok();
				else if (a.what == MV_UI_PRESS && a.id == d_cancel) dlg_close();
				else if (a.what == MV_UI_ENTER) dlg_ok();
			}
			continue;
		}
		if (ev.win != w) { if (mv_ui_event(u, &ev, &a) == 1) {} continue; }   /* its alert */
		switch (ev.type) {
		case MV_EV_CLOSE: quit = 1; break;
		case MV_EV_MENU: act(ev.key); break;
		case MV_EV_RESIZE:
			resize(ev.w, ev.h);
			mv_ui_event(u, &ev, &a);
			draw_all();
			break;
		case MV_EV_KEY_DOWN: {
			uint32_t k = ev.key, m = ev.mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI);
			if (k == 0x2B && !m) { complete(); break; }                       /* Tab */
			if ((k == 0x4B || k == 0x4E) && !m) {                             /* PgUp / PgDn: half the talk */
				int32_t x, y, bw, bh;
				talk_box(&x, &y, &bw, &bh);
				int32_t half = (bh - 8) / ROW_H / 2;
				scroll += k == 0x4B ? half : -half;
				if (scroll < 0) scroll = 0;
				draw_talk();
				break;
			}
			if ((k == 0x4B || k == 0x4E) && m == MV_MOD_CTRL) { go_talk(k == 0x4B ? -1 : 1); break; }
			if (m == MV_MOD_ALT && k >= 0x1E && k <= 0x26) {                  /* Alt+1..9 */
				order();
				int i = (int)(k - 0x1E);
				if (i < ntalks) { irc_show(&C, talks_order[i]); refresh(); menu_set(); }
				break;
			}
			if (mv_ui_event(u, &ev, &a) == 1 && a.id == e_field && a.what == MV_UI_ENTER) send_line();
			break;
		}
		case MV_EV_WHEEL: {
			scroll += ev.dy > 0 ? 3 : -3;
			if (scroll < 0) scroll = 0;
			draw_talk();
			break;
		}
		case MV_EV_BUTTON_DOWN:
			if (ev.button == 1 && ev.x < SIDE_W) {
				order();
				int k = (ev.y - 8) / 24;
				if (ev.y >= 8 && k < ntalks) { irc_show(&C, talks_order[k]); refresh(); menu_set(); }
				mv_ui_focus(u, e_field);
				break;
			}
			if (mv_ui_event(u, &ev, &a) == 1 && a.id == e_field && a.what == MV_UI_ENTER) send_line();
			break;
		default:
			if (mv_ui_event(u, &ev, &a) == 1 && a.id == e_field && a.what == MV_UI_ENTER) send_line();
		}
		refresh();
		if (menu_state() != menu_sig) menu_set();
	}
	if (connected) out_line(0, "QUIT :Malvina IRC");
	user_off = 1;
	dlg_close();
	net_stop(1);
	irc_free(&C);
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
