/* Interrupts: a 1 kHz TIMER handler and the VBL (frame) handler counting for one second. */
#include <stdio.h>
#include "mv.h"

static volatile uint32_t ticks, frames;
static void on_timer(void) { ticks++; }
static void on_vbl(void) { frames++; }

int main(void)
{
	mv_timer(1000, on_timer);
	mv_irq_set(MV_IRQ_VBL, on_vbl);
	uint32_t t0 = mv_us();
	while (mv_us() - t0 < 1000000) ;
	mv_timer(0, 0);
	mv_irq_set(MV_IRQ_VBL, 0);
	printf("1 s: timer %s, frames %s\n", ticks >= 998 && ticks <= 1000 ? "~1000" : "wrong",
	       frames >= 59 && frames <= 61 ? "~60" : "wrong");
	return 0;
}
