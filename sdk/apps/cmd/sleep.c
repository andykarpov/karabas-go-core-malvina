/* sleep SECONDS: waits (a fraction too: 0.5); Ctrl+C ends it (О9.6а) */
#include <stdlib.h>
#include <time.h>
#include <errno.h>
#include "cmd.h"

#define USAGE "sleep SECONDS"

int main(int argc, char **argv)
{
	cmd_name = "sleep";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "", USAGE, on, val);
	if (argc - i != 1) cmd_usage(USAGE);
	char *e;
	double s = strtod(argv[i], &e);
	if (*e || e == argv[i] || s < 0 || s > 1e7) { errs(argv[i], "not a number of seconds"); cmd_usage(USAGE); }
	long long us = (long long)(s * 1e6 + 0.5);
	while (us > 0) {                        /* a step at a time: Ctrl+C seen within 0.1 s */
		long long d = us > 100000 ? 100000 : us;
		struct timespec t = { (time_t)(d / 1000000), (long)(d % 1000000) * 1000 };
		if (nanosleep(&t, 0) < 0 && errno == EINTR) cmd_stop();
		if (cmd_break()) cmd_stop();
		us -= d;
	}
	return 0;
}
