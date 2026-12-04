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

static int forbid, os_blocks, wrong;
static void *heap;
void **__mv_heap(void) { if (!forbid) { printf("heap list used outside forbid\n"); wrong++; } return &heap; }
void mv_forbid(void) { forbid++; }
void mv_permit(void) { forbid--; }

struct osb { uint32_t size, flags; uint8_t pad[8]; };
void *mv_alloc(uint32_t size, uint32_t flags)
{
	if (!(flags & MV_MEM_PROCESS)) { printf("an OS block not of the process\n"); wrong++; }
	uint8_t *b = aligned_alloc(16, sizeof(struct osb) + ((size + 15) & ~15u));
	if (!b) return 0;
	((struct osb *)b)->size = size;
	((struct osb *)b)->flags = flags;
	memset(b + sizeof(struct osb), 0xA5, size);
	os_blocks++;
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
static int ok(int i, size_t n) { for (size_t k = 0; k < n; k++) if (ptr[i][k] != (uint8_t)(tag[i] + k * 13)) return 0; return 1; }

int main(void)
{
	for (int step = 0; step < 200000; step++) {
		int i = (int)(rnd() % N);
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
	void *a = h_memalign(16, 100);
	if (!a || ((uintptr_t)a & 15)) { printf("memalign 16\n"); wrong++; }
	h_free(a);
	for (int i = 0; i < N; i++) if (ptr[i]) { if (!ok(i, len[i])) { printf("lost at the end\n"); return 1; } h_free(ptr[i]); }
	/* everything free: one whole block per chunk, nothing else */
	struct fb { uint32_t h; struct fb *next; } *f;
	int nfree = 0, whole = 0;
	forbid++;
	for (f = __mv_heap()[0]; f; f = f->next, nfree++) if ((f->h & ~3u) == 16384) whole++;
	forbid--;
	int chunks = os_blocks;
	if (nfree != whole || nfree != chunks) { printf("not merged: %d free blocks, %d whole, %d chunks\n", nfree, whole, chunks); wrong++; }
	if (forbid) { printf("forbid left %d\n", forbid); wrong++; }
	if (chunks > 20) { printf("%d chunks for ~60 KB of small blocks: space wasted\n", chunks); wrong++; }
	printf("heaptest: %d chunks, all merged back%s\n", chunks, wrong ? ": WRONG" : "");
	return wrong != 0;
}
