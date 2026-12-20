/* О25.4 o25app: Devices.mvx («Проверка устройств», sketch docs/sketches/o25-devices.png) on the fonts' disk in Russian: each tab
 * with input from the emulator (the frames: appcheck.py against ref/), what it sends (the synth, the PC, the matrix, the
 * port: appcheck.py), a device taken by another process (said, taken when free), everything given back by leaving a
 * tab and by Ctrl+W. With --old-core: what each tab says. While /dev/usb is open the console is silent: say() then
 * writes to the port itself. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "snd.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_snd_start(void);
mv_err_t __mv_snd_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
int __mv_wm_title_rect(const char *t, int32_t r[4]);
static int bad;
static void say(const char *f, ...)
{
	char b[400];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	if (!K_PUB->usb_open) { __mv_kdebug(b); return; }
	mv_forbid();                            /* a line whole: the program writes there too */
	for (const char *s = b; *s; s++) { while (LINK_STATUS & 2) ; SYS_DEBUG = (uint8_t)*s; }
	mv_permit();
}
static void check(const char *what, long got, long want)
{
	say("%-72s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static int32_t W[4];
static int win(const char *t)           /* within 3 s */
{
	for (int k = 0; k < 300; k++) { if (__mv_wm_title_rect(t, W)) { quiet(100); return 1; } quiet(10); }
	return 0;
}
static void point(int x, int y, int b)
{
	x += (int)W[0] + 1; y += (int)W[1] + 25;
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], b);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
static void click(int x, int y) { point(x, y, 0); point(x, y, 1); point(x, y, 0); quiet(150); }
static const int TX[4] = { 85, 188, 268, 363 };
static void tab(int k) { click(TX[k], 24); quiet(150); }
static void shot(const char *n)
{
	point(W[2] + 20, W[3] - 20, 0);
	quiet(200);
	say("APPSHOT %s %ld %ld %ld %ld\nEMU SHOTS 1 %s\n", n, (long)W[0], (long)W[1], (long)W[2], (long)W[3], n);
	quiet(300);
}
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(200); }
#define P(y) (46 + (y))                 /* the page's y */

static uint8_t b[64], led[128];
static long taken(void)                 /* bits: MIDI, the matrix, the port are somebody else's */
{
	long r = mv_midi_read(b, 64, 0) == MV_EBUSY;
	if (!r) mv_midi_read(0, 0, 0);
	mv_err_t m = mv_matrix(led, 0);
	if (m == MV_EBUSY) r |= 2; else mv_matrix(0, 0);
	if (K_PUB->usb_open) r |= 4;
	return r;
}
static uint64_t cpu(mv_tid_t t) { uint64_t us = 0; mv_proc_cpu(t, &us); return us; }

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	check("the snd task starts", __mv_snd_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);
	struct mv_hw_info hi = { .size = sizeof hi };
	mv_hw_info(&hi);
	const char *av[] = { "Devices.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Devices.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	uint64_t t0 = mv_time_us();
	mv_tid_t app = mv_exec(&x);
	check("Devices.mvx: its window", win("Проверка устройств") && W[2] == 560 && W[3] == 440, 1);
	say("cost: started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	if (!hi.features) {
		shot("old_pads");
		tab(3);
		shot("old_usb");
		check("old: it still closes", __mv_alive(app), 1);
		keys("224 26 26u 224u");
		quiet(300);
		check("  Ctrl+W", __mv_alive(app), 0);
		goto end;
	}
	/* the pads */
	shot("pads0");
	say("EMU JOY D1 0\nEMU BTN 2\n");       /* on, right, A, B */
	quiet(100);
	shot("pads1");
	say("EMU JOY 0 1FFF\nEMU BTN 3C\n");
	quiet(100);
	shot("pads2");
	say("EMU JOY 0 0\nEMU BTN 0\n");
	check("the pads' tab takes nothing", taken(), 0);

	/* MIDI: first another process's (this one) */
	check("MIDI taken by the test", mv_midi_read(b, 64, 0), 0);
	tab(1);
	shot("midi_busy");
	mv_midi_read(0, 0, 0);
	quiet(1300);
	check("free: the program takes it within a second", taken(), 1);
	uint64_t c0 = cpu(app);
	quiet(1000);
	uint32_t idle = (uint32_t)(cpu(app) - c0) / 1000;
	say("cost: the MIDI tab waiting: %lu ms of CPU a second\n", (unsigned long)idle);
	check("  under 5 %", idle < 50, 1);
	say("EMU MIDI 90 3C 64 90 3F 5A 90 43 60 E0 00 48 B0 40 7F C0 05 F8 F8 F0 01 02 03 04 F7 80 43 00\n");
	quiet(200);
	shot("midi1");
	click(20, P(290));                      /* not heard: the sounding ones ended */
	say("EMU MIDI 91 40 40\n");
	quiet(100);
	click(20, P(290));                      /* heard again */
	say("EMU MIDI 92 24 41 92 53 42\n");
	quiet(100);
	click(277, P(325));                     /* a chord to the PC */
	click(97, P(325));                      /* to the synth */
	quiet(900);
	shot("midi2");                          /* 10 lines: the last six, the bar */
	point(200, P(200), 0);
	say("EMU MOUSE 0 0 0 1\n");             /* the wheel: three up */
	quiet(150);
	shot("midi3");
	tab(0);
	check("the tab left: MIDI free", taken(), 0);

	/* the matrix */
	tab(2);
	check("the matrix's tab takes the matrix", taken(), 2);
	point(28, P(20), 0);
	point(28, P(20), 1);
	point(28 + 24 * 7, P(20 + 24 * 7), 1);  /* a line through: a fast mouse leaves no holes */
	point(28 + 24 * 7, P(20 + 24 * 7), 0);
	click(428, P(34 + 48 + 8));             /* green */
	click(28 + 24 * 15, P(20));
	click(428, P(34 + 24 + 8));             /* yellow */
	click(28 + 24 * 15, P(20 + 24 * 7));
	click(298, P(234));                     /* the brightness: the groove's end */
	shot("led1");
	click(125, P(269));                     /* faces */
	quiet(1500);
	click(243, P(269));                     /* the text */
	quiet(800);
	click(361, P(269));                     /* fire */
	quiet(500);
	c0 = cpu(app);
	quiet(1000);
	say("cost: the fire: %lu ms of CPU a second\n", (unsigned long)(cpu(app) - c0) / 1000);
	click(480, P(193));                     /* filled: the picture stops */
	quiet(300);
	shot("led2");
	click(480, P(161));                     /* wiped */

	/* the port */
	tab(3);
	check("the port's tab: the matrix free, the port taken", taken(), 4);
	say("EMU SER 68 65 6C 6C 6F 0D 0A D0 9F D1 80 D0 B8 0A 0A 62 79 65\n");   /* hello, При, an empty line, bye */
	quiet(150);
	keys("18 18u 14 14u 40 40u");           /* "ok" Enter */
	quiet(150);
	shot("usb1");
	click(20, P(288));                      /* bytes */
	say("EMU SER 00 FF 41\n");
	quiet(150);
	shot("usb2");
	c0 = cpu(app);
	quiet(1000);
	idle = (uint32_t)(cpu(app) - c0) / 1000;
	say("cost: the port's tab waiting: %lu ms of CPU a second\n", (unsigned long)idle);
	check("  under 5 %", idle < 50, 1);
	tab(1);
	check("left: the port free, MIDI taken", taken(), 1);
	say("EMU MIDI 93 30 30\n");
	quiet(100);
	keys("224 26 26u 224u");                /* Ctrl+W with a note on */
	quiet(300);
	check("Ctrl+W: ended", __mv_alive(app), 0);
	check("  all free", taken(), 0);
end:
	__mv_wm_desktop(0);
	__mv_wm_quit(0);
	__mv_snd_quit();
	__mv_fs_quit();
	say("O25APP END %d WRONG\n", bad);
	quiet(100);
	return bad;
}
