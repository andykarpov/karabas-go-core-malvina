/* Б1.4 o7img: os/gfx/deflate.c on the PC - stdin compressed to stdout in pieces of <chunk> bytes, d1 / d2 the
 * distances tried first (imgcheck.py deflate: zlib inflates it back to the input).   dflhost <chunk> <d1> <d2> */
#include <stdio.h>
#include <stdlib.h>
#include "deflate.h"

static int32_t out(void *a, const uint8_t *p, uint32_t n) { return fwrite(p, 1, n, (FILE *)a) == n ? 0 : -1; }

int main(int argc, char **argv)
{
	static uint8_t buf[DFL_BUF], in[1 << 23];
	static uint16_t head[DFL_HASH];
	static struct dfl z;
	if (argc != 4) return 2;
	uint32_t chunk = (uint32_t)atoi(argv[1]);
	z.d1 = (uint32_t)atoi(argv[2]); z.d2 = (uint32_t)atoi(argv[3]);
	z.out = out; z.arg = stdout; z.buf = buf; z.head = head;
	size_t n = fread(in, 1, sizeof in, stdin);
	if (dfl_start(&z)) return 1;
	for (size_t k = 0; k < n; k += chunk)
		if (dfl_write(&z, in + k, (uint32_t)(n - k < chunk ? n - k : chunk))) return 1;
	return dfl_end(&z) ? 1 : 0;
}
