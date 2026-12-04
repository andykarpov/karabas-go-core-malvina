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

mv_err_t mv_stat(const char *path, struct mv_stat *st)
{
	struct fs_req r = { .path = path, .buf = st, .n = st ? st->size : 0 };
	return __mv_fs_call(&r, FS_STAT);
}

mv_err_t mv_fstat(int32_t fd, struct mv_stat *st)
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
