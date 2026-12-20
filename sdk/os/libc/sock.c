/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS libc (Н1.2): BSD sockets on the net library (sys/socket.h, netdb.h, arpa/inet.h), the static part of
 * programs (libcstatic.a, linked next to crt0; a program that uses them links net_imports.ld). errno = -MV_E*.
 * IPv4 only; one address a name (the module's DNS); UDP connected (sendto with an address: EISCONN unless it is
 * the connected one); no incoming connections. Text helpers keep their buffers in the program: one per process. */
#ifdef __VBCC__
#include "vbcc_pre.h"
#endif
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <netdb.h>
#include "exec.h"
#include "dos.h"
#include "net.h"

static int fail(int32_t r) { errno = (int)-r; return -1; }

int socket(int domain, int type, int protocol)
{
	int t = type & ~(SOCK_NONBLOCK | SOCK_CLOEXEC);
	if (domain != AF_INET) return fail(-EAFNOSUPPORT);
	if (t != SOCK_STREAM && t != SOCK_DGRAM) return fail(-EPROTOTYPE);
	if (protocol && protocol != (t == SOCK_STREAM ? IPPROTO_TCP : IPPROTO_UDP)) return fail(-EPROTONOSUPPORT);
	int32_t fd = mv_net_socket(t == SOCK_STREAM ? MV_NET_TCP : MV_NET_UDP);
	if (fd < 0) return fail(fd);
	if (type & SOCK_NONBLOCK) mv_fcntl(fd, MV_F_SETFL, MV_O_NONBLOCK);
	if (type & SOCK_CLOEXEC) mv_fcntl(fd, MV_F_SETFD, MV_FD_CLOEXEC);
	return (int)fd;
}

static int addr_of(const struct sockaddr *a, socklen_t len, uint32_t *ip, uint32_t *port)
{
	const struct sockaddr_in *in = (const struct sockaddr_in *)a;
	if (!a || len < sizeof *in) return -EINVAL;
	if (in->sin_family != AF_INET) return -EAFNOSUPPORT;
	*ip = ntohl(in->sin_addr.s_addr);
	*port = ntohs(in->sin_port);
	return 0;
}
static void addr_put(struct sockaddr *a, socklen_t *len, uint32_t ip, uint32_t port)
{
	struct sockaddr_in in;
	memset(&in, 0, sizeof in);
	in.sin_family = AF_INET;
	in.sin_port = htons((uint16_t)port);
	in.sin_addr.s_addr = htonl(ip);
	if (!a || !len) return;
	memcpy(a, &in, *len < sizeof in ? *len : sizeof in);
	*len = sizeof in;
}

int connect(int fd, const struct sockaddr *a, socklen_t len)
{
	uint32_t ip, port;
	int r = addr_of(a, len, &ip, &port);
	if (r) return fail(r);
	r = mv_net_connect(fd, ip, port);
	return r ? fail(r) : 0;
}

/* MSG_DONTWAIT: once without waiting (the descriptor's own flag back after) */
static ssize_t io(int fd, void *buf, size_t n, int flags, int out)
{
	int32_t fl = -1, r;
	if (flags & MSG_DONTWAIT) {
		fl = mv_fcntl(fd, MV_F_GETFL, 0);
		if (fl < 0) return fail(fl);
		if (!(fl & MV_O_NONBLOCK)) mv_fcntl(fd, MV_F_SETFL, fl | MV_O_NONBLOCK); else fl = -1;
	}
	r = out ? mv_write(fd, buf, n) : mv_read(fd, buf, n);
	if (fl >= 0) mv_fcntl(fd, MV_F_SETFL, fl);
	return r < 0 ? fail(r) : r;
}
ssize_t send(int fd, const void *buf, size_t n, int flags) { return io(fd, (void *)buf, n, flags, 1); }
ssize_t recv(int fd, void *buf, size_t n, int flags)
{
	if (flags & MSG_PEEK) return fail(-EOPNOTSUPP);
	return io(fd, buf, n, flags, 0);
}
ssize_t sendto(int fd, const void *buf, size_t n, int flags, const struct sockaddr *to, socklen_t len)
{
	if (to) {
		uint32_t ip, port, pip, pport;
		int r = addr_of(to, len, &ip, &port);
		if (r) return fail(r);
		r = mv_net_peer(fd, &pip, &pport);
		if (r) return fail(r == -ENOTCONN ? -EDESTADDRREQ : r);
		if (ip != pip || port != pport) return fail(-EISCONN);
	}
	return io(fd, (void *)buf, n, flags, 1);
}
ssize_t recvfrom(int fd, void *buf, size_t n, int flags, struct sockaddr *from, socklen_t *len)
{
	ssize_t r = recv(fd, buf, n, flags);
	if (r >= 0 && from) {
		uint32_t ip = 0, port = 0;
		mv_net_peer(fd, &ip, &port);
		addr_put(from, len, ip, port);
	}
	return r;
}

int shutdown(int fd, int how)           /* the module has no half close: only checked */
{
	uint32_t ip, port;
	if (how < SHUT_RD || how > SHUT_RDWR) return fail(-EINVAL);
	int r = mv_net_peer(fd, &ip, &port);
	return r ? fail(r) : 0;
}

int getsockopt(int fd, int level, int name, void *val, socklen_t *len)
{
	if (!val || !len || *len < sizeof(int)) return fail(-EINVAL);
	if (level != SOL_SOCKET || name != SO_ERROR) return fail(-ENOPROTOOPT);
	int32_t r = mv_net_error(fd);
	if (r == -ENOTSOCK || r == -EBADF) return fail(r);
	*(int *)val = r == -EINPROGRESS || r == -ENOTCONN ? 0 : -r;
	*len = sizeof(int);
	return 0;
}
int setsockopt(int fd, int level, int name, const void *val, socklen_t len)
{
	(void)val; (void)len;
	int32_t r = mv_net_error(fd);
	if (r == -ENOTSOCK || r == -EBADF) return fail(r);
	if ((level == SOL_SOCKET && (name == SO_REUSEADDR || name == SO_KEEPALIVE)) || (level == IPPROTO_TCP && name == TCP_NODELAY))
		return 0;                       /* the module decides */
	return fail(-ENOPROTOOPT);
}
int getpeername(int fd, struct sockaddr *a, socklen_t *len)
{
	uint32_t ip, port;
	int r = mv_net_peer(fd, &ip, &port);
	if (r) return fail(r);
	addr_put(a, len, ip, port);
	return 0;
}
int getsockname(int fd, struct sockaddr *a, socklen_t *len)
{
	struct mv_net_status st;
	uint32_t ip, port;
	int r = mv_net_peer(fd, &ip, &port);
	if (r && r != -ENOTCONN) return fail(r);
	st.size = sizeof st;
	mv_net_status(&st);
	addr_put(a, len, st.ip[MV_NET_ESP8266], 0);   /* the module's address; its port is not told */
	return 0;
}
int bind(int fd, const struct sockaddr *a, socklen_t len) { (void)fd; (void)a; (void)len; return fail(-EOPNOTSUPP); }
int listen(int fd, int backlog) { (void)fd; (void)backlog; return fail(-EOPNOTSUPP); }
int accept(int fd, struct sockaddr *a, socklen_t *len) { (void)fd; (void)a; (void)len; return fail(-EOPNOTSUPP); }

/* ---------------------------------------------------------------- text */
int inet_aton(const char *s, struct in_addr *a)
{
	uint32_t v = 0;
	for (int i = 0; i < 4; i++) {
		uint32_t x = 0;
		int d = 0;
		while (*s >= '0' && *s <= '9' && d < 4) { x = x * 10 + (uint32_t)(*s++ - '0'); d++; }
		if (!d || x > 255) return 0;
		v = v << 8 | x;
		if (i < 3 && *s++ != '.') return 0;
	}
	if (*s) return 0;
	if (a) a->s_addr = htonl(v);
	return 1;
}
uint32_t inet_addr(const char *s)
{
	struct in_addr a;
	return inet_aton(s, &a) ? a.s_addr : INADDR_NONE;
}
int inet_pton(int af, const char *s, void *dst)
{
	if (af != AF_INET) { errno = EAFNOSUPPORT; return -1; }
	return inet_aton(s, (struct in_addr *)dst);
}
const char *inet_ntop(int af, const void *src, char *dst, uint32_t size)
{
	if (af != AF_INET) { errno = EAFNOSUPPORT; return 0; }
	const uint8_t *b = src;
	char t[16];
	int n = 0;
	for (int i = 0; i < 4; i++) {
		uint32_t x = b[i];
		if (x >= 100) t[n++] = (char)('0' + x / 100);
		if (x >= 10) t[n++] = (char)('0' + x / 10 % 10);
		t[n++] = (char)('0' + x % 10);
		t[n++] = i < 3 ? '.' : 0;
	}
	if ((uint32_t)n > size) { errno = ENOSPC; return 0; }
	memcpy(dst, t, (size_t)n);
	return dst;
}
char *inet_ntoa(struct in_addr a)
{
	static char b[16];
	inet_ntop(AF_INET, &a, b, sizeof b);
	return b;
}

/* ---------------------------------------------------------------- names */
static const struct { const char *name; uint16_t port; } services[] = {
	{ "ftp", 21 }, { "ssh", 22 }, { "telnet", 23 }, { "smtp", 25 }, { "domain", 53 }, { "gopher", 70 }, { "finger", 79 },
	{ "http", 80 }, { "pop3", 110 }, { "ntp", 123 }, { "imap", 143 }, { "https", 443 }, { "irc", 6667 },
};

static int gai_err(int32_t r)
{
	return r == MV_EHOSTUNREACH ? EAI_NONAME : r == MV_ENETDOWN || r == MV_ETIMEDOUT ? EAI_AGAIN : r == MV_EINVAL ? EAI_NONAME
	     : r == MV_ENOMEM ? EAI_MEMORY : EAI_FAIL;
}

int getaddrinfo(const char *node, const char *service, const struct addrinfo *hints, struct addrinfo **res)
{
	int family = hints ? hints->ai_family : AF_UNSPEC, type = hints ? hints->ai_socktype : 0, flags = hints ? hints->ai_flags : 0;
	uint32_t ip, port = 0;
	if (!res || (!node && !service)) return EAI_NONAME;
	*res = 0;
	if (family != AF_UNSPEC && family != AF_INET) return EAI_FAMILY;
	if (type && type != SOCK_STREAM && type != SOCK_DGRAM) return EAI_SOCKTYPE;
	if (service && *service) {
		char *e;
		unsigned long v = strtoul(service, &e, 10);
		if (!*e && v <= 65535) port = (uint32_t)v;
		else {
			if (flags & AI_NUMERICSERV) return EAI_NONAME;
			unsigned k = 0;
			while (k < sizeof services / sizeof services[0] && strcmp(services[k].name, service)) k++;
			if (k == sizeof services / sizeof services[0]) return EAI_SERVICE;
			port = services[k].port;
		}
	}
	if (!node) ip = flags & AI_PASSIVE ? INADDR_ANY : INADDR_LOOPBACK;
	else {
		struct in_addr a;
		if (inet_aton(node, &a)) ip = ntohl(a.s_addr);
		else if (flags & AI_NUMERICHOST) return EAI_NONAME;
		else {
			int32_t r = mv_net_resolve(node, &ip);
			if (r) { if (r == MV_EINTR) { errno = EINTR; return EAI_SYSTEM; } return gai_err(r); }
		}
	}
	struct addrinfo *first = 0, **at = &first;
	for (int t = SOCK_STREAM; t <= SOCK_DGRAM; t++) {
		if (type && type != t) continue;
		size_t nl = node && (flags & AI_CANONNAME) ? strlen(node) + 1 : 0;
		struct addrinfo *ai = calloc(1, sizeof *ai + sizeof(struct sockaddr_in) + nl);
		if (!ai) { freeaddrinfo(first); return EAI_MEMORY; }
		struct sockaddr_in *in = (struct sockaddr_in *)(ai + 1);
		in->sin_family = AF_INET;
		in->sin_port = htons((uint16_t)port);
		in->sin_addr.s_addr = htonl(ip);
		ai->ai_family = AF_INET;
		ai->ai_socktype = t;
		ai->ai_protocol = t == SOCK_STREAM ? IPPROTO_TCP : IPPROTO_UDP;
		ai->ai_addrlen = sizeof *in;
		ai->ai_addr = (struct sockaddr *)in;
		if (nl) { ai->ai_canonname = (char *)(in + 1); memcpy(ai->ai_canonname, node, nl); }
		*at = ai;
		at = &ai->ai_next;
	}
	*res = first;
	return 0;
}

void freeaddrinfo(struct addrinfo *ai)
{
	while (ai) {
		struct addrinfo *n = ai->ai_next;
		free(ai);
		ai = n;
	}
}

const char *gai_strerror(int e)
{
	switch (e) {
	case 0: return "Success";
	case EAI_NONAME: return "Name or service not known";
	case EAI_AGAIN: return "Temporary failure in name resolution";
	case EAI_FAIL: return "Non-recoverable failure in name resolution";
	case EAI_FAMILY: return "Address family not supported";
	case EAI_SOCKTYPE: return "Socket type not supported";
	case EAI_SERVICE: return "Service not known";
	case EAI_MEMORY: return "Memory allocation failure";
	case EAI_SYSTEM: return "System error";
	}
	return "Unknown error";
}

int h_errno;
struct hostent *gethostbyname(const char *name)
{
	static struct in_addr addr;
	static char *list[2], *aliases[1];
	static char hname[68];
	static struct hostent h;
	uint32_t ip;
	struct in_addr a;
	if (inet_aton(name, &a)) ip = ntohl(a.s_addr);
	else {
		int32_t r = mv_net_resolve(name, &ip);
		if (r) { h_errno = r == MV_ENETDOWN || r == MV_ETIMEDOUT ? TRY_AGAIN : HOST_NOT_FOUND; return 0; }
	}
	addr.s_addr = htonl(ip);
	list[0] = (char *)&addr;
	list[1] = 0;
	aliases[0] = 0;
	strncpy(hname, name, sizeof hname - 1);
	h.h_name = hname;
	h.h_aliases = aliases;
	h.h_addrtype = AF_INET;
	h.h_length = 4;
	h.h_addr_list = list;
	return &h;
}
