/* gen.c on the PC: the plasma, the tunnel, the shade, the two tables -> build/img.bin, big-endian as in the machine */
#include <stdio.h>
#include <stdlib.h>
#include "../part3.h"
uint8_t *host_vram;
static uint32_t top;
uint32_t mv_vram_alloc(uint32_t n) { uint32_t a = top; top += n; return a; }
void vram_at(uint32_t a) { (void)a; }
static void swap2(uint8_t *p, size_t n) { for (size_t i = 0; i < n; i += 2) { uint8_t t = p[i]; p[i] = p[i + 1]; p[i + 1] = t; } }
static void be32(const uint32_t *p, size_t n) { while (n--) { uint32_t v = *p++; putchar(v >> 24); putchar(v >> 16 & 255); putchar(v >> 8 & 255); putchar(v & 255); } }
int main(void)
{
	host_vram = aligned_alloc(64, 1 << 22);
	tables(); gen_start();
	long n = 0;
	while (!gen_ready) { gen_job(); n++; }
	fprintf(stderr, "gen: %ld steps, %ld frames of part 2 at 370 a frame\n", n, n / 370);
	uint32_t a = PW * PH * 2, b = SHW * SHH * 2;
	swap2(host_vram, a);                             /* written by 16 bits */
	fwrite(host_vram, 1, a, stdout);
	be32((uint32_t *)(host_vram + a), b / 4);        /* by 32 */
	be32(&hue_tab[0][0][0], 64 * 256); be32(&tex[0][0], 128 * 128);
	return 0;
}
