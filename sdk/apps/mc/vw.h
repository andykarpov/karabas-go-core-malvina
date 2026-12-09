/* Malvina Commander (О9.6): the viewer of F3 (sketch o9-mc.png A8), no calls of the OS (tests/o9mc/vwhost.c runs it
 * on the host). The file is read by the caller's read() in pieces through a cache (VW_CACHE): a file of any size,
 * only what is shown is read. Text: UTF-8 / CP1251 / CP866 (F8), lines wrapped at the screen's width or cut (F2,
 * then Left / Right), tabs every 8; hex (F4): 16 bytes a row. A line longer than VW_LMAX bytes is cut there.
 * The view: the rows of the screen from the offset top; line: top's line (from 1; -1 not known). */
#ifndef VW_H
#define VW_H
#include <stdint.h>
#include "scr.h"

#define VW_CACHE 8192
#define VW_LMAX 4096
#define VW_COUNT_MAX (1024 * 1024)      /* the lines counted at the start up to this size */
enum { VW_UTF8, VW_CP1251, VW_CP866, VW_ENCS };

struct vw {
	int32_t (*read)(void *ctx, uint64_t off, void *buf, uint32_t n);   /* bytes read, < 0 an error */
	void *ctx;
	uint64_t size;
	uint64_t top;                   /* the first row's offset */
	int64_t line;                   /* its line, from 1 (-1: not known) */
	int64_t lines;                  /* the file's lines (-1: not counted) */
	int64_t nl;                     /* its "\n" (-1: not counted) */
	int wrap, hex, enc;
	int32_t left;                   /* columns scrolled, the lines cut */
	int w, h;                       /* the text's columns and rows */
	uint64_t hit, hitn;             /* the found text: highlighted */
	int err;                        /* a read failed (the text ends there) */
	uint64_t coff;                  /* the cache: its offset, bytes */
	uint32_t cn;
	uint32_t reads;                 /* read() calls (the cost) */
	uint8_t cache[VW_CACHE];
};

void vw_open(struct vw *v, uint64_t size, int32_t (*read)(void *, uint64_t, void *, uint32_t), void *ctx, int w, int h);
void vw_size(struct vw *v, int w, int h);
int vw_key(struct vw *v, uint32_t k);   /* moves (keys.h), F2 wrap, F4 hex, F8 the encoding; 1 taken */
int vw_find(struct vw *v, const char *utf8, int fold);   /* from after the last found (or the top) on; 1 found */
void vw_goto_line(struct vw *v, int64_t line);
uint64_t vw_bottom(struct vw *v);       /* the offset after the last row shown */
const char *vw_enc_name(int enc);
void vw_draw(struct scr *s, struct vw *v, int y0, int fg, int bg, int hfg, int hbg, int cfg);   /* rows y0.. */
#endif
