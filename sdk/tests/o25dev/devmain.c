/* О25 o25dev: OS-API 93 in the emulator: mv_hw_info, mv_joy and MV_EV_JOY, mv_matrix, mv_midi_read and the keyboard that
 * plays the synth while nobody reads, mv_midi_send, /dev/usb, mv_core_reload; with --old-core: each answers "no".
 * What goes out (the synth, the PC, the matrix) is compared by devcheck.py. The test asks for input by "EMU ..." lines. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "snd.h"
#include "gfx.h"
#include "wm.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_snd_start(void);
mv_err_t __mv_snd_quit(void);
int32_t __mv_wm_start(void);
mv_err_t __mv_wm_quit(int32_t keep);
extern uint32_t __mv_midi_lost;
static int bad;
static void say(const char *f, ...)
{
	char b[900];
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
static uint32_t ms_since(uint64_t t) { return (uint32_t)((mv_time_us() - t) / 1000); }

static uint8_t b[4096];
static int same(const char *hex, int32_t n)     /* b[0, n) is this */
{
	char t[200] = "";
	for (int32_t i = 0; i < n && i < 60; i++) snprintf(t + 3 * i, 4, i + 1 < n ? "%02X " : "%02X", b[i]);
	if (!strcmp(t, hex)) return 1;
	say("  got %s\n", t);
	return 0;
}
static int32_t in_child(int32_t (*f)(void *))   /* f in a process of its own: what it returned */
{
	struct mv_spawn sp = { sizeof sp, f, 0, 4096, MV_PRI_NORMAL, { 1, 0, 0 }, "child" };
	mv_tid_t t = mv_task_spawn(&sp);
	int32_t code = -999;
	return t > 0 && mv_task_wait(t, &code, MV_FOREVER) == 0 ? code : -998;
}
static int32_t c_read(void *a) { (void)a; uint8_t m[8]; return mv_midi_read(m, 8, 0); }
static uint8_t px[128];
static int32_t c_matrix(void *a) { (void)a; return mv_matrix(px, 0); }
static int32_t c_matrix_off(void *a) { (void)a; return mv_matrix(0, 0); }
static int32_t c_usb(void *a) { (void)a; return mv_open("/dev/usb", MV_O_RDWR, 0) >= 0 ? 5 : 6; }

static void midi(void)
{
	/* nobody reads: the synth plays, whole messages, the status written out, Active Sensing and what is no message dropped */
	say("EMU MIDI 05 90 3C 40 3E FE 40 3C 00 F8 C1 05 F4 06 07 F0 7E 7F 09 01 F7 08 80 3E\n");
	quiet(60);
	say("EMU MIDI 00 95 30 F8 31\n");
	quiet(60);
	check("a read takes the input (the keyboard's notes go off: 0, 5)", mv_midi_read(b, 64, 0), 0);
	quiet(20);
	say("EMU MIDI 91 40 50 41 50 D1 22\n");
	uint64_t t = mv_time_us();
	int32_t n = mv_midi_read(b, 64, 2000000);
	check("a waiting read: woken at once", ms_since(t) < 60, 1);
	quiet(5);
	int32_t k = n > 0 ? mv_midi_read(b + n, 64, 0) : 0;
	check("  running status written out", n > 0 && k >= 0 && same("91 40 50 91 41 50 D1 22", n + k), 1);
	t = mv_time_us();
	check("nothing: 0 after the time", mv_midi_read(b, 64, 50000), 0);
	check("  50 ms", ms_since(t) >= 50 && ms_since(t) < 70, 1);
	check("2 bytes of room: MV_EINVAL", mv_midi_read(b, 2, 0), MV_EINVAL);
	check("another process: MV_EBUSY", in_child(c_read), MV_EBUSY);
	say("EMU MIDI 92 01 02 03 04 E2 05 06\n");
	quiet(60);
	check("a room of 7: two messages", mv_midi_read(b, 7, 0) == 6 && same("92 01 02 92 03 04", 6), 1);
	check("  the third the next time", mv_midi_read(b, 7, 0) == 3 && same("E2 05 06", 3), 1);
	say("EMU MIDI F0 01 02 F8 03 04 05 06 07 F7 93 07 08\n");
	quiet(60);
	check("a clock inside a SysEx: before it", mv_midi_read(b, 4, 0) == 1 && b[0] == 0xF8, 1);
	check("a SysEx longer than the room: in pieces", mv_midi_read(b, 4, 0) == 4 && same("F0 01 02 03", 4), 1);
	check("  the second", mv_midi_read(b, 4, 0) == 4 && same("04 05 06 07", 4), 1);
	check("  its end alone (4: the note does not fit)", mv_midi_read(b, 3, 0) == 1 && same("F7", 1), 1);
	check("  the note", mv_midi_read(b, 4, 0) == 3 && same("93 07 08", 3), 1);
	/* 1500 bytes of SysEx: more than one message holds (1024) */
	char l[820];
	for (int p = 0; p < 6; p++) {
		int m = snprintf(l, sizeof l, "EMU MIDI%s", p ? "" : " F0");
		for (int i = 0; i < 250; i++) m += snprintf(l + m, sizeof l - (size_t)m, " %02X", (p * 250 + i) % 127);
		say("%s\n", l);
	}
	say("EMU MIDI F7\n");
	uint32_t got = 0, right = 0;
	t = mv_time_us();
	while (ms_since(t) < 3000 && (!got || b[got - 1] != 0xF7)) {
		n = mv_midi_read(b + got, 2000, 100000);
		if (n < 0) break;
		got += (uint32_t)n;
	}
	for (int i = 0; i < 1500; i++) right += b[1 + i] == i % 127;
	check("a SysEx of 1502 bytes", got, 1502);
	check("  each byte", right, 1500);
	say("EMU MIDI F0 11 12 94 01 01\n");
	quiet(60);
	check("a SysEx cut by a status: dropped", mv_midi_read(b, 64, 0) == 3 && same("94 01 01", 3), 1);
	check("none lost", (long)__mv_midi_lost, 0);

	say("EMU MIDI 9E 10 10\n");
	quiet(60);
	check("let go (what was not read is gone)", mv_midi_read(0, 0, 0), 0);
	check("a child may now", in_child(c_read), 0);
	say("EMU MIDI 92 30 30\n");             /* it ended: the synth again */
	quiet(60);

	struct mv_snd_cfg c = { .size = sizeof c };
	check("mv_snd_get: thru 1", mv_snd_get(&c) == 0 && c.thru == 1, 1);
	struct mv_snd_cfg old = { .size = 24, .thru = 77 };
	check("  a program of an older OS: its size", mv_snd_get(&old) == 0 && old.master == c.master && old.thru == 77, 1);
	c.thru = 2;
	check("thru 2: MV_EINVAL", mv_snd_set(&c), MV_EINVAL);
	c.thru = 0;
	mv_midi_write("\xF0\x01\xF7", 3);       /* a mark: the note 2 before, its off after */
	check("thru 0 (the note on 2 goes off)", mv_snd_set(&c), 0);
	quiet(20);
	check("  an older program's mv_snd_set leaves it", mv_snd_set(&old) == 0 && mv_snd_get(&c) == 0 && c.thru == 0, 1);
	say("EMU MIDI 93 30 30\n");             /* silent */
	quiet(60);
	check("snd again: thru from sound.cfg", __mv_snd_quit() == 0 && __mv_snd_start() == 0 && mv_snd_get(&c) == 0 && c.thru == 0, 1);
	quiet(20);
	c.thru = 1;
	check("thru 1", mv_snd_set(&c), 0);
	say("EMU MIDI 94 30 30\n");
	quiet(60);

	static const uint8_t m1[] = { 0x90, 0x40, 0x41 }, m2[] = { 0xC0, 0x07 }, m3[] = { 0x90, 0x40 };
	check("to the PC", mv_midi_send(MV_MIDI_PC, m1, 3), 0);
	check("to both", mv_midi_send(MV_MIDI_PC | MV_MIDI_SYNTH, m2, 2), 0);
	check("half a message: MV_EINVAL", mv_midi_send(MV_MIDI_PC, m3, 2), MV_EINVAL);
	check("to nobody, to 4: MV_EINVAL", mv_midi_send(0, m1, 3) == MV_EINVAL && mv_midi_send(4, m1, 3) == MV_EINVAL, 1);
}

static void matrix(void)
{
	for (int i = 0; i < 128; i++) px[i] = (uint8_t)((i * 7 + i / 16) & 3);
	check("the matrix, brightness 16", mv_matrix(px, 16), 0);
	check("  17: MV_EINVAL", mv_matrix(px, 17), MV_EINVAL);
	check("  another process: MV_EBUSY, also to give it back", in_child(c_matrix) == MV_EBUSY && in_child(c_matrix_off) == MV_EBUSY, 1);
	check("the level meter again", mv_matrix(0, 0), 0);
	memset(px, 0, sizeof px); px[15] = MV_LED_RED; px[112] = MV_LED_GREEN; px[8] = MV_LED_YELLOW;
	check("a child draws and ends", in_child(c_matrix), 0);
	quiet(60);
	check("  it is free", mv_matrix(px, 1), 0);
	mv_matrix(0, 0);
}

static int ev(struct mv_event *e, uint32_t us)  /* the next event of the pads or the keys */
{
	uint64_t t = mv_time_us();
	for (; mv_time_us() - t < us;) {
		e->size = sizeof *e;
		if (mv_event(e, 20000) == 1 && (e->type == MV_EV_JOY || e->type == MV_EV_KEY_DOWN || e->type == MV_EV_CHAR)) return (int)e->type;
	}
	return 0;
}
static void joy(void)
{
	static struct mv_event e;
	struct mv_win_new n = { .size = sizeof n, .x = 100, .y = 100, .w = 200, .h = 100, .title = "pads" };
	mv_win_t *w = mv_win_open(&n);
	check("a window", w != 0, 1);
	quiet(60);
	check("no pads", (long)(mv_joy(0) | mv_joy(1) | mv_joy(MV_JOY_PANEL) | mv_joy(3)), 0);
	say("EMU JOY 43 0\n");
	check("pad 0: the event", ev(&e, 500000) == MV_EV_JOY && e.key == 0 && e.buttons == (MV_JOY_ON | MV_JOY_UP | MV_JOY_A) && e.win == w && !e.ch, 1);
	check("  mv_joy", (long)mv_joy(0), 0x43);
	say("EMU JOY 43 1001\n");
	check("pad 1: one event, of port 1", ev(&e, 500000) == MV_EV_JOY && e.key == 1 && e.buttons == (MV_JOY_ON | MV_JOY_MODE), 1);
	say("EMU BTN 24\n");
	check("the buttons", ev(&e, 500000) == MV_EV_JOY && e.key == MV_JOY_PANEL && e.buttons == 0x24 && mv_joy(MV_JOY_PANEL) == 0x24, 1);
	check("no repeats, no keys", ev(&e, 600000), 0);
	mv_win_close(w);
	say("EMU JOY 0 0\nEMU BTN 0\n");
	quiet(60);
	check("let go", (long)(mv_joy(0) | mv_joy(1) | mv_joy(2)), 0);
}

static void usb(void)                   /* the console is silent while it is open: the results are told after */
{
	say("EMU SER 7A 7A\n");                 /* before: nobody's */
	quiet(60);
	int32_t fd = mv_open("/dev/usb", MV_O_RDWR, 0);
	__mv_kdebug("USBHIDDEN\n");
	int32_t two = mv_open("/dev/usb", MV_O_RDWR, 0);
	struct mv_stat st = { sizeof st };
	int32_t fs = mv_fstat(fd, &st);
	struct mv_pollfd p = { fd, MV_POLL_IN, 0 };
	uint64_t t = mv_time_us();
	int32_t p0 = mv_poll(&p, 1, 30000);
	uint32_t p0ms = ms_since(t);
	mv_fcntl(fd, MV_F_SETFL, MV_O_NONBLOCK);
	int32_t nb = mv_read(fd, b, 10);
	mv_fcntl(fd, MV_F_SETFL, 0);
	static const char ask[] = "EMU SER 68 65 6C 6C 6F\n";
	int32_t w = mv_write(fd, ask, sizeof ask - 1);
	int32_t p1 = mv_poll(&p, 1, 200000);
	int32_t r1 = mv_read(fd, b, 3), r2 = mv_read(fd, b + 3, 10);
	int hello = r1 == 3 && r2 == 2 && !memcmp(b, "hello", 5);
	static char big[1001];
	for (int i = 0; i < 1000; i++) big[i] = (char)('a' + i % 26);
	memcpy(big, "USBBIG ", 7); big[999] = '\n';
	int32_t wb = mv_write(fd, big, 1000);
	int32_t d = mv_dup(fd), c1 = mv_close(fd);
	__mv_kdebug("USBHIDDEN\n");
	mv_sleep_us(3000);                      /* the tick drops it while the port is open (closed at once, it would be sent) */
	int32_t wd = mv_write(d, "USBDUP\n", 7), c2 = mv_close(d);
	quiet(60);
	check("/dev/usb", fd >= 0, 1);
	check("  again: MV_EBUSY", two, MV_EBUSY);
	check("  mv_fstat: a character device", fs == 0 && (st.mode & 0170000) == 0020000, 1);
	check("  mv_poll: nothing, 30 ms", p0 == 0 && p0ms >= 30 && p0ms < 60, 1);
	check("  O_NONBLOCK: MV_EAGAIN", nb, MV_EAGAIN);
	check("  written", w, sizeof ask - 1);
	check("  mv_poll: bytes came", p1 == 1 && (p.revents & MV_POLL_IN), 1);
	check("  read: 3, then the other 2", hello, 1);
	check("  1000 bytes (the board's queue holds 256)", wb, 1000);
	check("  a copy of the descriptor keeps it open", d >= 0 && c1 == 0 && wd == 7 && c2 == 0, 1);
	quiet(400);                             /* what waits for the console would go with the open */
	check("a child opens it and ends", in_child(c_usb), 5);
	quiet(60);
	extern int32_t __mv_usb_held(void);
	check("  wm gave it back at the child's end (no dos call meanwhile)", __mv_usb_held(), 0);
	say("USBBACK\n");
	quiet(60);                              /* as above: said before the open drops it */
	fd = mv_open("/dev/usb", MV_O_RDONLY, 0);
	mv_close(fd);
	check("  it is free again", fd >= 0, 1);
}

static void old_core(void)
{
	uint8_t m[3] = { 0x90, 0x40, 0x40 };
	check("old: pads", (long)(mv_joy(0) | mv_joy(1) | mv_joy(2)), 0);
	check("old: the matrix", mv_matrix(px, 1), MV_ENOSYS);
	check("old: MIDI in", mv_midi_read(b, 64, 0), MV_ENOSYS);
	check("old: MIDI to the PC", mv_midi_send(MV_MIDI_PC, m, 3), MV_ENOSYS);
	check("old: MIDI to the synth", mv_midi_send(MV_MIDI_SYNTH, m, 3), 0);
	check("old: /dev/usb", mv_open("/dev/usb", MV_O_RDWR, 0), MV_ENODEV);
	check("old: the reload", mv_core_reload(), MV_ENOSYS);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	check("the snd task starts", __mv_snd_start(), 0);
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	struct mv_hw_info i = { .size = 8 };
	check("mv_hw_info: a short size", mv_hw_info(&i), MV_EINVAL);
	i.size = sizeof i;
	check("mv_hw_info", mv_hw_info(&i), 0);
	if (!i.features) {
		check("old: no board, no build", i.board == 0 && !i.build[0], 1);
		old_core();
	} else {
		check("  all of it, Mini G", i.features == 0x7F && i.board == 3, 1);
		check("  the build", !strcmp(i.build, "EMULATOR"), 1);
		joy();
		matrix();
		midi();
		usb();
	}
	int32_t fd = mv_open("/disk/kept.txt", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0);
	mv_write(fd, "kept", 4);                /* not closed */
	say("O25DEV END %d WRONG\n", bad);
	quiet(100);
	if (i.features) mv_core_reload();
	__mv_wm_quit(0);
	__mv_snd_quit();
	__mv_fs_quit();
	quiet(60);
	return bad;
}
