/* --usb-net HOST:PORT (О64): what stands on the board's USB serial port (/dev/usb) is a TCP server of this PC: a node of
 * Meshtastic (meshtasticd, port 4403) or the tests' one. As the port is on the board: 115200 baud into the machine, and no more than
 * its queue has room for (1024 bytes; the rest waits, as in the MCU's CDC). No server: tried again once a second. */
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "malvina.h"

static char host[128], port[8];
static int s = -1;
static double tried = -1e9, last;

int usbnet_on(void) { return host[0] != 0; }
int usbnet_set(const char *a)
{
	const char *c = strrchr(a, ':');
	if (!c || c == a || (size_t)(c - a) >= sizeof host || !c[1] || strlen(c + 1) >= sizeof port) return -1;
	memcpy(host, a, (size_t)(c - a));
	host[c - a] = 0;
	strcpy(port, c + 1);
	return 0;
}
static void gone(void) { close(s); s = -1; }
static void dial(double now)
{
	struct addrinfo want = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM }, *r;
	if (now - tried < 1e6) return;
	tried = now;
	if (getaddrinfo(host, port, &want, &r)) return;
	s = socket(AF_INET, SOCK_STREAM, 0);
	if (s >= 0 && connect(s, r->ai_addr, r->ai_addrlen)) gone();
	freeaddrinfo(r);
	if (s >= 0) fcntl(s, F_SETFL, O_NONBLOCK);
	last = now;
}
int usbnet_read(double now, uint8_t *b, int room)
{
	if (s < 0) dial(now);
	int n = (int)((now - last) * 115200 / 10 / 1e6);
	if (n <= 0) return 0;
	last = now;
	if (s < 0) return 0;
	if (n > room) n = room;
	if (n <= 0) return 0;
	ssize_t k = recv(s, b, (size_t)n, 0);
	if (k > 0) return (int)k;
	if (!k || (errno != EAGAIN && errno != EWOULDBLOCK)) gone();
	return 0;
}
void usbnet_put(uint8_t c)
{
	if (s >= 0 && send(s, &c, 1, MSG_NOSIGNAL) < 0 && errno != EAGAIN && errno != EWOULDBLOCK) gone();
}
