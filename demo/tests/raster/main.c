/* Д0: 20 columns, every line with its own 20 colours: 12 000 colours from a palette of 256, no pixel written
 * after the start. Prints how long the kernel takes (600 lines must be 15 840 us: not one line lost). */
#include <stdio.h>
#include "mv.h"
#ifndef DELAY
#define DELAY 18                         /* 12..24 are clean on TG68K (run.sh sweep): the middle */
#endif
void raster(const uint32_t *colours, int delay);
static uint32_t col[600 * 20];
static uint8_t row[800];
static int tri(int v) { v &= 511; return v < 256 ? v : 511 - v; }
int main(void)
{
	mv_video_mode(MV_MODE_800x600);
	for (int y = 0; y < 600; y++)
		for (int x = 0; x < 20; x++) col[y * 20 + x] = (uint32_t)tri(y * 2 + x * 24) << 16 | (uint32_t)tri(y + x * 51 + 99) << 8 | (uint32_t)tri(300 - y * 3 + x * 13);
	for (int x = 0; x < 800; x++) row[x] = (uint8_t)(1 + x / 40);
	uint32_t v = mv_vram_alloc(800);
	mv_vram_write(v, row, 800);
	mv_win_t w = { .x = 0, .y = 0, .surf = { .base = v, .w = 800, .h = 600, .stride = 0 }, .fmt = MV_FMT_CLUT8, .alpha = 255, .visible = 1 };
	mv_win_set(0, &w);                     /* stride 0: one line of pixels for the whole screen */
	mv_wait_frame();
	mv_irq_disable();
	uint32_t us = 0;
	for (int i = 0; i < 2; i++) { raster(col, DELAY); us = mv_us(); raster(col, DELAY); us = mv_us() - us; }
	printf("raster: frame to frame %lu us (16579 wanted)\n", (unsigned long)us);
	for (int i = 0; i < 3; i++) raster(col, DELAY);
	return 0;
}
