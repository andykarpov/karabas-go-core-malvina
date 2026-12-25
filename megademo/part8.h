/* Part 8's words (tools/mkart8.py -> art/part8.c; its pictures are in shick.dat) */
#ifndef PART8_H
#define PART8_H
#include <stdint.h>
#include "art/part8_at.h"
extern const uint8_t p8_text[], p8_adv[], p8_box[GLYPHS8 * TILT8][4];     /* a box: x, y, width, height */
#endif
