/* О7.3 o7img: the reference for JPEG - the same TJpgDec (third_party/tjpgd-R0.03) built on the PC.
 *   tjref <file.jpg> <scale 0..3>   ->  "w h\n", then RGB888 rows */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tjpgd.h"

static FILE *in;
static unsigned W, H;
static unsigned char *img;

static size_t rd(JDEC *jd, uint8_t *b, size_t n)
{
	(void)jd;
	if (!b) return fseek(in, (long)n, SEEK_CUR) ? 0 : n;
	return fread(b, 1, n, in);
}

static int out(JDEC *jd, void *bm, JRECT *r)
{
	(void)jd;
	unsigned rw = r->right - r->left + 1;
	for (unsigned y = r->top; y <= r->bottom; y++)
		memcpy(img + ((size_t)y * W + r->left) * 3, (unsigned char *)bm + (size_t)(y - r->top) * rw * 3, rw * 3);
	return 1;
}

int main(int argc, char **argv)
{
	static unsigned char pool[24576];
	JDEC jd;
	if (argc < 3 || !(in = fopen(argv[1], "rb"))) return 2;
	int sc = atoi(argv[2]);
	JRESULT r = jd_prepare(&jd, rd, pool, sizeof pool, 0);
	if (r) { fprintf(stderr, "tjref: prepare %d\n", r); return 1; }
	W = jd.width >> sc; H = jd.height >> sc;
	img = calloc((size_t)W * H, 3);
	r = jd_decomp(&jd, out, (uint8_t)sc);
	if (r) { fprintf(stderr, "tjref: decomp %d\n", r); return 1; }
	printf("%u %u\n", W, H);
	fwrite(img, 3, (size_t)W * H, stdout);
	return 0;
}
