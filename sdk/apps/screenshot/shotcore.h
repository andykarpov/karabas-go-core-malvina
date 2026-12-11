/* Malvina OS: «Снимок экрана» (Б1.7) - its core, no OS calls (built on the PC too: tests/b1shot). */
#ifndef SHOTCORE_H
#define SHOTCORE_H
#include <stdint.h>

enum { SC_SCREEN, SC_WINDOW, SC_AREA };          /* what is taken */
enum { SC_PNG, SC_BMP };
#define SC_DELAYS 5
extern const uint8_t sc_delays[SC_DELAYS];      /* seconds: 0 1 3 5 10 */

struct sc_rect { int32_t x, y, w, h; };

/* ---- what to do: argv[1] / MV_EV_OPEN's text from wm's PrtSc keys */
struct sc_req { int what; int has_rect; struct sc_rect r; };
int sc_parse_arg(const char *s, struct sc_req *q);      /* 1: "screen", "area", "window x y w h"; 0: not ours */

/* ---- the file */
void sc_civil(int64_t s, int32_t t[6]);         /* seconds since 1970 (local) -> year, month, day, hour, minute, second */
int sc_name(char *out, uint32_t size, const char *word, const int32_t t[6], int n, int fmt);
                                                /* "<word> 2026-12-11 15-20-04.png", n > 1: " (n)" before the dot; its length, < 0 too long */
const char *sc_ext(int fmt);
uint32_t sc_bmp_size(int32_t w, int32_t h);     /* the file's bytes: 24 bits, rows padded to 4 */
void sc_bmp_head(uint8_t out[54], int32_t w, int32_t h);   /* BITMAPFILEHEADER + BITMAPINFOHEADER, rows from the bottom */
uint32_t sc_bmp_row(const uint16_t *rgb565, int32_t w, uint8_t *out);   /* a row as BGR, padded; its bytes */

/* ---- an area on the frozen screen */
struct sc_rect sc_norm(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t sw, int32_t sh);   /* corners -> a rect inside the screen */
int sc_clip(struct sc_rect *r, int32_t sw, int32_t sh);   /* r inside the screen; 0: nothing left */
enum { SC_H_NONE, SC_H_NW, SC_H_N, SC_H_NE, SC_H_E, SC_H_SE, SC_H_S, SC_H_SW, SC_H_W, SC_H_IN };
int sc_hit(const struct sc_rect *r, int32_t x, int32_t y);   /* a handle (7 x 7 at the corners, the middles), SC_H_IN inside */
struct sc_rect sc_drag(const struct sc_rect *r, int h, int32_t dx, int32_t dy, int32_t sw, int32_t sh);
                                                /* r with handle h moved by dx, dy (SC_H_IN: all moved, kept on the screen); at least 1 x 1 */

/* ---- the picture taken, reduced to fit */
void sc_fit(int32_t w, int32_t h, int32_t mw, int32_t mh, int32_t *ow, int32_t *oh);   /* never enlarged; at least 1 */
void sc_shrink_cols(int32_t sw, int32_t dw, uint16_t *x0);   /* x0[0..dw]: each box's first column (x0[dw] = sw) */
void sc_shrink_row(const uint16_t *const *rows, int nrows, const uint16_t *x0, uint16_t *out, int32_t dw);
                                                /* the mean of nrows source rows and of each box of columns (x0: sc_shrink_cols) */

/* ---- the settings: /disk/System/Settings/screenshot.cfg */
struct sc_cfg { int what, delay, pointer, format; char folder[200]; };   /* delay: an index in sc_delays */
void sc_cfg_default(struct sc_cfg *c);
void sc_cfg_read(struct sc_cfg *c, const char *text);
int sc_cfg_write(const struct sc_cfg *c, char *out, uint32_t size);
#endif
