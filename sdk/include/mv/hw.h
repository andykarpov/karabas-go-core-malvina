/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina registers (docs/HW.md): the raw hardware. Programs use mv.h; this file is for drivers and tests.
 * Also used by the boot ROM sources (src/sw/hw.h includes it). */
#ifndef MV_HW_H
#define MV_HW_H
#include <stdint.h>

#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))

/* SYS */
#define SYS_ID        REG16(0xE00000)
#define SYS_CTRL      REG16(0xE00004)
#define SYS_IRQ_STAT  REG16(0xE00008)
#define SYS_IRQ_MASK  REG16(0xE0000A)
#define SYS_TIMER     REG32(0xE0000C)
#define SYS_US        REG32(0xE00010)
#define SYS_FRAME     REG32(0xE00014)
#define SYS_DEBUG     (*(volatile uint8_t *)0xE00019)
#define SYS_FEATURES  REG16(0xE0001A)  /* О25: FEAT_*; 0xFFFF: a core before it, none of them: FEAT(bit) */
#define SYS_BOARD     REG16(0xE0001C)  /* 1 Go, 2 Mini, 3 Mini G, 0 not told yet */
#define SYS_BUILD(n)  REG16(0xE00020 + 2 * (n))   /* n 0..3: two ASCII characters each */
#define FEAT_JOY    1
#define FEAT_MIDI   2
#define FEAT_SER    4
#define FEAT_MATRIX 8
#define FEAT_BTN    16
#define FEAT_RELOAD 32
#define FEAT_PC     64
#define FEAT(b)       (!(SYS_FEATURES & 0x8000) && (SYS_FEATURES & (b)))

/* The boot mailbox in SRAM (above the loader's stack, below the programs): a program's _exit writes
 * MV_BOOT_EXIT and its status before it jumps back to the ROM, so the loader knows a return from a
 * reset (after a reset AUTORUN.MVX runs, after a return the menu shows). */
#define MV_BOOT_MAGIC   (*(volatile uint32_t *)0x00FFE0)
#define MV_BOOT_STATUS  (*(volatile uint32_t *)0x00FFE4)
#define MV_BOOT_PROG    (*(volatile uint32_t *)0x00FFE8)   /* the loader's: menu row of the program */
#define MV_BOOT_EXIT    0x45584954u                          /* 'EXIT' */
/* О8: the boot screen handed to the program (the loader showed /System/Boot.mvp and the program's MVX header has
 * MVX_F_BOOTPIC): window 0 still shows it; its block of video memory (the picture, then the clean strip under the
 * step's text: sdk/os/pics/bootlook.h) at MV_BOOT_PIC, MV_BOOT_PICN bytes. MV_BOOT_PICM = MV_BOOT_PICOK only then; the
 * loader clears it on every other way (SRAM keeps it over a reset). */
#define MV_BOOT_PIC     (*(volatile uint32_t *)0x00FFEC)
#define MV_BOOT_PICN    (*(volatile uint32_t *)0x00FFF0)
#define MV_BOOT_PICM    (*(volatile uint32_t *)0x00FFF4)
#define MV_BOOT_PICOK   0x42504943u                          /* 'BPIC' */
/* О28: the OS starts in safe mode (F8 in the loader, dos mv_shutdown): the kernel reads the word at its start and clears it */
#define MV_BOOT_SAFEM   (*(volatile uint32_t *)0x00FFF8)
#define MV_BOOT_SAFEOK  0x53414645u                          /* 'SAFE' */
/* О31: the starter tells which system it starts (os/sysslot.h SYS_TOLD | SYS_A..); the kernel reads and clears it */
#define MV_BOOT_SYS     (*(volatile uint32_t *)0x00FFFC)
#define MVX_F_BOOTPIC   1u                                   /* MVX1 header word 6 (byte 24): keeps the boot screen */
#define CTRL_OVL      1
#define IRQ_INPUT 1
#define IRQ_BLK   2
#define IRQ_VBL   4
#define IRQ_BLIT  8
#define IRQ_TIMER 16

/* SND, MIDI, RTC (Ф5) */
#define SND_DATA      REG32(0xE03000)
#define SND_LEVEL     REG16(0xE03004)
#define SND_THRESH    REG16(0xE03006)
#define SND_CTRL      REG16(0xE03008)
#define SND_VOL       REG16(0xE0300A)
#define SND_UNDERRUN  REG16(0xE0300C)
#define SND_ESP       REG16(0xE0300E)  /* Н2.1: bit 0 mix the ESP32, bit 15 (R) its frames come */
#define SND_PLAY      1
#define SND_FLUSH     2
#define SND_VSTAT     REG16(0xE03020)  /* bit v: voice v crossed LOW (W1C) */
#define SND_VGO       REG16(0xE03022)  /* bits: those voices' pause off in one clock */
#define SNDV_ADDR(v)  REG32(0xE03100 + 32 * (v))   /* SND voices (О7.1) */
#define SNDV_LEN(v)   REG16(0xE03104 + 32 * (v))
#define SNDV_POS(v)   REG16(0xE03106 + 32 * (v))
#define SNDV_AVAIL(v) REG16(0xE03108 + 32 * (v))   /* a write adds */
#define SNDV_STEP(v)  REG16(0xE0310A + 32 * (v))
#define SNDV_VOLL(v)  REG16(0xE0310C + 32 * (v))
#define SNDV_VOLR(v)  REG16(0xE0310E + 32 * (v))
#define SNDV_CTRL(v)  REG16(0xE03110 + 32 * (v))
#define SNDV_LOW(v)   REG16(0xE03112 + 32 * (v))
#define SNDV_ON       1
#define SNDV_U8       2
#define SNDV_STEREO   4
#define SNDV_PAUSE    8
#define SND_VOICES    2
#define MIDI_DATA     REG16(0xE03010)
#define MIDI_STATUS   REG16(0xE03012)
#define RTC_REG(n)    REG16(0xE04000 + 2 * (n))
#define IRQ_SND   32

/* NET (Н1.1): the ESP8266 UART, the ESP32 SPI */
#define NET_TX        REG16(0xE05000)
#define NET_RX        REG16(0xE05002)  /* bit 15: a byte (7-0); 0: empty */
#define NET_RX_COUNT  REG16(0xE05004)
#define NET_TX_COUNT  REG16(0xE05006)
#define NET_DIV       REG16(0xE05008)  /* clocks of 25 MHz a bit: 217 = 115200, 27 = 921600 */
#define NET_CTRL      REG16(0xE0500A)  /* 1: clear RX, 2: clear TX */
#define NET_RX_LOST   REG16(0xE0500C)
#define NET_RX_THRESH REG16(0xE0500E)
#define NET_SPI_DATA  REG16(0xE05010)
#define NET_SPI_DATA16 REG16(0xE05012)
#define NET_SPI_CTRL  REG16(0xE05014)  /* bit 0 CS, 11-8 DIV, 15 busy */
#define IRQ_NET   64

/* INPUT */
#define KBD_COUNT     REG16(0xE01000)
#define KBD_DATA      REG16(0xE01002)
#define MOUSE_X       REG16(0xE01004)
#define MOUSE_Y       REG16(0xE01006)
#define MOUSE_BTN     REG16(0xE01008)
#define MOUSE_WHEEL   REG16(0xE0100A)
#define JOY_REG(n)    REG16(0xE0100C + 2 * (n))   /* n 0, 1: the pads (О25) */
#define BTN_REG       REG16(0xE01010)

/* LINK (О25): USB MIDI, the USB serial port's input, the LED matrix, the core loaded again */
#define LINK_MIDI_COUNT REG16(0xE06000)
#define LINK_MIDI_DATA  REG16(0xE06002)  /* bit 8: a byte (7-0); read as many as COUNT said */
#define LINK_PC         REG16(0xE06004)
#define LINK_STATUS     REG16(0xE06006)  /* bit 0 the bytes to the PC full, 1 DEBUG full */
#define LINK_SER_COUNT  REG16(0xE06008)
#define LINK_SER_DATA   REG16(0xE0600A)
#define LINK_CTRL       REG16(0xE0600E)  /* bit 0 / 1 the interrupt of MIDI / SER, 8 / 9 empty them */
#define LINK_MTX_CTL    REG16(0xE06010)  /* bit 0 clear, 1 show, 2 brightness (7-4), 3 the level meter */
#define LINK_MTX_PIXEL  REG16(0xE06012)
#define LINK_MTX_ROW    REG16(0xE06014)  /* byte number << 8 | bits */
#define LINK_RELOAD     REG16(0xE06016)  /* 0x4B47 */
#define IRQ_LINK  128
/* CTRL's bits 0, 1 on / off in one instruction: the LINK interrupt changes them too */
static inline void link_ctrl_on(uint16_t b) { __asm__ volatile("or.w %0,0xE0600E" : : "d"(b) : "cc"); }
static inline void link_ctrl_off(uint16_t b) { __asm__ volatile("and.w %0,0xE0600E" : : "d"((uint16_t)~b & 3) : "cc"); }

/* BLK */
#define BLK_LBA       REG32(0xE02000)
#define BLK_ADDR      REG32(0xE02004)
#define BLK_COUNT     REG16(0xE02008)
#define BLK_CMD       REG16(0xE0200A)
#define BLK_STATUS    REG16(0xE0200C)
#define BLK_SECTORS   REG32(0xE02010)

/* VIDEO */
#define VID_MODE      REG16(0xE10000)
#define VID_LINE      REG16(0xE10002)
#define VID_BACKCOL   REG32(0xE10004)
#define VID_VRAM_BANK REG16(0xE10008)
#define VID_PALETTE   ((volatile uint32_t *)0xE10400)

typedef struct {
	uint16_t ctrl;
	int16_t x, y;
	uint16_t w, h, pad0;
	uint32_t base;
	uint16_t stride, pad1[7];
} hw_win_t;
#define VID_WIN       ((volatile hw_win_t *)0xE11000)
#define VID_NWIN      8      /* windows 0 (top) .. 7 */
#define WIN_EN        1
#define WIN_RGB565    0
#define WIN_CLUT8     2
#define WIN_ARGB4444  4
#define WIN_SHADOW    8
#define WIN_ALPHA(a)  ((uint16_t)((a) << 8))

typedef struct {
	uint16_t ctrl;
	int16_t x, y;
	uint16_t pad0;
	uint32_t base;
	uint16_t pad1[2];
} hw_spr_t;
#define VID_SPR       ((volatile hw_spr_t *)0xE11200)

/* BLIT */
#define BLT_CMD       REG16(0xE20000)
#define BLT_STATUS    REG16(0xE20002)
#define BLT_SRC       REG32(0xE20004)
#define BLT_DST       REG32(0xE20008)
#define BLT_SSTRIDE   REG16(0xE2000C)
#define BLT_DSTRIDE   REG16(0xE2000E)
#define BLT_W         REG16(0xE20010)
#define BLT_H         REG16(0xE20012)
#define BLT_COLOR     REG32(0xE20014)
#define BLT_COLOR2    REG32(0xE20018)
#define BLT_KEY       REG16(0xE2001C)
enum { BLT_FILL = 1, BLT_COPY, BLT_COPY_KEY, BLT_BLEND, BLT_GLYPH, BLT_GRADV };

/* CPU window into the video memory */
#define VWIN          ((volatile uint8_t *)0x800000)

#endif
