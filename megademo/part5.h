/* Part 5's letters, words (tools/mkart5.py -> art/part5.c); the wall is in shick.dat */
#ifndef PART5_H
#define PART5_H
#include <stdint.h>
#include "art/part5_at.h"
typedef struct { uint8_t x, y, w, h; uint16_t at; } box5_t;
typedef struct { int16_t x, y, l; } spot5_t;
extern const uint8_t p5_font[], p5_text[];
extern const box5_t p5_box[CHARS5];
extern const spot5_t p5_way[WAY5];
#endif
