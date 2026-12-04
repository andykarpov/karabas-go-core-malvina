/* Malvina OS libc (О2): the heap of a process. Small blocks come from chunks of CHUNK bytes that the
 * process gets from the OS (spec correction 10: not one mv_alloc per malloc); a block of BIG bytes or
 * more, or 16-aligned, is a block of the OS of its own. Both are MV_MEM_PROCESS: any task of the
 * process may free them, a thread's malloc outlives the thread, all goes when the process ends.
 * Free blocks: one list of the process (proc.c __mv_heap), by address, neighbours merged; first fit.
 * Under forbid: the tasks of a process share it. Chunks stay until the process ends.
 * Every block has a 4-byte header: its size (header included, a multiple of 4) | USED. A block of
 * the OS of its own: the word before the payload is how far back the OS block starts | USED | OWN,
 * the word before that the size asked. Two chunks are never neighbours (a header of the OS lies
 * between any two of its blocks): a merge never joins chunks. The whole family is here: picolibc's nano-malloc is
 * never linked (tools/libcguard.py would see its free list). */
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "exec.h"

#define CHUNK  16384
#define BIG    4096
#define USED   1u
#define OWN    2u
#define SIZE(h) ((h) & ~3u)
struct fb { uint32_t h; struct fb *next; };   /* a free block */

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

static void put(struct fb **head, struct fb *b)  /* into the list by address, merged with neighbours */
{
	struct fb **pp = head, *prev = 0;
	while (*pp && *pp < b) { prev = *pp; pp = &(*pp)->next; }
	b->next = *pp;
	if (b->next && (uint8_t *)b + SIZE(b->h) == (uint8_t *)b->next) {
		b->h += SIZE(b->next->h);
		b->next = b->next->next;
	}
	if (prev && (uint8_t *)prev + SIZE(prev->h) == (uint8_t *)b) {
		prev->h += SIZE(b->h);
		prev->next = b->next;
	} else *pp = b;
}

void *malloc(size_t n)
{
	if (n >= BIG) {
		void *p = own(n, 0);
		if (!p) errno = ENOMEM;
		return p;
	}
	uint32_t need = ((uint32_t)n + 4 + 3) & ~3u;
	if (need < sizeof(struct fb)) need = sizeof(struct fb);
	mv_forbid();
	struct fb **head = (struct fb **)__mv_heap();
	struct fb **pp = head;
	while (*pp && SIZE((*pp)->h) < need) pp = &(*pp)->next;
	if (!*pp) {                               /* a new chunk */
		uint8_t *c = mv_alloc(CHUNK, MV_MEM_PROCESS);
		if (!c) { mv_permit(); errno = ENOMEM; return 0; }
		struct fb *b = (struct fb *)c;
		b->h = CHUNK;
		put(head, b);
		for (pp = head; *pp && SIZE((*pp)->h) < need; pp = &(*pp)->next) ;
	}
	struct fb *b = *pp;
	if (SIZE(b->h) - need >= sizeof(struct fb)) {   /* split: the rest stays free, in its place */
		struct fb *r = (struct fb *)((uint8_t *)b + need);
		r->h = SIZE(b->h) - need;
		r->next = b->next;
		*pp = r;
		b->h = need;
	} else *pp = b->next;
	b->h |= USED;
	mv_permit();
	return (uint8_t *)b + 4;
}

void free(void *p)
{
	if (!p) return;
	uint32_t h = ((uint32_t *)p)[-1];
	if (h & OWN) { mv_free((uint8_t *)p - SIZE(h)); return; }
	if (!(h & USED)) return;                  /* freed twice: left alone */
	struct fb *b = (struct fb *)((uint8_t *)p - 4);
	b->h = SIZE(h);
	mv_forbid();
	put((struct fb **)__mv_heap(), b);
	mv_permit();
}

void cfree(void *p) { free(p); }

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
