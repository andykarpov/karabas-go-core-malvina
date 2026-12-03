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
#define N_SPR 4

enum { IRQ_INPUT = 1, IRQ_BLK = 2, IRQ_VBL = 4, IRQ_BLIT = 8, IRQ_TIMER = 16 };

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
	int kbd_head, kbd_count;
	uint16_t mouse_x, mouse_y, mouse_btn, mouse_wheel;

	/* BLK */
	FILE *disk;
	uint32_t disk_sectors;
	uint32_t blk_lba, blk_addr;
	uint16_t blk_count, blk_status;
	uint64_t blk_done_us;

	/* VIDEO */
	uint16_t mode;
	uint32_t backcol;
	uint16_t vram_bank;
	uint32_t palette[256];
	uint16_t us_lo, frame_lo;          /* low words latched by a read of the high word */
	win_t win[N_WIN], win_live[N_WIN];   /* registers / latched at vblank */
	spr_t spr[N_SPR], spr_live[N_SPR];
	uint32_t backcol_live;
	uint16_t mode_live;

	/* BLIT */
	uint32_t b_src, b_dst, b_color, b_color2;
	uint16_t b_sstride, b_dstride, b_w, b_h, b_key;
	uint64_t blit_done_us;
	int blit_busy;

	/* stats */
	uint64_t blit_px[8];
	int quiet;
	int bad_access_reported;
} machine_t;

extern machine_t *M;

/* machine.c */
void machine_reset(void);
double machine_now_us(void);
void machine_update_irq(void);
void machine_poll_events(void);
void input_key(int hid, int up);
void input_mouse(int dx, int dy, int buttons, int wheel);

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
