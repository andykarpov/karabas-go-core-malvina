#ifndef LIB_H
#define LIB_H
#include <stddef.h>
#include <stdint.h>
void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
size_t strlen(const char *s);
void dbg_puts(const char *s);
void dbg_hex(uint32_t v);
void dbg_dec(uint32_t v);
char *fmt_dec(char *p, uint32_t v);   /* writes digits, returns the end */
#endif
