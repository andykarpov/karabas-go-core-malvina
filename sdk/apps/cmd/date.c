/* date [+FORMAT] | date -s "YYYY-MM-DD HH:MM[:SS]": the clock's time (as the top bar shows it: no time zones
 * yet), by default "YYYY-MM-DD HH:MM:SS", or as FORMAT says (strftime: %Y %m %d %H %M %S %a %b ...);
 * -s sets the clock. */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "cmd.h"
#include "exec.h"

#define USAGE "date [+FORMAT] | date -s \"YYYY-MM-DD HH:MM[:SS]\""

static int64_t days(int y, int m, int d)        /* since 1970-01-01, the Gregorian calendar */
{
	y -= m <= 2;
	int64_t era = (y >= 0 ? y : y - 399) / 400;
	int64_t yoe = y - era * 400;
	int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + doe - 719468;
}

int main(int argc, char **argv)
{
	cmd_name = "date";
	if (argc == 3 && !strcmp(argv[1], "-s")) {
		int y, mo, d, h, mi, s = 0;
		char extra;
		int k = sscanf(argv[2], "%d-%d-%d %d:%d:%d%c", &y, &mo, &d, &h, &mi, &s, &extra);
		static const int mdays[] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
		int leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
		if ((k != 5 && k != 6) || y < 1980 || y > 2099 || mo < 1 || mo > 12 || d < 1 || d > mdays[mo - 1]
		    || (mo == 2 && d == 29 && !leap) || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 59) {
			errs(argv[2], "not a time");
			cmd_usage(USAGE);
		}
		mv_err_t r = mv_clock_set(days(y, mo, d) * 86400 + h * 3600 + mi * 60 + s);
		return r < 0 ? err("the clock", (int)-r) : 0;
	}
	const char *fmt = "%Y-%m-%d %H:%M:%S";
	if (argc == 2 && argv[1][0] == '+') fmt = argv[1] + 1;
	else if (argc != 1) cmd_usage(USAGE);
	time_t t = (time_t)mv_clock();
	struct tm tm;
	char b[256];
	if (!gmtime_r(&t, &tm)) return errs("the clock", "out of range");
	size_t n = strftime(b, sizeof b, fmt, &tm);
	out(b, n);
	outc('\n');
	out_flush();
	return 0;
}
