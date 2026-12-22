/* О6.1 o6clock: the board after load / reset - the RTC's registers are empty for a while (the MCU fills them later;
 * the emulator: --rtc-late 300): mv_clock gives the sane date first, then, read again (at most every 250 ms), the
 * RTC's time; mv_clock_set counts as a date read.
 * О39: then every 10 s mv_clock looks at the RTC: --rtc-jump 3600@3 (the time set in the board's menu) is taken
 * at the second look, a time set here stays (the MCU keeps it), --rtc-stop 50 (the MCU's I2C hung: its last time
 * on and on) is not taken. */
#include <stdarg.h>
#include <stdio.h>
#include "exec.h"

void __mv_kdebug(const char *s);
static int bad;
static void check(const char *what, long got, long want)
{
	char b[200];
	snprintf(b, sizeof b, "%-64s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	__mv_kdebug(b);
	if (got != want) bad++;
}
#define FALLBACK 1767225600LL           /* 2026-01-01 00:00 UTC: the kernel's date when the RTC has none */

int32_t k_init_task(void *arg)
{
	(void)arg;
	int64_t t0 = mv_clock();
	check("the RTC empty at the start: the sane date (2026-01-01, its first minute)", t0 >= FALLBACK && t0 < FALLBACK + 60, 1);
	mv_sleep_us(100000);
	check("  100 ms on (the RTC still empty): still that date", mv_clock() < FALLBACK + 60, 1);
	mv_sleep_us(500000);
	int64_t t1 = mv_clock();
	check("  the RTC filled: its time, not the sane date's", t1 < FALLBACK || t1 >= FALLBACK + 60, 1);
	mv_sleep_us(1100000);
	int64_t t2 = mv_clock();
	check("  then on as usual: 1 or 2 s later", t2 - t1 >= 1 && t2 - t1 <= 2, 1);
	mv_sleep_us(9000000);                   /* 10.7 s: the RTC moved by an hour at 3 s, one look (10.3 s) */
	int64_t t3 = mv_clock();
	check("О39: the RTC moved an hour: not after one look", t3 - t2 >= 8 && t3 - t2 <= 10, 1);
	mv_sleep_us(12000000);                  /* 22.7 s: the second look (20.3 s) */
	t3 = mv_clock();
	check("  taken after the second", t3 - t2 >= 3600 + 20 && t3 - t2 <= 3600 + 22, 1);
	int64_t set = t3 + 86400 * 3;
	mv_clock_set(set);
	mv_sleep_us(12000000);                  /* 24.7 s: looked at again (twice) */
	int64_t t4 = mv_clock();
	check("  a time set: stays (the RTC took it)", t4 - set >= 11 && t4 - set <= 13, 1);
	mv_sleep_us(40000000);                  /* 74.7 s: the RTC stands from 50 s (looks at 52.7, 62.7, 72.7) */
	int64_t t5 = mv_clock();
	check("  the RTC stands (I2C hung): ours runs on", t5 - t4 >= 39 && t5 - t4 <= 41, 1);
	char b[40];
	snprintf(b, sizeof b, "O6CLOCK END %d WRONG\n", bad);
	__mv_kdebug(b);
	return bad;
}
