/* Malvina emulator: machine state. Hardware contract: docs/HW.md. */
#ifndef MALVINA_H
#define MALVINA_H

#include <stdint.h>
#include <stdio.h>

#define SRAM_SIZE   (4u << 20)
#define VRAM_SIZE   (32u << 20)
#define ROM_SIZE    (32u << 10)
#define ROM_BASE    0xF00000u
#define VWIN_BASE   0x800000u
#define VWIN_SIZE   (4u << 20)
#define IO_BASE     0xE00000u

#define N_WIN 8           /* windows (docs/HW.md: 0-7; registers of 8-15 ignored) */
#define PAL_EVENTS 131072               /* palette writes (words) of a frame kept for video_render */
#define N_SPR 4

enum { IRQ_INPUT = 1, IRQ_BLK = 2, IRQ_VBL = 4, IRQ_BLIT = 8, IRQ_TIMER = 16, IRQ_SND = 32, IRQ_NET = 64, IRQ_LINK = 128 };

#define SND_FIFO 1024
#define SND_VOICES 2
typedef struct {                        /* a voice (docs/HW.md, SND voices E03100) */
	uint32_t addr;
	uint16_t len, pos, avail, step, voll, volr, ctrl, low, frac;
} snd_voice_t;
enum { SV_ON = 1, SV_U8 = 2, SV_STEREO = 4, SV_PAUSE = 8 };
typedef struct {
	uint32_t fifo[SND_FIFO];
	int head, count;
	uint16_t thresh, underrun, hi;      /* hi: DATA high word until the low word comes */
	uint8_t vol, play;
	snd_voice_t v[SND_VOICES];
	uint8_t vstat;                      /* bit v: voice v crossed LOW */
	uint8_t vol_q;                      /* VOL of the frame being made */
	uint8_t psnap;                      /* the voices' pause bits at its start (VGO: one frame for all) */
	int32_t acc_l, acc_r;               /* its sum so far */
	/* the ESP32's I2S (Н2.1): the last two frames, ph (+116 a 25 MHz clock, saturating), ESP bit 0, ticks since a frame;
	 * eq_*: latched at the frame's start */
	int16_t esp_pl, esp_pr, esp_cl, esp_cr;
	uint16_t esp_ph;
	uint8_t esp_on, esp_quiet;
	uint8_t eq_on;
	int16_t eq_pl, eq_pr;
	int32_t eq_dl, eq_dr;
	uint16_t eq_ph;
	const uint8_t *mem;                 /* the SRAM the voices read (big-endian); 0: voices silent */
	uint32_t mem_size;
} snd_t;

typedef struct {
	uint16_t ctrl;
	int16_t x, y;
	uint16_t w, h;
	uint32_t base;
	uint16_t stride;
} win_t;

typedef struct {
	uint16_t ctrl;
	int16_t x, y;
	uint32_t base;
} spr_t;

typedef struct {
	/* memory */
	uint8_t sram[SRAM_SIZE];
	uint8_t vram[VRAM_SIZE];
	uint8_t rom[ROM_SIZE];

	/* time */
	double mhz;              /* 68000-equivalent clock (Musashi cycles per us) */
	uint64_t cycle_base;     /* cycles before the current m68k_execute slice */
	uint32_t frame;
	int line;                /* current video line */
	int vram_penalty;        /* extra cycles per CPU word access to VRAM */

	/* SYS */
	uint16_t ctrl;
	uint16_t irq_stat, irq_mask;
	uint32_t timer_us;
	uint64_t timer_next;     /* in us */

	/* INPUT */
	uint16_t kbd_fifo[16];
	/* the pads, the buttons, LINK E06000 (docs/HW.md); a FIFO holds what the MCU still keeps too (count: up to 1024) */
	uint16_t joy[2], btns, board;
	int old_core;               /* --old-core: FEATURES and the rest FFFF, as before О25 */
	struct linkq { uint8_t b[65536]; uint32_t head, tail; } lq[2];   /* MIDI, SER */
	uint16_t link_en;
	FILE *matrix_log, *midi_pc;
	int kbd_head, kbd_count;
	uint16_t mouse_x, mouse_y, mouse_btn, mouse_wheel;

	/* BLK: the image (med[0]) and, in the two-disk mode (--sd2, docs/HW.md), the SD2 card (med[1]) */
	struct medium {
		FILE *f[4];          /* the file (NULL: --sd2 none), the --*-alt ones ("swap": the next one) */
		int cur, present;
		uint32_t sectors, changes;
		int latch;           /* writes refused until the service sector is read */
	} med[2];
	int two_disks;
	char dbg_line[1024];
	int dbg_len;
	uint32_t blk_lba, blk_addr;
	uint16_t blk_count, blk_status;
	uint64_t blk_done_us;
	long blk_cut;                /* --blk-cut N: the power goes after N sector writes (0: never) */
	long blk_written;            /* sectors written so far */

	/* SND, MIDI, RTC */
	snd_t snd;
	uint64_t snd_pos, wav_frames;
	uint64_t esp_pos;                   /* the ESP32's I2S frames (44.1 kHz from time 0) handed to the SND */
	FILE *wav, *midi_out;
	uint8_t midi_fifo[16];
	int midi_head, midi_count;
	double midi_done_us;
	uint8_t rtc[256];
	uint16_t us_lo, frame_lo, timer_hi;   /* long registers: low words latched by the high-word read / write */
	double rtc_stop_s, rtc_jump_at;      /* О39: --rtc-stop T, --rtc-jump S@T (seconds of machine time) */
	long rtc_jump_s;
	uint32_t us_tear_us;                 /* --us-tear: SYS.US reads this many us after a carry get the old high word */

	/* VIDEO */
	uint16_t mode;
	uint32_t backcol;
	uint16_t vram_bank;
	uint32_t palette[256];
	win_t win[N_WIN], win_live[N_WIN];   /* registers / latched at vblank */
	spr_t spr[N_SPR], spr_live[N_SPR];
	uint32_t backcol_live;
	uint16_t mode_live;
	/* the palette is not latched: a write in the middle of a frame shows from where the compositor is then
	 * (docs/HW.md). [0] the frame being drawn, [1] the one before (renders after video_latch) */
	struct { uint32_t base[256]; int n, lost; struct { int16_t row, x; uint8_t i; uint32_t v; } ev[PAL_EVENTS]; } pal[2];
	double line_pos;            /* tb_soc: the beam in the line, 0..1 (the emulator: from Musashi's clocks) */
	double line_cyc;            /* main.c: CPU clocks of a line, 0 in tb_soc */

	/* BLIT */
	uint32_t b_src, b_dst, b_color, b_color2;
	uint16_t b_sstride, b_dstride, b_w, b_h, b_key;
	uint64_t blit_done_us;
	int blit_busy;

	/* stats */
	uint64_t blit_px[8];
	int quiet;
	int no_eot;                 /* --no-eot */
	uint32_t wrong_stop;        /* env MALVINA_EMU_STOP_WRONG: the frame to stop at, 30 after a test's first "... WRONG"
	                               line (its got / want lines still come); 0 none (О9.8: a caught mutant ends early) */
	int glide_n, glide_dx, glide_dy, glide_b, glide_k, glide_trace;   /* "EMU GLIDE n dx dy buttons" (the tests) */
	int shots_n, shots_k;       /* "EMU SHOTS n prefix": the next n frames to prefix_NNN.png (the tests) */
	char shots_prefix[200];
	double rtc_late_us;         /* --rtc-late MS: the time registers read 0 until then */
	const char *rtc_at;         /* --rtc "YYYY-MM-DD hh:mm:ss": the clock from then (as the registers show it, no zone), not the host's */
	double dbg_period_us;       /* --debug-fifo MS: the board's console FIFO (256 bytes, emptied by the MCU
	                             * every MS); 0: off, every byte gets out */
	double dbg_next_us;
	int dbg_level;
	unsigned long long dbg_lost;
	int bad_access_reported;
} machine_t;

extern machine_t *M;

void pal_write(int i, uint32_t v);      /* gpu.c: palette[i] = v, now */

/* machine.c */
void machine_reset(void);
double machine_now_us(void);
/* usbnet.c: --usb-net */
int usbnet_set(const char *host_port);
int usbnet_on(void);
int usbnet_read(double now_us, uint8_t *b, int room);
void usbnet_put(uint8_t c);
/* src/web: the media without files. n sectors at lba of medium d (0 the image, 1 SD2) read into / written from mem:
 * 0 done, -1 an error, 1 later: blk_ext_done(bad) then; the machine sees BUSY till that */
extern int (*blk_ext)(int d, int cmd, uint32_t lba, uint32_t n, uint8_t *mem);
extern double blk_ext_speed;            /* times faster than the board's disk */
void blk_ext_done(int bad);
void machine_update_irq(void);
void machine_poll_events(void);
void input_key(int hid, int up);
void input_joy(unsigned l, unsigned r);         /* what the pads hold now */
void input_mouse(int dx, int dy, int buttons, int wheel);

/* snd.c */
void snd_model_reset(snd_t *s);
void snd_push(snd_t *s, uint32_t frame);
void snd_ctrl(snd_t *s, uint16_t v);
void snd_esp_write(snd_t *s, uint16_t v);
uint16_t snd_esp_read(const snd_t *s);
void snd_esp_frame(snd_t *s, int16_t l, int16_t r);   /* an I2S frame taken */
void snd_esp_clocks(snd_t *s, uint32_t n);            /* n clocks of 25 MHz without one */
uint32_t snd_frame(snd_t *s, int *irq);
void snd_frame_begin(snd_t *s, int *irq);
void snd_frame_voice(snd_t *s, int v, int *irq);
uint32_t snd_frame_end(snd_t *s);
uint16_t snd_voice_read(snd_t *s, int v, int off);
void snd_voice_write(snd_t *s, int v, int off, uint16_t x);
uint16_t snd_vstat(const snd_t *s);
void snd_vstat_clear(snd_t *s, uint16_t bits);
void snd_vgo(snd_t *s, uint16_t bits);
void snd_open_wav(const char *path);
void snd_close(void);
void snd_update(void);
/* the ESP32's I2S (Н2.1): the next 44.1 kHz frame; 0 = no ESP32 sound on the pins (no frame) */
extern int (*snd_esp_src)(int16_t *l, int16_t *r);
extern void (*snd_sink)(uint32_t lr);   /* the window's audio (win.c): every 48 kHz frame, L << 16 | R */
extern void (*midi_sink)(uint8_t b, double us);   /* О73.4: a byte left for the MIDI synth at this time */
void midi_write(uint8_t b);
void rtc_init(void);
uint8_t rtc_read(int n);
void rtc_commit(void);

/* main.c */
void malvina_stop(void);

/* gpu.c */
void video_timing(int mode, int *h, int *v, int *lines_total, double *line_us);
void video_latch(void);
void video_render(uint8_t *rgb, int *w, int *h);   /* rgb: 1024*768*3 max */
int png_write(const char *path, const uint8_t *rgb, int w, int h);
uint16_t blit_reg_read(uint32_t off);
void blit_reg_write(uint32_t off, uint16_t v);

#endif
