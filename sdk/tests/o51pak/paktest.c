/* О51: apps/games/gamepak.c on the PC (ASan): the packed file read as the plain one, from any place; an old image's plain file;
 * no file, no memory, a damaged one.   paktest <plain> <pak> <scratch file> */
#include <stdio.h>
#include <string.h>
#include "gphost.h"
#include "gamepak.h"

int gp_nomem, gp_open_now, gp_held;
static int wrong, checks;
static uint8_t *plain, *pak;
static long np, nk;
static const char *scratch;
#define NONE "/nonexistent/x"

static uint8_t *load(const char *p, long *n)
{
	FILE *f = fopen(p, "rb");
	if (!f) exit(2);
	fseek(f, 0, SEEK_END);
	*n = ftell(f);
	rewind(f);
	uint8_t *b = malloc((size_t)*n + 1);
	if (fread(b, 1, (size_t)*n, f) != (size_t)*n) exit(2);
	fclose(f);
	return b;
}
static void check(const char *what, int ok) { checks++; if (!ok) { wrong++; printf("%s  WRONG\n", what); } }
static uint32_t rnd(void) { static uint32_t s = 12345; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }

static int same(const char *a, const char *b)   /* all of it in odd pieces, then 400 places */
{
	struct gpak p;
	static uint8_t buf[80000];
	int ok = gp_open(&p, a, b) == 0;
	long at = 0;
	for (int32_t r; ok && (r = gp_read(&p, buf, 1 + rnd() % 40000)) != 0; at += r) ok = r > 0 && at + r <= np && !memcmp(buf, plain + at, (size_t)r);
	ok = ok && at == np;
	for (int k = 0; ok && k < 400; k++) {
		uint32_t o = rnd() % (uint32_t)(np + 10), n = rnd() % 70000, want = o >= np ? 0 : np - o < n ? (uint32_t)np - o : n;
		gp_seek(&p, o);
		int32_t r = gp_read(&p, buf, n);
		ok = r == (int32_t)want && !memcmp(buf, plain + (want ? o : 0), want);
	}
	gp_close(&p);
	return ok && !gp_open_now && !gp_held;
}
static void put(const uint8_t *b, long n) { FILE *f = fopen(scratch, "wb"); if (!f || fwrite(b, 1, (size_t)n, f) != (size_t)n) exit(2); fclose(f); }
/* a damaged file: every byte given is right, or the read says an error; no plain one beside it */
static int honest(void)
{
	struct gpak p;
	static uint8_t buf[GP_BLOCK];
	int32_t r = gp_open(&p, scratch, NONE);
	long at = 0;
	int ok = 1;
	while (r >= 0 && ok && (r = gp_read(&p, buf, sizeof buf)) > 0) { ok = at + r <= np && !memcmp(buf, plain + at, (size_t)r); at += r; }
	if (r == 0 && at != np) ok = 0;         /* the end said too early */
	gp_close(&p);
	return ok && !gp_open_now && !gp_held;
}

int main(int argc, char **argv)
{
	if (argc < 4) return 2;
	plain = load(argv[1], &np);
	pak = load(argv[2], &nk);
	scratch = argv[3];
	struct gpak p;
	uint8_t b[16];
	check("packed as plain", same(argv[2], NONE));
	check("an older image: the plain file", same(NONE, argv[1]));
	check("both: the packed one is taken", gp_open(&p, argv[2], NONE) == 0 && p.n > 0); gp_close(&p);
	check("neither", gp_open(&p, NONE, NONE) < 0 && gp_read(&p, b, 1) < 0); gp_close(&p); gp_close(&p);
	gp_nomem = 1;
	check("no memory: the plain one", gp_open(&p, argv[2], argv[1]) == 0 && !p.n && gp_read(&p, b, 16) == 16 && !memcmp(b, plain, 16)); gp_close(&p);
	gp_nomem = 0;
	uint8_t *m = malloc((size_t)nk + 1);
	int ok = 1;
	for (int k = 0; k < 600 && ok; k++) {   /* a bit changed: each of the head and the table's start, then anywhere */
		memcpy(m, pak, (size_t)nk);
		if (k < 320) m[k / 8] ^= (uint8_t)(1 << k % 8);
		else m[rnd() % (uint32_t)nk] ^= (uint8_t)(1 << rnd() % 8);
		put(m, nk);
		ok = honest();
	}
	check("a changed byte: right pixels or an error", ok);
	for (int k = 0; k < 60 && ok; k++) { put(pak, k < 40 ? k : (long)(rnd() % (uint32_t)nk)); ok = honest(); }
	check("cut short", ok);
	memcpy(m, pak, (size_t)nk);
	m[0] = 'X';
	put(m, nk);
	check("a strange file: the plain one", gp_open(&p, scratch, argv[1]) == 0 && !p.n); gp_close(&p);
	check("all closed, all freed", !gp_open_now && !gp_held);
	printf("%s: %d checks, %d wrong\n", strrchr(argv[1], '/') ? strrchr(argv[1], '/') + 1 : argv[1], checks, wrong);
	free(m); free(pak); free(plain);
	return wrong != 0;
}
