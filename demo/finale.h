/* Part 6: the greetings' data (tools/mkgreet.py) and what solid.c gives to finale.c */
#ifndef FINALE_H
#define FINALE_H
#include <stdint.h>
typedef struct { int16_t x, y; uint8_t g, h, style; } greet_t;   /* a letter: where, which, its height */
typedef struct { int n, h, stop, free_w; const uint8_t *font, *w, *free_text; const uint32_t *ofs; const greet_t *at; } greet_set_t;
extern const greet_set_t greets[2];      /* Russian, English */
extern const uint8_t free_digit[];

typedef struct { uint32_t at; int16_t x, y, w, h; } shot_t;
extern volatile int now_t;               /* frames */
extern volatile uint32_t vbl_us;         /* what the blanking's interrupt has taken so far */
extern void (*volatile each_frame)(void);      /* called in each blanking */
extern int torus_at;                     /* bytes: the corner of the torus's window in the picture */
void torus_small(int t);                 /* a picture of it, no shadow */
void show_shot(int n, const shot_t *r, int dx, int dy, int a);
const shot_t *portrait(int t);
int greet_step(void);                    /* a letter drawn; 0: all done */
void greet_mem(uint32_t at);
void finale_ready(void);                 /* the balls, the gauge: while the logo swings */
void finale(void);
#endif
