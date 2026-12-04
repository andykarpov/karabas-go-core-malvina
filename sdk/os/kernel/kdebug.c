/* Malvina OS kernel (О1): output to the debug console (SYS.DEBUG: the emulator's stdout, the board's
 * UART through the MCU), %d %u %x %08x %s %c only; memset / memcpy. No libc in the kernel. */
#include <stdarg.h>
#include "kernel.h"
#include "mv/hw.h"

static void out(char c) { SYS_DEBUG = (uint8_t)c; }

void kputs(const char *s)
{
	uint16_t sr = k_lock();
	while (*s) out(*s++);
	k_unlock(sr);
}

static void num(uint32_t v, unsigned base, int width, char pad, int neg)
{
	char b[12];
	int n = 0;
	do { b[n++] = "0123456789abcdef"[v % base]; v /= base; } while (v);
	if (neg) b[n++] = '-';
	while (n < width--) out(pad);
	while (n) out(b[--n]);
}

void kprintf(const char *f, ...)
{
	va_list ap;
	va_start(ap, f);
	uint16_t sr = k_lock();
	for (; *f; f++) {
		if (*f != '%') { out(*f); continue; }
		f++;
		char pad = ' ';
		int width = 0;
		if (*f == '0') { pad = '0'; f++; }
		while (*f >= '0' && *f <= '9') width = width * 10 + *f++ - '0';
		switch (*f) {
		case 'd': { int32_t v = va_arg(ap, int32_t); num(v < 0 ? -(uint32_t)v : (uint32_t)v, 10, width, pad, v < 0); break; }
		case 'u': num(va_arg(ap, uint32_t), 10, width, pad, 0); break;
		case 'x': num(va_arg(ap, uint32_t), 16, width, pad, 0); break;
		case 'c': out((char)va_arg(ap, int)); break;
		case 's': { const char *s = va_arg(ap, const char *); while (s && *s) out(*s++); break; }
		default: out(*f); break;
		}
	}
	k_unlock(sr);
	va_end(ap);
}

/* gcc calls these for struct copies and = { 0 }: the kernel links no libc */
void *memset(void *d, int c, size_t n)
{
	uint8_t *p = d;
	while (n--) *p++ = (uint8_t)c;
	return d;
}

void *memcpy(void *d, const void *s, size_t n)
{
	uint8_t *p = d;
	const uint8_t *q = s;
	while (n--) *p++ = *q++;
	return d;
}
