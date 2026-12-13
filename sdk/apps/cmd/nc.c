/* nc [-u] HOST PORT (Н1.6): a client only (the modules take no connections: no listen). What comes on stdin goes to
 * HOST:PORT (UDP: each read a datagram), what comes from there to stdout; stdin's end: the answer still read until
 * the other side closes (TCP), 1 s without a datagram (UDP) or Ctrl+C. Exit 0: closed by the other side, 1: an error, 2: bad usage, 130: Ctrl+C. */
#include <errno.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "cmd.h"

#define USAGE "nc [-u] HOST PORT"

int main(int argc, char **argv)
{
	cmd_name = "nc";
	unsigned char on[128] = { 0 };
	char *val[128] = { 0 };
	int i = cmd_opts(argc, argv, "u", USAGE, on, val);
	if (argc - i != 2) cmd_usage(USAGE);
	int udp = on['u'] != 0;
	struct addrinfo h = { 0 }, *ai = 0;
	h.ai_family = AF_INET;
	h.ai_socktype = udp ? SOCK_DGRAM : SOCK_STREAM;
	int e = getaddrinfo(argv[i], argv[i + 1], &h, &ai);
	if (cmd_break()) cmd_stop();
	if (e) return errs(argv[i], e == EAI_NONAME ? "not found" : gai_strerror(e));
	int fd = socket(AF_INET, h.ai_socktype, 0);
	if (fd < 0) { freeaddrinfo(ai); return err("a socket", errno); }
	if (connect(fd, ai->ai_addr, ai->ai_addrlen) < 0) {
		int k = errno;
		freeaddrinfo(ai);
		if (k == EINTR) cmd_stop();
		return err(argv[i], k);
	}
	freeaddrinfo(ai);
	static char b[1460];
	int in = 1;                             /* stdin still read */
	for (;;) {
		struct pollfd p[2] = { { fd, POLLIN, 0 }, { 0, POLLIN, 0 } };
		int r = poll(p, in ? 2 : 1, !in && udp ? 1000 : -1);
		if (r < 0) { if (errno == EINTR || cmd_break()) cmd_stop(); return err("poll", errno); }
		if (!r) break;                          /* UDP: quiet for 1 s after stdin's end */
		if (p[0].revents) {
			ssize_t k = recv(fd, b, sizeof b, 0);
			if (k < 0) { if (errno == EINTR) cmd_stop(); return err(argv[i], errno); }
			if (!k && !udp) break;
			out(b, (size_t)k);
			out_flush();
		}
		if (in && p[1].revents) {
			ssize_t k = cmd_read(0, b, sizeof b);
			if (k < 0) return err("stdin", errno);
			if (!k) { in = 0; continue; }
			for (ssize_t w = 0; w < k;) {
				ssize_t m = send(fd, b + w, (size_t)(k - w), 0);
				if (m <= 0) { if (errno == EINTR) cmd_stop(); return err(argv[i], errno); }
				w += m;
			}
		}
	}
	close(fd);
	out_flush();
	return 0;
}
