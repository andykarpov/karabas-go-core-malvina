/* О31 o31inst: the OS calls of csys.c and sysup.c, on a folder of the PC (insthost.c) */
#ifndef FAKE_EXEC_H
#define FAKE_EXEC_H
#include <stdint.h>
#include <stddef.h>
#include "../../../os/include/os/types.h"
#define MV_O_RDONLY 0
#define MV_O_WRONLY 1
#define MV_O_CREAT 0x40
#define MV_O_TRUNC 0x200
#define MV_S_IFMT 0170000
#define MV_S_IFDIR 0040000
#define MV_S_IFREG 0100000
struct mv_stat { uint32_t size; uint64_t bytes; };
struct mv_dirent { uint32_t size; uint32_t mode; char name[256]; };
struct mv_os_info { uint32_t size; uint16_t version; uint32_t release, patch, system; };
int32_t mv_os_info(struct mv_os_info *o);
int32_t mv_open(const char *p, uint32_t flags, uint32_t mode);
int32_t mv_read(int32_t fd, void *b, uint32_t n);
int32_t mv_write(int32_t fd, const void *b, uint32_t n);
int32_t mv_close(int32_t fd);
int32_t mv_stat(const char *p, struct mv_stat *st);
int32_t mv_unlink(const char *p);
int32_t mv_rename(const char *a, const char *b);
int32_t mv_mkdir(const char *p, uint32_t mode);
int32_t mv_rmdir(const char *p);
int32_t mv_opendir(const char *p);
int32_t mv_readdir(int32_t d, struct mv_dirent *e);
#endif
