/* host NAME... (Н1.6): the module's DNS (AT+CIPDOMAIN of the ESP8266: one IPv4 address a name). nslookup NAME...
 * (nslookup.c) is the same in nslookup's look. Exit 1: some name not found. */
#include <string.h>
#include "cmd.h"
#include "exec.h"
#include "net.h"

#ifndef NSLOOKUP
#define NSLOOKUP 0
#endif
#define USAGE (NSLOOKUP ? "nslookup NAME..." : "host NAME...")

int main(int argc, char **argv)
{
	cmd_name = NSLOOKUP ? "nslookup" : "host";
	unsigned char on[128] = { 0 };
	char *val[128] = { 0 };
	int i = cmd_opts(argc, argv, "", USAGE, on, val), bad = 0;
	if (i >= argc) cmd_usage(USAGE);
	for (; i < argc; i++) {
		uint32_t ip;
		int32_t r = mv_net_resolve(argv[i], &ip);
		if (r == MV_EINTR || cmd_break()) cmd_stop();
		if (r < 0) {
			bad = 1;
			if (r == MV_EHOSTUNREACH) errs(argv[i], "not found");
			else if (r == MV_ETIMEDOUT) errs(argv[i], "not found (no answer from the DNS)");   /* the real module: a name unknown */
			else err(argv[i], (int)-r);
			continue;
		}
		unsigned a = (unsigned)(ip >> 24), b = (unsigned)(ip >> 16 & 255), c = (unsigned)(ip >> 8 & 255), d = (unsigned)(ip & 255);
		if (NSLOOKUP) outf("Name:    %s\nAddress: %u.%u.%u.%u\n", argv[i], a, b, c, d);
		else outf("%s has address %u.%u.%u.%u\n", argv[i], a, b, c, d);
		out_flush();
	}
	return bad;
}
