/* Н2.2 n2play, the first task of the OS image: the ZiFi32's sound of the net task (os/net/net.c: mv_net_play,
 * mv_net_play_ctl / _state / _meta / _vis) against the emulator's ZiFi32 (src/emu/zifi32.c: its player, tracker,
 * radio) and the HTTP server of n1zifi (tests/n1zifi/servers.py: its port in /disk/ports.txt). The files of the image
 * (mkimg.sh): a.wav (3 s, 44.1 kHz, 16 bit stereo: its frames, as the module played them, run.sh compares with the
 * file), m.xm, m.mod, bad.xm. /disk/mode.txt: "main" (--zifi --zifi-state 1: joined), "unjoined" (--zifi), "none"
 * (no ZiFi32), "restart" (--zifi --zifi-state 1 --zifi-faults 1: it restarts at the 5th STREAM_READ / READ_OBJECT of a fetch), "old"
 * (--zifi-faults 2: a firmware without the asynchronous HTTP: only the fetches while the sound plays, by the stream).
 * Н3.1: fetches while the sound plays (the asynchronous HTTP of the firmware, run.sh counts its commands). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "net.h"
#include "libs.h"
#include "fs.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_net_start(void);
mv_err_t __mv_net_quit(void);
mv_err_t __mv_fs_quit(void);
void __mv_stream_count(uint32_t *npipes, uint32_t *nends);

static int bad;
static void say(const char *f, ...)
{
	char b[256];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-52s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-52s %s  %s\n", what, got, ok ? "ok" : "WRONG");
	if (!ok) { say("    want %s\n", want); bad++; }
}
static long in_use(void) { uint32_t a, b; __mv_stream_count(&a, &b); return (long)(a * 1000 + b); }
static void wait_free(long want) { for (int i = 0; i < 300 && in_use() != want; i++) mv_sleep_us(10000); }
static uint8_t pat(uint32_t i) { return (uint8_t)((i * 7 + (i >> 8)) & 255); }
static uint32_t port_http;
static char url[200];

static void read_file(const char *path, char *b, uint32_t n)
{
	int32_t f = mv_open(path, MV_O_RDONLY, 0);
	int32_t k = f >= 0 ? mv_read(f, b, n - 1) : -1;
	b[k > 0 ? k : 0] = 0;
	if (f >= 0) mv_close(f);
}

static struct mv_net_play st;
static void state(int32_t fd) { st.size = sizeof st; mv_net_play_state(fd, &st); }
static int wait_state(int32_t fd, int want, int secs)   /* 1: it came */
{
	for (int i = 0; i < secs * 50; i++) { state(fd); if (st.state == want) return 1; mv_sleep_us(20000); }
	return 0;
}

static uint8_t buf[8192];
/* a file of the image into the play (pieces of odd sizes); the bytes written */
static long put_file(int32_t fd, const char *path, uint32_t from, uint32_t upto)
{
	static const uint32_t piece[4] = { 1001, 4096, 333, 7777 };
	int32_t f = mv_open(path, MV_O_RDONLY, 0);
	if (f < 0) return f;
	if (from) mv_seek(f, from, MV_SEEK_SET, 0);
	long done = 0;
	for (int i = 0; from + (uint32_t)done < upto; i++) {
		uint32_t n = piece[i & 3];
		if (n > upto - from - (uint32_t)done) n = upto - from - (uint32_t)done;
		int32_t r = mv_read(f, buf, n);
		if (r <= 0) break;
		int32_t w = mv_write(fd, buf, (uint32_t)r);
		if (w != r) { mv_close(f); return w < 0 ? w : -1000; }
		done += r;
	}
	mv_close(f);
	return done;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	char b[256], mode[16];
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	check("the fs task starts", __mv_fs_start(), 0);
	read_file("/disk/ports.txt", b, sizeof b);
	unsigned long q0 = 0, q1 = 0;
	check("the port of the PC's server", sscanf(b, "%lu %lu", &q0, &q1), 2);
	port_http = (uint32_t)q0;
	read_file("/disk/mode.txt", mode, sizeof mode);
	for (char *c = mode; *c; c++) if (*c == '\n') *c = 0;
	const uint32_t wav_len = 44 + 26 + 529200, frames = 132300;   /* the header, a LIST chunk, 3 s */
	int32_t fd, fd2;

	check("before the net task: MV_ENOSYS", mv_net_play(MV_PLAY_STREAM, 0, 0), MV_ENOSYS);
	check("the net task starts", __mv_net_start(), 0);

	/* the arguments */
	check("mode 0: MV_EINVAL", mv_net_play(0, 0, 0), MV_EINVAL);
	check("mode 5: MV_EINVAL", mv_net_play(5, 0, 0), MV_EINVAL);
	check("a stream of format 7: MV_EINVAL", mv_net_play(MV_PLAY_STREAM | 7 << 8, 0, 0), MV_EINVAL);
	check("a stream with a URL: MV_EINVAL", mv_net_play(MV_PLAY_STREAM, "http://a/", 0), MV_EINVAL);
	check("a stream with a size: MV_EINVAL", mv_net_play(MV_PLAY_STREAM, 0, 100), MV_EINVAL);
	check("a module of 0 bytes: MV_EINVAL", mv_net_play(MV_PLAY_MODULE, 0, 0), MV_EINVAL);
	check("a module of 17 MB: MV_EINVAL", mv_net_play(MV_PLAY_MODULE, 0, 17u << 20), MV_EINVAL);
	check("a module of format MP3: MV_EINVAL", mv_net_play(MV_PLAY_MODULE | MV_PLAY_MP3 << 8, 0, 100), MV_EINVAL);
	check("the radio without a URL: MV_EFAULT", mv_net_play(MV_PLAY_RADIO, 0, 0), MV_EFAULT);
	check("the radio of ftp://: MV_EINVAL", mv_net_play(MV_PLAY_RADIO, "ftp://a/b", 0), MV_EINVAL);
	check("a URL with a space: MV_EINVAL", mv_net_play(MV_PLAY_URL, "http://a b/", 0), MV_EINVAL);

	if (!strcmp(mode, "none")) {             /* a board without the ZiFi32 */
		check("none: MV_ENODEV", mv_net_play(MV_PLAY_STREAM, 0, 0), MV_ENODEV);
		check("  mixing off", SND_ESP & 1, 0);
		goto end;
	}
	for (int i = 0; i < 100 && (SND_ESP & 1) == 0; i++) mv_sleep_us(10000);
	check("the module found: its sound mixed (SND E0300E)", SND_ESP & 0x8001, 0x8001);

	if (!strcmp(mode, "unjoined")) {
		check("not joined: the radio MV_ENETDOWN", mv_net_play(MV_PLAY_RADIO, "http://radio.test/live", 0), MV_ENETDOWN);
		check("  a file of a URL MV_ENETDOWN", mv_net_play(MV_PLAY_URL, "http://radio.test/a.mp3", 0), MV_ENETDOWN);
		fd = mv_net_play(MV_PLAY_STREAM, 0, 0);
		check("  a stream needs no network", fd >= 0, 1);
		check("  the WAV's first 100000 bytes", put_file(fd, "/disk/a.wav", 0, 100000), 100000);
		check("  it plays", wait_state(fd, MV_PLAY_S_PLAY, 2), 1);
		mv_close(fd);
		goto end;
	}
	if (!strcmp(mode, "old")) goto fetches;
	if (!strcmp(mode, "restart")) {          /* the module restarts in a fetch: the sound goes with it */
		fd = mv_net_play(MV_PLAY_STREAM, 0, 0);
		check("a stream", fd >= 0, 1);
		check("  the WAV's first 50000 bytes", put_file(fd, "/disk/a.wav", 0, 50000), 50000);
		check("  it plays", wait_state(fd, MV_PLAY_S_PLAY, 2), 1);
		snprintf(url, sizeof url, "http://127.0.0.1:%lu/len/20000", (unsigned long)port_http);
		fd2 = mv_net_fetch(url, 0);
		check("a fetch", fd2 >= 0, 1);
		int32_t r;
		while ((r = mv_read(fd2, buf, sizeof buf)) > 0) ;
		check("  the restart ends it: MV_ECONNRESET", r, MV_ECONNRESET);
		mv_close(fd2);
		state(fd);
		check("  the sound: MV_PLAY_S_ERROR", st.state, MV_PLAY_S_ERROR);
		check("  its error MV_ECONNRESET", st.error, MV_ECONNRESET);
		check("  a write: MV_ECONNRESET", mv_write(fd, buf, 100), MV_ECONNRESET);
		check("  a ctl: MV_ECONNRESET", mv_net_play_ctl(fd, MV_PLAY_PAUSE, 1), MV_ECONNRESET);
		mv_close(fd);
		fd = mv_net_play(MV_PLAY_STREAM, 0, 0);
		check("a stream again", fd >= 0, 1);
		check("  20000 bytes (the first piece: 16 KB)", put_file(fd, "/disk/a.wav", 0, 20000), 20000);
		check("  it plays", wait_state(fd, MV_PLAY_S_PLAY, 2), 1);
		mv_close(fd);
		for (int i = 0; i < 100 && (SND_ESP & 1) == 0; i++) mv_sleep_us(10000);
		check("  mixed", SND_ESP & 1, 1);
		goto end;
	}

	/* main: a WAV written while a fetch reads (they take turns at the module) */
	snprintf(url, sizeof url, "http://127.0.0.1:%lu/len/100000", (unsigned long)port_http);
	fd2 = mv_net_fetch(url, 0);
	check("a fetch of 100000 bytes", fd2 >= 0, 1);
	fd = mv_net_play(MV_PLAY_STREAM, 0, 0);
	check("a stream (the format from the data)", fd >= 0, 1);
	check("  a second: MV_EBUSY", mv_net_play(MV_PLAY_STREAM, 0, 0), MV_EBUSY);
	check("  read: MV_EBADF", mv_read(fd, buf, 10), MV_EBADF);
	{
		struct mv_pollfd pl = { fd, MV_POLL_OUT | MV_POLL_IN, 0 };
		check("  poll: room to write", mv_poll(&pl, 1, 0) * 100 + pl.revents, 100 + MV_POLL_OUT);
	}
	{
		int32_t f = mv_open("/disk/a.wav", MV_O_RDONLY, 0);
		static const uint32_t piece[4] = { 1001, 4096, 333, 7777 };
		long wrote = 0, got = 0;
		int fdone = 0, wdone = 0;
		for (int i = 0; !fdone || !wdone; i++) {
			if (!wdone) {
				int32_t r = mv_read(f, buf, piece[i & 3]);
				if (r > 0) { if (mv_write(fd, buf, (uint32_t)r) != r) { wdone = 1; wrote = -1; } else wrote += r; }
				else { wdone = 1; check("  END", mv_net_play_ctl(fd, MV_PLAY_END, 0), 0); }
			}
			if (!fdone) {
				int32_t r = mv_read(fd2, buf + 4096, 4096);
				if (r <= 0) fdone = 1;
				for (int32_t k = 0; k < r && got >= 0; k++) if (buf[4096 + k] != pat((uint32_t)(got + k))) got = -1000000;
				if (r > 0) got += r;
			}
		}
		mv_close(f);
		check("  all of the WAV written", wrote, wav_len);
		check("  all of the fetch read meanwhile", got, 100000);
		mv_close(fd2);
	}
	check("  a write after END: MV_EPIPE", mv_write(fd, buf, 4), MV_EPIPE);
	state(fd);
	check("  its format: WAV", st.fmt, MV_PLAY_WAV);
	check("  44100 Hz, 2 channels, 16 bit", (long)st.rate * 100 + st.channels * 10 + (st.bits == 16), 4410021);
	check("  its length: 3 s", (long)st.total, (long)frames);
	check("  seekable", (st.flags & MV_PLAY_F_SEEKABLE) != 0, 1);
	check("  played to the end", wait_state(fd, MV_PLAY_S_ENDED, 8), 1);
	check("  all of its frames", (long)st.played, (long)frames);
	check("  END taken", (st.flags & MV_PLAY_F_END) != 0, 1);
	check("  no underruns", st.underruns, 0);
	check("  nothing buffered", (long)st.buffered, 0);
	check("volume 255: MV_EINVAL", mv_net_play_ctl(fd, MV_PLAY_VOLUME, 255), MV_EINVAL);
	check("pause 2: MV_EINVAL", mv_net_play_ctl(fd, MV_PLAY_PAUSE, 2), MV_EINVAL);
	check("seek -1: MV_EINVAL", mv_net_play_ctl(fd, MV_PLAY_SEEK, -1), MV_EINVAL);
	check("op 9: MV_EINVAL", mv_net_play_ctl(fd, 9, 0), MV_EINVAL);
	check("meta 2: MV_EINVAL", mv_net_play_meta(fd, 2, b, sizeof b), MV_EINVAL);
	check("state of a file: MV_EBADF", mv_net_play_state(0, &st), MV_EBADF);
	mv_close(fd);
	wait_free(0);
	check("closed: nothing in use", in_use(), 0);

	/* a seek: what was written before is dropped (the module's and the ring's: paused, all of the WAV written, 512 KB
	 * at the module, the rest in the ring), on from the byte (to its next frame) */
	fd = mv_net_play(MV_PLAY_STREAM | MV_PLAY_WAV << 8, 0, 0);
	check("a stream (WAV)", fd >= 0, 1);
	check("  pause", mv_net_play_ctl(fd, MV_PLAY_PAUSE, 1), 0);
	check("  all of it", put_file(fd, "/disk/a.wav", 0, wav_len), wav_len);
	mv_sleep_us(200000);
	state(fd);
	check("  buffered: all of it", (long)st.buffered, (long)(wav_len - 70));
	const uint32_t at = 70 + 4 * 120000 + 2;   /* within frame 120000: on from 120001 */
	check("  seek", mv_net_play_ctl(fd, MV_PLAY_SEEK, (int32_t)at), 0);
	check("  on", mv_net_play_ctl(fd, MV_PLAY_PAUSE, 0), 0);
	check("  the rest from there", put_file(fd, "/disk/a.wav", at, wav_len), (long)(wav_len - at));
	check("  END (again after the seek)", mv_net_play_ctl(fd, MV_PLAY_END, 0), 0);
	check("  played to the end", wait_state(fd, MV_PLAY_S_ENDED, 8), 1);
	check("  the frames after the seek", (long)st.played, (long)(frames - 120001));
	check("  no underruns", st.underruns, 0);
	mv_close(fd);

	/* pause (before the data: nothing plays; all of the WAV: the module's 512 KB full, the rest waits in the ring),
	 * END while it waits, volume, the spectrum */
	fd = mv_net_play(MV_PLAY_STREAM, 0, 0);
	check("a stream", fd >= 0, 1);
	check("  pause", mv_net_play_ctl(fd, MV_PLAY_PAUSE, 1), 0);
	check("  all of the WAV", put_file(fd, "/disk/a.wav", 0, wav_len), wav_len);
	check("  END", mv_net_play_ctl(fd, MV_PLAY_END, 0), 0);
	mv_sleep_us(200000);
	state(fd);
	check("  paused: nothing played", (long)st.played * 10 + ((st.flags & MV_PLAY_F_PAUSED) != 0), 1);
	check("  all of it buffered (the module, the ring)", (long)st.buffered, (long)(wav_len - 70));
	check("  END not yet given", (st.flags & MV_PLAY_F_END) != 0, 0);
	check("  volume -6 dB", mv_net_play_ctl(fd, MV_PLAY_VOLUME, 12), 0);
	check("  on", mv_net_play_ctl(fd, MV_PLAY_PAUSE, 0), 0);
	state(fd);
	check("  not paused (the state at once)", st.flags & MV_PLAY_F_PAUSED, 0);
	mv_sleep_us(300000);
	state(fd);
	check("  played on", st.played > 8000 && st.state == MV_PLAY_S_PLAY, 1);
	{
		uint8_t lv[20];
		check("  the spectrum: asked", mv_net_play_vis(fd, lv), 0);
		mv_sleep_us(100000);
		mv_net_play_vis(fd, lv);
		check("  levels (the pattern: near 0 dB, before the volume)", lv[16] > 110 && lv[17] > 110, 1);
		check("  from an analysis", lv[18] & 1, 1);
		uint8_t s0 = lv[19];
		mv_sleep_us(100000);
		mv_net_play_vis(fd, lv);
		check("  polled on (seq)", (uint8_t)(lv[19] - s0) >= 3, 1);
	}
	check("  pause", mv_net_play_ctl(fd, MV_PLAY_PAUSE, 1), 0);
	state(fd);
	uint32_t p0 = st.played;
	mv_sleep_us(200000);
	state(fd);
	check("  paused: not on", (long)(st.played - p0), 0);
	check("  on", mv_net_play_ctl(fd, MV_PLAY_PAUSE, 0), 0);
	check("  played to the end", wait_state(fd, MV_PLAY_S_ENDED, 6), 1);
	check("  all of its frames", (long)st.played, (long)frames);
	check("  no underruns", st.underruns, 0);
	mv_close(fd);
	wait_free(0);

	/* modules */
	fd = mv_net_play(MV_PLAY_MODULE, 0, 5001);
	check("a module of 5001 bytes (the format from it)", fd >= 0, 1);
	check("  volume: MV_ENOSYS", mv_net_play_ctl(fd, MV_PLAY_VOLUME, 0), MV_ENOSYS);
	check("  seek: MV_ESPIPE", mv_net_play_ctl(fd, MV_PLAY_SEEK, 0), MV_ESPIPE);
	check("  more than its size: MV_EINVAL", mv_write(fd, buf, 5002), MV_EINVAL);
	check("  all of it", put_file(fd, "/disk/m.xm", 0, 5001), 5001);
	check("  a byte more: MV_EINVAL", mv_write(fd, buf, 1), MV_EINVAL);
	check("  it plays", wait_state(fd, MV_PLAY_S_PLAY, 3), 1);
	check("  XM", st.fmt, MV_PLAY_XM);
	check("  a pass: 2 s", (long)st.total, 88200);
	check("  one pass, then the end", wait_state(fd, MV_PLAY_S_ENDED, 6), 1);
	mv_close(fd);
	fd = mv_net_play(MV_PLAY_MODULE | MV_PLAY_MOD << 8, 0, 2002);
	check("a MOD paused before it is written", fd >= 0, 1);
	check("  pause", mv_net_play_ctl(fd, MV_PLAY_PAUSE, 1), 0);
	check("  all of it", put_file(fd, "/disk/m.mod", 0, 2002), 2002);
	mv_sleep_us(300000);
	state(fd);
	check("  not playing", (long)st.played * 10 + (st.flags & MV_PLAY_F_PAUSED ? 1 : 0), 1);
	check("  on", mv_net_play_ctl(fd, MV_PLAY_PAUSE, 0), 0);
	mv_sleep_us(300000);
	state(fd);
	check("  playing", st.state == MV_PLAY_S_PLAY && st.played > 4410, 1);
	check("  pause", mv_net_play_ctl(fd, MV_PLAY_PAUSE, 1), 0);
	mv_sleep_us(200000);
	state(fd);
	p0 = st.played;
	mv_sleep_us(200000);
	state(fd);
	check("  paused: not on", (long)(st.played - p0) * 10 + st.state, MV_PLAY_S_PLAY);
	check("  on", mv_net_play_ctl(fd, MV_PLAY_PAUSE, 0), 0);
	mv_sleep_us(100000);
	mv_close(fd);                            /* playing, in its middle: stopped, its object deleted (run.sh) */
	fd = mv_net_play(MV_PLAY_MODULE | MV_PLAY_XM << 8, 0, 3000);
	check("not an XM", fd >= 0, 1);
	check("  all of it", put_file(fd, "/disk/bad.xm", 0, 3000), 3000);
	check("  MV_PLAY_S_ERROR", wait_state(fd, MV_PLAY_S_ERROR, 3), 1);
	check("  MV_ENOEXEC", st.error, MV_ENOEXEC);
	mv_close(fd);
	wait_free(0);

	/* the radio */
	fd = mv_net_play(MV_PLAY_RADIO, "http://radio.test/live", 0);
	check("the radio", fd >= 0, 1);
	check("  write: MV_EBADF", mv_write(fd, buf, 4), MV_EBADF);
	check("  seek: MV_ESPIPE", mv_net_play_ctl(fd, MV_PLAY_SEEK, 0), MV_ESPIPE);
	check("  END: MV_EINVAL", mv_net_play_ctl(fd, MV_PLAY_END, 0), MV_EINVAL);
	check("  it plays", wait_state(fd, MV_PLAY_S_PLAY, 3), 1);
	check("  from a URL, not a file", st.flags & (MV_PLAY_F_URL | MV_PLAY_F_FILE), MV_PLAY_F_URL);
	mv_sleep_us(100000);
	check("  the station: its length", mv_net_play_meta(fd, 0, b, sizeof b), 10);
	check_s("  the station", b, "Malvina FM");
	mv_net_play_meta(fd, 1, b, sizeof b);
	check_s("  the title", b, "Song 1");
	check("  cut to 4 bytes: the whole length", mv_net_play_meta(fd, 0, b, 4), 10);
	check_s("  cut", b, "Mal");
	for (int i = 0; i < 150; i++) { mv_net_play_meta(fd, 1, b, sizeof b); if (strcmp(b, "Song 1")) break; mv_sleep_us(20000); }
	check_s("  a new title", b, "Song 2");
	check("  pause", mv_net_play_ctl(fd, MV_PLAY_PAUSE, 1), 0);
	mv_close(fd);
	fd = mv_net_play(MV_PLAY_URL | MV_PLAY_MP3 << 8, "https://music.test/a.mp3", 0);
	check("a file of a URL", fd >= 0, 1);
	check("  it plays", wait_state(fd, MV_PLAY_S_PLAY, 3), 1);
	check("  a file, seekable", st.flags & (MV_PLAY_F_URL | MV_PLAY_F_FILE | MV_PLAY_F_SEEKABLE), MV_PLAY_F_URL | MV_PLAY_F_FILE | MV_PLAY_F_SEEKABLE);
	check("  its length", (long)st.length, 600000);
	check("  seek near its end", mv_net_play_ctl(fd, MV_PLAY_SEEK, 580000), 0);
	state(fd);
	check("  from there", st.pos >= 580000 && st.pos < 590000, 1);
	check("  played to the end", wait_state(fd, MV_PLAY_S_ENDED, 4), 1);
	mv_close(fd);
fetches:
	/* Н3.1: fetches while the sound is open: by the asynchronous HTTP (STREAM_READ would hold the module); too big for
	 * its object (2 MiB), a short body: by the stream; read in part and closed: the object deleted */
	fd = mv_net_play(MV_PLAY_RADIO, "http://radio.test/live", 0);
	check("Н3.1: the radio for the fetches", fd >= 0 && wait_state(fd, MV_PLAY_S_PLAY, 3), 1);
	{
		struct mv_net_fetch fi = { sizeof fi, 0 };
		snprintf(url, sizeof url, "http://127.0.0.1:%lu/len/50000", (unsigned long)port_http);
		fd2 = mv_net_fetch(url, &fi);
		check("  a fetch of 50000 bytes, its length", fd2 >= 0 ? (long)fi.length : fd2, 50000);
		long got = 0;
		int32_t r;
		/* read slowly, 1000 bytes at a time: the ring full each time, its room kept (an odd room) */
		while ((r = mv_read(fd2, buf, 1000)) > 0 && (mv_sleep_us(20000), 1))
			for (int32_t k = 0; k < r; k++, got++) if (buf[k] != pat((uint32_t)got)) { got = -1000000; break; }
		check("  all of it, the bytes right", got, 50000);
		check("  then the end (0)", r, 0);
		mv_close(fd2);
		state(fd);
		check("  the sound still plays", st.state, MV_PLAY_S_PLAY);
		snprintf(url, sizeof url, "http://127.0.0.1:%lu/404", (unsigned long)port_http);
		check("  404: MV_ENOENT", mv_net_fetch(url, 0), MV_ENOENT);
		snprintf(url, sizeof url, "http://127.0.0.1:%lu/cut/20000", (unsigned long)port_http);
		fd2 = mv_net_fetch(url, 0);
		got = 0;
		while ((r = mv_read(fd2, buf, sizeof buf)) > 0) got += r;
		check("  a short body (by the stream): MV_ECONNRESET", fd2 >= 0 ? r : fd2, MV_ECONNRESET);
		check("  its half", got, 10000);
		mv_close(fd2);
		snprintf(url, sizeof url, "http://127.0.0.1:%lu/len/2200000", (unsigned long)port_http);
		fd2 = mv_net_fetch(url, &fi);
		check("  2200000 bytes (over 2 MiB: by the stream), its length", fd2 >= 0 ? (long)fi.length : fd2, 2200000);
		got = 0;
		while (got < 20000 && (r = mv_read(fd2, buf, sizeof buf)) > 0)
			for (int32_t k = 0; k < r; k++, got++) if (buf[k] != pat((uint32_t)got)) { got = -1000000; break; }
		check("  its first bytes right", got >= 20000, 1);
		mv_close(fd2);
		snprintf(url, sizeof url, "http://127.0.0.1:%lu/len/30000", (unsigned long)port_http);
		fd2 = mv_net_fetch(url, 0);
		got = 0;
		while (fd2 >= 0 && got < 1000 && (r = mv_read(fd2, buf + got, (uint32_t)(1000 - got))) > 0) got += r;
		check("  30000 bytes: 1000 read, closed", got == 1000 && buf[999] == pat(999), 1);
		mv_close(fd2);
		snprintf(url, sizeof url, "http://127.0.0.1:%lu/len/3000", (unsigned long)port_http);
		fd2 = mv_net_fetch(url, 0);
		got = 0;
		while ((r = mv_read(fd2, buf, sizeof buf)) > 0) got += r;
		check("  the next fetch: all of it", fd2 >= 0 ? got : fd2, 3000);
		mv_close(fd2);
	}
	state(fd);
	check("  the sound played on", st.state, MV_PLAY_S_PLAY);
	mv_close(fd);
end:
	wait_free(0);
	check("nothing in use", in_use(), 0);
	check("net ends", __mv_net_quit(), 0);
	check("fs ends", __mv_fs_quit(), 0);
	say("N2PLAY END %d WRONG\n", bad);
	return bad;
}
