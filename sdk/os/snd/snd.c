/* Malvina OS snd (О7.1, OS-API 62 revised 2026-12-07): a built-in library of the kernel image and its task.
 * A stream = an SND hardware voice (docs/HW.md, «SND, голоса»: 4 of them): its ring of frames in the memory of the
 * process that opened it, in its own format; the voice reads it by DMA at its own rate and volume and sums it into the
 * output; the CPU only copies frames into the ring and adds them to AVAIL. The slots run in the caller's task and touch
 * the table under mv_forbid.
 * The task snd (priority MV_PRI_AUDIO), woken by the SND interrupt (a voice below LOW: a quarter of its ring, or 1 for a
 * stream closed with frames left): low_mask to the opener, a waiting writer woken, a closed stream played out switched
 * off (its ring freed by its process's next snd call: this task may not free another's memory); and the unpauses:
 * collected and given in one VGO write, so streams unpaused under one mv_forbid start on the same frame.
 * A process's end (task.c, before its memory goes): its voices switched off at once (__mv_snd_proc_end).
 * The master volume: the VOL register (1..256 -> VOL = v - 1); 0: the voices' volumes 0 (silence, the streams go on).
 * The FIFO: free for mv_beep (О7.2). */
#include <stdint.h>
#include <string.h>
#include "os/types.h"
#include "os/exec_types.h"
#include "os/snd_types.h"
#include "exec.h"
#include "snd.h"
#include "../kernel/kernel.h"            /* K_PUB (the caller, the task's id for the interrupt): no k_* calls, it runs in user mode */
#include "mv/hw.h"

#define MV_SIG_SND (1u << 9)            /* the task: an interrupt or an unpause; a writer: room in its ring */
#define NSTREAM SND_VOICES

struct mv_stream {
	uint8_t used, closing, paused;
	uint8_t bpf;                    /* bytes a frame */
	uint16_t ctrl;                  /* the voice's CTRL when playing (ON, U8, STEREO) */
	mv_tid_t proc, task;            /* the owner process; the task that opened it (low_mask) */
	uint32_t low_mask;
	uint8_t *buf;
	uint32_t cap, head;             /* frames: the ring's size, where the next one is written */
	uint32_t vl, vr;                /* 0..256 */
	volatile uint8_t waiting;       /* a writer waits for room */
	mv_tid_t wtask;                 /* that writer (any task of the process) */
	uint64_t base;                  /* frames played before the voice's PLAYED last started from 0 */
};
static struct mv_stream st[NSTREAM];
static struct { uint8_t *buf; mv_tid_t proc; } zombie[NSTREAM];   /* rings of closed streams played out: freed by their
                                                                    * process's next snd call */
static mv_tid_t task;
static uint32_t master = 256;
static volatile uint16_t go;            /* voices to unpause: the task writes VGO */
static volatile uint8_t quit;           /* __mv_snd_quit (the tests: the kernel halts when no task is left) */

static int idx(const struct mv_stream *s) { return (int)(s - st); }
static void vol_hw(struct mv_stream *s) { int v = idx(s); SNDV_VOLL(v) = master ? s->vl : 0; SNDV_VOLR(v) = master ? s->vr : 0; }
static uint32_t played32(int v)
{
	uint16_t h, l;
	do { h = SNDV_PLAYH(v); l = SNDV_PLAYL(v); } while (h != SNDV_PLAYH(v));
	return (uint32_t)h << 16 | l;
}

/* a stream played out (or dropped with its process): voice off; the ring to free (by its owner) */
static void off(struct mv_stream *s, int keep_ring)
{
	SNDV_CTRL(idx(s)) = 0;
	s->used = 0;
	if (!keep_ring) return;
	for (int z = 0; z < NSTREAM; z++) if (!zombie[z].buf) { zombie[z].buf = s->buf; zombie[z].proc = s->proc; return; }
}

static int32_t task_main(void *arg)
{
	(void)arg;
	mv_forbid();
	task = K_PUB->cur->id;
	K_PUB->snd_task = task;
	K_PUB->snd_mask = MV_SIG_SND;
	mv_permit();
	for (;;) {
		int closing = 0;
		for (int i = 0; i < NSTREAM; i++) closing |= st[i].used && st[i].closing;
		mv_wait(MV_SIG_SND, closing ? 50000 : MV_FOREVER);   /* a LOW crossing missed (written after it): found soon */
		mv_forbid();
		if (quit) {
			for (int i = 0; i < NSTREAM; i++) if (st[i].used) off(&st[i], 0);
			K_PUB->snd_task = 0;
			task = 0;
			mv_permit();
			return 0;
		}
		uint16_t g = go;
		go = 0;
		if (g) SND_VGO = g;
		uint16_t vs = SND_VSTAT;
		if (vs) SND_VSTAT = vs;
		for (int i = 0; i < NSTREAM; i++) {
			struct mv_stream *s = &st[i];
			if (!s->used) continue;
			uint32_t av = SNDV_AVAIL(i);
			if (s->closing) { if (!av) off(s, 1); continue; }
			if (!(vs >> i & 1)) continue;
			if (s->low_mask) mv_signal(s->task, s->low_mask);
			if (s->waiting) { s->waiting = 0; mv_signal(s->wtask, MV_SIG_SND); }
		}
		mv_permit();
	}
	return 0;
}

int32_t __mv_snd_start(void)
{
	if (task) return 0;
	SND_CTRL = SND_FLUSH;
	SND_THRESH = 0;
	SND_VOL = 255;
	for (int v = 0; v < NSTREAM; v++) SNDV_CTRL(v) = 0;
	SND_VSTAT = 0xFFFF;
	struct mv_spawn sp = { sizeof sp, task_main, 0, 2048, MV_PRI_AUDIO, { 3, 0, 0 }, "snd" };   /* a system process */
	mv_tid_t t = mv_task_spawn(&sp);
	if (t < 0) return t;
	while (!task) mv_sleep_us(1000);
	return 0;
}

mv_err_t __mv_snd_quit(void)
{
	if (!task) return MV_EINVAL;
	quit = 1;
	mv_signal(task, MV_SIG_SND);
	while (task) mv_sleep_us(1000);
	quit = 0;
	return 0;
}

/* the kernel (supervisor, task.c), a process ending, before its memory is freed: its voices off, its rings forgotten */
void __mv_snd_proc_end(mv_tid_t proc)
{
	for (int i = 0; i < NSTREAM; i++) if (st[i].used && st[i].proc == proc) off(&st[i], 0);
	for (int z = 0; z < NSTREAM; z++) if (zombie[z].buf && zombie[z].proc == proc) zombie[z].buf = 0;
}

static void reap(void)                  /* the caller's played-out rings freed */
{
	mv_tid_t me = K_PUB->cur->process;
	for (int z = 0; z < NSTREAM; z++) {
		mv_forbid();
		uint8_t *b = zombie[z].buf;
		int mine = b && zombie[z].proc == me;
		if (mine) zombie[z].buf = 0;
		mv_permit();
		if (mine) mv_free(b);
	}
}

static void set_errno(int32_t e) { K_PUB->cur->errno_ = -e; }
static int ok(const mv_stream_t *s) { return s >= st && s < st + NSTREAM && s->used && !s->closing; }

/* ---------------------------------------------------------------- the slots, in the caller's task */

mv_stream_t *mv_snd_open(const struct mv_stream_new *n)
{
	if (!n || n->size < sizeof *n || n->rate < 8000 || n->rate > 48000 || (n->channels != 1 && n->channels != 2)
	    || (n->format != MV_SND_S16 && n->format != MV_SND_U8) || n->buffer_frames > 65535) { set_errno(MV_EINVAL); return 0; }
	if (!task) { set_errno(MV_ENOSYS); return 0; }
	reap();
	uint32_t bpf = (n->format == MV_SND_S16 ? 2 : 1) * n->channels;
	uint32_t cap = n->buffer_frames ? n->buffer_frames : n->rate / 10;
	if (cap < 2) cap = 2;
	uint8_t *buf = mv_alloc((cap * bpf + 1) & ~1u, MV_MEM_PROCESS);   /* its process's: not freed with the opening task */
	if (!buf) { set_errno(MV_ENOMEM); return 0; }
	mv_forbid();
	struct mv_stream *s = 0;
	for (int i = 0; i < NSTREAM && !s; i++) if (!st[i].used) s = &st[i];
	if (!s) { mv_permit(); mv_free(buf); set_errno(MV_EBUSY); return 0; }
	memset(s, 0, sizeof *s);
	s->used = 1; s->bpf = (uint8_t)bpf;
	s->ctrl = SNDV_ON | (n->format == MV_SND_U8 ? SNDV_U8 : 0) | (n->channels == 2 ? SNDV_STEREO : 0);
	s->proc = K_PUB->cur->process; s->task = K_PUB->cur->id; s->low_mask = n->low_mask;
	s->buf = buf; s->cap = cap;
	s->vl = s->vr = 256;
	int v = idx(s);
	SNDV_CTRL(v) = 0;
	SNDV_ADDR(v) = (uint32_t)buf;
	SNDV_LEN(v) = (uint16_t)cap;
	SNDV_POS(v) = 0;
	SNDV_STEP(v) = n->rate == 48000 ? 0 : (uint16_t)(((uint32_t)n->rate << 16) / 48000);
	SNDV_LOW(v) = (uint16_t)(cap / 4 ? cap / 4 : 1);
	vol_hw(s);
	SNDV_CTRL(v) = s->ctrl;
	mv_permit();
	return s;
}

void mv_snd_close(mv_stream_t *s)
{
	reap();
	mv_forbid();
	if (ok(s)) {
		int v = idx(s);
		int held = s->paused || (go >> v & 1);   /* paused, or its unpause not given yet (VGO): it would never play out */
		go &= (uint16_t)~(1u << v);
		if (held || !SNDV_AVAIL(v)) { off(s, 0); mv_permit(); mv_free(s->buf); return; }
		s->closing = 1;                 /* plays out: the task switches it off below LOW 1 */
		SNDV_LOW(v) = 1;
		if (!SNDV_AVAIL(v)) off(s, 1);  /* out before LOW was set */
	}
	mv_permit();
}

int32_t mv_snd_write(mv_stream_t *s, const void *frames, uint32_t n, uint32_t timeout_us)
{
	uint64_t end = timeout_us == MV_FOREVER ? ~0ull : mv_time_us() + timeout_us;
	const uint8_t *src = frames;
	uint32_t done = 0;
	for (;;) {
		mv_forbid();
		if (!ok(s)) { mv_permit(); return done ? (int32_t)done : MV_EINVAL; }
		int v = idx(s);
		uint32_t room = s->cap - SNDV_AVAIL(v), k = n - done < room ? n - done : room, h = s->head;
		s->waiting = 0;
		mv_permit();
		if (k) {                        /* the voice reads only the frames counted: these are the writer's */
			uint32_t a = s->cap - h < k ? s->cap - h : k;
			memcpy(s->buf + h * s->bpf, src + done * s->bpf, a * s->bpf);
			if (k > a) memcpy(s->buf, src + (done + a) * s->bpf, (k - a) * s->bpf);
			mv_forbid();
			if (ok(s)) { s->head = (h + k) % s->cap; SNDV_AVAIL(v) = (uint16_t)k; }
			mv_permit();
			done += k;
		}
		if (done == n) return (int32_t)done;
		uint64_t now = mv_time_us();
		if (now >= end) return (int32_t)done;
		mv_forbid();
		s->waiting = 1;
		s->wtask = K_PUB->cur->id;
		mv_signal_check(MV_SIG_SND);
		uint32_t want = n - done < s->cap / 4 ? n - done : s->cap / 4;
		int full = s->cap - SNDV_AVAIL(v) < (want ? want : 1);   /* not a frame or two at a time: a quarter, or the rest */
		mv_permit();
		/* woken below LOW (a quarter); and every 4 ms for the room that came before */
		if (full) mv_wait(MV_SIG_SND, end - now > 4000 ? 4000 : (uint32_t)(end - now));
	}
}

int32_t mv_snd_space(mv_stream_t *s)
{
	mv_forbid();
	int32_t r = ok(s) ? (int32_t)(s->cap - SNDV_AVAIL(idx(s))) : MV_EINVAL;
	mv_permit();
	return r;
}

void mv_snd_drop(mv_stream_t *s)        /* the queued frames count as played (OS-API 62) */
{
	mv_forbid();
	if (ok(s)) {
		int v = idx(s);
		SNDV_CTRL(v) = s->ctrl | SNDV_PAUSE;            /* stands still while read */
		s->base += played32(v) + SNDV_AVAIL(v);
		SNDV_CTRL(v) = 0;                               /* AVAIL 0 */
		SNDV_POS(v) = (uint16_t)s->head;
		SNDV_CTRL(v) = s->ctrl | (s->paused || (go >> v & 1) ? SNDV_PAUSE : 0);   /* PLAYED from 0 */
	}
	mv_permit();
}

mv_err_t mv_snd_volume(mv_stream_t *s, uint32_t left, uint32_t right)
{
	if (left > 256 || right > 256) return MV_EINVAL;
	mv_forbid();
	int r = ok(s);
	if (r) { s->vl = left; s->vr = right; vol_hw(s); }
	mv_permit();
	return r ? 0 : MV_EINVAL;
}

mv_err_t mv_snd_pause(mv_stream_t *s, int32_t pause)
{
	mv_forbid();
	int r = ok(s), v = idx(s);
	if (r && pause) { go &= (uint16_t)~(1u << v); s->paused = 1; SNDV_CTRL(v) = s->ctrl | SNDV_PAUSE; }
	if (r && !pause && s->paused) { s->paused = 0; go |= (uint16_t)(1u << v); mv_signal(task, MV_SIG_SND); }
	mv_permit();
	return r ? 0 : MV_EINVAL;
}

uint64_t mv_snd_played(mv_stream_t *s)
{
	mv_forbid();
	uint64_t r = ok(s) ? s->base + played32(idx(s)) : 0;
	mv_permit();
	return r;
}

void mv_snd_info(struct mv_snd_info *i)
{
	if (!i || i->size < sizeof *i) return;
	reap();
	mv_forbid();
	uint32_t n = 0;
	for (int k = 0; k < NSTREAM; k++) n += st[k].used;
	i->rate = 48000; i->latency_frames = 1; i->streams = n; i->streams_max = NSTREAM; i->master = master;
	mv_permit();
}

mv_err_t mv_snd_master(uint32_t volume)
{
	if (volume > 256) return MV_EINVAL;
	mv_forbid();
	master = volume;
	SND_VOL = (uint16_t)(volume ? volume - 1 : 0);
	for (int i = 0; i < NSTREAM; i++) if (st[i].used) vol_hw(&st[i]);
	mv_permit();
	return 0;
}

mv_err_t mv_midi_write(const void *bytes, uint32_t n) { (void)bytes; (void)n; return MV_ENOSYS; }   /* О7.2 */
void mv_beep(uint32_t kind) { (void)kind; }                                                        /* О7.2 */
