/* Part 5: the word's data (tools/mklogo.py) */
#ifndef SOLID_H
#define SOLID_H
#include <stdint.h>
#define L3_PTS 80                        /* at most */
typedef struct { int16_t a, b, nx, ny; } wall_t;     /* from point a to b; the normal, 1.14 */
typedef struct { int16_t mid, p0, p1, w0, w1, f0, f1; } letter_t;
extern const int16_t l3_pt[][2];
extern const wall_t l3_wall[];
extern const uint8_t l3_face[][4];
extern const letter_t l3_letter[7];
#endif
