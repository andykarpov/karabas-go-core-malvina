/* The big pictures: shick.dat (tools/mkdat.py), on the SD2 card or in the disk image, as the games have theirs */
#ifndef RES_H
#define RES_H
#include <stdint.h>
int32_t res_open(const char *name);          /* how long it is; -1: no file, a file of another build, no such name */
int res_read(void *p, uint32_t n);           /* the next n bytes of it; 1 done. p even */
#endif
