/* Malvina OS gfx: gfx 26 mv_image_save - a surface into a PNG file (Б1.4; the slot was a stub since OS-API 65).
 * RGB565: 8-bit RGB (colour type 2), each field widened by its high bits (0x1F -> 0xFF); ARGB4444: 8-bit RGBA (type 6),
 * each nibble doubled. Rows without a filter (0), compressed by deflate.c with the distances of a pixel and of a row;
 * IDAT chunks of up to 8 KB. Rows read by mv_get, so any surface the caller may read. A failed save removes the file. */
#include <string.h>
#include "exec.h"
#include "gfx.h"
#include "dos.h"
#include "../kernel/kernel.h"
#include "deflate.h"

#define IDAT_MAX 8192u

static uint32_t crc_t[256];
static uint8_t w5[32], w6[64];          /* a 5- / 6-bit field widened to 8 bits */
static volatile int crc_ready;

static void crc_init(void)
{
	if (crc_ready) return;
	for (uint32_t n = 0; n < 256; n++) {
		uint32_t c = n;
		for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
		crc_t[n] = c;
	}
	for (uint32_t n = 0; n < 64; n++) { w6[n] = (uint8_t)(n << 2 | n >> 4); if (n < 32) w5[n] = (uint8_t)(n << 3 | n >> 2); }
	crc_ready = 1;
}
static uint32_t crc(uint32_t c, const uint8_t *p, uint32_t n)
{
	while (n--) c = crc_t[(c ^ *p++) & 0xFF] ^ (c >> 8);
	return c;
}
static void be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

struct pw {
	int32_t fd;
	uint32_t n;                     /* bytes in data */
	uint8_t data[8 + IDAT_MAX + 4];  /* length, "IDAT", the bytes, the CRC */
};

static int32_t wr(int32_t fd, const void *p, uint32_t n) { return mv_write(fd, p, n) == (int32_t)n ? 0 : MV_EIO; }

static int32_t chunk(int32_t fd, const char *type, uint8_t *buf, uint32_t n)   /* buf: 8 free bytes, n data, 4 free */
{
	be32(buf, n);
	memcpy(buf + 4, type, 4);
	be32(buf + 8 + n, ~crc(0xFFFFFFFFu, buf + 4, n + 4));
	return wr(fd, buf, n + 12);
}
static int32_t idat_flush(struct pw *w)
{
	if (!w->n) return 0;
	int32_t e = chunk(w->fd, "IDAT", w->data, w->n);
	w->n = 0;
	return e;
}
static int32_t idat_out(void *arg, const uint8_t *p, uint32_t n)
{
	struct pw *w = arg;
	while (n) {
		uint32_t k = IDAT_MAX - w->n;
		if (k > n) k = n;
		memcpy(w->data + 8 + w->n, p, k);
		w->n += k; p += k; n -= k;
		if (w->n == IDAT_MAX) { int32_t e = idat_flush(w); if (e) return e; }
	}
	return 0;
}

mv_err_t mv_image_save(mv_surface_t *s, const char *path)
{
	struct mv_surface_info si = { sizeof si, 0, 0, 0, 0, 0 };
	if (!s || !path || mv_surface_info(s, &si) || !si.w || !si.h) return MV_EINVAL;
	if (si.format != MV_FMT_RGB565 && si.format != MV_FMT_ARGB4444) return MV_EINVAL;
	int alpha = si.format == MV_FMT_ARGB4444;
	uint32_t bpp = alpha ? 4 : 3, rowb = si.w * bpp + 1;
	crc_init();
	struct pw *w = mv_alloc(sizeof *w, 0);
	struct dfl *z = mv_alloc(sizeof *z, 0);
	uint8_t *buf = mv_alloc(DFL_BUF, 0), *row = mv_alloc(rowb, 0);
	uint16_t *head = mv_alloc(DFL_HASH * 2, 0), *px = mv_alloc(si.w * 2, 0);
	int32_t e = MV_ENOMEM;
	if (!w || !z || !buf || !row || !head || !px) goto out;
	w->n = 0;
	w->fd = mv_open(path, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (w->fd < 0) { e = w->fd; goto out; }
	static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
	uint8_t ih[8 + 13 + 4];
	be32(ih + 8, si.w); be32(ih + 12, si.h);
	ih[16] = 8; ih[17] = alpha ? 6 : 2; ih[18] = ih[19] = ih[20] = 0;
	if ((e = wr(w->fd, sig, 8)) || (e = chunk(w->fd, "IHDR", ih, 13))) goto close;
	z->out = idat_out; z->arg = w; z->buf = buf; z->head = head;
	z->d1 = bpp; z->d2 = rowb;
	if ((e = dfl_start(z))) goto close;
	for (uint32_t y = 0; y < si.h; y++) {
		mv_rect_t r = { 0, (int16_t)y, (int16_t)si.w, 1 };
		if ((e = mv_get(s, &r, px, si.w * 2))) goto close;
		uint8_t *o = row;
		*o++ = 0;
		for (uint32_t x = 0; x < si.w; x++) {
			uint32_t c = px[x];
			if (alpha) {
				uint32_t a = c >> 12, rr = c >> 8 & 15, g = c >> 4 & 15, b = c & 15;
				*o++ = (uint8_t)(rr * 17); *o++ = (uint8_t)(g * 17); *o++ = (uint8_t)(b * 17); *o++ = (uint8_t)(a * 17);
			} else {
				*o++ = w5[c >> 11]; *o++ = w6[c >> 5 & 63]; *o++ = w5[c & 31];
			}
		}
		if ((e = dfl_write(z, row, rowb))) goto close;
	}
	if ((e = dfl_end(z)) || (e = idat_flush(w))) goto close;
	uint8_t ie[12];
	e = chunk(w->fd, "IEND", ie, 0);
close:
	if (mv_close(w->fd) && !e) e = MV_EIO;
	if (e) mv_unlink(path);
out:
	mv_free(px); mv_free(head); mv_free(row); mv_free(buf); mv_free(z); mv_free(w);
	return e;
}
