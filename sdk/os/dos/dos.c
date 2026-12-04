/* Malvina OS dos (О3): the slots on files, in the calling task: a request to the fs task (os/dos/fs.c),
 * then the wait for its answer. The wait cannot be cut short (not by MV_SIG_BREAK either): fs may still
 * write into the caller's buffers until it has answered. */
#include "fs.h"

int32_t __mv_fs_call(struct fs_req *r, uint32_t type)
{
	mv_forbid();                            /* fs may end (the tests): the port is read once, in a forbid */
	mv_port_t *p = __mv_fs_port;
	if (!p) { mv_permit(); return MV_ENOSYS; }
	r->m.size = sizeof *r;
	r->m.reply = 0;
	r->m.type = type;
	r->done = 0;
	mv_signal_check(MV_SIG_DOS);            /* a late one from an earlier request */
	mv_msg_put(p, &r->m);
	mv_permit();
	while (!r->done) mv_wait(MV_SIG_DOS, MV_FOREVER);
	return r->result;
}

int32_t mv_open(const char *path, uint32_t flags, uint32_t mode)
{
	(void)mode;
	struct fs_req r = { .path = path, .flags = flags };
	return __mv_fs_call(&r, FS_OPEN);
}

int32_t mv_dup(int32_t fd)
{
	struct fs_req r = { .fd = fd, .pos = -1 };
	return __mv_fs_call(&r, FS_DUP);
}

int32_t mv_dup2(int32_t fd, int32_t to)
{
	if (to < 0) return MV_EBADF;
	struct fs_req r = { .fd = fd, .pos = to };
	return __mv_fs_call(&r, FS_DUP);
}

mv_err_t mv_stat(const char *path, struct mv_stat *st)
{
	struct fs_req r = { .path = path, .buf = st, .n = st ? st->size : 0 };
	return __mv_fs_call(&r, FS_STAT);
}

mv_err_t __mv_fs_fstat(int32_t fd, struct mv_stat *st)
{
	struct fs_req r = { .fd = fd, .buf = st, .n = st ? st->size : 0 };
	return __mv_fs_call(&r, FS_FSTAT);
}

int32_t mv_opendir(const char *path)
{
	struct fs_req r = { .path = path };
	return __mv_fs_call(&r, FS_OPENDIR);
}
mv_err_t mv_readdir(int32_t dd, struct mv_dirent *e)
{
	struct fs_req r = { .fd = dd, .buf = e, .n = e ? e->size : 0 };
	return __mv_fs_call(&r, FS_READDIR);
}
mv_err_t mv_rewinddir(int32_t dd)
{
	struct fs_req r = { .fd = dd };
	return __mv_fs_call(&r, FS_REWINDDIR);
}

/* the file part of mv_read / mv_close / mv_seek (os/exec/fd.c keeps the console's 0-2) */
int32_t __mv_fs_read(int32_t fd, void *buf, uint32_t n)
{
	struct fs_req r = { .fd = fd, .buf = buf, .n = n };
	return __mv_fs_call(&r, FS_READ);
}
mv_err_t __mv_fs_close(int32_t fd)
{
	struct fs_req r = { .fd = fd };
	return __mv_fs_call(&r, FS_CLOSE);
}
mv_err_t __mv_fs_seek(int32_t fd, int64_t offset, int32_t whence, int64_t *pos)
{
	struct fs_req r = { .fd = fd, .flags = (uint32_t)whence, .pos = offset };
	int32_t e = __mv_fs_call(&r, FS_SEEK);
	if (!e && pos) *pos = r.pos;
	return e;
}
mv_err_t __mv_fs_quit(void)
{
	struct fs_req r = { 0 };
	return __mv_fs_call(&r, FS_QUIT);
}

/* writes (О3.4) */
int32_t __mv_fs_write(int32_t fd, const void *buf, uint32_t n)
{
	struct fs_req r = { .fd = fd, .buf = (void *)buf, .n = n };
	return __mv_fs_call(&r, FS_WRITE);
}
mv_err_t __mv_fs_ftruncate(int32_t fd, uint64_t bytes)
{
	if (bytes > 0xFFFFFFFFu) return MV_EINVAL;
	struct fs_req r = { .fd = fd, .pos = (int64_t)bytes };
	return __mv_fs_call(&r, FS_TRUNCATE);
}
mv_err_t __mv_fs_fsync(int32_t fd)
{
	struct fs_req r = { .fd = fd };
	return __mv_fs_call(&r, FS_FSYNC);
}
static mv_err_t named(const char *path, uint32_t type)
{
	struct fs_req r = { .path = path };
	return __mv_fs_call(&r, type);
}
mv_err_t mv_unlink(const char *path) { return named(path, FS_UNLINK); }
mv_err_t mv_mkdir(const char *path, uint32_t mode) { (void)mode; return named(path, FS_MKDIR); }
mv_err_t mv_rmdir(const char *path) { return named(path, FS_RMDIR); }
mv_err_t mv_rename(const char *from, const char *to)
{
	struct fs_req r = { .path = from, .path2 = to };
	return __mv_fs_call(&r, FS_RENAME);
}
mv_err_t mv_utime(const char *path, int64_t mtime)
{
	struct fs_req r = { .path = path, .pos = mtime };
	return __mv_fs_call(&r, FS_UTIME);
}
mv_err_t mv_chattr(const char *path, uint32_t set, uint32_t clear)
{
	struct fs_req r = { .path = path, .flags = set, .clear = clear };
	return __mv_fs_call(&r, FS_CHATTR);
}

/* the working directory (О3.5) */
mv_err_t mv_chdir(const char *path)
{
	struct fs_req r = { .path = path, .flags = 1 };
	return __mv_fs_call(&r, FS_CHDIR);
}
int32_t mv_getcwd(char *buf, uint32_t size)
{
	struct fs_req r = { .buf = buf, .n = size };
	return __mv_fs_call(&r, FS_GETCWD);
}
/* mv_exec: a directory made absolute and plain into buf (its length), or MV_ENOENT / MV_ENOTDIR */
int32_t __mv_fs_realdir(const char *path, char *buf, uint32_t size)
{
	struct fs_req r = { .path = path, .buf = buf, .n = size };
	return __mv_fs_call(&r, FS_CHDIR);
}
/* the child of mv_exec, before its program: its 0-2 from the parent's map[3], its directory */
mv_err_t __mv_fs_inherit(const int32_t *map, const char *dir)
{
	struct fs_req r = { .buf = (void *)map, .path = dir };
	return __mv_fs_call(&r, FS_INHERIT);
}

/* the volumes (О3.6): ids 1 = /disk, 2 = /sd2 (the two-disk mode of the firmware) */
int32_t mv_volumes(uint32_t *ids, uint32_t max)
{
	struct fs_req r = { .buf = ids, .n = ids ? max : 0 };
	return __mv_fs_call(&r, FS_VOLUMES);
}
mv_err_t mv_volume_info(uint32_t id, struct mv_volume *v)
{
	struct fs_req r = { .fd = (int32_t)id, .buf = v, .n = v ? v->size : 0 };
	return __mv_fs_call(&r, FS_VOLINFO);
}

/* Published slots done in a later phase (pipes, terminals, devices: О5; volume events: with the shell):
 * MV_ENOSYS until then, so a program that calls one gets an error, not a jump to 0 */
int32_t mv_fcntl(int32_t fd, int32_t cmd, int32_t arg) { (void)fd; (void)cmd; (void)arg; return MV_ENOSYS; }
mv_err_t mv_ioctl(int32_t fd, uint32_t cmd, void *arg) { (void)fd; (void)cmd; (void)arg; return MV_ENOSYS; }
int32_t mv_poll(struct mv_pollfd *fds, uint32_t n, uint32_t timeout_us) { (void)fds; (void)n; (void)timeout_us; return MV_ENOSYS; }
mv_err_t mv_volume_watch(mv_port_t *p, uint32_t type) { (void)p; (void)type; return MV_ENOSYS; }
mv_err_t mv_pipe(int32_t fd[2]) { (void)fd; return MV_ENOSYS; }
mv_err_t mv_pty_open(int32_t *master, int32_t *slave) { (void)master; (void)slave; return MV_ENOSYS; }
mv_err_t mv_tty_get(int32_t fd, struct mv_tty *t) { (void)fd; (void)t; return MV_ENOSYS; }
mv_err_t mv_tty_set(int32_t fd, const struct mv_tty *t) { (void)fd; (void)t; return MV_ENOSYS; }
