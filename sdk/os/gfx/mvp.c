/* Malvina: MVP1 unpacking (О8; the format and the packer: sdk/tools/mvp.py). The stream is 16-bit words: literal runs
 * and copies of pixels, every token checked against the ends of the stream and of the picture before it writes; the
 * stream's sum is checked first, so a broken file writes nothing. */
#include "mvp.h"

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

int mvp_info(const uint8_t *f, uint32_t n, uint16_t *w, uint16_t *h)
{
	if (n < MVP_HEAD || f[0] != 'M' || f[1] != 'V' || f[2] != 'P' || f[3] != '1') return -1;
	if (be32(f + 8) != n - MVP_HEAD || (n & 1)) return -1;
	*w = (uint16_t)(f[4] << 8 | f[5]);
	*h = (uint16_t)(f[6] << 8 | f[7]);
	return *w && *h ? 0 : -1;
}

#if defined(__m68k__)                   /* big-endian, f even: the stream's words read as they are */
#define RD(p) (*(const uint16_t *)(const void *)(p))
#else                                   /* the PC's test */
#define RD(p) ((uint16_t)((p)[0] << 8 | (p)[1]))
#endif

int mvp_unpack(const uint8_t *f, uint32_t n, uint16_t *out)
{
	uint16_t w, h;
	if (((uintptr_t)f & 1) || mvp_info(f, n, &w, &h)) return -1;
	uint32_t words = (n - MVP_HEAD) / 2, sum = 0;
	const uint8_t *s = f + MVP_HEAD;
	for (uint32_t i = 0; i < words; i++) sum = (sum << 1 | sum >> 31) + RD(s + 2 * i);
	if (sum != be32(f + 12)) return -1;
	uint32_t total = (uint32_t)w * h, done = 0, left = words;
	uint16_t *o = out;
	while (left) {
		uint32_t t = RD(s);
		s += 2; left--;
		if (t < 0x8000) {
			uint32_t k = t + 1;
			if (left < k || total - done < k) return -1;
			done += k; left -= k;
			do { *o++ = RD(s); s += 2; } while (--k);
		} else {
			uint32_t k = (t & 0x7FFF) + 2;
			if (!left) return -1;
			uint32_t d = (uint32_t)RD(s) + 1;
			s += 2; left--;
			if (d > done || total - done < k) return -1;
			done += k;
			const uint16_t *from = o - d;
			if (d >= 2 && k >= 6) {          /* by longs (the rows and the dither's 4: most of the picture) */
				if ((uintptr_t)o & 2) { *o++ = *from++; k--; }
				if (!((uintptr_t)from & 2)) {
					uint32_t *ol = (uint32_t *)(void *)o;
					const uint32_t *fl = (const uint32_t *)(const void *)from;
					uint32_t j = k >> 1;
					do *ol++ = *fl++; while (--j);
					o = (uint16_t *)(void *)ol; from = (const uint16_t *)(const void *)fl;
					k &= 1;
				}
			}
			while (k--) *o++ = *from++;
		}
	}
	return done == total ? 0 : -1;
}
