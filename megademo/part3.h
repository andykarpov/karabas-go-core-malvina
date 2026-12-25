/* Part 3's logo, balls, letters of dots and text (tools/mkart3.py -> art/part3.c) */
#ifndef PART3_H
#define PART3_H
#include <stdint.h>
#include "art/part3_at.h"
extern const uint32_t p3_row[4][LH];
extern const uint8_t p3_logo[], p3_ball[SIZES][BOX * BOX][2], p3_mat[MATS][2], p3_font[][5], p3_text[], p3_pale[SIZES][FLAT * BOX][2], p3_form[BARS3];
extern const uint16_t p3_sky[STRIPS][4], p3_hits[BARS3][2];
#endif
