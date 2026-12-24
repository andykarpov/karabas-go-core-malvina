/* Malvina Megademo: the parts in their order, the keys, the way out. So far: Shick, part 1. */
#include <stdio.h>
#include "mega.h"

uint32_t lost;

uint32_t whole(uint32_t n)
{
	uint32_t a = mv_vram_alloc(n);
	if (a && (a >> 22) != ((a + n - 1) >> 22)) a = mv_vram_alloc(n) & ~0x3FFFFFu;   /* its end is over the edge, the one after it too: */
	if (!a) { printf("megademo: no video memory for %lu\n", (unsigned long)n); leave(); }
	return a;
}
void win(int n, int x, int y, int w, int h, uint32_t base, int stride, uint16_t ctrl)
{
	volatile hw_win_t *r = &VID_WIN[n];
	r->x = (int16_t)x; r->y = (int16_t)y; r->w = (uint16_t)w; r->h = (uint16_t)h;
	r->base = base; r->stride = (uint16_t)stride; r->ctrl = ctrl;
}
int keys(void)
{
	int r = 0;
	while (KBD_COUNT) {
		uint16_t k = KBD_DATA;
		if (k == MV_KEY_ESC) leave();
		if (k == MV_KEY_SPACE || k == MV_KEY_ENTER) r = 1;
	}
	return r;
}
void leave(void)
{
	song_stop();
	mv_irq_disable();
	SYS_TIMER = 0; SYS_IRQ_MASK = 0; SYS_IRQ_STAT = 0xFFFF;
	blt_wait();
	for (int i = 0; i < VID_NWIN; i++) VID_WIN[i].ctrl = 0;
	for (int i = 0; i < 4; i++) VID_SPR[i].ctrl = 0;
	VID_BACKCOL = 0;
	printf("megademo: frames lost %lu\n", (unsigned long)lost);
	MV_BOOT_MAGIC = 0;                      /* not "a program ended": the ROM does as after a reset */
	SYS_DEBUG = 4;                          /* the emulator stops here */
	(*(void (**)(void))0xF00004)();
	for (;;) ;
}
int main(void)
{
	mv_video_mode(MV_MODE_800x600);
	VID_BACKCOL = 0;
	part1();
	leave();
}
