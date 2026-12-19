/* Malvina's tech demo: the order of the parts, the keys, the way out. */
#include <stdio.h>
#include "demo.h"

uint32_t lost;

void leave(void)
{
	SND_THRESH = 0; SND_CTRL = SND_FLUSH;
	SYS_TIMER = 0; SYS_IRQ_MASK = 0; SYS_IRQ_STAT = 0xFFFF;
	while (BLT_STATUS & 1) ;
	for (int i = 0; i < VID_NWIN; i++) VID_WIN[i].ctrl = 0;
	VID_BACKCOL = 0;
	printf("demo: lines lost %lu, sound gaps %u\n", (unsigned long)lost, SND_UNDERRUN);
	MV_BOOT_MAGIC = 0;                      /* not "a program ended": the ROM does as after a reset */
	SYS_DEBUG = 4;                          /* the emulator stops here */
	(*(void (**)(void))0xF00004)();
	for (;;) ;
}

int keys(void)
{
	int r = 0;
	while (KBD_COUNT) {
		uint16_t k = KBD_DATA;
		if ((uint8_t)k == 0x29 && !(k & 0x8000)) leave();
		if (k == 0x2C || k == 0x28) r = 1;
	}
	return r;
}

void win(int n, int x, int y, int w, int h, uint32_t base, int stride, int on)
{
	volatile hw_win_t *r = &VID_WIN[n];
	r->x = (int16_t)x; r->y = (int16_t)y; r->w = (uint16_t)w; r->h = (uint16_t)h;
	r->base = base; r->stride = (uint16_t)stride;
	r->ctrl = on ? WIN_EN | WIN_CLUT8 | WIN_ALPHA(255) : 0;
}

void vram_at(uint32_t a) { VID_VRAM_BANK = (uint16_t)(a >> 22); }

void shot(int frame)
{
#ifdef TEST
	printf("EMU SHOTS 1 build/f%d\n", frame);
#else
	(void)frame;
#endif
}

int main(void)
{
	mv_video_mode(MV_MODE_800x600);
	mv_irq_disable();
	VID_BACKCOL = 0;
#if PART != 2
	part_tape();
#endif
#if !defined TEST || PART != 1
	part_bars();
#endif
	leave();
}
