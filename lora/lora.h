/* The Lora (docs/PLAN.md, О58): what the parts share. */
#ifndef LORA_H
#define LORA_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "mv.h"
#include "mv/hw.h"
#define VRAM(a) (0x800000u + ((a) & 0x3FFFFF))
static inline void vram_at(uint32_t a) { VID_VRAM_BANK = (uint16_t)(a >> 22); }
static inline void blt_wait(void) { while (BLT_STATUS & 1) ; }
extern const int16_t sin1k[1024];            /* 16384 is one */
static inline int32_t mul(int16_t a, int16_t b) { int32_t r = a; __asm__("muls.w %1,%0" : "+d"(r) : "dmi"(b) : "cc"); return r; }
static inline int wave(int a, int amp) { return (int)((mul(sin1k[a & 1023], (int16_t)amp) + 8192) >> 14); }   /* amp < 32768 */
int32_t sin16(uint16_t a);                   /* 65536 is the circle; 16384 is one */
/* main.c */
uint32_t whole(uint32_t n);                  /* video memory, not over the edge of the CPU's 4 MB window */
void win(int n, int x, int y, int w, int h, uint32_t base, int stride, uint16_t ctrl);
void sprite(int n, int x, int y, uint32_t base);     /* base 0: off */
int keys(void);                              /* 1: Space or Enter, on to the next part; Esc leaves; the letters below are held or were pressed */
extern uint8_t held[256];                    /* by HID code */
extern int pressed;                          /* the last key that went down, 0: none; the part clears it */
void leave(void) __attribute__((noreturn));
uint32_t mix(uint32_t a, uint32_t b, int f); /* f 0..256 */
uint16_t argb4(uint32_t rgb, int a);
void show(void);                             /* the blitter ends, the next frame begins: write the windows after it; late frames are counted */
void fresh(void);                            /* something long was done: the next frame is not a late one */
extern uint32_t lost, tick60;                /* frames that came late; frames since the part began */
uint32_t frame_us(void);                     /* when this frame began */
void blt(int cmd, uint32_t src, int ss, uint32_t dst, int ds, int w, int h);
void fill(uint32_t dst, int ds, int w, int h, uint32_t rgb);     /* rgb 0 is ARGB4444's clear too */
#define WORD4(w) (((uint32_t)(w) & 0xF800) << 8 | ((uint32_t)(w) & 0x7E0) << 5 | ((uint32_t)(w) & 31) << 3)      /* what fill must be told for this word of ARGB4444 */
void pal256(const uint32_t *p);
/* res.c */
int res_vram(const char *name, uint32_t at); /* 0: there is no such thing */
uint32_t res_ram(const char *name, void *to, uint32_t max);      /* how long */
void unlz(const uint8_t *s, uint32_t n, uint8_t *d); void copy32(void *d, const void *s, uint32_t longs);   /* fast.S */
#define BIG (640 * 1024)
extern uint8_t big[BIG];                     /* for what is needed while a part is made */
#define RAW (1700 * 1024)
extern uint8_t raw[RAW];                     /* for what a part unpacks as it goes */
/* music.c */
int song(int n);                             /* reads it and plays, round and round, by the timer */
void song_again(void);                       /* from the beginning */
void song_stop(void);
extern volatile uint8_t song_level[16];      /* a note's strength when it begins, falls by itself */
extern volatile uint16_t song_mask;          /* the channels that are heard */
/* text.c: letters, 16 inks for each line; index 0 of a text is the space */
typedef struct { uint32_t at[2]; int16_t w, adv, dx; } gl_t;
typedef struct { int n, h; gl_t g[80]; } font_t;
int font(font_t *f, const char *name, const uint16_t (*ink)[16], int half);  /* half: each letter also half a pixel lower */
int cfont(font_t *f, const char *name, const int16_t *sizes);    /* letters in their own colours */
void ramp(uint32_t *to, int n, const uint32_t *stop, int stops);
void inks(uint16_t (*ink)[16], int h, int y0, int y1, const uint32_t *stop, int stops, uint32_t line);   /* 1..7 the outline, 8..15 the face */
typedef struct { const font_t *f; const uint8_t *text; int len, first, x; uint32_t page[2]; int n[2]; struct { uint32_t at; int w; } was[2][72]; } line_t;    /* a line that goes by, drawn anew each frame; a page is wiped where its letters were */
void line_new(line_t *l, const font_t *f, const uint8_t *text, int len);
#define EDGE 96                              /* a page of a line: 1024 wide, the screen begins at 96 */
void line_go(line_t *l, int speed);
void line_draw(line_t *l, uint32_t page, int h, int (*y2)(int x, int i));    /* y2: twice the height of the letter's top */
typedef struct { const font_t *f; const uint8_t *text; int len, i, to; uint32_t at, under, x; int stride, span; } ring_t; /* a strip that goes round: drawn once a letter */
void ring_new(ring_t *r, const font_t *f, const uint8_t *text, int len, uint32_t clear);
uint32_t ring_go(ring_t *r, int speed);      /* the window's base */
void part1(void); void part2(void); void part3(void); void part4(void); void part5(void); void part6(void); void part7(void); void part8(void); void part9(void);
#endif
