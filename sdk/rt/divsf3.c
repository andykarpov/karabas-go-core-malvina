/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* __divsf3 for the plain 68000 (Ф6.2): IEEE 754 float division, round to nearest even, exact for all
 * inputs; the quotient bit by bit in 32-bit registers (compiler-rt's Newton iterations need 32 x 32 -> 64
 * products: 7x slower on the 68000). Checked against the host by tests/rttest. */
#include <stdint.h>

typedef union { float f; uint32_t u; } fbits;

float __divsf3(float a, float b);

static int unpack(uint32_t v, uint32_t *m)
{
	int e = (int)(v >> 23 & 0xff);
	v &= 0x7fffff;
	if (e) v |= 0x800000;
	else { e = 1; while (!(v & 0x800000)) { v <<= 1; e--; } }
	*m = v;
	return e;
}

float __divsf3(float a, float b)
{
	fbits x, y, r;
	x.f = a; y.f = b;
	uint32_t sign = (x.u ^ y.u) & 0x80000000u;
	uint32_t aa = x.u & 0x7fffffffu, ba = y.u & 0x7fffffffu;
	if (aa > 0x7f800000u) { r.u = x.u | 0x400000u; return r.f; }       /* NaN in: quiet it */
	if (ba > 0x7f800000u) { r.u = y.u | 0x400000u; return r.f; }
	if (aa == 0x7f800000u) { r.u = ba == 0x7f800000u ? 0xffc00000u : sign | 0x7f800000u; return r.f; }
	if (ba == 0x7f800000u) { r.u = sign; return r.f; }
	if (!ba) { r.u = aa ? sign | 0x7f800000u : 0xffc00000u; return r.f; }
	if (!aa) { r.u = sign; return r.f; }

	uint32_t ma, mb;
	int e = unpack(aa, &ma) - unpack(ba, &mb) + 127;
	if (ma < mb) { ma <<= 1; e--; }
	/* 26 quotient bits: q in [2^25, 2^26) = 24 bits + round + extra; remainder = sticky */
	uint32_t q = 0;
	for (int i = 0; i < 26; i++) {
		q <<= 1;
		if (ma >= mb) { ma -= mb; q |= 1; }
		ma <<= 1;
	}
	uint32_t sticky = ma != 0;
	if (e >= 0xff) { r.u = sign | 0x7f800000u; return r.f; }
	if (e <= 0) {
		int sh = 1 - e;
		if (sh > 27) sh = 27;
		while (sh--) { sticky |= q & 1; q >>= 1; }
		e = 0;
	}
	uint32_t rb = q >> 1 & 1;
	sticky |= q & 1;
	q >>= 2;
	if (rb && (sticky || (q & 1))) q++;
	if (e == 0) { r.u = sign | q; return r.f; }      /* bit 23 set after rounding = smallest normal */
	if (q & 0x1000000) { q >>= 1; e++; if (e >= 0xff) { r.u = sign | 0x7f800000u; return r.f; } }
	r.u = sign | (uint32_t)e << 23 | (q & 0x7fffff);
	return r.f;
}
