/* Malvina in the browser (О73): what main.c and win.c are on a PC. The page (site/emu.js) calls web_init once, then
 * web_frame for every frame of the machine, and gives the disks' sectors (Module.blk, later: web_blk_done). */
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <emscripten.h>
#include "malvina.h"
#include "render.h"
#include "../../sdk/os/include/os/kabi.h"
#include "musashi/m68k.h"
#define EX EMSCRIPTEN_KEEPALIVE

machine_t *M;
extern int (*pal_cycles)(void);

static void sink(uint32_t lr), msink(uint8_t b, double us);
static uint32_t pics[2][800 * 600], *pic = pics[0];
static int pic_w = 800, pic_h = 600, stopped;
static time_t t0;                       /* the PC's time at the start */

void malvina_stop(void) { stopped = 1; m68k_end_timeslice(); }

EM_JS(int, js_blk, (int d, int cmd, unsigned lba, unsigned n, uint8_t *mem), { return Module.blk(d, cmd, lba >>> 0, n, mem); });
static int blk(int d, int cmd, uint32_t lba, uint32_t n, uint8_t *mem) { return js_blk(d, cmd, lba, n, mem); }
EX void web_blk_done(int bad) { blk_ext_done(bad); }

/* the boot ROM is copied to web_rom() first; the disks' sizes in sectors (sd2 0: no card); speed: times the board's disk;
 * rtc "YYYY-MM-DD hh:mm:ss" or 0: the PC's clock */
EX uint8_t *web_rom(void) { if (!M) M = calloc(1, sizeof *M); return M->rom; }
EX void web_init(unsigned disk, unsigned sd2, double speed, const char *rtc)
{
	M->board = 3;
	M->mhz = 58.0;                  /* as main.c */
	M->vram_penalty = 8;
	M->quiet = 1;
	M->rtc_at = rtc ? strdup(rtc) : 0;
	M->two_disks = 1;
	M->med[0].present = 1; M->med[0].sectors = disk;
	M->med[1].present = sd2 != 0; M->med[1].sectors = sd2;
	snd_sink = sink;
	midi_sink = msink;
	blk_ext = blk;
	blk_ext_speed = speed;
	rtc_init();
	t0 = time(0);
	m68k_init();
	m68k_set_cpu_type(M68K_CPU_TYPE_68000);
	pal_cycles = m68k_cycles_run;
	machine_reset();
}
EX void web_reset(void) { blk_ext_done(1); machine_reset(); stopped = 0; }

/* one frame of the machine (main.c's loop); its time in us, 0: the machine switched itself off */
EX double web_frame(void)
{
	int H, V, lt; double lu, carry = 0;
	if (stopped) return 0;
	if (!M->rtc_at) {                       /* a hidden tab stands still, the clock does not */
		M->rtc_jump_s = (long)(time(0) - t0) - (long)(machine_now_us() / 1e6);
		M->rtc_jump_at = 1e-9;
	}
	video_timing(M->mode_live, &H, &V, &lt, &lu);
	M->line_cyc = lu * M->mhz;
	for (M->line = 0; M->line < lt; M->line++) {
		if (M->line == V) { M->irq_stat |= IRQ_VBL; machine_update_irq(); }
		carry += M->line_cyc;
		int c = (int)carry;
		carry -= c;
		M->cycle_base += (uint64_t)m68k_execute(c);
		machine_poll_events();
		if (stopped) break;
	}
	video_latch();
	M->frame++;
	return stopped ? 0 : lt * lu;
}
/* SD2 changed under the system by the page (a file put on it): as a card taken out and put in again at once */
EX void web_sd2_changed(void) { M->med[1].changes++; M->med[1].latch = 1; }

/* ---------------------------------------------------------------- sound: 48 kHz stereo of the frames since the last web_sound_take */
static int16_t snd_buf[2 * 9600];       /* 200 ms */
static int snd_n;
static void sink(uint32_t lr) { if (snd_n < 9600) { snd_buf[2 * snd_n] = (int16_t)(lr >> 16); snd_buf[2 * snd_n++ + 1] = (int16_t)lr; } }
EX int16_t *web_sound(void) { return snd_buf; }
EX int web_sound_take(void) { int n = snd_n; snd_n = 0; return n; }
/* the bytes for the board's MIDI synth of the same time: (the frame in web_sound << 8 | byte), for synth.c */
static uint32_t midi_buf[1024];
static int midi_n;
static void msink(uint8_t b, double us)
{
	double f = snd_n - ((double)M->snd_pos - us * .048);
	if (midi_n < 1024) midi_buf[midi_n++] = (uint32_t)(f < 0 ? 0 : f > snd_n ? snd_n : f) << 8 | b;
}
EX uint32_t *web_midi(void) { return midi_buf; }
EX int web_midi_take(void) { int n = midi_n; midi_n = 0; return n; }

/* the picture and which rows of it are not as in the one before (web_first .. web_last, first > last: none) */
static int row0, row1;
EX uint32_t *web_picture(void)
{
	uint32_t *was = pic;
	int w = pic_w, h = pic_h;
	pic = pic == pics[0] ? pics[1] : pics[0];
	fast_render(pic, &pic_w, &pic_h);
	row0 = 0; row1 = pic_h - 1;
	if (w == pic_w && h == pic_h) {
		size_t n = (size_t)w * 4;
		while (row0 <= row1 && !memcmp(pic + row0 * w, was + row0 * w, n)) row0++;
		while (row1 > row0 && !memcmp(pic + row1 * w, was + row1 * w, n)) row1--;
	}
	return pic;
}
EX int web_first(void) { return row0; }
EX int web_last(void) { return row1; }
EX int web_width(void) { return pic_w; }
EX int web_height(void) { return pic_h; }

/* ---------------------------------------------------------------- input */
EX int web_keys_free(void) { return 16 - M->kbd_count; }
EX void web_key(int hid, int up) { input_key(hid, up); }
EX void web_mouse(int dx, int dy, int buttons, int wheel) { input_mouse(dx, dy, buttons, wheel); }

static uint32_t be32(uint32_t a)
{
	if (a > SRAM_SIZE - 4) return 0;
	const uint8_t *p = M->sram + a;
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
/* the system's pointer, x << 16 | y; -1: none (the start, a program for the bare machine); -2: a motion is not taken yet */
EX int web_pointer(void)
{
	uint32_t in = be32(MV_KPUB + MV_KPUB_INPUT);
	if (be32(MV_KPUB) != 0x4D564B50u || (M->ctrl & 1) || !in || !(M->irq_mask & IRQ_INPUT)) return -1;
	uint32_t s = be32(in + MV_KINPUT_SCREEN), p = be32(in + MV_KINPUT_SCREEN + 4);
	if (s != (800u << 16 | 600) && s != (640u << 16 | 480)) return -1;
	return M->irq_stat & IRQ_INPUT ? -2 : (int)p;
}
