/* О53: a .rip file drawn by apps/bbs/rip.c on the PC: ripview file.rip out.ppm [folder of its icons]; the text window with it */
#include <stdio.h>
#include <stdlib.h>
#include "bbscore.h"
#include "riptext.h"
#include "pcfiles.h"
static struct rip R;
static struct ript T;
static uint32_t mem[RIP_W * RIP_H_ / 4], clip[RIP_W * RIP_H_ / 4];
static void text(void *c, const uint8_t *b, uint32_t n) { (void)c; ript_feed(&T, b, n); }
static void before(void *c) { (void)c; ript_flush(&T); }
static void other(void *c, const char *s, int n) { (void)c; if (!ripf_command(&F, s, n)) ript_command(&T, s, n); }
int main(int argc, char **argv)
{
	FILE *f = argc == 3 || argc == 4 ? fopen(argv[1], "rb") : 0;
	uint8_t b[333];
	size_t n;
	if (!f) return 2;
	rip_init(&R, (uint8_t *)mem);
	ript_init(&T, &R, BB_CP437);
	R.text = text;
	R.before = before;
	R.other = other;
	R.clip = (uint8_t *)clip;
	pc_files(argc == 4 ? argv[3] : "/nowhere", &R);
	while ((n = fread(b, 1, sizeof b, f)) > 0) rip_feed(&R, b, (uint32_t)n);
	ript_flush(&T);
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
