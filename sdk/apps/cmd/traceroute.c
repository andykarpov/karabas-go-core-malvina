/* traceroute [-m HOPS] HOST (О70.2): the routers on the way to HOST. The ESP8266's firmware can neither set a packet's TTL nor hear a router's
 * answer; the ZiFi32 (Mini G) can: our own module (apps/tracemod) is loaded into it (mv_net_module, OS-API 104), which takes its Wi-Fi away
 * for some seconds. Exit 0: HOST answered, 1: not, 2: bad usage. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cmd.h"
#include "dos.h"
#include "exec.h"
#include "net.h"

#define USAGE "traceroute [-m HOPS] HOST"
extern const uint8_t trace_elf[], trace_elf_end[];

static uint32_t g32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void addr(const uint8_t *p) { outf("%u.%u.%u.%u", p[0], p[1], p[2], p[3]); }

int main(int argc, char **argv)
{
	cmd_name = "traceroute";
	unsigned char on[128] = { 0 };
	char *val[128] = { 0 }, word[33];
	int i = cmd_opts(argc, argv, "m:", USAGE, on, val);
	if (argc - i != 1) cmd_usage(USAGE);
	long max = 30;
	if (on['m']) {
		char *e;
		max = strtol(val['m'], &e, 10);
		if (*e || max < 1 || max > 64) { errs(val['m'], "not a number of hops (1 to 64)"); cmd_usage(USAGE); }
	}
	const char *host = argv[i];
	uint32_t ip;
	int32_t r = mv_net_resolve(host, &ip);
	if (r == MV_EINTR || cmd_break()) cmd_stop();
	struct mv_net_status s = { .size = sizeof s };
	if (r == MV_EHOSTUNREACH && !mv_net_status(&s) && s.joined & 1u << MV_NET_ESP8266) return errs(host, "not found");
	int n = r < 0 ? snprintf(word, sizeof word, "%s %ld", host, max)        /* no ESP8266 on a network: the ZiFi32 looks the name up */
		: snprintf(word, sizeof word, "%u.%u.%u.%u %ld", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 255), (unsigned)(ip >> 8 & 255), (unsigned)(ip & 255), max);
	if (n >= (int)sizeof word || strchr(host, ' ')) return errs(host, "the name is too long: give its address");
	int32_t fd = mv_net_module(trace_elf, (uint32_t)(trace_elf_end - trace_elf), word);
	if (fd == MV_EINTR || cmd_break()) { if (fd >= 0) mv_close(fd); cmd_stop(); }
	if (fd == MV_ENODEV) return errs("no ZiFi32", "only it can do this (Karabas Mini G)");
	if (fd == MV_ENETDOWN) return errs("the ZiFi32", "not on a Wi-Fi network (Settings, Network)");
	if (fd == MV_EBUSY) return errs("the ZiFi32", "busy: File Sharing, a sound or a download is at it");
	if (fd == MV_ENOEXEC) return errs("the ZiFi32", "its firmware takes no modules: it is too old");
	if (fd < 0) return err("the ZiFi32", (int)-fd);
	static uint8_t b[512] __attribute__((aligned(4)));
	int code = 1, end = 0;
	while (!end) {
		r = mv_net_module_next(fd, b, sizeof b, 500);
		if (cmd_break()) { mv_close(fd); cmd_stop(); }
		if (r == MV_ETIMEDOUT || r == MV_EINTR) continue;
		if (r == MV_ECONNRESET) { errs("the ZiFi32", "it started anew"); break; }
		if (r < 0) { err("the ZiFi32", (int)-r); break; }
		if (!r) { errs("the ZiFi32", "the module ended"); break; }
		if (b[0] == 0x70 && r == 5) {
			outf("traceroute to %s (", host);
			addr(b + 1);
			outf("), %ld hops at most\n", max);
		} else if (b[0] == 0x71 && r == 27) {
			static const char *const word_of[] = { "", "", "", "  no way to its network", "  no way to it", "  not let through" };
			const uint8_t *last = 0;
			outf("%2u", b[1]);
			for (int k = 0; k < 3; k++) {
				const uint8_t *a = b + 3 + 8 * k;
				uint32_t us = g32(a + 4);
				if (!us) { outs("  *"); continue; }
				if (!last || memcmp(last, a, 4)) { outs("  "); addr(a); }
				last = a;
				outf("  %lu.%lu ms", (unsigned long)(us / 1000), (unsigned long)(us % 1000 / 100));
			}
			outf("%s\n", b[2] < 6 ? word_of[b[2]] : "");
		} else if (b[0] == 0x72 && r == 6) {
			end = 1;
			if (b[1] == 0) code = 0;
			else if (b[1] == 1) outf("%s did not answer within %ld hops\n", host, max);
			else if (b[1] == 3) errs(host, "not found");
			else if (b[1] == 4) { char w[40]; snprintf(w, sizeof w, "no socket (error %lu)", (unsigned long)g32(b + 2)); errs("the ZiFi32", w); }
		}
		out_flush();
		if ((r = mv_net_module_reply(fd, 0, 0, 0)) < 0 && !end) { err("the ZiFi32", (int)-r); break; }
	}
	mv_close(fd);
	return code;
}
