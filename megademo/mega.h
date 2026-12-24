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
int keys(void);                              /* Esc: leaves; 1: Space or Enter */
void leave(void) __attribute__((noreturn));
void song_start(const uint8_t *song);        /* its own clock, 10 ms; it goes round by itself */
void song_stop(void);                        /* silence, the synthesizer as after power on; waits ~0.1 s */
extern const uint8_t song1[];
void part1(void);
#endif
