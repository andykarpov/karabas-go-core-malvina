/* О7.4 o7mod: micromod (third_party/micromod-20260303) on the 68000. /disk/cases.txt, a line a case:
 * "<file> <rate> <seconds>": the module mixed for that long (micromod_get_audio, 1024 frames a call); "MOD <file>
 * <rate> <channels> <sum> <cpu ms> <audio ms>" with a sum of the samples (the PC's micromod gives the same). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "../kernel/kernel.h"
#include "../../third_party/micromod-20260303/micromod.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
static int bad;
static void say(const char *f, ...)
{
	char b[300];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-72s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static char cases[2048];
static short out[1024 * 2];

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	int32_t fd = mv_open("/disk/cases.txt", MV_O_RDONLY, 0);
	int32_t n = fd < 0 ? fd : mv_read(fd, cases, sizeof cases - 1);
	if (fd >= 0) mv_close(fd);
	check("cases.txt read", n > 0, 1);
	cases[n > 0 ? n : 0] = 0;
	for (char *l = cases; *l;) {
		char *e = strchr(l, '\n');
		if (e) *e = 0;
		char file[64], path[80];
		unsigned rate = 0, secs = 0;
		if (sscanf(l, "%63s %u %u", file, &rate, &secs) == 3) {
			snprintf(path, sizeof path, "/disk/%s", file);
			struct mv_stat st = { .size = sizeof st };
			int32_t f = mv_open(path, MV_O_RDONLY, 0);
			int32_t sz = f >= 0 && mv_fstat(f, &st) == 0 ? (int32_t)st.bytes : -1;
			signed char *mod = sz > 0 ? mv_alloc((uint32_t)sz, 0) : 0;
			for (int32_t got = 0, r = 1; mod && got < sz && r > 0; got += r)
				if ((r = mv_read(f, mod + got, (uint32_t)(sz - got))) <= 0) sz = -1;
			if (f >= 0) mv_close(f);
			check(file, mod && sz > 0, 1);
			long ch = mod && micromod_initialise(mod, rate) == 0 ? micromod_mute_channel(-1) : -1;
			uint32_t sum = 0, frames = rate * secs;
			uint64_t us = 0;
			for (uint32_t done = 0; ch > 0 && done < frames; done += 1024) {
				memset(out, 0, sizeof out);
				uint64_t t0 = mv_time_us();
				micromod_get_audio(out, 1024);
				us += mv_time_us() - t0;
				for (int k = 0; k < 2048; k++) sum = (sum << 5) - sum + (uint16_t)out[k];
			}
			uint32_t ms = (uint32_t)(us / 1000);
			say("MOD %s %u %ld %08lx %lu %lu\n", file, rate, ch, (unsigned long)sum, (unsigned long)ms, (unsigned long)(frames / (rate / 1000)));
			say("cost: %s %ld channels at %u Hz: %lu %% of the CPU\n", file, ch, rate, (unsigned long)(ms * 100 / (frames / (rate / 1000))));
			if (mod) mv_free(mod);
		}
		if (!e) break;
		l = e + 1;
	}
	say("O7MOD END %d WRONG\n", bad);
	__mv_fs_quit();
	mv_sleep_us(60000);
	return 0;
}
