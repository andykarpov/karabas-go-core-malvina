/* Д0: prints the CPU clocks (25 MHz) of 16 longs written to the palette, VRAM and SRAM. */
#include <stdio.h>
#include "mv.h"
typedef void fn(const void *src, volatile void *dst, uint32_t turns);
fn c_empty, c_movel, c_movem, c_regs, c_word;
static uint32_t src[16], dst[16];
static uint32_t run(fn *f, volatile void *d)      /* clocks x 10 a turn */
{
	uint32_t t0 = mv_us();
	f(src, d, 200);
	return (mv_us() - t0) * 250 / 200;
}
int main(void)
{
	static const struct { const char *n; fn *f; } t[] = { { "move.l (a)+,(a)+", c_movel }, { "movem load+store", c_movem }, { "movem store only", c_regs }, { "move.w G,B only ", c_word } };
	mv_irq_disable();
	for (int i = 0; i < 4; i++) {
		unsigned p = (unsigned)run(t[i].f, (void *)0xE10400), v = (unsigned)run(t[i].f, (void *)0x800000), s = (unsigned)run(t[i].f, dst);
		printf("%s x16: palette %u.%u  vram %u.%u  sram %u.%u clocks; a line of 660 = %u colours\n", t[i].n, p / 10, p % 10, v / 10, v % 10, s / 10, s % 10, p ? 6600u * 16 / p : 0);
	}
	printf("empty loop turn %u x0.1 clocks\n", (unsigned)run(c_empty, dst));
	return 0;
}
