/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* __muldi3 for the plain 68000 (Ф6.3): the low 64 bits of a 64 x 64 product from 16 x 16 mulu.w products
 * (4 when both operands fit 32 bits, as in picolibc's 64 x 64 -> 128 of the float printing; 10 at most).
 * compiler-rt's calls __mulsi3 several times (3 mulu.w and a call each). Checked by tests/rttest. */
#include <stdint.h>

uint64_t __muldi3(uint64_t a, uint64_t b);

static inline uint32_t mulu(uint32_t a, uint32_t b)          /* 16 x 16 -> 32: one mulu.w (gcc itself */
{                                                             /* calls __mulsi3 for the C form) */
	uint32_t r = (uint16_t)a;
	__asm__("mulu.w %1,%0" : "+d"(r) : "d"((uint16_t)b));
	return r;
}

static uint64_t mul32(uint32_t a, uint32_t b)                 /* 32 x 32 -> 64 */
{
	uint32_t a1 = a >> 16, b1 = b >> 16;
	uint32_t lo = mulu(a, b), hi = mulu(a1, b1);
	uint32_t m1 = mulu(a1, b), m2 = mulu(a, b1);
	uint32_t mid = m1 + m2;
	if (mid < m1) hi += 0x10000u;                                 /* carry of the middle sum */
	uint32_t t = lo + (mid << 16);
	if (t < lo) hi++;
	hi += mid >> 16;
	return (uint64_t)hi << 32 | t;
}

static inline uint32_t mul32lo(uint32_t a, uint32_t b)        /* low 32 bits: 3 mulu.w */
{
	return mulu(a, b) + ((mulu(a >> 16, b) + mulu(a, b >> 16)) << 16);
}

uint64_t __muldi3(uint64_t a, uint64_t b)
{
	uint32_t ah = (uint32_t)(a >> 32), al = (uint32_t)a, bh = (uint32_t)(b >> 32), bl = (uint32_t)b;
	uint64_t r = mul32(al, bl);
	if (ah | bh) r += (uint64_t)(mul32lo(ah, bl) + mul32lo(al, bh)) << 32;
	return r;
}
