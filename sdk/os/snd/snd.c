/* Malvina OS snd (О7.1, OS-API 62): a built-in library of the kernel image and its mixer task.
 * The mixer: a task of the system (priority MV_PRI_AUDIO), woken by the SND interrupt (THRESH 512): it fills the FIFO
 * in blocks of 256 frames up to 1024 and waits again. No stream open: SND stopped (CTRL.0 = 0), no work.
 * A stream: its ring of frames in the memory of the process that opened it, in its own format; the slots run in the
 * caller's task and touch the table under mv_forbid; the mixer reads a ring under mv_forbid too, after checking that
 * its process is alive (a dead one's memory is not read: its streams go, the rest unplayed).
 * The mix of a block: each stream to 48 kHz stereo (U8: (x - 128) << 8; mono: both channels; another rate: linear,
 * a 16.16 step: x + ((((x1 - x) >> 1) * (frac >> 1)) >> 14)), each frame at its volume first (256: as it is; else
 * (x * v) >> 8), summed in 32 bits, saturated to 16. The master volume: the VOL register (0..256 -> VOL = v - 1); 0: silence
 * written, the streams go on (their time runs). MIDI out and mv_beep: О7.2.
 * Speed (the 68000): a loop per kind of stream, chosen once a block (the format, channels, resampled, volume, where to:
 * stored / added to the sum / straight to SND when alone); samples read as words; 16 x 16 multiplies only. */
#include <stdint.h>
#include <string.h>
#include "os/types.h"
#include "os/exec_types.h"
#include "os/snd_types.h"
#include "exec.h"
#include "snd.h"
#include "../kernel/kernel.h"            /* K_PUB (the caller, the mixer's id for the interrupt): no k_* calls, it runs in user mode */
#include "mv/hw.h"

int __mv_alive(mv_tid_t id);

#define MV_SIG_SND (1u << 9)            /* the mixer: a block is due; a writer: room in its ring */
#define NSTREAM 8
#define BLOCK 256
#define FIFO 1024
#define THRESH 512

struct mv_stream {
	uint8_t used, fmt, ch, paused;
	uint8_t closing;                /* mv_snd_close: played out, then gone */
	uint8_t low;                    /* below a quarter: low_mask sent (again only after it was above) */
	uint8_t bpf;                    /* bytes a frame */
	mv_tid_t proc, task;            /* the owner process; the task that opened it (low_mask, a waiting writer) */
	uint32_t low_mask;
	uint8_t *buf;
	uint32_t cap, head, tail, count;   /* frames: the ring's size, where the next one is written, the oldest, how many */
	uint32_t step, frac;            /* rate / 48000 in 16.16; the position between the first frame and the next */
	uint32_t vl, vr;                /* 0..256 */
	volatile uint8_t waiting;       /* its writer waits for room */
	mv_tid_t wtask;                 /* that writer (any task of the process) */
	uint64_t taken;                 /* frames of the stream mixed (its own rate) */
	uint64_t out;                   /* 48 kHz frames mixed from it */
	uint64_t last;                  /* the SND frame (counted from the start, __mv_snd_written) its last one went to */
};
static struct mv_stream st[NSTREAM];
static struct { uint8_t *buf; mv_tid_t proc; } zombie[NSTREAM];   /* rings of streams closed and played out: freed by their
                                                                    * process's next snd call (the mixer may not free them) */
static mv_tid_t mixer;
static uint32_t master = 256;
static int playing;
static int32_t acc[2 * BLOCK];
uint32_t __mv_snd_blocks, __mv_snd_us, __mv_snd_us_max;   /* the tests: blocks mixed, the time in them */
uint64_t __mv_snd_written;              /* frames written to SND since it started */


/* one stream's frames of a block: to acc (dst 0: stored, 1: added) or straight to SND (dst 2: alone, nothing to sum);
 * u8, st2, rs (resampled), vol: constants in each copy (always_inline, mix() below picks the copy) */
#define LOAD(q, l, r) do { \
	if (u8) { l = (int16_t)((int8_t)((q)[0] ^ 0x80) << 8); r = st2 ? (int16_t)((int8_t)((q)[1] ^ 0x80) << 8) : l; } \
	else { l = ((const int16_t *)(q))[0]; r = st2 ? ((const int16_t *)(q))[1] : l; } } while (0)
static inline __attribute__((always_inline)) uint32_t mixk(struct mv_stream *s, int32_t *a, int dst, int u8, int st2, int rs, int vol)
{
	const uint8_t *buf = s->buf, *end = s->buf + s->cap * s->bpf, *p = buf + s->tail * s->bpf;
	uint32_t cnt = s->count, frac = s->frac, step = s->step, j;
	const uint32_t bpf = (u8 ? 1 : 2) * (st2 ? 2 : 1);
	const int16_t vl = (int16_t)s->vl, vr = (int16_t)s->vr;
	int16_t l = 0, r = 0, dl = 0, dr = 0;
	int fresh = 1;                          /* resampled: the pair (p, p + 1) to load */
	for (j = 0; j < BLOCK && cnt; j++) {
		int16_t L, R;
		if (rs) {
			if (fresh) {                    /* the frame and its next, at their volume; the next's difference halved */
				int16_t l1, r1;
				LOAD(p, l, r);
				if (vol) { l = (int16_t)((l * vl) >> 8); r = (int16_t)((r * vr) >> 8); }
				if (cnt > 1) {
					const uint8_t *q = p + bpf == end ? buf : p + bpf;
					LOAD(q, l1, r1);
					if (vol) { l1 = (int16_t)((l1 * vl) >> 8); r1 = (int16_t)((r1 * vr) >> 8); }
				} else { l1 = l; r1 = r; }
				dl = (int16_t)((l1 - l) >> 1); dr = (int16_t)((r1 - r) >> 1);
				fresh = 0;
			}
			int16_t f = (int16_t)(frac >> 1);
			L = (int16_t)(l + (dl * f >> 14)); R = (int16_t)(r + (dr * f >> 14));
		} else {
			LOAD(p, L, R);
			if (vol) { L = (int16_t)((L * vl) >> 8); R = (int16_t)((R * vr) >> 8); }
		}
		if (dst == 2) SND_DATA = (uint32_t)(uint16_t)L << 16 | (uint16_t)R;
		else if (dst == 1) { a[0] += L; a[1] += R; a += 2; }
		else { a[0] = L; a[1] = R; a += 2; }
		if (rs) {
			frac += step;
			if (!(frac >> 16)) continue;
			frac &= 0xFFFF;
			fresh = 1;
		}
		cnt--;
		p += bpf;
		if (p == end) p = buf;
	}
	s->taken += s->count - cnt;
	s->tail = (uint32_t)(p - buf) / bpf;
	s->count = cnt;
	s->frac = frac;
	s->out += j;
	if (j) s->last = __mv_snd_written + j;
	return j;
}
#define K4(d, u, c) \
	case (d) << 4 | (u) << 3 | (c) << 2 | 0: return mixk(s, a, d, u, c, 0, 0); \
	case (d) << 4 | (u) << 3 | (c) << 2 | 1: return mixk(s, a, d, u, c, 0, 1); \
	case (d) << 4 | (u) << 3 | (c) << 2 | 2: return mixk(s, a, d, u, c, 1, 0); \
	case (d) << 4 | (u) << 3 | (c) << 2 | 3: return mixk(s, a, d, u, c, 1, 1);
#define K16(d) K4(d, 0, 0) K4(d, 0, 1) K4(d, 1, 0) K4(d, 1, 1)
static uint32_t mix(struct mv_stream *s, int32_t *a, int dst)   /* the frames it gave (the rest of the block: none) */
{
	int key = dst << 4 | (s->fmt == MV_SND_U8) << 3 | (s->ch == 2) << 2 | (s->step != 0x10000) << 1 | (s->vl != 256 || s->vr != 256);
	switch (key) { K16(0) K16(1) K16(2) }
	return 0;
}

/* one stream alone, S16 stereo 48 kHz at volume 256: its frames to SND as they are (the same as the sum: nothing to
 * saturate), silence after its last */
static uint32_t direct(struct mv_stream *s)
{
	const uint32_t *buf = (const uint32_t *)s->buf, *p = buf + s->tail, *end = buf + s->cap;
	uint32_t n = s->count < BLOCK ? s->count : BLOCK, k = n;
	while (k--) { SND_DATA = *p++; if (p == end) p = buf; }
	s->tail = (uint32_t)(p - buf);
	s->count -= n;
	s->taken += n;
	s->out += n;
	if (n) s->last = __mv_snd_written + n;
	return n;
}

static void after(struct mv_stream *s)  /* a block mixed: its writer, low_mask, a close played out */
{
	if (s->waiting && s->count < s->cap) { s->waiting = 0; mv_signal(s->wtask, MV_SIG_SND); }
	if (s->low_mask && s->count < s->cap / 4) {
		if (!s->low) { s->low = 1; mv_signal(s->task, s->low_mask); }
	} else if (s->count >= s->cap / 4) s->low = 0;
	if (s->closing && !s->count)
		for (int z = 0; z < NSTREAM; z++)
			if (!zombie[z].buf) { zombie[z].buf = s->buf; zombie[z].proc = s->proc; s->used = 0; break; }
}

static void block(void)                 /* forbidden */
{
	struct mv_stream *one = 0;
	int n = 0;
	for (int i = 0; i < NSTREAM; i++) {
		struct mv_stream *s = &st[i];
		if (!s->used) continue;
		if (!__mv_alive(s->proc)) { s->used = 0; continue; }   /* its memory is gone: not read */
		if (!s->paused && s->count) { n++; one = s; }
	}
	if (!n || !master) {
		for (int i = 0; i < NSTREAM && n; i++)          /* master 0: the streams go on, silence out */
			if (st[i].used && !st[i].paused && st[i].count) mix(&st[i], acc, 0);
		for (int j = 0; j < BLOCK; j++) SND_DATA = 0;
	} else if (n == 1) {
		uint32_t k = one->fmt == MV_SND_S16 && one->ch == 2 && one->step == 0x10000 && one->vl == 256 && one->vr == 256 ? direct(one) : mix(one, 0, 2);
		for (; k < BLOCK; k++) SND_DATA = 0;
	} else {
		uint32_t got = 0;                       /* acc's frames written so far (the first stream stores) */
		for (int i = 0; i < NSTREAM; i++) {
			struct mv_stream *s = &st[i];
			if (!s->used || s->paused || !s->count) continue;
			uint32_t k = got ? mix(s, acc, 1) : mix(s, acc, 0);
			if (!got) { for (uint32_t j = 2 * k; j < 2 * BLOCK; j++) acc[j] = 0; got = BLOCK; }
		}
		const int32_t *a = acc;
		for (int j = 0; j < BLOCK; j++, a += 2) {
			int32_t L = a[0], R = a[1];
			if ((uint32_t)(L + 32768) > 65535u) L = L < 0 ? -32768 : 32767;
			if ((uint32_t)(R + 32768) > 65535u) R = R < 0 ? -32768 : 32767;
			SND_DATA = (uint32_t)(uint16_t)L << 16 | (uint16_t)R;
		}
	}
	for (int i = 0; i < NSTREAM; i++) if (st[i].used) after(&st[i]);
	__mv_snd_written += BLOCK;
}

static int any(void)
{
	for (int i = 0; i < NSTREAM; i++) if (st[i].used) return 1;
	return 0;
}

static int32_t mixer_main(void *arg)
{
	(void)arg;
	mv_forbid();
	mixer = K_PUB->cur->id;
	K_PUB->snd_task = mixer;
	K_PUB->snd_mask = MV_SIG_SND;
	mv_permit();
	for (;;) {
		/* below THRESH after a fill (late, too much to mix): no crossing will wake it - soon again; else the timeout
		 * only for an interrupt missed */
		mv_wait(MV_SIG_SND, !playing ? MV_FOREVER : SND_LEVEL < THRESH ? 1000 : 100000);
		mv_forbid();
		if (!any()) {                   /* none left: what is in the FIFO plays out, then SND stops */
			if (playing) {
				uint32_t lv = SND_LEVEL;
				SND_THRESH = 0;
				if (lv) { mv_permit(); mv_wait(MV_SIG_SND, lv * 21 + 1000); mv_forbid(); }
				if (!any()) { SND_CTRL = 0; playing = 0; }
				else SND_THRESH = THRESH;
			}
			mv_permit();
			continue;
		}
		uint32_t t0 = (uint32_t)mv_time_us();
		for (int k = 0; k < FIFO / BLOCK && SND_LEVEL <= FIFO - BLOCK; k++) {   /* late: no more than the FIFO holds */
			block();
			__mv_snd_blocks++;
		}
		if (!playing) { SND_THRESH = THRESH; SND_CTRL = SND_PLAY; playing = 1; }
		uint32_t us = (uint32_t)mv_time_us() - t0;
		__mv_snd_us += us;
		if (us > __mv_snd_us_max) __mv_snd_us_max = us;
		mv_permit();
	}
	return 0;
}

int32_t __mv_snd_start(void)
{
	if (mixer) return 0;
	SND_CTRL = SND_FLUSH;
	SND_THRESH = 0;
	SND_VOL = 255;
	struct mv_spawn sp = { sizeof sp, mixer_main, 0, 4096, MV_PRI_AUDIO, { 3, 0, 0 }, "snd" };   /* a system process */
	mv_tid_t t = mv_task_spawn(&sp);
	if (t < 0) return t;
	while (!mixer && __mv_alive(t)) mv_sleep_us(1000);
	return mixer ? 0 : MV_ENOMEM;
}

static void wake(void) { if (mixer) mv_signal(mixer, MV_SIG_SND); }
static void reap(void)                  /* the caller's played-out rings freed; a dead process's forgotten (gone with it) */
{
	mv_tid_t me = K_PUB->cur->process;
	for (int z = 0; z < NSTREAM; z++) {
		mv_forbid();
		uint8_t *b = zombie[z].buf;
		int mine = b && zombie[z].proc == me, dead = b && !__mv_alive(zombie[z].proc);
		if (mine || dead) zombie[z].buf = 0;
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
	    || (n->format != MV_SND_S16 && n->format != MV_SND_U8)) { set_errno(MV_EINVAL); return 0; }
	if (!mixer) { set_errno(MV_ENOSYS); return 0; }
	reap();
	uint32_t bpf = (n->format == MV_SND_S16 ? 2 : 1) * n->channels;
	uint32_t cap = n->buffer_frames ? n->buffer_frames : n->rate / 10;
	if (cap < 2) cap = 2;
	uint8_t *buf = mv_alloc(cap * bpf, MV_MEM_PROCESS);   /* its process's: not freed with the opening task */
	if (!buf) { set_errno(MV_ENOMEM); return 0; }
	mv_forbid();
	struct mv_stream *s = 0;
	for (int i = 0; i < NSTREAM && !s; i++) if (!st[i].used) s = &st[i];
	if (!s) { mv_permit(); mv_free(buf); set_errno(MV_EBUSY); return 0; }
	memset(s, 0, sizeof *s);
	s->used = 1; s->fmt = (uint8_t)n->format; s->ch = (uint8_t)n->channels; s->bpf = (uint8_t)bpf;
	s->proc = K_PUB->cur->process; s->task = K_PUB->cur->id; s->low_mask = n->low_mask;
	s->buf = buf; s->cap = cap;
	s->step = (uint32_t)(((uint64_t)n->rate << 16) / 48000);
	s->vl = s->vr = 256;
	mv_permit();
	return s;
}

void mv_snd_close(mv_stream_t *s)
{
	reap();
	mv_forbid();
	if (ok(s)) {
		if (s->count && !s->paused) s->closing = 1;
		else { s->used = 0; mv_permit(); mv_free(s->buf); return; }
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
		uint32_t room = s->cap - s->count, k = n - done < room ? n - done : room, h = s->head;
		s->waiting = 0;
		mv_permit();
		if (k) {                        /* the mixer reads only the frames counted: these are the writer's */
			uint32_t a = s->cap - h < k ? s->cap - h : k;
			memcpy(s->buf + h * s->bpf, src + done * s->bpf, a * s->bpf);
			if (k > a) memcpy(s->buf, src + (done + a) * s->bpf, (k - a) * s->bpf);
			mv_forbid();
			s->head = (h + k) % s->cap;
			s->count += k;
			if (s->count >= s->cap / 4) s->low = 0;
			mv_permit();
			done += k;
			wake();
		}
		if (done == n) return (int32_t)done;
		uint64_t now = mv_time_us();
		if (now >= end) return (int32_t)done;
		mv_forbid();
		s->waiting = 1;
		s->wtask = K_PUB->cur->id;
		mv_signal_check(MV_SIG_SND);
		int full = s->count == s->cap;
		mv_permit();
		if (full) mv_wait(MV_SIG_SND, end - now > 0xFFFFFFF0u ? MV_FOREVER : (uint32_t)(end - now));
	}
}

int32_t mv_snd_space(mv_stream_t *s)
{
	mv_forbid();
	int32_t r = ok(s) ? (int32_t)(s->cap - s->count) : MV_EINVAL;
	mv_permit();
	return r;
}

void mv_snd_drop(mv_stream_t *s)
{
	mv_forbid();
	if (ok(s)) { s->taken += s->count; s->count = 0; s->frac = 0; s->tail = s->head; }
	mv_permit();
}

mv_err_t mv_snd_volume(mv_stream_t *s, uint32_t left, uint32_t right)
{
	if (left > 256 || right > 256) return MV_EINVAL;
	mv_forbid();
	int r = ok(s);
	if (r) { s->vl = left; s->vr = right; }
	mv_permit();
	return r ? 0 : MV_EINVAL;
}

mv_err_t mv_snd_pause(mv_stream_t *s, int32_t pause)
{
	mv_forbid();
	int r = ok(s);
	if (r) s->paused = pause != 0;
	mv_permit();
	if (r && !pause) wake();
	return r ? 0 : MV_EINVAL;
}

uint64_t mv_snd_played(mv_stream_t *s)
{
	mv_forbid();
	uint64_t r = 0;
	if (ok(s)) {
		uint64_t out_pos = __mv_snd_written - (playing ? SND_LEVEL : 0);   /* SND frames gone out */
		uint64_t queued = s->last > out_pos ? s->last - out_pos : 0;     /* of its own, still in the FIFO */
		uint64_t gone = s->out > queued ? s->out - queued : 0;
		r = queued ? gone * s->step >> 16 : s->taken;  /* in its own rate; none queued: all it took */
		if (r > s->taken) r = s->taken;
	}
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
	i->rate = 48000; i->latency_frames = FIFO + BLOCK; i->streams = n; i->streams_max = NSTREAM; i->master = master;
	mv_permit();
}

mv_err_t mv_snd_master(uint32_t volume)
{
	if (volume > 256) return MV_EINVAL;
	master = volume;
	SND_VOL = (uint16_t)(volume ? volume - 1 : 0);
	return 0;
}

mv_err_t mv_midi_write(const void *bytes, uint32_t n) { (void)bytes; (void)n; return MV_ENOSYS; }   /* О7.2 */
void mv_beep(uint32_t kind) { (void)kind; }                                                        /* О7.2 */
