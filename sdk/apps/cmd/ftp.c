/* ftp HOST [PORT] (Н1.6, after the first set): an FTP client, passive mode only (the module takes no connections),
 * binary transfers (TYPE I). Commands, a line each from stdin (the terminal, or a pipe / a file):
 *   user NAME            log in as NAME (the password asked, not shown); at the start: anonymous
 *   ls [PATH], dir [PATH]  the list (NLST / LIST)     cd PATH, pwd, cdup
 *   get REMOTE [LOCAL]   download                    put LOCAL [REMOTE]   upload
 *   del NAME, mkdir NAME, rmdir NAME                 quote LINE (sent as it is)
 * A name with spaces: the rest of the line (cd, del, mkdir, rmdir, ls, dir), or in "quotes" (get, put: two names).
 * The data connection goes to the control connection's host (the port from PASV's answer, its address not used: a
 * server behind NAT names its own private one).
 *   help, quit (or stdin's end)
 * The server's answers are shown as they come ("230 Logged in."). Exit 0: quit, 1: the connection lost. */
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <termios.h>
#include <unistd.h>
#include "cmd.h"
#include "exec.h"

#define USAGE "ftp HOST [PORT]"

static int cfd = -1;                    /* the control connection */
static const char *host;
static char rb[512];                    /* the control connection's bytes not used yet */
static size_t rn;
static char last[512];                  /* the last reply's last line */
static int lost;                        /* the control connection gone: the end */
static int quiet;                       /* replies not shown (get's SIZE) */

static int dial(const char *h, const char *port)
{
	struct addrinfo hi = { 0 }, *ai = 0;
	hi.ai_family = AF_INET;
	hi.ai_socktype = SOCK_STREAM;
	int e = getaddrinfo(h, port, &hi, &ai);
	if (cmd_break()) cmd_stop();
	if (e) { errs(h, e == EAI_NONAME ? "not found" : gai_strerror(e)); return -1; }
	int fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0) { freeaddrinfo(ai); err("a socket", errno); return -1; }
	if (connect(fd, ai->ai_addr, ai->ai_addrlen) < 0) {
		int k = errno;
		freeaddrinfo(ai);
		close(fd);
		if (k == EINTR) cmd_stop();
		err(h, k);
		return -1;
	}
	freeaddrinfo(ai);
	return fd;
}

/* a line of the control connection (CR LF cut); 0: closed */
static int ctl_line(char *b, size_t n)
{
	for (;;) {
		char *e = memchr(rb, '\n', rn);
		if (e) {
			size_t k = (size_t)(e - rb);
			size_t c = k < n - 1 ? k : n - 1;
			memcpy(b, rb, c);
			b[c] = 0;
			if (c && b[c - 1] == '\r') b[c - 1] = 0;
			memmove(rb, e + 1, rn - k - 1);
			rn -= k + 1;
			return 1;
		}
		if (rn == sizeof rb) rn = 0;    /* a line too long: dropped */
		ssize_t r = cmd_read(cfd, rb + rn, sizeof rb - rn);
		if (r <= 0) return 0;
		rn += (size_t)r;
	}
}
/* a reply (all its lines shown): its code, -1 the connection lost */
static int reply(void)
{
	char l[512];
	if (!ctl_line(l, sizeof l)) { errs(host, "the connection closed"); lost = 1; return -1; }
	if (!quiet) outf("%s\n", l);
	int code = atoi(l);
	if (strlen(l) > 3 && l[3] == '-') {     /* "123-" ... "123 " */
		char end[5];
		memcpy(end, l, 3);
		end[3] = ' ';
		end[4] = 0;
		do {
			if (!ctl_line(l, sizeof l)) { errs(host, "the connection closed"); lost = 1; return -1; }
			if (!quiet) outf("%s\n", l);
		} while (strncmp(l, end, 4));
	}
	snprintf(last, sizeof last, "%s", l);
	out_flush();
	return code;
}
static int send_cmd(const char *verb, const char *arg)
{
	char b[600];
	int n = snprintf(b, sizeof b, arg ? "%s %s\r\n" : "%s\r\n", verb, arg);
	if (n >= (int)sizeof b) { errs(verb, "too long"); return -2; }
	for (int w = 0; w < n;) {
		ssize_t k = send(cfd, b + w, (size_t)(n - w), 0);
		if (k <= 0) { err(host, errno); lost = 1; return -1; }
		w += (int)k;
	}
	return reply();
}

/* PASV: the data connection; -1 failed (said) */
static int pasv(void)
{
	int c = send_cmd("PASV", 0);
	if (c != 227) { if (c > 0) errs("PASV", "refused"); return -1; }
	const char *p = strchr(last, '(');
	unsigned a[6];
	if (!p || sscanf(p + 1, "%u,%u,%u,%u,%u,%u", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]) != 6) { errs("PASV", "no address in the answer"); return -1; }
	char port[8];
	snprintf(port, sizeof port, "%u", a[4] * 256 + a[5]);
	return dial(host, port);
}

/* a transfer: verb arg over a data connection; to fd out (download) or from fd in (upload); bytes, -1 failed.
 * want: the size SIZE gave (-1 none): a download ended by 426 with all of it came is taken (the ESP8266 in its
 * passive receive closes a link with bytes still kept in it by a reset, not a FIN: a server may call it a failure) */
static long long xfer(const char *verb, const char *arg, int out_fd, int in_fd, long long want)
{
	int d = pasv();
	if (d < 0) return -1;
	int c = send_cmd(verb, arg);
	if (c != 150 && c != 125) { close(d); return -1; }
	static char b[1460];
	long long n = 0;
	int bad = 0;
	if (in_fd >= 0) {
		for (;;) {
			ssize_t k = cmd_read(in_fd, b, sizeof b);
			if (k < 0) { err("read", errno); bad = 1; break; }
			if (!k) break;
			for (ssize_t w = 0; w < k;) {
				ssize_t m = send(d, b + w, (size_t)(k - w), 0);
				if (m <= 0) { err(host, errno); bad = 1; break; }
				w += m;
			}
			if (bad) break;
			n += k;
		}
	} else {
		for (;;) {
			ssize_t k = cmd_read(d, b, sizeof b);
			if (k < 0) { err(host, errno); bad = 1; break; }
			if (!k) break;
			if (out_fd == 1) { out(b, (size_t)k); continue; }
			for (ssize_t w = 0; w < k;) {
				ssize_t m = write(out_fd, b + w, (size_t)(k - w));
				if (m <= 0) { err("write", errno); bad = 1; break; }
				w += m;
			}
			if (bad) break;
			n += k;
		}
		out_flush();
	}
	close(d);
	c = reply();
	if (!bad && c == 426 && want >= 0 && n == want) {
		outf("(all %lld bytes came: taken)\n", n);
		return n;
	}
	return bad || c < 200 || c >= 300 ? -1 : n;
}

static void stats(long long n, uint64_t t0)
{
	uint64_t ms = (mv_time_us() - t0) / 1000;
	outf("%lld bytes in %lu.%lu s\n", n, (unsigned long)(ms / 1000), (unsigned long)(ms / 100 % 10));
}

static int ask(const char *prompt, char *b, size_t n, int hide)
{
	outs(prompt);
	out_flush();
	struct termios t0, t;
	int raw = hide && tcgetattr(0, &t0) == 0;
	if (raw) { t = t0; t.c_lflag &= ~(tcflag_t)ECHO; tcsetattr(0, TCSANOW, &t); }
	size_t k = 0;
	int got = 0;
	for (;;) {
		char c;
		ssize_t r = cmd_read(0, &c, 1);
		if (r <= 0) break;
		got = 1;
		if (c == '\n') break;
		if (c != '\r' && k < n - 1) b[k++] = c;
	}
	b[k] = 0;
	if (raw) { tcsetattr(0, TCSANOW, &t0); outs("\n"); }
	return got;
}

static int login(const char *user)
{
	int c = send_cmd("USER", user);
	if (c == 331) {
		char pw[80];
		if (!strcmp(user, "anonymous")) strcpy(pw, "malvina@");
		else if (!ask("Password: ", pw, sizeof pw, 1)) return -1;
		c = send_cmd("PASS", pw);
		memset(pw, 0, sizeof pw);
	}
	if (c < 0) return -1;
	if (c == 230 && send_cmd("TYPE", "I") < 0) return -1;
	return c == 230 ? 0 : 1;
}

/* the next word of *s ("quoted" may have spaces), its rest after it; 0 none */
static char *word(char **s)
{
	char *p = *s;
	while (*p == ' ' || *p == '\t') p++;
	if (!*p) { *s = p; return 0; }
	char *w = p;
	if (*p == '"') {
		w = ++p;
		while (*p && *p != '"') p++;
	} else while (*p && *p != ' ' && *p != '\t') p++;
	if (*p) *p++ = 0;
	*s = p;
	return w;
}
static char *rest(char *s)                      /* the rest of the line: one name (spaces kept), quotes taken off */
{
	while (*s == ' ' || *s == '\t') s++;
	size_t n = strlen(s);
	while (n && (s[n - 1] == ' ' || s[n - 1] == '\t')) s[--n] = 0;
	if (n >= 2 && s[0] == '"' && s[n - 1] == '"') { s[n - 1] = 0; s++; }
	return *s ? s : 0;
}
static const char *base(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }

int main(int argc, char **argv)
{
	cmd_name = "ftp";
	unsigned char on[128] = { 0 };
	char *val[128] = { 0 };
	int i = cmd_opts(argc, argv, "", USAGE, on, val);
	if (argc - i < 1 || argc - i > 2) cmd_usage(USAGE);
	host = argv[i];
	cfd = dial(host, argc - i == 2 ? argv[i + 1] : "21");
	if (cfd < 0) return 1;
	outf("Connected to %s.\n", host);
	if (reply() != 220) return 1;
	if (login("anonymous") < 0 && lost) return 1;
	char l[300];
	while (ask("ftp> ", l, sizeof l, 0)) {
		char *a[3] = { 0, 0, 0 }, *s = l;
		if (!(a[0] = word(&s))) continue;
		if (!strcmp(a[0], "get") || !strcmp(a[0], "put")) { a[1] = word(&s); a[2] = word(&s); }
		else a[1] = rest(s);                    /* one name with its spaces (quote: the line) */
		long long r = 0;
		uint64_t t0 = mv_time_us();
		const char *v = a[0];
		if (!strcmp(v, "quit") || !strcmp(v, "bye") || !strcmp(v, "exit")) break;
		else if (!strcmp(v, "help") || !strcmp(v, "?"))
			outs("user NAME, ls [PATH], dir [PATH], cd PATH, cdup, pwd, get REMOTE [LOCAL], put LOCAL [REMOTE],\n"
			     "del NAME, mkdir NAME, rmdir NAME, quote LINE, quit\n");
		else if (!strcmp(v, "user") && a[1]) r = login(a[1]);
		else if (!strcmp(v, "ls") || !strcmp(v, "dir")) r = xfer(v[0] == 'l' ? "NLST" : "LIST", a[1], 1, -1, -1);
		else if (!strcmp(v, "cd") && a[1]) r = send_cmd("CWD", a[1]);
		else if (!strcmp(v, "cdup")) r = send_cmd("CDUP", 0);
		else if (!strcmp(v, "pwd")) r = send_cmd("PWD", 0);
		else if (!strcmp(v, "del") && a[1]) r = send_cmd("DELE", a[1]);
		else if (!strcmp(v, "mkdir") && a[1]) r = send_cmd("MKD", a[1]);
		else if (!strcmp(v, "rmdir") && a[1]) r = send_cmd("RMD", a[1]);
		else if (!strcmp(v, "quote") && a[1]) r = send_cmd(a[1], 0); else if (!strcmp(v, "get") && a[1]) {
			const char *to = a[2] ? a[2] : base(a[1]);
			int f = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0644);
			if (f < 0) { err(to, errno); continue; }
			long long want = -1;
			quiet = 1;
			if (send_cmd("SIZE", a[1]) == 213 && strlen(last) > 4) want = atoll(last + 4);
			quiet = 0;
			if (lost) { close(f); unlink(to); break; }
			long long k = xfer("RETR", a[1], f, -1, want);
			if (close(f) < 0 && k >= 0) { err(to, errno); k = -1; }
			if (k < 0) unlink(to);          /* not there / cut: no file (or a part) left */
			if (k >= 0) stats(k, t0);
			r = k;
		} else if (!strcmp(v, "put") && a[1]) {
			int f = open(a[1], O_RDONLY);
			if (f < 0) { err(a[1], errno); continue; }
			long long k = xfer("STOR", a[2] ? a[2] : base(a[1]), -1, f, -1);
			close(f);
			if (k >= 0) stats(k, t0);
			r = k;
		} else { errs(v, "not a command (help: the list)"); continue; }
		(void)r;
		out_flush();
		if (lost) { close(cfd); return 1; }
	}
	if (!lost) send_cmd("QUIT", 0);
	close(cfd);
	out_flush();
	return lost;
}
