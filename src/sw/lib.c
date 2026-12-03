/* Tiny libc subset for the boot ROM / OS (no newlib). */
#include "lib.h"
#include "hw.h"

void *memcpy(void *d, const void *s, size_t n)
{
	uint8_t *dp = d; const uint8_t *sp = s;
	if ((((uintptr_t)dp | (uintptr_t)sp) & 1) == 0) {
		while (n >= 4) { *(uint32_t *)dp = *(const uint32_t *)sp; dp += 4; sp += 4; n -= 4; }
	}
	while (n--) *dp++ = *sp++;
	return d;
}

void *memset(void *d, int c, size_t n)
{
	uint8_t *dp = d;
	if (!((uintptr_t)dp & 1)) {
		uint32_t v = (uint8_t)c * 0x01010101u;
		while (n >= 4) { *(uint32_t *)dp = v; dp += 4; n -= 4; }
	}
	while (n--) *dp++ = (uint8_t)c;
	return d;
}

size_t strlen(const char *s) { const char *p = s; while (*p) p++; return (size_t)(p - s); }

void dbg_puts(const char *s) { while (*s) SYS_DEBUG = (uint8_t)*s++; }

void dbg_hex(uint32_t v)
{
	for (int i = 28; i >= 0; i -= 4) SYS_DEBUG = (uint8_t)"0123456789ABCDEF"[(v >> i) & 15];
}

char *fmt_dec(char *p, uint32_t v)
{
	char t[12]; int n = 0;
	do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
	while (n) *p++ = t[--n];
	*p = 0;
	return p;
}

void dbg_dec(uint32_t v) { char b[12]; fmt_dec(b, v); dbg_puts(b); }
