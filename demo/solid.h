/* Part 5: the logo's data (tools/mklogo.py) */
#ifndef SOLID_H
#define SOLID_H
#include <stdint.h>
#define L3_PTS 420                       /* at most */
typedef struct { int16_t x, y; } pos_t;
typedef struct { int16_t a, b, nx, ny; } wall_t;     /* from point a to b; the normal, 1.14 */
typedef struct { int16_t mid, p0, p1, w0, w1, c; } letter_t;      /* pieces of the face, walls, colour */
extern const int l3_pts, por_w, por_h;
extern const pos_t l3_pt[];
extern const wall_t l3_wall[];
extern const letter_t l3_letter[9];
extern const uint16_t l3_piece[];        /* a piece: corners l3_piece[i] .. l3_piece[i + 1] - 1 */
extern const int16_t l3_corner[];
extern const uint8_t por_rgb[], por_run[];           /* 4 bits a channel; a line: {start, n, {end, colour} * n} .. 255 */
extern const uint16_t por_row[];         /* [layer * por_h + y] */
#endif
