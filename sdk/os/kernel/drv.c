/* Malvina OS kernel (О3): the drivers' part of an interrupt. BLK: a disk transfer ended -> the signal
 * of dos's fs task (the only task that drives BLK, os/dos/fs.c). k_test_irq: a test's own "driver"
 * (ktest). */
#include "kernel.h"
#include "mv/hw.h"

__attribute__((weak)) void k_test_irq(uint16_t st) { (void)st; }

/* О4.3 INPUT: the keyboard FIFO (16 deep) is emptied at every interrupt, the mouse's counters are
 * turned into motion since the last entry; wm reads the ring (K_PUB->input). */
static struct k_input in;
static uint16_t mx, my, mw, mb;        /* the counters as the last entry left them */
static uint16_t pmx, pmy;               /* as the pointer took them (it moves even when the ring is full) */
static uint16_t joy_was[3];             /* О25: the pads and the buttons as the last entries told them */
static uint16_t joy_now(int p) { return p < 2 ? JOY_REG(p) & 0x1FFF : BTN_REG & 0x3F; }
void k_input_init(void)
{
	mx = MOUSE_X; my = MOUSE_Y; mw = MOUSE_WHEEL; mb = MOUSE_BTN;
	pmx = mx; pmy = my;
	in.pos = 400u << 16 | 300;
	if (FEAT(FEAT_JOY | FEAT_BTN)) for (int p = 0; p < 3; p++) joy_was[p] = joy_now(p);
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
	K_PUB->input_us = us;
	while (KBD_COUNT) {
		uint16_t v = KBD_DATA;
		if (!v) break;
		struct k_input_ev *e = slot();
		if (!e) { in.lost++; continue; }
		e->type = K_IN_KEY; e->key = v; e->us = us;
		put();
	}
	uint16_t x = MOUSE_X, y = MOUSE_Y, w = MOUSE_WHEEL, b = MOUSE_BTN & 7;
	uint32_t sc = in.screen, p = in.pos;
	int32_t px = (int32_t)(p >> 16), py = (int32_t)(p & 0xFFFF);
	if (sc) {                               /* О4.5: the pointer, clamped to the screen */
		int32_t sw = (int32_t)(sc >> 16), sh = (int32_t)(sc & 0xFFFF);
		px += (int16_t)(x - pmx); py += (int16_t)(y - pmy);
		px = px < 0 ? 0 : px >= sw ? sw - 1 : px;
		py = py < 0 ? 0 : py >= sh ? sh - 1 : py;
		in.pos = (uint32_t)px << 16 | (uint32_t)py;   /* one long: VBL may read it any time */
	}
	pmx = x; pmy = y;
	if (x != mx || y != my || w != mw || b != mb) {
		struct k_input_ev *e = slot();
		if (e) {
			e->type = K_IN_MOUSE; e->buttons = (uint8_t)b; e->us = us;
			e->dx = (int16_t)(x - mx); e->dy = (int16_t)(y - my); e->wheel = (int16_t)(w - mw);
			e->x = (int16_t)px; e->y = (int16_t)py;
			mx = x; my = y; mw = w; mb = b;
			put();
		}
	}
	if (FEAT(FEAT_JOY | FEAT_BTN)) for (int i = 0; i < 3; i++) {
		uint16_t v = joy_now(i);
		struct k_input_ev *e;
		if (v == joy_was[i] || !(e = slot())) continue;   /* full: told at the next change (mv_joy reads the register) */
		e->type = K_IN_JOY; e->buttons = (uint8_t)i; e->key = v; e->us = us;
		joy_was[i] = v;
		put();
	}
	struct k_task *t = k_find(K_PUB->input_task);
	if (t) k_signal_task(t, K_PUB->input_mask);
}

/* О4.5 VBL: sprite 0 and the dragged layer from the pointer; written at the start of the blanking, they are
 * latched at its end and shown in the next frame */
static void vbl_irq(void)
{
	uint32_t t0 = SYS_US;
	uint32_t p = in.pos, c = in.cur, d = in.drag;
	int16_t px = (int16_t)(p >> 16), py = (int16_t)(p & 0xFFFF);
	volatile hw_spr_t *s = &VID_SPR[0];
	if (c & 0x80000000u) {
		const struct k_cursor *k = &in.ctab[c & (K_CUR_N - 1)];
		s->base = k->base;
		s->x = (int16_t)(px - k->hx);
		s->y = (int16_t)(py - k->hy);
		s->ctrl = 1;
	} else s->ctrl = 0;
	if (d & 0x80000000u) {
		volatile hw_win_t *w = &VID_WIN[(d >> 24) & 7];
		int16_t y = (int16_t)(py - (int16_t)(d & 0xFFF));
		uint32_t lim = in.dlim;
		if (lim & 0x80000000u) {
			int16_t lo = (int16_t)(lim & 0xFFF), hi = (int16_t)((lim >> 16) & 0xFFF);
			if (y > hi) y = hi;
			if (y < lo) y = lo;
		}
		w->x = (int16_t)(px - (int16_t)((d >> 12) & 0xFFF));
		w->y = y;
	}
	k_diag_vbl();
	in.vbls++;
	in.vbl_us += SYS_US - t0;
	uint16_t l = VID_LINE;                  /* still in the blanking: the writes above are latched at its end */
	if (!(l & 0x8000)) in.vbl_late++;
	else if ((l & 0x7FFF) > in.vbl_line_max) in.vbl_line_max = l & 0x7FFF;
}

void k_driver_irq(uint16_t st)
{
	if (st & IRQ_INPUT) input_irq();
	if (st & IRQ_VBL) vbl_irq();
	if (st & IRQ_BLK) {
		struct k_task *t = k_find(K_PUB->blk_task);
		if (t) k_signal_task(t, K_PUB->blk_mask);
	}
	if (st & IRQ_BLIT) {                    /* Б2.3: the blitter ended; on only while a task waits (gfx blt_wait) */
		SYS_IRQ_MASK &= (uint16_t)~IRQ_BLIT;
		for (int w = 0; w < 2; w++) {
			uint32_t m = K_PUB->blit_wait[w];
			K_PUB->blit_wait[w] = 0;
			for (int b = 0; m; b++, m >>= 1) {
				if (!(m & 1)) continue;
				struct k_task *t = &K_PUB->tasks[w * 32 + b];
				if (t->state != T_FREE && t->state != T_DONE) k_signal_task(t, K_SIG_BLIT);
			}
		}
		K_PUB->blit_irqs++;
	}
	if (st & IRQ_SND) {                     /* О7.1: a voice below LOW (os/snd's task) */
		struct k_task *t = k_find(K_PUB->snd_task);
		if (t) k_signal_task(t, K_PUB->snd_mask);
	}
	if (st & IRQ_NET) {                     /* Н1.2: bytes from the ESP8266: the net task drains them, then IRQ_NET again */
		SYS_IRQ_MASK &= (uint16_t)~IRQ_NET;
		struct k_task *t = k_find(K_PUB->net_task);
		if (t) k_signal_task(t, K_PUB->net_mask);
	}
	if (st & IRQ_LINK) {                    /* О25: a level: each queue's enable off until its task has read it */
		uint16_t on = LINK_CTRL;
		if ((on & 1) && LINK_MIDI_COUNT) {
			link_ctrl_off(1);
			struct k_task *t = k_find(K_PUB->midi_task);
			if (t) k_signal_task(t, K_PUB->midi_mask);
		}
		if ((on & 2) && LINK_SER_COUNT) {
			link_ctrl_off(2);
			struct k_task *t = k_find(K_PUB->ser_task);
			if (t) k_signal_task(t, K_SIG_STREAM);
		}
	}
	k_test_irq(st);
}
