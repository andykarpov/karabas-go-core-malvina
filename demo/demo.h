/* Malvina's tech demo (docs/PLAN.md, Д). Bare machine: interrupts off from the start, the beam is the clock. */
#ifndef DEMO_H
#define DEMO_H
#include <stdint.h>
#include "mv.h"
#include "mv/hw.h"
#include "art.h"

#define V_LINES 628
#define LINE_NOW (VID_LINE & 0x3FF)
uint32_t beam(const uint32_t *ground, const uint32_t *ink, void (*step)(void));
uint32_t beam16(const uint32_t *const *lines, void (*step)(void));       /* 600 pointers to 16 colours each */
void pal256(const uint32_t *p);         /* the whole palette: ~7 lines */
extern uint32_t lost;                   /* lines lost so far: 0, or a step is too long */
extern int en;                          /* lang.c: the texts are English (1) or Russian (0) */
void lang_read(void);
void leave(void) __attribute__((noreturn));   /* a soft reset: the ROM starts AUTORUN.MVX (Malvina) again */
int keys(void);                         /* Esc: leaves; 1: Space or Enter pressed */
void win(int n, int x, int y, int w, int h, uint32_t base, int stride, int on);   /* CLUT8, opaque */
void vram_at(uint32_t a);               /* the bank of the CPU's window */
#define VRAM(a) (0x800000u + ((a) & 0x3FFFFF))
void shot(int frame);                   /* test builds: a picture of the frame numbered */
void part_tape(void);
void part_bars(void);
void part_plasma(void);
void part_tunnel(void);
void part_bobs(void);
int bobs_step(void);                     /* its preparations, a small piece; 0: all done */
void floor_line(void);                  /* part 5's floor, a line; part 4 has the time */
int logo_step(void);                    /* the logo's turns, a small piece; 0: all done */
void logo_first(void);                   /* before the steps: a clean working picture */
void logo_mem(uint32_t at, uint32_t n);  /* video memory for them */
void part_solid(void);
void music(void);                        /* once a frame, in the blanking: at most 16 bytes to the MIDI port */
void music_part(int n);                  /* SONG_..: that part's music from its beginning */
void music_turn(int i);                  /* a note of the bobs' secret; -1: silence */
void music_setup(void);
void music_reset(void);
#endif
