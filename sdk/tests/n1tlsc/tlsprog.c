/* Н1.3 n1tlsc: a program on the library tls against tlsserv.py (its ports in /disk/ports.txt). Prints "<what> ok" or
 * "<what> WRONG ..." per check and "TLSPROG <mode> END <n> WRONG"; the exit code = the number of WRONG.
 *   tlsprog main       every check that needs a set clock (run.sh: the emulator's RTC as the PC's)
 *   tlsprog clocknet   the clock before roots.ta: the time comes from the module (mv_net_time)
 *   tlsprog clockbad   the clock before roots.ta, the module's SNTP never syncs: MV_TLS_CLOCK */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "net.h"
#include "tls.h"

#define LOCAL MV_NET_IP(127, 0, 0, 1)
#define HOST "test.malvina"
static int bad;
static unsigned long P_RSA, P_EC, P_EXP, P_UNTR, P_PEM, P_GARB;

static void check(const char *what, long got, long want)
{
	if (got == want) printf("%s ok\n", what);
	else { printf("%s WRONG: %ld, want %ld\n", what, got, want); bad++; }
}
static uint8_t pat(uint32_t i) { return (uint8_t)((i * 7 + (i >> 8)) & 255); }

static int32_t tcp(unsigned long port)
{
	int32_t fd = mv_net_socket(MV_NET_TCP);
	if (fd < 0) return fd;
	int32_t r = mv_net_connect(fd, LOCAL, (uint32_t)port);
	if (r) { mv_close(fd); return r; }
	return fd;
}
static int32_t tread_n(mv_tls_t *t, uint8_t *b, uint32_t n)
{
	uint32_t got = 0;
	while (got < n) {
		int32_t r = mv_tls_read(t, b + got, n - got);
		if (r < 0) return r;
		if (!r) break;
		got += (uint32_t)r;
	}
	return (int32_t)got;
}
/* OS-API 98: the server's certificate's SHA-256 and notAfter against peer.txt (mkimg.sh, by openssl on the PC) */
static int peer_is(const char *name, const struct mv_tls_info *i)       /* 1 the same, 0 not, -1 no line */
{
	FILE *f = fopen("/disk/peer.txt", "r");
	char n[32], h[80];
	long long e;
	int r = -1;
	while (f && fscanf(f, "%31s %79s %lld", n, h, &e) == 3) {
		if (strcmp(n, name)) continue;
		char got[65];
		for (int k = 0; k < 32; k++) snprintf(got + 2 * k, 3, "%02x", i->peer[k]);
		r = !strcmp(got, h) && i->peer_until == e;
		break;
	}
	if (f) fclose(f);
	return r;
}
static int peer_none(const struct mv_tls_info *i) { for (int k = 0; k < 32; k++) if (i->peer[k]) return 0; return i->peer_until == 0; }
static struct mv_tls_info info(mv_tls_t *t)
{
	struct mv_tls_info i;
	memset(&i, 0, sizeof i);
	i.size = sizeof i;
	if (t) mv_tls_info(t, &i);
	return i;
}

/* open on a new socket: the result, *t and *fd set (the caller closes both) */
static int32_t open_at(unsigned long port, const char *host, uint32_t flags, struct mv_tls_session *s, mv_tls_t **t, int32_t *fd)
{
	*t = 0;
	*fd = tcp(port);
	if (*fd < 0) return *fd;
	return mv_tls_open(t, *fd, host, flags, s);
}
static void done(mv_tls_t *t, int32_t fd)
{
	if (t) mv_tls_close(t);
	if (fd >= 0) mv_close(fd);
}

/* one failing handshake: its result and reason */
static void fails(const char *what, unsigned long port, const char *host, uint32_t flags, uint32_t reason)
{
	mv_tls_t *t;
	int32_t fd;
	char b[96];
	int32_t r = open_at(port, host, flags, 0, &t, &fd);
	snprintf(b, sizeof b, "%s: MV_EPROTO", what);
	check(b, r, MV_EPROTO);
	snprintf(b, sizeof b, "%s: the reason", what);
	check(b, (long)info(t).reason, (long)reason);
	done(t, fd);
}

/* an echo of n bytes through t */
static void echo(const char *what, mv_tls_t *t, uint32_t n)
{
	static uint8_t out[8192], in[8192];
	char line[32], b[96];
	for (uint32_t i = 0; i < n; i++) out[i] = pat(i * 3 + 1);
	int k = snprintf(line, sizeof line, "ECHO %lu\n", (unsigned long)n);
	snprintf(b, sizeof b, "%s: the request written", what);
	check(b, mv_tls_write(t, line, (uint32_t)k), k);
	snprintf(b, sizeof b, "%s: %lu bytes written", what, (unsigned long)n);
	check(b, mv_tls_write(t, out, n), (long)n);
	snprintf(b, sizeof b, "%s: %lu bytes back", what, (unsigned long)n);
	check(b, tread_n(t, in, n), (long)n);
	snprintf(b, sizeof b, "%s: the same bytes", what);
	check(b, !memcmp(in, out, n), 1);
}

static long file_size(const char *p)
{
	struct mv_stat st;
	memset(&st, 0, sizeof st);
	st.size = sizeof st;
	return mv_stat(p, &st) < 0 ? -1 : (long)st.bytes;
}
static int read_file(const char *p, uint8_t *b, uint32_t n)
{
	int32_t fd = mv_open(p, MV_O_RDONLY, 0);
	if (fd < 0) return fd;
	int32_t r = mv_read(fd, b, n);
	mv_close(fd);
	return r;
}

static mv_tid_t me;
static int32_t t_break(void *a) { (void)a; mv_sleep_us(2500000); mv_signal(me, MV_SIG_BREAK); return 0; }   /* in the crypto of the handshake */

static void main_checks(void)
{
	static uint8_t big[65536];
	mv_tls_t *t;
	int32_t fd, r;
	struct mv_tls_session sess;
	memset(&sess, 0, sizeof sess);
	sess.size = sizeof sess;

	/* RSA chain, the first handshake: a session to keep, the seed file written */
	mv_unlink("/disk/System/random.seed");
	r = open_at(P_RSA, HOST, 0, &sess, &t, &fd);
	check("rsa: handshake", r, 0);
	struct mv_tls_info i = info(t);
	check("rsa: reason none", (long)i.reason, MV_TLS_OK);
	check("rsa: TLS 1.2", i.version, 0x0303);
	check("rsa: an ECDHE_RSA suite", i.suite == 0xCCA8 || i.suite == 0xC02F || i.suite == 0xC030, 1);
	check("rsa: not resumed", (long)i.resumed, 0);
	check("rsa: the clock's time", (long)i.time_from_net, 0);
	check("rsa: the time set", i.time > 1765000000, 1);
	check("rsa: the session kept", !strcmp(sess.host, HOST), 1);
	check("rsa: the certificate's SHA-256 and notAfter", peer_is("rsa", &i), 1);
	printf("rsa: handshake %lu ms, suite %04x\n", (unsigned long)i.handshake_ms, (unsigned)i.suite);
	uint32_t ms_full = i.handshake_ms;
	check("seed: 32 bytes written", file_size("/disk/System/random.seed"), 32);
	uint8_t s1[32], s2[32];
	read_file("/disk/System/random.seed", s1, 32);
	echo("rsa", t, 3000);
	check("rsa: BIG asked", mv_tls_write(t, "BIG 65536\n", 10), 10);
	r = mv_tls_read(t, big, 100);
	check("rsa: a part read", r > 0 && r <= 100, 1);
	check("rsa: pending = the rest of that record", mv_tls_pending(t) > 0, 1);
	r = r > 0 ? r + tread_n(t, big + r, 65536 - (uint32_t)r) : r;
	check("rsa: 64 KB down", r, 65536);
	int same = 1;
	for (uint32_t k = 0; k < 65536; k++) if (big[k] != pat(k)) { same = 0; break; }
	check("rsa: 64 KB right", same, 1);
	check("rsa: nothing pending", mv_tls_pending(t), 0);
	/* non-blocking: nothing there -> MV_EAGAIN */
	mv_fcntl(fd, MV_F_SETFL, MV_O_NONBLOCK);
	check("rsa: non-blocking read, nothing: MV_EAGAIN", mv_tls_read(t, big, 10), MV_EAGAIN);
	mv_fcntl(fd, MV_F_SETFL, 0);
	check("rsa: BYE", mv_tls_write(t, "BYE\n", 4), 4);
	check("rsa: bye line", tread_n(t, big, 4), 4);
	check("rsa: close_notify: read 0", mv_tls_read(t, big, 10), 0);
	check("rsa: close", mv_tls_close(t), 0);
	mv_close(fd);

	/* resumed */
	r = open_at(P_RSA, HOST, 0, &sess, &t, &fd);
	check("resume: handshake", r, 0);
	i = info(t);
	check("resume: resumed", (long)i.resumed, 1);
	check("resume: no certificate came", peer_none(&i), 1);
	check("resume: much faster", i.handshake_ms * 4 < ms_full, 1);
	printf("resume: handshake %lu ms\n", (unsigned long)i.handshake_ms);
	echo("resume", t, 100);
	done(t, fd);
	read_file("/disk/System/random.seed", s2, 32);
	check("seed: another one each time", memcmp(s1, s2, 32) != 0, 1);
	/* a session for another host is not offered */
	strcpy(sess.host, "other.malvina");
	r = open_at(P_RSA, HOST, MV_TLS_MONO, &sess, &t, &fd);
	check("mono: handshake", r, 0);
	check("mono: a session of another host not used", (long)info(t).resumed, 0);
	echo("mono", t, 4000);
	done(t, fd);

	/* ECDSA chain */
	r = open_at(P_EC, HOST, 0, 0, &t, &fd);
	check("ec: handshake", r, 0);
	i = info(t);
	check("ec: an ECDHE_ECDSA suite", i.suite == 0xCCA9 || i.suite == 0xC02B || i.suite == 0xC02C, 1);
	printf("ec: handshake %lu ms, suite %04x\n", (unsigned long)i.handshake_ms, (unsigned)i.suite);
	echo("ec", t, 500);
	done(t, fd);
	/* a root from a .pem file */
	r = open_at(P_PEM, HOST, 0, 0, &t, &fd);
	check("pem root: handshake", r, 0);
	echo("pem root", t, 200);
	done(t, fd);

	fails("wrong name", P_RSA, "wrong.malvina", 0, MV_TLS_NAME);
	fails("unknown CA", P_UNTR, HOST, 0, MV_TLS_UNTRUSTED);
	fails("expired", P_EXP, HOST, 0, MV_TLS_EXPIRED);
	fails("not TLS", P_GARB, HOST, 0, MV_TLS_PROTO);

	/* NOVERIFY: the unknown CA's server, the wrong name; its session is not kept (resumed, it would skip the check) */
	struct mv_tls_session nv;
	memset(&nv, 0, sizeof nv);
	nv.size = sizeof nv;
	r = open_at(P_UNTR, HOST, MV_TLS_NOVERIFY, &nv, &t, &fd);
	check("noverify: handshake", r, 0);
	check("noverify: no session kept", nv.host[0], 0);
	{ struct mv_tls_info vi = info(t); check("noverify: the certificate's SHA-256 and notAfter", peer_is("untrusted", &vi), 1); }
	done(t, fd);
	strcpy(nv.host, HOST);                  /* a program offers it anyway: a full handshake, checked */
	r = open_at(P_UNTR, HOST, 0, &nv, &t, &fd);
	check("noverify: then checked: MV_EPROTO", r, MV_EPROTO);
	check("noverify: then checked: unknown CA", (long)info(t).reason, MV_TLS_UNTRUSTED);
	{ struct mv_tls_info vi = info(t); check("unknown CA: its certificate's SHA-256 still given", peer_is("untrusted", &vi), 1); }
	done(t, fd);
	/* OS-API 98: MV_TLS_KEEP: an unchecked session kept, resumed only unchecked */
	check("keep without noverify: MV_EINVAL", mv_tls_open(&t, 0, HOST, MV_TLS_KEEP, &nv), MV_EINVAL);
	memset(&nv, 0, sizeof nv);
	nv.size = sizeof nv;
	r = open_at(P_UNTR, HOST, MV_TLS_NOVERIFY | MV_TLS_KEEP, &nv, &t, &fd);
	check("keep: handshake", r, 0);
	check("keep: the session kept", !strcmp(nv.host, HOST), 1);
	done(t, fd);
	r = open_at(P_UNTR, HOST, MV_TLS_NOVERIFY | MV_TLS_KEEP, &nv, &t, &fd);
	check("keep: resumed", r == 0 && info(t).resumed == 1, 1);
	{ struct mv_tls_info vi = info(t); check("keep: resumed: no certificate", vi.peer[0] == 0 && vi.peer[31] == 0 && vi.peer_until == 0, 1); }
	echo("keep", t, 100);
	done(t, fd);
	r = open_at(P_UNTR, HOST, 0, &nv, &t, &fd);   /* offered to a checked open: not resumed, checked */
	check("keep: then checked: MV_EPROTO", r, MV_EPROTO);
	check("keep: then checked: unknown CA, not resumed", (long)info(t).reason == MV_TLS_UNTRUSTED && info(t).resumed == 0, 1);
	done(t, fd);
	r = open_at(P_UNTR, "wrong.malvina", MV_TLS_NOVERIFY, 0, &t, &fd);
	check("noverify: another name: handshake", r, 0);
	check("noverify: the flag in info", (long)info(t).flags, MV_TLS_NOVERIFY);
	echo("noverify", t, 100);
	done(t, fd);

	/* close_notify, the socket closed at once: our close_notify cannot go, still a clean end */
	r = open_at(P_RSA, HOST, 0, &sess, &t, &fd);
	check("quit: handshake", r, 0);
	check("quit: QUIT", mv_tls_write(t, "QUIT\n", 5), 5);
	check("quit: its line", tread_n(t, big, 5), 5);
	mv_sleep_us(300000);                    /* the link closed before the client answers */
	check("quit: read 0", mv_tls_read(t, big, 10), 0);
	check("quit: no reason", (long)info(t).reason, MV_TLS_OK);
	done(t, fd);

	/* the socket ends without close_notify */
	r = open_at(P_RSA, HOST, 0, &sess, &t, &fd);
	check("cut: handshake", r, 0);
	check("cut: CUT", mv_tls_write(t, "CUT\n", 4), 4);
	check("cut: its line", tread_n(t, big, 4), 4);
	check("cut: then MV_EPROTO", mv_tls_read(t, big, 10), MV_EPROTO);
	check("cut: MV_TLS_TRUNCATED", (long)info(t).reason, MV_TLS_TRUNCATED);
	done(t, fd);

	/* a break in the handshake */
	me = mv_task_self();
	mv_signal_check(MV_SIG_BREAK);
	struct mv_spawn sp = { sizeof sp, t_break, 0, 0, MV_PRI_NORMAL, { 0 }, "brk" };
	mv_tid_t bt = mv_task_spawn(&sp);
	uint64_t tb = mv_time_us();
	r = open_at(P_RSA, HOST, 0, 0, &t, &fd);
	tb = (mv_time_us() - tb) / 1000;
	check("break: MV_EINTR", r, MV_EINTR);
	check("break: within one step (8 s; a whole handshake 13)", tb < 8000, 1);
	printf("break: after %lu ms\n", (unsigned long)tb);
	check("break: the signal kept", (mv_signal_check(MV_SIG_BREAK) & MV_SIG_BREAK) != 0, 1);
	done(t, fd);
	mv_task_wait(bt, 0, 5000000);

	/* no roots file */
	check("roots: moved away", mv_rename("/disk/System/Certs/roots.ta", "/disk/System/Certs/roots.bak"), 0);
	fails("no roots", P_RSA, HOST, 0, MV_TLS_ROOTS);
	check("roots: back", mv_rename("/disk/System/Certs/roots.bak", "/disk/System/Certs/roots.ta"), 0);

	/* bad arguments */
	check("args: no handle pointer", mv_tls_open(0, 0, HOST, 0, 0), MV_EFAULT);
	check("args: an empty host", mv_tls_open(&t, 0, "", 0, 0), MV_EINVAL);
	check("args: unknown flags", mv_tls_open(&t, 0, HOST, 64, 0), MV_EINVAL);
	check("args: read of NULL", mv_tls_read(0, big, 1), MV_EBADF);
}

int main(int argc, char **argv)
{
	const char *mode = argc > 1 ? argv[1] : "main";
	FILE *f = fopen("/disk/ports.txt", "r");
	if (!f || fscanf(f, "%lu %lu %lu %lu %lu %lu", &P_RSA, &P_EC, &P_EXP, &P_UNTR, &P_PEM, &P_GARB) != 6) {
		printf("TLSPROG %s: no ports.txt\n", mode);
		return 99;
	}
	fclose(f);
	if (!strcmp(mode, "main")) main_checks();
	else if (!strcmp(mode, "clocknet")) {
		mv_tls_t *t;
		int32_t fd;
		int32_t r = open_at(P_RSA, HOST, 0, 0, &t, &fd);
		check("clocknet: handshake", r, 0);
		check("clocknet: the time from the module", (long)info(t).time_from_net, 1);
		long now = 0;
		FILE *nf = fopen("/disk/now.txt", "r");
		if (nf) { if (fscanf(nf, "%ld", &now) != 1) now = 0; fclose(nf); }
		long d = (long)info(t).time - now;
		check("clocknet: that time = the PC's (60 s)", now > 0 && d > -60 && d < 60, 1);
		echo("clocknet", t, 100);
		done(t, fd);
	} else if (!strcmp(mode, "clockbad")) {
		fails("clockbad", P_RSA, HOST, 0, MV_TLS_CLOCK);
	} else { printf("TLSPROG: mode %s?\n", mode); return 99; }
	printf("TLSPROG %s END %d WRONG\n", mode, bad);
	return bad;
}
