/* О24 o24pkg: the OS calls pkg.c uses, on a folder of the PC (pkghost.c) */
#ifndef FAKE_EXEC_H
#define FAKE_EXEC_H
#include <stdint.h>
#include <stddef.h>
#include "../../../os/include/os/types.h"
#define MV_O_RDONLY 0
struct mv_stat { uint32_t size; };
struct mv_dirent { uint32_t size; char name[256]; };
void *mv_alloc(uint32_t n, uint32_t flags);
void mv_free(void *p);
int32_t mv_open(const char *p, uint32_t flags, uint32_t mode);
int32_t mv_read(int32_t fd, void *b, uint32_t n);
int32_t mv_close(int32_t fd);
int32_t mv_stat(const char *p, struct mv_stat *st);
int32_t mv_unlink(const char *p);
int32_t mv_rename(const char *a, const char *b);
int32_t mv_mkdir(const char *p, uint32_t mode);
int32_t mv_rmdir(const char *p);
int32_t mv_opendir(const char *p);
int32_t mv_readdir(int32_t d, struct mv_dirent *e);
#endif
