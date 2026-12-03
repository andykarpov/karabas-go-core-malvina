/* The clock: the board's real-time clock (kept by the MCU), and the C library's time() / localtime /
 * strftime on top of it. */
#include <stdio.h>
#include <time.h>
#include "mv.h"

int main(void)
{
	mv_time_t t;
	mv_rtc_get(&t);
	time_t now = time(0);
	struct tm *tm = gmtime(&now);
	char s[64];
	strftime(s, sizeof s, "%Y-%m-%d %H:%M:%S", tm);
	/* the output here does not depend on the date: it says whether the two agree */
	int same = tm->tm_year + 1900 == t.year && tm->tm_mon + 1 == t.month && tm->tm_mday == t.day && tm->tm_hour == t.hour;
	printf("rtc and time() agree: %s\n", same ? "yes" : "no");
	printf("year plausible: %s\n", t.year >= 2024 && t.year <= 2099 ? "yes" : "no");
	(void)s;   /* printf("%s\n", s) prints the time */
	return 0;
}
