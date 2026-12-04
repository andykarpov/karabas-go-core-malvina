/* Malvina OS kernel (О3): the drivers' part of an interrupt. BLK: a disk transfer ended -> the signal
 * of dos's fs task (the only task that drives BLK, os/dos/fs.c). k_test_irq: a test's own "driver"
 * (ktest). */
#include "kernel.h"
#include "mv/hw.h"

__attribute__((weak)) void k_test_irq(uint16_t st) { (void)st; }

/* О4.3 INPUT: the keyboard FIFO (16 deep) is emptied at every interrupt, the mouse's counters are
 * turned into motion since the last entry; wm reads the ring (K_PUB->input). */
static struct k_input in;
static uint16_t mx, my, mw, mb;
void k_input_init(void)
{
	mx = MOUSE_X; my = MOUSE_Y; mw = MOUSE_WHEEL; mb = MOUSE_BTN;
	K_PUB->input = &in;
}
static struct k_input_ev *slot(void)
{
	uint16_t h = in.head, n = (uint16_t)((h + 1) % K_INPUT_N);
	return n == in.tail ? 0 : &in.ev[h];
}
static void put(void) { in.head = (uint16_t)((in.head + 1) % K_INPUT_N); }
static void input_irq(void)
{
	uint32_t us = SYS_US;
	while (KBD_COUNT) {
		uint16_t v = KBD_DATA;
		if (!v) break;
		struct k_input_ev *e = slot();
		if (!e) { in.lost++; continue; }
		e->type = K_IN_KEY; e->key = v; e->us = us;
		put();
	}
	uint16_t x = MOUSE_X, y = MOUSE_Y, w = MOUSE_WHEEL, b = MOUSE_BTN & 7;
	if (x != mx || y != my || w != mw || b != mb) {
		struct k_input_ev *e = slot();
		if (e) {
			e->type = K_IN_MOUSE; e->buttons = (uint8_t)b; e->us = us;
			e->dx = (int16_t)(x - mx); e->dy = (int16_t)(y - my); e->wheel = (int16_t)(w - mw);
			mx = x; my = y; mw = w; mb = b;
			put();
		}
	}
	struct k_task *t = k_find(K_PUB->input_task);
	if (t) k_signal_task(t, K_PUB->input_mask);
}

void k_driver_irq(uint16_t st)
{
	if (st & IRQ_INPUT) input_irq();
	if (st & IRQ_BLK) {
		struct k_task *t = k_find(K_PUB->blk_task);
		if (t) k_signal_task(t, K_PUB->blk_mask);
	}
	k_test_irq(st);
}
