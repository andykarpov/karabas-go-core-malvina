/* О52 o49bbs: apps/bbs/zmodem.c against real programs, sz and rz (lrzsz), over stdin / stdout (zmreal.py runs both).
 *   zmreal recv <dir>      zmreal send <file> <name> */
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "zmodem.h"

static const char *dir;
static FILE *f;
static void out(void *c, const uint8_t *b, uint32_t n)
{
	(void)c;
	while (n) { ssize_t k = write(1, b, n); if (k <= 0) exit(3); b += k; n -= (uint32_t)k; }
}
static int op(void *c, const char *name, uint32_t size)
{
	char n[ZM_NAME], p[500];
	(void)c;
	zm_name(n, sizeof n, name);
	snprintf(p, sizeof p, "%s/%s", dir, n);
	fprintf(stderr, "file %s %u\n", n, (unsigned)size);
	return (f = fopen(p, "wb")) ? 0 : -1;
}
static int wr(void *c, const uint8_t *b, uint32_t n) { (void)c; return fwrite(b, 1, n, f) == n ? 0 : -1; }
static int cl(void *c, int whole) { (void)c; (void)whole; return fclose(f) ? -1 : 0; }
static int32_t rd(void *c, uint32_t at, uint8_t *b, uint32_t n) { (void)c; fseek(f, (long)at, SEEK_SET); return (int32_t)fread(b, 1, n, f); }
static uint32_t ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }

int main(int argc, char **argv)
{
	static struct zm z;
	static uint8_t b[4096];
	const struct zm_io io = { out, op, wr, cl, rd, 0 };
	uint32_t left = 0;
	if (argc < 3) return 2;
	dir = argv[2];
	if (!strcmp(argv[1], "recv")) zm_start(&z, &io, ZM_RECV, ms());
	else {
		if (!(f = fopen(argv[2], "rb"))) return 2;
		fseek(f, 0, SEEK_END);
		zm_send(&z, &io, argv[3], (uint32_t)ftell(f), 1700000000, ms());
	}
	while (z.on) {
		struct pollfd p = { 0, POLLIN, 0 };
		int more = zm_pump(&z);
		if (poll(&p, 1, more ? 0 : 20) > 0) {
			ssize_t n = read(0, b, sizeof b);
			if (n <= 0) { zm_gone(&z); break; }
			zm_tick(&z, ms());
			left = (uint32_t)n - zm_feed(&z, b, (uint32_t)n);
			if (left) fprintf(stderr, "left %u: %02x\n", (unsigned)left, b[(uint32_t)n - left]);
		}
		zm_tick(&z, ms());
	}
	fprintf(stderr, "end %d files %d errors %d\n", z.why, z.files, z.errs);
	return z.why == ZM_OK ? 0 : 1;
}
