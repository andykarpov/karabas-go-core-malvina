/* О7.1 o7snd: snd on the SND voices (OS-API 62 revised, HW.md «SND, голоса»). Streams of pseudo-random frames (the same
 * generator in sndcheck.py): three at once (S16 stereo 48 kHz, S16 mono 22050 Hz, U8 stereo 8 kHz; volumes; loud enough
 * to saturate) unpaused under one mv_forbid (one frame), then one closed right after its write with the master volume
 * 128. The emulator's --wav is the SND output: sndcheck.py mixes the same and compares sample by sample. Here: the
 * refused opens, the ring (space, a write that does not fit, timeouts, a blocking write), mv_snd_played, low_mask, drop,
 * 4 streams at most, a process's end (its voice off), the snd task's CPU. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "snd.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_snd_start(void);
mv_err_t __mv_snd_quit(void);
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
static void spin(uint32_t us) { uint64_t e = mv_time_us() + us; while (mv_time_us() < e) {} }
static long on_vol(void)                /* VOLL << 16 | VOLR of the voices on (one here) */
{
	long r = 0;
	for (int v = 0; v < SND_VOICES; v++) if (SNDV_CTRL(v) & SNDV_ON) r |= (long)SNDV_VOLL(v) << 16 | SNDV_VOLR(v);
	return r;
}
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

static int32_t child(void *arg)         /* a process of its own: a stream playing when it ends */
{
	(void)arg;
	mv_stream_t *x = open_s(48000, 2, MV_SND_S16, 4800, 0);
	if (!x) return 1;
	memset(buf, 0, 4800 * 4);
	if (mv_snd_write(x, buf, 4800, 0) != 4800) return 2;
	return 7;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the mixer starts", __mv_snd_start(), 0);
	struct mv_snd_info in = { sizeof in };
	mv_snd_info(&in);
	check("info: 48000, 4 streams at most, none open, master 256", in.rate == 48000 && in.streams_max == 4 && in.streams == 0 && in.master == 256, 1);
	check("  latency: a frame (the voices read the rings)", in.latency_frames, 1);

	/* refused */
	check("rate 7999: NULL", open_s(7999, 2, MV_SND_S16, 0, 0) == 0, 1);
	check("  errno MV_EINVAL", err(), MV_EINVAL);
	check("rate 48001: NULL", open_s(48001, 2, MV_SND_S16, 0, 0) == 0, 1);
	check("3 channels: NULL", open_s(48000, 3, MV_SND_S16, 0, 0) == 0, 1);
	check("format 2: NULL", open_s(48000, 2, 2, 0, 0) == 0, 1);
	check("an older size: NULL", ({ struct mv_stream_new n = { 8, 48000, 2, 0, 0, 0 }; mv_snd_open(&n) == 0; }), 1);
	check("a ring of 65536 frames: NULL (LEN is 16 bits)", open_s(48000, 2, MV_SND_S16, 65536, 0) == 0, 1);

	/* A: three streams, paused, filled, unpaused under one mv_forbid: they start on the same frame */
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
	struct mv_task_info t1 = { sizeof t1 }, t2 = { sizeof t2 };
	mv_task_info(K_PUB->snd_task, &t1);
	uint64_t ta = mv_time_us();
	mv_forbid();
	mv_snd_pause(a, 0); spin(100); mv_snd_pause(b, 0); spin(100); mv_snd_pause(c, 0);   /* 100 us apart: 5 frames */
	mv_permit();
	quiet(60);
	uint64_t pa = mv_snd_played(a);
	check("after 60 ms: a played some, not all", pa > 0 && pa < 4800, 1);
	quiet(140);
	check("after 200 ms: a played all 4800", (long)mv_snd_played(a), 4800);
	check("  b all 2205", (long)mv_snd_played(b), 2205);
	check("  c all 800", (long)mv_snd_played(c), 800);
	mv_task_info(K_PUB->snd_task, &t2);
	uint32_t us = (uint32_t)(t2.cpu_us - t1.cpu_us), all = (uint32_t)(mv_time_us() - ta);
	say("cost: 3 streams (48 kHz S16 stereo; 22050 mono, 8 kHz U8 stereo resampled; volumes): the snd task's CPU %lu us in %lu us\n", (unsigned long)us, (unsigned long)all);
	check("  the snd task: under 1 % of the CPU while they played", us * 100 < all, 1);
	mv_snd_close(a); mv_snd_close(b); mv_snd_close(c);
	quiet(150);
	mv_snd_info(&in);
	check("closed: none open", in.streams, 0);
	check("  the voices off", SNDV_CTRL(0) | SNDV_CTRL(1) | SNDV_CTRL(2) | SNDV_CTRL(3), 0);

	/* B: master 128, a stream closed right after its write (it plays out), volume 256 / 100 */
	check("master 128", mv_snd_master(128), 0);
	check("  257 refused", mv_snd_master(257), MV_EINVAL);
	mv_stream_t *d = open_s(48000, 2, MV_SND_S16, 2400, 0);
	mv_snd_volume(d, 256, 100);
	say("SNDSEG B\n");
	gen(4, 2400 * 4); check("d: 2400 frames", mv_snd_write(d, buf, 2400, 0), 2400);
	mv_snd_close(d);
	check("  closed at once: its handle refused", mv_snd_space(d), MV_EINVAL);
	quiet(150);
	mv_snd_info(&in);
	check("  played out and gone", in.streams, 0);
	mv_snd_master(256);

	/* C: silence (zeros: no segment): a blocking write, timeouts, low_mask, drop */
	int32_t sig = mv_signal_alloc();
	mv_stream_t *e = open_s(48000, 2, MV_SND_S16, 960, sig > 0 ? 1u << sig : 0);
	memset(buf, 0, sizeof buf);
	struct mv_task_info w1 = { sizeof w1 }, w2 = { sizeof w2 };
	mv_task_info(K_PUB->cur->id, &w1);
	t0 = mv_time_us();
	check("a ring of 20 ms: 4800 frames, MV_FOREVER: all taken", mv_snd_write(e, buf, 4800, MV_FOREVER), 4800);
	waited = (uint32_t)(mv_time_us() - t0);
	mv_task_info(K_PUB->cur->id, &w2);
	check("  the writer slept (its CPU under 30 % of the wait; a busy loop: 100 %)", (w2.cpu_us - w1.cpu_us) * 10 < waited * 3, 1);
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
	check("  the dropped frames count as played", (long)mv_snd_played(e), 4800 + k + 960);
	mv_snd_volume(e, 200, 60);
	mv_snd_master(0);
	check("master 0: the voice's volumes 0", on_vol(), 0);
	mv_snd_master(256);
	check("  master 256: the stream's back", on_vol(), 200 << 16 | 60);
	mv_snd_close(e);

	/* unpaused and closed under one mv_forbid (the VGO not given yet): gone, not stuck paused */
	mv_stream_t *f = open_s(48000, 2, MV_SND_S16, 960, 0);
	mv_snd_pause(f, 1);
	memset(buf, 0, 960 * 4);
	mv_snd_write(f, buf, 960, 0);
	mv_forbid();
	mv_snd_pause(f, 0);
	mv_snd_close(f);
	mv_permit();
	quiet(100);
	mv_snd_info(&in);
	check("unpaused and closed under one mv_forbid: gone", in.streams, 0);

	/* 4 at most */
	mv_stream_t *s[5];
	int n = 0;
	for (int i = 0; i < 5; i++) if ((s[i] = open_s(48000, 2, MV_SND_S16, 100, 0)) != 0) n++;
	check("4 open, the 5th refused", n, 4);
	check("  MV_EBUSY", err(), MV_EBUSY);
	for (int i = 0; i < 5; i++) if (s[i]) mv_snd_close(s[i]);
	mv_snd_info(&in);
	check("  closed (empty: at once)", in.streams, 0);
	check("a closed handle: refused", mv_snd_write(s[0], buf, 1, 0), MV_EINVAL);

	/* a process ends with its stream playing: its voice off before its memory goes */
	struct mv_spawn sp = { sizeof sp, child, 0, 4096, MV_PRI_NORMAL, { 1, 0, 0 }, "sndchild" };
	mv_tid_t ch = mv_task_spawn(&sp);
	int32_t code = -1;
	check("a process: a stream open, frames written, it ends", ch > 0 && mv_task_wait(ch, &code, MV_FOREVER) == 0 && code == 7, 1);
	mv_snd_info(&in);
	check("  its stream gone", in.streams, 0);
	check("  its voice off", SNDV_CTRL(0) | SNDV_CTRL(1) | SNDV_CTRL(2) | SNDV_CTRL(3), 0);
	quiet(150);
	{ struct mv_task_info ti = { sizeof ti }; mv_task_info(K_PUB->snd_task, &ti);
	  say("cost: the whole test: the snd task's CPU %lu us, now %lu us\n", (unsigned long)ti.cpu_us, (unsigned long)mv_time_us()); }
	/* D: a stream played while BLK moves sectors to and from the SRAM (the voice's reads between BLK's words: mv_soc) */
	{
		static uint16_t sa[8 * 256], sb[8 * 256];
		mv_stream_t *g = open_s(48000, 2, MV_SND_S16, 4800, 0);
		mv_snd_pause(g, 1);
		gen(5, 4800 * 4);
		check("D: 4800 frames", mv_snd_write(g, buf, 4800, 0), 4800);
		uint32_t secs = BLK_SECTORS, n_ok = 0, n_bad = 0;
		check("  a disk", secs >= 64, 1);
		say("SNDSEG D\n");
		mv_snd_pause(g, 0);
		uint64_t end = mv_time_us() + 80000;
		for (uint32_t k = 0; mv_time_us() < end && secs >= 64; k++) {
			for (int i = 0; i < 8 * 256; i++) sa[i] = (uint16_t)(k * 7919u + (uint32_t)i * 31u);
			uint32_t lba = (k * 8) % (secs - 8);
			BLK_LBA = lba; BLK_ADDR = (uint32_t)sa; BLK_COUNT = 8; BLK_CMD = 2;
			while (BLK_STATUS & 1) {}
			int e = BLK_STATUS & 2;
			memset(sb, 0, sizeof sb);
			BLK_LBA = lba; BLK_ADDR = (uint32_t)sb; BLK_COUNT = 8; BLK_CMD = 1;
			while (BLK_STATUS & 1) {}
			e |= BLK_STATUS & 2;
			if (!e && !memcmp(sa, sb, sizeof sa)) n_ok++; else n_bad++;
		}
		say("cost: BLK during the stream: %lu x 8 sectors written and read back in 80 ms\n", (unsigned long)n_ok);
		check("  BLK while it played: the sectors read back right", n_bad == 0 && n_ok >= 4, 1);
		quiet(100);
		check("  it played all 4800", (long)mv_snd_played(g), 4800);
		mv_snd_close(g);
		quiet(20);
	}
	check("snd ends", __mv_snd_quit(), 0);
	say("O7SND END %d WRONG\n", bad);
	return 0;
}
