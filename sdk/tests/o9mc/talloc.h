/* o9ed: the editors' core built with allocations that fail when the test says (tests/o9mc/edhost.c) */
#include <stddef.h>
void *t_malloc(size_t n); void *t_realloc(void *p, size_t n); void *t_calloc(size_t a, size_t b);
#define malloc t_malloc
#define realloc t_realloc
#define calloc t_calloc
