/* Н1.4 board: fetchcheck - the ZiFi32 (ESP32) from the terminal on the board. Not a test of the emulator (n1zifi is).
 *   fetchcheck               its state: found, joined, network, address (and mv_net_time of the ESP8266)
 *   fetchcheck -s            the networks it finds
 *   fetchcheck -j SSID PWD   join (kept in /disk/System/esp32.net: the next start joins by itself)
 *   fetchcheck URL           mv_net_fetch: length, bytes, time, KB/s, how it ended, the start of the text
 *   fetchcheck -r            the wire: the module's registers (DIV 3, DIV 1), GET_VER, the answer
 * Prints "FETCHCHECK <n> WRONG". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "net.h"

static int bad;
static void ck(const char *what, int ok) { printf("%-34s %s\n", what, ok ? "ok" : "WRONG"); if (!ok) bad++; }
static void ipstr(char *b, uint32_t ip) { sprintf(b, "%u.%u.%u.%u", (unsigned)(ip >> 24), (unsigned)((ip >> 16) & 255), (unsigned)((ip >> 8) & 255), (unsigned)(ip & 255)); }

/* -r: the wire itself (the net task may probe meanwhile, every 30 s: run it twice if it looks odd) */
#define R16(a) (*(volatile uint16_t *)(a))

static uint8_t zx(uint8_t v) { R16(0xE05010) = v; return (uint8_t)R16(0xE05010); }
static void zcs(int div, int on) { R16(0xE05014) = (uint16_t)(div << 8 | on); }
static void raw(int div)
{
	uint8_t r[16];
	zcs(div, 1); zx(0x02); zx(0x00); zx(0xFF);
	for (int i = 0; i < 16; i++) r[i] = zx(0xFF);
	zcs(div, 0);
	printf("DIV %d regs:", div);
	for (int i = 0; i < 16; i++) printf(" %02X", r[i]);
	printf("\n");
}
static void rawcheck(void)
{
	raw(3); raw(1);
	zcs(1, 1); zx(0x01); zx(0x00); zx(0xFF); zx(0x02); zx(0x00); zcs(1, 0);   /* GET_VER */
	for (int i = 0; i < 6; i++) { mv_sleep_us(2000); raw(1); }
	mv_sleep_us(100000); raw(1);
}

int main(int argc, char **argv)
{
	if (argc >= 2 && !strcmp(argv[1], "-r")) { rawcheck(); return 0; }
	static uint8_t b[4096];
	char s[32];
	struct mv_net_status st = { sizeof st };
	int32_t r = mv_net_status(&st);
	for (int i = 0; i < 400 && !r && !(st.modules & (1 << MV_NET_ESP32)); i++) { mv_sleep_us(10000); r = mv_net_status(&st); }
	ipstr(s, st.ip[MV_NET_ESP32]);
	printf("status %ld: modules %lu joined %lu ESP32 '%s' %s\n", (long)r, (unsigned long)st.modules,
		(unsigned long)st.joined, st.ssid[MV_NET_ESP32], s);
	ck("ZiFi32 found", r == 0 && (st.modules & (1 << MV_NET_ESP32)));
	{                                   /* the ESP8266's SNTP (Н1.3, not seen on the board yet) */
		int64_t now = 0;
		uint64_t t = mv_time_us();
		int32_t e = mv_net_time(&now);
		printf("time (ESP8266 SNTP): %ld, %ld s since 1970, in %lu ms\n", (long)e, (long)now, (unsigned long)((mv_time_us() - t) / 1000));
	}
	if (argc >= 2 && !strcmp(argv[1], "-s")) {
		struct mv_net_ap ap[16];
		uint64_t t = mv_time_us();
		r = mv_net_scan(MV_NET_ESP32, ap, 16);
		printf("scan: %ld in %lu ms\n", (long)r, (unsigned long)((mv_time_us() - t) / 1000));
		for (int32_t i = 0; i < r && i < 16; i++) printf("  %4d dBm ch %2u %s %s\n", ap[i].rssi, ap[i].channel, ap[i].secure ? "*" : " ", ap[i].ssid);
		ck("scan", r > 0);
	} else if (argc >= 4 && !strcmp(argv[1], "-j")) {
		uint64_t t = mv_time_us();
		r = mv_net_join(MV_NET_ESP32, argv[2], argv[3]);
		mv_net_status(&st);
		ipstr(s, st.ip[MV_NET_ESP32]);
		printf("join: %ld in %lu ms, %s\n", (long)r, (unsigned long)((mv_time_us() - t) / 1000), s);
		ck("join", r == 0 && st.ip[MV_NET_ESP32]);
	} else if (argc >= 2 && argv[1][0] != '-') {
		struct mv_net_fetch fi = { sizeof fi };
		uint64_t t0 = mv_time_us();
		int32_t fd = mv_net_fetch(argv[1], &fi);
		uint64_t t1 = mv_time_us();
		printf("open: %ld in %lu ms, length %ld\n", (long)fd, (unsigned long)((t1 - t0) / 1000),
			fi.length == MV_NET_FETCH_UNKNOWN ? -1L : (long)fi.length);
		ck("open", fd >= 0);
		if (fd >= 0) {
			uint32_t got = 0, shown = 0;
			char head[64];
			for (;;) {
				r = mv_read(fd, b, sizeof b);
				if (r <= 0) break;
				for (int32_t i = 0; i < r && shown < sizeof head - 1; i++) head[shown++] = b[i] >= ' ' && b[i] < 127 ? (char)b[i] : '.';
				got += (uint32_t)r;
			}
			head[shown] = 0;
			uint64_t ms = (mv_time_us() - t1) / 1000;
			printf("read: %lu bytes in %lu ms = %lu KB/s, end %ld\n", (unsigned long)got, (unsigned long)ms,
				(unsigned long)(ms ? got / ms : 0), (long)r);
			printf("'%s'\n", head);
			mv_close(fd);
			ck("all of it", r == 0 && (fi.length == MV_NET_FETCH_UNKNOWN || got == fi.length));
		}
	} else if (argc >= 2) {
		printf("fetchcheck [-s | -j SSID PWD | URL]\n");
		return 1;
	}
	printf("FETCHCHECK %d WRONG\n", bad);
	return bad;
}
