/* Part 1's pictures and texts (tools/mkart1.py -> art/part1.c) */
#ifndef PART1_H
#define PART1_H
#include <stdint.h>
#include "art/part1_at.h"
#define PAN_W 1600
#define LOGO_H 208
#define GH 48
typedef struct { uint16_t x; uint16_t g; } letter_t;
extern const uint32_t p1_row[LOGO_H], p1_gofs[];
extern const uint8_t p1_logo[], p1_glyph[], p1_gadv[], p1_gw[], p1_glint[];
extern const letter_t p1_intro[], p1_loop[], p1_low[];      /* x 0xFFFF: the end */
extern const int16_t sin1k[1024];                          /* 16384 = 1 */
#endif
