/* A program's 48 x 48 icon at 32 x 32, ARGB4444 («Программы», «Файлы»): third(). Included by one source of a program. */
#ifndef ICON32_H
#define ICON32_H
#include <stdint.h>
/* 48 -> 32: each 3 x 3 to 2 x 2, the middle row / column half in each (weights 2:1 / 1:2 each way, 4 taps 4 2 2 1);
 * the 4 taps of one alpha (most of an icon): that alpha, a colour sum * rec[9] >> 15 (a table, no multiplication);
 * else alpha sum * rec[9] >> 15, a colour alpha-weighted: sum * rec[alpha sum] >> 15; rec = 32768 / n rounded */
static uint16_t rec[136];
static uint8_t am[16][16], d9[136];      /* alpha * colour; a sum of weights 9 -> its mean */
static void third(const uint16_t *s, uint16_t *d)
{
	if (!rec[1]) {
		for (int k = 1; k < 136; k++) rec[k] = (uint16_t)((32768 + k / 2) / k);
		for (int a = 0; a < 16; a++) for (int c = 0; c < 16; c++) am[a][c] = (uint8_t)(a * c);
		for (int k = 0; k < 136; k++) d9[k] = (uint8_t)(((uint32_t)k * rec[9] + 16384) >> 15);
	}
	static const uint8_t sh[4] = { 2, 1, 1, 0 };
	for (int y = 0; y < 32; y++)
		for (int x = 0; x < 32; x++) {
			const uint16_t *p = s + (y / 2 * 3 + (y & 1)) * 48 + x / 2 * 3 + (x & 1);   /* the 2 x 2 taps: the corner one weight 2 x 2 */
			uint16_t q[4] = { p[(x & 1) ? 1 : 0], p[(x & 1) ? 0 : 1], p[48 + ((x & 1) ? 1 : 0)], p[48 + ((x & 1) ? 0 : 1)] };
			if (y & 1) { uint16_t t = q[0]; q[0] = q[2]; q[2] = t; t = q[1]; q[1] = q[3]; q[3] = t; }
			uint16_t a0 = q[0] & 0xF000;
			if (a0 == (q[1] & 0xF000) && a0 == (q[2] & 0xF000) && a0 == (q[3] & 0xF000)) {   /* one alpha */
				if (!a0) { d[y * 32 + x] = 0; continue; }
				uint16_t sr = 0, sg = 0, sb = 0;
				for (int i = 0; i < 4; i++) { sr += (uint16_t)((q[i] >> 8 & 15) << sh[i]); sg += (uint16_t)((q[i] >> 4 & 15) << sh[i]); sb += (uint16_t)((q[i] & 15) << sh[i]); }
				d[y * 32 + x] = (uint16_t)(a0 | d9[sr] << 8 | d9[sg] << 4 | d9[sb]);
				continue;
			}
			uint16_t sa = 0, sr = 0, sg = 0, sb = 0;
			for (int i = 0; i < 4; i++) {
				const uint8_t *m = am[q[i] >> 12];
				sa += (uint16_t)((q[i] >> 12) << sh[i]);
				sr += (uint16_t)(m[q[i] >> 8 & 15] << sh[i]); sg += (uint16_t)(m[q[i] >> 4 & 15] << sh[i]); sb += (uint16_t)(m[q[i] & 15] << sh[i]);
			}
			uint16_t r = rec[sa];
			d[y * 32 + x] = (uint16_t)(d9[sa] << 12 | ((uint32_t)sr * r + 16384) >> 15 << 8 |
			                           ((uint32_t)sg * r + 16384) >> 15 << 4 | ((uint32_t)sb * r + 16384) >> 15);
		}
}
#endif
