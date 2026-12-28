/* О70.3 o70ftp: the dos calls of apps/mc/fjob.c on the PC (ftphost.c) */
#include "os/dos_types.h"
int32_t mv_open(const char *path, uint32_t flags, uint32_t mode);
mv_err_t mv_close(int32_t fd);
int32_t mv_read(int32_t fd, void *buf, uint32_t n);
int32_t mv_write(int32_t fd, const void *buf, uint32_t n);
mv_err_t mv_seek(int32_t fd, int64_t offset, int32_t whence, int64_t *pos);
mv_err_t mv_ftruncate(int32_t fd, uint64_t bytes);
mv_err_t mv_fsync(int32_t fd);
mv_err_t mv_stat(const char *path, struct mv_stat *st);
mv_err_t mv_unlink(const char *path);
mv_err_t mv_rename(const char *from, const char *to);
mv_err_t mv_mkdir(const char *path, uint32_t mode);
mv_err_t mv_rmdir(const char *path);
mv_err_t mv_utime(const char *path, int64_t mtime);
mv_err_t mv_chattr(const char *path, uint32_t set, uint32_t clear);
int32_t mv_opendir(const char *path);
mv_err_t mv_readdir(int32_t dd, struct mv_dirent *e);
mv_err_t mv_volume_info(uint32_t id, struct mv_volume *v);
