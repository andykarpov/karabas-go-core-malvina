/* telnet HOST [PORT] (Н1.6, after the first set): a client for the terminal (the module takes no connections).
 * The terminal raw: what is typed goes as it is (Ctrl+C too), Enter as CR LF; Ctrl+] then q ends it (Ctrl+] twice:
 * one ^] sent). Options (RFC 854-1073): TERMINAL-TYPE "VT100" (term's vt.c), NAWS (the window's size), the server's
 * ECHO and SUPPRESS-GO-AHEAD taken, the rest refused; no ECHO from the server: the keys echoed here.
 * Exit 0: closed by either side, 1: an error, 2: bad usage. */
#include <errno.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <termios.h>
#include <unistd.h>
#include "cmd.h"

#define USAGE "telnet HOST [PORT]"

enum { IAC = 255, DONT = 254, DO = 253, WONT = 252, WILL = 251, SB = 250, SE = 240 };
enum { O_ECHO = 1, O_SGA = 3, O_TTYPE = 24, O_NAWS = 31 };
#define ESC_KEY 0x1D                    /* Ctrl+] */

static int fd = -1, remote_echo, remote_sga, my_sga, my_ttype, naws_on, rows = 24, cols = 80;   /* an option answered once (no loops) */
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
static void bye(int code)
{
	raw(0);
	out_flush();
	if (fd >= 0) close(fd);
	_exit(code);
}
static void put(const void *b, size_t n)
{
	const char *p = b;
	while (n) {
		ssize_t k = send(fd, p, n, 0);
		if (k <= 0) { out_flush(); raw(0); if (k < 0) err("send", errno); bye(1); }
		p += k;
		n -= (size_t)k;
	}
}
static void opt(int verb, int o) { unsigned char b[3] = { IAC, (unsigned char)verb, (unsigned char)o }; put(b, 3); }
static void naws(void)
{
	unsigned char b[9] = { IAC, SB, O_NAWS, (unsigned char)(cols >> 8), (unsigned char)cols, (unsigned char)(rows >> 8), (unsigned char)rows, IAC, SE };
	put(b, 9);
}

/* what came from the server: the options answered, the text to the terminal */
static int st, cmd, sbo, sbn;           /* st: 0 text, 1 IAC, 2 IAC verb, 3 SB, 4 SB IAC; 5 after CR */
static unsigned char sbb[8];
static void from_server(const unsigned char *b, ssize_t n)
{
	for (ssize_t i = 0; i < n; i++) {
		unsigned char c = b[i];
		switch (st) {
		case 0: case 5:
			if (c == IAC) { st = 1; break; }
			if (st == 5 && c == 0) { st = 0; break; }   /* CR NUL: a bare CR */
			st = c == '\r' ? 5 : 0;
			outc((char)c);
			break;
		case 1:
			if (c == IAC) { outc((char)IAC); st = 0; }
			else if (c == WILL || c == WONT || c == DO || c == DONT) { cmd = c; st = 2; }
			else if (c == SB) { sbo = -1; sbn = 0; st = 3; }
			else st = 0;                    /* NOP, GA, ...: nothing */
			break;
		case 2:
			st = 0;
			if (cmd == WILL) {
				if (c == O_ECHO) { if (!remote_echo) { remote_echo = 1; opt(DO, c); } }
				else if (c == O_SGA) { if (!remote_sga) { remote_sga = 1; opt(DO, c); } }
				else opt(DONT, c);
			} else if (cmd == WONT) {
				if (c == O_ECHO && remote_echo) { remote_echo = 0; opt(DONT, c); }
				if (c == O_SGA && remote_sga) { remote_sga = 0; opt(DONT, c); }
			} else if (cmd == DO) {
				if (c == O_TTYPE) { if (!my_ttype) { my_ttype = 1; opt(WILL, c); } }
				else if (c == O_SGA) { if (!my_sga) { my_sga = 1; opt(WILL, c); } }
				else if (c == O_NAWS) { if (!naws_on) { naws_on = 1; opt(WILL, c); } naws(); }
				else opt(WONT, c);
			} else if (cmd == DONT) {
				if (c == O_NAWS && naws_on) { naws_on = 0; opt(WONT, c); }
				else if (c == O_TTYPE && my_ttype) { my_ttype = 0; opt(WONT, c); }
				else if (c == O_SGA && my_sga) { my_sga = 0; opt(WONT, c); }
			}
			break;
		case 3:
			if (c == IAC) st = 4;
			else if (sbo < 0) sbo = c;
			else if (sbn < (int)sizeof sbb) sbb[sbn++] = c;
			break;
		case 4:
			if (c == SE) {
				st = 0;
				if (sbo == O_TTYPE && sbn >= 1 && sbb[0] == 1) {   /* SEND: IS "VT100" */
					static const unsigned char is[] = { IAC, SB, O_TTYPE, 0, 'V', 'T', '1', '0', '0', IAC, SE };
					put(is, sizeof is);
				}
			} else { if (sbn < (int)sizeof sbb) sbb[sbn++] = c; st = 3; }   /* IAC IAC inside */
			break;
		}
	}
	out_flush();
}

int main(int argc, char **argv)
{
	cmd_name = "telnet";
	unsigned char on[128] = { 0 };
	char *val[128] = { 0 };
	int i = cmd_opts(argc, argv, "", USAGE, on, val);
	if (argc - i < 1 || argc - i > 2) cmd_usage(USAGE);
	const char *host = argv[i], *port = argc - i == 2 ? argv[i + 1] : "23";
	struct addrinfo h = { 0 }, *ai = 0;
	h.ai_family = AF_INET;
	h.ai_socktype = SOCK_STREAM;
	outf("Trying %s...\n", host);
	out_flush();
	int e = getaddrinfo(host, port, &h, &ai);
	if (cmd_break()) cmd_stop();
	if (e) return errs(host, e == EAI_NONAME ? "not found" : gai_strerror(e));
	fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd < 0) { freeaddrinfo(ai); return err("a socket", errno); }
	if (connect(fd, ai->ai_addr, ai->ai_addrlen) < 0) {
		int k = errno;
		freeaddrinfo(ai);
		if (k == EINTR) cmd_stop();
		return err(host, k);
	}
	freeaddrinfo(ai);
	struct winsize w;
	if (tcgetwinsize(1, &w) == 0 && w.ws_row > 2 && w.ws_col > 16) { rows = w.ws_row; cols = w.ws_col; }
	outf("Connected to %s.\nEscape character is '^]'.\n", host);
	out_flush();
	raw(1);
	static unsigned char b[1460];
	int in = 1, esc = 0;
	for (;;) {
		struct pollfd p[2] = { { fd, POLLIN, 0 }, { 0, POLLIN, 0 } };
		int r = poll(p, in ? 2 : 1, -1);
		if (r < 0) { if (errno == EINTR) continue; err("poll", errno); bye(1); }
		if (p[0].revents) {
			ssize_t k = recv(fd, b, sizeof b, 0);
			if (k < 0) { if (errno == EINTR) continue; out_flush(); raw(0); err(host, errno); bye(1); }
			if (!k) { raw(0); outs("\nConnection closed by foreign host.\n"); bye(0); }
			from_server(b, k);
		}
		if (in && p[1].revents) {
			ssize_t k = read(0, b, sizeof b / 2);
			if (k <= 0) { in = 0; continue; }       /* stdin's end: the server's answer still read */
			static unsigned char o[1460 * 2];
			size_t n = 0;
			for (ssize_t j = 0; j < k; j++) {
				unsigned char c = b[j];
				if (esc) {                      /* after Ctrl+]: q ends, ^] itself sent, the rest dropped */
					esc = 0;
					if (c == 'q' || c == 'Q') { if (n) put(o, n); raw(0); outs("\nConnection closed.\n"); bye(0); }
					if (c == ESC_KEY) o[n++] = c;
					continue;
				}
				if (c == ESC_KEY) { esc = 1; continue; }
				if (c == IAC) { o[n++] = IAC; o[n++] = IAC; }
				else if (c == '\r' || c == '\n') { o[n++] = '\r'; o[n++] = '\n'; if (!remote_echo) outs("\r\n"); }
				else { o[n++] = c; if (!remote_echo) outc((char)c); }
			}
			if (n) put(o, n);
			out_flush();
		}
	}
}
