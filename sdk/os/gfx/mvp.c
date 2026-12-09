/* Malvina: MVP1 unpacking (О8; the format and the packer: sdk/tools/mvp.py). Literal runs and copies of 16-bit words,
 * every token checked against the ends of the stream and of the picture before it writes. */
#include "mvp.h"

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

int mvp_info(const uint8_t *f, uint32_t n, uint16_t *w, uint16_t *h)
{
	if (n < MVP_HEAD || f[0] != 'M' || f[1] != 'V' || f[2] != 'P' || f[3] != '1') return -1;
	if (be32(f + 8) != n - MVP_HEAD) return -1;
	*w = (uint16_t)(f[4] << 8 | f[5]);
	*h = (uint16_t)(f[6] << 8 | f[7]);
	return *w && *h ? 0 : -1;
}

int mvp_unpack(const uint8_t *f, uint32_t n, volatile uint16_t *out)
{
	uint16_t w, h;
	if (mvp_info(f, n, &w, &h)) return -1;
	const uint8_t *s = f + MVP_HEAD, *e = f + n;
	uint32_t total = (uint32_t)w * h, done = 0, sum = 0;
	while (s < e) {
		uint32_t t = *s++;
		if (t < 0x80) {
			uint32_t k = t + 1;
			if ((uint32_t)(e - s) < 2 * k || total - done < k) return -1;
			while (k--) {
				uint16_t v = (uint16_t)(s[0] << 8 | s[1]);
				s += 2;
				out[done++] = v;
				sum = (sum << 1 | sum >> 31) + v;
			}
		} else {
			uint32_t k = (t & 0x7F) + 2;
			if (e - s < 2) return -1;
			uint32_t d = (uint32_t)(s[0] << 8 | s[1]) + 1;
			s += 2;
			if (d > done || total - done < k) return -1;
			volatile uint16_t *o = out + done, *from = o - d;
			done += k;
			while (k--) {
				uint16_t v = *from++;
				*o++ = v;
				sum = (sum << 1 | sum >> 31) + v;
			}
		}
	}
	return done == total && sum == be32(f + 12) ? 0 : -1;
}
