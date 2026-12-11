/* Malvina OS: the Paint's core (Б1.4): what it draws, as spans of rows, on an RGB565 canvas in SRAM; no OS calls,
 * built on the PC too (tests/b1paint/painthost.c). 32-bit arithmetic only (the 68000: no 64-bit products, a division
 * per row at most). Rectangles: inclusive corners. */
#ifndef PAINTCORE_H
#define PAINTCORE_H
#include <stdint.h>

#define PC_MAXW 800                     /* the canvas at most (SRAM: 960 KB) */
#define PC_MAXH 600
#define PC_POLY 64                      /* a polygon's corners at most */

struct pc_rect { int32_t x0, y0, x1, y1; };     /* empty: x0 > x1 */

/* where the spans go: the canvas (pc_canvas_sink) or the screen (the program's preview) */
struct pc_sink {
	void (*span)(struct pc_sink *s, int32_t y, int32_t x0, int32_t x1, uint16_t c);   /* x0 <= x1, not clipped */
	void *arg;
};

struct pc_canvas {
	uint16_t *p;                    /* w x h, rows of w */
	int32_t w, h;
	struct pc_rect dirty;           /* what the spans changed since pc_dirty_clear */
	struct pc_sink sink;            /* clips to the canvas, writes, grows dirty */
};

void pc_canvas_init(struct pc_canvas *cv, uint16_t *p, int32_t w, int32_t h);
void pc_dirty_clear(struct pc_canvas *cv);
void pc_rect_add(struct pc_rect *r, int32_t x0, int32_t y0, int32_t x1, int32_t y1);
uint16_t pc_get(const struct pc_canvas *cv, int32_t x, int32_t y);   /* 0 outside */

/* the tools: c the colour (RGB565); t a thickness (1..) */
void pc_line(struct pc_sink *s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t t, uint16_t c);
void pc_disc(struct pc_sink *s, int32_t cx, int32_t cy, int32_t d, uint16_t c);   /* d across: the brush */
void pc_brush(struct pc_sink *s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t d, uint16_t c);   /* discs along */
enum { PC_OUTLINE, PC_FILL, PC_BOTH };  /* both: the outline c, the inside f */
void pc_rectangle(struct pc_sink *s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int mode, int32_t t, uint16_t c, uint16_t f);
void pc_ellipse(struct pc_sink *s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int mode, int32_t t, uint16_t c, uint16_t f);
void pc_polygon(struct pc_sink *s, const int32_t *xy, int n, int mode, int32_t t, uint16_t c, uint16_t f);   /* n corners */
void pc_polyline(struct pc_sink *s, const int32_t *xy, int n, int32_t t, uint16_t c);
int32_t pc_ellipse_half(int32_t W, int32_t H, int32_t row);   /* the ellipse W x H: row's half width, doubled; -1 none */

/* the spray: n dots in the disc of radius r around cx, cy; *seed: its own generator (the frames repeat) */
void pc_spray(struct pc_sink *s, int32_t cx, int32_t cy, int32_t r, int32_t n, uint32_t *seed, uint16_t c);

/* the flood fill from x, y (its colour, 4 neighbours) with c: 0, -1 no memory (part filled) */
int pc_flood(struct pc_canvas *cv, int32_t x, int32_t y, uint16_t c);

/* a shape's box from the press a to b: Shift (square): the longer side both ways; the line: to 0 / 45 / 90 degrees */
void pc_box(int32_t ax, int32_t ay, int32_t *bx, int32_t *by, int square);
void pc_snap45(int32_t ax, int32_t ay, int32_t *bx, int32_t *by);

/* BMP, 24 bits, bottom-up: the header (54 bytes), a row (w * 3 padded to 4: its length) */
uint32_t pc_bmp_row_bytes(int32_t w);
void pc_bmp_header(uint8_t *h, int32_t w, int32_t hgt);
uint32_t pc_bmp_row(const uint16_t *src, int32_t w, uint8_t *dst);

/* the view: n screen pixels from canvas pixel x of row src at zoom z (1, 2, 4); grid: every z-th darker (z >= 4);
 * a grid row: all darker */
void pc_zoom_row(const uint16_t *src, int32_t n, int32_t z, int grid, int grid_row, uint16_t *out);
uint16_t pc_dark(uint16_t c);            /* 7/8 */
uint16_t pc_565(uint32_t argb);
uint32_t pc_argb(uint16_t c);            /* the high bits widened */

/* a new size: the old picture at the top left, the rest bg; the new rows in dst (nw x nh) */
void pc_resize(const struct pc_canvas *cv, uint16_t *dst, int32_t nw, int32_t nh, uint16_t bg);

/* the cursors, ARGB4444 32 x 32 (hot spot 16, 16): a cross; a ring d across (2..30) */
void pc_cursor_cross(uint16_t *px);
void pc_cursor_ring(uint16_t *px, int32_t d);
#endif
