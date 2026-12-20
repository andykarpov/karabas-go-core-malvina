/* o6icons: the OS calls icons.c uses, on a folder of the PC (iconhost.c) */
#ifndef FAKE_EXEC_H
#define FAKE_EXEC_H
#include <stdint.h>
#include <stddef.h>
#include "../../../os/include/os/types.h"
#define MV_O_RDONLY 0
#define MV_O_RDWR 2
#define MV_O_CREAT 0x40
#define MV_S_IFMT 0170000
#define MV_S_IFDIR 0040000
struct mv_dirent { uint32_t size, mode; uint64_t bytes; int64_t mtime; char name[256]; };
int32_t mv_open(const char *p, uint32_t flags, uint32_t mode);
int32_t mv_read(int32_t fd, void *b, uint32_t n);
int32_t mv_write(int32_t fd, const void *b, uint32_t n);
int32_t mv_seek(int32_t fd, int64_t off, int32_t whence, int64_t *pos);
int32_t mv_close(int32_t fd);
int32_t mv_mkdir(const char *p, uint32_t mode);
int32_t mv_opendir(const char *p);
int32_t mv_readdir(int32_t d, struct mv_dirent *e);
#endif
