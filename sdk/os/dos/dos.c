/* Malvina OS dos (О3): the slots on files, in the calling task: a request to the fs task (os/dos/fs.c),
 * then the wait for its answer. The wait cannot be cut short (not by MV_SIG_BREAK either): fs may still
 * write into the caller's buffers until it has answered. */
#include <string.h>
#include "fs.h"
#include "pkg.h"
#include "sysup.h"
#include "../kernel/kernel.h"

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

int32_t __mv_usb_open(uint32_t flags);
int32_t mv_open(const char *path, uint32_t flags, uint32_t mode)
{
	(void)mode;
	if (path && !strcmp(path, "/dev/usb")) return __mv_usb_open(flags);   /* О25: os/exec/stream.c */
	struct fs_req r = { .path = path, .flags = flags };
	return __mv_fs_call(&r, FS_OPEN);
}

uint32_t __mv_loc_of(mv_tid_t proc);
uint32_t __mv_con_of(mv_tid_t proc);
void __mv_con_set(mv_tid_t proc, uint32_t mask);
int __mv_stream_is(int32_t fd);
int32_t __mv_stream_dup(int32_t fd, int32_t to);
mv_err_t __mv_stream_close(int32_t fd);
int32_t __mv_stream_fcntl(int32_t fd, int32_t cmd, int32_t arg);
int32_t __mv_stream_poll(struct mv_pollfd *fds, uint32_t n, uint32_t timeout_us, const uint16_t *other);

static int is_str(int32_t fd) { return fd >= 0 && fd < 32 && (__mv_loc_of(K_PUB->cur->process) >> fd & 1); }

int32_t __mv_fs_reserve(void)           /* os/exec/stream.c: a number for a pipe's end */
{
	struct fs_req r = { 0 };
	return __mv_fs_call(&r, FS_RESERVE);
}

int32_t mv_dup(int32_t fd)
{
	if (is_str(fd)) return __mv_stream_dup(fd, -1);
	struct fs_req r = { .fd = fd, .pos = -1 };
	return __mv_fs_call(&r, FS_DUP);
}

/* dup2: the number 'to' is closed first, whatever it names (a pipe's end here, a file / the console by fs) */
int32_t mv_dup2(int32_t fd, int32_t to)
{
	if (to < 0 || to >= 32) return MV_EBADF;
	if (is_str(fd)) {
		if (!__mv_stream_is(fd)) return MV_EBADF;
		if (to == fd) return to;
		if (is_str(to)) __mv_stream_close(to);
		else {
			mv_tid_t p = K_PUB->cur->process;
			uint32_t con = __mv_con_of(p);
			if (con >> to & 1) __mv_con_set(p, con & ~(1u << to));
			else { struct fs_req c = { .fd = to }; __mv_fs_call(&c, FS_CLOSE); }   /* none: MV_EBADF, nothing to close */
		}
		return __mv_stream_dup(fd, to);
	}
	if (is_str(to)) {
		struct mv_stat st = { 8 };     /* fd must be open before 'to' goes (POSIX: an error leaves 'to' as it was) */
		mv_tid_t p = K_PUB->cur->process;
		if (!(__mv_con_of(p) >> fd & 1)) {
			struct fs_req c = { .fd = fd, .buf = &st, .n = 8 };
			int32_t e = __mv_fs_call(&c, FS_FSTAT);
			if (e < 0) return e == MV_ENOSYS ? MV_EBADF : e;
		}
		__mv_stream_close(to);
	}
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
int32_t __mv_safe_mode(void)             /* О28 */
{
	struct mv_os_info oi = { .size = sizeof oi };
	mv_os_info(&oi);
	return (oi.boot_flags & MV_BOOT_SAFE) != 0;
}
static int32_t sys_now(void)             /* О31: SYS_A..: a system of the card runs */
{
	struct mv_os_info oi = { .size = sizeof oi };
	mv_os_info(&oi);
	return (int32_t)oi.system;
}
int32_t __mv_system(void) { return sys_now(); }
int32_t __mv_sys_up(void) { return __mv_safe_mode() ? 0 : sys_up(sys_now()); }          /* the desktop is there: this system works */
int32_t __mv_sys_fell(void) { return __mv_safe_mode() ? 0 : sys_fell(); }
mv_err_t __mv_fs_end(int32_t how)        /* what is open for writing synced, then fs ends: 1 an error: it goes on, 2 it ends all the same; 3: synced only */
{
	struct fs_req r = { .n = (uint32_t)how };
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
/* is fd open, and what is it: 1 the console, 2 a file / directory of fs, MV_EBADF none */
static int32_t kind_of(int32_t fd)
{
	if (fd < 0 || fd >= 32) return MV_EBADF;
	if (__mv_con_of(K_PUB->cur->process) >> fd & 1) return 1;
	struct mv_stat st = { 8 };
	struct fs_req c = { .fd = fd, .buf = &st, .n = 8 };
	int32_t e = __mv_fs_call(&c, FS_FSTAT);
	return e < 0 ? (e == MV_ENOSYS ? MV_EBADF : e) : 2;
}

/* О5.1 (correction 55): a pipe's end has its flags; the console and fs's descriptors never wait, so
 * MV_O_NONBLOCK on them is accepted and changes nothing; FD_CLOEXEC: nothing but 0-2 is inherited anyway */
int32_t mv_fcntl(int32_t fd, int32_t cmd, int32_t arg)
{
	if (is_str(fd)) return __mv_stream_fcntl(fd, cmd, arg);
	int32_t k = kind_of(fd);
	if (k < 0) return k;
	switch (cmd) {
	case MV_F_GETFD: return 0;
	case MV_F_SETFD: return 0;
	case MV_F_GETFL: return MV_O_RDWR;
	case MV_F_SETFL: return 0;
	default: return MV_EINVAL;
	}
}
mv_err_t mv_ioctl(int32_t fd, uint32_t cmd, void *arg) { (void)fd; (void)cmd; (void)arg; return MV_ENOTTY; }

int32_t mv_poll(struct mv_pollfd *fds, uint32_t n, uint32_t timeout_us)
{
	if (n > 32 || (n && !fds)) return MV_EINVAL;
	uint16_t other[32];
	for (uint32_t i = 0; i < n; i++) {     /* not a pipe's end: always ready for what it asks (the console: end of input) */
		other[i] = 0;
		if (fds[i].fd < 0 || is_str(fds[i].fd)) continue;
		int32_t k = kind_of(fds[i].fd);
		if (k < 0) return k;
		other[i] = fds[i].events & (MV_POLL_IN | MV_POLL_OUT);
	}
	return __mv_stream_poll(fds, n, timeout_us, other);
}
mv_err_t mv_volume_watch(mv_port_t *p, uint32_t type)
{
	struct fs_req r = { .buf = p, .n = type };
	return __mv_fs_call(&r, FS_WATCH);
}
mv_err_t mv_dir_watch(mv_port_t *p, uint32_t type, const char *dir)   /* correction 71 (Б1.2) */
{
	if (!p) return MV_EINVAL;
	struct fs_req r = { .buf = p, .n = type, .path = dir };
	return __mv_fs_call(&r, FS_DIRWATCH);
}
/* О23: the firmware looks for the card when it has nothing else to do after the core's load: at a cold start it may be
 * found after fs has started. Waited for until STATE_WAIT_US of the system's clock, not longer */
#define STATE_WAIT_US 1500000
void __mv_stage(const char *s);
int32_t __mv_state_start(void)
{
	struct mv_volume v;
	__mv_stage("looking for the SD2 card");
	for (;;) {
		memset(&v, 0, sizeof v);
		v.size = sizeof v;
		if (mv_volume_info(2, &v) < 0) return 0;        /* not the two-disk mode */
		if ((v.flags & MV_VOL_PRESENT) || mv_time_us() >= STATE_WAIT_US) break;
		mv_sleep_us(50000);
	}
	struct fs_req r = { 0 };
	__mv_stage("the settings on the SD2 card");
	int32_t on = __mv_fs_call(&r, FS_STATE);
	if (on == 1 && !__mv_safe_mode()) {     /* О24: the packages on the card, before any program runs (pkg.h) */
		struct mv_os_info oi = { .size = sizeof oi };
		mv_os_info(&oi);
		__mv_stage("the programs on the SD2 card");
		pkg_start(oi.version);
	}
	return on;
}
