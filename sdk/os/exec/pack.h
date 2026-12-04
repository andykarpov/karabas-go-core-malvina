/* Malvina OS exec (О2): the file pack of the OS image (pack.c) */
#ifndef MV_PACK_H
#define MV_PACK_H
#include <stdint.h>
const uint8_t *__mv_pack_find(const char *path, uint32_t *size);    /* NULL: no such file */
int __mv_pack_entry(int i, const char **name, const uint8_t **data, uint32_t *size);   /* 0 past the end */
#endif
