/* О0 linktest: the library (built by gcc, as the OS libraries will be), linked on its own */
#include "demo.h"
long demo_add(long a, long b) { return a + b; }
const char *demo_name(void) { return "demo"; }
long demo_apply(long (*fn)(long), long x) { return fn(x) + 1; }
const char demo_table[16] = "0123456789ABCDEF";
void *demo_copy(void *dst, const void *src, unsigned long n)
{
	char *d = dst; const char *s = src;
	while (n--) *d++ = *s++;
	return dst;
}
long long demo_mul64(long a, long b) { return (long long)a * b; }
const char demo_big[8192] = { [0] = 'b', [4095] = 'c', [5000] = 'd', [8191] = 'e' };
long demo_far(long x) { return x + 300; }
