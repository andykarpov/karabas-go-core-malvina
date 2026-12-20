/* О7.2 o7midi: MIDI out and mv_beep (OS-API 64). The emulator's --midi (the bytes sent) and --wav (the SND output) are
 * checked by midicheck.py: the synth's volume from sound.cfg at the start, refused calls sending nothing, a call with
 * running status and real-time bytes as it is, two writers' System Exclusive blocks never mixed, "all notes off" on the
 * channels a process sent note ons in when it ends (not on a note on of velocity 0), and the beeps: the files sample by
 * sample (stereo, mono, a chunk before "data"), one cut by the next, none with beep = 0 or the master volume 0. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "snd.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_snd_start(void);
mv_err_t __mv_snd_quit(void);
extern volatile uint32_t __mv_snd_gen;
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
static void drained(void) { while (MIDI_STATUS & 0x1F) quiet(1); }

static int put_cfg(const char *text)    /* sound.cfg */
{
	int32_t fd = mv_open("/disk/System/Settings/sound.cfg", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0);
	if (fd < 0) return fd;
	int32_t n = mv_write(fd, text, (uint32_t)strlen(text));
	mv_close(fd);
	return n == (int32_t)strlen(text) ? 0 : -1;
}

/* two writers: 3 System Exclusive blocks each, 200 bytes: F0 7D tag i, 195 bytes, F7 */
static uint8_t big[5000];
static int32_t writer(void *arg)
{
	uint8_t tag = (uint8_t)(uintptr_t)arg, m[200];
	for (int i = 0; i < 3; i++) {
		m[0] = 0xF0; m[1] = 0x7D; m[2] = tag; m[3] = (uint8_t)i;
		for (int k = 4; k < 199; k++) m[k] = (uint8_t)((k * 7 + tag + i) & 0x7F);
		m[199] = 0xF7;
		if (mv_midi_write(m, 200)) return 1;
		mv_sleep_us(1000);
	}
	return 0;
}

static int32_t child(void *arg)         /* a process of its own: note ons on 3 and 5, a velocity-0 one on 7, then it ends */
{
	(void)arg;
	static const uint8_t m[] = { 0x93, 0x40, 0x64, 0x95, 0x41, 0x64, 0x97, 0x42, 0x00 };
	return mv_midi_write(m, sizeof m) ? 1 : 7;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	check("the mixer starts (sound.cfg: midi = 50: Master Volume sent)", __mv_snd_start(), 0);
	drained();

	/* refused: nothing goes out */
	static const uint8_t no_status[] = { 0x40, 0x40 }, short_note[] = { 0x90, 0x40 }, stray_end[] = { 0xF7 },
		open_sysex[] = { 0xF0, 0x01, 0x02 }, undefined[] = { 0xF4 }, status_in_sysex[] = { 0xF0, 0x01, 0x90, 0xF7 },
		status_in_note[] = { 0x90, 0x40, 0x80, 0x40, 0x40 };
	check("data without a status: MV_EINVAL", mv_midi_write(no_status, 2), MV_EINVAL);
	check("a note on cut short", mv_midi_write(short_note, 2), MV_EINVAL);
	check("a stray F7", mv_midi_write(stray_end, 1), MV_EINVAL);
	check("System Exclusive without its F7", mv_midi_write(open_sysex, 3), MV_EINVAL);
	check("an undefined status (F4)", mv_midi_write(undefined, 1), MV_EINVAL);
	check("a status inside System Exclusive", mv_midi_write(status_in_sysex, 4), MV_EINVAL);
	check("a status inside a message", mv_midi_write(status_in_note, 5), MV_EINVAL);
	big[0] = 0xF0; big[4096] = 0xF7;
	check("4097 bytes", mv_midi_write(big, 4097), MV_EINVAL);
	check("NULL", mv_midi_write(0, 3), MV_EINVAL);
	check("0 bytes: nothing, MV_OK", mv_midi_write(no_status, 0), 0);
	check("  nothing went out", MIDI_STATUS & 0x1F, 0);

	/* as it is: running status, a clock byte between two notes, an active sensing byte inside one */
	static const uint8_t run[] = { 0x90, 0x3C, 0x64, 0x40, 0x64, 0xF8, 0x43, 0xFE, 0x64 };
	check("running status, a real-time byte inside: sent", mv_midi_write(run, sizeof run), 0);
	drained();

	/* two writers at once */
	struct mv_spawn a = { sizeof a, writer, (void *)0x41, 4096, MV_PRI_NORMAL, { 0, 0, 0 }, "midiA" };
	struct mv_spawn b = { sizeof b, writer, (void *)0x42, 4096, MV_PRI_NORMAL, { 0, 0, 0 }, "midiB" };
	mv_tid_t ta = mv_task_spawn(&a), tb = mv_task_spawn(&b);
	int32_t ca = -1, cb = -1;
	check("two writers, 3 blocks of 200 bytes each", ta > 0 && tb > 0 && mv_task_wait(ta, &ca, MV_FOREVER) == 0 &&
	      mv_task_wait(tb, &cb, MV_FOREVER) == 0 && ca == 0 && cb == 0, 1);
	drained();

	/* a process ends: notes off on its channels */
	struct mv_spawn sp = { sizeof sp, child, 0, 4096, MV_PRI_NORMAL, { 1, 0, 0 }, "midichild" };
	mv_tid_t ch = mv_task_spawn(&sp);
	int32_t code = -1;
	check("a process: note ons on 3, 5 (and 7 with velocity 0), it ends", ch > 0 && mv_task_wait(ch, &code, MV_FOREVER) == 0 && code == 7, 1);
	quiet(20);
	static const uint8_t mark[] = { 0xFE };   /* the notes off must be out before it (the snd task woken by the end) */
	check("  a mark after 20 ms", mv_midi_write(mark, 1), 0);
	drained();
	say("MIDI END\n");

	/* beeps */
	mv_beep(MV_BEEP_INFO);
	quiet(250);
	check("info played out: the FIFO off", SND_LEVEL, 0);
	mv_beep(MV_BEEP_WARNING);
	quiet(30);
	mv_beep(MV_BEEP_ERROR);                 /* cuts the warning */
	quiet(300);
	check("sound.cfg: beep = 0", put_cfg("midi = 50\nbeep = 0\n"), 0);
	mv_beep(MV_BEEP_INFO);
	quiet(200);
	check("  silent: nothing in the FIFO", SND_LEVEL, 0);
	check("sound.cfg: beep = 1", put_cfg("midi = 50\nbeep = 1\n"), 0);
	check("master 0", mv_snd_master(0), 0);
	mv_beep(MV_BEEP_INFO);
	quiet(200);
	check("  silent", SND_LEVEL, 0);
	check("master 256", mv_snd_master(256), 0);
	mv_beep(7);                             /* no such kind: nothing */
	quiet(100);
	check("an unknown kind: nothing", SND_LEVEL, 0);
	mv_beep(MV_BEEP_ERROR);
	quiet(300);

	/* OS-API 67: the settings (after the sounds: the wav as before) */
	struct mv_snd_cfg c = { .size = sizeof c };
	check("mv_snd_get: from sound.cfg (midi 50; the rest none: 256, 0, beep 1, icon 1)", mv_snd_get(&c) == 0 &&
	      c.master == 256 && !c.mute && c.midi == 50 && c.beep == 1 && c.icon == 1, 1);
	struct mv_snd_cfg m = c;
	m.master = 128; m.mute = 1; m.icon = 0;
	check("mv_snd_set: 128, muted, icon off", mv_snd_set(&m), 0);
	mv_beep(MV_BEEP_INFO);                  /* VOL is write-only: muted = mv_beep silent */
	quiet(200);
	check("  muted: a beep silent", SND_LEVEL, 0);
	check("  master kept", mv_snd_get(&c) == 0 && c.master == 128 && c.mute == 1 && c.icon == 0, 1);
	m.mute = 0; m.midi = 80;
	check("unmuted, the synth 80 %", mv_snd_set(&m), 0);
	check("the same again: no Master Volume sent", mv_snd_set(&m), 0);
	drained();
	struct mv_snd_cfg bad1 = m, bad2 = m, bad3 = m;
	bad1.master = 257; bad2.midi = 101; bad3.size = 8;
	check("master 257: MV_EINVAL", mv_snd_set(&bad1), MV_EINVAL);
	check("midi 101: MV_EINVAL", mv_snd_set(&bad2), MV_EINVAL);
	check("a short size: MV_EINVAL", mv_snd_set(&bad3), MV_EINVAL);
	check("  nothing changed", mv_snd_get(&c) == 0 && c.master == 128 && c.midi == 80, 1);
	char t[120] = { 0 };
	int32_t fd = mv_open("/disk/System/Settings/sound.cfg", MV_O_RDONLY, 0);
	if (fd >= 0) { mv_read(fd, t, sizeof t - 1); mv_close(fd); }
	check("sound.cfg written", !strcmp(t, "master = 128\nmute = 0\nmidi = 80\nbeep = 1\nicon = 0\nthru = 1\n"), 1);
	uint32_t g = __mv_snd_gen;
	check("mv_snd_master 64: the generation moved", mv_snd_master(64) == 0 && __mv_snd_gen != g, 1);
	check("  mv_snd_get 64", mv_snd_get(&c) == 0 && c.master == 64, 1);
	check("snd ends", __mv_snd_quit(), 0);
	check("  no snd: mv_snd_get MV_ENOSYS", mv_snd_get(&c), MV_ENOSYS);
	check("  mv_snd_set MV_ENOSYS", mv_snd_set(&m), MV_ENOSYS);
	check("snd again: from sound.cfg (Master Volume 80 % sent)", __mv_snd_start(), 0);
	check("  128, the synth 80, icon off", mv_snd_get(&c) == 0 && c.master == 128 && !c.mute && c.midi == 80 &&
	      c.beep == 1 && !c.icon, 1);
	drained();
	check("snd ends", __mv_snd_quit(), 0);
	say("O7MIDI END %d WRONG\n", bad);
	__mv_fs_quit();
	quiet(60);
	return 0;
}
