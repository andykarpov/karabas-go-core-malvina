/* Malvina OS kernel (О3): the drivers' part of an interrupt. BLK: a disk transfer ended -> the signal
 * of dos's fs task (the only task that drives BLK, os/dos/fs.c). k_test_irq: a test's own "driver"
 * (ktest). */
#include "kernel.h"
#include "mv/hw.h"

__attribute__((weak)) void k_test_irq(uint16_t st) { (void)st; }

void k_driver_irq(uint16_t st)
{
	if (st & IRQ_BLK) {
		struct k_task *t = k_find(K_PUB->blk_task);
		if (t) k_signal_task(t, K_PUB->blk_mask);
	}
	k_test_irq(st);
}
