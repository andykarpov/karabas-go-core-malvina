/* Malvina OS: /disk/Programs/Play.mvx, «Проигрыватель» (О7.4; the sketch o7-media.png A..C). One window, not resized
 * by the user; what is in it depends on the file:
 * - WAV (PCM 8 / 16 bit, mono / stereo, 8..48 kHz): read from the file into a stream of its own format (snd: the
 *   RTL voice converts to 48 kHz), the samples' bytes turned to the CPU's order;
 * - MOD (4..8 channels; micromod, third_party/micromod-20260303): mixed here at 24 kHz (up to 4 channels) or 16 kHz
 *   (more; the user, О7.4), 1024 frames at a time, into a stereo stream; the channels' levels, the pattern and row;
 * - MIDI file (SMF 0 / 1, ticks per quarter): read whole into its events in time, sent by mv_midi_write when due
 *   to the board's synthesizer (SAM2695); SysEx skipped; the activity of the 16 channels.
 * The position slider (dragged: the place when let go), ← → ±5 s (the menu's), Space: pause; ⏮ ⏭ the neighbours in
 * the folder (by name, as Files); the volume: the stream's (mv_snd_volume), MIDI: the notes' velocity.
 * argv[1] / MV_EV_OPEN / a dropped path: the file. PLAY_STATS=<file>: the measurements of Б2.1 (see stats_tick). The texts: English, the catalog "play" (ru: apps/play/ru.cat). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <strings.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "snd.h"
#include "locale.h"
#include "l10n.h"
#include "picons.h"
#include "micromod.h"

long micromod_get_channel_level(long chan_idx);    /* karabas: third_party/micromod-20260303/micromod.c's end */
void micromod_get_row(long *pos, long *row_idx);
long micromod_get_song_length(void);

static mv_catalog_t *l10n_cat;

#define CW 418                          /* the content (o7-media.png A..C): 418 wide; a WAV 170 high, MOD / MIDI 242 */
#define CH_WAV 170
#define CH_BIG 242
#define C_PAGE 0xFFF7F7F7u
#define C_TEXT 0xFF1E2228u
#define C_DIM 0xFF606874u
#define C_METER 0xFF282C34u
#define C_GREEN 0xFF5AC86Eu
#define C_YELLOW 0xFFF0C846u
#define C_RED 0xFFE65A46u
#define NAMES_MAX 1000
#define STEP_MS 5000
#define E_UNSUP (-1000)                 /* the player's own: a kind of the format not played (24 bit, SMPTE time, ...) */

static mv_win_t *w;
static mv_ui_t *u;
static mv_font_t *b13, *r13, *r12, *r11;
static int32_t wh = CH_WAV;             /* the content's height now */
static uint32_t vol = 192;              /* the window's volume 0..256 */

/* ---------------------------------------------------------------- the folder (View's: Files' order) */
#define LOWER(c) ((c) >= 'A' && (c) <= 'Z' ? (c) + 32 : (c))
static uint32_t cp_next(const char **s)
{
	const uint8_t *p = (const uint8_t *)*s;
	uint32_t c = *p++;
	if (c >= 0xC0 && (*p & 0xC0) == 0x80) {
		if (c < 0xE0) c = (c & 0x1F) << 6 | (*p++ & 0x3F);
		else if (c < 0xF0 && (p[1] & 0xC0) == 0x80) { c = (c & 0x0F) << 12 | (p[0] & 0x3F) << 6 | (p[1] & 0x3F); p += 2; }
	}
	*s = (const char *)p;
	c = LOWER(c);
	if (c >= 0x410 && c <= 0x42F) c += 0x20;
	else if (c >= 0x400 && c <= 0x40F) c += 0x50;
	if (c == 0x451) c = 0x435 * 2 + 1;
	else if (c >= 0x436 && c < 0x450) c = c * 2 + 2;
	else if (c >= 0x430 && c <= 0x435) c = c * 2;
	return c;
}
static int name_cmp(const char *a, const char *b)
{
	while (*a && *b) {
		uint32_t x = (uint8_t)*a, y = (uint8_t)*b;
		if (x < 0x80 && y < 0x80) {
			x = LOWER(x); y = LOWER(y);
			if (x != y) return x < y ? -1 : 1;
			a++; b++;
			continue;
		}
		x = cp_next(&a); y = cp_next(&b);
		if (x != y) return x < y ? -1 : 1;
	}
	return *a ? 1 : *b ? -1 : 0;
}
static int by_name(const void *a, const void *b) { return name_cmp(*(char *const *)a, *(char *const *)b); }

static char dir[256];
static char *names[NAMES_MAX];
static int32_t nn, cur = -1;

enum { K_NONE, K_WAV, K_MOD, K_MID };
static int kind_of(const char *n)
{
	const char *e = strrchr(n, '.');
	if (!e) return K_NONE;
	if (!strcasecmp(e, ".wav")) return K_WAV;
	if (!strcasecmp(e, ".mod")) return K_MOD;
	if (!strcasecmp(e, ".mid") || !strcasecmp(e, ".midi")) return K_MID;
	return K_NONE;
}
static void list_free(void)
{
	for (int32_t k = 0; k < nn; k++) free(names[k]);
	nn = 0; cur = -1;
}
static void list_read(const char *path)  /* the folder's sound files (not the hidden ones) by name; cur = path's */
{
	list_free();
	const char *sl = strrchr(path, '/');
	const char *base = sl ? sl + 1 : path;
	size_t dl = sl ? (size_t)(sl - path) : 0;
	if (dl >= sizeof dir) dl = sizeof dir - 1;
	memcpy(dir, path, dl);
	dir[dl] = 0;
	int32_t d = mv_opendir(dl ? dir : "/");
	struct mv_dirent de = { .size = sizeof de };
	int found = 0;
	while (d >= 0 && nn < NAMES_MAX && mv_readdir(d, &de) == 0) {
		if ((de.mode & MV_S_IFMT) == MV_S_IFDIR || kind_of(de.name) == K_NONE) continue;
		int self = !strcmp(de.name, base);
		if (de.name[0] == '.' && !self) continue;
		if (!(names[nn] = strdup(de.name))) break;
		found |= self;
		nn++;
	}
	if (d >= 0) mv_close(d);
	if (!found && nn < NAMES_MAX && (names[nn] = strdup(base))) nn++;
	qsort(names, (size_t)nn, sizeof names[0], by_name);
	for (int32_t k = 0; k < nn; k++) if (!strcmp(names[k], base)) cur = k;
}

/* ---------------------------------------------------------------- the file playing */
enum { ST_STOP, ST_PLAY, ST_PAUSE };
static int kind, st;
static mv_err_t err;                    /* the file not played: why */
static char name[128], info[160];
static uint32_t dur_ms;
static long shown_row[2] = { -1, -1 };   /* the MOD's line drawn: pattern, row */
static mv_stream_t *s;                  /* WAV, MOD */
static uint32_t rate;                   /* the stream's */
static uint64_t base, played0;          /* the position (frames) at the last seek; mv_snd_played then */

#define BUFN (rate / 2)                 /* the stream's buffer: 0.5 s (a full redraw on the 68000 must not starve it) */
static uint32_t frames_ms(uint64_t f) { return rate ? (uint32_t)(f * 1000 / rate) : 0; }

/* Б2.1: PLAY_STATS=<file> (the measurements, the emulator's and the board's): each second a line appended,
 * "STAT ms kind fills empty minq_ms maxgap_ms late_ms mix_max_us mix_avg_us lag_ms": the fills, how many found the
 * stream empty, its least queued, the longest time between two fills, the latest MIDI event, the MOD's mixing of
 * 1024 frames (the longest, the mean), and how much less was played than the time that went (the voice starved:
 * the music slower). Also from inside a long fill (a MOD the CPU cannot mix fast enough never leaves it). */
static const char *stats_file;
static struct { uint64_t t, last; uint32_t fills, empty, minq, gap, late, mix_max, mix_sum, mixes; } S_;
static uint64_t S_played;               /* mv_snd_played at the last line */
static void stats_reset(uint64_t now) { memset(&S_, 0, sizeof S_); S_.t = S_.last = now; S_.minq = 0xFFFFFFFFu; }
static void stats_tick(int kind_, uint64_t now)
{
	if (!stats_file || now - S_.t < 1000000) return;
	char b[160];
	long lag = 0;
	if (s) {                                /* WAV, MOD: the time that went less what was played */
		uint64_t pl = mv_snd_played(s);
		long went = (long)((now - S_.t) / 1000), got = (long)frames_ms(pl - S_played);
		lag = S_played ? went - got : 0;
		S_played = pl;
	}
	int n = snprintf(b, sizeof b, "STAT %lu %d %lu %lu %ld %lu %lu %lu %lu %ld\n", (unsigned long)(now / 1000), kind_,
	                 (unsigned long)S_.fills, (unsigned long)S_.empty, S_.minq == 0xFFFFFFFFu ? -1L : (long)frames_ms(S_.minq),
	                 (unsigned long)(S_.gap / 1000), (unsigned long)(S_.late / 1000), (unsigned long)S_.mix_max,
	                 (unsigned long)(S_.mixes ? S_.mix_sum / S_.mixes : 0), lag);
	int32_t f = mv_open(stats_file, MV_O_WRONLY | MV_O_CREAT | MV_O_APPEND, 0644);
	if (f >= 0) { mv_write(f, b, (uint32_t)n); mv_close(f); }
	uint64_t last = S_.last;
	stats_reset(mv_time_us());
	S_.last = last;
}
static void stats_queued(uint32_t q) { if (q < S_.minq) S_.minq = q; if (!q) S_.empty++; }

/* WAV */
static struct { int32_t fd; uint32_t off, len, done, bpf, bits; } W = { -1, 0, 0, 0, 0, 0 };
static uint8_t wbuf[8192];

static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }
static mv_err_t wav_open(const char *path, uint32_t *ch, uint32_t *fmt)
{
	uint8_t h[40];
	W.fd = mv_open(path, MV_O_RDONLY, 0);
	if (W.fd < 0) return MV_EIO;
	if (mv_read(W.fd, h, 12) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return MV_EINVAL;
	uint32_t at = 12, got_fmt = 0;
	for (;;) {                              /* the chunks: "fmt " first, then "data" */
		if (mv_read(W.fd, h, 8) != 8) return MV_EINVAL;
		uint32_t n = le32(h + 4);
		at += 8;
		if (!memcmp(h, "fmt ", 4)) {
			if (n & 1) return MV_EINVAL;
			if (n < 16 || n > sizeof h || mv_read(W.fd, h, n) != (int32_t)n) return MV_EINVAL;
			uint32_t tag = le16(h), c = le16(h + 2), r = le32(h + 4), b = le16(h + 14);
			if (tag == 0xFFFE && n >= 26) tag = le16(h + 24);   /* WAVE_FORMAT_EXTENSIBLE: its sub format */
			if (tag != 1 || (c != 1 && c != 2) || (b != 8 && b != 16) || r < 8000 || r > 48000) return E_UNSUP;
			*ch = c; rate = r; W.bits = b; W.bpf = c * b / 8;
			*fmt = b == 16 ? MV_SND_S16 : MV_SND_U8;
			got_fmt = 1;
		} else if (!memcmp(h, "data", 4)) {
			if (!got_fmt) return MV_EINVAL;
			W.off = at; W.len = n / W.bpf * W.bpf;
			int64_t sz = 0;
			if (mv_seek(W.fd, 0, MV_SEEK_END, &sz) == 0 && (uint64_t)sz < (uint64_t)at + W.len)
				W.len = sz > at ? ((uint32_t)sz - at) / W.bpf * W.bpf : 0;   /* cut short */
			mv_seek(W.fd, at, MV_SEEK_SET, 0);
			return 0;
		} else if (mv_seek(W.fd, (int64_t)at + n + (n & 1), MV_SEEK_SET, 0) < 0) return MV_EINVAL;
		at += n + (n & 1);
	}
}
static void wav_fill(void)
{
	if (stats_file && W.done < W.len) { int32_t sp = mv_snd_space(s); stats_queued(sp >= 0 && (uint32_t)sp < BUFN ? BUFN - (uint32_t)sp : 0); }
	while (W.done < W.len) {
		int32_t sp = mv_snd_space(s);
		if (sp < 256) return;
		uint32_t n = (uint32_t)sp * W.bpf, left = W.len - W.done;
		if (n > sizeof wbuf) n = sizeof wbuf / W.bpf * W.bpf;
		if (n > left) n = left;
		int32_t r = mv_read(W.fd, wbuf, n);
		if (r <= 0) { W.len = W.done; return; }
		r = r / (int32_t)W.bpf * (int32_t)W.bpf;
		if (W.bits == 16) for (int32_t k = 0; k < r; k += 2) { uint8_t t = wbuf[k]; wbuf[k] = wbuf[k + 1]; wbuf[k + 1] = t; }
		mv_snd_write(s, wbuf, (uint32_t)r / W.bpf, 0);
		W.done += (uint32_t)r;
	}
}

/* MOD */
static signed char *mod;
static long mod_ch;
static uint64_t mixed, mod_len;         /* frames mixed; the song's */
static short mbuf[1024 * 2];
#define SNAPS 16
static struct snap { uint64_t at; long pos, row; uint8_t lv[8]; } snap[SNAPS];   /* what was mixed up to at */
static int nsnap;
static void mod_fill(void)
{
	if (stats_file && mixed < mod_len) { int32_t sp = mv_snd_space(s); stats_queued(sp >= 0 && (uint32_t)sp < BUFN ? BUFN - (uint32_t)sp : 0); }
	while (mixed < mod_len && mv_snd_space(s) >= 1024) {
		memset(mbuf, 0, sizeof mbuf);
		uint64_t m0 = stats_file ? mv_time_us() : 0;
		micromod_get_audio(mbuf, 1024);
		if (stats_file) { uint32_t d = (uint32_t)(mv_time_us() - m0); if (d > S_.mix_max) S_.mix_max = d; S_.mix_sum += d; S_.mixes++; stats_tick(kind, mv_time_us()); }
		mv_snd_write(s, mbuf, 1024, 0);
		mixed += 1024;
		struct snap *p = &snap[nsnap++ % SNAPS];
		p->at = mixed;
		micromod_get_row(&p->pos, &p->row);
		for (int k = 0; k < 8; k++) p->lv[k] = (uint8_t)micromod_get_channel_level(k);
	}
}
static const struct snap *mod_now(uint64_t f)   /* the snapshot of what is heard at frame f */
{
	const struct snap *best = 0;
	for (int k = 0; k < SNAPS && k < nsnap; k++) {
		const struct snap *p = &snap[k];
		if (p->at >= f && p->at <= f + 1024 && (!best || p->at < best->at)) best = p;
	}
	return best;
}

/* MIDI */
struct mev { uint32_t t, i; uint8_t n, b[3]; };   /* t: the tick, then µs; n 0: a tempo (b: µs a quarter) */
static struct mev *ev;
static uint32_t nev, at_ev, midi_ch;    /* events; the next to send; the channels with notes (a mask) */
static uint64_t t0;                     /* mv_time_us when the position was 0 (playing) */
static uint32_t pos_paused;             /* the position (ms) while not playing */
static uint8_t lvl[16];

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
/* the tracks' events in time order: count == 0 counts them (nev), else fills ev; the title from the first name */
static mv_err_t mid_parse(const uint8_t *f, uint32_t sz, int fill, uint32_t *division)
{
	if (sz < 14 || memcmp(f, "MThd", 4) || f[4] || f[5] || f[6] || f[7] < 6) return MV_EINVAL;
	uint32_t fmt = (uint32_t)f[8] << 8 | f[9], ntr = (uint32_t)f[10] << 8 | f[11], div = (uint32_t)f[12] << 8 | f[13];
	if (fmt > 1 || !ntr || !div || (div & 0x8000)) return E_UNSUP;   /* SMF 0 / 1, ticks a quarter */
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
			if (c == 0xFF) {                /* a meta event */
				if (p + 2 > end) break;
				uint32_t type = f[p + 1], n;
				p += 2;
				if (!vlq(f, end, &p, &n) || n > end - p) break;
				if (type == 0x2F) break;
				if (type == 0x51 && n == 3) {
					if (fill) ev[k] = (struct mev){ tick, k, 0, { f[p], f[p + 1], f[p + 2] } };
					k++;
				}
				if (type == 0x03 && tr == 0 && fill && !name[0] && n > 0 && n < sizeof name) {
					int ok = 1;             /* printable ASCII only (an 8-bit code page is not known): else the file's name */
					for (uint32_t j = 0; j < n; j++) if (f[p + j] < 0x20 || f[p + j] > 0x7E) ok = 0;
					if (ok) { memcpy(name, f + p, n); name[n] = 0; }
				}
				p += n;
				rs = 0;
				continue;
			}
			if (c == 0xF0 || c == 0xF7) {   /* SysEx: skipped */
				uint32_t n;
				p++;
				if (!vlq(f, end, &p, &n) || n > end - p) break;
				p += n;
				rs = 0;
				continue;
			}
			if (c & 0x80) { rs = c; p++; }
			else if (!rs) break;            /* data without a status */
			if (rs >= 0xF0) break;
			uint32_t hi = rs & 0xF0, nd = hi == 0xC0 || hi == 0xD0 ? 1 : 2;
			if (p + nd > end) break;
			if (fill) ev[k] = (struct mev){ tick, k, (uint8_t)(1 + nd), { (uint8_t)rs, f[p], nd > 1 ? f[p + 1] : 0 } };
			k++;
			p += nd;
		}
	}
	if (!fill) nev = k;
	return k ? 0 : MV_EINVAL;
}
static mv_err_t mid_open(const char *path)
{
	struct mv_stat sb = { .size = sizeof sb };
	if (mv_stat(path, &sb) < 0) return MV_EIO;
	if (sb.bytes > 1024 * 1024) return MV_ENOMEM;
	uint32_t sz = (uint32_t)sb.bytes, div = 0;
	uint8_t *f = malloc(sz ? sz : 1);
	if (!f) return MV_ENOMEM;
	int32_t fd = mv_open(path, MV_O_RDONLY, 0), r = 0;
	for (uint32_t got = 0; fd >= 0 && got < sz; got += (uint32_t)r) if ((r = mv_read(fd, f + got, sz - got)) <= 0) { sz = got; break; }
	if (fd >= 0) mv_close(fd);
	if (fd < 0) { free(f); return MV_EIO; }
	mv_err_t e = mid_parse(f, sz, 0, &div);
	if (!e && !(ev = malloc(nev * sizeof *ev))) e = MV_ENOMEM;
	if (!e) e = mid_parse(f, sz, 1, &div);
	free(f);
	if (e) return e;
	qsort(ev, nev, sizeof *ev, ev_cmp);
	uint64_t us = 0;                        /* the ticks to µs by the tempos */
	uint32_t last = 0, tempo = 500000;
	midi_ch = 0;
	for (uint32_t k = 0; k < nev; k++) {
		us += (uint64_t)(ev[k].t - last) * tempo / div;
		last = ev[k].t;
		ev[k].t = (uint32_t)us;
		if (!ev[k].n) tempo = (uint32_t)ev[k].b[0] << 16 | (uint32_t)ev[k].b[1] << 8 | ev[k].b[2];
		else if ((ev[k].b[0] & 0xF0) == 0x90 && ev[k].b[2]) midi_ch |= 1u << (ev[k].b[0] & 15);
	}
	dur_ms = nev ? ev[nev - 1].t / 1000 : 0;
	return 0;
}
static void midi_quiet(void)            /* all notes off, the sustain let go: on the 16 channels */
{
	uint8_t m[16 * 6];
	for (int c = 0; c < 16; c++) {
		uint8_t *p = m + c * 6;
		p[0] = (uint8_t)(0xB0 | c); p[1] = 0x40; p[2] = 0; p[3] = (uint8_t)(0xB0 | c); p[4] = 0x7B; p[5] = 0;
	}
	mv_midi_write(m, sizeof m);
	memset(lvl, 0, sizeof lvl);
}
static void midi_send(const struct mev *e)
{
	uint8_t m[3];
	memcpy(m, e->b, 3);
	if ((m[0] & 0xF0) == 0x90 && m[2]) {    /* the window's volume: the velocity */
		uint32_t v = m[2] * vol / 256;
		lvl[m[0] & 15] = m[2] > lvl[m[0] & 15] ? m[2] : lvl[m[0] & 15];
		m[2] = (uint8_t)(v ? v : vol ? 1 : 0);
	}
	mv_midi_write(m, e->n);
}
static void midi_state(uint32_t upto)   /* the programs, controllers, bends of events before upto (a seek) */
{
	static uint8_t prog[16], bend[16][2], cc[16][128];
	static uint8_t has[16][128 + 2];        /* 128: a program, 129: a bend */
	memset(has, 0, sizeof has);
	for (uint32_t k = 0; k < upto; k++) {
		const uint8_t *b = ev[k].b;
		uint32_t c = b[0] & 15, hi = b[0] & 0xF0;
		if (!ev[k].n) continue;
		if (hi == 0xC0) { prog[c] = b[1]; has[c][128] = 1; }
		else if (hi == 0xE0) { bend[c][0] = b[1]; bend[c][1] = b[2]; has[c][129] = 1; }
		else if (hi == 0xB0 && b[1] < 120) { cc[c][b[1]] = b[2]; has[c][b[1]] = 1; }
	}
	for (uint32_t c = 0; c < 16; c++) {
		uint8_t m[3];
		if (has[c][128]) { m[0] = (uint8_t)(0xC0 | c); m[1] = prog[c]; mv_midi_write(m, 2); }
		for (uint32_t k = 0; k < 120; k++) if (has[c][k]) { m[0] = (uint8_t)(0xB0 | c); m[1] = (uint8_t)k; m[2] = cc[c][k]; mv_midi_write(m, 3); }
		if (has[c][129]) { m[0] = (uint8_t)(0xE0 | c); m[1] = bend[c][0]; m[2] = bend[c][1]; mv_midi_write(m, 3); }
	}
}
static uint32_t midi_pos(void) { return st == ST_PLAY ? (uint32_t)((mv_time_us() - t0) / 1000) : pos_paused; }
static void midi_run(void)              /* the events due now */
{
	uint64_t now = mv_time_us() - t0;
	while (at_ev < nev && ev[at_ev].t <= now) {
		if (stats_file && ev[at_ev].n && now - ev[at_ev].t > S_.late) S_.late = (uint32_t)(now - ev[at_ev].t);
		if (ev[at_ev].n) midi_send(&ev[at_ev]);
		at_ev++;
	}
}


static void mod_info(long pos, long row);
/* ---------------------------------------------------------------- the playing, common */
/* Б2.2: the stream filled and the MIDI events sent by a task of their own at MV_PRI_AUDIO - 2 (over wm and fs): the
 * window's loop at MV_PRI_NORMAL got ~10 % of the CPU while other programs started (wm 40-70 %), a MOD needs ~21 %:
 * the voice ran dry, the MOD slowed, the MIDI was late (the board 12-09, tests/b2load "apps"). The playing's state is
 * changed under L (nested: set_state -> seek); the drawing reads it without (a torn value only draws once wrong). */
static mv_sem_t *L;
static mv_tid_t feeder;
static uint32_t feed_mask;
static volatile int feed_quit;
static void lock(void) { if (L) mv_sem_obtain(L, MV_FOREVER); }
static void unlock(void) { if (L) mv_sem_release(L); }
static uint32_t pos_ms(void)
{
	if (kind == K_MID) return midi_pos();
	if (!s) return 0;
	uint64_t f = base + (mv_snd_played(s) - played0);
	uint32_t ms = frames_ms(f);
	return ms > dur_ms ? dur_ms : ms;
}
static void close_file(void)
{
	lock();
	if (s) { mv_snd_drop(s); mv_snd_close(s); s = 0; }
	if (W.fd >= 0) { mv_close(W.fd); W.fd = -1; }
	if (kind == K_MID && st == ST_PLAY) midi_quiet();
	free(mod); mod = 0; mod_ch = 0;
	shown_row[0] = -1;
	free(ev); ev = 0; nev = 0;
	kind = K_NONE; st = ST_STOP; err = 0; dur_ms = 0; rate = 0;
	name[0] = info[0] = 0;
	memset(lvl, 0, sizeof lvl);
	nsnap = 0;
	unlock();
}
static void seek_(uint32_t ms);
static void seek(uint32_t ms) { lock(); seek_(ms); unlock(); }
static void seek_(uint32_t ms)
{
	if (ms > dur_ms) ms = dur_ms;
	if (kind == K_MID) {
		if (st == ST_PLAY) midi_quiet();
		at_ev = 0;
		while (at_ev < nev && ev[at_ev].t < (uint64_t)ms * 1000) at_ev++;
		midi_state(at_ev);
		t0 = mv_time_us() - (uint64_t)ms * 1000;
		pos_paused = ms;
		return;
	}
	if (!s) return;
	uint64_t f = (uint64_t)ms * rate / 1000;
	if (kind == K_WAV) {
		W.done = (uint32_t)f * W.bpf;
		if (W.done > W.len) W.done = W.len;
		mv_seek(W.fd, W.off + W.done, MV_SEEK_SET, 0);
	} else {
		if (f < mixed) { micromod_set_position(0); mixed = 0; }
		while (mixed < f) {                     /* skipped, not mixed: micromod_get_audio(NULL) */
			uint64_t n = f - mixed > 65536 ? 65536 : f - mixed;
			micromod_get_audio(0, (long)n);
			mixed += n;
		}
		nsnap = 0;
	}
	mv_snd_drop(s);
	base = f;
	played0 = mv_snd_played(s);
}
static void feed(void)                  /* the feeder's (or, without it, the window's under L) */
{
	if (st != ST_PLAY) return;
	if (stats_file) {
		uint64_t now = mv_time_us();
		if (now - S_.last > S_.gap) S_.gap = (uint32_t)(now - S_.last);
		S_.last = now;
		S_.fills++;
		stats_tick(kind, now);
	}
	if (kind == K_WAV) wav_fill();
	else if (kind == K_MOD) mod_fill();
	else if (kind == K_MID) midi_run();
}
static void fill(void)                  /* the window's: the feeder woken at once (a start, a seek) */
{
	if (feeder) mv_signal(feeder, feed_mask);
	else { lock(); feed(); unlock(); }
}
static int32_t feeder_main(void *arg)
{
	(void)arg;
	int32_t bit = mv_signal_alloc();
	feed_mask = bit >= 0 ? 1u << bit : 0;
	while (!feed_quit) {
		lock();
		feed();
		uint32_t to = st == ST_PLAY ? 20000 : 200000;   /* a 1024 frames' chunk is 21-43 ms */
		if (st == ST_PLAY && kind == K_MID && at_ev < nev) {   /* till the next event */
			uint64_t now = mv_time_us() - t0, due = ev[at_ev].t;
			to = due <= now ? 0 : due - now < to ? (uint32_t)(due - now) : to;
		}
		unlock();
		if (to) mv_wait(feed_mask, to);
	}
	return 0;
}
static int at_end_(void);
static int at_end_(void)
{
	if (kind == K_MID) return at_ev >= nev && midi_pos() >= dur_ms;
	if (kind == K_WAV) return W.done >= W.len && s && mv_snd_space(s) >= (int32_t)BUFN - 1;
	if (kind == K_MOD) return mixed >= mod_len && s && mv_snd_space(s) >= (int32_t)BUFN - 1;
	return 0;
}
static void set_state_(int n);
static void set_state(int n) { lock(); set_state_(n); unlock(); }
static void set_state_(int n)
{
	if (kind == K_NONE || err) n = ST_STOP;
	if (kind == K_MID) {
		if (n == ST_PLAY && st != ST_PLAY) t0 = mv_time_us() - (uint64_t)pos_paused * 1000;
		if (n != ST_PLAY && st == ST_PLAY) { pos_paused = midi_pos(); midi_quiet(); }
	} else if (s) mv_snd_pause(s, n != ST_PLAY);
	st = n;
	if (n == ST_STOP && kind != K_NONE && !err) { seek(0); if (kind == K_MOD) mod_info(0, 0); }
	if (n == ST_PLAY) fill();
}

/* ---------------------------------------------------------------- the texts */
static void dec(char *b, uint32_t n, uint32_t v1000)   /* 44100 -> "44,1" (the language's separator) */
{
	uint32_t i = v1000 / 1000, f = v1000 % 1000;
	if (!f) { snprintf(b, n, "%lu", (unsigned long)i); return; }
	char fs[4];
	snprintf(fs, sizeof fs, "%03lu", (unsigned long)f);
	for (int k = 2; k > 0 && fs[k] == '0'; k--) fs[k] = 0;
	snprintf(b, n, "%lu%s%s", (unsigned long)i, T(26, "."), fs);
}
static void tstr(char *b, uint32_t n, uint32_t ms)
{
	uint32_t sec = ms / 1000;
	if (sec >= 3600) snprintf(b, n, "%lu:%02lu:%02lu", (unsigned long)(sec / 3600), (unsigned long)(sec / 60 % 60), (unsigned long)(sec % 60));
	else snprintf(b, n, "%lu:%02lu", (unsigned long)(sec / 60), (unsigned long)(sec % 60));
}
static uint32_t popcount(uint32_t v) { uint32_t n = 0; for (; v; v &= v - 1) n++; return n; }
static void mod_info(long pos, long row)
{
	char a[80];
	snprintf(a, sizeof a, T(18, "pattern %ld of %ld, row %ld"), pos + 1, micromod_get_song_length(), row);
	snprintf(info, sizeof info, "MOD · %ld %s · %s", mod_ch, P(11, (int32_t)mod_ch, "channel", "channels"), a);
}
static const char *err_text(mv_err_t e)
{
	if (e == MV_EBUSY) return T(24, "The sound is busy: two programs play already");
	if (e == MV_ENOMEM) return T(23, "Not enough memory");
	if (e == E_UNSUP) return T(22, "This kind of the format is not played");
	if (e == MV_EIO) return T(21, "The file cannot be read");
	return T(25, "Not a sound file");
}

/* ---------------------------------------------------------------- the window */
enum { B_PREV = 1, B_PLAY, B_STOP, B_NEXT, S_POS, S_VOL };
static int seek_pending, mdown;         /* the position slider moved: the place when let go / still; the button held */
static uint64_t seek_at;
static int32_t seek_to;
static uint32_t shown_pos = ~0u;
static int32_t shown_sv = -1;          /* the position slider's value set */

static void rect(int32_t x, int32_t y, int32_t ww, int32_t hh, mv_color_t c)
{
	mv_surface_t *sf = mv_win_surface(w);
	if (sf && ww > 0 && hh > 0) mv_fill(sf, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh }, c);
}
static void put_icon(const uint16_t *px, int32_t x, int32_t y, int32_t n)
{
	mv_surface_t *sf = mv_win_surface(w), *ic = mv_surface_new((uint32_t)n, (uint32_t)n, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	if (sf && ic) { mv_put(ic, 0, 0, px, (uint32_t)n, (uint32_t)n, (uint32_t)n * 2, MV_FMT_ARGB4444); mv_blend(sf, x, y, ic, 0); }
	if (ic) mv_surface_free(ic);
}
static void text(mv_font_t *f, int32_t x, int32_t y, const char *t, mv_color_t c)
{
	mv_surface_t *sf = mv_win_surface(w);
	if (sf && f && t) mv_text(sf, f, x, y, t, -1, c);
}
static int32_t twidth(mv_font_t *f, const char *t) { return f && t ? mv_text_width(f, t, -1) : 0; }
static void cut_str(mv_font_t *f, const char *t, int32_t maxw, char *b, size_t n)   /* "…" when longer */
{
	snprintf(b, n, "%s", t);
	if (twidth(f, b) > maxw) {
		int32_t k = (int32_t)strlen(b);
		while (k > 0 && (b[k] = 0, twidth(f, b) + twidth(f, "…") > maxw)) do k--; while (k > 0 && ((uint8_t)b[k] & 0xC0) == 0x80);
		snprintf(b + k, n - (size_t)k, "…");
	}
}
static void cut_text(mv_font_t *f, int32_t x, int32_t y, const char *t, int32_t maxw, mv_color_t c)
{
	char b[200];
	cut_str(f, t, maxw, b, sizeof b);
	text(f, x, y, b, c);
}
/* A line changed while playing: drawn in its own surface, then one copy (the window is shown as it is drawn: a fill
 * and then the text would flicker). tx: the text's x in the box, < 0: right-aligned that far from its right. */
static mv_surface_t *box;
static void boxed(int32_t x, int32_t y, int32_t bw, int32_t bh, mv_font_t *f, int32_t tx, int32_t base, const char *t, mv_color_t c)
{
	mv_surface_t *sf = mv_win_surface(w);
	if (!box) box = mv_surface_new(CW, 20, MV_FMT_RGB565, 0);
	if (!sf || !box || !f || bw > CW || bh > 20) return;
	mv_fill(box, &(mv_rect_t){ 0, 0, (int16_t)bw, (int16_t)bh }, C_PAGE);
	mv_text(box, f, tx >= 0 ? tx : bw + tx - twidth(f, t), base, t, -1, c);
	mv_copy(sf, x, y, box, &(mv_rect_t){ 0, 0, (int16_t)bw, (int16_t)bh });
}
static int32_t yy(void) { return wh - 90; }  /* the time line's top (the sketch: 80 of a WAV's 170) */

/* o7-media.png B, C: green, the top yellow / red, every third row a gap; the off segments dimmed to 20 % (o7-meters.png
 * А, user 2026-12-09: as LEDs). The column drawn once, lit over dim (lit, its own surface, 2 MH rows): a bar is then
 * two copies, and only when its height changed (a fill a row: too slow a tick) */
#define MY 80
#define MH 46
static mv_surface_t *lit;
static int32_t lit_w;
static mv_color_t dim20(mv_color_t c)   /* 20 % of c over C_METER */
{
	uint32_t r = 0;
	for (int sh = 0; sh < 24; sh += 8) {
		uint32_t a = C_METER >> sh & 0xFF, b = c >> sh & 0xFF;
		r |= (a + (b - a) * 20 / 100) << sh;    /* b >= a: the colours lighter than the ground */
	}
	return 0xFF000000u | r;
}
static uint8_t shown_v[16];             /* the bars' heights drawn (0xFF: none yet) */
static int meters_n(void) { return kind == K_MOD ? (int)mod_ch : kind == K_MID ? 16 : 0; }
static int32_t meter_w(void) { int n = meters_n(); return kind == K_MOD ? (CW - 36 - 8 * (n - 1)) / n : 18; }
static void meter_bar(int k, uint32_t v)
{
	mv_surface_t *sf = mv_win_surface(w);
	int32_t bw = meter_w(), x = 18 + k * (bw + (kind == K_MOD ? 8 : 6)), f = (int32_t)(MH * v / 100);
	if (!sf || shown_v[k] == f) return;
	shown_v[k] = (uint8_t)f;
	if (!lit || lit_w != bw) {
		if (lit) mv_surface_free(lit);
		lit_w = bw;
		if ((lit = mv_surface_new((uint32_t)bw, 2 * MH, MV_FMT_RGB565, 0))) {
			mv_fill(lit, 0, C_METER);
			for (int32_t j = 0; j < MH; j++) {
				if (j % 3 == 2) continue;
				mv_color_t c = j < MH * 7 / 10 ? C_GREEN : j < MH * 88 / 100 ? C_YELLOW : C_RED;
				mv_fill(lit, &(mv_rect_t){ 1, (int16_t)(MH - 1 - j), (int16_t)(bw - 2), 1 }, c);
				mv_fill(lit, &(mv_rect_t){ 1, (int16_t)(2 * MH - 1 - j), (int16_t)(bw - 2), 1 }, dim20(c));
			}
		}
	}
	if (f < MH && lit) mv_copy(sf, x, MY, lit, &(mv_rect_t){ 0, MH, (int16_t)bw, (int16_t)(MH - f) });   /* off: dimmed */
	if (f > 0 && lit) mv_copy(sf, x, MY + MH - f, lit, &(mv_rect_t){ 0, (int16_t)(MH - f), (int16_t)bw, (int16_t)f });
}
static void draw_meters(int all)        /* all: the labels too, every bar drawn again */
{
	int n = meters_n();
	if (n <= 0) return;                     /* a WAV; a MOD loading or not played: none */
	int32_t bw = meter_w(), gap = kind == K_MOD ? 8 : 6;
	const struct snap *sn = kind == K_MOD && s ? mod_now(base + (mv_snd_played(s) - played0)) : 0;
	if (all) {
		rect(18, MY, CW - 36, MH + 16, C_PAGE);
		memset(shown_v, 0xFF, sizeof shown_v);
	}
	for (int k = 0; k < n; k++) {
		uint32_t v = kind == K_MOD ? (sn && st == ST_PLAY ? sn->lv[k] * 100u / 64 : 0) : lvl[k] * 100u / 127;
		meter_bar(k, v > 100 ? 100 : v);
		if (all) {
			char l[4];
			int32_t x = 18 + k * (bw + gap);
			snprintf(l, sizeof l, "%d", k + 1);
			text(r11, x + (bw - twidth(r11, l)) / 2, MY + MH + 13, l, C_DIM);
		}
	}
}
static void draw_times(void)
{
	char a[16], b[16];
	uint32_t p = pos_ms();
	int32_t sv = (int32_t)(dur_ms ? (uint64_t)p * 1000 / dur_ms : 0);
	if (!seek_pending && sv != shown_sv) mv_ui_set(u, S_POS, sv);
	shown_sv = sv;
	if (p / 1000 == shown_pos) return;      /* the times as they are */
	tstr(a, sizeof a, p);
	tstr(b, sizeof b, dur_ms);
	int32_t y = yy();
	boxed(0, y, 45, 18, r12, 16, 13, a, C_DIM);
	boxed(CW - 45, y, 45, 18, r12, -16, 13, b, C_DIM);
	shown_pos = p / 1000;
}
static void draw_top(void)              /* the icon, the name, the line under it */
{
	rect(0, 0, CW, 76, C_PAGE);
	if (kind != K_NONE) put_icon(kind == K_WAV ? picon48_wav : kind == K_MOD ? picon48_mod : picon48_mid, 16, 14, 48);
	cut_text(b13, 78, 32, name, CW - 78 - 16, C_TEXT);
	cut_text(r13, 78, 52, err ? err_text(err) : info, CW - 78 - 16, C_DIM);
}
static void redraw(void)
{
	mv_ui_draw(u);                          /* the page and the elements first: the player's drawing over it */
	draw_top();
	draw_meters(1);
	put_icon(vol ? pglyph_spk : pglyph_spk0, CW - 143, wh - 46, 16);   /* o7-media.png: 140 in (3 more: clear of the slider's halo) */
	shown_pos = ~0u; shown_sv = -1;
	draw_times();
	mv_win_update(w, 0);
}
static void buttons(void)
{
	mv_ui_set(u, B_PLAY, st == ST_PLAY ? MV_UI_MARK_PAUSE : MV_UI_MARK_PLAY);
	mv_ui_enable(u, B_PREV, cur > 0);
	mv_ui_enable(u, B_NEXT, cur >= 0 && cur < nn - 1);
	int ok = kind != K_NONE && !err;
	mv_ui_enable(u, B_PLAY, ok);
	mv_ui_enable(u, B_STOP, ok);
	mv_ui_enable(u, S_POS, ok && dur_ms > 0);
}
static void title(void)
{
	char t[300];
	if (cur >= 0) snprintf(t, sizeof t, "%s — %s", T(0, "Player"), names[cur]);
	else snprintf(t, sizeof t, "%s", T(0, "Player"));
	mv_win_title(w, t);
}
static void tick(void)                  /* while playing: the times, the meters, the MOD's row; the end */
{
	if (kind == K_MID) for (int k = 0; k < 16; k++) lvl[k] = (uint8_t)(lvl[k] * 3 / 4);
	if (kind == K_MOD && s) {
		const struct snap *sn = mod_now(base + (mv_snd_played(s) - played0));
		if (sn && (sn->pos != shown_row[0] || sn->row != shown_row[1])) {   /* the line only when the row changed */
			shown_row[0] = sn->pos; shown_row[1] = sn->row;
			mod_info(sn->pos, sn->row);
			char l[200];
			cut_str(r13, info, CW - 78 - 16, l, sizeof l);
			boxed(78, 38, CW - 78, 20, r13, 0, 14, l, C_DIM);
		}
	}
	draw_meters(0);
	draw_times();
	mv_win_update(w, 0);
	/* Б2.3: read without L - taken here at every tick, a task above the window (a busy server) preempting it inside
	 * would keep the feeder out as long (mv_sem has no priority inheritance). It only reads: s is closed by this task
	 * alone, the counters a long each (mixed < 2^32) */
	if (at_end_()) { set_state(ST_STOP); buttons(); redraw(); }
}

static mv_err_t open_kind(const char *path, int k)
{
	char a[16];
	if (k == K_WAV) {
		uint32_t ch = 0, fmt = 0;
		mv_err_t e = wav_open(path, &ch, &fmt);
		if (e) return e;
		struct mv_stream_new n = { sizeof n, rate, ch, fmt, BUFN, 0 };
		if (!(s = mv_snd_open(&n))) return -*__mv_errno();
		dur_ms = frames_ms(W.len / W.bpf);
		dec(a, sizeof a, rate);
		snprintf(info, sizeof info, "WAV · %s %s · %s · %lu %s", a, T(17, "kHz"), ch == 2 ? T(14, "stereo") : T(15, "mono"),
		         (unsigned long)W.bits, T(16, "bit"));
		return 0;
	}
	if (k == K_MOD) {
		struct mv_stat sb = { .size = sizeof sb };
		if (mv_stat(path, &sb) < 0 || sb.bytes < 1084) return sb.bytes < 1084 ? MV_EINVAL : MV_EIO;
		if (sb.bytes > 4 * 1024 * 1024) return MV_ENOMEM;
		uint32_t sz = (uint32_t)sb.bytes;
		int32_t fd = mv_open(path, MV_O_RDONLY, 0), r = 0;
		signed char hdr[1084];
		if (fd < 0) return MV_EIO;
		if (mv_read(fd, hdr, sizeof hdr) != (int32_t)sizeof hdr) { mv_close(fd); return MV_EIO; }
		long len = micromod_calculate_mod_file_len(hdr);
		if (len < 0) { mv_close(fd); return MV_EINVAL; }
		uint32_t want = (uint32_t)len > sz ? (uint32_t)len : sz;   /* cut short: the rest silent */
		if (!(mod = calloc(1, want))) { mv_close(fd); return MV_ENOMEM; }
		memcpy(mod, hdr, sizeof hdr);
		for (uint32_t got = sizeof hdr; got < sz; got += (uint32_t)r) if ((r = mv_read(fd, mod + got, sz - got)) <= 0) break;
		mv_close(fd);
		if (r < 0) return MV_EIO;
		rate = 24000;
		if (micromod_initialise(mod, rate) != 0) return E_UNSUP;
		mod_ch = micromod_mute_channel(-1);
		if (mod_ch > 8) return E_UNSUP;
		if (mod_ch > 4) { rate = 16000; micromod_initialise(mod, rate); }   /* the user (О7.4): 5..8 channels at 16 kHz */
		mod_len = (uint64_t)micromod_calculate_song_duration();
		dur_ms = frames_ms(mod_len);
		mixed = 0; nsnap = 0;
		char sn[24];
		micromod_get_string(0, sn);
		int blank = 1;
		for (char *p = sn; *p; p++) if (*p != ' ') blank = 0;
		if (!blank) {                           /* the song's name, ASCII */
			for (char *p = sn; *p; p++) if ((uint8_t)*p < 0x20 || (uint8_t)*p > 0x7E) *p = ' ';
			snprintf(name, sizeof name, "%s", sn);
		}
		struct mv_stream_new n = { sizeof n, rate, 2, MV_SND_S16, BUFN, 0 };
		if (!(s = mv_snd_open(&n))) return -*__mv_errno();
		mod_info(0, 0);
		return 0;
	}
	if (k == K_MID) {
		name[0] = 0;                            /* the first track's name, else the file's */
		mv_err_t e = mid_open(path);
		if (!name[0]) snprintf(name, sizeof name, "%s", names[cur]);
		if (e) return e;
		uint32_t c = popcount(midi_ch);
		snprintf(info, sizeof info, "MIDI · %lu %s · %s", (unsigned long)c, P(11, (int32_t)c, "channel", "channels"),
		         T(19, "the board's synthesizer (SAM2695)"));
		at_ev = 0; pos_paused = 0;
		return 0;
	}
	return MV_EINVAL;
}
static void set_height(int32_t h)       /* the window's height for the file's kind (meters or not): the layout at once,
                                         * not when MV_EV_RESIZE comes (drawn with the old one, then twice again) */
{
	if (h == wh) return;
	mv_win_resize(w, CW, h);
	wh = h;
	struct mv_event r = { .size = sizeof r, .type = MV_EV_RESIZE, .win = w, .w = CW, .h = h };
	struct mv_ui_act a = { .size = sizeof a };
	mv_ui_event(u, &r, &a);
}
static void show(int32_t k)             /* the folder's file k: played from its start */
{
	close_file();
	cur = k >= 0 && k < nn ? k : -1;
	title();
	if (cur >= 0) {
		char path[300];
		snprintf(path, sizeof path, "%s/%s", dir, names[cur]);
		kind = kind_of(names[cur]);
		set_height(kind == K_WAV || kind == K_NONE ? CH_WAV : CH_BIG);
		snprintf(name, sizeof name, "%s", names[cur]);
		snprintf(info, sizeof info, "%s", T(20, "Loading…"));
		redraw();
		lock();
		err = open_kind(path, kind);
		if (err) set_height(CH_WAV);    /* not played: no meters */
		if (vol != 256 && s) mv_snd_volume(s, vol, vol);
		base = 0; played0 = s ? mv_snd_played(s) : 0;
		unlock();
	}
	seek_pending = 0;
	buttons();
	redraw();
	if (cur >= 0 && !err) { st = ST_STOP; set_state(ST_PLAY); buttons(); mv_win_update(w, 0); }   /* drawn first: the stream not starved by it */
}
static void open_path(const char *p)    /* a path from the shell may be relative: from the current folder (О7.5, the board) */
{
	char abs[300];
	if (p && p[0] && p[0] != '/' && getcwd(abs, sizeof abs)) {
		size_t n = strlen(abs);
		snprintf(abs + n, sizeof abs - n, "%s%s", n && abs[n - 1] == '/' ? "" : "/", p);
		p = abs;
	}
	if (!p || p[0] != '/') { redraw(); return; }   /* nothing to open: the window drawn all the same */
	list_read(p);
	show(cur);
}
static void step(int32_t d) { if (cur >= 0) { int32_t k = cur + d; if (k >= 0 && k < nn) show(k); } }
static void jump(int32_t d_ms)
{
	if (kind == K_NONE || err) return;
	int64_t p = (int64_t)pos_ms() + d_ms;
	seek(p < 0 ? 0 : (uint32_t)p);
	if (st == ST_PLAY) fill();
	shown_pos = ~0u; shown_sv = -1;
	draw_times();
	draw_meters(0);
	mv_win_update(w, 0);
}

/* ---------------------------------------------------------------- about */
static void about(void)
{
	struct mv_win_new n = { sizeof n, T(31, "About"), MV_WIN_CENTER, MV_WIN_CENTER, 318, 144, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&n);
	if (!d) return;
	mv_ui_t *du = mv_ui_new(d);
	mv_surface_t *ic = mv_surface_new(48, 48, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	int32_t ok = -1;
	if (du) {
		struct mv_ui_item it = { sizeof it, MV_UI_BUTTON, MV_UI_DEFAULT, 318 - 96, 144 - 40, 80, 0, 0, 0, 0, "OK", 0, 0, 0, 0, 0 };
		ok = mv_ui_add(du, &it);
		mv_ui_draw(du);
	}
	mv_surface_t *sf = mv_win_surface(d);
	if (sf) {
		if (ic) { mv_put(ic, 0, 0, picon48_wav, 48, 48, 96, MV_FMT_ARGB4444); mv_blend(sf, 16, 16, ic, 0); }
		mv_text(sf, b13, 80, 34, T(0, "Player"), -1, C_TEXT);
		mv_text(sf, r13, 80, 54, T(32, "WAV, MOD, MIDI files"), -1, C_DIM);
		mv_text(sf, r13, 80, 72, "Malvina, 2026 · micromod (c) M. Cameron", -1, C_DIM);
		mv_win_update(d, 0);
	}
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	for (;;) {
		int got = mv_event(&e, st == ST_PLAY ? 20000 : du ? mv_ui_timeout(du) : MV_FOREVER) == 1;
		if (got && e.win != d) {
			if (e.type == MV_EV_CLOSE && e.win == w) break;
			continue;
		}
		if (got && e.type == MV_EV_CLOSE) break;
		if (got && e.type == MV_EV_KEY_DOWN && (e.key == 0x29 || e.key == 0x28)) break;
		if (du && mv_ui_event(du, got ? &e : 0, &a) == 1 && a.id == ok && a.what == MV_UI_PRESS) break;
	}
	if (ic) mv_surface_free(ic);
	if (du) mv_ui_free(du);
	mv_win_close(d);
	redraw();
}

/* ---------------------------------------------------------------- the menu, the loop */
enum { M_PREV = 1001, M_NEXT, M_CLOSE, M_PAUSE, M_STOP, M_BACK, M_FWD, M_ABOUT };
static struct mv_menu_item menu[] = {   /* the texts at the start (the catalog's) */
	{ 0, 1, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_PREV, 0, 1, 0, 0x4B, 0, 0, 0 },          /* PgUp */
	{ 0, M_NEXT, 0, 1, 0, 0x4E, 0, 0, 0 },          /* PgDn */
	{ 0, 90, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_CLOSE, 0, 1, 0, 0x1A, MV_MOD_CTRL, 0, 0 },
	{ 0, 2, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_PAUSE, 0, 1, 0, 0x2C, 0, 0, 0 },         /* Space */
	{ 0, M_STOP, 0, 1, 0, 0, 0, 0, 0 },
	{ 0, 91, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_BACK, 0, 1, 0, 0x50, 0, 0, 0 },          /* Left */
	{ 0, M_FWD, 0, 1, 0, 0x4F, 0, 0, 0 },           /* Right */
	{ 0, 3, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_ABOUT, 0, 1, 0, 0, 0, 0, 0 },
};
#define NMENU (sizeof menu / sizeof menu[0])
static void toggle(void) { set_state(st == ST_PLAY ? ST_PAUSE : ST_PLAY); buttons(); draw_times(); mv_win_update(w, 0); }

int main(int argc, char **argv)
{
	l10n_cat = mv_cat_open("play");
	stats_file = mv_getenv("PLAY_STATS");  /* Б2.1 */
	stats_reset(mv_time_us());
	menu[0].text = T(1, "File");
	menu[1].text = T(2, "Previous");
	menu[2].text = T(3, "Next");
	menu[4].text = T(4, "Close");
	menu[5].text = T(5, "Playback");
	menu[6].text = T(6, "Pause / Play");
	menu[7].text = T(8, "Stop");
	menu[9].text = T(9, "Back 5 s");
	menu[10].text = T(10, "Forward 5 s");
	menu[11].text = T(30, "Help");
	menu[12].text = T(31, "About");
	int k0 = argc > 1 ? kind_of(argv[1]) : K_NONE;   /* opened at the file's height: not resized right after */
	wh = k0 == K_MOD || k0 == K_MID ? CH_BIG : CH_WAV;
	struct mv_win_new n = { sizeof n, T(0, "Player"), MV_WIN_CENTER, MV_WIN_CENTER, CW, wh, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	b13 = mv_font_open(0, 13, MV_FONT_BOLD);
	r13 = mv_font_open(0, 13, 0);
	r12 = mv_font_open(0, 12, 0);
	r11 = mv_font_open(0, 11, 0);
	if (!(w = mv_win_open(&n)) || !(u = mv_ui_new(w))) return 1;
	int32_t by = wh - 50;                   /* o7-media.png A: the buttons 40 under the time line */
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_BOTTOM, 16, (int16_t)by, 34, 0, 0, 0, 0, "", T(2, "Previous"), MV_UI_MARK_PREV, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_BOTTOM | MV_UI_DEFAULT, 56, (int16_t)by, 44, 0, 0, 0, 0, "", 0, MV_UI_MARK_PLAY, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_BOTTOM, 106, (int16_t)by, 34, 0, 0, 0, 0, "", T(8, "Stop"), MV_UI_MARK_STOP, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_BOTTOM, 146, (int16_t)by, 34, 0, 0, 0, 0, "", T(3, "Next"), MV_UI_MARK_NEXT, 0, 0, 0 },
		{ sizeof it[0], MV_UI_SLIDER, MV_UI_BOTTOM, 45, (int16_t)(wh - 90 - 1), CW - 90, 0, 0, 0, 0, "", 0, 0, 1000, 0, 0 },
		{ sizeof it[0], MV_UI_SLIDER, MV_UI_BOTTOM, CW - 125, (int16_t)(by + 3), 118, 0, 0, 0, 0, "", 0, (int32_t)vol, 256, 0, 0 },
	};
	for (int k = 0; k < 6; k++) if (mv_ui_add(u, &it[k]) != k + 1) return 1;
	mv_win_menu(w, menu, NMENU);
	mv_win_opens(w, 1);
	buttons();
	L = mv_sem_create();
	{
		struct mv_spawn sp = { sizeof sp, feeder_main, 0, 4096, MV_PRI_AUDIO - 2, { 0 }, "Play feeder" };
		mv_tid_t f = L ? mv_task_spawn(&sp) : -1;
		feeder = f > 0 ? f : 0;
	}
	if (argc > 1) open_path(argv[1]);
	else redraw();
	struct mv_event e = { .size = sizeof e };
	uint64_t last_tick = 0;
	for (;;) {
		uint32_t to = MV_FOREVER;
		if (st == ST_PLAY) to = 100000;      /* the times, the meters (the feeder fills) */
		if (seek_pending) to = to < 50000 ? to : 50000;
		uint32_t ut = mv_ui_timeout(u);
		if (ut < to) to = ut;
		int got = mv_event(&e, to) == 1;
		uint64_t now = mv_time_us();
		if (st == ST_PLAY && now - last_tick >= 100000) { last_tick = now; tick(); }
		struct mv_ui_act a = { .size = sizeof a };
		if (!got) {
			if (mv_ui_event(u, 0, &a) == 1) goto act;
			if (seek_pending && !mdown && now - seek_at >= 300000) goto do_seek;   /* by the keys */
			continue;
		}
		if (e.win != w) continue;
		switch (e.type) {
		case MV_EV_CLOSE: goto out;
		case MV_EV_OPEN: case MV_EV_DROP: open_path(e.text); continue;
		case MV_EV_MENU:
			switch (e.key) {
			case M_PREV: step(-1); break;
			case M_NEXT: step(1); break;
			case M_CLOSE: goto out;
			case M_PAUSE: toggle(); break;
			case M_STOP: set_state(ST_STOP); buttons(); redraw(); break;
			case M_BACK: jump(-STEP_MS); break;
			case M_FWD: jump(STEP_MS); break;
			case M_ABOUT: about(); break;
			}
			continue;
		case MV_EV_KEY_DOWN:
			if (e.key == 0x29 && !(e.mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI))) goto out;   /* Esc */
			break;
		case MV_EV_RESIZE:
			if (e.h == wh) continue;        /* ours (set_height): laid out and drawn already */
			wh = e.h;
			mv_ui_event(u, &e, &a);
			redraw();
			continue;
		case MV_EV_BUTTON_DOWN:
			mdown = 1;
			break;
		case MV_EV_BUTTON_UP:
			mdown = 0;
			if (mv_ui_event(u, &e, &a) == 1) goto act;
			if (seek_pending) goto do_seek;
			continue;
		}
		if (mv_ui_event(u, &e, &a) != 1) continue;
act:
		if (a.what == MV_UI_PRESS) {
			if (a.id == B_PREV) step(-1);
			else if (a.id == B_NEXT) step(1);
			else if (a.id == B_PLAY) toggle();
			else if (a.id == B_STOP) { set_state(ST_STOP); buttons(); redraw(); }
		} else if (a.what == MV_UI_CHANGE && a.id == S_VOL) {
			uint32_t was = vol;
			vol = (uint32_t)a.value;
			if (s) mv_snd_volume(s, vol, vol);
			if (!was != !vol) { rect(CW - 143, wh - 46, 16, 16, C_PAGE); put_icon(vol ? pglyph_spk : pglyph_spk0, CW - 143, wh - 46, 16); mv_win_update(w, 0); }
		} else if (a.what == MV_UI_CHANGE && a.id == S_POS) {
			seek_pending = 1;
			seek_to = a.value;
			seek_at = mv_time_us();
		}
		continue;
do_seek:
		seek_pending = 0;
		seek((uint32_t)((uint64_t)seek_to * dur_ms / 1000));
		if (st == ST_PLAY) fill();
		shown_pos = ~0u; shown_sv = -1; /* the slider set where it is now */
		draw_times();
		draw_meters(0);
		mv_win_update(w, 0);
	}
out:
	if (feeder) {                           /* its end first: then nobody plays */
		feed_quit = 1;
		mv_signal(feeder, feed_mask);
		for (int k = 0; k < 200; k++) {
			struct mv_task_info ti = { .size = sizeof ti };
			if (mv_task_info(feeder, &ti) || ti.state == MV_TASK_DONE) break;
			mv_sleep_us(5000);
		}
		feeder = 0;
	}
	close_file();
	list_free();
	mv_ui_free(u);
	mv_win_close(w);
	mv_cat_close(l10n_cat);
	return 0;
}
