/* Malvina: MVP1 pictures (О8: the boot screen, the wallpaper; the format: sdk/tools/mvp.py). Freestanding: the boot
 * ROM's loader and wm build the same mvp.c. */
#ifndef MV_MVP_H
#define MV_MVP_H
#include <stdint.h>

#define MVP_HEAD 16
/* the picture's size from the header: 0, or -1 (not MVP1, the stream's size does not match n) */
int mvp_info(const uint8_t *f, uint32_t n, uint16_t *w, uint16_t *h);
/* unpacks the whole file f (n bytes) into out: w * h pixels, rows one after another (stride = w). 0, or -1: a bad file
 * (header, a token past the end of the stream or of the picture, a copy from before the start, the sum); nothing is
 * written outside out[0 .. w * h - 1], also for a bad file. out may be the CPU's window into video memory. */
int mvp_unpack(const uint8_t *f, uint32_t n, volatile uint16_t *out);
#endif
