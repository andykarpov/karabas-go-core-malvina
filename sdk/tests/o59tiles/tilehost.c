/* О59.3 o59tiles: apps/burrow/tilecore.c with the system's inflate on the PC (ASan): an answer of tools/gate/tiles.py read as Burrow
 * reads it, then broken ones. tilehost FILE: the answer; its facts to stdout, "<slot> <w> <h> <crc>" a tile. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tilecore.h"
#include "../../os/gfx/inflate.h"

static uint8_t *z, *end;
static struct inf f;
static uint8_t raw[TC_RAW + 1];
static uint8_t info[TC_RAW];
static uint32_t ninfo;
static uint16_t px[TC_T * TC_T];
static int32_t in(void *a, uint8_t *b, uint32_t n)
{
	(void)a;
	if (n > (uint32_t)(end - z)) n = (uint32_t)(end - z);
	memcpy(b, z, n);
	z += n;
	return (int32_t)n;
}
static uint32_t crc(const uint8_t *p, uint32_t n)
{
	uint32_t c = ~0u;
	while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); }
	return ~c;
}
static int read_all(uint8_t *b, uint32_t n, int say)    /* the tiles, -1 wrong, -2 cut */
{
	uint32_t at = 4, zn, rn;
	int recs = 0;
	if (n < 4 || memcmp(b, "MVT1", 4)) return -1;
	for (;;) {
		int32_t l = tc_record(b + at, n - at, &zn, &rn);
		if (l < 0) return -1;
		if (!l) return -2;
		if (!zn) return recs - 1;
		z = b + at + 6;
		end = z + zn;
		f.in = in;
		if (inf_start(&f) || inf_read(&f, raw, rn)) return -1;
		if (!recs) {
			struct tc_info i;
			static struct tc_place pl[60];
			int np = 0;
			if (tc_info(raw, rn, &i)) return -1;
			if (say) memcpy(info, raw, ninfo = rn);
			if (say) printf("info %u %u %u %u %u %u %u %u %u %u %.*s|%.*s\n", i.seq, i.flags, i.y, i.w, i.h, i.row, i.rows, i.cols, i.no, i.sid > 0, i.ntitle, i.title, i.nurl, i.url);
			for (int k = 0; k < i.rows * i.cols; k++) { int s = tc_slot(&i, k); if (say) printf("%d%c", s, k == i.rows * i.cols - 1 ? '\n' : ' '); }
			tc_merge(pl, &np, 60, &i, -1);
			int sel = tc_merge(pl, &np, 60, &i, np - 1);     /* the same rows again: none twice, the selected one found */
			if (say) { printf("places %d %d", np, np ? sel == np - 1 || !memcmp(&pl[sel], &pl[np - 1], sizeof *pl) : 1); for (int k = 0; k < np; k++) printf(" %u,%u,%u,%u,%u", pl[k].x, pl[k].y, pl[k].w, pl[k].h, pl[k].kind); printf("\n"); }
		} else {
			int s, w, h;
			if (tc_tile(raw, rn, &s, &w, &h, px)) return -1;
			if (say) { static uint8_t be[2 * TC_T * TC_T]; for (int k = 0; k < w * h; k++) { be[2 * k] = (uint8_t)(px[k] >> 8); be[2 * k + 1] = (uint8_t)px[k]; } printf("tile %d %d %d %08x\n", s, w, h, crc(be, (uint32_t)(2 * w * h))); }
		}
		at += (uint32_t)l;
		recs++;
	}
}
static void head_broken(void)                   /* the first record with bytes changed, or cut: refused, or read inside it (ASan) */
{
	for (int k = 0; k < 4000; k++) {
		uint32_t n = k & 1 ? ninfo : (uint32_t)rand() % ninfo;
		uint8_t *d = malloc(n ? n : 1);
		struct tc_info i;
		struct tc_place p;
		int sum = 0;
		memcpy(d, info, n);
		if (n > 26) d[14 + rand() % 12] ^= (uint8_t)(1 << rand() % 8);
		if (!tc_info(d, n, &i)) {
			for (int j = 0; j < i.rows * i.cols; j++) sum += tc_slot(&i, j);
			for (int j = 0; j < i.no; j++) { tc_place(&i, j, &p); sum += p.kind; }
			for (int j = 0; j < i.ntitle; j++) sum += i.title[j];
			for (int j = 0; j < i.nurl; j++) sum += i.url[j];
			if (i.row + i.rows > TC_ROWS) abort();
		}
		if (sum == -1) puts("");
		free(d);
	}
}
int main(int argc, char **argv)
{
	FILE *h = argc > 1 ? fopen(argv[1], "rb") : 0;
	static uint8_t b[400000];
	if (!h) return 2;
	uint32_t n = (uint32_t)fread(b, 1, sizeof b, h);
	fclose(h);
	f.win = malloc(INF_WIN);
	int r = read_all(b, n, 1);
	printf("tiles %d\n", r);
	if (r < 0) return 1;
	uint8_t *c = malloc(n);
	for (uint32_t k = 0; k < n; k += n / 60 + 1) {          /* cut anywhere: "not whole yet" or wrong, never past the end (ASan) */
		uint8_t *d = malloc(k ? k : 1);
		memcpy(d, b, k);
		if (read_all(d, k, 0) >= 0) { printf("cut at %u: taken for whole\n", k); return 1; }
		free(d);
	}
	srand(59);
	for (int k = 0; k < 300; k++) {                         /* bytes changed */
		memcpy(c, b, n);
		for (int j = 0; j < 3; j++) c[rand() % (int)(k & 1 ? 40 : n)] = (uint8_t)rand();
		read_all(c, n, 0);
	}
	head_broken();
	uint8_t bad[] = { 0, 1, 0, 128, 0, 128, 0, 1, 0, 0 };  /* a tile of no pixels, a slot too far */
	int s, w, hh;
	if (!tc_tile(bad, sizeof bad, &s, &w, &hh, px)) return 1;
	free(c);
	free(f.win);
	printf("broken ones: ok\n");
	return 0;
}
