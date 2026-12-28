/* ssh [-tT] [-p PORT] [-l USER] [USER@]HOST [COMMAND...] (О70.4): a client of SSH 2 (common/sshcore.c says what it speaks) over the ESP8266.
 * Without COMMAND: the server's shell in this terminal, raw (Ctrl+C goes there too); Enter then ~. ends it, ~~ sends a ~. With COMMAND: its output
 * (stderr to stderr), its input is ours; no terminal there unless -t. The password: typed unseen; stdin not a terminal: its first line.
 * The server's key is asked about once and kept in HOSTS; another one later: refused. Exit: the command's code, 255 an error. */
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <termios.h>
#include <unistd.h>
#include "bearssl.h"
#include "exec.h"
#include "cmd.h"
#include "sshcore.h"

#define USAGE "ssh [-tT] [-p PORT] [-l USER] [USER@]HOST [COMMAND...]"
#define HOSTS "/disk/System/Settings/ssh_hosts.cfg"      /* a line each: host:port kind SHA256:fingerprint */
#define SEED "/disk/System/random.seed"                 /* lib tls has it too: never the same start twice */
#define BAD 255

static struct ssh S;
static int fd = -1, pty, break_;
static char user[64], host[128], at[140];
static br_hmac_drbg_context G;
static struct termios t0;
static int raw_on;

static void raw(int on)
{
	if (on) {
		if (tcgetattr(0, &t0) != 0) return;
		struct termios t = t0;
		t.c_lflag &= ~(tcflag_t)(ICANON | ECHO | ISIG);
		t.c_cc[VMIN] = 1;
		t.c_cc[VTIME] = 0;
		raw_on = tcsetattr(0, TCSANOW, &t) == 0;
	} else if (raw_on) {
		tcsetattr(0, TCSANOW, &t0);
		raw_on = 0;
	}
}
static void note(const char *p) { out_flush(); write(2, p, strlen(p)); }
static void bye(int code)
{
	raw(0);
	out_flush();
	if (fd >= 0) close(fd);
	memset(&S, 0, sizeof S);
	_exit(code);
}
static size_t slurp(const char *path, char *b, size_t n)
{
	int f = open(path, O_RDONLY);
	ssize_t k, m = 0;
	while (f >= 0 && (size_t)m < n && (k = read(f, b + m, n - (size_t)m)) > 0) m += k;
	if (f >= 0) close(f);
	return (size_t)m;
}
static void seed(void)
{
	uint8_t b[32 + 32 + 32 + 8 + 4] = { 0 }, h[32];
	uint64_t us = mv_time_us();
	mv_entropy(b, 32);
	slurp(SEED, (char *)b + 32, 32);
	uint32_t c = mv_entropy(b + 64, 32);
	memcpy(b + 96, &us, 8);
	memcpy(b + 104, &c, 4);
	br_hmac_drbg_init(&G, &br_sha256_vtable, b, sizeof b);
	br_hmac_drbg_generate(&G, h, sizeof h);         /* the next seed: none of this one is read from it */
	int f = open(SEED, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (f >= 0) { write(f, h, sizeof h); close(f); }
	memset(b, 0, sizeof b);
}

/* ---------------------------------------------------------------- what the core asks for */
static int c_send(void *c, const void *b, size_t n)
{
	const char *p = b;
	(void)c;
	while (n) {
		ssize_t k = send(fd, p, n, 0);
		if (k < 0 && errno == EINTR && !cmd_break()) continue;
		if (k <= 0) return -1;
		p += k;
		n -= (size_t)k;
	}
	return 0;
}
static long c_recv(void *c, void *p, size_t n)
{
	(void)c;
	for (;;) {
		ssize_t k = recv(fd, p, n, 0);
		if (k >= 0 || errno != EINTR) return (long)k;
		if (cmd_break()) { break_ = 1; return -1; }
	}
}
static void c_rnd(void *c, void *p, size_t n) { (void)c; br_hmac_drbg_generate(&G, p, n); }
static void c_say(void *c, const char *p, size_t n) { (void)c; out_flush(); write(2, p, n); }
static void c_data(void *c, int err, const uint8_t *p, size_t n) { (void)c; if (err && !pty) { out_flush(); write(2, p, n); } else out(p, n); }
static int line(char *b, size_t n, int echo)    /* from stdin, a byte at a time: what follows is the command's */
{
	struct termios t, u;
	int tty = tcgetattr(0, &t) == 0, got = 0;
	size_t k = 0;
	char ch;
	if (tty && !echo) { u = t; u.c_lflag &= ~(tcflag_t)ECHO; tcsetattr(0, TCSANOW, &u); }
	for (;;) {
		ssize_t r = read(0, &ch, 1);
		if (r < 0 && errno == EINTR) { if (!cmd_break()) continue; break_ = 1; break; }
		if (r <= 0) break;
		got = 1;
		if (ch == '\n') break;
		if (ch != '\r' && k + 1 < n) b[k++] = ch;
	}
	b[k] = 0;
	if (tty && !echo) { tcsetattr(0, TCSANOW, &t); note("\n"); }
	return got && !break_ ? (int)k : -1;
}
static int c_ask(void *c, const char *prompt, char *b, size_t n, int echo)
{
	char w[200];
	(void)c;
	if (!*prompt) { snprintf(w, sizeof w, "%s@%s's password: ", user, host); prompt = w; }
	note(prompt);
	return line(b, n, echo);
}
static char hosts[8192];
static const char *known(const char *alg, size_t *n)    /* the fingerprint kept for this server; alg NULL: of any kind, *n its kind's place */
{
	size_t al = strlen(at), kl = alg ? strlen(alg) : 0;
	for (const char *l = hosts; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : 0) {
		if (strncmp(l, at, al) || l[al] != ' ') continue;
		const char *k = l + al + 1, *f = k + strcspn(k, " \r\n");
		if (*f != ' ') continue;
		if (!alg) { *n = (size_t)(f - k); return k; }
		if ((size_t)(f - k) != kl || strncmp(k, alg, kl)) continue;
		f++;
		*n = strcspn(f, " \r\n");
		return f;
	}
	return 0;
}
static int c_hostkey(void *c, const char *alg, const uint8_t fp[32])
{
	char f[60] = "SHA256:", w[400], a[8];
	size_t n;
	(void)c;
	ssh_b64(f + 7, fp, 32);
	const char *k = known(alg, &n), *kind = alg[0] == 'r' ? "RSA" : "ECDSA";
	if (k && n == strlen(f) && !strncmp(k, f, n)) return 0;
	if (k) {
		snprintf(w, sizeof w, "THE KEY OF %s HAS CHANGED: somebody may be between you and it, or it was installed anew.\n  it was  %.*s\n  it is   %s\n"
			"If you know why, delete its line in " HOSTS ".\n", at, (int)n, k, f);
		note(w);
		return 1;
	}
	if ((k = known(0, &n)) != 0) {                   /* the kind kept was asked for first: this server has none */
		snprintf(w, sizeof w, "THE KEY OF %s IS OF ANOTHER KIND: somebody may be between you and it, or it was installed anew.\n  it was  %.*s\n  it is   %s\n"
			"If you know why, delete its line in " HOSTS ".\n", at, (int)(n + 1 + strcspn(k + n + 1, " \r\n")), k, f);
		note(w);
		return 1;
	}
	snprintf(w, sizeof w, "%s is not known yet. Its %s key is\n  %s\nIs that its key? (yes / no) ", at, kind, f);
	note(w);
	if (line(a, sizeof a, 1) < 0 || (strcmp(a, "yes") && strcmp(a, "y"))) return 1;
	int o = open(HOSTS, O_WRONLY | O_CREAT | O_APPEND, 0644);
	int m = snprintf(w, sizeof w, "%s %s %s\n", at, alg, f);
	if (o < 0 || write(o, w, (size_t)m) != m) note("ssh: " HOSTS ": not written: the key will be asked about again\n");
	if (o >= 0) close(o);
	return 0;
}
static int failed(void)
{
	raw(0);
	out_flush();
	if (break_) { note("\n"); bye(130); }
	errs(host, S.err[0] ? S.err : "an error");
	bye(BAD);
	return 0;
}

int main(int argc, char **argv)
{
	cmd_name = "ssh";
	unsigned char on[128] = { 0 };
	char *val[128] = { 0 };
	int i = cmd_opts(argc, argv, "tTp:l:", USAGE, on, val);
	if (i >= argc) cmd_usage(USAGE);
	const char *h = strrchr(argv[i], '@'), *port = val['p'] ? val['p'] : "22";
	if (h) snprintf(user, sizeof user, "%.*s", (int)(h - argv[i]), argv[i]);
	if (val['l']) snprintf(user, sizeof user, "%s", val['l']);
	snprintf(host, sizeof host, "%s", h ? h + 1 : argv[i]);
	if (!host[0]) cmd_usage(USAGE);
	snprintf(at, sizeof at, "%s:%s", host, port);
	static char cmd[1400];
	size_t n = 0;
	for (int k = ++i; k < argc; k++) {
		size_t l = strlen(argv[k]);
		if (n + l + 2 > sizeof cmd) return errs("the command", "too long");
		if (n) cmd[n++] = ' ';
		memcpy(cmd + n, argv[k], l + 1);
		n += l;
	}
	pty = on['T'] ? 0 : on['t'] || (!cmd[0] && isatty(0));
	if (!user[0]) {
		note("login as: ");
		if (line(user, sizeof user, 1) <= 0) return 1;
	}

	struct addrinfo a = { 0 }, *ai = 0;
	a.ai_family = AF_INET;
	a.ai_socktype = SOCK_STREAM;
	int e = getaddrinfo(host, port, &a, &ai);
	if (cmd_break()) cmd_stop();
	if (e) { errs(host, e == EAI_NONAME ? "not found" : gai_strerror(e)); return BAD; }
	fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0) { freeaddrinfo(ai); err("a socket", errno); return BAD; }
	e = connect(fd, ai->ai_addr, ai->ai_addrlen) < 0 ? errno : 0;
	freeaddrinfo(ai);
	if (e == EINTR) cmd_stop();
	if (e) { err(host, e); return BAD; }

	seed();
	hosts[slurp(HOSTS, hosts, sizeof hosts - 1)] = 0;
	S.send = c_send; S.recv = c_recv; S.rnd = c_rnd; S.hostkey = c_hostkey; S.ask = c_ask; S.say = c_say; S.data = c_data;
	const char *k = known(0, &n);
	S.known = k && !strncmp(k, "ecdsa-", 6) ? "ecdsa-sha2-nistp256" : "rsa-sha2-256";
	if (isatty(2)) { note("Connected to "); note(host); note(", making the keys...\n"); }
	int rows = 24, cols = 80;
	struct winsize w;
	if (tcgetwinsize(1, &w) == 0 && w.ws_row > 2 && w.ws_col > 16) { rows = w.ws_row; cols = w.ws_col; }
	int r = ssh_start(&S);
	if (!r) r = ssh_login(&S, user);
	if (!r) r = ssh_session(&S, cmd[0] ? cmd : 0, pty ? "xterm-color" : 0, cols, rows, 0x7F);   /* Backspace of the terminal */
	if (r < 0) failed();
	if (pty) raw(1);

	static char b[1024], o[2048];
	size_t have = 0, from = 0;                      /* typed, not sent yet: the server's window is full */
	int in = 1, nl = 1, tilde = 0;           /* nl: after Enter, a ~ is ours */
	out_flush();
	while (!r) {
		struct pollfd p[2] = { { fd, POLLIN, 0 }, { 0, POLLIN, 0 } };
		int want = in && !have;
		int q = poll(p, want ? 2 : 1, pty ? 500 : -1);
		if (cmd_break() && !pty) { break_ = 1; ssh_bye(&S); failed(); }
		if (q < 0 && errno != EINTR) { err("poll", errno); bye(BAD); }
		if (pty && tcgetwinsize(1, &w) == 0 && w.ws_row > 2 && w.ws_col > 16 && (w.ws_row != rows || w.ws_col != cols)) {
			rows = w.ws_row; cols = w.ws_col;
			if (ssh_size(&S, cols, rows)) failed();
		}
		if (q > 0 && p[0].revents) {
			r = ssh_pump(&S);
			out_flush();
			if (r < 0) failed();
		}
		if (q > 0 && want && p[1].revents) {
			ssize_t got = read(0, b, sizeof b);
			if (got < 0 && errno == EINTR) continue;
			if (got <= 0) { in = 0; if (ssh_eof(&S)) failed(); continue; }
			from = have = 0;
			for (ssize_t j = 0; j < got; j++) {
				char c = b[j];
				if (pty && tilde) {
					tilde = 0;
					if (c == '.') { ssh_bye(&S); raw(0); outs("\nConnection closed.\n"); bye(0); }
					if (c != '~') o[have++] = '~';
				} else if (pty && nl && c == '~') { tilde = 1; continue; }
				o[have++] = c;
				nl = c == '\r' || c == '\n';
			}
		}
		while (have && !r) {
			long k2 = ssh_write(&S, o + from, have);
			if (k2 < 0) failed();
			if (!k2) break;
			from += (size_t)k2;
			have -= (size_t)k2;
		}
	}
	raw(0);
	out_flush();
	if (S.code < 0) { errs(host, S.err[0] ? S.err : "the connection is closed"); bye(BAD); }
	if (pty) { note("Connection to "); note(host); note(" closed.\n"); }
	bye(S.code);
}
