/* Malvina OS (О2): the MVX2 loader (mvx2load.c). Plain C, no OS calls: memory and libraries come
 * through callbacks, so the same code runs in exec (user mode) and on the PC (tests/o2, golden and
 * damaged files). Every word of the file is read big-endian byte by byte. */
#ifndef MVX2LOAD_H
#define MVX2LOAD_H
#include <stdint.h>
#include "../include/os/mvx2.h"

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
	const uint8_t *icon;            /* in the file (MVX2_ICON_BYTES), 0: none; copy it before the file goes */
};

#define MVX2_EFORMAT  -8                /* = MV_ENOEXEC: not MVX2, or a count / offset outside the file */
#define MVX2_ENOLIB   -84               /* = MV_ELIBBAD: a required library is not loaded, too few slots, an empty slot */
#define MVX2_ENOMEM   -12               /* = MV_ENOMEM (О15.3: was -2 = MV_ENOENT, so no memory said "not found") */

/* the libraries a file needs: calls need(id, slots, ctx) for each; 0, MVX2_EFORMAT, or the first
 * nonzero result of need (the caller loads / references them before mvx2_load) */
int32_t mvx2_requires(const uint8_t *f, uint32_t len, int32_t (*need)(uint8_t id, uint16_t slots, void *ctx), void *ctx);

/* the stack and flags of a file before loading it (the size of the first task's stack); 0 or MVX2_EFORMAT */
int32_t mvx2_peek(const uint8_t *f, uint32_t len, uint32_t *stack_size, uint16_t *flags, uint8_t *lib_id);
/* the name in the strings (correction 58) into out (size bytes, cut at a whole UTF-8 character); its length,
 * 0: none or a damaged file */
uint32_t mvx2_name(const uint8_t *f, uint32_t len, char *out, uint32_t size);

/* load the file f (len bytes): check it all, allocate, copy, clear the bss, relocate, bind. 0 or MVX2_E*;
 * on an error nothing stays allocated. */
int32_t mvx2_load(const uint8_t *f, uint32_t len, const struct mvx2_env *env, struct mvx2_loaded *out);
#endif
