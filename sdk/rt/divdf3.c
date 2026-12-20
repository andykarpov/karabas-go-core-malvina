/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* __divdf3 for the plain 68000 (Ф6.2): IEEE 754 double division, round to nearest even, exact for all
 * inputs (NaN, inf, zero, denormals). compiler-rt's divdf3 runs Newton iterations on 64 x 64 products,
 * which the 68000 (16 x 16 multiply only) does slowly (8x slower than this); here the quotient comes
 * bit by bit (restoring division on 32-bit halves). Checked against the host by tests/rttest. */
#include <stdint.h>

typedef union { double d; uint64_t u; struct { uint32_t hi, lo; } w; } dbits;   /* big-endian */

#define QNAN_HI 0x7ff80000u

double __divdf3(double a, double b);

/* significand (with the hidden bit at 52) and unbiased-ish exponent of a finite nonzero value */
static int unpack(uint32_t hi, uint32_t lo, uint32_t *mh, uint32_t *ml)
{
	int e = (int)(hi >> 20 & 0x7ff);
	hi &= 0xfffff;
	if (e) { hi |= 0x100000; }
	else {                                  /* denormal: normalise so bit 52 is set */
		e = 1;
		while (!(hi & 0x100000)) { hi = hi << 1 | lo >> 31; lo <<= 1; e--; }
	}
	*mh = hi; *ml = lo;
	return e;
}

double __divdf3(double a, double b)
{
	dbits x, y, r;
	x.d = a; y.d = b;
	uint32_t sign = (x.w.hi ^ y.w.hi) & 0x80000000u;
	uint32_t ahi = x.w.hi & 0x7fffffffu, bhi = y.w.hi & 0x7fffffffu;
	int aspec = ahi >= 0x7ff00000u, bspec = bhi >= 0x7ff00000u;
	int anan = aspec && ((ahi & 0xfffff) || x.w.lo), bnan = bspec && ((bhi & 0xfffff) || y.w.lo);
	int azero = !ahi && !x.w.lo, bzero = !bhi && !y.w.lo;
	if (anan) { r.w.hi = x.w.hi | 0x00080000u; r.w.lo = x.w.lo; return r.d; }     /* quiet the NaN */
	if (bnan) { r.w.hi = y.w.hi | 0x00080000u; r.w.lo = y.w.lo; return r.d; }
	if (aspec) {                                                                     /* inf / x */
		if (bspec) { r.w.hi = QNAN_HI | 0x80000000u; r.w.lo = 0; return r.d; }
		r.w.hi = sign | 0x7ff00000u; r.w.lo = 0; return r.d;
	}
	if (bspec) { r.w.hi = sign; r.w.lo = 0; return r.d; }                           /* x / inf */
	if (bzero) {
		if (azero) { r.w.hi = QNAN_HI | 0x80000000u; r.w.lo = 0; return r.d; }
		r.w.hi = sign | 0x7ff00000u; r.w.lo = 0; return r.d;
	}
	if (azero) { r.w.hi = sign; r.w.lo = 0; return r.d; }

	uint32_t ah, al, bh, bl;
	int ea = unpack(ahi, x.w.lo, &ah, &al), eb = unpack(bhi, y.w.lo, &bh, &bl);
	int e = ea - eb + 1023;                    /* exponent of the quotient if a >= b */
	if (ah < bh || (ah == bh && al < bl)) { ah = ah << 1 | al >> 31; al <<= 1; e--; }
	/* 55 quotient bits: q in [2^54, 2^55) = 53 bits + guard + round; rem != 0 = sticky */
	uint32_t qh = 0, ql = 0;
	for (int i = 0; i < 55; i++) {
		qh = qh << 1 | ql >> 31; ql <<= 1;
		if (ah > bh || (ah == bh && al >= bl)) {
			uint32_t borrow = al < bl;
			al -= bl; ah -= bh + borrow;
			ql |= 1;
		}
		ah = ah << 1 | al >> 31; al <<= 1;
	}
	uint32_t sticky = (ah | al) != 0;
	/* q = 1.xxx (bit 54) x 2^(e - bias); value bits 54..2, rounding bits 1..0 + sticky */
	if (e >= 0x7ff) { r.w.hi = sign | 0x7ff00000u; r.w.lo = 0; return r.d; }      /* overflow */
	if (e <= 0) {                                   /* denormal (or zero): shift right, keeping sticky */
		int sh = 1 - e;
		if (sh > 56) sh = 56;
		while (sh--) { sticky |= ql & 1; ql = ql >> 1 | qh << 31; qh >>= 1; }
		e = 0;
	}
	uint32_t rb = ql >> 1 & 1, gb = ql & 1;         /* bit 1: round bit, bit 0: extra, plus sticky */
	sticky |= gb;
	ql = ql >> 2 | qh << 30; qh >>= 2;              /* 53 bits (52 + hidden) */
	if (rb && (sticky || (ql & 1))) {               /* round to nearest even */
		if (++ql == 0) qh++;
	}
	/* hidden bit carries into the exponent: qh bit 20 (1.0 x 2^e); denormal rounding up to normal too */
	if (e == 0) {
		r.w.hi = sign | qh; r.w.lo = ql;           /* qh bit 20 set = smallest normal: exponent field 1 */
		return r.d;
	}
	if (qh & 0x200000) { qh >>= 1; e++; if (e >= 0x7ff) { r.w.hi = sign | 0x7ff00000u; r.w.lo = 0; return r.d; } }
	r.w.hi = sign | (uint32_t)e << 20 | (qh & 0xfffff); r.w.lo = ql;
	return r.d;
}
