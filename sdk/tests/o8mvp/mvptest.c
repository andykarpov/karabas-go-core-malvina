/* О8.1 o8mvp: os/gfx/mvp.c on the PC (with ASan): each picture of os/pics unpacks to the same pixels as the packer's
 * own unpacker (sdk/tools/mvp.py, the .raw beside); with "fuzz" (a small piece of a picture, fast): 4000 broken copies
 * (a byte changed, cut short, a word added; half of them with the stream's sum made right, so the tokens' own checks
 * are tried: they may give another picture) give -1 or the right picture, never a write outside it (the buffer is exactly w * h words: ASan), and
 * hand-made streams at the edges are refused.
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

/* a hand-made MVP1 of w x 1 with the stream st (sn words; its sum right) */
static int crafted(uint16_t w, const uint16_t *st, uint32_t sn)
{
	uint8_t *f = malloc(MVP_HEAD + 2 * sn);   /* exactly: a read past the stream is ASan's */
	uint32_t sum = 0;
	for (uint32_t i = 0; i < sn; i++) {
		sum = (sum << 1 | sum >> 31) + st[i];
		f[MVP_HEAD + 2 * i] = st[i] >> 8; f[MVP_HEAD + 2 * i + 1] = (uint8_t)st[i];
	}
	memcpy(f, "MVP1", 4);
	f[4] = w >> 8; f[5] = (uint8_t)w; f[6] = 0; f[7] = 1;
	f[8] = 0; f[9] = 0; f[10] = 0; f[11] = (uint8_t)(2 * sn);
	f[12] = sum >> 24; f[13] = sum >> 16; f[14] = sum >> 8; f[15] = (uint8_t)sum;
	uint16_t *o = malloc(w * 2u);
	int r = mvp_unpack(f, MVP_HEAD + 2 * sn, o);
	free(o); free(f);
	return r;
}

#define TRY(want, w, ...) do { static const uint16_t st[] = { __VA_ARGS__ }; \
	if ((crafted(w, st, sizeof st / 2) == 0) != (want)) { printf("o8mvp edges: line %d: WRONG\n", __LINE__); bad++; } } while (0)
static int edges(void)
{
	int bad = 0;
	TRY(1, 4, 1, 1, 2, 0x8000, 1);                  /* 1 2, then 2 copied from 2 back: good */
	TRY(1, 6, 0, 7, 0x8003, 0);                     /* a run of one pixel: 7 x 6 */
	TRY(0, 4, 4, 1, 2, 3, 4, 5);                    /* a literal past the picture */
	TRY(0, 5, 4, 1, 2, 3, 4);                       /* a literal past the stream */
	TRY(0, 4, 1, 1, 2, 0x8001, 1);                  /* a copy past the picture */
	TRY(0, 4, 1, 1, 2, 0x8000, 2);                  /* a copy from before the start */
	TRY(0, 4, 1, 1, 2, 0x8000);                     /* a copy past the stream */
	TRY(0, 4, 1, 1, 2);                             /* a short picture */
	if (!bad) printf("o8mvp edges: 8 hand-made streams ok\n");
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
		long m = n + 2;
		uint8_t *g = malloc(m);
		memcpy(g, f, n);
		int kind = k % 4;
		if (kind == 0 || kind == 1) g[MVP_HEAD + next() % (n - MVP_HEAD)] ^= (uint8_t)(1 + next() % 255), m = n;   /* the stream */
		else if (kind == 2) m = MVP_HEAD + (next() % (n - MVP_HEAD) & ~1L);                                        /* cut */
		else { long at = MVP_HEAD + (next() % (n - MVP_HEAD) & ~1L); memmove(g + at + 2, g + at, n - at); g[at] = (uint8_t)next(); g[at + 1] = (uint8_t)next(); m = n + 2; }
		if (kind == 2 || kind == 3) {            /* the header's size made to match, else it is refused at once */
			uint32_t s = (uint32_t)(m - MVP_HEAD);
			g[8] = s >> 24; g[9] = s >> 16; g[10] = s >> 8; g[11] = s;
		}
		if (k & 8) {                             /* half with the sum made right: the tokens' checks must hold */
			uint32_t sum = 0;
			for (long i = MVP_HEAD; i + 1 < m; i += 2) sum = (sum << 1 | sum >> 31) + (uint32_t)(g[i] << 8 | g[i + 1]);
			g[12] = sum >> 24; g[13] = sum >> 16; g[14] = sum >> 8; g[15] = (uint8_t)sum;
		}
		uint16_t *o = malloc(px * 2);
		int r = mvp_unpack(g, (uint32_t)m, o);
		if (r == 0 && !(k & 8) && memcmp(o, ref, px * 2)) {   /* sum made right: another picture may be good */ printf("o8mvp %s: broken copy %d (kind %d) taken as good: WRONG\n", argv[1], k, kind); bad++; }
		if (r) refused++; else same++;
		free(o); free(g);
	}
	if (copies) printf("o8mvp %s: %d broken copies: %d refused, %d taken (the same picture, or the sum made right), none read or written outside ok\n", argv[1], copies, refused, same);
	f[3] = '2';
	if (mvp_unpack(f, (uint32_t)n, out) != -1) { printf("o8mvp: MVP2 taken: WRONG\n"); bad++; }
	free(f); free(raw); free(ref); free(out);
	return bad != 0;
}
