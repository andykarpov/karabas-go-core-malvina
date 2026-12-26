/* Malvina's tech demo: the order of the parts, the keys, the way out. */
#include <stdio.h>
#include <string.h>
#include "demo.h"
#include "part3.h"

uint32_t lost;

void leave(void)
{
	mv_irq_disable();
	music_reset();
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

#if defined TEST && (PART == 3 || PART == 4)
extern const uint32_t img[];             /* tests/img.S: gen.c's pictures and tables made on the PC */
void img_in(void)
{
	const uint32_t *s = img;
	const struct { uint32_t at, n; } p[3] = { { plasma_at, PW * PH }, { tunnel_at, PW * PH }, { shade_at, SHW * SHH * 2 } };
	for (int i = 0; i < 3; i++) {
		if (i == (PART == 3)) { s += p[i].n / 4; continue; }     /* the other picture is not shown */
		vram_at(p[i].at);
		volatile uint32_t *d = (volatile uint32_t *)VRAM(p[i].at);
		for (uint32_t k = p[i].n / 16; k; k--) { *d++ = *s++; *d++ = *s++; *d++ = *s++; *d++ = *s++; }
	}
	memcpy(hue_tab, s, sizeof hue_tab); memcpy(tex, s + sizeof hue_tab / 4, sizeof tex);
}
#endif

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
	lang_read();
	mv_video_mode(MV_MODE_800x600);
	mv_irq_disable();
	VID_BACKCOL = 0;
	music_reset();
	tables();
#if defined TEST && PART == 5            /* gen.c's steps, each alone: clocks, the call included; a line of part 2 has ~400 */
	static struct { void (*f)(void); uint32_t n, sum, max; } s[16];
	gen_start();
	for (int i = 0; i < 4500; i++) {
		void (*f)(void) = gen_job;
		int k = 0;
		while (s[k].f && s[k].f != f) k++;
		uint32_t t = SYS_US; f(); t = SYS_US - t;
		s[k].f = f; s[k].n++; s[k].sum += t; if (t > s[k].max) s[k].max = t;
	}
	for (int k = 0; s[k].f; k++) printf("step %06lX: %lu, %lu clocks, at most %lu\n", (unsigned long)s[k].f, (unsigned long)s[k].n, (unsigned long)(s[k].sum * 25 / s[k].n), (unsigned long)s[k].max * 25);
#endif
#if !defined TEST || PART == 1
	part_tape();
#endif
#if !defined TEST || PART == 2
	part_bars();
#endif
#if defined TEST && (PART == 3 || PART == 4)
	gen_start(); img_in();
#endif
#if !defined TEST || PART == 3
	part_plasma();
#endif
#if !defined TEST || PART == 4
	part_tunnel();
#endif
#if !defined TEST || PART == 6
	part_bobs();
#endif
#if !defined TEST || PART >= 7
	part_solid();
#endif
	leave();
}
