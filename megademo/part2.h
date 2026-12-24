/* Part 2's picture, bars and text (tools/mkart2.py -> art/part2.c) */
#ifndef PART2_H
#define PART2_H
#include <stdint.h>
#include "art/part2_at.h"
typedef struct { uint16_t x, g; } letter2_t;
extern const uint32_t p2_row[600], p2_bar[BARS], p2_gofs[];
extern const uint8_t p2_pic[], p2_glass[16][3], p2_gw[], p2_glyph[];
extern const letter2_t p2_line[], p2_load[];
#endif
