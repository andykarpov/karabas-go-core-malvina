/* О2 loadtest on the PC: the MVX2 loader (os/exec/mvx2load.c) with fake machine addresses.
 *   loadhost LIB.mvx LIBBASE PROG.mvx PROGBASE OUTDIR  -> OUTDIR/lib.bin, prog.bin (the loaded images)
 *   loadhost --one LIB.mvx PROG.mvx                     -> prints the result code of loading PROG (damaged files)
 *   loadhost --fuzz LIB.mvx PROG.mvx N                  -> N random corruptions of PROG's header and tables
 * Built with AddressSanitizer: a damaged file must give an error, never a read or write out of bounds. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mvx2load.h"

struct ctx { uint32_t next_base; struct mvx2_lib lib; int have_lib; uint8_t *blk; uint32_t blk_base; };

static void *a_alloc(uint32_t size, void *c) { struct ctx *x = c; x->blk = malloc(size ? size : 1); x->blk_base = x->next_base; return x->blk; }
static void a_free(void *p, void *c) { (void)c; free(p); }
static uint32_t a_addr(const void *p, void *c) { struct ctx *x = c; return x->blk_base + (uint32_t)((const uint8_t *)p - x->blk); }
static const struct mvx2_lib *a_find(uint8_t id, void *c) { struct ctx *x = c; return x->have_lib && x->lib.id == id ? &x->lib : NULL; }

static uint8_t *readf(const char *n, uint32_t *len)
{
	FILE *f = fopen(n, "rb");
	if (!f) { perror(n); exit(2); }
	fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
	uint8_t *b = malloc(l ? (size_t)l : 1);           /* exactly l bytes: ASan sees any read past the end */
	if (fread(b, 1, (size_t)l, f) != (size_t)l) exit(2);
	fclose(f);
	*len = (uint32_t)l;
	return b;
}

/* the library's slot table, as the machine would read it: words at machine addresses -> host bytes */
static uint8_t libtab[4 * 65536 + 4];

static int load_lib(struct ctx *x, const char *file, uint32_t base, struct mvx2_loaded *L)
{
	struct mvx2_env env = { a_alloc, a_free, a_find, a_addr, x };
	uint32_t len; uint8_t *f = readf(file, &len);
	x->next_base = base;
	int r = mvx2_load(f, len, &env, L);
	free(f);
	if (r) return r;
	memcpy(libtab, L->mem + (L->table - base), 4 + 4 * L->nslots);
	x->lib.id = L->lib_id; x->lib.nslots = L->nslots; x->lib.table = libtab; x->have_lib = 1;
	return 0;
}

int main(int argc, char **argv)
{
	struct ctx x = { 0 };
	struct mvx2_loaded L, P;
	if (argc == 4 && !strcmp(argv[1], "--one")) {
		if (load_lib(&x, argv[2], 0x200000, &L)) return 3;
		struct mvx2_env env = { a_alloc, a_free, a_find, a_addr, &x };
		uint32_t len; uint8_t *f = readf(argv[3], &len);
		x.next_base = 0x10000;
		int r = mvx2_load(f, len, &env, &P);
		printf("%d\n", r);
		if (!r) free(P.mem);
		free(f); free(L.mem);
		return 0;
	}
	if (argc == 5 && !strcmp(argv[1], "--fuzz")) {
		if (load_lib(&x, argv[2], 0x200000, &L)) return 3;
		struct mvx2_env env = { a_alloc, a_free, a_find, a_addr, &x };
		uint32_t len; uint8_t *f = readf(argv[3], &len);
		uint32_t isz = (uint32_t)f[12] << 24 | f[13] << 16 | f[14] << 8 | f[15], tab = 64 + isz;
		int n = atoi(argv[4]), ok = 0;
		srand(1);
		for (int i = 0; i < n; i++) {
			uint32_t l = len;
			if (rand() % 5 == 0) l = (uint32_t)rand() % len;
			uint8_t *d = malloc(l ? l : 1);   /* exactly l bytes */
			memcpy(d, f, l);
			for (int k = 1 + rand() % 4; k > 0 && l; k--) {
				uint32_t at = rand() % 2 ? (uint32_t)rand() % 64 : tab + (uint32_t)rand() % (len - tab);
				if (at < l) d[at] = (uint8_t)rand();
			}
			x.next_base = 0x10000;
			if (!mvx2_load(d, l, &env, &P)) { ok++; free(P.mem); }
			free(d);
		}
		printf("%d %d\n", n, ok);
		free(f); free(L.mem);
		return 0;
	}
	if (argc != 6) { fprintf(stderr, "usage: see the head of loadhost.c\n"); return 2; }
	int r = load_lib(&x, argv[1], (uint32_t)strtoul(argv[2], 0, 0), &L);
	if (r) { printf("lib: %d\n", r); return 1; }
	struct mvx2_env env = { a_alloc, a_free, a_find, a_addr, &x };
	uint32_t len; uint8_t *f = readf(argv[3], &len);
	x.next_base = (uint32_t)strtoul(argv[4], 0, 0);
	r = mvx2_load(f, len, &env, &P);
	if (r) { printf("prog: %d\n", r); return 1; }
	char n[512];
	snprintf(n, sizeof n, "%s/lib.bin", argv[5]); FILE *o = fopen(n, "wb"); fwrite(L.mem, 1, L.image_size, o); fclose(o);
	snprintf(n, sizeof n, "%s/prog.bin", argv[5]); o = fopen(n, "wb"); fwrite(P.mem, 1, P.image_size, o); fclose(o);
	printf("lib %s %u slots, prog %s entry %06X\n", L.name, L.nslots, P.name, P.entry);
	free(f); free(L.mem); free(P.mem);
	return 0;
}
