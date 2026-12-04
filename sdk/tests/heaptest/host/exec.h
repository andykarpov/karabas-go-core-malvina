/* heaptest: what os/libc/malloc.c takes from exec, on the host (heaptest.c gives them) */
#include <stdint.h>
#define MV_MEM_CLEAR    0x0001
#define MV_MEM_ALIGN16  0x0004
#define MV_MEM_PROCESS  0x0008
void *mv_alloc(uint32_t size, uint32_t flags);
void mv_free(void *p);
void *mv_realloc(void *p, uint32_t size);
void mv_forbid(void);
void mv_permit(void);
