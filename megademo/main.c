/* Malvina Megademo: the parts in their order, the keys, the way out. So far: Shick, all its 8 parts. */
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
int key_op, key_qa;
int keys(void)
{
	int r = 0;
	while (KBD_COUNT) {
		uint16_t k = KBD_DATA;
		if (k == MV_KEY_ESC) leave();
		if ((k & 0x7FFF) == MV_KEY_A + 'O' - 'A' || (k & 0x7FFF) == MV_KEY_A + 'P' - 'A') { int w = (k & 0x7FFF) == MV_KEY_A + 'P' - 'A' ? 1 : -1; if (!(k & 0x8000)) key_op = w; else if (key_op == w) key_op = 0; }
		if ((k & 0x7FFF) == MV_KEY_A + 'Q' - 'A' || (k & 0x7FFF) == MV_KEY_A) { int w = (k & 0x7FFF) == MV_KEY_A ? -1 : 1; if (!(k & 0x8000)) key_qa = w; else if (key_qa == w) key_qa = 0; }
#ifdef LEADS                                 /* part 1's lead by ear: 1 saw, 2 quieter, 3 polysynth, 4 square, 5 calliope, 6 flute, 7 brass */
		extern void song_lead(int k);
		if (k >= MV_KEY_1 && k < MV_KEY_1 + 7) song_lead(k - MV_KEY_1);
#endif
		if (k == MV_KEY_SPACE) r = 1;
		if (k == MV_KEY_ENTER && !r) r = 2;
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
uint32_t mix(uint32_t a, uint32_t b, int f)
{
	uint32_t r = 0;
	for (int s = 16; s >= 0; s -= 8) r |= (uint32_t)(((int)(a >> s & 255) * (256 - f) + (int)(b >> s & 255) * f) >> 8) << s;
	return r;
}
uint16_t argb4(uint32_t c, int a)
{
	return (uint16_t)(a << 12 | (((c >> 16 & 255) * 15 + 120) >> 8) << 8 | (((c >> 8 & 255) * 15 + 120) >> 8) << 4 | ((c & 255) * 15 + 120) >> 8);
}
void glyph(uint32_t at, uint32_t stride, const uint8_t *s, int w, int h, const uint16_t (*ink)[16])
{
	vram_at(at);
	for (; h; h--, at += stride, ink++) {
		volatile uint16_t *d = (volatile uint16_t *)VRAM(at);
		const uint16_t *c = *ink;
		for (int i = 0; i < w; i += 2, s++, d += 2) {
			if (!*s) continue;
			int a = *s >> 4, b = *s & 15;            /* an outline does not go over the letter before */
			if (a && (a > 7 || !d[0])) d[0] = c[a];
			if (b && (b > 7 || !d[1])) d[1] = c[b];
		}
	}
}
static void next(void)                       /* between the parts: dark and silent */
{
	song_stop();
	blt_wait();
	for (int i = 0; i < VID_NWIN; i++) VID_WIN[i].ctrl = 0;
	for (int i = 0; i < 4; i++) VID_SPR[i].ctrl = 0;
	mv_wait_frame(); mv_wait_frame();
	mv_vram_free_all();
}
int main(void)
{
	mv_video_mode(MV_MODE_800x600);
	VID_BACKCOL = 0;
#ifndef PART
#define PART 0
#endif
	if (PART <= 1) { part1(); next(); }
	if (PART <= 2) { part2(); next(); }
	if (PART <= 3) { part3(); next(); }
	if (PART <= 4) { part4(); next(); }
	if (PART <= 5) { part5(); next(); }
	if (PART <= 6) { part6(); next(); }
	if (PART <= 7) { part7(); next(); }
	part8();
	leave();
}
