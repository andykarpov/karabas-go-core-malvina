/* О2 heaptest: the heap of a process (os/libc/malloc.c) on the host, built with this file's exec
 * (blocks of the host, each checked: MV_MEM_PROCESS, forbid held around the list). Random
 * malloc / calloc / realloc / free with every byte checked, then all freed: the free list must be
 * one whole block per chunk (merged), no OS block left. Its functions are renamed h_* (-D). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"

void *h_malloc(size_t n);
void h_free(void *p);
void *h_calloc(size_t n, size_t size);
void *h_realloc(void *p, size_t n);
void *h_memalign(size_t align, size_t n);
int __mv_heap_free(int *whole);

static int forbid, os_blocks, wrong;
static void *heap[64];
void **__mv_heap(void) { if (!forbid) { printf("heap list used outside forbid\n"); wrong++; } return heap; }
static void meddle(void);
void mv_forbid(void) { if (!forbid) meddle(); forbid++; }
void mv_permit(void) { forbid--; }

struct osb { uint32_t size, flags; uint8_t pad[8]; };
static uint8_t *chunk[256];                  /* the OS blocks of CHUNK bytes: walked by walk() */
void *mv_alloc(uint32_t size, uint32_t flags)
{
	if (!(flags & MV_MEM_PROCESS)) { printf("an OS block not of the process\n"); wrong++; }
	uint8_t *b = aligned_alloc(16, sizeof(struct osb) + ((size + 15) & ~15u));
	if (!b) return 0;
	((struct osb *)b)->size = size;
	((struct osb *)b)->flags = flags;
	memset(b + sizeof(struct osb), 0xA5, size);
	os_blocks++;
	if (size == 16384) for (int i = 0; i < 256; i++) if (!chunk[i]) { chunk[i] = b + sizeof(struct osb); break; }
	return b + sizeof(struct osb);
}
void mv_free(void *p) { if (p) { os_blocks--; free((uint8_t *)p - sizeof(struct osb)); } }
void *mv_realloc(void *p, uint32_t size)
{
	struct osb *o = (struct osb *)((uint8_t *)p - sizeof(struct osb));
	void *q = mv_alloc(size, o->flags);
	if (q) { memcpy(q, p, o->size < size ? o->size : size); mv_free(p); }
	return q;
}

#define N 400
static uint8_t *ptr[N];
static size_t len[N];
static uint8_t tag[N];
static uint32_t seed = 12345;
static uint32_t rnd(void) { seed = seed * 1103515245u + 12345u; return seed >> 8; }
static void fill(int i) { for (size_t k = 0; k < len[i]; k++) ptr[i][k] = (uint8_t)(tag[i] + k * 13); }
/* every chunk block by block: the size, USED, PFREE (the one before is free), the footer of a free one, no two free
 * ones side by side, the end mark at its place */
static void walk(const char *when)
{
	for (int c = 0; c < 256 && chunk[c]; c++) {
		uint8_t *b = chunk[c];
		int prev_free = 0;
		for (;;) {
			uint32_t h = *(uint32_t *)b, size = h & ~7u;
			if (!size) {
				if (b != chunk[c] + 16384 - 8 || !(h & 1)) { printf("%s: chunk %d: end mark wrong\n", when, c); exit(1); }
				if (!!(h & 4) != prev_free) { printf("%s: chunk %d: PFREE of the end mark wrong\n", when, c); exit(1); }
				break;
			}
			if (size & 7 || b + size > chunk[c] + 16384 - 8) { printf("%s: chunk %d: size %u wrong\n", when, c, size); exit(1); }
			if (!!(h & 4) != prev_free) { printf("%s: chunk %d: PFREE wrong at +%ld\n", when, c, (long)(b - chunk[c])); exit(1); }
			int fr = !(h & 1);
			if (fr && prev_free) { printf("%s: chunk %d: two free blocks side by side\n", when, c); exit(1); }
			if (fr && ((uint32_t *)(b + size))[-1] != size) { printf("%s: chunk %d: footer wrong\n", when, c); exit(1); }
			prev_free = fr;
			b += size;
		}
	}
}
static int ok(int i, size_t n) { for (size_t k = 0; k < n; k++) if (ptr[i][k] != (uint8_t)(tag[i] + k * 13)) return 0; return 1; }
/* another task of the process: just before a call takes forbid it frees or takes a small block (not the one the
 * call is working on): a header read before forbid is stale then */
static int meddling, cur = -1;
static void meddle(void)
{
	if (!meddling || rnd() % 3) return;
	meddling = 0;
	int j = (int)(rnd() % N);
	if (cur >= 0 && ptr[cur] && rnd() % 2)    /* most often the block just before the call's own: its PFREE */
		for (int k = 0; k < N; k++)
			if (k != cur && ptr[k] && ptr[k] + (((uint32_t *)ptr[k])[-1] & ~7u) == ptr[cur]) { j = k; break; }
	if (j != cur) {
		if (ptr[j]) {
			if (!ok(j, len[j])) { printf("bytes of block %d lost (another task)\n", j); exit(1); }
			h_free(ptr[j]); ptr[j] = 0;
		} else if ((ptr[j] = h_malloc(len[j] = rnd() % 64))) { tag[j] = (uint8_t)rnd(); fill(j); }
	}
	meddling = 1;
}

int main(void)
{
	for (int step = 0; step < 200000; step++) {
		int i = (int)(rnd() % N);
		meddling = step >= 100000;           /* the second half: another task too */
		if (step % 997 == 0) walk("walk");
		cur = i;
		size_t n = (rnd() % 8 == 0) ? rnd() % 9000 : rnd() % 300;
		if (!ptr[i]) {
			ptr[i] = (rnd() & 1) ? h_malloc(n) : h_calloc(1, n);
			if (!ptr[i]) { printf("no memory\n"); return 1; }
			if ((uintptr_t)ptr[i] & 3) { printf("not 4-aligned\n"); wrong++; }
			len[i] = n; tag[i] = (uint8_t)rnd(); fill(i);
		} else if (rnd() % 3 == 0) {
			if (!ok(i, len[i])) { printf("bytes of block %d lost\n", i); return 1; }
			uint8_t *q = h_realloc(ptr[i], n);
			if (!q) { printf("realloc: no memory\n"); return 1; }
			ptr[i] = q;
			if (!ok(i, len[i] < n ? len[i] : n)) { printf("realloc lost bytes (%zu -> %zu)\n", len[i], n); return 1; }
			len[i] = n; fill(i);
		} else {
			if (!ok(i, len[i])) { printf("bytes of block %d lost\n", i); return 1; }
			h_free(ptr[i]); ptr[i] = 0;
		}
	}
	meddling = 0;
	void *a = h_memalign(16, 100);
	if (!a || ((uintptr_t)a & 15)) { printf("memalign 16\n"); wrong++; }
	h_free(a);
	for (int i = 0; i < N; i++) if (ptr[i]) { if (!ok(i, len[i])) { printf("lost at the end\n"); return 1; } h_free(ptr[i]); }
	/* freed twice after a merge into the block before: the second free is left alone */
	{
		uint8_t *x[64];
		int k, got = -1;
		for (k = 0; k < 64; k++) {
			x[k] = h_malloc(40);
			if (k && x[k] == x[k - 1] + 48) { got = k; break; }
		}
		if (got < 0) { printf("no two blocks side by side\n"); wrong++; }
		else {
			uint8_t *c = h_malloc(40);          /* the one after stays used */
			h_free(x[got - 1]);
			h_free(x[got]);                      /* merged into x[got - 1] */
			uint8_t *y = h_malloc(88);           /* the merged block again: x[got] inside it */
			if (y != x[got - 1]) { printf("the merged block not taken again\n"); wrong++; }
			h_free(x[got]);
			walk("freed twice");
			uint8_t *z = h_malloc(88);
			if (z == y) { printf("freed twice: a used block given out again\n"); wrong++; }
			h_free(z);
			h_free(y);
			h_free(c);
			got--;
		}
		for (int i = 0; i <= (got < 0 ? 63 : got - 1); i++) h_free(x[i]);
	}
	walk("at the end");
	/* everything free: one whole block per chunk, nothing else */
	int whole, nfree = __mv_heap_free(&whole);
	int chunks = os_blocks;
	if (nfree != whole || nfree != chunks) { printf("not merged: %d free blocks, %d whole, %d chunks\n", nfree, whole, chunks); wrong++; }
	if (forbid) { printf("forbid left %d\n", forbid); wrong++; }
	if (chunks > 20) { printf("%d chunks for ~60 KB of small blocks: space wasted\n", chunks); wrong++; }
	printf("heaptest: %d chunks, all merged back%s\n", chunks, wrong ? ": WRONG" : "");
	return wrong != 0;
}
