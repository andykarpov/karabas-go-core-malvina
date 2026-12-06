/* О6.1 o6clock: the board after load / reset - the RTC's registers are empty for a while (the MCU fills them later;
 * the emulator: --rtc-late 300): mv_clock gives the sane date first, then, read again (at most every 250 ms), the
 * RTC's time; mv_clock_set counts as a date read. */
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
	char b[40];
	snprintf(b, sizeof b, "O6CLOCK END %d WRONG\n", bad);
	__mv_kdebug(b);
	return bad;
}
