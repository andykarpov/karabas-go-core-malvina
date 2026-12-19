/* Part 3: what gen.c makes and plasma.c shows */
#ifndef PART3_H
#define PART3_H
#include <stdint.h>
#define PW 960                           /* the plasma and the tunnel: the screen looks at 800 x 600 of it */
#define PH 720
#define SHW 640                          /* the shade over the tunnel's end, ARGB4444 */
#define SHH 512
extern uint32_t plasma_at, tunnel_at, shade_at;
extern uint32_t hue_tab[64][8][32], tex[128][128];
extern uint8_t sm[256];
extern int8_t wave[256];
extern int32_t line_t[PH], line_s[SHH];  /* y * stride: no multiplications in a step */
extern int gen_ready;
extern void (*gen_job)(void);
void tables(void);
void gen_start(void);
uint32_t whole(uint32_t n);              /* VRAM within one 4 MB bank */
#endif
