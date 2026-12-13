/* ping [-c COUNT] HOST (Н1.6): the module's ping (AT+PING of the ESP8266: no ICMP of our own) once a second until
 * COUNT or Ctrl+C, then the summary. Exit 0: a reply came, 1: none, 2: bad usage. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cmd.h"
#include "exec.h"
#include "net.h"

#define USAGE "ping [-c COUNT] HOST"

static void ipstr(char *b, size_t n, uint32_t ip)
{
	snprintf(b, n, "%u.%u.%u.%u", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 255), (unsigned)(ip >> 8 & 255), (unsigned)(ip & 255));
}

int main(int argc, char **argv)
{
	cmd_name = "ping";
	unsigned char on[128] = { 0 };
	char *val[128] = { 0 };
	int i = cmd_opts(argc, argv, "c:", USAGE, on, val);
	if (argc - i != 1) cmd_usage(USAGE);
	long count = 0;
	if (on['c']) {
		char *e;
		count = strtol(val['c'], &e, 10);
		if (*e || count < 1) { errs(val['c'], "not a count"); cmd_usage(USAGE); }
	}
	const char *host = argv[i];
	uint32_t ip;
	int32_t r = mv_net_resolve(host, &ip);
	if (r == MV_EHOSTUNREACH) return errs(host, "not found");
	if (r == MV_ETIMEDOUT) return errs(host, "not found (no answer from the DNS)");
	if (r < 0) return err(host, (int)-r);
	char a[16];
	ipstr(a, sizeof a, ip);
	outf("PING %s (%s)\n", host, a);
	out_flush();
	long sent = 0, got = 0, mn = 0, mx = 0, sum = 0;
	int stop = 0;
	while (!stop && (!count || sent < count)) {
		uint64_t t0 = mv_time_us();
		r = mv_net_ping(ip);
		if (r == MV_EINTR || cmd_break()) break;
		sent++;
		if (r >= 0) {
			got++;
			sum += r;
			if (got == 1 || r < mn) mn = r;
			if (r > mx) mx = r;
			outf("reply from %s: seq=%ld time=%ld ms\n", a, sent, (long)r);
		} else if (r == MV_ETIMEDOUT) outf("no reply from %s: seq=%ld\n", a, sent);
		else { err(host, (int)-r); stop = 1; }
		out_flush();
		if (count && sent >= count) break;
		for (uint64_t el; !stop && (el = mv_time_us() - t0) < 1000000;)
			if (mv_sleep_us((uint32_t)(1000000 - el)) == MV_EINTR || cmd_break()) stop = 1;
	}
	outf("--- %s ping ---\n%ld sent, %ld received, %ld%% lost\n", host, sent, got, sent ? (sent - got) * 100 / sent : 0);
	if (got) outf("min/avg/max = %ld/%ld/%ld ms\n", mn, sum / got, mx);
	out_flush();
	return got ? 0 : 1;
}
