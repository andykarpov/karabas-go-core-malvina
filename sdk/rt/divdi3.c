/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* 64-bit division and count of leading zeros for the plain 68000 (Ф6.3). compiler-rt's are generic C: a
 * printf("%d") of picolibc (its integers go through unsigned long long) cost ~7000 instructions, most of
 * them in __udivdi3 / __umoddi3 / __clzsi2. Here:
 *  - divisor < 65536: four divu.w steps (16-bit digits), the common case (/ 10, / 100, / 10000);
 *  - dividend and divisor in 32 bits: __udivsi3 / __umodsi3 (lb1sf68);
 *  - else compiler-rt's __udivmoddi4.
 * Checked against the host by tests/rttest (random and small divisors). */
#include <stdint.h>

uint64_t __udivmoddi4(uint64_t a, uint64_t b, uint64_t *rem);
uint32_t __udivsi3(uint32_t a, uint32_t b);
uint32_t __umodsi3(uint32_t a, uint32_t b);
uint64_t __udivdi3(uint64_t a, uint64_t b);
uint64_t __umoddi3(uint64_t a, uint64_t b);
int64_t __divdi3(int64_t a, int64_t b);
int64_t __moddi3(int64_t a, int64_t b);
int __clzsi2(uint32_t x);
int __clzdi2(uint64_t x);
int __ctzsi2(uint32_t x);

/* (r << 16 | digit) / d with r < d: divu.w gives remainder << 16 | quotient */
static inline uint32_t divu16(uint32_t n, uint16_t d)
{
	__asm__("divu.w %1,%0" : "+d"(n) : "dm"(d));
	return n;
}

static uint64_t udivmod(uint64_t a, uint64_t b, uint64_t *rem)
{
	uint32_t ah = (uint32_t)(a >> 32), al = (uint32_t)a, bh = (uint32_t)(b >> 32), bl = (uint32_t)b;
	if (!bh && bl < 0x10000u && bl) {
		uint16_t d = (uint16_t)bl;
		uint32_t q3, q2, q1, q0, r;
		r = divu16(ah >> 16, d);            q3 = r & 0xffff; r >>= 16;
		r = divu16(r << 16 | (ah & 0xffff), d); q2 = r & 0xffff; r >>= 16;
		r = divu16(r << 16 | (al >> 16), d);   q1 = r & 0xffff; r >>= 16;
		r = divu16(r << 16 | (al & 0xffff), d); q0 = r & 0xffff; r >>= 16;
		if (rem) *rem = r;
		return (uint64_t)(q3 << 16 | q2) << 32 | (q1 << 16 | q0);
	}
	if (!ah && !bh) {
		if (rem) *rem = __umodsi3(al, bl);
		return __udivsi3(al, bl);
	}
	return __udivmoddi4(a, b, rem);
}

uint64_t __udivdi3(uint64_t a, uint64_t b) { return udivmod(a, b, 0); }
uint64_t __umoddi3(uint64_t a, uint64_t b) { uint64_t r; udivmod(a, b, &r); return r; }

int64_t __divdi3(int64_t a, int64_t b)
{
	uint64_t ua = a < 0 ? 0 - (uint64_t)a : (uint64_t)a, ub = b < 0 ? 0 - (uint64_t)b : (uint64_t)b;
	uint64_t q = udivmod(ua, ub, 0);
	return (a < 0) != (b < 0) ? (int64_t)(0 - q) : (int64_t)q;
}

int64_t __moddi3(int64_t a, int64_t b)
{
	uint64_t ua = a < 0 ? 0 - (uint64_t)a : (uint64_t)a, ub = b < 0 ? 0 - (uint64_t)b : (uint64_t)b, r;
	udivmod(ua, ub, &r);
	return a < 0 ? (int64_t)(0 - r) : (int64_t)r;
}

/* leading zeros of the top byte */
static const uint8_t clz8[256] = {   /* 16 x 4..8 (0..15), then 16 x 3, 32 x 2, 64 x 1, 128 x 0 */
	8, 7, 6, 6, 5, 5, 5, 5, 4, 4, 4, 4, 4, 4, 4, 4,
#define R3 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3
	R3,
#define R2 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2
	R2, R2,
#define R1 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1
	R1, R1, R1, R1,
#define R0 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
	R0, R0, R0, R0, R0, R0, R0, R0
};

int __clzsi2(uint32_t x)        /* x != 0 (0 gives 32) */
{
	int n = 0;
	if (!(x & 0xffff0000u)) { n = 16; x <<= 16; }
	if (!(x & 0xff000000u)) { n += 8; x <<= 8; }
	return n + clz8[x >> 24];
}

int __clzdi2(uint64_t x)
{
	uint32_t h = (uint32_t)(x >> 32);
	return h ? __clzsi2(h) : 32 + __clzsi2((uint32_t)x);
}

int __ctzsi2(uint32_t x)        /* x != 0 */
{
	return 31 - __clzsi2(x & (0 - x));
}
