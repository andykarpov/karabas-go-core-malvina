/* Н1.2 n1sock, the first task of the OS image: the net task (os/net/net.c) and sockets (os/exec/stream.c) against
 * the emulator's ESP8266 (src/emu/esp8266.c) and servers on the PC (tests/n1sock/servers.py: their ports in
 * /disk/ports.txt), and a program on the BSD calls (tests/n1sock/sockprog.c, os/libc/sock.c). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "net.h"
#include "libs.h"
#include "fs.h"
#include "../../os/exec/sock.h"

void __mv_kdebug(const char *s);
int32_t __mv_net_start(void);
mv_err_t __mv_net_quit(void);
mv_err_t __mv_fs_quit(void);
void __mv_stream_count(uint32_t *npipes, uint32_t *nends);

static int bad;
static void say(const char *f, ...)
{
	char b[256];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-52s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-52s %s  %s\n", what, got, ok ? "ok" : "WRONG");
	if (!ok) { say("    want %s\n", want); bad++; }
}
static uint32_t sram_free(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m.sram_free; }
static long in_use(void) { uint32_t a, b; __mv_stream_count(&a, &b); return (long)(a * 1000 + b); }
static long links(void) { struct mv_net_status s = { sizeof s }; mv_net_status(&s); return (long)s.links; }
static uint8_t pat(uint32_t i) { return (uint8_t)((i * 7 + (i >> 8)) & 255); }
#define LOCAL MV_NET_IP(127, 0, 0, 1)

static uint32_t port_echo, port_src, port_sink, port_udp, port_none, port_verdict;

/* all of n bytes, or what came before the end / an error */
static int32_t read_n(int32_t fd, uint8_t *b, uint32_t n)
{
	uint32_t got = 0;
	while (got < n) {
		int32_t r = mv_read(fd, b + got, n - got);
		if (r < 0) return r;
		if (!r) break;
		got += (uint32_t)r;
	}
	return (int32_t)got;
}
static int32_t tcp(uint32_t port)
{
	int32_t fd = mv_net_socket(MV_NET_TCP);
	if (fd < 0) return fd;
	int32_t r = mv_net_connect(fd, LOCAL, port);
	if (r) { mv_close(fd); return r; }
	return fd;
}
static int32_t send_line(int32_t fd, uint32_t n)
{
	char b[16];
	int k = snprintf(b, sizeof b, "%lu\n", (unsigned long)n);
	return mv_write(fd, b, (uint32_t)k);
}
static void wait_free(long want)          /* the net task frees closed sockets after their link is closed */
{
	for (int i = 0; i < 200 && in_use() != want; i++) mv_sleep_us(10000);
}

/* threads */
static mv_tid_t main_task;
static int32_t t_break(void *a) { (void)a; mv_sleep_us(30000); mv_signal(main_task, MV_SIG_BREAK); return 0; }
static int32_t t_echo_late(void *a) { mv_sleep_us(40000); return mv_write((int32_t)(intptr_t)a, "late", 4); }

static mv_tid_t prog_fd(const char *a1, const char *a2, int32_t f0)
{
	const char *av[] = { "sockprog", a1, a2, 0 };
	struct mv_exec x = { sizeof x, "/disk/sockprog.mvx", av, 0, 0, { f0, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&x);
}
static mv_tid_t prog(const char *a1, const char *a2) { return prog_fd(a1, a2, -1); }
static int32_t reap(mv_tid_t c)
{
	int32_t code = -1000;
	return c >= 0 && mv_proc_wait(c, &code, 10000000) == c ? code : -1000;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	static uint8_t big[65536], back[65536];
	char b[256];
	main_task = mv_task_self();
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	check("the fs task starts", __mv_fs_start(), 0);
	int32_t f = mv_open("/disk/ports.txt", MV_O_RDONLY, 0);
	int32_t n = f >= 0 ? mv_read(f, b, sizeof b - 1) : -1;
	b[n > 0 ? n : 0] = 0;
	mv_close(f);
	unsigned long p[7] = { 0 };
	int np = sscanf(b, "%lu %lu %lu %lu %lu %lu %lu", &p[0], &p[1], &p[2], &p[3], &p[4], &p[5], &p[6]);
	check("the ports of the PC's servers", np >= 6, 1);
	int silent = np == 7 && p[6] == 1;     /* run.sh: --esp-faults 2, no module answers */
	port_echo = p[0]; port_src = p[1]; port_sink = p[2]; port_udp = p[3]; port_none = p[4]; port_verdict = p[5];

	/* no net task */
	struct mv_net_status st = { sizeof st };
	check("before the net task: mv_net_socket MV_ENOSYS", mv_net_socket(MV_NET_TCP), MV_ENOSYS);
	check("  mv_net_status MV_ENOSYS", mv_net_status(&st), MV_ENOSYS);
	check("  nothing in use", in_use(), 0);

	/* Н1.3: the entropy pool: interrupts stir it between two reads; at most 32 bytes given */
	{
		uint32_t w1[10], w2[8];
		memset(w1, 0xEE, sizeof w1);
		uint32_t c1 = mv_entropy(w1, 40);
		mv_sleep_us(30000);
		uint32_t c2 = mv_entropy(w2, 32);
		int diff = 0;
		for (int i = 0; i < 8; i++) diff += w1[i] != w2[i];
		check("entropy: interrupts stirred in between", c2 > c1 + 20, 1);
		check("entropy: every word of the pool changed", diff, 8);
		check("entropy: 32 bytes at most", w1[8] == 0xEEEEEEEEu && w1[9] == 0xEEEEEEEEu, 1);
	}
	long now = 0;                           /* run.sh: the PC's time, for mv_net_time */
	f = mv_open("/disk/now.txt", MV_O_RDONLY, 0);
	n = f >= 0 ? mv_read(f, b, sizeof b - 1) : -1;
	b[n > 0 ? n : 0] = 0;
	mv_close(f);
	sscanf(b, "%ld", &now);

	/* the module */
	check("the net task starts", __mv_net_start(), 0);
	uint32_t m0 = sram_free();
	if (silent) {                           /* no module: the calls end with their errors, after the probe at most */
		struct mv_net_ap a1[2];
		uint32_t ip1 = 0;
		uint64_t t1 = mv_time_us();
		check("silent: scan MV_ENODEV", mv_net_scan(MV_NET_ESP8266, a1, 2), MV_ENODEV);
		check("  after the probe, in 4 s", mv_time_us() - t1 < 4000000, 1);
		check("  status: no modules", (mv_net_status(&st), (long)st.modules), 0);
		t1 = mv_time_us();
		check("  join MV_ENODEV", mv_net_join(MV_NET_ESP8266, "simnet", "secret"), MV_ENODEV);
		check("  ping MV_ENETDOWN", mv_net_ping(LOCAL), MV_ENETDOWN);
		check("  resolve a name MV_ENETDOWN", mv_net_resolve("localhost", &ip1), MV_ENETDOWN);
		int64_t tm1;
		check("  time MV_ENETDOWN", mv_net_time(&tm1), MV_ENETDOWN);
		int32_t s1 = mv_net_socket(MV_NET_TCP);
		check("  socket", s1 >= 0, 1);
		check("  connect MV_ENETDOWN", mv_net_connect(s1, LOCAL, port_echo), MV_ENETDOWN);
		mv_close(s1);
		check("  all at once (no second probe waited for)", mv_time_us() - t1 < 500000, 1);
		wait_free(0);
		check("  nothing in use", in_use(), 0);
		check("net ends", __mv_net_quit(), 0);
		check("fs ends", __mv_fs_quit(), 0);
		say("N1SOCK END %d WRONG\n", bad);
		return bad;
	}
	check("mv_net_status at once: 0", mv_net_status(&st), 0);
	for (int i = 0; i < 300 && !st.modules; i++) { mv_sleep_us(10000); mv_net_status(&st); }   /* the module is looked for */
	check("  ESP8266 there, no ESP32", (long)st.modules, 1 << MV_NET_ESP8266);
	check("  joined", (long)st.joined, 1 << MV_NET_ESP8266);
	check_s("  its network", st.ssid[MV_NET_ESP8266], "simnet");
	check("  its address", (long)st.ip[MV_NET_ESP8266], (long)MV_NET_IP(192, 168, 1, 114));
	check("  921600 (AT+UART_CUR, flow control)", (long)st.speed, 921600);
	check("  no links", (long)st.links, 0);
	int64_t tm = 0;                         /* Н1.3: the module's SNTP (the emulator: the PC's time 1 s after its CFG) */
	check("time (AT+CIPSNTPTIME?)", mv_net_time(&tm), 0);
	check("  = the PC's (60 s)", now > 0 && tm - now > -60 && tm - now < 60, 1);
	check("  no pointer: MV_EFAULT", mv_net_time(0), MV_EFAULT);
	uint32_t ip = 0;
	check("resolve 1.2.3.4 (no module)", mv_net_resolve("1.2.3.4", &ip), 0);
	check("  the address", (long)ip, (long)MV_NET_IP(1, 2, 3, 4));
	check("resolve localhost (AT+CIPDOMAIN)", mv_net_resolve("localhost", &ip), 0);
	check("  127.0.0.1", (long)ip, (long)LOCAL);
	{       /* О39: the name again (another case): the cache, no AT+CIPDOMAIN (its round trip: milliseconds) */
		uint32_t ip2 = 0;
		uint64_t q0 = mv_time_us();
		mv_err_t r2 = mv_net_resolve("LocalHost", &ip2);
		uint32_t us = (uint32_t)(mv_time_us() - q0);
		check("  again (LocalHost): from the cache, under 1 ms", r2 == 0 && ip2 == LOCAL && us < 1000, 1);
	}
	check("resolve a name nobody knows", mv_net_resolve("no-such-host.invalid", &ip), MV_EHOSTUNREACH);
	check("resolve a name with a quote", mv_net_resolve("a\"b", &ip), MV_EINVAL);
	check("ping 127.0.0.1: 1 ms", mv_net_ping(LOCAL), 1);
	struct mv_net_ap ap[4];
	check("scan: 3 networks", mv_net_scan(MV_NET_ESP8266, ap, 4), 3);
	check_s("  the first", ap[0].ssid, "simnet");
	check("  its signal", ap[0].rssi, -50);
	check("  its channel, a password", ap[0].channel * 10 + ap[0].secure, 61);
	check_s("  the second (UTF-8)", ap[1].ssid, "Соседи 5G");
	check("  the third: open", ap[2].secure, 0);
	check("scan into 1: all counted", mv_net_scan(MV_NET_ESP8266, ap, 1), 3);
	check("scan ESP32: MV_ENODEV", mv_net_scan(MV_NET_ESP32, ap, 4), MV_ENODEV);

	/* TCP echo */
	int32_t s = mv_net_socket(MV_NET_TCP);
	check("socket: a descriptor (fs's numbers)", s >= 3, 1);
	check("read before connect: MV_ENOTCONN", mv_read(s, b, 4), MV_ENOTCONN);
	check("write before connect: MV_ENOTCONN", mv_write(s, "x", 1), MV_ENOTCONN);
	check("mv_net_error before connect", mv_net_error(s), MV_ENOTCONN);
	check("connect to the echo", mv_net_connect(s, LOCAL, port_echo), 0);
	check("  a link", links(), 1);
	check("  connect again: MV_EISCONN", mv_net_connect(s, LOCAL, port_echo), MV_EISCONN);
	uint32_t pip = 0, pport = 0;
	check("mv_net_peer", mv_net_peer(s, &pip, &pport), 0);
	check("  its port", (long)pport, (long)port_echo);
	struct mv_stat sst = { sizeof sst };
	check("fstat: a socket", mv_fstat(s, &sst), 0);
	check("  MV_S_IFSOCK", (long)(sst.mode & MV_S_IFMT), MV_S_IFSOCK);
	check("write 23 bytes (UTF-8)", mv_write(s, "Привет, сеть!", 23), 23);
	memset(b, 0, sizeof b);
	check("the echo", read_n(s, (uint8_t *)b, 23), 23);
	check_s("  the bytes", b, "Привет, сеть!");
	for (uint32_t i = 0; i < sizeof big; i++) big[i] = pat(i);
	check("write 10000 (pieces: the ring is 4096)", mv_write(s, big, 10000), 10000);
	check("  10000 back", read_n(s, back, 10000), 10000);
	check("  the same", memcmp(big, back, 10000), 0);

	/* non-blocking, poll, a break */
	check("O_NONBLOCK", mv_fcntl(s, MV_F_SETFL, MV_O_NONBLOCK), 0);
	check("  read: MV_EAGAIN", mv_read(s, b, 4), MV_EAGAIN);
	struct mv_pollfd pf[2];
	int32_t pp[2];
	check("a pipe", mv_pipe(pp), 0);
	pf[0] = (struct mv_pollfd){ pp[0], MV_POLL_IN, 0 };
	pf[1] = (struct mv_pollfd){ s, MV_POLL_IN, 0 };
	check("poll a pipe and the socket: nothing", mv_poll(pf, 2, 0), 0);
	struct mv_spawn sp = { sizeof sp, t_echo_late, (void *)(intptr_t)s, 0, MV_PRI_NORMAL, { 0 }, "late" };
	mv_task_spawn(&sp);
	check("  a thread writes, the echo wakes the poll", mv_poll(pf, 2, 2000000), 1);
	check("  the socket readable, the pipe not", pf[1].revents * 100 + pf[0].revents, MV_POLL_IN * 100);
	check("  the echo", read_n(s, (uint8_t *)b, 4), 4);
	mv_close(pp[0]); mv_close(pp[1]);
	check("back to blocking", mv_fcntl(s, MV_F_SETFL, 0), 0);
	uint64_t t0 = mv_time_us();
	check("4 bytes there and back", (mv_write(s, "fast", 4), read_n(s, (uint8_t *)b, 4)), 4);
	check("  within 50 ms (IRQ NET wakes the net task)", mv_time_us() - t0 < 50000, 1);
	int32_t d = mv_dup(s);
	check("dup", d > s, 1);
	check("  close the first", mv_close(s), 0);
	check("  the copy still talks", (mv_write(d, "dup!", 4), read_n(d, (uint8_t *)b, 4)), 4);
	s = d;
	check("a child gets the socket as its 0", reap(prog_fd("fd0", "", s)), 0);
	memset(b, 0, 8);
	check("  its words come back here", read_n(s, (uint8_t *)b, 6), 6);
	check_s("  the bytes", b, "child!");
	check("  the link still ours", links(), 1);
	struct mv_spawn sb = { sizeof sb, t_break, 0, 0, MV_PRI_NORMAL, { 0 }, "brk" };
	mv_task_spawn(&sb);
	check("a blocked read, a break: MV_EINTR", mv_read(s, b, 4), MV_EINTR);
	mv_wait(MV_SIG_BREAK, 0);
	check("close", mv_close(s), 0);
	wait_free(0);
	check("  the link closed, the socket freed", links() * 10000 + in_use(), 0);

	/* the source: 64 KB, a slow reader first (the module keeps 2920, its window closed), then the close */
	s = tcp(port_src);
	check("connect to the source", s >= 0, 1);
	check("  ask 65536", send_line(s, 65536), 6);
	mv_sleep_us(300000);                    /* nobody reads: the ring fills, the module keeps the rest */
	check("  1000 now", read_n(s, back, 1000), 1000);
	mv_sleep_us(100000);
	int32_t got = read_n(s, back + 1000, 65536 - 1000);
	check("  the rest", got, 65536 - 1000);
	int same = 1;
	for (uint32_t i = 0; i < 65536; i++) if (back[i] != pat(i)) { same = 0; break; }
	check("  the pattern", same, 1);
	check("  then the end: 0", mv_read(s, b, 10), 0);
	struct mv_pollfd ph = { s, MV_POLL_IN, 0 };
	check("  poll: one", mv_poll(&ph, 1, 0), 1);
	check("  readable, hung up", ph.revents, MV_POLL_IN | MV_POLL_HUP);
	check("  write after the end: MV_EPIPE", mv_write(s, "x", 1), MV_EPIPE);
	mv_close(s);

	/* the sink: 30000 bytes up */
	s = tcp(port_sink);
	check("connect to the sink", s >= 0, 1);
	send_line(s, 30000);
	check("write 30000", mv_write(s, big, 30000), 30000);
	uint32_t sum = 0;
	for (uint32_t i = 0; i < 30000; i++) sum += pat(i);
	memset(b, 0, sizeof b);
	t0 = mv_time_us();
	int32_t k = read_n(s, (uint8_t *)b, 64);
	check("  its answer", k > 0, 1);
	check("  soon: the net task idle, IRQ NET wakes it", mv_time_us() - t0 < 300000, 1);
	char want[64];
	snprintf(want, sizeof want, "ok 30000 %lu", (unsigned long)sum);
	if (k > 0 && b[k - 1] == '\n') b[k - 1] = 0;
	check_s("  ok, all of it, the sum", b, want);
	mv_close(s);

	/* written, then closed at once: what was written still goes (the module gets CIPCLOSE after it) */
	s = tcp(port_sink);
	check("connect to the sink again", s >= 0, 1);
	send_line(s, 6000);
	check("write 6000", mv_write(s, big, 6000), 6000);
	check("  and close at once", mv_close(s), 0);
	s = tcp(port_verdict);
	check("connect to the verdicts", s >= 0, 1);
	mv_write(s, "0\n", 2);                 /* the sink's latest connection */
	memset(b, 0, sizeof b);
	k = read_n(s, (uint8_t *)b, 64);
	sum = 0;
	for (uint32_t i = 0; i < 6000; i++) sum += pat(i);
	snprintf(want, sizeof want, "ok 6000 %lu", (unsigned long)sum);
	if (k > 0 && b[k - 1] == '\n') b[k - 1] = 0;
	check_s("  the sink got all 6000", b, want);
	mv_close(s);

	/* UDP */
	int32_t u = mv_net_socket(MV_NET_UDP);
	check("UDP socket", u >= 0, 1);
	check("  connect", mv_net_connect(u, LOCAL, port_udp), 0);
	check("  1 byte", mv_write(u, "A", 1), 1);
	check("  100 bytes", mv_write(u, big, 100), 100);
	check("  1472 bytes", mv_write(u, big, 1472), 1472);
	check("  1473: MV_EMSGSIZE", mv_write(u, big, 1473), MV_EMSGSIZE);
	check("  back: 1", mv_read(u, back, 2000), 1);
	check("  back: 100 (a datagram a read)", mv_read(u, back, 2000), 100);
	check("  back: 10 of 1472 (the rest lost)", mv_read(u, back, 10), 10);
	check("  the bytes", memcmp(back, big, 10), 0);
	check("  nothing more (non-blocking)", (mv_fcntl(u, MV_F_SETFL, MV_O_NONBLOCK), mv_read(u, back, 10)), MV_EAGAIN);
	mv_close(u);

	/* refused, five links */
	s = mv_net_socket(MV_NET_TCP);
	check("connect to a closed port: MV_ECONNREFUSED", mv_net_connect(s, LOCAL, port_none), MV_ECONNREFUSED);
	check("  mv_net_error", mv_net_error(s), MV_ECONNREFUSED);
	mv_close(s);
	wait_free(0);
	int32_t five[6];
	int ok5 = 1;
	for (int i = 0; i < 5; i++) { five[i] = tcp(port_echo); ok5 &= five[i] >= 0; }
	check("five links at once", ok5, 1);
	check("  status: 5", links(), 5);
	five[5] = mv_net_socket(MV_NET_TCP);
	check("  the sixth: MV_ENFILE", mv_net_connect(five[5], LOCAL, port_echo), MV_ENFILE);
	int all = 1;
	for (int i = 0; i < 5; i++) {
		char m[2] = { (char)('a' + i), 0 };
		all &= mv_write(five[i], m, 1) == 1;
	}
	for (int i = 4; i >= 0; i--) { char c = 0; all &= mv_read(five[i], &c, 1) == 1 && c == 'a' + i; }
	check("  each its own echo", all, 1);
	mv_close(five[0]);
	int32_t r = MV_ENFILE;
	for (int i = 0; i < 100 && r == MV_ENFILE; i++) { r = mv_net_connect(five[5], LOCAL, port_echo); if (r == MV_ENFILE) mv_sleep_us(10000); }
	check("  one closed: the sixth connects", r, 0);
	for (int i = 1; i < 6; i++) mv_close(five[i]);

	/* non-blocking connect */
	s = mv_net_socket(MV_NET_TCP);
	mv_fcntl(s, MV_F_SETFL, MV_O_NONBLOCK);
	check("non-blocking connect: MV_EINPROGRESS", mv_net_connect(s, LOCAL, port_echo), MV_EINPROGRESS);
	r = mv_net_connect(s, LOCAL, port_echo);   /* the net task (above us) may have connected it meanwhile */
	check("  again: MV_EALREADY (or MV_EISCONN)", r == MV_EALREADY || r == MV_EISCONN, 1);
	struct mv_pollfd po = { s, MV_POLL_OUT, 0 };
	check("  poll: writable", mv_poll(&po, 1, 2000000), 1);
	check("  mv_net_error: 0", mv_net_error(s), 0);
	mv_close(s);
	wait_free(0);
	check("all closed: nothing in use", in_use() * 10 + links(), 0);

	/* a program on the BSD calls; one killed with its socket open */
	snprintf(b, sizeof b, "%lu", (unsigned long)port_echo);
	check("sockprog echo (getaddrinfo, socket, connect ...)", reap(prog("echo", b)), 0);
	snprintf(b + 64, 64, "%lu", (unsigned long)port_none);
	check("sockprog refused: ECONNREFUSED", reap(prog("refused", b + 64)), 111);
	mv_tid_t h = prog("hold", b);
	for (int i = 0; i < 300 && links() != 1; i++) mv_sleep_us(10000);
	check("sockprog holds a link", links(), 1);
	check("  killed", mv_task_kill(h), 0);
	reap(h);
	wait_free(0);
	check("  its link closed, its socket freed", links() * 10000 + in_use(), 0);

	/* the Wi-Fi */
	check("join with a wrong password: MV_EACCES", mv_net_join(MV_NET_ESP8266, "simnet", "bad"), MV_EACCES);
	mv_net_status(&st);
	check("  not joined", (long)st.joined, 0);
	s = mv_net_socket(MV_NET_TCP);
	check("  connect: MV_ENETDOWN", mv_net_connect(s, LOCAL, port_echo), MV_ENETDOWN);
	mv_close(s);
	check("join", mv_net_join(MV_NET_ESP8266, "simnet", "secret"), 0);
	for (int i = 0; i < 100; i++) { mv_net_status(&st); if (st.ip[0]) break; mv_sleep_us(10000); }
	check("  joined, its address again", (long)st.ip[0], (long)MV_NET_IP(192, 168, 1, 114));
	check("leave", mv_net_join(MV_NET_ESP8266, 0, 0), 0);
	mv_net_status(&st);
	check("  not joined", (long)st.joined, 0);
	check("join again", mv_net_join(MV_NET_ESP8266, "simnet", "secret"), 0);
	check("join ESP32: MV_ENODEV", mv_net_join(MV_NET_ESP32, "x", "y"), MV_ENODEV);

	wait_free(0);
	check("nothing in use", in_use(), 0);
	check("no memory kept (sockets' rings freed)", (long)(m0 - sram_free()) < 4096, 1);
	check("net ends", __mv_net_quit(), 0);
	check("fs ends", __mv_fs_quit(), 0);
	say("N1SOCK END %d WRONG\n", bad);
	return bad;
}
