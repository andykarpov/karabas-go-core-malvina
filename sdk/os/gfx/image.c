/* Malvina OS gfx: images (О7.3, OS-API 65): gfx 25 mv_image_load, 27 mv_image_info, 28 mv_image_load_ex.
 * BMP (40-byte header and newer; 1/4/8 with a palette, 16 (555 / 565), 24, 32; no RLE), PNG (every colour type,
 * depths 1-16, tRNS; not interlaced; our inflate.c) and baseline JPEG (TJpgDec R0.03, sdk/third_party/tjpgd-R0.03).
 * The kind by the content. Decoded in the caller's task as a stream: rows (JPEG: rows of blocks) go to the sink,
 * which writes them into the surface (RGB565 / ARGB4444: the low bits dropped; alpha in RGB565 over white) or, when
 * the picture is reduced to fit, averages them first: a source pixel belongs to the result pixel whose rectangle
 * holds its centre, x -> (2x + 1) * ow / (2 * sw). The surface is made white at once; `band` is called after every
 * band of result rows (16; JPEG at its size: a row of blocks) and stops the load with a nonzero answer (MV_EINTR). */
#include <string.h>
#include "exec.h"
#include "gfx.h"
#include "dos.h"
#include "../kernel/kernel.h"
#include "inflate.h"
#include "tjpgd.h"

void __mv_surface_white(mv_surface_t *s);      /* gfx.c */

#define IMG_MAX 8192                    /* a side of the picture in the file */
#define OUT_MAX 2047                    /* a side of a surface */
#define BAND 16

/* ---------------------------------------------------------------- the file, buffered */
struct rd {
	int32_t fd;
	uint32_t pos, n;
	int err;                        /* MV_EIO once a read failed */
	uint8_t buf[2048];
};

static int32_t rd_get(struct rd *r, void *dst, uint32_t n)     /* up to n bytes; < n only at the end */
{
	uint8_t *d = dst;
	uint32_t got = 0;
	while (got < n) {
		if (r->pos == r->n) {
			if (n - got >= sizeof r->buf) {         /* big: straight */
				int32_t k = mv_read(r->fd, d + got, n - got);
				if (k < 0) { r->err = MV_EIO; return k; }
				got += (uint32_t)k;
				break;
			}
			int32_t k = mv_read(r->fd, r->buf, sizeof r->buf);
			if (k < 0) { r->err = MV_EIO; return k; }
			if (!k) break;
			r->pos = 0; r->n = (uint32_t)k;
		}
		uint32_t k = r->n - r->pos;
		if (k > n - got) k = n - got;
		memcpy(d + got, r->buf + r->pos, k);
		r->pos += k; got += k;
	}
	return (int32_t)got;
}
static int rd_all(struct rd *r, void *dst, uint32_t n) { return rd_get(r, dst, n) == (int32_t)n ? 0 : -1; }
static int rd_skip(struct rd *r, uint32_t n)
{
	uint32_t k = r->n - r->pos;
	if (n <= k) { r->pos += n; return 0; }
	n -= k; r->pos = r->n = 0;
	if (mv_seek(r->fd, (int64_t)n, MV_SEEK_CUR, 0) < 0) { r->err = MV_EIO; return -1; }
	return 0;
}
static int rd_to(struct rd *r, uint32_t off)    /* to a place in the file */
{
	r->pos = r->n = 0;
	if (mv_seek(r->fd, (int64_t)off, MV_SEEK_SET, 0) < 0) { r->err = MV_EIO; return -1; }
	return 0;
}
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint32_t le32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

/* ---------------------------------------------------------------- the headers */
struct hdr {
	struct mv_image_info i;
	int err;                        /* 0, or what a load answers (MV_ENOSYS with kind / w / h known) */
	/* BMP */
	uint32_t off, bpp, comp, rmask, gmask, bmask, amask, ncolors, palat;
	int topdown;
	/* PNG */
	uint8_t depth, ctype;
};

static int bmp_head(struct rd *r, struct hdr *h)
{
	uint8_t b[14 + 124];
	b[0] = 'B'; b[1] = 'M';                         /* read by head() */
	if (rd_all(r, b + 2, 16)) return MV_EINVAL;
	uint32_t hs = le32(b + 14);
	h->i.kind = MV_IMAGE_BMP;
	if (hs == 12) return MV_ENOSYS;                 /* OS/2's */
	if (hs < 40 || hs > 124 || rd_all(r, b + 18, hs - 4)) return MV_EINVAL;
	int32_t w = (int32_t)le32(b + 18), hh = (int32_t)le32(b + 22);
	h->off = le32(b + 10);
	h->bpp = le16(b + 28);
	h->comp = le32(b + 30);
	h->ncolors = le32(b + 46);
	h->topdown = hh < 0;
	if (hh < 0) hh = -hh;
	if (w <= 0 || hh <= 0 || le16(b + 26) != 1) return MV_EINVAL;
	h->i.w = (uint32_t)w; h->i.h = (uint32_t)hh; h->i.bits = h->bpp;
	h->palat = 14 + hs;
	if (h->comp == 3) {             /* BI_BITFIELDS: the masks in the header (52 and more) or after it */
		uint8_t m[16];
		if (hs >= 52) memcpy(m, b + 54, 16);
		else { if (rd_all(r, m, 12)) return MV_EINVAL; memset(m + 12, 0, 4); h->palat += 12; }
		h->rmask = le32(m); h->gmask = le32(m + 4); h->bmask = le32(m + 8); h->amask = hs >= 56 ? le32(m + 12) : 0;
	}
	switch (h->bpp) {
	case 1: case 4: case 8: case 24:
		if (h->comp != 0) return h->comp == 1 || h->comp == 2 ? MV_ENOSYS : MV_EINVAL;
		break;
	case 16:
		if (h->comp == 0) { h->rmask = 0x7C00; h->gmask = 0x03E0; h->bmask = 0x001F; }
		else if (h->comp != 3) return MV_ENOSYS;
		else if (h->bmask != 0x1F || !((h->rmask == 0x7C00 && h->gmask == 0x03E0) || (h->rmask == 0xF800 && h->gmask == 0x07E0))) return MV_ENOSYS;
		h->amask = 0;
		break;
	case 32:
		if (h->comp == 0) h->amask = 0;
		else if (h->comp != 3) return MV_ENOSYS;
		else if (h->rmask != 0xFF0000 || h->gmask != 0xFF00 || h->bmask != 0xFF || (h->amask && h->amask != 0xFF000000u)) return MV_ENOSYS;
		if (h->amask) h->i.flags |= MV_IMAGE_ALPHA;
		break;
	default:
		return MV_EINVAL;
	}
	if (h->i.w > IMG_MAX || h->i.h > IMG_MAX) return MV_ENOSYS;
	return 0;
}

static int png_head(struct rd *r, struct hdr *h)        /* after the signature: IHDR with its CRC */
{
	uint8_t b[25];
	if (rd_all(r, b, 25) || be32(b) != 13 || memcmp(b + 4, "IHDR", 4)) return MV_EINVAL;
	h->i.kind = MV_IMAGE_PNG;
	h->i.w = be32(b + 8); h->i.h = be32(b + 12);
	h->depth = b[16]; h->ctype = b[17];
	if (!h->i.w || !h->i.h || h->i.w > 0x7FFFFFFF || h->i.h > 0x7FFFFFFF || b[18] || b[19] || b[20] > 1) return MV_EINVAL;
	int d = h->depth, ok;
	switch (h->ctype) {
	case 0: ok = d == 1 || d == 2 || d == 4 || d == 8 || d == 16; h->i.bits = (uint32_t)d; break;
	case 2: ok = d == 8 || d == 16; h->i.bits = (uint32_t)d * 3; break;
	case 3: ok = d == 1 || d == 2 || d == 4 || d == 8; h->i.bits = (uint32_t)d; break;
	case 4: ok = d == 8 || d == 16; h->i.bits = (uint32_t)d * 2; h->i.flags |= MV_IMAGE_ALPHA; break;
	case 6: ok = d == 8 || d == 16; h->i.bits = (uint32_t)d * 4; h->i.flags |= MV_IMAGE_ALPHA; break;
	default: ok = 0;
	}
	if (!ok) return MV_EINVAL;
	if (b[20] || h->i.w > IMG_MAX || h->i.h > IMG_MAX) return MV_ENOSYS;   /* Adam7 */
	return 0;
}

static int jpeg_head(struct rd *r, struct hdr *h)       /* after FF D8: the markers up to SOFn */
{
	h->i.kind = MV_IMAGE_JPEG;
	for (;;) {
		uint8_t m[4];
		if (rd_all(r, m, 2)) return MV_EINVAL;
		while (m[0] == 0xFF && m[1] == 0xFF) { m[1] = 0; if (rd_all(r, m + 1, 1)) return MV_EINVAL; }   /* fill bytes */
		if (m[0] != 0xFF) return MV_EINVAL;
		uint8_t c = m[1];
		if (c == 0xD8 || (c >= 0xD0 && c <= 0xD7) || c == 0x01) continue;
		if (c == 0xD9 || c == 0xDA) return MV_EINVAL;   /* no frame before the scan */
		if (rd_all(r, m + 2, 2)) return MV_EINVAL;
		uint32_t len = (uint32_t)m[2] << 8 | m[3];
		if (len < 2) return MV_EINVAL;
		if (c >= 0xC0 && c <= 0xCF && c != 0xC4 && c != 0xC8 && c != 0xCC) {
			uint8_t f[6];
			if (len < 8 || rd_all(r, f, 6)) return MV_EINVAL;
			h->i.h = (uint32_t)f[1] << 8 | f[2]; h->i.w = (uint32_t)f[3] << 8 | f[4];
			h->i.bits = (uint32_t)f[0] * f[5];
			if (!h->i.w || !h->i.h) return MV_EINVAL;
			if (c != 0xC0 || f[0] != 8 || (f[5] != 1 && f[5] != 3)) return MV_ENOSYS;   /* progressive, arithmetic, 12 bit, CMYK */
			if (h->i.w > IMG_MAX || h->i.h > IMG_MAX) return MV_ENOSYS;
			return 0;
		}
		if (rd_skip(r, len - 2)) return MV_EIO;
	}
}

static int head(struct rd *r, struct hdr *h)    /* the kind and the header; the file then at the header's end */
{
	uint8_t s[8];
	memset(h, 0, sizeof *h);
	h->i.size = sizeof h->i;
	int32_t n = rd_get(r, s, 2);
	if (n < 0) return MV_EIO;
	if (n == 2 && s[0] == 'B' && s[1] == 'M') return bmp_head(r, h);
	if (n == 2 && s[0] == 0xFF && s[1] == 0xD8) return jpeg_head(r, h);
	if (n == 2 && s[0] == 0x89 && rd_all(r, s + 2, 6) == 0 && !memcmp(s, "\x89PNG\r\n\x1a\n", 8)) return png_head(r, h);
	return r->err ? MV_EIO : MV_EINVAL;
}

mv_err_t mv_image_info(const char *path, struct mv_image_info *info)
{
	if (!path || !info) return MV_EINVAL;
	struct rd *r = mv_alloc(sizeof *r, MV_MEM_CLEAR);
	if (!r) return MV_ENOMEM;
	r->fd = mv_open(path, MV_O_RDONLY, 0);
	if (r->fd < 0) { int32_t e = r->fd; mv_free(r); return e; }
	struct hdr h;
	int e = head(r, &h);
	if (r->err) e = MV_EIO;
	if (!e && h.i.kind == MV_IMAGE_PNG) {           /* alpha by tRNS: the chunks before IDAT */
		uint8_t c[8];
		while (!rd_all(r, c, 8) && memcmp(c + 4, "IDAT", 4)) {
			if (!memcmp(c + 4, "tRNS", 4)) { h.i.flags |= MV_IMAGE_ALPHA; break; }
			if (rd_skip(r, be32(c) + 4)) break;
		}
	}
	mv_close(r->fd);
	mv_free(r);
	if (!e || e == MV_ENOSYS) { uint32_t sz = info->size; *info = h.i; info->size = sz; }
	return e;
}

/* ---------------------------------------------------------------- the sink: rows to the surface */
enum { SRC_RGB = 3, SRC_RGBA = 4 };

struct sink {
	mv_surface_t *s;
	uint32_t fmt, sw, sh, ow, oh;
	int reduce;
	uint16_t *orow;                 /* a result row */
	uint16_t *xmap;                 /* reduce: source x -> result x */
	uint32_t *acc;                  /* reduce: sums R G B A per result x */
	uint16_t *xcnt;                 /* reduce: source pixels per result x */
	uint8_t *xsh;                   /* reduce: log2 of xcnt[x], 255: not a power of 2 */
	uint8_t *avg;                   /* reduce: the averages of a row, RGBA */
	int32_t cur_oy, rows;
	int32_t by0, by1, bn;           /* the band so far */
	int32_t (*band)(void *arg, mv_surface_t *s, uint32_t y0, uint32_t y1);
	void *arg;
	int stop;                       /* the caller said stop */
};

static uint16_t blend255(uint32_t c, uint32_t a)        /* c over white by a, rounded */
{
	return (uint16_t)((c * a + 255u * (255u - a) + 127u) / 255u);
}

static uint16_t t_r[256], t_g[256], t_b[256];  /* RGB565's fields by an 8-bit channel (shifts are slow on the 68000) */
static void tables(void)
{
	if (t_r[255]) return;
	for (int i = 0; i < 256; i++) { t_g[i] = (uint16_t)((i & 0xFC) << 3); t_b[i] = (uint16_t)(i >> 3); }
	for (int i = 0; i < 256; i++) t_r[i] = (uint16_t)((i & 0xF8) << 8);   /* last: t_r[255] says all are made */
}

static void convert(struct sink *k, const uint8_t *p, int src, uint32_t n, uint16_t *o)
{
	if (k->fmt == MV_FMT_RGB565) {
		if (src == SRC_RGB) {
			const uint16_t *tr = t_r, *tg = t_g, *tb = t_b;
			while (n--) { *o++ = tr[p[0]] | tg[p[1]] | tb[p[2]]; p += 3; }
		}
		else
			while (n--) {
				uint32_t a = p[3], r = p[0], g = p[1], b = p[2];
				if (a != 255) { r = blend255(r, a); g = blend255(g, a); b = blend255(b, a); }
				*o++ = (uint16_t)((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3);
				p += 4;
			}
	} else {
		if (src == SRC_RGB)
			while (n--) { *o++ = (uint16_t)(0xF000 | (p[0] >> 4) << 8 | (p[1] >> 4) << 4 | p[2] >> 4); p += 3; }
		else
			while (n--) { *o++ = (uint16_t)((p[3] >> 4) << 12 | (p[0] >> 4) << 8 | (p[1] >> 4) << 4 | p[2] >> 4); p += 4; }
	}
}

static void band_flush(struct sink *k)
{
	if (!k->bn) return;
	if (k->band && !k->stop && k->band(k->arg, k->s, (uint32_t)k->by0, (uint32_t)k->by1 + 1)) k->stop = 1;
	k->bn = 0;
}
static void band_add(struct sink *k, int32_t y)
{
	if (!k->bn) k->by0 = k->by1 = y;
	if (y < k->by0) k->by0 = y;
	if (y > k->by1) k->by1 = y;
	if (++k->bn == BAND) band_flush(k);
}

static void out_row(struct sink *k, int32_t y)
{
	mv_put(k->s, 0, y, k->orow, k->ow, 1, k->ow * 2, k->fmt);
	band_add(k, y);
}

static uint8_t lg2(uint32_t c)                  /* c a power of 2: its log2; else 255 */
{
	if (!c || (c & (c - 1))) return 255;
	uint8_t k = 0;
	while (c > 1) { c >>= 1; k++; }
	return k;
}
static inline uint32_t div16(uint32_t n, uint32_t d)    /* n / d: d < 65536, the quotient < 65536 */
{
#ifdef __mc68000__
	__asm__("divu.w %1,%0" : "+d"(n) : "d"(d));     /* gcc calls __udivsi3 */
	return n & 0xFFFF;
#else
	return n / d;
#endif
}
static void red_flush(struct sink *k)           /* the averages of the result row cur_oy (rounded: (sum + c / 2) / c) */
{
	if (k->cur_oy < 0) return;
	uint32_t *a = k->acc, rows = (uint32_t)k->rows;
	uint8_t *o = k->avg, rsh = lg2(rows);
	for (uint32_t x = 0; x < k->ow; x++, a += 4, o += 4) {
		uint32_t c = k->xcnt[x] * rows, h = c / 2;
		if ((k->xsh[x] | rsh) != 255) {        /* a power of 2 (1024 -> 800 at most 2 x 2): shifts */
			uint8_t n = (uint8_t)(k->xsh[x] + rsh);
			o[0] = (uint8_t)((a[0] + h) >> n); o[1] = (uint8_t)((a[1] + h) >> n);
			o[2] = (uint8_t)((a[2] + h) >> n); o[3] = (uint8_t)((a[3] + h) >> n);
		} else if (c < 65536) {         /* the quotient <= 255: the 68000's own division */
			o[0] = (uint8_t)div16(a[0] + h, c); o[1] = (uint8_t)div16(a[1] + h, c);
			o[2] = (uint8_t)div16(a[2] + h, c); o[3] = (uint8_t)div16(a[3] + h, c);
		} else {
			o[0] = (uint8_t)((a[0] + h) / c); o[1] = (uint8_t)((a[1] + h) / c);
			o[2] = (uint8_t)((a[2] + h) / c); o[3] = (uint8_t)((a[3] + h) / c);
		}
	}
	convert(k, k->avg, SRC_RGBA, k->ow, k->orow);
	out_row(k, k->cur_oy);
	memset(k->acc, 0, k->ow * 16);
	k->cur_oy = -1; k->rows = 0;
}

static void sink_row(struct sink *k, uint32_t y, const uint8_t *p, int src)
{
	if (k->stop) return;
	if (!k->reduce) { convert(k, p, src, k->ow, k->orow); out_row(k, (int32_t)y); return; }
	int32_t oy = (int32_t)(((2 * y + 1) * k->oh) / (2 * k->sh));
	if (oy != k->cur_oy) { red_flush(k); k->cur_oy = oy; }
	uint32_t *acc = k->acc;
	const uint16_t *xm = k->xmap;
	if (src == SRC_RGB)
		for (uint32_t x = 0; x < k->sw; x++, p += 3) { uint32_t *a = acc + xm[x] * 4; a[0] += p[0]; a[1] += p[1]; a[2] += p[2]; a[3] += 255; }
	else
		for (uint32_t x = 0; x < k->sw; x++, p += 4) { uint32_t *a = acc + xm[x] * 4; a[0] += p[0]; a[1] += p[1]; a[2] += p[2]; a[3] += p[3]; }
	k->rows++;
}

static void sink_end(struct sink *k)
{
	if (k->reduce && !k->stop) red_flush(k);
	band_flush(k);
}

static int sink_init(struct sink *k, uint32_t sw, uint32_t sh)  /* the source size (JPEG at 1/8: its size) */
{
	tables();
	k->sw = sw; k->sh = sh;
	k->reduce = sw != k->ow || sh != k->oh;
	k->cur_oy = -1;
	k->orow = mv_alloc(k->ow * 2, 0);
	if (!k->orow) return MV_ENOMEM;
	if (!k->reduce) return 0;
	k->xmap = mv_alloc(sw * 2, 0);
	k->acc = mv_alloc(k->ow * 16, MV_MEM_CLEAR);
	k->xcnt = mv_alloc(k->ow * 2, MV_MEM_CLEAR);
	k->avg = mv_alloc(k->ow * 4, 0);
	k->xsh = mv_alloc(k->ow, 0);
	if (!k->xmap || !k->acc || !k->xcnt || !k->avg || !k->xsh) return MV_ENOMEM;
	for (uint32_t x = 0; x < sw; x++) { k->xmap[x] = (uint16_t)(((2 * x + 1) * k->ow) / (2 * sw)); k->xcnt[k->xmap[x]]++; }
	for (uint32_t x = 0; x < k->ow; x++) k->xsh[x] = lg2(k->xcnt[x]);
	return 0;
}

static void sink_free(struct sink *k)
{
	if (k->orow) mv_free(k->orow);
	if (k->xmap) mv_free(k->xmap);
	if (k->acc) mv_free(k->acc);
	if (k->xcnt) mv_free(k->xcnt);
	if (k->avg) mv_free(k->avg);
	if (k->xsh) mv_free(k->xsh);
}

/* ---------------------------------------------------------------- BMP */
static int bmp_load(struct rd *r, struct hdr *h, struct sink *k)
{
	uint32_t w = h->i.w, hh = h->i.h, bpp = h->bpp;
	uint8_t pal[256 * 4];
	memset(pal, 0, sizeof pal);
	if (bpp <= 8) {
		uint32_t n = h->ncolors && h->ncolors < (1u << bpp) ? h->ncolors : 1u << bpp;
		if (rd_to(r, h->palat) || rd_all(r, pal, n * 4)) return r->err ? MV_EIO : MV_EINVAL;
	}
	uint32_t stride = ((w * bpp + 31) / 32) * 4;
	int e = sink_init(k, w, hh);
	if (e) return e;
	uint8_t *raw = mv_alloc(stride, 0), *row = mv_alloc(w * 4, 0);
	if (!raw || !row) { if (raw) mv_free(raw); if (row) mv_free(row); return MV_ENOMEM; }
	int src = h->amask ? SRC_RGBA : SRC_RGB;
	e = rd_to(r, h->off) ? MV_EIO : 0;
	for (uint32_t i = 0; !e && i < hh && !k->stop; i++) {
		if (rd_all(r, raw, stride)) { e = r->err ? MV_EIO : MV_EINVAL; break; }
		uint8_t *o = row, *p = raw;
		switch (bpp) {
		case 1: case 4: case 8:
			for (uint32_t x = 0; x < w; x++) {
				uint32_t v = bpp == 8 ? p[x] : bpp == 4 ? (p[x >> 1] >> (x & 1 ? 0 : 4)) & 15 : (p[x >> 3] >> (7 - (x & 7))) & 1;
				const uint8_t *c = pal + v * 4;
				*o++ = c[2]; *o++ = c[1]; *o++ = c[0];
			}
			break;
		case 16:
			for (uint32_t x = 0; x < w; x++, p += 2) {
				uint32_t v = le16(p), r5, g, b5 = v & 31;
				if (h->rmask == 0xF800) { r5 = v >> 11; g = (v >> 5) & 63; *o++ = (uint8_t)(r5 << 3 | r5 >> 2); *o++ = (uint8_t)(g << 2 | g >> 4); }
				else { r5 = v >> 10 & 31; g = (v >> 5) & 31; *o++ = (uint8_t)(r5 << 3 | r5 >> 2); *o++ = (uint8_t)(g << 3 | g >> 2); }
				*o++ = (uint8_t)(b5 << 3 | b5 >> 2);
			}
			break;
		case 24:
			for (uint32_t x = 0; x < w; x++, p += 3) { *o++ = p[2]; *o++ = p[1]; *o++ = p[0]; }
			break;
		case 32:
			if (src == SRC_RGBA) for (uint32_t x = 0; x < w; x++, p += 4) { *o++ = p[2]; *o++ = p[1]; *o++ = p[0]; *o++ = p[3]; }
			else for (uint32_t x = 0; x < w; x++, p += 4) { *o++ = p[2]; *o++ = p[1]; *o++ = p[0]; }
			break;
		}
		sink_row(k, h->topdown ? i : hh - 1 - i, row, src);
	}
	mv_free(raw); mv_free(row);
	return e;
}

/* ---------------------------------------------------------------- PNG */
struct png_in {                         /* the bytes of consecutive IDAT chunks */
	struct rd *r;
	uint32_t left;                  /* in the chunk */
	int done;
};

static int32_t png_feed(void *arg, uint8_t *buf, uint32_t n)
{
	struct png_in *q = arg;
	while (!q->left) {
		if (q->done) return 0;
		uint8_t c[12];
		if (rd_all(q->r, c, 12)) { q->done = 1; return q->r->err ? MV_EIO : 0; }   /* the CRC, the next header */
		if (memcmp(c + 8, "IDAT", 4)) { q->done = 1; return 0; }
		q->left = be32(c + 4);
	}
	if (n > q->left) n = q->left;
	int32_t k = rd_get(q->r, buf, n);
	if (k <= 0) { q->done = 1; return k < 0 ? MV_EIO : 0; }
	q->left -= (uint32_t)k;
	return k;
}

/* the filters, written for the 68000: pointers, 16-bit sums; Up four bytes at a time (x and u even: png_load) */
static int __attribute__((noinline)) unfilter(uint8_t *x, const uint8_t *u, uint32_t n, uint32_t bpp, int f)   /* own registers */
{
	uint8_t *e = x + n;
	const uint8_t *l;
	switch (f) {
	case 0: break;
	case 1:
		for (l = x, x += bpp; x < e; ) *x++ += *l++;
		break;
	case 2: {
		uint32_t *xl = (uint32_t *)x;
		const uint32_t *ul = (const uint32_t *)u;
		for (uint32_t k = n >> 2; k; k--) {     /* bytewise sums without the carries between bytes */
			uint32_t a = *xl, c = *ul++;
			*xl++ = ((a & 0x7F7F7F7Fu) + (c & 0x7F7F7F7Fu)) ^ ((a ^ c) & 0x80808080u);
		}
		x = (uint8_t *)xl; u = (const uint8_t *)ul;
		while (x < e) *x++ += *u++;
		break;
	}
	case 3:
		for (uint32_t i = 0; i < bpp && x < e; i++) *x++ += *u++ >> 1;
		for (l = x - bpp; x < e; ) *x++ += (uint8_t)((uint16_t)(*l++ + *u++) >> 1);
		break;
	case 4: {
		for (uint32_t i = 0; i < bpp && x < e; i++) *x++ += *u++;
		const uint8_t *ul = u - bpp;
		for (l = x - bpp; x < e; ) {
			int16_t a = *l++, b = *u++, c = *ul++;
			int16_t pa = b - c, pb = a - c, pc = pa + pb;
			if (pa < 0) pa = -pa;
			if (pb < 0) pb = -pb;
			if (pc < 0) pc = -pc;
			*x++ += (uint8_t)(pa <= pb && pa <= pc ? a : pb <= pc ? b : c);
		}
		break;
	}
	default: return -1;
	}
	return 0;
}

static int png_load(struct rd *r, struct hdr *h, struct sink *k)
{
	uint32_t w = h->i.w, hh = h->i.h, d = h->depth, ct = h->ctype;
	uint8_t pal[256 * 4], c[8];
	uint32_t npal = 0;
	int trns = 0;
	uint16_t key[3] = { 0, 0, 0 };
	for (int i = 0; i < 256; i++) { pal[i * 4] = pal[i * 4 + 1] = pal[i * 4 + 2] = 0; pal[i * 4 + 3] = 255; }
	for (;;) {                                      /* the chunks up to IDAT */
		if (rd_all(r, c, 8)) return r->err ? MV_EIO : MV_EINVAL;
		uint32_t len = be32(c);
		if (!memcmp(c + 4, "IDAT", 4)) break;
		if (!memcmp(c + 4, "IEND", 4)) return MV_EINVAL;
		if (!memcmp(c + 4, "PLTE", 4)) {
			if (len % 3 || len > 768 || !len) return MV_EINVAL;
			uint8_t p[768];
			if (rd_all(r, p, len)) return MV_EINVAL;
			npal = len / 3;
			for (uint32_t i = 0; i < npal; i++) { pal[i * 4] = p[i * 3]; pal[i * 4 + 1] = p[i * 3 + 1]; pal[i * 4 + 2] = p[i * 3 + 2]; }
			len = 0;
		} else if (!memcmp(c + 4, "tRNS", 4)) {
			uint8_t t[256];
			if (ct == 3) {
				if (len > 256 || rd_all(r, t, len)) return MV_EINVAL;
				for (uint32_t i = 0; i < len; i++) pal[i * 4 + 3] = t[i];
				trns = 1;
			} else if (ct == 0 && len == 2) {
				if (rd_all(r, t, 2)) return MV_EINVAL;
				key[0] = (uint16_t)(t[0] << 8 | t[1]); trns = 1;
			} else if (ct == 2 && len == 6) {
				if (rd_all(r, t, 6)) return MV_EINVAL;
				for (int i = 0; i < 3; i++) key[i] = (uint16_t)(t[2 * i] << 8 | t[2 * i + 1]);
				trns = 1;
			} else if (rd_skip(r, len)) return MV_EIO;
			len = 0;
		}
		if (len && rd_skip(r, len)) return MV_EIO;
		if (rd_skip(r, 4)) return MV_EIO;       /* CRC */
	}
	if (ct == 3 && !npal) return MV_EINVAL;
	uint32_t ch = ct == 0 || ct == 3 ? 1 : ct == 2 ? 3 : ct == 4 ? 2 : 4;
	uint32_t rowb = (w * ch * d + 7) / 8, bpp = ch * d / 8 ? ch * d / 8 : 1;
	int src = ct == 4 || ct == 6 || trns ? SRC_RGBA : SRC_RGB;
	int e = sink_init(k, w, hh);
	if (e) return e;
	struct png_in q = { r, be32(c), 0 };
	struct inf *z = mv_alloc(sizeof *z, 0);
	/* a row's filter byte at an odd place: the row after it even (Up by longs) */
	uint8_t *win = mv_alloc(INF_WIN, 0), *cur0 = mv_alloc(rowb + 4, 0), *prev0 = mv_alloc(rowb + 4, MV_MEM_CLEAR), *row = mv_alloc(w * 4, 0);
	uint8_t *cur = cur0, *prev = prev0;
	if (!z || !win || !cur0 || !prev0 || !row) { e = MV_ENOMEM; goto out; }
	z->in = png_feed; z->arg = &q; z->win = win;
	if ((e = inf_start(z)) != 0) goto out;
	for (uint32_t y = 0; y < hh && !k->stop; y++) {
		if ((e = inf_read(z, cur + 1, rowb + 1)) != 0) break;
		uint8_t *x = cur + 2;                   /* even (mv_alloc: 8-aligned) */
		if (unfilter(x, prev + 2, rowb, bpp, cur[1])) { e = MV_EINVAL; break; }
		const uint8_t *p = x;
		uint8_t *o = row;
		if (d == 8 && ct == 2 && !trns) o = (uint8_t *)p;       /* as it is */
		else if (d == 8 && ct == 6) o = (uint8_t *)p;
		else if (ct == 3 || (ct == 0 && d < 8)) {
			uint32_t sh = 8 - d, m = (1u << d) - 1, mul = ct == 0 ? 255 / m : 0;
			for (uint32_t x = 0; x < w; x++) {
				uint32_t bit = x * d, v = (p[bit >> 3] >> (sh - (bit & 7))) & m;
				if (ct == 3) { const uint8_t *cc = pal + v * 4; *o++ = cc[0]; *o++ = cc[1]; *o++ = cc[2]; if (src == SRC_RGBA) *o++ = cc[3]; }
				else { uint8_t g = (uint8_t)(v * mul); *o++ = g; *o++ = g; *o++ = g; if (src == SRC_RGBA) *o++ = trns && v == key[0] ? 0 : 255; }
			}
			o = row;
		} else {
			uint32_t st = d / 8;                    /* bytes a sample: 1 or 2, the high one first */
			for (uint32_t x = 0; x < w; x++) {
				const uint8_t *s = p + x * ch * st;
				if (ct == 0) {
					uint8_t g = s[0];
					*o++ = g; *o++ = g; *o++ = g;
					if (src == SRC_RGBA) { uint16_t v = st == 2 ? (uint16_t)(s[0] << 8 | s[1]) : s[0]; *o++ = trns && v == key[0] ? 0 : 255; }
				} else if (ct == 2) {
					*o++ = s[0]; *o++ = s[st]; *o++ = s[2 * st];
					if (src == SRC_RGBA) {
						int k3 = st == 2 ? (s[0] << 8 | s[1]) == key[0] && (s[2] << 8 | s[3]) == key[1] && (s[4] << 8 | s[5]) == key[2]
						                 : s[0] == key[0] && s[1] == key[1] && s[2] == key[2];
						*o++ = k3 ? 0 : 255;
					}
				} else if (ct == 4) { *o++ = s[0]; *o++ = s[0]; *o++ = s[0]; *o++ = s[st]; }
				else { *o++ = s[0]; *o++ = s[st]; *o++ = s[2 * st]; *o++ = s[3 * st]; }
			}
			o = row;
		}
		sink_row(k, y, o, src);
		uint8_t *t = cur; cur = prev; prev = t;
	}
out:
	if (z) mv_free(z);
	if (win) mv_free(win);
	if (cur0) mv_free(cur0);
	if (prev0) mv_free(prev0);
	if (row) mv_free(row);
	return e;
}

/* ---------------------------------------------------------------- JPEG (TJpgDec) */
struct jctx {
	struct rd *r;
	struct sink *k;
	uint32_t w;                     /* the decoded width (at 1/8: w >> 3) */
	uint8_t *strip;                 /* reduce: a row of blocks, RGB */
	uint16_t blk[16 * 16];
};

static size_t j_in(JDEC *jd, uint8_t *buf, size_t n)
{
	struct jctx *j = jd->device;
	if (!buf) return rd_skip(j->r, (uint32_t)n) ? 0 : n;
	int32_t k = rd_get(j->r, buf, (uint32_t)n);
	return k < 0 ? 0 : (size_t)k;
}

static int j_out(JDEC *jd, void *bitmap, JRECT *rc)
{
	struct jctx *j = jd->device;
	struct sink *k = j->k;
	uint32_t rw = (uint32_t)(rc->right - rc->left + 1), rh = (uint32_t)(rc->bottom - rc->top + 1);
	const uint8_t *p = bitmap;
	if (!k->reduce) {
		const void *px = p;
		if (!jd->k565) { convert(k, p, SRC_RGB, rw * rh, j->blk); px = j->blk; }    /* k565: RGB565 already */
		mv_put(k->s, rc->left, rc->top, px, rw, rh, rw * 2, k->fmt);
		if ((uint32_t)rc->right + 1 == j->w && k->band && k->band(k->arg, k->s, rc->top, (uint32_t)rc->bottom + 1)) { k->stop = 1; return 0; }
		return 1;
	}
	for (uint32_t y = 0; y < rh; y++) memcpy(j->strip + (y * j->w + rc->left) * 3, p + y * rw * 3, rw * 3);
	if ((uint32_t)rc->right + 1 == j->w) {
		for (uint32_t y = 0; y < rh; y++) sink_row(k, (uint32_t)rc->top + y, j->strip + y * j->w * 3, SRC_RGB);
		if (k->stop) return 0;
	}
	return 1;
}

static int jpeg_load(struct rd *r, struct hdr *h, struct sink *k)
{
	struct jctx *j = mv_alloc(sizeof *j, MV_MEM_CLEAR);
	void *pool = mv_alloc(24576, 0);
	JDEC jd;
	int e = 0;
	if (!j || !pool) { e = MV_ENOMEM; goto out; }
	j->r = r; j->k = k;
	if (rd_to(r, 0)) { e = MV_EIO; goto out; }
	JRESULT rc = jd_prepare(&jd, j_in, pool, 24576, j);
	if (rc == JDR_OK) {
		int sc = h->i.w >= 8 * k->ow && h->i.h >= 8 * k->oh ? 3 : 0;
		uint32_t sw = h->i.w >> sc, sh = h->i.h >> sc;
		j->w = sw;
		if ((e = sink_init(k, sw, sh)) != 0) goto out;
		if (k->reduce && !(j->strip = mv_alloc(sw * 16 * 3, 0))) { e = MV_ENOMEM; goto out; }
		jd.k565 = !sc && !k->reduce && k->fmt == MV_FMT_RGB565;  /* TJpgDec's RGB565 (karabas): the same truncation as convert */
		rc = jd_decomp(&jd, j_out, (uint8_t)sc);
	}
	switch (rc) {
	case JDR_OK: e = 0; break;
	case JDR_INTR: e = k->stop ? 0 : MV_EINVAL; break;
	case JDR_INP: e = r->err ? MV_EIO : MV_EINVAL; break;
	case JDR_MEM1: case JDR_MEM2: e = MV_ENOMEM; break;
	case JDR_FMT2: case JDR_FMT3: e = MV_ENOSYS; break;
	default: e = MV_EINVAL;
	}
out:
	if (j && j->strip) mv_free(j->strip);
	if (j) mv_free(j);
	if (pool) mv_free(pool);
	return e;
}

/* ---------------------------------------------------------------- the slots */
mv_surface_t *mv_image_load_ex(const struct mv_image_load *how)
{
	int e = MV_EINVAL;
	struct rd *r = 0;
	struct sink k;
	memset(&k, 0, sizeof k);
	if (!how || how->size < sizeof *how || !how->path || (how->format != MV_FMT_RGB565 && how->format != MV_FMT_ARGB4444)) goto fail;
	uint32_t mw = how->max_w && how->max_w < OUT_MAX ? how->max_w : OUT_MAX, mh = how->max_h && how->max_h < OUT_MAX ? how->max_h : OUT_MAX;
	e = MV_ENOMEM;
	if (!(r = mv_alloc(sizeof *r, MV_MEM_CLEAR))) goto fail;
	r->fd = mv_open(how->path, MV_O_RDONLY, 0);
	if (r->fd < 0) { e = r->fd; mv_free(r); r = 0; goto fail; }
	struct hdr h;
	if ((e = head(r, &h)) != 0) goto fail;
	uint32_t w = h.i.w, hh = h.i.h;
	if (w <= mw && hh <= mh) { k.ow = w; k.oh = hh; }
	else if (w * mh >= hh * mw) { k.ow = mw; k.oh = (hh * mw + w / 2) / w; }
	else { k.oh = mh; k.ow = (w * mh + hh / 2) / hh; }
	if (!k.ow) k.ow = 1;
	if (!k.oh) k.oh = 1;
	k.fmt = how->format;
	k.band = how->band; k.arg = how->arg;
	e = MV_ENOMEM;
	if (!(k.s = mv_surface_new(k.ow, k.oh, k.fmt, 0))) goto fail;
	__mv_surface_white(k.s);
	e = h.i.kind == MV_IMAGE_BMP ? bmp_load(r, &h, &k) : h.i.kind == MV_IMAGE_PNG ? png_load(r, &h, &k) : jpeg_load(r, &h, &k);
	if (!e) sink_end(&k);
	if (!e && k.stop) e = MV_EINTR;
	if (e) goto fail;
	sink_free(&k);
	mv_close(r->fd);
	mv_free(r);
	return k.s;
fail:
	sink_free(&k);
	if (k.s) mv_surface_free(k.s);
	if (r) { mv_close(r->fd); mv_free(r); }
	K_PUB->cur->errno_ = -e;
	return 0;
}

mv_surface_t *mv_image_load(const char *path, uint32_t format)
{
	struct mv_image_load how = { sizeof how, path, format, 0, 0, 0, 0 };
	return mv_image_load_ex(&how);
}
