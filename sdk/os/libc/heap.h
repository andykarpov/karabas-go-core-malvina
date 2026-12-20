/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS libc: the heap's state in the block of a process (proc.c keeps HEAP_BINS pointers, malloc.c uses them) */
#ifndef MV_LIBC_HEAP_H
#define MV_LIBC_HEAP_H
#include <stdint.h>
#define HEAP_BINS 38                    /* 31 bins of one size (16..256, by 8), 7 of a range (..512 .. 16K) */
struct mv_heap {
	void *bin[HEAP_BINS];             /* the free blocks of a size, doubly linked */
	uint32_t map[2];                  /* bit i: bin i not empty */
};
#endif
