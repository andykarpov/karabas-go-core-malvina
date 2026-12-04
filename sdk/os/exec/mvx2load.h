/* Malvina OS (О2): the MVX2 loader (mvx2load.c). Plain C, no OS calls: memory and libraries come
 * through callbacks, so the same code runs in exec (user mode) and on the PC (tests/o2, golden and
 * damaged files). Every word of the file is read big-endian byte by byte. */
#ifndef MVX2LOAD_H
#define MVX2LOAD_H
#include <stdint.h>

struct mvx2_lib {                       /* a library already in memory */
	uint8_t id;
	uint32_t nslots;
	const uint8_t *table;           /* its slot table: count, then the address of slot 1, 2 ... (big-endian) */
};

struct mvx2_env {
	void *(*alloc)(uint32_t size, void *ctx);            /* the block for image + bss (NULL: no memory) */
	void (*free)(void *p, void *ctx);
	const struct mvx2_lib *(*find)(uint8_t id, void *ctx); /* NULL: the library is not loaded */
	uint32_t (*addr)(const void *p, void *ctx);           /* the machine address of a host pointer (the PC test: a fake base) */
	void *ctx;
};

struct mvx2_loaded {
	uint8_t *mem;                   /* the block: image, then the bss */
	uint32_t size;                  /* image + bss */
	uint32_t image_size;
	uint32_t entry;                 /* address; 0: none (a library without init) */
	uint16_t flags;
	uint8_t lib_id;
	uint32_t stack_size;
	uint32_t table;                 /* a library: the address of its slot table */
	uint32_t nslots;
	char name[32];
};

#define MVX2_EFORMAT  -20               /* not MVX2, or a count / offset outside the file */
#define MVX2_ENOLIB   -21               /* a required library is not loaded, or has too few slots */
#define MVX2_ENOMEM   -2                /* = MV_ENOMEM */

/* load the file f (len bytes): check it all, allocate, copy, clear the bss, relocate, bind. 0 or MVX2_E*;
 * on an error nothing stays allocated. */
int32_t mvx2_load(const uint8_t *f, uint32_t len, const struct mvx2_env *env, struct mvx2_loaded *out);
#endif
