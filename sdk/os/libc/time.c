/* Malvina OS libc (О2): the clock calls picolibc's time functions make (time, clock, sleep,
 * timespec_get ...), on exec. CLOCK_REALTIME is the RTC (mv_clock: whole seconds), CLOCK_MONOTONIC the
 * time since boot (mv_time_us). times(): the CPU time of every task of the process. */
#define _GNU_SOURCE                     /* CLOCK_MONOTONIC */
#include <time.h>
#include <errno.h>
#include <strings.h>
#include <sys/time.h>
#include <sys/times.h>
#include <unistd.h>
#include "exec.h"

int clock_gettime(clockid_t id, struct timespec *tp)
{
	if (id == CLOCK_REALTIME) { tp->tv_sec = (time_t)mv_clock(); tp->tv_nsec = 0; return 0; }
	if (id == CLOCK_MONOTONIC) {
		uint64_t us = mv_time_us();
		tp->tv_sec = (time_t)(us / 1000000u);
		tp->tv_nsec = (long)(us % 1000000u) * 1000;
		return 0;
	}
	errno = EINVAL;
	return -1;
}

int clock_getres(clockid_t id, struct timespec *res)
{
	if (id != CLOCK_REALTIME && id != CLOCK_MONOTONIC) { errno = EINVAL; return -1; }
	if (res) { res->tv_sec = id == CLOCK_REALTIME; res->tv_nsec = id == CLOCK_REALTIME ? 0 : 1000; }
	return 0;
}

int gettimeofday(struct timeval *__restrict tv, void *__restrict tz)
{
	(void)tz;
	if (tv) { tv->tv_sec = (time_t)mv_clock(); tv->tv_usec = 0; }
	return 0;
}

int nanosleep(const struct timespec *rq, struct timespec *rm)
{
	if (rq->tv_nsec < 0 || rq->tv_nsec >= 1000000000L || rq->tv_sec < 0) { errno = EINVAL; return -1; }
	uint64_t us = (uint64_t)rq->tv_sec * 1000000u + (uint64_t)(rq->tv_nsec + 999) / 1000;
	uint64_t t0 = mv_time_us();
	while (us) {
		uint32_t step = us > 0x7FFFFFFFu ? 0x7FFFFFFFu : (uint32_t)us;
		if (mv_sleep_us(step) < 0) {                      /* MV_SIG_BREAK */
			if (rm) {
				uint64_t left = us - (mv_time_us() - t0 < us ? mv_time_us() - t0 : us);
				rm->tv_sec = (time_t)(left / 1000000u);
				rm->tv_nsec = (long)(left % 1000000u) * 1000;
			}
			errno = EINTR;
			return -1;
		}
		us -= step;
		t0 += step;
	}
	return 0;
}

clock_t times(struct tms *t)
{
	uint32_t ids[64];
	struct mv_task_info me, ti;
	me.size = ti.size = sizeof ti;
	if (mv_task_info(mv_task_self(), &me) < 0) { errno = EINVAL; return (clock_t)-1; }
	uint64_t cpu = 0;
	int32_t n = mv_task_list(ids, 64);
	for (int32_t i = 0; i < n && i < 64; i++)
		if (mv_task_info(ids[i], &ti) == 0 && ti.process == me.process) cpu += ti.cpu_us;
	if (t) { t->tms_utime = (clock_t)cpu; t->tms_stime = t->tms_cutime = t->tms_cstime = 0; }
	return (clock_t)mv_time_us();                     /* CLOCKS_PER_SEC = 1000000 */
}

int ffs(int i)
{
	unsigned int u = (unsigned int)i;
	if (!u) return 0;
	int n = 1;
	while (!(u & 1)) { u >>= 1; n++; }
	return n;
}

int ffsl(long i) { return ffs((int)i); }

int usleep(useconds_t us)
{
	struct timespec ts = { (time_t)(us / 1000000u), (long)(us % 1000000u) * 1000 };
	return nanosleep(&ts, 0);
}
