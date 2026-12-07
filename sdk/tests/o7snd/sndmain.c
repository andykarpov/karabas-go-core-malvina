/* О7.1 o7snd: the snd mixer (OS-API 62). Streams of pseudo-random frames (the same generator in sndcheck.py): three at
 * once (S16 stereo 48 kHz, S16 mono 22050 Hz, U8 stereo 8 kHz; volumes; loud enough to saturate) started in one block,
 * then one closed right after its write with the master volume 128. The emulator's --wav is the SND output: sndcheck.py
 * mixes the same and compares sample by sample. Here: the refused opens, the ring (space, a write that does not fit,
 * timeouts, a blocking write), mv_snd_played, low_mask, drop, 8 streams at most, no underrun, the cost of a block. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "snd.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_snd_start(void);
extern uint32_t __mv_snd_blocks, __mv_snd_us, __mv_snd_us_max;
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
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static int32_t err(void) { return -(int32_t)K_PUB->cur->errno_; }

static uint32_t seed;
static uint32_t rnd(void) { seed = seed * 1103515245u + 12345u; return seed >> 8; }
static uint8_t buf[4800 * 4];
static void gen(uint32_t s, uint32_t bytes) { seed = s; for (uint32_t i = 0; i < bytes; i++) buf[i] = (uint8_t)rnd(); }

static mv_stream_t *open_s(uint32_t rate, uint32_t ch, uint32_t fmt, uint32_t frames, uint32_t low)
{
	struct mv_stream_new n = { sizeof n, rate, ch, fmt, frames, low };
	return mv_snd_open(&n);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the mixer starts", __mv_snd_start(), 0);
	struct mv_snd_info in = { sizeof in };
	mv_snd_info(&in);
	check("info: 48000, 8 streams at most, none open, master 256", in.rate == 48000 && in.streams_max == 8 && in.streams == 0 && in.master == 256, 1);
	check("  latency: the FIFO and a block", in.latency_frames, 1280);

	/* refused */
	check("rate 7999: NULL", open_s(7999, 2, MV_SND_S16, 0, 0) == 0, 1);
	check("  errno MV_EINVAL", err(), MV_EINVAL);
	check("rate 48001: NULL", open_s(48001, 2, MV_SND_S16, 0, 0) == 0, 1);
	check("3 channels: NULL", open_s(48000, 3, MV_SND_S16, 0, 0) == 0, 1);
	check("format 2: NULL", open_s(48000, 2, 2, 0, 0) == 0, 1);
	check("an older size: NULL", ({ struct mv_stream_new n = { 8, 48000, 2, 0, 0, 0 }; mv_snd_open(&n) == 0; }), 1);

	/* the cost of one stream of each kind alone: the mixer task's CPU over 100 ms of playing, a block = 256 frames (5333 us) */
	static const struct { const char *what; uint32_t rate, ch, fmt, vl, vr; int paused; } cs[] = {
		{ "silence (a stream paused)", 48000, 2, MV_SND_S16, 256, 256, 1 },
		{ "48 kHz S16 stereo, volume 256 (alone: copied)", 48000, 2, MV_SND_S16, 256, 256, 0 },
		{ "48 kHz S16 stereo, volume 200 / 60", 48000, 2, MV_SND_S16, 200, 60, 0 },
		{ "22050 Hz S16 mono, volume 256 (resampled)", 22050, 1, MV_SND_S16, 256, 256, 0 },
		{ "8 kHz U8 stereo, volume 200 / 60 (resampled)", 8000, 2, MV_SND_U8, 200, 60, 0 } };
	memset(buf, 0, sizeof buf);
	for (unsigned i = 0; i < sizeof cs / sizeof cs[0]; i++) {
		mv_stream_t *x = open_s(cs[i].rate, cs[i].ch, cs[i].fmt, 4800, 0);
		mv_snd_volume(x, cs[i].vl, cs[i].vr);
		mv_snd_pause(x, 1);
		memset(buf, cs[i].fmt == MV_SND_U8 ? 0x80 : 0, sizeof buf);   /* silence */
		mv_snd_write(x, buf, 4800, 0);
		quiet(30);
		struct mv_task_info t1 = { sizeof t1 }, t2 = { sizeof t2 };
		mv_task_info(K_PUB->snd_task, &t1);
		uint32_t b1 = __mv_snd_blocks;
		if (!cs[i].paused) mv_snd_pause(x, 0);
		quiet(100);
		mv_task_info(K_PUB->snd_task, &t2);
		uint32_t nb = __mv_snd_blocks - b1, us = (uint32_t)(t2.cpu_us - t1.cpu_us);
		say("cost: %-48s %4lu us a block, %3lu %% of the CPU\n", cs[i].what, (unsigned long)(nb ? us / nb : 0), (unsigned long)(nb ? us * 100 / nb / 5333 : 0));
		mv_snd_drop(x);
		mv_snd_close(x);
	}
	quiet(150);

	/* A: three streams, paused, filled, started in one block */
	mv_stream_t *a = open_s(48000, 2, MV_SND_S16, 4800, 0), *b = open_s(22050, 1, MV_SND_S16, 2205, 0), *c = open_s(8000, 2, MV_SND_U8, 800, 0);
	check("three streams open", a && b && c, 1);
	check("  buffer 0 = 100 ms: a mono 22050 stream of 2205 frames has room for them", mv_snd_space(b), 2205);
	mv_snd_pause(a, 1); mv_snd_pause(b, 1); mv_snd_pause(c, 1);
	check("volumes: b 128, c 200 / 60", mv_snd_volume(b, 128, 128) == 0 && mv_snd_volume(c, 200, 60) == 0, 1);
	check("  257 refused", mv_snd_volume(c, 257, 0), MV_EINVAL);
	gen(1, 4800 * 4); check("a: 4800 frames taken", mv_snd_write(a, buf, 4800, 0), 4800);
	check("  no room left", mv_snd_space(a), 0);
	check("  one more, timeout 0: none taken", mv_snd_write(a, buf, 1, 0), 0);
	uint64_t t0 = mv_time_us();
	check("  one more, timeout 20 ms (paused): none taken", mv_snd_write(a, buf, 1, 20000), 0);
	uint32_t waited = (uint32_t)(mv_time_us() - t0);
	check("    after 20 ms", waited >= 20000 && waited < 40000, 1);
	gen(2, 2205 * 2); check("b: 2205 frames", mv_snd_write(b, buf, 2205, 0), 2205);
	gen(3, 800 * 2); check("c: 800 frames", mv_snd_write(c, buf, 800, 0), 800);
	quiet(30);
	check("paused: nothing played", (long)(mv_snd_played(a) + mv_snd_played(b) + mv_snd_played(c)), 0);
	say("SNDSEG A\n");
	uint32_t b0 = __mv_snd_blocks, u0 = __mv_snd_us;
	uint16_t under0 = SND_UNDERRUN;
	mv_forbid();
	mv_snd_pause(a, 0); mv_snd_pause(b, 0); mv_snd_pause(c, 0);
	mv_permit();
	quiet(60);
	uint64_t pa = mv_snd_played(a);
	check("after 60 ms: a played some, not all", pa > 0 && pa < 4800, 1);
	quiet(140);
	check("after 200 ms: a played all 4800", (long)mv_snd_played(a), 4800);
	check("  b all 2205", (long)mv_snd_played(b), 2205);
	check("  c all 800", (long)mv_snd_played(c), 800);
	uint32_t nb = __mv_snd_blocks - b0, us = __mv_snd_us - u0;
	say("cost: 3 streams (48 kHz S16 stereo; 22050 mono, 8 kHz U8 stereo resampled; volumes): %lu us a block of 256 frames (%lu.%lu %% of the CPU), max %lu us\n",
	    (unsigned long)(nb ? us / nb : 0), (unsigned long)(nb ? us * 100 / nb / 5333 : 0), (unsigned long)(nb ? us * 1000 / nb / 5333 % 10 : 0), (unsigned long)__mv_snd_us_max);
	check("no underrun while the three played (the FIFO never empty)", (uint16_t)(SND_UNDERRUN - under0), 0);
	mv_snd_close(a); mv_snd_close(b); mv_snd_close(c);
	quiet(150);
	mv_snd_info(&in);
	check("closed: none open", in.streams, 0);
	check("  SND stopped (the FIFO not drawn)", SND_LEVEL == 0, 1);

	/* B: master 128, a stream closed right after its write (it plays out), volume 256 / 100 */
	check("master 128", mv_snd_master(128), 0);
	check("  257 refused", mv_snd_master(257), MV_EINVAL);
	mv_stream_t *d = open_s(48000, 2, MV_SND_S16, 2400, 0);
	mv_snd_volume(d, 256, 100);
	b0 = __mv_snd_blocks; u0 = __mv_snd_us;
	say("SNDSEG B\n");
	gen(4, 2400 * 4); check("d: 2400 frames", mv_snd_write(d, buf, 2400, 0), 2400);
	mv_snd_close(d);
	check("  closed at once: its handle refused", mv_snd_space(d), MV_EINVAL);
	quiet(150);
	nb = __mv_snd_blocks - b0; us = __mv_snd_us - u0;
	say("cost: 1 stream (48 kHz S16 stereo, volume 256 / 100): %lu us a block\n", (unsigned long)(nb ? us / nb : 0));
	mv_snd_info(&in);
	check("  played out and gone", in.streams, 0);
	mv_snd_master(256);

	/* C: silence (zeros: no segment): a blocking write, timeouts, low_mask, drop */
	int32_t sig = mv_signal_alloc();
	mv_stream_t *e = open_s(48000, 2, MV_SND_S16, 960, sig > 0 ? 1u << sig : 0);
	memset(buf, 0, sizeof buf);
	t0 = mv_time_us();
	check("a ring of 20 ms: 4800 frames, MV_FOREVER: all taken", mv_snd_write(e, buf, 4800, MV_FOREVER), 4800);
	waited = (uint32_t)(mv_time_us() - t0);
	check("  waited about 4800 - 960 frames (80 ms)", waited > 60000 && waited < 110000, 1);
	t0 = mv_time_us();
	int32_t k = mv_snd_write(e, buf, 4800, 10000);
	waited = (uint32_t)(mv_time_us() - t0);
	check("  4800 more, timeout 10 ms: some taken, not all", k > 0 && k < 4800, 1);
	check("    back after 10 ms", waited >= 10000 && waited < 30000, 1);
	mv_signal_check(1u << sig);
	check("low_mask: the signal when below a quarter", (long)mv_wait(1u << sig, 200000), (long)(1u << sig));
	mv_snd_write(e, buf, 960, MV_FOREVER);
	mv_snd_drop(e);
	check("drop: all the room back", mv_snd_space(e), 960);
	mv_snd_close(e);

	/* 8 at most */
	mv_stream_t *s[9];
	int n = 0;
	for (int i = 0; i < 9; i++) if ((s[i] = open_s(48000, 2, MV_SND_S16, 100, 0)) != 0) n++;
	check("8 open, the 9th refused", n, 8);
	check("  MV_EBUSY", err(), MV_EBUSY);
	for (int i = 0; i < 9; i++) if (s[i]) mv_snd_close(s[i]);
	mv_snd_info(&in);
	check("  closed (empty: at once)", in.streams, 0);
	check("a closed handle: refused", mv_snd_write(s[0], buf, 1, 0), MV_EINVAL);
	quiet(150);
	{ struct mv_task_info ti = { sizeof ti }; mv_task_info(K_PUB->snd_task, &ti);
	  say("cost: the whole test: %lu blocks, %lu us in them, the mixer task's CPU %lu us, now %lu us\n", (unsigned long)__mv_snd_blocks, (unsigned long)__mv_snd_us, (unsigned long)ti.cpu_us, (unsigned long)mv_time_us()); }
	say("O7SND END %d WRONG\n", bad);
	return 0;
}
