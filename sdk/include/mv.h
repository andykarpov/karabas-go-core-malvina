/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* libmv — the Malvina hardware layer (HAL) of the SDK (Ф6.4); docs/SDK.md describes it with examples.
 *
 * Thin on purpose: every call is a few register writes, no hidden threads. It knows the machine
 * (screen, windows, blitter, input, sound, MIDI, disk blocks, clock, timers); files, processes and
 * windows-as-objects belong to the OS above it. The hardware rules (write-only window registers,
 * long counters read high word first, the sound FIFO refill) live here, not in programs.
 *
 * Errors: functions that can fail return a negative MV_E* code, 0 or a count on success. */
#ifndef MV_H
#define MV_H
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MV_EINVAL  (-1)     /* bad argument */
#define MV_ENODEV  (-2)     /* no disk */
#define MV_EIO     (-3)     /* the device reported an error */
#define MV_ENOMEM  (-4)     /* no video memory left */

/* ================================================================ system: time, interrupts */

uint32_t mv_us(void);                       /* microseconds since reset (wraps after 71 minutes) */
uint32_t mv_frame(void);                    /* frames shown since reset (60 per second) */
void mv_delay_us(uint32_t us);
void mv_wait_frame(void);                   /* until the next vertical blank starts */

/* Interrupt sources (bits of SYS.IRQ_STAT). A handler runs in interrupt context: keep it short. */
enum { MV_IRQ_INPUT = 0, MV_IRQ_BLK, MV_IRQ_VBL, MV_IRQ_BLIT, MV_IRQ_TIMER, MV_IRQ_SND, MV_IRQ_COUNT };
typedef void (*mv_irq_fn)(void);
void mv_irq_set(int source, mv_irq_fn fn);  /* fn = NULL: the source masked */
void mv_timer(uint32_t period_us, mv_irq_fn fn);   /* periodic TIMER interrupt; 0 / NULL = off */
uint16_t mv_irq_disable(void);              /* all interrupts off; returns the state for: */
void mv_irq_restore(uint16_t state);

void mv_debug_putc(int c);                  /* the debug console (also stdout / stderr) */

/* ================================================================ video: screen, windows, sprites */

enum { MV_MODE_800x600 = 0, MV_MODE_640x480 = 1 };
void mv_video_mode(int mode);
int mv_screen_w(void);
int mv_screen_h(void);
void mv_backcol(uint32_t rgb);              /* 00RRGGBB where no window is */

/* Video memory (32 MB, byte addresses 0..1FFFFFF): a simple allocator from the bottom; the top
 * 2 MB are the SDK's (fonts, cursor). mv_vram_alloc returns 0 when full (0 is never a valid block). */
uint32_t mv_vram_alloc(uint32_t bytes);     /* 64-byte aligned */
void mv_vram_free_all(void);
void mv_vram_write(uint32_t addr, const void *src, uint32_t n);   /* through the CPU window (slow) */
void mv_vram_read(void *dst, uint32_t addr, uint32_t n);

/* A surface: an RGB565 (or ARGB4444 / CLUT8) pixel buffer in video memory. */
typedef struct {
	uint32_t base;                          /* address of the top-left pixel */
	uint16_t stride;                        /* bytes per line */
	uint16_t w, h;
} mv_surf_t;
int mv_surf_alloc(mv_surf_t *s, int w, int h);     /* 16-bit pixels; MV_ENOMEM */

/* Windows: 8 hardware layers, 0 on top. The registers take effect at the next frame. */
enum { MV_FMT_RGB565 = 0, MV_FMT_CLUT8 = 1, MV_FMT_ARGB4444 = 2 };
#define MV_NWIN 8
typedef struct {
	int x, y;                               /* screen position (may be off screen) */
	mv_surf_t surf;                         /* what is shown: surf.w x surf.h */
	uint8_t fmt;                            /* MV_FMT_* */
	uint8_t alpha;                          /* 255 = opaque */
	uint8_t shadow;                         /* 1: soft shadow under the window */
	uint8_t visible;
} mv_win_t;
void mv_win_set(int n, const mv_win_t *w);
void mv_win_move(int n, int x, int y);
void mv_win_show(int n, int visible);
const mv_win_t *mv_win_get(int n);          /* the last values set (the registers cannot be read) */

/* Sprites: 4, above all windows; 32 x 32 ARGB4444 at base (stride 64 bytes). */
#define MV_NSPR 4
void mv_spr_set(int n, uint32_t base, int x, int y, int visible);
void mv_spr_move(int n, int x, int y);

void mv_palette_set(int first, int count, const uint32_t *rgb);  /* CLUT8: 00RRGGBB */

/* ================================================================ drawing (the blitter) */

/* Colours are AARRGGBB; AA < FF blends. Coordinates are clipped to the surface. Operations are
 * queued to the blitter: mv_blit_wait() before the CPU reads or writes the pixels. */
void mv_blit_wait(void);
void mv_fill(const mv_surf_t *s, int x, int y, int w, int h, uint32_t argb);
void mv_gradv(const mv_surf_t *s, int x, int y, int w, int h, uint32_t top, uint32_t bottom);
void mv_copy(const mv_surf_t *dst, int dx, int dy, const mv_surf_t *src, int sx, int sy, int w, int h);
void mv_copy_key(const mv_surf_t *dst, int dx, int dy, const mv_surf_t *src, int sx, int sy, int w, int h, uint16_t key);
void mv_blend(const mv_surf_t *dst, int dx, int dy, const mv_surf_t *src4444, int sx, int sy, int w, int h);
void mv_upload(const mv_surf_t *s, int x, int y, int w, int h, const uint16_t *pixels);  /* SRAM -> surface */
static inline uint16_t mv_rgb565(uint32_t rgb) { return (uint16_t)((rgb >> 8 & 0xF800) | (rgb >> 5 & 0x07E0) | (rgb >> 3 & 0x001F)); }

/* Text: anti-aliased fonts (UTF-8, Latin + Cyrillic). */
typedef struct { uint16_t code; int8_t adv, xoff, yoff; uint8_t w, h; uint16_t off; } mv_glyph_t;
typedef struct { int line, ascent, count; const mv_glyph_t *g; const unsigned char *data; } mv_font_t;
extern const mv_font_t mv_font_ui, mv_font_bold;   /* DejaVu Sans 13 px, regular and bold */
int mv_text(const mv_surf_t *s, const mv_font_t *f, int x, int y, const char *utf8, uint32_t argb);  /* y = top; returns the end x */
int mv_text_width(const mv_font_t *f, const char *utf8);

/* ================================================================ input */

enum { MV_EV_NONE = 0, MV_EV_KEY_DOWN, MV_EV_KEY_UP, MV_EV_MOUSE };
#define MV_MOD_CTRL  1
#define MV_MOD_SHIFT 2
#define MV_MOD_ALT   4
#define MV_MOD_GUI   8
typedef struct {
	uint8_t type;                           /* MV_EV_* */
	uint8_t key;                            /* USB HID usage (MV_KEY_*) */
	uint8_t mods;                           /* MV_MOD_* at the time of the event */
	uint8_t buttons;                        /* mouse: bit 0 left, 1 right, 2 middle */
	int ch;                                 /* key down: the character (ASCII, US layout), 0 if none */
	int16_t dx, dy, wheel;                  /* mouse: movement since the last mouse event */
	int16_t x, y;                           /* mouse: pointer position, kept inside the screen */
} mv_event_t;
int mv_event_poll(mv_event_t *e);           /* 1 and *e if there is one, else 0 (never waits) */
void mv_event_wait(mv_event_t *e);
int mv_key_pressed(int key);                /* the key is held now */
int mv_getchar(void);                       /* waits for a key with a character (also stdin) */
void mv_mouse_pos(int x, int y);            /* where the pointer is now */

#define MV_KEY_A 0x04       /* .. Z = 0x1D */
#define MV_KEY_1 0x1E       /* .. 9 = 0x26, 0 = 0x27 */
#define MV_KEY_ENTER 0x28
#define MV_KEY_ESC 0x29
#define MV_KEY_F8 0x41
#define MV_KEY_BACKSPACE 0x2A
#define MV_KEY_TAB 0x2B
#define MV_KEY_SPACE 0x2C
#define MV_KEY_F1 0x3A      /* .. F12 = 0x45 */
#define MV_KEY_RIGHT 0x4F
#define MV_KEY_LEFT 0x50
#define MV_KEY_DOWN 0x51
#define MV_KEY_UP 0x52
#define MV_KEY_LCTRL 0xE0
#define MV_KEY_LSHIFT 0xE1
#define MV_KEY_LALT 0xE2

/* ================================================================ sound and MIDI */

/* Stereo 16-bit at 48 kHz. Either push frames (mv_snd_write waits while the FIFO is full) or give a
 * callback that fills frames from the SND interrupt (mv_snd_start); not both. */
#define MV_SND_RATE 48000
typedef void (*mv_snd_fill)(int16_t *lr, int frames, void *user);   /* lr: L, R, L, R ... */
void mv_snd_start(mv_snd_fill fill, void *user);
void mv_snd_stop(void);
int mv_snd_write(const int16_t *lr, int frames);   /* returns frames written (all of them) */
void mv_snd_volume(int vol);                /* 0..255 */
uint16_t mv_snd_underruns(void);

void mv_midi_send(const uint8_t *bytes, int n);     /* to the on-board synthesizer (SAM2695) */
void mv_midi_note_on(int ch, int note, int vel);
void mv_midi_note_off(int ch, int note);
void mv_midi_program(int ch, int prog);

/* ================================================================ disk blocks (512 bytes) */

#define MV_SECTOR 512
int mv_blk_present(void);
uint32_t mv_blk_sectors(void);
int mv_blk_read(uint32_t lba, void *buf, uint32_t count);          /* buf in SRAM, even address */
int mv_blk_write(uint32_t lba, const void *buf, uint32_t count);

/* ================================================================ clock */

typedef struct { int year, month, day, hour, min, sec, wday; } mv_time_t;  /* year 2000..2099, wday 0 = Sunday */
int mv_rtc_get(mv_time_t *t);
int mv_rtc_set(const mv_time_t *t);
/* time(), gettimeofday() and clock_gettime() of the C library also work (from the clock + mv_us). */

#ifdef __cplusplus
}
#endif
#endif
