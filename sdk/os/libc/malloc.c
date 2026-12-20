/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS libc (О2; О10.2: bins): the heap of a process. Small blocks come from chunks of CHUNK bytes that the
 * process gets from the OS (spec correction 10: not one mv_alloc per malloc); a block of BIG bytes or
 * more, or 16-aligned, is a block of the OS of its own. Both are MV_MEM_PROCESS: any task of the
 * process may free them, a thread's malloc outlives the thread, all goes when the process ends.
 * Under forbid: the tasks of a process share it. Chunks stay until the process ends.
 * A block of a chunk: a 4-byte header, its size (header included, a multiple of 8) | USED | PREVFREE (the block
 * before it is free). A free block keeps its size at its end too, so a freed block merges with both neighbours at
 * once; free blocks are in bins (struct mv_heap of proc.c, heap.h; a bit map says which are not empty): one size
 * each up to 256 bytes, then ranges, doubly linked - malloc and free cost the same however many blocks there are
 * (О10.2: one list by address, first fit, made Lua's thousands of small blocks ~10x slower). A chunk's first block takes CHUNK - 8 bytes and is followed
 * by a header of size 0, USED (its last 4 bytes unused): no merge runs past a chunk. A block of the OS of its own: the word before the payload is how far back the OS block starts | USED |
 * OWN, the word before that the size asked. The whole family is here: picolibc's nano-malloc is never linked
 * (tools/libcguard.py would see its free list). */
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "exec.h"
#include "heap.h"

struct fb { uint32_t h; struct fb *next, *prev; };   /* a free block (its size again in its last word) */
#define CHUNK  16384
#define BIG    4096
#define USED   1u
#define OWN    2u
#define PFREE  4u
#define SIZE(h) ((h) & ~7u)
#define MIN    ((sizeof(struct fb) + 4 + 7) & ~7u)   /* header, next, prev, footer: 16 (the host: more) */
#define SMALL  31                       /* bins 0..30: sizes 16..256 */

void **__mv_heap(void);

static void *own(size_t n, uint32_t flags)     /* a block of the OS of its own */
{
	uint32_t pre = (flags & MV_MEM_ALIGN16) ? 16 : 8;
	if (n > 0x7FFFFFF0u - pre) return 0;
	uint8_t *b = mv_alloc((uint32_t)n + pre, flags | MV_MEM_PROCESS);
	if (!b) return 0;
	((uint32_t *)(b + pre))[-1] = pre | USED | OWN;
	((uint32_t *)(b + pre))[-2] = (uint32_t)n;
	return b + pre;
}

static int bin_of(uint32_t size)
{
	if (size <= 256) return (int)(size / 8) - 2;
	int i = SMALL;
	for (uint32_t top = 512; size > top && i < HEAP_BINS - 1; top <<= 1) i++;
	return i;
}
#define NEXT(b) ((struct fb *)((uint8_t *)(b) + SIZE((b)->h)))
#define BIN(H, i) (*(struct fb **)&(H)->bin[i])
static void link_in(struct mv_heap *H, struct fb *b)
{
	uint32_t size = SIZE(b->h);
	((uint32_t *)((uint8_t *)b + size))[-1] = size;     /* the footer */
	NEXT(b)->h |= PFREE;
	int i = bin_of(size);
	b->prev = 0;
	b->next = BIN(H, i);
	if (b->next) b->next->prev = b;
	BIN(H, i) = b;
	H->map[i >> 5] |= 1u << (i & 31);
}
static void unlink_b(struct mv_heap *H, struct fb *b)
{
	if (b->prev) b->prev->next = b->next;
	else {
		int i = bin_of(SIZE(b->h));
		if (!(BIN(H, i) = b->next)) H->map[i >> 5] &= ~(1u << (i & 31));
	}
	if (b->next) b->next->prev = b->prev;
}
static int first_bin(struct mv_heap *H, int i)  /* the first bin from i that is not empty, -1: none */
{
	while (i < HEAP_BINS) {
		uint32_t m = H->map[i >> 5] >> (i & 31);
		if (!m) { i = (i | 31) + 1; continue; }
		while (!(m & 1)) { m >>= 1; i++; }
		return i;
	}
	return -1;
}

void *malloc(size_t n)
{
	if (n >= BIG) {
		void *p = own(n, 0);
		if (!p) errno = ENOMEM;
		return p;
	}
	uint32_t need = ((uint32_t)n + 4 + 7) & ~7u;
	if (need < MIN) need = MIN;
	mv_forbid();
	struct mv_heap *H = (struct mv_heap *)__mv_heap();
	struct fb *b = 0;
	int i = bin_of(need);
	if (i >= SMALL) {                         /* a bin of a range: its first that fits */
		for (struct fb *f = BIN(H, i); f; f = f->next) if (SIZE(f->h) >= need) { b = f; break; }
		i++;
	}
	if (!b && (i = first_bin(H, i)) >= 0) b = BIN(H, i);   /* any block of a bigger bin fits */
	if (!b) {                                 /* a new chunk: one free block and the end mark */
		uint8_t *c = mv_alloc(CHUNK, MV_MEM_PROCESS);
		if (!c) { mv_permit(); errno = ENOMEM; return 0; }
		b = (struct fb *)c;
		b->h = CHUNK - 8;
		((uint32_t *)(c + CHUNK - 8))[0] = USED;
		link_in(H, b);
	}
	unlink_b(H, b);
	uint32_t size = SIZE(b->h), pf = b->h & PFREE;
	if (size - need >= MIN) {                 /* split: the rest a free block of its own */
		struct fb *r = (struct fb *)((uint8_t *)b + need);
		r->h = size - need;
		link_in(H, r);                        /* the block after it keeps PFREE */
		b->h = need | pf | USED;
	} else {
		b->h = size | pf | USED;
		NEXT(b)->h &= ~PFREE;
	}
	mv_permit();
	return (uint8_t *)b + 4;
}

/* PFREE of a used block is written by malloc / free of its neighbours (other tasks of the process too): its
 * header is read again under forbid */
void free(void *p)
{
	if (!p) return;
	uint32_t h = ((uint32_t *)p)[-1];
	if (h & OWN) { mv_free((uint8_t *)p - SIZE(h)); return; }
	struct fb *b = (struct fb *)((uint8_t *)p - 4);
	mv_forbid();
	h = b->h;
	if (!(h & USED)) { mv_permit(); return; }  /* freed twice: left alone */
	struct mv_heap *H = (struct mv_heap *)__mv_heap();
	uint32_t size = SIZE(h);
	b->h = size;                              /* not used, even when merged into the one before */
	struct fb *nx = NEXT(b);
	if (!(nx->h & USED)) { unlink_b(H, nx); size += SIZE(nx->h); }          /* merged with the next */
	if (h & PFREE) {                                                        /* and with the one before */
		uint32_t ps = ((uint32_t *)b)[-1];
		b = (struct fb *)((uint8_t *)b - ps);
		unlink_b(H, b);
		size += ps;
	}
	b->h = size;                              /* the block before a free one is never free (merged) */
	link_in(H, b);
	mv_permit();
}

void cfree(void *p) { free(p); }

/* the tests (tests/heaptest): the free blocks of the bins, and how many are a whole chunk */
int __mv_heap_free(int *whole)
{
	int n = 0;
	*whole = 0;
	mv_forbid();
	struct mv_heap *H = (struct mv_heap *)__mv_heap();
	for (int i = 0; i < HEAP_BINS; i++) {
		if (!BIN(H, i) != !(H->map[i >> 5] & (1u << (i & 31)))) n += 1000;   /* the map says otherwise */
		for (struct fb *f = BIN(H, i); f; f = f->next) { n++; if (SIZE(f->h) == CHUNK - 8) (*whole)++; }
	}
	mv_permit();
	return n;
}

void *calloc(size_t n, size_t size)
{
	if (size && n > (size_t)-1 / size) { errno = ENOMEM; return 0; }
	void *p = malloc(n * size);
	if (p) memset(p, 0, n * size);
	return p;
}

/* the usable bytes of a block */
static size_t room(void *p)
{
	uint32_t h = ((uint32_t *)p)[-1];
	return (h & OWN) ? ((uint32_t *)p)[-2] : SIZE(h) - 4;
}

size_t malloc_usable_size(void *p) { return p ? room(p) : 0; }

void *realloc(void *p, size_t n)
{
	if (!p) return malloc(n);
	uint32_t h = ((uint32_t *)p)[-1];
	if ((h & OWN) && SIZE(h) == 8 && n >= BIG) {   /* an own block stays one: the OS moves it */
		uint8_t *b = mv_realloc((uint8_t *)p - 8, (uint32_t)n + 8);
		if (!b) { errno = ENOMEM; return 0; }
		((uint32_t *)(b + 8))[-2] = (uint32_t)n;
		return b + 8;
	}
	if (n <= room(p)) return p;
	if (!(h & OWN) && n < BIG) {              /* grown in place over a free next block */
		uint32_t need = ((uint32_t)n + 4 + 7) & ~7u;
		struct fb *b = (struct fb *)((uint8_t *)p - 4);
		mv_forbid();
		struct mv_heap *H = (struct mv_heap *)__mv_heap();
		h = b->h;                             /* PFREE: read again under forbid */
		struct fb *nx = NEXT(b);
		uint32_t size = SIZE(h);
		if (!(nx->h & USED) && size + SIZE(nx->h) >= need) {
			unlink_b(H, nx);
			size += SIZE(nx->h);
			if (size - need >= MIN) {
				struct fb *r = (struct fb *)((uint8_t *)b + need);
				r->h = size - need;
				link_in(H, r);
				size = need;
			} else NEXT(nx)->h &= ~PFREE;
			b->h = size | (h & PFREE) | USED;
			mv_permit();
			return p;
		}
		mv_permit();
	}
	void *q = malloc(n);
	if (!q) return 0;
	size_t old = room(p);
	memcpy(q, p, old < n ? old : n);
	free(p);
	return q;
}

void *memalign(size_t align, size_t n)
{
	if (align > 16 || (align & (align - 1))) { errno = EINVAL; return 0; }
	if (align <= 4) return malloc(n);
	void *p = own(n, MV_MEM_ALIGN16);
	if (!p) errno = ENOMEM;
	return p;
}

void *aligned_alloc(size_t align, size_t n) { return memalign(align, n); }

int posix_memalign(void **out, size_t align, size_t n)
{
	if (align < sizeof(void *) || align > 16 || (align & (align - 1))) return EINVAL;
	void *p = memalign(align, n);
	if (!p) return ENOMEM;
	*out = p;
	return 0;
}
