/* picolibc check (Ф6.3): the same program on the host (glibc) and on Malvina; the outputs must be equal
 * (sdk make libctest). printf / scanf formats (integers to long long, exact float output), strings,
 * malloc / realloc / free, qsort / bsearch, setjmp / longjmp, strtod / strtol, ctype, a few libm values
 * at a precision both libms give the same. picolibc prints the shortest digits that read back to the same
 * value (then zeros: "%.17g" of 0.1 = "0.1"), glibc the exact decimal: so %.17g is checked as a round
 * trip, not as text. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <inttypes.h>
#ifndef RT
#define RT 2000                         /* %.17g round trips (the TG68K bench: fewer) */
#endif

static jmp_buf jb;
static volatile int depth;
static void dive(int n) { depth = n; if (n == 37) longjmp(jb, n); dive(n + 1); }
static int cmp(const void *a, const void *b) { int x = *(const int *)a, y = *(const int *)b; return (x > y) - (x < y); }

int main(void)
{
	printf("printf: %d %i %u %x %X %o %c %s|%5d|%-5d|%05d|%+d|% d\n", -42, 7, 3000000000u, 0xbeef, 0xbeef, 8, 'Z', "str", 1, 2, 3, 4, 5);
	printf("long: %ld %lu %lx %lld %llu %llx %" PRId64 " %" PRIu64 "\n", -100000L, 4000000000UL, 0xdeadbeefUL,
	       -1234567890123456789LL, 18446744073709551615ULL, 0x0123456789abcdefULL, INT64_MIN, UINT64_MAX);
	printf("float: %f %.3f %e %.10e %g %g %g %.0f %5.1f|%-8.2f|\n", 3.14159, 2.0 / 3, 12345.678, 1e-300, 1e20, 1e-5, 100.0,
	       2.5, -1.25, 9.999);
	printf("special: %f %f %f %g\n", 1.0 / 0.0, -1.0 / 0.0, 0.0 * -1, -0.0);
	printf("float args: %.9g %.9g\n", (double)1.1f, (double)16777217.0f);
	char buf[64];
	int n = snprintf(buf, sizeof buf, "%s-%04d-%.2f", "abc", 42, 1.005);
	printf("snprintf: %d [%s] trunc %d\n", n, buf, snprintf(buf, 5, "%d", 123456789));
	printf("string: %zu %d %d %s %s\n", strlen("hello"), strcmp("abc", "abd") < 0, strncmp("abcx", "abcy", 3),
	       strchr("find the x", 'x'), strstr("haystack needle", "need"));
	strcpy(buf, "Hello"); strcat(buf, ", World"); memmove(buf + 1, buf, 5); buf[0] = '[';
	printf("memmove: %s\n", buf);
	printf("strtod: %.15g %.15g %.15g %g\n", strtod("0.1", 0), strtod("1e23", 0), strtod("2.2250738585072014e-308", 0), strtod("-inf", 0));
	/* round trip of %.17g: 2000 doubles over the whole range, denormals too */
	uint32_t rs = 1, bad = 0;
	for (int i = 0; i < RT; i++) {
		rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; uint64_t u = (uint64_t)rs << 32;
		rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; u |= rs;
		if ((u >> 52 & 0x7ff) == 0x7ff) continue;
		union { double d; uint64_t u; } x = { .u = u }, y;
		snprintf(buf, sizeof buf, "%.17g", x.d);
		y.d = strtod(buf, 0);
		if (y.u != x.u) bad++;
	}
	printf("round trip %%.17g: %u bad\n", (unsigned)bad);
	printf("strtol: %ld %ld %lu %lld\n", strtol("-0x7f", 0, 16), strtol("0777", 0, 0), strtoul("4294967295", 0, 10), strtoll("-9223372036854775808", 0, 10));
	int a, b; double d; char w[16];
	int k = sscanf("12 -7 3.5e2 word", "%d %d %lf %15s", &a, &b, &d, w);
	printf("sscanf: %d %d %d %g %s\n", k, a, b, d, w);
	printf("ctype: %d %d %d %d %c %c\n", !!isalpha('q'), !!isdigit('5'), !!isspace('\t'), !!ispunct('a'), toupper('m'), tolower('Q'));
	/* heap */
	unsigned sum = 0;
	char *p[50];
	for (int i = 0; i < 50; i++) { p[i] = malloc(100 + i * 37); memset(p[i], i, 100 + i * 37); }
	for (int i = 0; i < 50; i += 2) { free(p[i]); p[i] = 0; }
	for (int i = 1; i < 50; i += 2) { p[i] = realloc(p[i], 5000); sum += (unsigned char)p[i][99 + i]; }
	for (int i = 0; i < 50; i++) free(p[i]);
	void *big = malloc(1 << 20);
	printf("heap: sum %u, 1 MB %s\n", sum, big ? "ok" : "failed");
	free(big);
	int arr[20];
	for (int i = 0; i < 20; i++) arr[i] = (i * 7919) % 101;
	qsort(arr, 20, sizeof arr[0], cmp);
	int key = arr[13], *f = bsearch(&key, arr, 20, sizeof arr[0], cmp);
	printf("qsort:"); for (int i = 0; i < 20; i++) printf(" %d", arr[i]); printf(" bsearch %d\n", f ? (int)(f - arr) : -1);
	int r = setjmp(jb);
	if (!r) dive(0);
	printf("setjmp: %d depth %d\n", r, depth);
	printf("libm: %.12g %.12g %.12g %.12g %.12g %.12g %.12g\n", sin(1.0), cos(2.0), exp(1.0), log(10.0), pow(2.0, 0.5), sqrt(2.0), atan2(1.0, -1.0));
	printf("libm2: %.12g %.12g %.12g %g %g %.7g\n", floor(-2.5), ceil(2.1), fmod(10.0, 3.0), round(2.5), trunc(-2.7), sinf(0.5f));
	printf("END\n");
	return 0;
}
