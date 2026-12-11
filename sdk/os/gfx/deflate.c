/* Malvina OS gfx: deflate for PNG saving (Б1.4, mv_image_save). One final block of the fixed codes (RFC 1951 3.2.6):
 * no tables in the stream, nothing to count first. At each place the longest of three matches is taken, if 3 or
 * more: at the caller's distances d1 (a pixel back) and d2 (a row back), and at the last place of the same 3 bytes
 * (a hash of 4096). Places inside a match are not hashed (a long run of one colour costs one step per 258 bytes).
 * The input goes into a window of 64 KB; when it is full, the last 32 KB of history move to its start. */
#include <string.h>
#include "deflate.h"

static const uint16_t len_base[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99,
	115, 131, 163, 195, 227, 258 };
static const uint8_t len_extra[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const uint16_t dist_base[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025,
	1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const uint8_t dist_extra[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12,
	12, 13, 13 };
#define MAXD 32768u
#define LIMIT (DFL_BUF - 1u)            /* places + 1 fit in 16 bits */

static unsigned rev(unsigned v, int n)
{
	unsigned r = 0;
	while (n--) { r = r << 1 | (v & 1); v >>= 1; }
	return r;
}

static void flush(struct dfl *z)
{
	if (z->on && !z->err) z->err = z->out(z->arg, z->obuf, z->on);
	z->on = 0;
}
static void byte(struct dfl *z, unsigned b)
{
	z->obuf[z->on++] = (uint8_t)b;
	if (z->on == sizeof z->obuf) flush(z);
}
static void put(struct dfl *z, uint32_t v, int n)       /* n <= 24, LSB first */
{
	z->bits |= v << z->nb;
	z->nb += n;
	while (z->nb >= 8) { byte(z, z->bits & 0xFF); z->bits >>= 8; z->nb -= 8; }
}

int32_t dfl_start(struct dfl *z)
{
	z->pos = z->end = 0;
	z->bits = 0; z->nb = 0;
	z->s1 = 1; z->s2 = 0;
	z->err = 0; z->on = 0;
	memset(z->head, 0, DFL_HASH * sizeof z->head[0]);
	for (int s = 0; s < 288; s++) {
		unsigned c; int n;
		if (s < 144) { c = 0x30 + s; n = 8; }
		else if (s < 256) { c = 0x190 + s - 144; n = 9; }
		else if (s < 280) { c = s - 256; n = 7; }
		else { c = 0xC0 + s - 280; n = 8; }
		z->lcode[s] = (uint16_t)rev(c, n);
		z->llen[s] = (uint8_t)n;
	}
	for (int c = 0; c < 29; c++)
		for (unsigned l = len_base[c]; l < len_base[c] + (1u << len_extra[c]) && l <= 258; l++) z->lsym[l] = (uint8_t)c;
	z->lsym[258] = 28;
	for (int c = 0; c < 30; c++) {
		unsigned b = dist_base[c], e = b + (1u << dist_extra[c]);
		if (c < 16) for (unsigned d = b; d < e; d++) z->dlo[d] = (uint8_t)c;
		else for (unsigned d = b; d < e; d += 128) z->dhi[(d - 1) >> 7] = (uint8_t)c;
	}
	byte(z, 0x78); byte(z, 0x01);           /* deflate, 32 KB window; the check bits: 0x7801 % 31 == 0 */
	put(z, 1, 1);                           /* the last block */
	put(z, 1, 2);                           /* fixed codes */
	return z->err;
}

static uint32_t match(const uint8_t *a, uint32_t d, uint32_t max)    /* its first 3 bytes already equal */
{
	const uint8_t *b = a - d;
	uint32_t n = 3;
	while (n + 8 <= max && a[n] == b[n] && a[n + 1] == b[n + 1] && a[n + 2] == b[n + 2] && a[n + 3] == b[n + 3]
	       && a[n + 4] == b[n + 4] && a[n + 5] == b[n + 5] && a[n + 6] == b[n + 6] && a[n + 7] == b[n + 7]) n += 8;
	while (n < max && a[n] == b[n]) n++;
	return n;
}
#define TRY(d_) do { uint32_t d = (d_); \
	if (d && d <= p && d <= MAXD && best < max) { const uint8_t *a = buf + p, *b = a - d; \
		if (a[0] == b[0] && a[1] == b[1] && a[2] == b[2]) { uint32_t n = match(a, d, max); if (n > best) { best = n; bd = d; } } } } while (0)

static void code(struct dfl *z, uint32_t from, uint32_t to)    /* the places from..to-1 (each has 258 after, or the end) */
{
	uint8_t *buf = z->buf;
	uint32_t p = from;
	while (p < to) {
		uint32_t max = z->end - p, best = 0, bd = 0;
		if (max > 258) max = 258;
		if (max >= 3) {
			uint32_t h = ((uint32_t)buf[p] << 4 ^ (uint32_t)buf[p + 1] << 2 ^ buf[p + 2] ^ (uint32_t)buf[p + 2] << 7) & (DFL_HASH - 1);
			uint32_t dh = z->head[h] ? p - (z->head[h] - 1u) : 0;
			z->head[h] = (uint16_t)(p + 1);
			TRY(z->d1);
			TRY(z->d2);
			TRY(dh);
		}
		if (best >= 3) {
			unsigned s = z->lsym[best];
			put(z, z->lcode[257 + s], z->llen[257 + s]);
			put(z, best - len_base[s], len_extra[s]);
			unsigned c = bd <= 256 ? z->dlo[bd] : z->dhi[(bd - 1) >> 7];
			put(z, rev(c, 5), 5);
			put(z, bd - dist_base[c], dist_extra[c]);
			p += best;
		} else {
			put(z, z->lcode[buf[p]], z->llen[buf[p]]);
			p++;
		}
	}
	z->pos = p;
}

static void adler(struct dfl *z, const uint8_t *p, uint32_t n)
{
	uint32_t s1 = z->s1, s2 = z->s2;
	while (n) {
		uint32_t k = n < 5552 ? n : 5552;
		n -= k;
		while (k >= 8) {
			s1 += p[0]; s2 += s1; s1 += p[1]; s2 += s1; s1 += p[2]; s2 += s1; s1 += p[3]; s2 += s1;
			s1 += p[4]; s2 += s1; s1 += p[5]; s2 += s1; s1 += p[6]; s2 += s1; s1 += p[7]; s2 += s1;
			p += 8; k -= 8;
		}
		while (k--) { s1 += *p++; s2 += s1; }
		s1 %= 65521; s2 %= 65521;
	}
	z->s1 = s1; z->s2 = s2;
}

int32_t dfl_write(struct dfl *z, const uint8_t *p, uint32_t n)
{
	adler(z, p, n);
	while (n && !z->err) {
		if (z->end == LIMIT) {                  /* full: code all but the last 258, keep 32 KB of history */
			code(z, z->pos, z->end - 258);
			uint32_t sh = z->pos - MAXD;
			memmove(z->buf, z->buf + sh, z->end - sh);
			z->pos -= sh; z->end -= sh;
			for (uint32_t k = 0; k < DFL_HASH; k++) z->head[k] = z->head[k] > sh ? (uint16_t)(z->head[k] - sh) : 0;
		}
		uint32_t k = LIMIT - z->end;
		if (k > n) k = n;
		memcpy(z->buf + z->end, p, k);
		z->end += k; p += k; n -= k;
		if (z->end - z->pos > 258) code(z, z->pos, z->end - 258);
	}
	return z->err;
}

int32_t dfl_end(struct dfl *z)
{
	code(z, z->pos, z->end);
	put(z, z->lcode[256], z->llen[256]);
	if (z->nb) put(z, 0, 8 - z->nb);
	byte(z, z->s2 >> 8); byte(z, z->s2 & 0xFF); byte(z, z->s1 >> 8); byte(z, z->s1 & 0xFF);
	flush(z);
	return z->err;
}
