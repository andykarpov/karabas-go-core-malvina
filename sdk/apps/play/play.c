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
 * Н2.3 (the sketch n23-play.png, user 2026-12-14): with a ZiFi32 (mv_net_play, net 12-16) it plays what the module
 * decodes, the program only feeding it:
 * - MP3 / OGG / FLAC / AAC / M4A (K_ESP): the file written into the play by the feeder (non-blocking, under L: a seek
 *   drops the ring under L too); the place from the module's frames since the last seek (FLUSH zeroes them), its
 *   length from TOTAL (WAV, FLAC) or the size and BITRATE; seeks only when the module says SEEKABLE;
 * - XM / S3M / MOD (K_TRK; MOD too, the user 2026-12-14: micromod only without the module): the module's tracker,
 *   one pass; no seek, no volume (the firmware's tracker has neither); IT: "not played" (c056ba8 has none);
 * - the radio and a file by an address (K_NET): «Файл → Открыть адрес…» (Ctrl+L, the last 10 in /System/Settings/play.cfg)
 *   or a list's line; the station and the title from the stream (mv_net_play_meta); a file by an address seeks by
 *   its bytes; a list by an address (.m3u, .pls) is fetched (mv_net_fetch);
 * - M3U / PLS (a list): its lines under the buttons, Enter / a double click plays one, ⏮ ⏭ the neighbours in it;
 * the module's 16 bands and peaks L / R (mv_net_play_vis) over the meters' place. Without the module these files
 * open and say that ZiFi32 plays them (the user 2026-12-13). The texts of files (lists, ID3v2, module names): plist.c.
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
#include "theme.h"
#include "snd.h"
#include "locale.h"
#include "l10n.h"
#include "picons.h"
#include "micromod.h"
#include "net.h"
#include "plist.h"

long micromod_get_channel_level(long chan_idx);    /* karabas: third_party/micromod-20260303/micromod.c's end */
void micromod_get_row(long *pos, long *row_idx);
long micromod_get_song_length(void);

static mv_catalog_t *l10n_cat;

#define CW 418                          /* the content (o7-media.png A..C): 418 wide; a WAV 170 high, MOD / MIDI 242 */
#define CH_WAV 170
#define CH_BIG 242
#define LIST_H 132                      /* n23-play.png D: a list's lines (5 of 24 and the header) under the buttons */
#define C_BADGE 0xFF3C966Eu             /* n23-play.png: the "ZiFi32" tag after the format */
#define C_WARN_BG TH(0xFFFCF4E6u, 0xFF3A3222u)           /* n23-play.png F: the message's box */
#define C_WARN_LINE TH(0xFFE6BE78u, 0xFF8A6E3Cu)
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_TEXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF606874u, TD_DIM)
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
static int32_t body_h = CH_WAV;         /* Н2.3: its height without a list's lines (the list under the buttons) */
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

static int by_ent(const void *a, const void *b)
{
	const char *x = strrchr(((const struct pl_entry *)a)->where, '/'), *y = strrchr(((const struct pl_entry *)b)->where, '/');
	return name_cmp(x ? x + 1 : "", y ? y + 1 : "");
}

/* what ⏮ ⏭ go through: the folder's sound files, or a list's lines (Н2.3); where: a full path or an address */
static struct pl_entry ents[NAMES_MAX];
static int32_t nn, cur = -1;
static char list_name[96];              /* a list's name ("" : the folder) */
static int list_ver;                    /* +1 a list read: its lines shown again */

enum { K_NONE, K_WAV, K_MOD, K_MID, K_ESP, K_TRK, K_NET, K_IT, K_LIST };
static int kind_of(const char *n)       /* by the name: K_LIST a list, K_NET an address (its kind: when opened) */
{
	if (pl_is_url(n)) {
		const char *q = strchr(n, '?'), *e = 0;
		for (const char *p = n; *p && (!q || p < q); p++) if (*p == '.') e = p; else if (*p == '/') e = 0;
		if (e && (!strncasecmp(e, ".m3u", 4) || !strncasecmp(e, ".pls", 4))) return K_LIST;
		return K_NET;
	}
	const char *e = strrchr(n, '.');
	if (!e) return K_NONE;
	static const struct { const char *x; int k; } X[] = {
		{ ".wav", K_WAV }, { ".mod", K_MOD }, { ".mid", K_MID }, { ".midi", K_MID }, { ".mp3", K_ESP }, { ".ogg", K_ESP },
		{ ".flac", K_ESP }, { ".aac", K_ESP }, { ".m4a", K_ESP }, { ".xm", K_TRK }, { ".s3m", K_TRK }, { ".it", K_IT },
		{ ".m3u", K_LIST }, { ".m3u8", K_LIST }, { ".pls", K_LIST } };
	for (unsigned k = 0; k < sizeof X / sizeof X[0]; k++) if (!strcasecmp(e, X[k].x)) return X[k].k;
	return K_NONE;
}
static const char *ent_name(int32_t k)  /* a line's name: its title, else the file's (an address: as it is) */
{
	if (k < 0 || k >= nn) return "";
	if (ents[k].title) return ents[k].title;
	const char *w = ents[k].where, *sl = strrchr(w, '/');
	return pl_is_url(w) || !sl ? w : sl + 1;
}
static void list_free(void)
{
	pl_free(ents, nn);
	nn = 0; cur = -1;
	list_name[0] = 0;
}
static void list_read(const char *path)  /* the folder's sound files (not the hidden ones, not lists) by name; cur = path's */
{
	list_free();
	char dir[256];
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
		int k = kind_of(de.name);
		if ((de.mode & MV_S_IFMT) == MV_S_IFDIR || k == K_NONE || k == K_LIST) continue;
		int self = !strcmp(de.name, base);
		if (de.name[0] == '.' && !self) continue;
		size_t n = strlen(dir) + strlen(de.name) + 2;
		if (!(ents[nn].where = malloc(n))) break;
		snprintf(ents[nn].where, n, "%s/%s", dir, de.name);
		ents[nn].title = 0;
		found |= self;
		nn++;
	}
	if (d >= 0) mv_close(d);
	if (!found && nn < NAMES_MAX && (ents[nn].where = malloc(strlen(path) + 1))) { strcpy(ents[nn].where, path); ents[nn++].title = 0; }
	qsort(ents, (size_t)nn, sizeof ents[0], by_ent);
	for (int32_t k = 0; k < nn; k++) if (!strcmp(ents[k].where, path) || !strcmp(ent_name(k), base)) cur = k;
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

/* ZiFi32 (Н2.3): the play of the module (one at a time in the system); K_ESP, K_TRK: the file written into it by the
 * feeder under L (the descriptor non-blocking: a piece goes whole or not at all), K_NET: the module reads the address */
static int32_t pfd = -1;
static struct mv_net_play zs;           /* its state, read at the ticks (never waits) */
static uint8_t zvis[20];                /* 16 bands, peaks L / R, flags, seq: 0.5 dB, 120 = 0 dB */
static int32_t zf = -1;                 /* the file */
static uint32_t zsize, zsent, zid3;     /* its size, the next byte to write (after zbuf's), its ID3v2 tag's size */
static uint32_t zogg_ms;                /* Н2.4: an Ogg's length from the file (its BITRATE is the nominal one) */
static uint8_t zbuf[4096];
static uint32_t zbn;                    /* zbuf's bytes read, not written yet */
static uint32_t zbase_ms;               /* the place at the last seek: the module counts PLAYED from there */
static int zend_sent, zformat, zurl_file;
static char zmeta[2][64];               /* the radio's station, title */
static uint8_t zmeta_seq;
static char zwhere[1024];               /* the file's path / the address */

static int z_retry(mv_err_t e);
static int zifi_kind(int k) { return k == K_ESP || k == K_TRK || k == K_NET || k == K_IT; }
static int zfmt_of(const char *n)       /* MV_PLAY_* by the name (AUTO: from the data) */
{
	const char *e = strrchr(n, '.');
	if (!e) return MV_PLAY_AUTO;
	static const struct { const char *x; int f; } X[] = { { ".mp3", MV_PLAY_MP3 }, { ".ogg", MV_PLAY_OGG }, { ".flac", MV_PLAY_FLAC },
		{ ".aac", MV_PLAY_AAC }, { ".m4a", MV_PLAY_M4A }, { ".xm", MV_PLAY_XM }, { ".s3m", MV_PLAY_S3M }, { ".mod", MV_PLAY_MOD } };
	for (unsigned k = 0; k < sizeof X / sizeof X[0]; k++) if (!strcasecmp(e, X[k].x)) return X[k].f;
	return MV_PLAY_AUTO;
}
static const char *zfmt_name(int f)
{
	static const char *const N[] = { "", "WAV", "MP3", "OGG", "FLAC", "AAC", "M4A" };
	if (f >= 1 && f <= 6) return N[f];
	return f == MV_PLAY_XM ? "XM" : f == MV_PLAY_MOD ? "MOD" : f == MV_PLAY_S3M ? "S3M" : "";
}
static void z_close(void)               /* under L: the play closed (its sound stops), the file */
{
	if (pfd >= 0) { mv_close(pfd); pfd = -1; }
	if (zf >= 0) { mv_close(zf); zf = -1; }
	zbn = 0;
	memset(zvis, 0, sizeof zvis);
}
static mv_err_t z_open(void)            /* under L: the play of the current file / address from its start */
{
	z_close();
	memset(&zs, 0, sizeof zs);
	zsent = 0; zend_sent = 0; zbase_ms = 0;
	if (kind == K_NET) pfd = mv_net_play(zurl_file ? MV_PLAY_URL : MV_PLAY_RADIO, zwhere, 0);
	else {
		if ((zf = mv_open(zwhere, MV_O_RDONLY, 0)) < 0) { zf = -1; return MV_EIO; }
		zsent = 0;                              /* the file as it is (the module's decoders skip a tag; seeks: its bytes) */
		pfd = kind == K_TRK ? mv_net_play(MV_PLAY_MODULE | (uint32_t)zformat << 8, 0, zsize)
		                    : mv_net_play(MV_PLAY_STREAM | (uint32_t)zformat << 8, 0, 0);
	}
	if (pfd < 0) { mv_err_t e = pfd; pfd = -1; z_close(); return e; }
	mv_fcntl(pfd, MV_F_SETFL, MV_O_NONBLOCK);
	return 0;
}
static void z_fill(void)                /* the feeder's, under L: the file into the play while it takes it */
{
	if (pfd < 0 || zf < 0) return;
	for (int n = 0; n < 16; n++) {
		if (!zbn) {
			if (zsent >= zsize) break;
			uint32_t want = zsize - zsent < sizeof zbuf ? zsize - zsent : sizeof zbuf;
			int32_t r = mv_read(zf, zbuf, want);
			if (r <= 0) { zsize = zsent; break; }   /* cut short: what there is */
			zbn = (uint32_t)r;
		}
		int32_t w = mv_write(pfd, zbuf, zbn);
		if (w <= 0) return;                     /* no room (MV_EAGAIN); down: its state says why */
		zsent += (uint32_t)w;
		if ((uint32_t)w < zbn) memmove(zbuf, zbuf + w, zbn - (uint32_t)w);
		zbn -= (uint32_t)w;
	}
	if (kind == K_ESP && zsent >= zsize && !zbn && !zend_sent) { mv_net_play_ctl(pfd, MV_PLAY_END, 0); zend_sent = 1; }
}
static uint32_t z_dur(void)             /* ms: TOTAL (WAV, FLAC, a module's pass), else the bytes by BITRATE; 0 the radio */
{
	if (kind == K_TRK) return (uint32_t)((uint64_t)zs.total * 1000 / 44100);
	if (zogg_ms && kind == K_ESP) return zogg_ms;
	if (zs.total && zs.rate) return (uint32_t)((uint64_t)zs.total * 1000 / zs.rate);
	if (!zs.bitrate) return 0;
	if (kind == K_ESP) return (uint32_t)((uint64_t)(zsize - zid3) * 8000 / zs.bitrate);
	return zurl_file ? (uint32_t)((uint64_t)zs.length * 8000 / zs.bitrate) : 0;
}
static uint32_t z_pos(void)
{
	uint32_t r = kind == K_TRK ? 44100 : zs.rate;
	return zbase_ms + (r ? (uint32_t)((uint64_t)zs.played * 1000 / r) : 0);
}
static int z_seekable(void) { return pfd >= 0 && kind != K_TRK && (zs.flags & MV_PLAY_F_SEEKABLE) && dur_ms; }
static void z_seek(uint32_t ms)         /* under L: the byte of ms (by the bytes' share: CBR exact, VBR near) */
{
	if (!z_seekable()) return;
	uint32_t len = kind == K_ESP ? zsize - zid3 : zs.length;
	uint32_t b = (kind == K_ESP ? zid3 : 0) + (uint32_t)((uint64_t)ms * len / dur_ms);
	if (mv_net_play_ctl(pfd, MV_PLAY_SEEK, (int32_t)b)) return;
	if (kind == K_ESP) { mv_seek(zf, b, MV_SEEK_SET, 0); zsent = b; zbn = 0; zend_sent = 0; }
	zbase_ms = ms;
	zs.played = 0;                          /* FLUSH zeroes it: not the old one till the next state */
	if (zs.state == MV_PLAY_S_ENDED) zs.state = MV_PLAY_S_WAIT;
}
static uint32_t z_atten(uint32_t v)     /* the window's volume 0..256 as 0.5 dB steps down (254: silence) */
{
	if (!v) return 254;
	uint32_t g = 65536, n = 0;              /* 16.16; 10^(-1/40) = 0.94406 */
	while (n < 253 && (g * 256 >> 16) > v) { g = g * 61870 >> 16; n++; }
	return n;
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
	if (zifi_kind(kind)) { uint32_t p = z_pos(); return dur_ms && p > dur_ms ? dur_ms : p; }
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
	z_close();
	memset(&zs, 0, sizeof zs);
	zmeta[0][0] = zmeta[1][0] = 0;
	zid3 = 0; zsize = 0; zogg_ms = 0;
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
	if (zifi_kind(kind)) { z_seek(ms); return; }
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
	else if (kind == K_ESP || kind == K_TRK) z_fill();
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
	if (zifi_kind(kind)) return zs.state == MV_PLAY_S_ENDED;
	return 0;
}
static void set_state_(int n);
static void redraw(void);
static void buttons(void);
static void set_state(int n)
{
	lock();
	mv_err_t was = err;
	set_state_(n);
	unlock();
	if (zifi_kind(kind) && was != err) {    /* Н2.4 board: ▶ after «занят»: the box gone, the meters there; a new error */
		if (err && kind == K_NET) info[0] = 0;   /* not «Подключение…» under it */
		buttons();
		redraw();
	}
}
static void set_state_(int n)
{
	if (zifi_kind(kind) && n == ST_PLAY && err && z_retry(err)) err = 0;   /* ▶ after a broken stream: again */
	if (kind == K_NONE || kind == K_IT || err) n = ST_STOP;
	if (zifi_kind(kind)) {                  /* stop: the play closed; play: opened anew (from the start) or on */
		if (n == ST_PLAY && pfd < 0) {
			mv_err_t e = z_open();
			if (e) { err = e; n = ST_STOP; }
			else if (vol != 256 && kind != K_TRK) mv_net_play_ctl(pfd, MV_PLAY_VOLUME, (int32_t)z_atten(vol));
		} else if (pfd >= 0 && (n == ST_PAUSE || (n == ST_PLAY && st == ST_PAUSE))) mv_net_play_ctl(pfd, MV_PLAY_PAUSE, n == ST_PAUSE);
		if (n == ST_STOP) { z_close(); memset(&zs, 0, sizeof zs); }
		st = n;
		if (n == ST_PLAY) fill();
		return;
	}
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
enum { B_PREV = 1, B_PLAY, B_STOP, B_NEXT, S_POS, S_VOL, S_PROG, S_BUF, S_LIST };   /* Н2.3: the place without a seek, the radio's buffer, a list */
static int seek_pending, mdown;         /* the position slider moved: the place when let go / still; the button held */
static uint64_t seek_at;
static int32_t seek_to;
static uint32_t shown_pos = ~0u;
static int32_t shown_sv = -1;          /* the position slider's value set */

static mv_surface_t *target;            /* Н2.4: drawn there (off the screen), not in the window */
static mv_surface_t *dst(void) { return target ? target : mv_win_surface(w); }
static void rect(int32_t x, int32_t y, int32_t ww, int32_t hh, mv_color_t c)
{
	mv_surface_t *sf = dst();
	if (sf && ww > 0 && hh > 0) mv_fill(sf, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh }, c);
}
static void put_icon(const uint16_t *px, int32_t x, int32_t y, int32_t n)
{
	mv_surface_t *sf = dst(), *ic = mv_surface_new((uint32_t)n, (uint32_t)n, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	if (sf && ic) { if (n == 16) th_put(ic, 0, 0, px, 16); else mv_put(ic, 0, 0, px, (uint32_t)n, (uint32_t)n, (uint32_t)n * 2, MV_FMT_ARGB4444); mv_blend(sf, x, y, ic, 0); }
	if (ic) mv_surface_free(ic);
}
static void text(mv_font_t *f, int32_t x, int32_t y, const char *t, mv_color_t c)
{
	mv_surface_t *sf = dst();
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
static int32_t yy(void) { return body_h - 90; }  /* the time line's top (the sketch: 80 of a WAV's 170) */

/* o7-media.png B, C: green, the top yellow / red, every third row a gap; the off segments dimmed to 20 % (o7-meters.png
 * А, user 2026-12-09: as LEDs). The column drawn once, lit over dim (lit, its own surface, 2 MH rows): a bar is then
 * two copies, and only when its height changed (a fill a row: too slow a tick) */
#define MY 80
#define MH 46
static mv_surface_t *lit[2];            /* by width: the channels' (or the bands') and the peaks' (Н2.3) */
static int32_t lit_w[2];
static mv_color_t dim20(mv_color_t c)   /* 20 % of c over C_METER */
{
	uint32_t r = 0;
	for (int sh = 0; sh < 24; sh += 8) {
		uint32_t a = C_METER >> sh & 0xFF, b = c >> sh & 0xFF;
		r |= (a + (b - a) * 20 / 100) << sh;    /* b >= a: the colours lighter than the ground */
	}
	return 0xFF000000u | r;
}
static uint8_t shown_v[18];             /* the bars' heights drawn (0xFF: none yet) */
#define ZB 16                           /* Н2.3: the module's bands, then its peaks L / R (n23-play.png) */
#define ZBW 18
#define ZGAP 4
#define ZPX (18 + ZB * (ZBW + ZGAP) + 8)
static int meters_n(void)
{
	if (zifi_kind(kind)) return err || kind == K_IT ? 0 : ZB + 2;
	return kind == K_MOD ? (int)mod_ch : kind == K_MID ? 16 : 0;
}
static int32_t meter_w(void) { int n = meters_n(); return zifi_kind(kind) ? ZBW : kind == K_MOD ? (CW - 36 - 8 * (n - 1)) / n : 18; }
static int32_t meter_x(int k, int32_t *bw)
{
	if (zifi_kind(kind)) { *bw = k < ZB ? ZBW : 10; return k < ZB ? 18 + k * (ZBW + ZGAP) : ZPX + (k - ZB) * 14; }
	*bw = meter_w();
	return 18 + k * (*bw + (kind == K_MOD ? 8 : 6));
}
static void meter_bar(int k, uint32_t v)
{
	mv_surface_t *sf = mv_win_surface(w);
	int32_t bw, x = meter_x(k, &bw), f = (int32_t)(MH * v / 100);
	if (!sf || shown_v[k] == f) return;
	shown_v[k] = (uint8_t)f;
	int li = zifi_kind(kind) && k >= ZB;
	if (!lit[li] || lit_w[li] != bw) {
		if (lit[li]) mv_surface_free(lit[li]);
		lit_w[li] = bw;
		if ((lit[li] = mv_surface_new((uint32_t)bw, 2 * MH, MV_FMT_RGB565, 0))) {
			mv_fill(lit[li], 0, C_METER);
			for (int32_t j = 0; j < MH; j++) {
				if (j % 3 == 2) continue;
				mv_color_t c = j < MH * 7 / 10 ? C_GREEN : j < MH * 88 / 100 ? C_YELLOW : C_RED;
				mv_fill(lit[li], &(mv_rect_t){ 1, (int16_t)(MH - 1 - j), (int16_t)(bw - 2), 1 }, c);
				mv_fill(lit[li], &(mv_rect_t){ 1, (int16_t)(2 * MH - 1 - j), (int16_t)(bw - 2), 1 }, dim20(c));
			}
		}
	}
	mv_surface_t *l = lit[li];
	if (f < MH && l) mv_copy(sf, x, MY, l, &(mv_rect_t){ 0, MH, (int16_t)bw, (int16_t)(MH - f) });   /* off: dimmed */
	if (f > 0 && l) mv_copy(sf, x, MY + MH - f, l, &(mv_rect_t){ 0, (int16_t)(MH - f), (int16_t)bw, (int16_t)f });
}
static uint32_t z_level(uint8_t lv) { return lv <= 40 ? 0 : (uint32_t)(lv - 40) * 100 / 80; }   /* -40..0 dB */
static void draw_meters(int all)        /* all: the labels too, every bar drawn again */
{
	int n = meters_n();
	if (n <= 0) return;                     /* a WAV; a MOD loading or not played: none */
	const struct snap *sn = kind == K_MOD && s ? mod_now(base + (mv_snd_played(s) - played0)) : 0;
	if (all) {
		rect(18, MY, CW - 36, MH + 16, C_PAGE);
		memset(shown_v, 0xFF, sizeof shown_v);
	}
	for (int k = 0; k < n; k++) {
		uint32_t v = zifi_kind(kind) ? (st == ST_PLAY ? z_level(zvis[k]) : 0)
		           : kind == K_MOD ? (sn && st == ST_PLAY ? sn->lv[k] * 100u / 64 : 0) : lvl[k] * 100u / 127;
		meter_bar(k, v > 100 ? 100 : v);
		if (all && !zifi_kind(kind)) {
			char l[4];
			int32_t bw, x = meter_x(k, &bw);
			snprintf(l, sizeof l, "%d", k + 1);
			text(r11, x + (bw - twidth(r11, l)) / 2, MY + MH + 13, l, C_DIM);
		}
	}
	if (all && zifi_kind(kind)) {           /* n23-play.png: the bands' ends, L R */
		const char *hi = T(41, "16 kHz");
		text(r11, 18, MY + MH + 13, T(40, "40 Hz"), C_DIM);
		text(r11, ZPX - 8 - ZGAP - twidth(r11, hi), MY + MH + 13, hi, C_DIM);
		text(r11, ZPX, MY + MH + 13, "L  R", C_DIM);
	}
}
static int radio(void) { return kind == K_NET && !zurl_file; }
static int32_t shown_buf = -1;
static void draw_times(void)
{
	char a[96], b[16];
	uint32_t p = pos_ms();
	if (radio() && err) { boxed(0, yy(), CW, 18, r12, 16, 13, "", C_DIM); return; }   /* the box says it: no times */
	if (radio()) {                          /* n23-play.png B: on the air, the format, the rate; the buffer */
		int32_t v = (int32_t)(zs.buffered > 49152 ? 100 : zs.buffered * 100 / 49152);   /* the firmware's RADIO_PREBUF */
		if (v != shown_buf) { mv_ui_set(u, S_BUF, v); shown_buf = v; }
		if (p / 1000 == shown_pos) return;
		tstr(b, sizeof b, p);
		int n = snprintf(a, sizeof a, "%s %s", T(42, "on the air"), b);
		if (zs.fmt && n < (int)sizeof a) n += snprintf(a + n, sizeof a - (size_t)n, " · %s", zfmt_name(zs.fmt));
		if (zs.bitrate && n < (int)sizeof a) snprintf(a + n, sizeof a - (size_t)n, " · %lu %s", (unsigned long)(zs.bitrate / 1000), T(43, "kbit/s"));
		boxed(0, yy(), CW - 160, 18, r12, 16, 13, a, C_DIM);
		boxed(CW - 60, yy(), 60, 18, r12, -16, 13, T(44, "buffer"), C_DIM);
		shown_pos = p / 1000;
		return;
	}
	int32_t sv = (int32_t)(dur_ms ? (uint64_t)p * 1000 / dur_ms : 0);
	if (!seek_pending && sv != shown_sv) { mv_ui_set(u, S_POS, sv); mv_ui_set(u, S_PROG, sv); }
	shown_sv = sv;
	if (p / 1000 == shown_pos) return;      /* the times as they are */
	tstr(a, sizeof a, p);
	if (!dur_ms && zifi_kind(kind)) snprintf(b, sizeof b, "—");   /* not known yet */
	else tstr(b, sizeof b, dur_ms);
	int32_t y = yy();
	boxed(0, y, 45, 18, r12, 16, 13, a, C_DIM);
	boxed(CW - 45, y, 45, 18, r12, -16, 13, b, C_DIM);
	shown_pos = p / 1000;
}
/* Н2.3: a ZiFi32's file not played: why, in a box (n23-play.png F); l2 "" : one line */
static void z_why(mv_err_t e, char *l1, size_t n1, const char **l2)
{
	const char *f = kind == K_NET ? T(45, "The radio") : zfmt_name(zformat);
	*l2 = "";
	if (kind == K_IT) { snprintf(l1, n1, "%s", T(46, "ZiFi32 does not play the IT format")); *l2 = T(47, "Its tracker plays XM, S3M, MOD."); return; }
	switch (e) {
	case MV_ENODEV: case MV_ENOSYS:
		snprintf(l1, n1, T(48, "%s is played by the ZiFi32 module: there is none."), f[0] ? f : T(49, "This file"));
		*l2 = T(50, "Without it: WAV, MOD, MIDI.");
		return;
	case MV_ENETDOWN: snprintf(l1, n1, "%s", T(51, "No network")); *l2 = T(52, "Wi-Fi: in «Settings»."); return;
	case MV_EBUSY: snprintf(l1, n1, "%s", T(53, "The ZiFi32's sound is busy")); *l2 = T(54, "Another program plays through it."); return;
	case MV_EHOSTUNREACH: snprintf(l1, n1, "%s", T(55, "The stream broke off")); *l2 = T(56, "The address does not answer, or the network is gone."); return;
	case MV_ENOEXEC: case MV_EIO: snprintf(l1, n1, "%s", T(57, "The file could not be decoded")); *l2 = T(58, "Not the format of its name, or damaged."); return;
	case MV_ECONNRESET: snprintf(l1, n1, "%s", T(59, "ZiFi32 restarted")); *l2 = T(60, "Press Play to play again."); return;
	case MV_ENOMEM: snprintf(l1, n1, "%s", T(61, "Not enough memory in ZiFi32")); return;
	default: snprintf(l1, n1, "%s", err_text(e)); return;
	}
}
static const uint16_t *icon_of(int k)
{
	return k == K_WAV ? picon48_wav : k == K_MOD ? picon48_mod : k == K_MID ? picon48_mid : k == K_NET ? picon48_radio : k == K_TRK || k == K_IT ? picon48_mod : picon48_esp;
}
static void draw_top_(void);
static void draw_top(void)              /* the icon, the name, the line under it (and a ZiFi32's error box): drawn off the
                                         * screen, then one copy (Н2.4 board: a VBR's rate each second redrew it, and
                                         * the window, a hardware layer, showed it half drawn) */
{
	static mv_surface_t *top;
	mv_surface_t *sf = mv_win_surface(w);
	int32_t h = err && zifi_kind(kind) ? 126 : 76;
	if (!top) top = mv_surface_new(CW, 126, MV_FMT_RGB565, 0);
	if (!top || !sf) { draw_top_(); return; }
	target = top;
	rect(0, 0, CW, h, C_PAGE);
	draw_top_();
	target = 0;
	mv_copy(sf, 0, 0, top, &(mv_rect_t){ 0, 0, CW, (int16_t)h });
}
static void draw_top_(void)
{
	rect(0, 0, CW, 76, C_PAGE);
	if (kind != K_NONE) put_icon(icon_of(kind), 16, 14, 48);
	cut_text(b13, 78, 32, name, CW - 78 - 16, C_TEXT);
	if (err && zifi_kind(kind)) {           /* n23-play.png F: the line says what it is; the box below why */
		char l1[160];
		const char *l2;
		cut_text(r13, 78, 52, info, CW - 78 - 16, C_DIM);
		z_why(err, l1, sizeof l1, &l2);
		rect(16, 76, CW - 32, 50, C_WARN_LINE);
		rect(17, 77, CW - 34, 48, C_WARN_BG);
		put_icon(pglyph_warn, 26, 84, 16);
		cut_text(b13, 52, l2[0] ? 96 : 106, l1, CW - 52 - 26, C_TEXT);
		if (l2[0]) cut_text(r13, 52, 116, l2, CW - 52 - 26, C_DIM);
		return;
	}
	if (err) { cut_text(r13, 78, 52, err_text(err), CW - 78 - 16, C_DIM); return; }
	cut_text(r13, 78, 52, info, CW - 78 - 16 - (zifi_kind(kind) ? 50 : 0), C_DIM);
	if (zifi_kind(kind) && info[0]) {       /* the tag after the format line: the module makes the sound */
		int32_t tw = twidth(r13, info), x = 78 + (tw < CW - 78 - 16 - 50 ? tw : CW - 78 - 16 - 50) + 8, bw = twidth(r11, "ZiFi32") + 10;
		rect(x, 40, bw, 15, C_BADGE);
		text(r11, x + 5, 51, "ZiFi32", 0xFFFFFFFFu);
	}
}
static void redraw(void)
{
	mv_ui_draw(u);                          /* the page and the elements first: the player's drawing over it */
	draw_top();
	draw_meters(1);
	put_icon(vol ? pglyph_spk : pglyph_spk0, CW - 143, body_h - 46, 16);   /* o7-media.png: 140 in (3 more: clear of the slider's halo) */
	shown_pos = ~0u; shown_sv = -1;
	draw_times();
	mv_win_update(w, 0);
}
static int z_retry(mv_err_t e)          /* a ZiFi32's play that went wrong: ▶ tries again (not without the module) */
{
	return e != MV_ENODEV && e != MV_ENOSYS && e != E_UNSUP && e != MV_EIO;
}
static int no_seek(void)                /* Н2.3: the place as a bar without a knob (the tracker; not SEEKABLE) */
{
	return kind == K_TRK || (zifi_kind(kind) && !radio() && zs.rate && !(zs.flags & MV_PLAY_F_SEEKABLE));
}
static int shown_noseek = -1;
static int ui_vis[3] = { 1, 0, 0 };     /* S_POS, S_PROG, S_BUF shown (as ui_build makes them) */
static void buttons(void)
{
	mv_ui_set(u, B_PLAY, st == ST_PLAY ? MV_UI_MARK_PAUSE : MV_UI_MARK_PLAY);
	mv_ui_enable(u, B_PREV, cur > 0);
	mv_ui_enable(u, B_NEXT, cur >= 0 && cur < nn - 1);
	int ok = kind != K_NONE && kind != K_IT && (!err || (zifi_kind(kind) && z_retry(err)));
	mv_ui_enable(u, B_PLAY, ok);
	mv_ui_enable(u, B_STOP, ok);
	int ns = no_seek();
	shown_noseek = ns;
	int want[3] = { !radio() && !ns, !radio() && ns, radio() && !err }, hid = 0;
	for (int k = 0; k < 3; k++) {           /* only when it changes: hiding draws all of ui again (then ours too) */
		if (want[k] == ui_vis[k]) continue;
		mv_ui_show(u, S_POS + (k ? k + 1 : 0), want[k]);
		hid |= !want[k];
		ui_vis[k] = want[k];
	}
	mv_ui_enable(u, S_POS, ok && !err && dur_ms > 0 && (!zifi_kind(kind) || z_seekable()));
	mv_ui_enable(u, S_VOL, kind != K_TRK);  /* the firmware's tracker has no volume */
	if (hid) redraw();
}
static void title(void)
{
	char t[300];
	if (cur >= 0 && list_name[0] && nn > 1) snprintf(t, sizeof t, "%s — %s (%ld %s %ld)", T(0, "Player"), list_name, (long)cur + 1, T(62, "of"), (long)nn);
	else if (cur >= 0) snprintf(t, sizeof t, "%s — %s", T(0, "Player"), list_name[0] ? list_name : ent_name(cur));
	else snprintf(t, sizeof t, "%s", T(0, "Player"));
	mv_win_title(w, t);
}
static void z_info(void)                /* the line under the name from the module's state */
{
	char a[16];
	if (kind == K_NET && !zurl_file) {      /* the radio: the title now; connecting */
		if (zs.flags & MV_PLAY_F_CONNECTING || !zs.state) snprintf(info, sizeof info, "%s", T(63, "Connecting…"));
		else if (zmeta[1][0]) snprintf(info, sizeof info, "%s %s", T(64, "Now:"), zmeta[1]);
		else snprintf(info, sizeof info, "%s", zfmt_name(zs.fmt));
		return;
	}
	if (kind == K_TRK) { snprintf(info, sizeof info, "%s · %s", zfmt_name(zformat), T(65, "ZiFi32 tracker")); return; }
	if (!zs.rate) return;                   /* the file's size till the module knows */
	dec(a, sizeof a, zs.rate);
	int n = snprintf(info, sizeof info, "%s · %s %s · %s", zfmt_name(zs.fmt ? zs.fmt : zformat), a, T(17, "kHz"),
	                 zs.channels == 1 ? T(15, "mono") : T(14, "stereo"));
	if (zs.bitrate && n < (int)sizeof info) snprintf(info + n, sizeof info - (size_t)n, " · %lu %s", (unsigned long)(zs.bitrate / 1000), T(43, "kbit/s"));
}
static void z_tick(void)                /* the window's: the module's state, spectrum, texts (none waits) */
{
	if (pfd < 0) return;
	struct mv_net_play o = zs;
	zs.size = sizeof zs;
	if (mv_net_play_state(pfd, &zs)) return;
	int top = 0;
	if (kind == K_NET && zs.meta_seq != zmeta_seq) {
		zmeta_seq = zs.meta_seq;
		mv_net_play_meta(pfd, 0, zmeta[0], sizeof zmeta[0]);
		mv_net_play_meta(pfd, 1, zmeta[1], sizeof zmeta[1]);
		if (zmeta[0][0] && !zurl_file) snprintf(name, sizeof name, "%s", zmeta[0]);
		top = 1;
	}
	uint32_t d = z_dur();
	if (d && d != dur_ms) { dur_ms = d; shown_pos = ~0u; }
	char was[sizeof info];
	memcpy(was, info, sizeof was);
	z_info();
	if (top || strcmp(was, info) || o.rate != zs.rate) { draw_top(); }
	if (no_seek() != shown_noseek || (o.flags ^ zs.flags) & MV_PLAY_F_SEEKABLE) buttons();
	if (zs.state == MV_PLAY_S_ERROR) {      /* the stream broke, the format not decoded, the module restarted */
		err = zs.error ? zs.error : MV_EIO;
		set_state(ST_STOP);
		buttons();
		redraw();
	}
}
static void tick(void)                  /* while playing: the times, the meters, the MOD's row; the end */
{
	if (kind == K_MID) for (int k = 0; k < 16; k++) lvl[k] = (uint8_t)(lvl[k] * 3 / 4);
	if (zifi_kind(kind)) { z_tick(); if (err) return; }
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

/* О15.8: the meters every METER_US (the times and the rest: tick, 100 ms); the module's spectrum: the peaks since
 * the last read (the net task keeps them, OS-API 87), a band falls by METER_FALL (0.5 dB) a tick */
#define METER_US 40000
#define METER_FALL 5
static void meter_tick(void)
{
	uint8_t raw[20];
	if (meters_n() <= 0) return;
	if (zifi_kind(kind) && pfd >= 0 && !mv_net_play_vis(pfd, raw))
		for (int k = 0; k < 20; k++) zvis[k] = raw[k] >= zvis[k] ? raw[k] : zvis[k] > METER_FALL ? (uint8_t)(zvis[k] - METER_FALL) : 0;
	draw_meters(0);
	mv_win_update(w, &(mv_rect_t){ 18, MY, CW - 36, MH + 16 });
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
		if (!name[0]) snprintf(name, sizeof name, "%s", ent_name(cur));
		if (e) return e;
		uint32_t c = popcount(midi_ch);
		snprintf(info, sizeof info, "MIDI · %lu %s · %s", (unsigned long)c, P(11, (int32_t)c, "channel", "channels"),
		         T(19, "the board's synthesizer (SAM2695)"));
		at_ev = 0; pos_paused = 0;
		return 0;
	}
	if (k == K_ESP || k == K_TRK || k == K_IT) {   /* Н2.3: the size; the name from the tag / the module's header */
		struct mv_stat sb = { .size = sizeof sb };
		if (mv_stat(path, &sb) < 0) return MV_EIO;
		if (k == K_TRK && sb.bytes > 16 * 1024 * 1024) return MV_ENOMEM;
		zsize = (uint32_t)sb.bytes;
		snprintf(zwhere, sizeof zwhere, "%s", path);
		zformat = zfmt_of(path);
		static uint8_t h[4096];
		int32_t fd = mv_open(path, MV_O_RDONLY, 0), r = fd >= 0 ? mv_read(fd, h, sizeof h) : -1;
		if (fd >= 0) mv_close(fd);
		if (r < 0) return MV_EIO;
		char t[120];
		if (k == K_ESP) {
			zid3 = pl_id3(h, (size_t)r, t, sizeof t);
			if (zid3 > zsize) zid3 = 0;
			if (zformat == MV_PLAY_OGG) {   /* Н2.4 board: 0:03 of a 20 s Ogg by the firmware's BITRATE */
				static uint8_t tl[8192];
				int32_t f2 = mv_open(path, MV_O_RDONLY, 0), tn = 0;
				if (f2 >= 0) {
					if (mv_seek(f2, zsize > sizeof tl ? (int64_t)(zsize - sizeof tl) : 0, MV_SEEK_SET, 0) == 0) tn = mv_read(f2, tl, sizeof tl);
					mv_close(f2);
				}
				if (tn > 0) zogg_ms = pl_ogg_ms(h, (size_t)r, tl, (size_t)tn);
			}
			uint32_t kb = zsize / 1024;      /* the format and the size till the module tells more */
			if (kb >= 1024) snprintf(info, sizeof info, "%s · %lu%s%lu %s", zfmt_name(zformat), (unsigned long)(kb / 1024), T(26, "."),
			                         (unsigned long)(kb % 1024 * 10 / 1024), T(66, "MB"));
			else snprintf(info, sizeof info, "%s · %lu %s", zfmt_name(zformat), (unsigned long)kb, T(67, "KB"));
		} else {
			int f = pl_module(h, (size_t)r, t, sizeof t);
			if (f == PL_IT) k = K_IT;
			else if (f) zformat = f;
			snprintf(info, sizeof info, "%s", k == K_IT ? "IT" : zfmt_name(zformat));
		}
		if (t[0]) snprintf(name, sizeof name, "%s", t);
		return k == K_IT ? E_UNSUP : 0;
	}
	if (k == K_NET) {                       /* the radio, or a file by the address (an audio file's name: it seeks) */
		snprintf(zwhere, sizeof zwhere, "%s", path);
		const char *q = strchr(path, '?'), *e = 0;
		for (const char *p = path; *p && (!q || p < q); p++) if (*p == '.') e = p; else if (*p == '/') e = 0;
		zurl_file = 0;
		static const char *const A[] = { ".mp3", ".ogg", ".flac", ".aac", ".m4a", ".wav" };
		for (unsigned j = 0; e && j < sizeof A / sizeof A[0]; j++) if (!strncasecmp(e, A[j], strlen(A[j])) && (!e[strlen(A[j])] || e[strlen(A[j])] == '?')) zurl_file = 1;
		zformat = MV_PLAY_AUTO;
		zmeta_seq = 0xFF;
		snprintf(info, sizeof info, "%s", T(63, "Connecting…"));
		return 0;
	}
	return MV_EINVAL;
}
/* the elements: all follow the bottom edge (a WAV's height and a MOD's: the window resized, they move with it; a
 * list's lines are the lowest); made again only when a list comes or goes or its lines change (Н2.3) */
static int built_list = -1;
static void ui_build(void)
{
	if (u) mv_ui_free(u);
	if (!(u = mv_ui_new(w))) return;
	int32_t by = body_h - 50, ty = body_h - 90;   /* o7-media.png A: the buttons 40 under the time line */
	int list = list_name[0] && nn > 1;
	const uint16_t BT = MV_UI_BOTTOM;
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_BUTTON, BT, 16, (int16_t)by, 34, 0, 0, 0, 0, "", T(2, "Previous"), MV_UI_MARK_PREV, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, BT | MV_UI_DEFAULT, 56, (int16_t)by, 44, 0, 0, 0, 0, "", 0, MV_UI_MARK_PLAY, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, BT, 106, (int16_t)by, 34, 0, 0, 0, 0, "", T(8, "Stop"), MV_UI_MARK_STOP, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, BT, 146, (int16_t)by, 34, 0, 0, 0, 0, "", T(3, "Next"), MV_UI_MARK_NEXT, 0, 0, 0 },
		{ sizeof it[0], MV_UI_SLIDER, BT, 45, (int16_t)(ty - 1), CW - 90, 0, 0, 0, 0, "", 0, 0, 1000, 0, 0 },
		{ sizeof it[0], MV_UI_SLIDER, BT, CW - 125, (int16_t)(by + 3), 118, 0, 0, 0, 0, "", 0, (int32_t)vol, 256, 0, 0 },
		{ sizeof it[0], MV_UI_PROGRESS, BT | MV_UI_HIDDEN, 54, (int16_t)(ty + 2), CW - 108, 0, 0, 0, 0, "", 0, 0, 1000, 0, 0 },
		{ sizeof it[0], MV_UI_PROGRESS, BT | MV_UI_HIDDEN, CW - 60 - 96, (int16_t)(ty + 2), 90, 0, 0, 0, 0, "", 0, 0, 100, 0, 0 },
		{ sizeof it[0], MV_UI_TABLE, (uint16_t)(BT | (list ? 0 : MV_UI_HIDDEN)), 12, (int16_t)(body_h + 2), CW - 24, LIST_H - 12, 0, 0, 0, "", 0, 0, 0, 0, 0 },
	};
	for (unsigned k = 0; k < sizeof it / sizeof it[0]; k++) mv_ui_add(u, &it[k]);
	if (list) {                             /* n23-play.png D: the number, the name, where */
		static const struct mv_ui_col C[3] = { { "#", 28, MV_UI_COL_RIGHT }, { 0, 0, 0 }, { 0, 150, 0 } };
		struct mv_ui_col c[3] = { C[0], C[1], C[2] };
		c[1].title = T(68, "Name");
		c[2].title = T(69, "Where");
		mv_ui_columns(u, S_LIST, c, 3);
		const char **rows = malloc(sizeof *rows * (size_t)nn);
		char *buf = malloc((size_t)nn * 200);
		if (rows && buf) {
			for (int32_t k = 0; k < nn; k++) {
				snprintf(buf + k * 200, 200, "%ld\t%s\t%s", (long)k + 1, ent_name(k), ents[k].where);
				rows[k] = buf + k * 200;
			}
			mv_ui_items(u, S_LIST, rows, (uint32_t)nn);
		}
		free(rows); free(buf);
		mv_ui_set(u, S_LIST, cur);
	}
	built_list = list ? list_ver : 0;
	ui_vis[0] = 1; ui_vis[1] = ui_vis[2] = 0;
	shown_buf = -1; shown_sv = -1;
}
static void set_layout(int32_t bh)      /* the body's height for the file's kind (meters or not), a list's lines under it:
                                         * the layout at once, not when MV_EV_RESIZE comes (drawn with the old one, then again) */
{
	int list = list_name[0] && nn > 1;
	int32_t h = bh + (list ? LIST_H : 0);
	body_h = bh;
	if (h != wh) {
		mv_win_resize(w, CW, h);
		wh = h;
		struct mv_event r = { .size = sizeof r, .type = MV_EV_RESIZE, .win = w, .w = CW, .h = h };
		struct mv_ui_act a = { .size = sizeof a };
		if (u) mv_ui_event(u, &r, &a);      /* the elements follow the bottom */
	}
	if (built_list != (list ? list_ver : 0)) ui_build();
}
static void show(int32_t k)             /* the folder's / the list's line k: played from its start */
{
	close_file();
	cur = k >= 0 && k < nn ? k : -1;
	title();
	if (cur >= 0) {
		const char *path = ents[cur].where;
		kind = kind_of(path);
		set_layout(kind == K_WAV || kind == K_NONE ? CH_WAV : CH_BIG);
		if (list_name[0] && nn > 1) mv_ui_set(u, S_LIST, cur);
		snprintf(name, sizeof name, "%s", ent_name(cur));
		snprintf(info, sizeof info, "%s", T(20, "Loading…"));
		redraw();
		lock();
		if (kind == K_MOD) {                    /* Н2.3: ZiFi32's tracker when there is the module, else micromod */
			kind = K_TRK;
			err = open_kind(path, K_TRK);
			if (!err) err = z_open();
			if (err == MV_ENODEV || err == MV_ENOSYS) {
				z_close();
				kind = K_MOD;
				snprintf(name, sizeof name, "%s", ent_name(cur));
				err = open_kind(path, K_MOD);
			} else if (err == E_UNSUP) kind = K_IT;
		} else {
			err = open_kind(path, kind);
			if (kind == K_TRK && err == E_UNSUP) kind = K_IT;   /* an IT named .xm */
		}
		if (err && !zifi_kind(kind)) set_layout(CH_WAV);   /* not played: no meters (ZiFi32's: the box there) */
		if (vol != 256 && s) mv_snd_volume(s, vol, vol);
		base = 0; played0 = s ? mv_snd_played(s) : 0;
		unlock();
	}
	seek_pending = 0;
	buttons();
	redraw();
	if (cur >= 0 && !err) {                 /* drawn first: the stream not starved by it */
		st = ST_STOP;
		set_state(ST_PLAY);
		buttons();
		if (err) redraw();                  /* no module, no network, busy */
		else mv_win_update(w, 0);
	}
}
static void show_err(const char *where, mv_err_t e)   /* an address not opened (a list by the address) */
{
	close_file();
	list_free();
	if ((ents[0].where = malloc(strlen(where) + 1))) { strcpy(ents[0].where, where); nn = 1; cur = 0; }
	title();
	kind = K_NET;
	set_layout(CH_BIG);
	snprintf(name, sizeof name, "%s", where);
	info[0] = 0;
	err = e;
	buttons();
	redraw();
}
static int list_from(const char *data, size_t n, const char *where)   /* a list's lines: the entries (0: none) */
{
	char base[1024];
	const char *sl = strrchr(where, '/');
	size_t bl = sl ? (size_t)(sl - where) + 1 : 0;
	if (bl >= sizeof base) bl = sizeof base - 1;
	memcpy(base, where, bl);
	base[bl] = 0;
	list_free();
	nn = pl_parse(data, n, base, ents, NAMES_MAX);
	list_ver++;
	const char *q = strchr(sl ? sl + 1 : where, '?');
	size_t ln = q ? (size_t)(q - (sl ? sl + 1 : where)) : strlen(sl ? sl + 1 : where);
	if (ln >= sizeof list_name) ln = sizeof list_name - 1;
	memcpy(list_name, sl ? sl + 1 : where, ln);
	list_name[ln] = 0;
	if (!list_name[0]) snprintf(list_name, sizeof list_name, "%s", "list");
	cur = nn ? 0 : -1;
	return nn;
}
#define LIST_MAX (64 * 1024)
static void open_list(const char *p)    /* M3U / PLS: a file, or by an address (mv_net_fetch) */
{
	char *d = malloc(LIST_MAX);
	if (!d) { show_err(p, MV_ENOMEM); return; }
	int32_t fd, r = 0;
	size_t n = 0;
	if (pl_is_url(p)) {
		struct mv_net_fetch fi = { .size = sizeof fi };
		close_file();                       /* Н2.4 board: the old song stayed shown for the seconds of the fetch */
		kind = K_NET; err = 0;
		set_layout(CH_BIG);
		snprintf(name, sizeof name, "%s", p);
		snprintf(info, sizeof info, "%s", T(63, "Connecting…"));
		buttons();
		redraw();
		fd = mv_net_fetch(p, &fi);
	} else fd = mv_open(p, MV_O_RDONLY, 0);
	if (fd < 0) { free(d); show_err(p, fd == MV_ENOENT ? MV_EIO : fd); return; }
	while (n < LIST_MAX && (r = mv_read(fd, d + n, (uint32_t)(LIST_MAX - n))) > 0) n += (size_t)r;
	mv_close(fd);
	if (r < 0 && !n) { free(d); show_err(p, r); return; }
	int got = list_from(d, n, p);
	free(d);
	if (!got) { show_err(p, MV_EINVAL); return; }
	show(cur);
}
static void open_path(const char *p)    /* a path from the shell may be relative: from the current folder (О7.5, the board) */
{
	char abs[300];
	if (p && pl_is_url(p)) {                /* Н2.3: an address */
		if (kind_of(p) == K_LIST) { open_list(p); return; }
		list_free();
		if ((ents[0].where = malloc(strlen(p) + 1))) { strcpy(ents[0].where, p); nn = 1; cur = 0; }
		show(cur);
		return;
	}
	if (p && p[0] && p[0] != '/' && getcwd(abs, sizeof abs)) {
		size_t n = strlen(abs);
		snprintf(abs + n, sizeof abs - n, "%s%s", n && abs[n - 1] == '/' ? "" : "/", p);
		p = abs;
	}
	if (!p || p[0] != '/') { redraw(); return; }   /* nothing to open: the window drawn all the same */
	if (kind_of(p) == K_LIST) { open_list(p); return; }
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
	struct mv_win_new n = { sizeof n, T(31, "About"), MV_WIN_CENTER, MV_WIN_CENTER, 340, 160, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&n);
	if (!d) return;
	mv_ui_t *du = mv_ui_new(d);
	mv_surface_t *ic = mv_surface_new(48, 48, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	int32_t ok = -1;
	if (du) {
		struct mv_ui_item it = { sizeof it, MV_UI_BUTTON, MV_UI_DEFAULT, 340 - 96, 160 - 40, 80, 0, 0, 0, 0, "OK", 0, 0, 0, 0, 0 };
		ok = mv_ui_add(du, &it);
		mv_ui_draw(du);
	}
	mv_surface_t *sf = mv_win_surface(d);
	if (sf) {
		if (ic) { mv_put(ic, 0, 0, picon48_wav, 48, 48, 96, MV_FMT_ARGB4444); mv_blend(sf, 16, 16, ic, 0); }
		mv_text(sf, b13, 80, 34, T(0, "Player"), -1, C_TEXT);
		mv_text(sf, r13, 80, 54, T(70, "WAV, MOD, MIDI; with ZiFi32 MP3, OGG, FLAC,"), -1, C_DIM);
		mv_text(sf, r13, 80, 72, T(71, "AAC, XM, S3M, the radio"), -1, C_DIM);
		mv_text(sf, r13, 80, 90, "Malvina, 2026 · micromod (c) M. Cameron", -1, C_DIM);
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

/* ---------------------------------------------------------------- «Открыть адрес…» (Н2.3, n23-play.png E) */
#define RECENT 10
#define RECENT_FILE "/disk/System/Settings/play.cfg"   /* as the other programs' settings */
static char recent[RECENT][1024];
static int nrecent;
static void recent_load(void)           /* "url <address>" lines, the newest first */
{
	nrecent = 0;
	char *b = malloc(RECENT * 1040);
	int32_t fd = b ? mv_open(RECENT_FILE, MV_O_RDONLY, 0) : -1, n = fd >= 0 ? mv_read(fd, b, RECENT * 1040 - 1) : 0;
	if (fd >= 0) mv_close(fd);
	if (n < 0) n = 0;
	if (b) b[n] = 0;
	for (char *l = b; l && *l && nrecent < RECENT;) {
		char *e = strchr(l, '\n');
		if (e) *e = 0;
		if (!strncmp(l, "url ", 4) && pl_is_url(l + 4)) snprintf(recent[nrecent++], sizeof recent[0], "%s", l + 4);
		l = e ? e + 1 : 0;
	}
	free(b);
}
static void recent_add(const char *a)   /* a at the top, once; 10 kept */
{
	char keep[RECENT][1024];
	int k = 0;
	snprintf(keep[k++], sizeof keep[0], "%s", a);
	for (int j = 0; j < nrecent && k < RECENT; j++) if (strcmp(recent[j], a)) snprintf(keep[k++], sizeof keep[0], "%s", recent[j]);
	memcpy(recent, keep, sizeof keep);
	nrecent = k;
	int32_t fd = mv_open(RECENT_FILE, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return;
	for (int j = 0; j < nrecent; j++) { mv_write(fd, "url ", 4); mv_write(fd, recent[j], (uint32_t)strlen(recent[j])); mv_write(fd, "\n", 1); }
	mv_close(fd);
}
static int addr_dialog(char *out, size_t n)   /* 1: an address to open in out */
{
	enum { AW = 440, AH = 206 };
	struct mv_win_new nw = { sizeof nw, T(72, "Open address"), MV_WIN_CENTER, MV_WIN_CENTER, AW, AH, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&nw);
	if (!d) return 0;
	mv_ui_t *du = mv_ui_new(d);
	if (!du) { mv_win_close(d); return 0; }
	recent_load();
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_LABEL, 0, 16, 10, AW - 32, 0, 0, 0, 0, T(73, "The address of a sound, a radio or a list (http, https, M3U, PLS):"), 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_FIELD, 0, 16, 34, AW - 32, 0, 0, 0, 0, nrecent ? recent[0] : "", "https://", 0, 1023, 0, 0 },
		{ sizeof it[0], MV_UI_LABEL, 0, 16, 68, AW - 32, 0, 0, 0, 0, T(74, "Recent:"), 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_LIST, 0, 16, 88, AW - 32, 70, 0, 0, 0, "", 0, -1, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_CANCEL, AW - 14 - 110 - 10 - 100, AH - 40, 100, 0, 0, 0, 0, T(75, "Cancel"), 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_DEFAULT, AW - 14 - 110, AH - 40, 110, 0, 0, 0, 0, T(76, "Open"), 0, 0, 0, 0, 0 },
	};
	for (unsigned k = 0; k < sizeof it / sizeof it[0]; k++) mv_ui_add(du, &it[k]);
	const char *rows[RECENT];
	for (int k = 0; k < nrecent; k++) rows[k] = recent[k];
	mv_ui_items(du, 4, rows, (uint32_t)nrecent);
	mv_ui_focus(du, 2);
	mv_ui_edit(du, MV_UI_ALL);
	mv_ui_draw(du);
	mv_win_update(d, 0);
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	int ok = 0;
	for (;;) {
		int got = mv_event(&e, mv_ui_timeout(du)) == 1;
		if (got && e.win != d) {
			if (e.type == MV_EV_CLOSE && e.win == w) break;
			continue;
		}
		if (got && e.type == MV_EV_CLOSE) break;
		if (mv_ui_event(du, got ? &e : 0, &a) != 1) continue;
		if (a.what == MV_UI_PRESS && a.id == 5) break;
		if (a.what == MV_UI_CHANGE && a.id == 4 && a.value >= 0 && a.value < nrecent) { mv_ui_text(du, 2, recent[a.value]); continue; }
		if ((a.what == MV_UI_PRESS && a.id == 6) || (a.what == MV_UI_ENTER && (a.id == 2 || a.id == 4))) {
			if (a.id == 4 && a.value >= 0 && a.value < nrecent) mv_ui_text(du, 2, recent[a.value]);
			mv_ui_text_get(du, 2, out, (uint32_t)n);
			char *t = out;                  /* spaces around: dropped */
			while (*t == ' ') t++;
			memmove(out, t, strlen(t) + 1);
			for (size_t k = strlen(out); k && out[k - 1] == ' '; k--) out[k - 1] = 0;
			if (pl_is_url(out) && !strchr(out, ' ')) { ok = 1; break; }
			{ const char *okb[1] = { "OK" }; mv_ui_alert(du, T(72, "Open address"), T(77, "An address starts with http:// or https:// and has no spaces."), okb, 1); }
		}
	}
	mv_ui_free(du);
	mv_win_close(d);
	if (ok) recent_add(out);
	redraw();
	return ok;
}

/* ---------------------------------------------------------------- the menu, the loop */
enum { M_PREV = 1001, M_NEXT, M_CLOSE, M_PAUSE, M_STOP, M_BACK, M_FWD, M_ABOUT, M_URL };
static struct mv_menu_item menu[] = {   /* the texts at the start (the catalog's) */
	{ 0, 1, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_URL, 0, 1, 0, 0x0F, MV_MOD_CTRL, 0, 0 }, /* Ctrl+L (Н2.3) */
	{ 0, 92, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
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

static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&b13, 0, 13, MV_FONT_BOLD);
	th_font(&r13, 0, 13, 0);
	th_font(&r12, 0, 12, 0);
	th_font(&r11, 0, 11, 0);
}
int main(int argc, char **argv)
{
	l10n_cat = mv_cat_open("play");
	stats_file = mv_getenv("PLAY_STATS");  /* Б2.1 */
	stats_reset(mv_time_us());
	menu[0].text = T(1, "File");
	menu[1].text = T(78, "Open address…");
	menu[3].text = T(2, "Previous");
	menu[4].text = T(3, "Next");
	menu[6].text = T(4, "Close");
	menu[7].text = T(5, "Playback");
	menu[8].text = T(6, "Pause / Play");
	menu[9].text = T(8, "Stop");
	menu[11].text = T(9, "Back 5 s");
	menu[12].text = T(10, "Forward 5 s");
	menu[13].text = T(30, "Help");
	menu[14].text = T(31, "About");
	int k0 = argc > 1 ? kind_of(argv[1]) : K_NONE;   /* opened at the file's height: not resized right after */
	wh = body_h = k0 == K_NONE || k0 == K_WAV ? CH_WAV : CH_BIG;
	struct mv_win_new n = { sizeof n, T(0, "Player"), MV_WIN_CENTER, MV_WIN_CENTER, CW, wh, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	th_take();
	fonts();
	if (!(w = mv_win_open(&n))) return 1;
	ui_build();
	if (!u) return 1;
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
	uint64_t last_tick = 0, last_meter = 0;
	for (;;) {
		uint32_t to = MV_FOREVER;
		if (st == ST_PLAY) to = METER_US;    /* the meters; the times every 100 ms (the feeder fills) */
		if (seek_pending) to = to < 50000 ? to : 50000;
		uint32_t ut = mv_ui_timeout(u);
		if (ut < to) to = ut;
		int got = mv_event(&e, to) == 1;
		if (th_new()) { fonts(); if (lit[0]) { for (int k = 0; k < 2; k++) if (lit[k]) { mv_surface_free(lit[k]); lit[k] = 0; } } mv_ui_draw(u); redraw(); }
		uint64_t now = mv_time_us();
		if (st == ST_PLAY && now - last_meter >= METER_US) { last_meter = now; meter_tick(); }   /* О15.8 */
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
			case M_URL: { static char a[1024]; if (addr_dialog(a, sizeof a)) open_path(a); break; }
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
		} else if (a.what == MV_UI_ENTER && a.id == S_LIST) {
			if (a.value >= 0 && a.value < nn) show(a.value);
		} else if (a.what == MV_UI_CHANGE && a.id == S_VOL) {
			uint32_t was = vol;
			vol = (uint32_t)a.value;
			if (s) mv_snd_volume(s, vol, vol);
			if (pfd >= 0 && kind != K_TRK) { lock(); mv_net_play_ctl(pfd, MV_PLAY_VOLUME, (int32_t)z_atten(vol)); unlock(); }
			if (!was != !vol) { rect(CW - 143, body_h - 46, 16, 16, C_PAGE); put_icon(vol ? pglyph_spk : pglyph_spk0, CW - 143, body_h - 46, 16); mv_win_update(w, 0); }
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
