/* О0 vlibctest, the vbcc half: picolibc (printf with long long / double), varargs callees on the draft
 * stdarg.h, division and double arithmetic through the vbcc runtime helpers (vbcc_rt.S -> libgcc). */
#include "vbcc_pre.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

long v_vsum(int n, ...)
{
	va_list ap; long s = 0;
	va_start(ap, n);
	while (n--) s += va_arg(ap, long);
	va_end(ap);
	return s;
}

/* mixed: int, long long, double, char * */
long v_vmix(const char *fmt, ...)
{
	va_list ap; long r = 0;
	va_start(ap, fmt);
	for (; *fmt; fmt++) {
		if (*fmt == 'i') r += va_arg(ap, int);
		else if (*fmt == 'L') r += (long)(va_arg(ap, long long) >> 32);
		else if (*fmt == 'd') r += (long)(va_arg(ap, double) * 10.0);
		else if (*fmt == 's') r += (long)strlen(va_arg(ap, char *));
	}
	va_end(ap);
	return r;
}

long v_div(long a, long b) { return a / b * 1000 + a % b; }
unsigned long v_udiv(unsigned long a, unsigned long b) { return a / b; }
double v_dadd(double a, double b) { return a + b * 2.0; }

int v_print(char *buf, unsigned long size)
{
	return snprintf(buf, size, "%lld %.3f %s %c %ld", 1234567890123LL, 3.25, "str", 'x', -42L);
}
