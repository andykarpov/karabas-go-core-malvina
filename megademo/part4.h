/* Part 4's frame, letters and words (tools/mkart4.py -> art/part4.c) */
#ifndef PART4_H
#define PART4_H
#include <stdint.h>
#include "art/part4_at.h"
extern const uint16_t p4_ink[256];
extern const uint8_t p4_frame[], p4_font[], p4_big[], p4_petal[], p4_line[], p4_box[SIZES4][CHARS4][4], p4_col[6][PLACES];
#endif
