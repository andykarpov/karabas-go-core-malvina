/* Malvina OS: «Норка» (Burrow, О59.3), the part built on the PC too (tests/o59tiles): the answer of the gateway's /p, a page as a
 * picture in tiles (tools/gate/tiles.py has the format). What came from the net is checked here. No OS calls. */
#ifndef TILECORE_H
#define TILECORE_H
#include <stdint.h>

#define TC_T 128                        /* a tile's side */
#define TC_SLOTS 400                    /* the tiles kept, tiles.py's SLOTS */
#define TC_COLS 8
#define TC_ROWS 236                     /* a page of 30000 pixels and one */
#define TC_RAW (8 + 512 + TC_T * TC_T)  /* the longest record unpacked */
enum { TC_PRESS = 1, TC_TEXT, TC_PASS, TC_LIST };
struct tc_place { uint32_t y; uint16_t x, w, h, kind; };
struct tc_info {
	uint32_t sid, h, y;
	uint16_t seq, flags, w, row, rows, cols, no;
	const uint8_t *map, *title, *url, *places;
	uint16_t ntitle, nurl;
};
enum { TC_FORGET = 1, TC_NEW = 2, TC_AT = 4 };  /* flags; AT: the page scrolled itself, to y */
/* a record at b (n bytes came): its length with the head, 0: not whole yet, 4 with *zn = 0: the end, -1: wrong */
int32_t tc_record(const uint8_t *b, uint32_t n, uint32_t *zn, uint32_t *raw);
int tc_info(const uint8_t *b, uint32_t n, struct tc_info *i);           /* 0, -1 */
int tc_slot(const struct tc_info *i, int k);                            /* the tile k of the rows told: its slot + 1; 0 wrong */
void tc_place(const struct tc_info *i, int k, struct tc_place *p);
int tc_tile(const uint8_t *b, uint32_t n, int *slot, int *w, int *h, uint16_t *px);     /* px: TC_T * TC_T; its rows are w long. 0, -1 */
/* the places of the rows told into the page's sorted list p[*n]: the old ones there go. sel: a place's number, -1; its new one */
int tc_merge(struct tc_place *p, int *n, int max, const struct tc_info *i, int sel);
#endif
