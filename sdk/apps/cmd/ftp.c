/* ftp HOST [PORT] (Н1.6, after the first set): an FTP client, passive mode only (the module takes no connections),
 * binary transfers (TYPE I). Commands, a line each from stdin (the terminal, or a pipe / a file):
 *   user NAME            log in as NAME (the password asked, not shown); at the start: anonymous
 *   ls [PATH], dir [PATH]  the list (NLST / LIST)     cd PATH, pwd, cdup
 *   get REMOTE [LOCAL]   download                    put LOCAL [REMOTE]   upload
 *   del NAME, mkdir NAME, rmdir NAME                 quote LINE (sent as it is)
 * A name with spaces: the rest of the line (cd, del, mkdir, rmdir, ls, dir), or in "quotes" (get, put: two names).
 * The protocol: apps/common/ftpcore.c.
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
#include "ftpcore.h"

#define USAGE "ftp HOST [PORT]"

static struct ftp F;
static int lost;                        /* the control connection gone: the end */
static int quiet;                       /* replies not shown (get's SIZE) */

static void say(void *c, const char *l)
{
	static int greeted;
	(void)c;
	if (!greeted) outf("Connected to %s.\n", F.host);
	greeted = 1;
	if (!quiet) { outf("%s\n", l); out_flush(); }
}
static int broke(void *c) { (void)c; return cmd_break(); }
/* what the core gave: below 0 said (a refusal: the server's own line is on the screen), the connection lost noted */
static int told(const char *verb, int r)
{
	if (r >= 0) return r;
	if (r == FTP_STOP) cmd_stop();
	if (r == FTP_BAD) { errs(verb, "too long"); return -1; }
	if (r == FTP_NOHOST) errs(F.host, F.err == EAI_NONAME ? "not found" : gai_strerror(F.err));
	else if (r == FTP_NOLINK) err(F.host, F.err);
	else if (r == FTP_LOST) { if (F.err) err(F.host, F.err); else errs(F.host, "the connection closed"); }
	else if (r == FTP_NO && !strcmp(verb, "PASV")) errs(verb, "refused");
	if (F.fd < 0) lost = 1;
	return -1;
}
static int send_cmd(const char *verb, const char *arg) { return told(verb, ftp_cmd(&F, verb, arg)); }

static int show(void *c, const char *b, size_t n) { (void)c; out(b, n); return 0; }
static int keep(void *c, const char *b, size_t n)
{
	while (n) {
		ssize_t m = write(*(int *)c, b, n);
		if (m <= 0) { err("write", errno); return 1; }
		b += m;
		n -= (size_t)m;
	}
	return 0;
}
static long load(void *c, char *b, size_t n)
{
	ssize_t k = cmd_read(*(int *)c, b, n);
	if (k < 0) err("read", errno);
	return (long)k;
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
	ftp_init(&F);
	if (snprintf(F.host, sizeof F.host, "%s", argv[i]) >= (int)sizeof F.host) return errs(argv[i], "too long");
	snprintf(F.port, sizeof F.port, "%s", argc - i == 2 ? argv[i + 1] : "21");
	F.tick = broke;
	F.say = say;
	int c0 = ftp_open(&F);
	if (c0) { if (c0 != FTP_NO) told("connect", c0); return 1; }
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
		else if (!strcmp(v, "ls") || !strcmp(v, "dir")) { r = told("PASV", (int)ftp_get(&F, v[0] == 'l' ? "NLST" : "LIST", a[1], show, 0, -1)); out_flush(); }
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
			if ((want = ftp_size(&F, a[1])) < -1) { told("SIZE", (int)(want + 100)); want = -1; }
			quiet = 0;
			if (lost) { close(f); unlink(to); break; }
			long long k = ftp_get(&F, "RETR", a[1], keep, &f, want);
			if (k < 0) told("RETR", (int)k);
			else if (F.took) outf("(all %lld bytes came: taken)\n", k);
			if (close(f) < 0 && k >= 0) { err(to, errno); k = -1; }
			if (k < 0) unlink(to);          /* not there / cut: no file (or a part) left */
			if (k >= 0) stats(k, t0);
			r = k;
		} else if (!strcmp(v, "put") && a[1]) {
			int f = open(a[1], O_RDONLY);
			if (f < 0) { err(a[1], errno); continue; }
			long long k = ftp_put(&F, a[2] ? a[2] : base(a[1]), load, &f);
			if (k < 0) told("STOR", (int)k);
			close(f);
			if (k >= 0) stats(k, t0);
			r = k;
		} else { errs(v, "not a command (help: the list)"); continue; }
		(void)r;
		out_flush();
		if (lost) return 1;
	}
	if (!lost) send_cmd("QUIT", 0);
	ftp_close(&F, 0);
	out_flush();
	return lost;
}
