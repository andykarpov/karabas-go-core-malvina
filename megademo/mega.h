/* Malvina Megademo (docs/PLAN.md, О57): what the parts share. */
#ifndef MEGA_H
#define MEGA_H
#include <stdint.h>
#include "mv.h"
#include "mv/hw.h"
#define VRAM(a) (0x800000u + ((a) & 0x3FFFFF))
#define SIN(a) ((int32_t)sin1k[(a) & 1023])
static inline void vram_at(uint32_t a) { VID_VRAM_BANK = (uint16_t)(a >> 22); }
static inline void blt_wait(void) { while (BLT_STATUS & 1) ; }
uint32_t whole(uint32_t n);                  /* video memory, not over the edge of the CPU's 4 MB window */
void win(int n, int x, int y, int w, int h, uint32_t base, int stride, uint16_t ctrl);
extern uint32_t lost;                        /* frames that came late */
int keys(void);                              /* Esc: leaves; 1: Space, 2: Enter (what goes on to the next part takes both; part 7 has its own use for Enter) */
extern int key_op, key_qa;                   /* O is held: -1; P: 1; Q: 1, A: -1 */
void leave(void) __attribute__((noreturn));
void song_start(const uint8_t *song, int timer);   /* it goes round by itself; timer 0: the part calls song_poll() */
int song_poll(void);
void song_stop(void);                        /* silence, the synthesizer as after power on; waits ~0.1 s */
extern const uint8_t song1[], song2[], song3[], song4[], song5[], song6[], song7[], song8[];
/* A letter, 4 bits a pixel, into an ARGB4444 line of text; ink: 16 colours for each of its h lines */
void glyph(uint32_t at, uint32_t stride, const uint8_t *s, int w, int h, const uint16_t (*ink)[16]);
uint16_t argb4(uint32_t rgb, int a);
uint32_t mix(uint32_t a, uint32_t b, int f);  /* f 0..256 */
uint32_t beam16(const uint32_t *const *lines, void (*step)(void));    /* beam.S: 600 pointers to 16 colours each */
void part1(void);
void part2(void);
void part3(void);
void part4(void);
void part5(void);
void part6(void);
void part7(void);
void part8(void);
void loader(int part);                       /* the words before a part, in windows 0 and 1 (part2.c) */
#endif
