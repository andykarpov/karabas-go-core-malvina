/* О63 o49bbs: apps/bbs/xfer.c against other people's programs over stdin / stdout (xfreal.py: sx and rx).
 *   xfreal recv | send  x | p  <file> */
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "xfer.h"

static FILE *f;
static void out(void *c, const uint8_t *b, uint32_t n)
{
	(void)c;
	while (n) { ssize_t k = write(1, b, n); if (k <= 0) exit(3); b += k; n -= (uint32_t)k; }
}
static int op(void *c, const char *name, uint32_t size) { (void)c; (void)size; return (f = fopen(name, "wb")) ? 0 : -1; }
static int wr(void *c, const uint8_t *b, uint32_t n) { (void)c; return fwrite(b, 1, n, f) == n ? 0 : -1; }
static int cl(void *c, int whole) { (void)c; (void)whole; return fclose(f) ? -1 : 0; }
static int32_t rd(void *c, uint32_t at, uint8_t *b, uint32_t n) { (void)c; fseek(f, (long)at, SEEK_SET); return (int32_t)fread(b, 1, n, f); }
static uint32_t ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }

int main(int argc, char **argv)
{
	static struct xf x;
	static uint8_t b[4096];
	const struct zm_io io = { out, op, wr, cl, rd, 0 };
	if (argc < 4) return 2;
	const int proto = *argv[2] == 'p' ? XF_PUNTER : XF_XMODEM;
	if (!strcmp(argv[1], "recv")) xf_recv(&x, &io, proto, argv[3], ms());
	else {
		if (!(f = fopen(argv[3], "rb"))) return 2;
		fseek(f, 0, SEEK_END);
		xf_send(&x, &io, proto, (uint32_t)ftell(f), 1, ms());
	}
	while (x.on) {
		struct pollfd p = { 0, POLLIN, 0 };
		if (poll(&p, 1, 20) > 0) {
			ssize_t n = read(0, b, sizeof b);
			if (n <= 0) { xf_gone(&x); break; }
			xf_tick(&x, ms());
			xf_feed(&x, b, (uint32_t)n);
		}
		xf_tick(&x, ms());
	}
	fprintf(stderr, "end %d type %d\n", x.why, x.type);
	return x.why == ZM_OK ? 0 : 1;
}
