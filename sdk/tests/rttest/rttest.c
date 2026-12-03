/* libgcc check (Ф6.2): the same code on the host (gcc, IEEE double / float, round to nearest) and on
 * Malvina (-lgcc of the SDK); per operation a hash of all results, printed as hex: the two outputs must
 * be equal (sdk make rttest). Inputs: random bits, plus special values (0, -0, inf, nan, denormals, limits).
 * No libc: on the target the text goes to SYS.DEBUG. */
#include <stdint.h>
#ifdef HOST
#include <stdio.h>
static void out(char c) { putchar(c); }
#else
static void out(char c) { *(volatile unsigned char *)0xE00019 = (unsigned char)c; }
#endif
static void puts_(const char *s) { while (*s) out(*s++); }
static void hex(uint32_t v) { for (int i = 28; i >= 0; i -= 4) out("0123456789abcdef"[(v >> i) & 15]); }

static uint32_t rs = 12345;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static uint64_t rnd64(void) { uint64_t h = rnd(); return h << 32 | rnd(); }
static uint32_t h;
#ifdef VERBOSE
static void mix(uint32_t v) { h = (h ^ v) * 16777619u; hex(v); out('\n'); }
#else
static void mix(uint32_t v) { h = (h ^ v) * 16777619u; }
#endif
static void mix64(uint64_t v) { mix((uint32_t)v); mix((uint32_t)(v >> 32)); }
static union { double d; uint64_t u; } du;
static union { float f; uint32_t u; } fu;
static double D(uint64_t u) { du.u = u; return du.d; }
static float F(uint32_t u) { fu.u = u; return fu.f; }
static void mixd(double d) { du.d = d; if (d != d) du.u = 0x7ff8000000000000ull; mix64(du.u); }   /* any NaN = one NaN */
static void mixf(float f) { fu.f = f; if (f != f) fu.u = 0x7fc00000u; mix(fu.u); }

static const uint64_t dspec[] = { 0, 0x8000000000000000ull, 0x3ff0000000000000ull, 0xbff0000000000000ull,
	0x7ff0000000000000ull, 0xfff0000000000000ull, 0x7ff8000000000000ull, 0x0000000000000001ull,
	0x000fffffffffffffull, 0x0010000000000000ull, 0x7fefffffffffffffull, 0x4340000000000000ull,
	0x41e0000000000000ull, 0xc1e0000000000000ull, 0x43e0000000000000ull, 0x3fe0000000000000ull };
static const uint32_t fspec[] = { 0, 0x80000000u, 0x3f800000u, 0xbf800000u, 0x7f800000u, 0xff800000u,
	0x7fc00000u, 1, 0x007fffffu, 0x00800000u, 0x7f7fffffu, 0x4b000000u, 0x4f000000u, 0xcf000000u,
	0x5f000000u, 0x3f000000u };

/* random double: random bits, or a "normal" number in a smaller range, or a special */
static double rd(void)
{
	uint32_t k = rnd() % 8;
	if (k == 0) return D(dspec[rnd() % 16]);
	if (k < 4) return D(rnd64());
	return D((uint64_t)(0x3c0 + rnd() % 0x80) << 52 ^ (rnd64() & 0x800fffffffffffffull));
}
static float rf(void)
{
	uint32_t k = rnd() % 8;
	if (k == 0) return F(fspec[rnd() % 16]);
	if (k < 4) return F(rnd());
	return F((uint32_t)(0x60 + rnd() % 0x40) << 23 ^ (rnd() & 0x807fffffu));
}

#ifndef N
#define N 3000                         /* cases per operation (the TG68K bench: -DN=100) */
#endif
#define REPORT(name) do { puts_(name); out(' '); hex(h); out('\n'); h = 2166136261u; } while (0)

int main(void)
{
	h = 2166136261u;
	for (int i = 0; i < N; i++) { int32_t a = (int32_t)rnd(), b = (int32_t)rnd() >> (rnd() % 32); mix((uint32_t)(a * b)); }
	REPORT("mulsi3");
	for (int i = 0; i < N; i++) {
		int32_t a = (int32_t)rnd() >> (rnd() % 32), b = (int32_t)rnd() >> (rnd() % 32);
		if (!b || (a == INT32_MIN && b == -1)) continue;
		mix((uint32_t)(a / b)); mix((uint32_t)(a % b)); mix((uint32_t)a / (uint32_t)b); mix((uint32_t)a % (uint32_t)b);
	}
	REPORT("divsi3");
	for (int i = 0; i < N; i++) { int64_t a = (int64_t)rnd64(), b = (int64_t)rnd64() >> (rnd() % 64); mix64((uint64_t)(a * b)); }
	REPORT("muldi3");
	for (int i = 0; i < N; i++) {
		int64_t a = (int64_t)rnd64() >> (rnd() % 64), b = (int64_t)rnd64() >> (rnd() % 64);
		if (!b || (a == INT64_MIN && b == -1)) continue;
		mix64((uint64_t)(a / b)); mix64((uint64_t)(a % b)); mix64((uint64_t)a / (uint64_t)b); mix64((uint64_t)a % (uint64_t)b);
	}
	for (int i = 0; i < N; i++) {          /* small divisors (16 / 32 bits) and 32-bit dividends */
		uint64_t a = rnd64() >> (rnd() % 64), b = (uint64_t)(rnd() % 65535 + 1);
		uint64_t c = rnd() >> (rnd() % 32), d = (rnd() >> (rnd() % 32)) | 1;
		mix64(a / b); mix64(a % b); mix64(a / c ? a / (c | 1) : 0); mix64(c / d); mix64(c % d);
		int64_t sa = (int64_t)a * ((rnd() & 1) ? -1 : 1), sb = (int64_t)b * ((rnd() & 1) ? -1 : 1);
		mix64((uint64_t)(sa / sb)); mix64((uint64_t)(sa % sb));
		mix((uint32_t)__builtin_clz((uint32_t)a | 1)); mix((uint32_t)__builtin_ctz((uint32_t)a | 0x80000000u));
	}
	REPORT("divdi3");
	for (int i = 0; i < N; i++) {
		uint64_t a = rnd64(); int s = (int)(rnd() % 64);
		mix64(a << s); mix64(a >> s); mix64((uint64_t)((int64_t)a >> s));
		mix((uint32_t)__builtin_clzll(a | 1)); mix((uint32_t)__builtin_ctzll(a | 1ull << 63)); mix((uint32_t)__builtin_popcountll(a));
	}
	REPORT("shiftdi");
	for (int i = 0; i < N; i++) {
		double a = rd(), b = rd();
		mixd(a + b); mixd(a - b); mixd(a * b); mixd(a / b);
		mix((uint32_t)((a < b) | (a <= b) << 1 | (a == b) << 2 | (a != b) << 3 | (a > b) << 4 | (a >= b) << 5));
	}
	REPORT("double");
	for (int i = 0; i < N; i++) {          /* division near the ends of the range: denormal / overflow results */
		double a = D((uint64_t)(rnd() % 0x7ff) << 52 ^ (rnd64() & 0x800fffffffffffffull));
		double b = D((uint64_t)(rnd() % 0x7ff) << 52 ^ (rnd64() & 0x800fffffffffffffull));
		if (rnd() & 1) b = D((uint64_t)(0x3fe + rnd() % 4) << 52 ^ (rnd64() & 0x800fffffffffffffull));
		mixd(a / b); mixd(b / a); mixd(a / D(rnd64() & 0x800fffffffffffffull));
		mixd(D(rnd64() & 0x800fffffffffffffull) / D(rnd64() & 0x800fffffffffffffull));
	}
	for (int i = 0; i < N; i++) {          /* exact ties: denormal results of x / (2^k * {1,3,5,7}) */
		double a = D((uint64_t)(1 + rnd() % 60) << 52 ^ (rnd64() & 0x800fffffffffffffull));
		double b = D((uint64_t)(0x3ff + rnd() % 60) << 52 | (uint64_t)(rnd() % 4) << 50);
		mixd(a / b);
	}
	REPORT("divdf");
	for (int i = 0; i < N; i++) {
		float a = rf(), b = rf();
		mixf(a + b); mixf(a - b); mixf(a * b); mixf(a / b);
		mix((uint32_t)((a < b) | (a <= b) << 1 | (a == b) << 2 | (a != b) << 3 | (a > b) << 4 | (a >= b) << 5));
	}
	REPORT("float");
	for (int i = 0; i < N; i++) {          /* float division near the ends, and exact ties of denormal results */
		float a = F((rnd() % 0xff) << 23 ^ (rnd() & 0x807fffffu)), b = F((rnd() % 0xff) << 23 ^ (rnd() & 0x807fffffu));
		mixf(a / b); mixf(b / a);
		float c = F((1 + rnd() % 30) << 23 ^ (rnd() & 0x807fffffu)), d = F((0x7f + rnd() % 30) << 23 | (rnd() % 4) << 21);
		mixf(c / d);
	}
	REPORT("divsf");
	for (int i = 0; i < N; i++) {
		double a = rd(); float f = rf();
		int32_t si = (int32_t)rnd() >> (rnd() % 32); int64_t sl = (int64_t)rnd64() >> (rnd() % 64);
		mixf((float)a); mixd((double)f); mixd((double)si); mixf((float)si); mixd((double)(uint32_t)si);
		mixd((double)sl); mixf((float)sl); mixd((double)(uint64_t)sl); mixf((float)(uint64_t)sl);
		/* to integers only in range (out of range is undefined in C) */
		double t = a; if (t != t || t >= 2147483647.0 || t <= -2147483648.0) t = (double)si / 7.0;
		mix((uint32_t)(int32_t)t);
		double u = a < 0 ? -a : a; if (u != u || u >= 4294967295.0) u = (double)(uint32_t)si / 3.0;
		mix((uint32_t)u);
		double v = a; if (v != v || v >= 9.2e18 || v <= -9.2e18) v = (double)sl / 5.0;
		mix64((uint64_t)(int64_t)v);
		float g = f; if (g != g || g >= 2.1e9f || g <= -2.1e9f) g = (float)si / 9.0f;
		mix((uint32_t)(int32_t)g); mix64((uint64_t)(int64_t)g);
	}
	REPORT("convert");
	puts_("RTTEST END\n");
	return 0;
}
