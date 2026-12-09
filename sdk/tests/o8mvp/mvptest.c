/* О8.1 o8mvp: os/gfx/mvp.c on the PC (with ASan): each picture of os/pics unpacks to the same pixels as the packer's
 * own unpacker (sdk/tools/mvp.py, the .raw beside); with "fuzz" (a small piece of a picture, fast): 4000 broken copies
 * (a byte changed, cut short, a byte added) give -1 or the right picture, never a write outside it (the buffer is
 * exactly w * h words: ASan), and hand-made streams at the edges are refused.
 *   mvptest <file.mvp> <file.raw> [fuzz]     prints "o8mvp <name> ok" lines, exit 1 on a fault */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mvp.h"

static uint8_t *slurp(const char *p, long *n)
{
	FILE *f = fopen(p, "rb");
	if (!f) { perror(p); exit(1); }
	fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
	uint8_t *b = malloc(*n ? *n : 1);
	if (fread(b, 1, *n, f) != (size_t)*n) { perror(p); exit(1); }
	fclose(f);
	return b;
}

/* a hand-made MVP1 of w x 1 with the stream s (sum computed over the pixels it should give, px) */
static int crafted(uint16_t w, const uint8_t *st, uint32_t sn, const uint16_t *px, uint32_t npx)
{
	uint8_t f[64];
	uint32_t sum = 0;
	for (uint32_t i = 0; i < npx; i++) sum = (sum << 1 | sum >> 31) + px[i];
	memcpy(f, "MVP1", 4);
	f[4] = w >> 8; f[5] = (uint8_t)w; f[6] = 0; f[7] = 1;
	f[8] = 0; f[9] = 0; f[10] = 0; f[11] = (uint8_t)sn;
	f[12] = sum >> 24; f[13] = sum >> 16; f[14] = sum >> 8; f[15] = (uint8_t)sum;
	memcpy(f + MVP_HEAD, st, sn);
	uint16_t *o = malloc(w * 2u);
	int r = mvp_unpack(f, MVP_HEAD + sn, o);
	free(o);
	return r;
}

static int edges(void)
{
	int bad = 0;
	static const uint16_t p4[] = { 1, 2, 1, 2 }, p5[] = { 1, 2, 3, 4, 5 };
	{ static const uint8_t s[] = { 1, 0, 1, 0, 2, 0x80, 0, 1 }; if (crafted(4, s, sizeof s, p4, 4)) { printf("o8mvp edges: a good stream refused: WRONG\n"); bad++; } }
	{ static const uint8_t s[] = { 4, 0, 1, 0, 2, 0, 3, 0, 4, 0, 5 }; if (!crafted(4, s, sizeof s, p5, 5)) { printf("o8mvp edges: a literal past the picture taken: WRONG\n"); bad++; } }
	{ static const uint8_t s[] = { 4, 0, 1, 0, 2, 0, 3, 0, 4 }; if (!crafted(5, s, sizeof s, p5, 4)) { printf("o8mvp edges: a literal past the stream taken: WRONG\n"); bad++; } }
	{ static const uint8_t s[] = { 1, 0, 1, 0, 2, 0x81, 0, 1 }; if (!crafted(4, s, sizeof s, p4, 4)) { printf("o8mvp edges: a copy past the picture taken: WRONG\n"); bad++; } }
	{ static const uint8_t s[] = { 1, 0, 1, 0, 2, 0x80, 0, 2 }; if (!crafted(4, s, sizeof s, p4, 4)) { printf("o8mvp edges: a copy from before the start taken: WRONG\n"); bad++; } }
	{ static const uint8_t s[] = { 1, 0, 1, 0, 2, 0x80, 0 }; if (!crafted(4, s, sizeof s, p4, 4)) { printf("o8mvp edges: a copy past the stream taken: WRONG\n"); bad++; } }
	{ static const uint8_t s[] = { 1, 0, 1, 0, 2 }; if (!crafted(4, s, sizeof s, p4, 2)) { printf("o8mvp edges: a short picture taken: WRONG\n"); bad++; } }
	if (!bad) printf("o8mvp edges: 7 hand-made streams ok\n");
	return bad;
}

static uint32_t rnd = 12345;
static uint32_t next(void) { rnd = rnd * 1103515245u + 12345u; return rnd >> 8; }

int main(int argc, char **argv)
{
	if (argc != 3 && argc != 4) return 2;
	long n, rn;
	uint8_t *f = slurp(argv[1], &n), *raw = slurp(argv[2], &rn);
	uint16_t w, h;
	int bad = 0;
	if (mvp_info(f, (uint32_t)n, &w, &h) || (long)w * h * 2 != rn) { printf("o8mvp %s: header WRONG\n", argv[1]); return 1; }
	uint32_t px = (uint32_t)w * h;
	uint16_t *ref = malloc(px * 2), *out = malloc(px * 2);
	for (uint32_t i = 0; i < px; i++) ref[i] = (uint16_t)(raw[2 * i] << 8 | raw[2 * i + 1]);
	if (mvp_unpack(f, (uint32_t)n, out) || memcmp(out, ref, px * 2)) { printf("o8mvp %s: unpack WRONG\n", argv[1]); bad++; }
	else printf("o8mvp %s: %u x %u = the packer's pixels ok\n", argv[1], w, h);
	if (argc == 4) bad += edges();
	int refused = 0, same = 0, copies = argc == 4 ? 4000 : 0;
	for (int k = 0; k < copies; k++) {
		long m = n + 1;
		uint8_t *g = malloc(m);
		memcpy(g, f, n);
		int kind = k % 4;
		if (kind == 0 || kind == 1) g[MVP_HEAD + next() % (n - MVP_HEAD)] ^= (uint8_t)(1 + next() % 255), m = n;   /* the stream */
		else if (kind == 2) m = MVP_HEAD + next() % (n - MVP_HEAD);                                               /* cut */
		else { long at = MVP_HEAD + next() % (n - MVP_HEAD); memmove(g + at + 1, g + at, n - at); g[at] = (uint8_t)next(); }
		if (kind == 2 || kind == 3) {            /* the header's size made to match, else it is refused at once */
			uint32_t s = (uint32_t)(m - MVP_HEAD);
			g[8] = s >> 24; g[9] = s >> 16; g[10] = s >> 8; g[11] = s;
		}
		uint16_t *o = malloc(px * 2);
		int r = mvp_unpack(g, (uint32_t)m, o);
		if (r == 0 && memcmp(o, ref, px * 2)) { printf("o8mvp %s: broken copy %d (kind %d) taken as good: WRONG\n", argv[1], k, kind); bad++; }
		if (r) refused++; else same++;
		free(o); free(g);
	}
	if (copies) printf("o8mvp %s: %d broken copies: %d refused, %d the same picture, none written outside ok\n", argv[1], copies, refused, same);
	f[3] = '2';
	if (mvp_unpack(f, (uint32_t)n, out) != -1) { printf("o8mvp: MVP2 taken: WRONG\n"); bad++; }
	free(f); free(raw); free(ref); free(out);
	return bad != 0;
}
