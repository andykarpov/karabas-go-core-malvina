/* Н1.2 board: netcheck <PC address> <echo port> <source port> - from the terminal on the board, against
 * tests/n1sock/servers.py run on the PC with its LAN address (servers.py 0.0.0.0). Prints what it finds and
 * "NETCHECK <n> WRONG". Not a test of the emulator (n1sock is). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "net.h"

static int bad;
static void ck(const char *what, int ok) { printf("%-34s %s\n", what, ok ? "ok" : "WRONG"); if (!ok) bad++; }
static uint32_t pat(uint32_t i) { return (i * 7 + (i >> 8)) & 255; }
static void ipstr(char *b, uint32_t ip) { sprintf(b, "%u.%u.%u.%u", (unsigned)(ip >> 24), (unsigned)((ip >> 16) & 255), (unsigned)((ip >> 8) & 255), (unsigned)(ip & 255)); }

int main(int argc, char **argv)
{
	if (argc < 4) { printf("netcheck <PC address> <echo port> <source port>\n"); return 1; }
	static uint8_t b[4096];
	char s[32];
	struct mv_net_status st = { sizeof st };
	int32_t r = mv_net_status(&st);
	for (int i = 0; i < 300 && !r && !st.modules; i++) { mv_sleep_us(10000); r = mv_net_status(&st); }
	ipstr(s, st.ip[MV_NET_ESP8266]);
	printf("status %ld: modules %lu joined %lu ssid '%s' ip %s speed %lu links %lu\n", (long)r,
		(unsigned long)st.modules, (unsigned long)st.joined, st.ssid[MV_NET_ESP8266], s, (unsigned long)st.speed,
		(unsigned long)st.links);
	ck("ESP8266 found", r == 0 && (st.modules & (1 << MV_NET_ESP8266)));
	ck("921600", st.speed == 921600);
	ck("joined", st.joined & (1 << MV_NET_ESP8266));

	uint32_t pc = 0, ip = 0;
	ck("PC address", mv_net_resolve(argv[1], &pc) == 0);
	uint64_t t = mv_time_us();
	r = mv_net_resolve("example.com", &ip);
	ipstr(s, ip);
	printf("example.com: %ld %s, %lu ms\n", (long)r, s, (unsigned long)((mv_time_us() - t) / 1000));
	ck("DNS", r == 0 && ip);
	r = mv_net_ping(pc);
	printf("ping PC: %ld ms\n", (long)r);
	ck("ping", r >= 0);

	int32_t fd = mv_net_socket(MV_NET_TCP);
	t = mv_time_us();
	r = mv_net_connect(fd, pc, (uint32_t)atoi(argv[2]));
	printf("connect echo: %ld, %lu ms\n", (long)r, (unsigned long)((mv_time_us() - t) / 1000));
	ck("connect echo", r == 0);
	if (!r) {
		for (uint32_t i = 0; i < 3000; i++) b[i] = (uint8_t)pat(i);
		t = mv_time_us();
		ck("write 3000", mv_write(fd, b, 3000) == 3000);
		memset(b, 0, 3000);
		uint32_t got = 0;
		while (got < 3000) { int32_t k = mv_read(fd, b + got, 3000 - got); if (k <= 0) break; got += (uint32_t)k; }
		int same = got == 3000;
		for (uint32_t i = 0; same && i < 3000; i++) same = b[i] == pat(i);
		printf("echo 3000: %lu back, %lu ms\n", (unsigned long)got, (unsigned long)((mv_time_us() - t) / 1000));
		ck("echo the same", same);
	}
	mv_close(fd);

	fd = mv_net_socket(MV_NET_TCP);
	r = mv_net_connect(fd, pc, (uint32_t)atoi(argv[3]));
	ck("connect source", r == 0);
	if (!r) {
		const uint32_t n = 262144;
		int l = sprintf(s, "%lu\n", (unsigned long)n);
		mv_write(fd, s, (uint32_t)l);
		t = mv_time_us();
		uint32_t got = 0, wrong = 0;
		for (;;) {
			int32_t k = mv_read(fd, b, sizeof b);
			if (k <= 0) break;
			for (int32_t i = 0; i < k; i++) if (b[i] != pat(got + (uint32_t)i)) wrong++;
			got += (uint32_t)k;
		}
		uint32_t ms = (uint32_t)((mv_time_us() - t) / 1000);
		printf("source: %lu bytes, %lu wrong, %lu ms = %lu KB/s\n", (unsigned long)got, (unsigned long)wrong,
			(unsigned long)ms, (unsigned long)(ms ? got / ms : 0));
		ck("256 KB down, all right", got == n && !wrong);
	}
	mv_close(fd);
	printf("NETCHECK %d WRONG\n", bad);
	return bad;
}
