/* Н1.2 n1sock: a program on the BSD calls (os/libc/sock.c). Exit code 0 ok, else errno or a step number + 1000.
 *   sockprog echo <port>     getaddrinfo("localhost"), socket, connect, send, recv the echo, getpeername, close
 *   sockprog refused <port>  connect: its errno (ECONNREFUSED)
 *   sockprog hold <port>     connect, then wait to be killed
 *   sockprog fd0 ""          its 0 is the parent's socket: "child!" to it */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include "exec.h"

int main(int argc, char **argv)
{
	if (argc < 3) return 1001;
	if (!strcmp(argv[1], "fd0")) return write(0, "child!", 6) == 6 ? 0 : 1000;   /* the parent's socket as 0 */
	struct addrinfo hints, *ai = 0;
	memset(&hints, 0, sizeof hints);
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	if (getaddrinfo("localhost", argv[2], &hints, &ai)) return 1002;
	if (!ai || ai->ai_next || ai->ai_socktype != SOCK_STREAM) return 1003;
	struct sockaddr_in *in = (struct sockaddr_in *)ai->ai_addr;
	if (in->sin_addr.s_addr != htonl(INADDR_LOOPBACK) || strcmp(inet_ntoa(in->sin_addr), "127.0.0.1")) return 1004;
	int fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
	if (fd < 0) return 1005;
	int r = connect(fd, ai->ai_addr, ai->ai_addrlen);
	freeaddrinfo(ai);
	if (!strcmp(argv[1], "refused")) return r ? errno : 1006;
	if (r) return errno;
	if (!strcmp(argv[1], "hold")) for (;;) mv_sleep_us(1000000);
	if (send(fd, "ping!", 5, 0) != 5) return 1007;
	char b[8] = { 0 };
	size_t got = 0;
	while (got < 5) {
		ssize_t k = recv(fd, b + got, 5 - got, 0);
		if (k <= 0) return 1008;
		got += (size_t)k;
	}
	if (strcmp(b, "ping!")) return 1009;
	struct sockaddr_in peer;
	socklen_t pl = sizeof peer;
	if (getpeername(fd, (struct sockaddr *)&peer, &pl) || ntohs(peer.sin_port) != (unsigned)atoi(argv[2])) return 1010;
	int e = -1;
	socklen_t el = sizeof e;
	if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &el) || e) return 1011;
	if (recv(fd, b, 1, MSG_DONTWAIT) != -1 || errno != EAGAIN) return 1012;
	if (inet_addr("10.0.0.300") != INADDR_NONE || inet_addr("10.1.2.3") != htonl(0x0A010203)) return 1013;
	return close(fd) ? 1014 : 0;
}
