/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* libmv: the clock (MC146818 registers kept by the MCU from the board's DS3231) and the C library's
 * time functions (Ф6.4). Register B: bit 2 binary (else BCD), bit 1 24 hours. */
#define _GNU_SOURCE                             /* CLOCK_MONOTONIC (picolibc: GNU visible) */
#include <time.h>
#include <sys/time.h>
#include <errno.h>
#include "mv.h"
#include "mv/hw.h"

static int from_reg(uint8_t v, int bin) { return bin ? v : (v >> 4) * 10 + (v & 15); }
static uint8_t to_reg(int v, int bin) { return (uint8_t)(bin ? v : (v / 10) << 4 | v % 10); }

int mv_rtc_get(mv_time_t *t)
{
	uint8_t r[10], s2;
	do {                                        /* again if the seconds changed while reading */
		for (int i = 0; i < 10; i++) r[i] = (uint8_t)RTC_REG(i);
		s2 = (uint8_t)RTC_REG(0);
	} while (s2 != r[0]);
	uint8_t b = (uint8_t)RTC_REG(0x0B);
	int bin = (b & 4) != 0;
	int h = r[4] & 0x7F;
	t->hour = from_reg((uint8_t)h, bin);
	if (!(b & 2)) {                             /* 12-hour mode: bit 7 = PM */
		if (t->hour == 12) t->hour = 0;
		if (r[4] & 0x80) t->hour += 12;
	}
	t->sec = from_reg(r[0], bin); t->min = from_reg(r[2], bin);
	t->wday = (r[6] + 6) % 7;                   /* register 1..7 = Sunday..Saturday */
	t->day = from_reg(r[7], bin); t->month = from_reg(r[8], bin); t->year = 2000 + from_reg(r[9], bin);
	return 0;
}

int mv_rtc_set(const mv_time_t *t)
{
	if (t->year < 2000 || t->year > 2099 || t->month < 1 || t->month > 12 || t->day < 1 || t->day > 31 ||
	    t->hour < 0 || t->hour > 23 || t->min < 0 || t->min > 59 || t->sec < 0 || t->sec > 59) return MV_EINVAL;
	uint8_t b = (uint8_t)RTC_REG(0x0B);
	int bin = (b & 4) != 0;
	RTC_REG(0x0B) = (uint16_t)(b | 0x82);      /* SET: updates stop; 24 hours */
	RTC_REG(0) = to_reg(t->sec, bin); RTC_REG(2) = to_reg(t->min, bin); RTC_REG(4) = to_reg(t->hour, bin);
	RTC_REG(6) = (uint16_t)(t->wday % 7 + 1);
	RTC_REG(7) = to_reg(t->day, bin); RTC_REG(8) = to_reg(t->month, bin); RTC_REG(9) = to_reg(t->year - 2000, bin);
	RTC_REG(0x0B) = (uint16_t)((b | 0x02) & 0x7F);
	return 0;
}

/* ---------------------------------------------------------------- C library time */

static int64_t days_from_civil(int y, int m, int d)   /* days since 1970-01-01 */
{
	y -= m <= 2;
	int era = (y >= 0 ? y : y - 399) / 400;
	int yoe = y - era * 400;
	int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return (int64_t)era * 146097 + doe - 719468;
}

static int64_t base_s;                          /* the clock at base_us */
static uint32_t base_us, last_us;
static uint64_t us_hi;                          /* mv_us extended to 64 bits (needs a call every 71 min) */
static int have_base;

static uint64_t now_us(void)
{
	uint32_t u = mv_us();
	if (u < last_us) us_hi += 1ull << 32;
	last_us = u;
	return us_hi | u;
}

static void realtime(struct timespec *ts)
{
	uint64_t u = now_us();
	if (!have_base) {
		mv_time_t t;
		mv_rtc_get(&t);
		base_s = days_from_civil(t.year, t.month, t.day) * 86400 + t.hour * 3600 + t.min * 60 + t.sec;
		base_us = (uint32_t)u; have_base = 1;
		u = now_us();
	}
	uint64_t d = u - base_us;
	ts->tv_sec = (time_t)(base_s + (int64_t)(d / 1000000u));
	ts->tv_nsec = (long)(d % 1000000u) * 1000;
}

int clock_gettime(clockid_t id, struct timespec *ts)
{
	if (id == CLOCK_MONOTONIC) {
		uint64_t u = now_us();
		ts->tv_sec = (time_t)(u / 1000000u); ts->tv_nsec = (long)(u % 1000000u) * 1000;
		return 0;
	}
	if (id == CLOCK_REALTIME) { realtime(ts); return 0; }
	errno = EINVAL;
	return -1;
}

int clock_getres(clockid_t id, struct timespec *ts)
{
	(void)id;
	if (ts) { ts->tv_sec = 0; ts->tv_nsec = 1000; }
	return 0;
}

int gettimeofday(struct timeval *tv, void *tz)
{
	(void)tz;
	struct timespec ts;
	realtime(&ts);
	tv->tv_sec = ts.tv_sec; tv->tv_usec = ts.tv_nsec / 1000;
	return 0;
}
