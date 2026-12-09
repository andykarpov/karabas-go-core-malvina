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
 * The FIFO: mv_beep's sounds (О7.2, OS-API 64): /disk/System/Sounds/<kind>.wav (PCM 16 bit, 48 kHz, mono / stereo,
 * up to 0.5 s), all three read by the task at the first beep and kept; a request cuts the one playing at once; the task feeds the FIFO (THRESH 512, then 1: the end); a new
 * one cuts the one playing; none with beep = 0 in sound.cfg or the master volume 0.
 * MIDI out (OS-API 64): a call's messages, checked whole first, go out in one piece under the kernel's midi_sem (the
 * writer fills the 16-byte FIFO itself, sleeping 1 ms while it is full); the channels where a process sent a note on are
 * kept: at its end the task sends "all notes off" (Bn 7B 00) on them. The synth's volume: "midi = 0..100" in sound.cfg,
 * sent (Universal SysEx Master Volume) by __mv_snd_start.
 * The settings (OS-API 67): master, mute, midi, beep, icon kept here; mv_snd_set applies them (VOL = mute ? 0 : master;
 * the synth comes in by the line input, past VOL: its Master Volume = mute ? 0 : midi), writes sound.cfg (the one
 * writer) and moves __mv_snd_gen (wm draws its icon again); __mv_snd_start reads them from sound.cfg. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "os/types.h"
#include "os/exec_types.h"
#include "os/snd_types.h"
#include "exec.h"
#include "snd.h"
#include "dos.h"
#include "os/dos_types.h"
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
	uint64_t added;                 /* frames added to AVAIL: played = added - AVAIL (the voice spends what it got) */
};
static struct mv_stream st[NSTREAM];
static struct { uint8_t *buf; mv_tid_t proc; } zombie[NSTREAM];   /* rings of closed streams played out: freed by their
                                                                    * process's next snd call */
static mv_tid_t task;
static uint32_t master = 256, mute, midi_vol = 100, beep_on = 1, icon_on = 1;
static int midi_sent;                   /* a Master Volume was sent (midi = in sound.cfg, or mv_snd_set) */
volatile uint32_t __mv_snd_gen;         /* +1 by each change of the settings (wm's icon) */
static uint32_t vol_now(void) { return mute ? 0 : master; }static volatile uint16_t go;            /* voices to unpause: the task writes VGO */
static volatile uint8_t quit;           /* __mv_snd_quit (the tests: the kernel halts when no task is left) */

/* MIDI: the channels each process sent a note on in (16 processes; more: their channels in `extra`, sent at any end) */
#define MCH 16
static struct { mv_tid_t proc; uint16_t ch; } mch[MCH];
static uint16_t extra;
static volatile uint16_t notes_off;     /* channels for the task to send "all notes off" on */

/* mv_beep */
#define SOUNDS "/disk/System/Sounds/"
#define SOUND_CFG "/disk/System/Settings/sound.cfg"
#define BEEP_MAX 24000                  /* frames: 0.5 s */
static volatile uint8_t beep_req;       /* kind + 1 */
static struct { uint32_t *f; uint32_t n; uint8_t tried; } snd_wav[3];   /* frames L << 16 | R, the FIFO's order */
static const uint32_t *bcur;            /* the sound playing: its frames, how many, the next to push */
static uint32_t blen, bpos;

static int idx(const struct mv_stream *s) { return (int)(s - st); }
static void vol_hw(struct mv_stream *s) { int v = idx(s); SNDV_VOLL(v) = vol_now() ? s->vl : 0; SNDV_VOLR(v) = vol_now() ? s->vr : 0; }

/* a stream played out (or dropped with its process): voice off; the ring to free (by its owner) */
static void off(struct mv_stream *s, int keep_ring)
{
	SNDV_CTRL(idx(s)) = 0;
	s->used = 0;
	if (!keep_ring) return;
	for (int z = 0; z < NSTREAM; z++) if (!zombie[z].buf) { zombie[z].buf = s->buf; zombie[z].proc = s->proc; return; }
}

/* ---------------------------------------------------------------- MIDI out */
static int msg_len(uint8_t st)          /* data bytes after a status; -1: not a status that starts a message here */
{
	if (st < 0xF0) return (st & 0xE0) == 0xC0 ? 1 : 2;   /* Cn, Dn: 1; 8n 9n An Bn En: 2 */
	if (st == 0xF1 || st == 0xF3) return 1;
	if (st == 0xF2) return 2;
	if (st == 0xF6) return 0;
	return -1;                      /* F0 (apart), F4 F5 F7 */
}

/* whole messages? *on: the channels of note ons (9n, velocity > 0) */
static int midi_check(const uint8_t *b, uint32_t n, uint16_t *on)
{
	uint8_t run = 0;                /* the running status (channel messages only) */
	*on = 0;
	for (uint32_t i = 0; i < n;) {
		uint8_t c = b[i];
		if (c >= 0xF8) { i++; continue; }               /* real time: anywhere */
		if (c == 0xF0) {                                /* System Exclusive up to F7 */
			for (i++; i < n && b[i] != 0xF7; i++) if (b[i] >= 0x80 && b[i] < 0xF8) return 0;
			if (i >= n) return 0;
			i++; run = 0; continue;
		}
		uint8_t st;
		if (c >= 0x80) { st = c; i++; } else if (run) st = run; else return 0;
		int len = msg_len(st);
		if (len < 0) return 0;
		run = st < 0xF0 ? st : 0;
		uint8_t d[2];
		for (int k = 0; k < len; k++) {
			while (i < n && b[i] >= 0xF8) i++;
			if (i >= n || b[i] >= 0x80) return 0;
			d[k] = b[i++];
		}
		if ((st & 0xF0) == 0x90 && d[1]) *on |= (uint16_t)(1u << (st & 15));
	}
	return 1;
}

static void midi_out(const uint8_t *b, uint32_t n)   /* under midi_sem */
{
	for (uint32_t i = 0; i < n; i++) {
		while ((MIDI_STATUS & 0x1F) >= 16) mv_sleep_us(1000);
		MIDI_DATA = b[i];
	}
}
static void synth_volume(void)          /* Universal SysEx Master Volume: mute ? 0 : midi_vol % */
{
	uint32_t v = (mute ? 0 : midi_vol) * 16383u / 100u;
	uint8_t m[8] = { 0xF0, 0x7F, 0x7F, 0x04, 0x01, (uint8_t)(v & 0x7F), (uint8_t)(v >> 7), 0xF7 };
	mv_midi_write(m, 8);
	midi_sent = 1;
}

static void notes_off_send(uint16_t ch)
{
	mv_sem_obtain(K_PUB->midi_sem, MV_FOREVER);
	for (int c = 0; c < 16; c++) if (ch >> c & 1) {
		uint8_t m[3] = { (uint8_t)(0xB0 | c), 0x7B, 0 };
		midi_out(m, 3);
	}
	mv_sem_release(K_PUB->midi_sem);
}

/* sound.cfg: "key = number" lines; the value of `key`, or `dflt` */
static int32_t cfg_get(const char *key, int32_t dflt)
{
	static char t[512];
	int32_t fd = mv_open(SOUND_CFG, MV_O_RDONLY, 0);
	if (fd < 0) return dflt;
	int32_t n = mv_read(fd, t, sizeof t - 1);
	mv_close(fd);
	if (n <= 0) return dflt;
	t[n] = 0;
	size_t kl = strlen(key);
	for (char *p = t; *p;) {
		char *e = p;
		while (*e && *e != '\n') e++;
		char *q = p;
		while (q < e && (*q == ' ' || *q == '\t')) q++;
		if ((size_t)(e - q) > kl && !memcmp(q, key, kl)) {
			q += kl;
			while (q < e && (*q == ' ' || *q == '\t')) q++;
			if (q < e && *q == '=') {
				q++;
				while (q < e && (*q == ' ' || *q == '\t')) q++;
				int32_t v = 0, any = 0;
				while (q < e && *q >= '0' && *q <= '9') { v = v * 10 + (*q++ - '0'); any = 1; if (v > 100000) break; }
				if (any) return v;
			}
		}
		p = *e ? e + 1 : e;
	}
	return dflt;
}

/* ---------------------------------------------------------------- mv_beep: the FIFO */
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static void wav_load(int k)             /* the task: the sound's file into FIFO frames, once */
{
	static const char *const name[3] = { SOUNDS "info.wav", SOUNDS "warning.wav", SOUNDS "error.wav" };
	snd_wav[k].tried = 1;
	int32_t fd = mv_open(name[k], MV_O_RDONLY, 0);
	if (fd < 0) return;
	uint8_t h[12];
	uint32_t ch = 0, rate = 0, bits = 0, fmt = 0;
	if (mv_read(fd, h, 12) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) goto out;
	for (;;) {                      /* the chunks up to "data" */
		if (mv_read(fd, h, 8) != 8) goto out;
		uint32_t len = le32(h + 4);
		if (!memcmp(h, "fmt ", 4)) {
			uint8_t f[16];
			if (len < 16 || len > 64 || mv_read(fd, f, 16) != 16) goto out;
			fmt = f[0] | f[1] << 8; ch = f[2] | f[3] << 8; rate = le32(f + 4); bits = f[14] | f[15] << 8;
			len -= 16;
		} else if (!memcmp(h, "data", 4)) {
			if (fmt != 1 || bits != 16 || rate != 48000 || (ch != 1 && ch != 2)) goto out;
			uint32_t n = len / (2 * ch);
			if (n == 0 || n > BEEP_MAX) goto out;
			uint32_t *f = mv_alloc(n * 4, 0);
			if (!f) goto out;
			uint8_t *raw = (uint8_t *)f + n * 4 - n * 2 * ch;   /* read into the end, widen from the front */
			if (mv_read(fd, raw, n * 2 * ch) != (int32_t)(n * 2 * ch)) { mv_free(f); goto out; }
			for (uint32_t i = 0; i < n; i++) {
				const uint8_t *p = raw + i * 2 * ch;
				uint16_t l = (uint16_t)(p[0] | p[1] << 8), r = ch == 2 ? (uint16_t)(p[2] | p[3] << 8) : l;
				f[i] = (uint32_t)l << 16 | r;
			}
			snd_wav[k].f = f; snd_wav[k].n = n;
			goto out;
		}
		if (len & 1) len++;
		if (len && mv_seek(fd, len, MV_SEEK_CUR, 0) < 0) goto out;
	}
out:
	mv_close(fd);
}

static void beep_stop(void)
{
	SND_THRESH = 0;
	SND_CTRL = SND_FLUSH;           /* play off, the FIFO empty */
	bcur = 0;
}

static void beep_feed(void)
{
	uint32_t lv = SND_LEVEL;
	while (bpos < blen && lv < 1024) { SND_DATA = bcur[bpos++]; lv++; }
	if (bpos < blen) return;
	SND_THRESH = 1;                 /* all in: the interrupt when it is empty */
	if (SND_LEVEL == 0) { SND_THRESH = 0; SND_CTRL = 0; bcur = 0; }
}

static void beep_start(int k)
{
	if (k < 0 || k > 2) return;
	if (bcur) beep_stop();          /* a new one cuts the one playing at once (the files are read below: it would run dry) */
	if (!vol_now() || !cfg_get("beep", 1)) return;
	for (int j = 0; j < 3; j++) if (!snd_wav[j].tried) wav_load(j);   /* all at the first: a cut is at once later */
	if (!snd_wav[k].f) return;
	bcur = snd_wav[k].f; blen = snd_wav[k].n; bpos = 0;
	uint32_t lv = 0;
	while (bpos < blen && lv < 1024) { SND_DATA = bcur[bpos++]; lv++; }
	SND_THRESH = bpos < blen ? 512 : 1;
	SND_CTRL = SND_PLAY;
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
		mv_wait(MV_SIG_SND, closing || bcur ? 50000 : MV_FOREVER);   /* a LOW crossing missed (written after it): found soon */
		mv_forbid();
		if (quit) {
			for (int i = 0; i < NSTREAM; i++) if (st[i].used) off(&st[i], 0);
			beep_stop();
			for (int k = 0; k < 3; k++) { if (snd_wav[k].f) mv_free(snd_wav[k].f); snd_wav[k].f = 0; snd_wav[k].tried = 0; }
			K_PUB->snd_task = 0;
			task = 0;
			mv_permit();
			return 0;
		}
		uint16_t g = go;
		go = 0;
		uint16_t no = notes_off;
		notes_off = 0;
		uint8_t br = beep_req;
		beep_req = 0;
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
		if (no) notes_off_send(no);
		if (br) beep_start(br - 1);
		if (bcur) beep_feed();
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
	int32_t mv = cfg_get("midi", -1);   /* the settings from sound.cfg (OS-API 67); none: as before it */
	int32_t ma = cfg_get("master", 256);
	master = ma > 256 ? 256 : (uint32_t)ma;
	mute = cfg_get("mute", 0) != 0;
	beep_on = cfg_get("beep", 1) != 0;
	icon_on = cfg_get("icon", 1) != 0;
	midi_vol = mv < 0 ? 100 : mv > 100 ? 100 : (uint32_t)mv;
	midi_sent = 0;
	SND_VOL = (uint16_t)(vol_now() ? vol_now() - 1 : 0);
	if (mv >= 0 || mute) synth_volume();   /* the synth's volume: Universal SysEx Master Volume */
	__mv_snd_gen++;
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
int __mv_snd_proc_end(mv_tid_t proc)
{
	for (int i = 0; i < NSTREAM; i++) if (st[i].used && st[i].proc == proc) off(&st[i], 0);
	for (int z = 0; z < NSTREAM; z++) if (zombie[z].buf && zombie[z].proc == proc) zombie[z].buf = 0;
	uint16_t ch = 0;
	for (int k = 0; k < MCH; k++) if (mch[k].proc == proc) { ch = mch[k].ch; mch[k].proc = 0; mch[k].ch = 0; }
	if (ch || extra) { ch |= extra; extra = 0; }
	if (!ch || !task) return 0;
	notes_off |= ch;
	return 1;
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
			if (ok(s)) { s->head = (h + k) % s->cap; SNDV_AVAIL(v) = (uint16_t)k; s->added += k; }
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
		SNDV_CTRL(v) = 0;                               /* AVAIL 0: what was added counts as played */
		SNDV_POS(v) = (uint16_t)s->head;
		SNDV_CTRL(v) = s->ctrl | (s->paused || (go >> v & 1) ? SNDV_PAUSE : 0);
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
	uint64_t r = ok(s) ? s->added - SNDV_AVAIL(idx(s)) : 0;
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

static void vol_apply(void)
{
	mv_forbid();
	SND_VOL = (uint16_t)(vol_now() ? vol_now() - 1 : 0);
	for (int i = 0; i < NSTREAM; i++) if (st[i].used) vol_hw(&st[i]);
	mv_permit();
}
mv_err_t mv_snd_master(uint32_t volume)
{
	if (volume > 256) return MV_EINVAL;
	master = volume;
	vol_apply();
	__mv_snd_gen++;
	return 0;
}

mv_err_t mv_snd_get(struct mv_snd_cfg *c)
{
	if (!c || c->size < sizeof *c) return MV_EINVAL;
	if (!task) return MV_ENOSYS;
	c->master = master; c->mute = mute; c->midi = midi_vol; c->beep = beep_on; c->icon = icon_on;
	return 0;
}

mv_err_t mv_snd_set(const struct mv_snd_cfg *c)
{
	if (!c || c->size < sizeof *c) return MV_EINVAL;
	if (!task) return MV_ENOSYS;
	if (c->master > 256 || c->mute > 1 || c->midi > 100 || c->beep > 1 || c->icon > 1) return MV_EINVAL;
	int synth = !midi_sent || c->midi != midi_vol || c->mute != mute;
	master = c->master; mute = c->mute; midi_vol = c->midi; beep_on = c->beep; icon_on = c->icon;
	vol_apply();
	if (synth) synth_volume();
	__mv_snd_gen++;
	char t[96];
	int n = snprintf(t, sizeof t, "master = %lu\nmute = %lu\nmidi = %lu\nbeep = %lu\nicon = %lu\n", (unsigned long)master,
	                 (unsigned long)mute, (unsigned long)midi_vol, (unsigned long)beep_on, (unsigned long)icon_on);
	int32_t fd = mv_open(SOUND_CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return MV_EIO;
	int32_t w = mv_write(fd, t, (uint32_t)n);
	mv_err_t e = mv_close(fd);
	return w == n && !e ? 0 : MV_EIO;
}

mv_err_t mv_midi_write(const void *bytes, uint32_t n)
{
	if (!n) return 0;
	uint16_t on;
	if (!bytes || n > 4096 || !midi_check(bytes, n, &on)) return MV_EINVAL;
	if (on) {                       /* the caller's process: its channels (notes off at its end) */
		mv_tid_t me = K_PUB->cur->process;
		mv_forbid();
		int k, f = -1;
		for (k = 0; k < MCH && mch[k].proc != me; k++) if (f < 0 && !mch[k].proc) f = k;
		if (k < MCH) mch[k].ch |= on;
		else if (f >= 0) { mch[f].proc = me; mch[f].ch = on; }
		else extra |= on;
		mv_permit();
	}
	mv_err_t e = mv_sem_obtain(K_PUB->midi_sem, MV_FOREVER);
	if (e) return e;
	midi_out(bytes, n);
	mv_sem_release(K_PUB->midi_sem);
	return 0;
}

void mv_beep(uint32_t kind)
{
	if (kind > MV_BEEP_ERROR || !task) return;
	beep_req = (uint8_t)(kind + 1);
	mv_signal(task, MV_SIG_SND);
}
