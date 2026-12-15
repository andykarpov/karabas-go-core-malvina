/* Malvina OS: mvscript's sound on the machine (О10.4, msb.h): BEEP a tone that it waits for, PLAY a WAV / MOD /
 * MIDI file in the background (a task of its own over the window's, as play's feeder: Б2.2), one at a time. The
 * readers are play's (apps/play/play.c), cut to playing from the start: no seek, no volume, no meters. */
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "snd.h"
#include "micromod.h"
#include "mvscript.h"
#include "msb.h"

/* ------------------------------------------------------------------------------------------ BEEP */
#define BRATE 24000
int msb_beep(int32_t hz, int32_t ms)
{
	struct mv_stream_new n = { sizeof n, BRATE, 1, MV_SND_S16, BRATE / 10, 0 };
	mv_stream_t *s = mv_snd_open(&n);
	if (!s) {                               /* no sound: the time still passes */
		for (int32_t left = ms; left > 0; left -= 100)
			if (mv_sleep_us((uint32_t)(left < 100 ? left : 100) * 1000) == MV_EINTR) { mv_signal_check(MV_SIG_BREAK); return -1; }
		return 0;
	}
	static int16_t b[512];
	uint32_t total = (uint32_t)((int64_t)ms * BRATE / 1000), done = 0, ph = 0, step = (uint32_t)hz * 178957u;   /* 2^32 / 24000: the phase a sample (no 64-bit division) */
	uint32_t fade = BRATE / 200;            /* 5 ms in and out: no click */
	int r = 0;
	uint64_t p0 = mv_snd_played(s);
	while (done < total) {
		uint32_t k = total - done < 512 ? total - done : 512;
		for (uint32_t i = 0; i < k; i++, ph += step) {
			uint32_t at = done + i, a = 6000;
			if (at < fade) a = a * at / fade;
			if (total - at < fade) a = a * (total - at) / fade;
			b[i] = (int16_t)(ph & 0x80000000u ? -(int32_t)a : (int32_t)a);
		}
		for (uint32_t off = 0; off < k; ) {     /* the stream takes what fits: the rest after a moment */
			int32_t t = mv_snd_write(s, b + off, k - off, 0);
			if (t > 0) { off += (uint32_t)t; continue; }
			if (mv_sleep_us(10000) == MV_EINTR) { r = -1; goto out; }
		}
		done += k;
	}
	while (mv_snd_played(s) - p0 < total)   /* heard to its end */
		if (mv_sleep_us(10000) == MV_EINTR) { r = -1; break; }
out:
	if (r) { mv_snd_drop(s); mv_signal_check(MV_SIG_BREAK); }
	mv_snd_close(s);
	return r;
}

/* ------------------------------------------------------------------------------------------ PLAY */
enum { P_NONE, P_WAV, P_MOD, P_MID };
static int kind;
static mv_stream_t *s;
static mv_tid_t feeder;
static volatile int quit;

static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }

/* WAV: PCM 8 / 16 bit, 1 / 2 channels, 8..48 kHz */
static struct { int32_t fd; uint32_t len, done, bpf, bits; } W = { -1, 0, 0, 0, 0 };
static uint8_t wbuf[4096];
static int wav_open(const char *path, uint32_t *rate, uint32_t *ch, uint32_t *fmt)
{
	uint8_t h[40];
	if ((W.fd = mv_open(path, MV_O_RDONLY, 0)) < 0) return MS_EFILE;
	if (mv_read(W.fd, h, 12) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return MS_EFILE;
	uint32_t at = 12, got_fmt = 0;
	for (;;) {
		if (mv_read(W.fd, h, 8) != 8) return MS_EFILE;
		uint32_t n = le32(h + 4);
		at += 8;
		if (!memcmp(h, "fmt ", 4)) {
			if ((n & 1) || n < 16 || n > sizeof h || mv_read(W.fd, h, n) != (int32_t)n) return MS_EFILE;
			uint32_t tag = le16(h), c = le16(h + 2), r = le32(h + 4), b = le16(h + 14);
			if (tag == 0xFFFE && n >= 26) tag = le16(h + 24);
			if (tag != 1 || (c != 1 && c != 2) || (b != 8 && b != 16) || r < 8000 || r > 48000) return MS_EFILE;
			*ch = c; *rate = r; W.bits = b; W.bpf = c * b / 8;
			*fmt = b == 16 ? MV_SND_S16 : MV_SND_U8;
			got_fmt = 1;
		} else if (!memcmp(h, "data", 4)) {
			if (!got_fmt) return MS_EFILE;
			W.len = n / W.bpf * W.bpf;
			W.done = 0;
			return 0;
		} else if (mv_seek(W.fd, (int64_t)at + n + (n & 1), MV_SEEK_SET, 0) < 0) return MS_EFILE;
		at += n + (n & 1);
	}
}
static int wav_fill(void)               /* 1: all given */
{
	while (W.done < W.len) {
		int32_t sp = mv_snd_space(s);
		if (sp < 256) return 0;
		uint32_t n = (uint32_t)sp * W.bpf, left = W.len - W.done;
		if (n > sizeof wbuf) n = sizeof wbuf / W.bpf * W.bpf;
		if (n > left) n = left;
		int32_t r = mv_read(W.fd, wbuf, n);
		if (r <= 0) { W.len = W.done; break; }   /* cut short */
		r = r / (int32_t)W.bpf * (int32_t)W.bpf;
		if (W.bits == 16) for (int32_t k = 0; k < r; k += 2) { uint8_t t = wbuf[k]; wbuf[k] = wbuf[k + 1]; wbuf[k + 1] = t; }
		mv_snd_write(s, wbuf, (uint32_t)r / W.bpf, 0);
		W.done += (uint32_t)r;
	}
	return 1;
}

/* MOD: micromod, 4 channels at 24 kHz, 5..8 at 16 kHz (as play) */
static signed char *mod;
static uint64_t mixed, mod_len;
static short mbuf[1024 * 2];
static int mod_open(const char *path, uint32_t *rate)
{
	struct mv_stat sb = { .size = sizeof sb };
	if (mv_stat(path, &sb) < 0 || sb.bytes < 1084) return MS_EFILE;
	if (sb.bytes > 4 * 1024 * 1024) return MS_ENOMEM;
	uint32_t sz = (uint32_t)sb.bytes;
	signed char hdr[1084];
	int32_t fd = mv_open(path, MV_O_RDONLY, 0), r = 0;
	if (fd < 0) return MS_EFILE;
	if (mv_read(fd, hdr, sizeof hdr) != (int32_t)sizeof hdr) { mv_close(fd); return MS_EFILE; }
	long len = micromod_calculate_mod_file_len(hdr);
	if (len < 0) { mv_close(fd); return MS_EFILE; }
	uint32_t want = (uint32_t)len > sz ? (uint32_t)len : sz;
	if (!(mod = calloc(1, want))) { mv_close(fd); return MS_ENOMEM; }
	memcpy(mod, hdr, sizeof hdr);
	for (uint32_t got = sizeof hdr; got < sz; got += (uint32_t)r) if ((r = mv_read(fd, mod + got, sz - got)) <= 0) break;
	mv_close(fd);
	if (r < 0) return MS_EFILE;
	*rate = 24000;
	if (micromod_initialise(mod, (long)*rate) != 0) return MS_EFILE;
	long ch = micromod_mute_channel(-1);
	if (ch > 8) return MS_EFILE;
	if (ch > 4) { *rate = 16000; micromod_initialise(mod, (long)*rate); }
	mod_len = (uint64_t)micromod_calculate_song_duration();
	mixed = 0;
	return 0;
}
static int mod_fill(void)
{
	while (mixed < mod_len && mv_snd_space(s) >= 1024) {
		memset(mbuf, 0, sizeof mbuf);
		micromod_get_audio(mbuf, 1024);
		mv_snd_write(s, mbuf, 1024, 0);
		mixed += 1024;
	}
	return mixed >= mod_len;
}

/* MIDI: SMF 0 / 1, ticks a quarter; the events in time order, sent when due */
struct mev { uint32_t t, i; uint8_t n, b[3]; };   /* n 0: a tempo */
static struct mev *ev;
static uint32_t nev, at_ev;
static uint64_t t0;
static int vlq(const uint8_t *p, uint32_t n, uint32_t *at, uint32_t *v)
{
	*v = 0;
	for (int k = 0; k < 4; k++) {
		if (*at >= n) return 0;
		uint8_t c = p[(*at)++];
		*v = *v << 7 | (c & 0x7F);
		if (!(c & 0x80)) return 1;
	}
	return 0;
}
static int ev_cmp(const void *a, const void *b)
{
	const struct mev *x = a, *y = b;
	return x->t != y->t ? (x->t < y->t ? -1 : 1) : x->i < y->i ? -1 : x->i > y->i;
}
static int mid_parse(const uint8_t *f, uint32_t sz, int fill, uint32_t *division)
{
	if (sz < 14 || memcmp(f, "MThd", 4) || f[4] || f[5] || f[6] || f[7] < 6) return MS_EFILE;
	uint32_t fmt = (uint32_t)f[8] << 8 | f[9], ntr = (uint32_t)f[10] << 8 | f[11], div = (uint32_t)f[12] << 8 | f[13];
	if (fmt > 1 || !ntr || !div || (div & 0x8000)) return MS_EFILE;
	*division = div;
	uint32_t at = 8 + f[7], k = 0;
	for (uint32_t tr = 0; tr < ntr && at + 8 <= sz; tr++) {
		uint32_t len = (uint32_t)f[at + 4] << 24 | (uint32_t)f[at + 5] << 16 | (uint32_t)f[at + 6] << 8 | f[at + 7];
		int is_trk = !memcmp(f + at, "MTrk", 4);
		at += 8;
		uint32_t end = len > sz - at ? sz : at + len, p = at, tick = 0, d, rs = 0;
		at = end;
		if (!is_trk) continue;
		while (p < end) {
			if (!vlq(f, end, &p, &d) || p >= end) break;
			tick += d;
			uint32_t c = f[p];
			if (c == 0xFF) {
				if (p + 2 > end) break;
				uint32_t type = f[p + 1], n;
				p += 2;
				if (!vlq(f, end, &p, &n) || n > end - p) break;
				if (type == 0x2F) break;
				if (type == 0x51 && n == 3) {
					if (fill) ev[k] = (struct mev){ tick, k, 0, { f[p], f[p + 1], f[p + 2] } };
					k++;
				}
				p += n;
				rs = 0;
				continue;
			}
			if (c == 0xF0 || c == 0xF7) {
				uint32_t n;
				p++;
				if (!vlq(f, end, &p, &n) || n > end - p) break;
				p += n;
				rs = 0;
				continue;
			}
			if (c & 0x80) { rs = c; p++; }
			else if (!rs) break;
			if (rs >= 0xF0) break;
			uint32_t hi = rs & 0xF0, nd = hi == 0xC0 || hi == 0xD0 ? 1 : 2;
			if (p + nd > end) break;
			if (fill) ev[k] = (struct mev){ tick, k, (uint8_t)(1 + nd), { (uint8_t)rs, f[p], nd > 1 ? f[p + 1] : 0 } };
			k++;
			p += nd;
		}
	}
	if (!fill) nev = k;
	return k ? 0 : MS_EFILE;
}
static int mid_open(const char *path)
{
	struct mv_stat sb = { .size = sizeof sb };
	if (mv_stat(path, &sb) < 0) return MS_EFILE;
	if (sb.bytes > 1024 * 1024) return MS_ENOMEM;
	uint32_t sz = (uint32_t)sb.bytes, div = 0;
	uint8_t *f = malloc(sz ? sz : 1);
	if (!f) return MS_ENOMEM;
	int32_t fd = mv_open(path, MV_O_RDONLY, 0), r = 0;
	for (uint32_t got = 0; fd >= 0 && got < sz; got += (uint32_t)r) if ((r = mv_read(fd, f + got, sz - got)) <= 0) { sz = got; break; }
	if (fd >= 0) mv_close(fd);
	if (fd < 0) { free(f); return MS_EFILE; }
	int e = mid_parse(f, sz, 0, &div);
	if (!e && !(ev = malloc(nev * sizeof *ev))) e = MS_ENOMEM;
	if (!e) e = mid_parse(f, sz, 1, &div);
	free(f);
	if (e) return e;
	qsort(ev, nev, sizeof *ev, ev_cmp);
	uint64_t us = 0;
	uint32_t last = 0, tempo = 500000;
	for (uint32_t k = 0; k < nev; k++) {
		us += (uint64_t)(ev[k].t - last) * tempo / div;
		last = ev[k].t;
		ev[k].t = (uint32_t)us;
		if (!ev[k].n) tempo = (uint32_t)ev[k].b[0] << 16 | (uint32_t)ev[k].b[1] << 8 | ev[k].b[2];
	}
	at_ev = 0;
	return 0;
}
static void midi_quiet(void)            /* all notes off, the sustain let go */
{
	uint8_t m[16 * 6];
	for (int c = 0; c < 16; c++) {
		uint8_t *p = m + c * 6;
		p[0] = (uint8_t)(0xB0 | c); p[1] = 0x40; p[2] = 0; p[3] = (uint8_t)(0xB0 | c); p[4] = 0x7B; p[5] = 0;
	}
	mv_midi_write(m, sizeof m);
}
static uint32_t midi_run(void)          /* the events due now; µs to the next (0: none left) */
{
	uint64_t now = mv_time_us() - t0;
	while (at_ev < nev && ev[at_ev].t <= now) {
		if (ev[at_ev].n) mv_midi_write(ev[at_ev].b, ev[at_ev].n);
		at_ev++;
	}
	return at_ev < nev ? (uint32_t)(ev[at_ev].t - now) : 0;
}

static int32_t feeder_main(void *arg)
{
	(void)arg;
	while (!quit) {
		uint32_t to = 20000;            /* a 1024 frames' chunk is 21-64 ms */
		if (kind == P_WAV && wav_fill()) break;
		if (kind == P_MOD && mod_fill()) break;
		if (kind == P_MID) {
			uint32_t d = midi_run();
			if (at_ev >= nev) break;
			if (d < to) to = d;
		}
		if (to) mv_sleep_us(to);
	}
	return 0;
}
void msb_play_stop(void)
{
	if (feeder) {
		quit = 1;
		if (mv_task_wait(feeder, 0, 500000) < 0) mv_task_kill(feeder);
		feeder = 0;
	}
	if (s) { mv_snd_drop(s); mv_snd_close(s); s = 0; }
	if (kind == P_MID) midi_quiet();
	if (W.fd >= 0) { mv_close(W.fd); W.fd = -1; }
	free(mod); mod = 0;
	free(ev); ev = 0; nev = 0;
	kind = P_NONE;
}
static int ends(const char *p, const char *x)
{
	size_t a = strlen(p), b = strlen(x);
	if (a < b) return 0;
	for (size_t i = 0; i < b; i++) {
		char c = p[a - b + i];
		if ((c >= 'A' && c <= 'Z' ? c + 32 : c) != x[i]) return 0;
	}
	return 1;
}
int msb_play(const char *path)
{
	msb_play_stop();
	uint32_t rate = 0, ch = 2, fmt = MV_SND_S16;
	int e;
	if (ends(path, ".wav")) { kind = P_WAV; e = wav_open(path, &rate, &ch, &fmt); }
	else if (ends(path, ".mod")) { kind = P_MOD; e = mod_open(path, &rate); }
	else if (ends(path, ".mid") || ends(path, ".midi")) { kind = P_MID; e = mid_open(path); }
	else return MS_EFILE;
	if (!e && kind != P_MID) {
		struct mv_stream_new n = { sizeof n, rate, ch, fmt, rate / 2, 0 };   /* 0.5 s, as play */
		if (!(s = mv_snd_open(&n))) e = MS_ENOMEM;
	}
	if (e) { msb_play_stop(); return e; }
	t0 = mv_time_us();
	quit = 0;
	struct mv_spawn sp = { sizeof sp, feeder_main, 0, 4096, MV_PRI_AUDIO - 2, { 0 }, "BASIC play" };
	mv_tid_t f = mv_task_spawn(&sp);
	if (f <= 0) { msb_play_stop(); return MS_ENOMEM; }
	feeder = f;
	return 0;
}
