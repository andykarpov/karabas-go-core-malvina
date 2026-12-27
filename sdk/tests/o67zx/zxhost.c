/* О67: zxpic.c on the PC: zxhost <file> [name] -> "w h twice" and the rows as RGB565 (big endian) to stdout; exit 2: not such a picture */
#include <stdio.h>
#include <stdlib.h>
#include "zxpic.h"
int main(int c, char **v)
{
	FILE *f = fopen(v[1], "rb");
	if (!f) return 1;
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	rewind(f);
	uint32_t n = size > (long)ZX_FILE_MAX ? ZX_FILE_MAX : (uint32_t)size;
	uint8_t *d = malloc(n ? n : 1);         /* exactly: a sanitizer sees a byte over */
	if (fread(d, 1, n, f) != n) return 1;
	fclose(f);
	struct zx_pic *p = malloc(sizeof *p);
	int ok = zx_open(p, c > 2 ? v[2] : v[1], d, n, (uint32_t)size);
	if (ok) {
		printf("%d %d %d\n", p->w, p->h, p->twice);
		uint16_t *r = malloc(p->w * 2u);
		for (uint32_t y = 0; y < p->h; y++) {
			zx_row(p, y, r);
			for (uint32_t x = 0; x < p->w; x++) { putchar(r[x] >> 8); putchar(r[x] & 255); }
		}
		free(r);
	}
	free(d); free(p);
	return ok ? 0 : 2;
}
