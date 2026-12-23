/* О53: a .rip file drawn by apps/bbs/rip.c on the PC: ripview file.rip out.ppm; what is no RIPscrip goes to stderr */
#include <stdio.h>
#include <stdlib.h>
#include "rip.h"
static struct rip R;
static uint32_t mem[RIP_W * RIP_H_ / 4], clip[RIP_W * RIP_H_ / 4];
static void text(void *c, const uint8_t *b, uint32_t n) { (void)c; fwrite(b, 1, n, stderr); }
int main(int argc, char **argv)
{
	FILE *f = argc == 3 ? fopen(argv[1], "rb") : 0;
	uint8_t b[333];
	size_t n;
	if (!f) return 2;
	rip_init(&R, (uint8_t *)mem);
	R.text = text;
	R.clip = (uint8_t *)clip;
	while ((n = fread(b, 1, sizeof b, f)) > 0) rip_feed(&R, b, (uint32_t)n);
	fclose(f);
	if (!(f = fopen(argv[2], "wb"))) return 2;
	fprintf(f, "P6 %d %d 255\n", RIP_W, RIP_H_);
	for (int i = 0; i < RIP_W * RIP_H_; i++) {
		uint32_t c = rip_rgb(R.pal[R.pic[i] & 15]);
		uint8_t p[3] = { (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c };
		fwrite(p, 1, 3, f);
	}
	return fclose(f) ? 2 : 0;
}
