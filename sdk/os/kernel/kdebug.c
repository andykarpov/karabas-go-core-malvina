/* Malvina OS kernel (О1): output to the debug console (SYS.DEBUG: the emulator's stdout, the board's
 * USB serial through the MCU), %d %u %x %08x %s %c only; memset / memcpy. No libc in the kernel.
 *
 * О2: on the board SYS.DEBUG fills a 256-byte FIFO of kg_mcu2 (port 0) that the MCU empties when it
 * gets to it, and the CPU cannot see it full (PORT_IN_FULL is not wired: the hardware is frozen). A
 * burst (a crash dump) lost bytes. So the text goes into a ring here, and the tick sends at most
 * K_DEBUG_PER_TICK bytes of it; only a halt or a panic empties it at once (at the same pace, waiting
 * on SYS.US). A full ring drops the new text and says how much later. The emulator models the FIFO
 * with --debug-fifo MS (the OS tests run with it). */
#include <stdarg.h>
#include "kernel.h"
#include "mv/hw.h"

#define RING 4096
static char ring[RING];
static uint32_t head, tail, lost;       /* head: next write, tail: next out; interrupts masked */

static void put(char c)
{
	if (((head + 1) & (RING - 1)) == tail) { lost++; return; }
	ring[head] = c;
	head = (head + 1) & (RING - 1);
}
static void out(char c) { if (!lost) put(c); else lost++; }   /* after a loss: drop until it is told */

static void puts_raw(const char *s) { while (*s) put(*s++); }

/* the tick (interrupts masked): send up to n bytes */
void k_debug_drain(uint32_t n)
{
	while (n--) {
		if (head == tail) {
			if (!lost) return;
			char b[12];                     /* the ring is empty: tell the loss */
			int k = 0;
			uint32_t v = lost;
			do { b[k++] = (char)('0' + v % 10); v /= 10; } while (v);
			puts_raw("\n[DEBUG: ");
			while (k) put(b[--k]);
			puts_raw(" bytes lost]\n");
			lost = 0;
			continue;
		}
		SYS_DEBUG = (uint8_t)ring[tail];
		tail = (tail + 1) & (RING - 1);
	}
}

/* a task's line (__mv_kdebug): whole, or MV_EAGAIN while the ring has no room for it (exec waits
 * a tick and asks again: the text of tasks is never dropped); a line longer than half the ring goes
 * as it can */
int32_t k_debug_line(const char *s)
{
	uint32_t n = 0;
	while (s[n]) n++;
	uint16_t sr = k_lock();
	uint32_t room = (tail - head - 1) & (RING - 1);
	if ((n > room || lost) && n <= RING / 2) { k_unlock(sr); return MV_EAGAIN; }   /* lost: the ring drops until it tells */
	while (*s) out(*s++);
	k_unlock(sr);
	return 0;
}

/* room for n bytes of the kernel's own report: sent now at the console's pace if needed */
void k_debug_room(uint32_t n)
{
	uint16_t sr = k_lock();
	while (((tail - head - 1) & (RING - 1)) < n || lost) {
		k_debug_drain(K_DEBUG_PER_TICK);
		uint32_t t = SYS_US;
		while (SYS_US - t < K_TICK_US) ;
	}
	k_unlock(sr);
}

/* a halt, a panic (interrupts masked): everything, at the pace of the tick */
void k_debug_flush(void)
{
	while (head != tail || lost) {
		k_debug_drain(K_DEBUG_PER_TICK);
		uint32_t t = SYS_US;
		while (SYS_US - t < K_TICK_US) ;
	}
}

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
