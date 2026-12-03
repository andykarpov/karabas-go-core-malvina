/* Malvina OS kernel (О1): the SRAM allocator. Every block has an owner (a task id; 0 = the system);
 * when a task ends, its blocks go (k_mem_free_owner). First fit over one address-ordered list of
 * blocks; free neighbours are merged when the scan meets them. Runs inside the kernel with
 * interrupts on (the kernel is not preempted), never from an interrupt handler. */
#include "kernel.h"

struct blk {                            /* 8 bytes before every block, used or free */
	uint32_t size;                  /* of the whole block, header included; bit 0: used */
	mv_tid_t owner;                 /* used: the owner; free: K_FREE_MARK */
};
#define USED        1u
#define HDR         8u
#define FREE_MARK   ((mv_tid_t)0x46524545)  /* 'FREE' */
#define SIZE(b)     ((b)->size & ~USED)
#define NEXT(b)     ((struct blk *)((uint8_t *)(b) + SIZE(b)))

static struct blk *heap, *heap_end;

void k_mem_init(uint32_t start, uint32_t end)
{
	heap = (struct blk *)start;
	heap_end = (struct blk *)end;
	heap->size = end - start;
	heap->owner = FREE_MARK;
}

/* merge b with the free blocks after it */
static void merge(struct blk *b)
{
	struct blk *n;
	while ((n = NEXT(b)) < heap_end && !(n->size & USED)) b->size += n->size;
}

/* split a free block: the first 'size' bytes stay in b, the rest becomes a free block */
static void split(struct blk *b, uint32_t size)
{
	uint32_t total = SIZE(b);
	if (total - size >= HDR + 16) {
		struct blk *r = (struct blk *)((uint8_t *)b + size);
		r->size = total - size;
		r->owner = FREE_MARK;
		b->size = size | (b->size & USED);
	}
}

void *k_alloc(uint32_t size, uint32_t flags, mv_tid_t owner)
{
	if (!size || size > 0x400000) return 0;
	uint32_t need = (size + HDR + 3) & ~3u;
	for (struct blk *b = heap; b < heap_end; b = NEXT(b)) {
		if (b->size & USED) continue;
		merge(b);
		struct blk *u = b;
		if (flags & MV_MEM_ALIGN16) {   /* the payload on 16: a free block in front takes the gap */
			uint32_t p = ((uint32_t)b + HDR + 15) & ~15u;
			if (p - HDR != (uint32_t)b && p - HDR - (uint32_t)b < HDR) p += 16;
			u = (struct blk *)(p - HDR);
			uint32_t gap = (uint32_t)u - (uint32_t)b;
			if (gap >= SIZE(b) || SIZE(b) - gap < need) continue;
			if (gap) {
				u->size = SIZE(b) - gap;
				u->owner = FREE_MARK;
				b->size = gap;
			}
		} else if (SIZE(b) < need) {
			continue;
		}
		split(u, need);
		u->size |= USED;
		u->owner = owner;
		uint8_t *p = (uint8_t *)u + HDR;
		if (flags & MV_MEM_CLEAR) {
			uint32_t *w = (uint32_t *)p;
			for (uint32_t i = 0; i < (SIZE(u) - HDR) / 4; i++) w[i] = 0;
		}
		return p;
	}
	return 0;
}

/* the header of a block the caller gives, or 0 when it is not the start of a used block */
static struct blk *hdr_of(void *p)
{
	struct blk *h = (struct blk *)((uint8_t *)p - HDR);
	if (h < heap || h >= heap_end || ((uint32_t)p & 3)) return 0;
	for (struct blk *b = heap; b < heap_end && b <= h; b = NEXT(b))
		if (b == h) return (b->size & USED) ? b : 0;
	return 0;
}

mv_tid_t k_mem_owner(void *p)
{
	struct blk *h = hdr_of(p);
	return h ? h->owner : -1;
}

/* the owner of the used block an address falls in (a message inside a block or on a stack); -1: none */
mv_tid_t k_mem_owner_at(const void *a)
{
	for (struct blk *b = heap; b < heap_end; b = NEXT(b))
		if ((const uint8_t *)a >= (uint8_t *)b + HDR && (const uint8_t *)a < (uint8_t *)NEXT(b))
			return (b->size & USED) ? b->owner : -1;
	return -1;
}

void k_free(void *p)
{
	struct blk *h = hdr_of(p);
	if (!h) return;
	h->size &= ~USED;
	h->owner = FREE_MARK;
	merge(h);
}

void *k_realloc(void *p, uint32_t size, mv_tid_t owner)
{
	if (!p) return k_alloc(size, 0, owner);
	struct blk *h = hdr_of(p);
	if (!h) return 0;
	if (!size) { k_free(p); return 0; }
	uint32_t need = (size + HDR + 3) & ~3u;
	if (SIZE(h) < need) {           /* grow in place over free blocks after it */
		struct blk *n;
		while ((n = NEXT(h)) < heap_end && !(n->size & USED) && SIZE(h) < need) h->size += n->size;
	}
	if (SIZE(h) >= need) {
		h->size &= ~USED;
		split(h, need);
		h->size |= USED;
		return p;
	}
	uint8_t *q = k_alloc(size, 0, h->owner);
	if (!q) return 0;
	uint32_t *s = p, *d = (uint32_t *)q;
	for (uint32_t i = 0; i < (SIZE(h) - HDR) / 4; i++) d[i] = s[i];
	k_free(p);
	return q;
}

int32_t k_mem_give(void *p, mv_tid_t to, mv_tid_t from)
{
	struct blk *h = hdr_of(p);
	if (!h) return MV_EINVAL;
	if (h->owner != from && h->owner != 0) return MV_EPERM;
	h->owner = to;
	return 0;
}

void k_mem_free_owner(mv_tid_t owner)
{
	if (!owner) return;
	for (struct blk *b = heap; b < heap_end; b = NEXT(b))
		if ((b->size & USED) && b->owner == owner) {
			b->size &= ~USED;
			b->owner = FREE_MARK;
		}
	for (struct blk *b = heap; b < heap_end; b = NEXT(b))
		if (!(b->size & USED)) merge(b);
}

uint32_t k_mem_owned(mv_tid_t owner)
{
	uint32_t n = 0;
	for (struct blk *b = heap; b < heap_end; b = NEXT(b))
		if ((b->size & USED) && b->owner == owner) n += SIZE(b);
	return n;
}

void k_mem_info(struct mv_mem_info *mi)
{
	mi->sram_total = (uint32_t)heap_end - (uint32_t)heap;
	for (struct blk *b = heap; b < heap_end; b = NEXT(b))
		if (!(b->size & USED)) {
			merge(b);
			mi->sram_free += SIZE(b) - HDR;
			if (SIZE(b) - HDR > mi->sram_largest) mi->sram_largest = SIZE(b) - HDR;
		}
}
