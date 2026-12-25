/* The Lora, a remake of The Lyra II Megademo (E.S.I., 1991): the parts in their order, the keys, the way out. */
#include "lora.h"
uint32_t lost, tick60; static uint32_t seen, began; static uint32_t worst; static int now_part, skip;
void fresh(void) { skip = 2; }
uint8_t held[256]; int pressed;

uint32_t whole(uint32_t n)
{
	uint32_t a = mv_vram_alloc(n);
	if (a && (a >> 22) != ((a + n - 1) >> 22)) a = mv_vram_alloc(n) & ~0x3FFFFFu;
	if (!a) { printf("lora: no video memory for %lu\n", (unsigned long)n); leave(); }
	return a;
}
void win(int n, int x, int y, int w, int h, uint32_t base, int stride, uint16_t ctrl)
{
	volatile hw_win_t *r = &VID_WIN[n];
	r->x = (int16_t)x; r->y = (int16_t)y; r->w = (uint16_t)w; r->h = (uint16_t)h; r->base = base; r->stride = (uint16_t)stride; r->ctrl = ctrl;
}
void sprite(int n, int x, int y, uint32_t base) { VID_SPR[n].x = (int16_t)x; VID_SPR[n].y = (int16_t)y; VID_SPR[n].base = base; VID_SPR[n].ctrl = base != 0; }
int keys(void)
{
	int r = 0;
	while (KBD_COUNT) {
		uint16_t k = KBD_DATA; int c = k & 0xFF; held[c] = !(k & 0x8000); if (!held[c]) continue;
		if (c == MV_KEY_ESC) leave();
		pressed = c; if (c == MV_KEY_SPACE || c == MV_KEY_ENTER) r = 1;
	}
	return r;
}
static void dark(void)
{
	blt_wait();
	for (int i = 0; i < VID_NWIN; i++) VID_WIN[i].ctrl = 0;
	for (int i = 0; i < 4; i++) VID_SPR[i].ctrl = 0;
	VID_BACKCOL = 0;
}
static void say(void) { if (now_part) printf("part %d: lost %lu, worst %lu us, %lu frames\n", now_part, (unsigned long)lost, (unsigned long)worst, (unsigned long)tick60); }
void leave(void)
{
	song_stop(); mv_irq_disable(); SYS_TIMER = 0; SYS_IRQ_MASK = 0; SYS_IRQ_STAT = 0xFFFF; dark(); say();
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
uint16_t argb4(uint32_t c, int a) { return (uint16_t)(a << 12 | (((c >> 16 & 255) * 15 + 120) >> 8) << 8 | (((c >> 8 & 255) * 15 + 120) >> 8) << 4 | ((c & 255) * 15 + 120) >> 8); }
uint32_t frame_us(void) { return began; }
void show(void)
{
	blt_wait();
	uint32_t us = SYS_US - began; if (tick60 > 2 && us > worst && !skip) worst = us;
	mv_wait_frame(); began = SYS_US;
	uint32_t f = SYS_FRAME; if (skip) skip--; else if (tick60 && f - seen > 1) lost += f - seen - 1;
	seen = f; tick60++;
}
void blt(int cmd, uint32_t src, int ss, uint32_t dst, int ds, int w, int h)
{
	if (w <= 0 || h <= 0) return;
	blt_wait(); BLT_SRC = src; BLT_DST = dst; BLT_SSTRIDE = (uint16_t)ss; BLT_DSTRIDE = (uint16_t)ds; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h; BLT_CMD = (uint16_t)cmd;
}
void fill(uint32_t dst, int ds, int w, int h, uint32_t rgb) { blt_wait(); BLT_COLOR = 0xFF000000 | rgb; BLT_DST = dst; BLT_DSTRIDE = (uint16_t)ds; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h; BLT_CMD = BLT_FILL; }
#ifndef PART
#define PART 1
#endif
#ifndef LAST
#define LAST 9
#endif
int main(void)
{
	static void (*const part[])(void) = { PARTS };
	mv_video_mode(MV_MODE_800x600); VID_BACKCOL = 0;
	for (int i = PART; i <= LAST; i++) {
		now_part = i; lost = worst = tick60 = 0; uint32_t t = SYS_US; printf("part %d\n", i); (void)t;
		part[i - 1]();
		song_stop(); dark(); mv_wait_frame(); mv_wait_frame(); say(); mv_vram_free_all();
	}
	now_part = 0; leave();
}
