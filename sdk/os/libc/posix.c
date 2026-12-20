/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS libc (О2, О3.5): the POSIX calls on the descriptors, names and environment of dos: those
 * picolibc's stdio makes (bufio: read / write / lseek / close; fopen: open; remove: unlink) and those a
 * program calls itself (stat, mkdir, opendir ...). errno = -MV_E* (the codes are POSIX numbers). The
 * environment is the OS's (mv_getenv / mv_setenv): no environ, no putenv. */
#include <unistd.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/stat.h>
#include "exec.h"
#include "dos.h"

static int fail(int32_t r) { errno = (int)-r; return -1; }

ssize_t read(int fd, void *buf, size_t n) { int32_t r = mv_read(fd, buf, n); return r < 0 ? fail(r) : r; }
ssize_t write(int fd, const void *buf, size_t n) { int32_t r = mv_write(fd, buf, n); return r < 0 ? fail(r) : r; }
int close(int fd) { int32_t r = mv_close(fd); return r < 0 ? fail(r) : 0; }
int isatty(int fd) { return mv_isatty(fd) == 1; }
int dup(int fd) { int32_t r = mv_dup(fd); return r < 0 ? fail(r) : r; }
int dup2(int fd, int to) { int32_t r = mv_dup2(fd, to); return r < 0 ? fail(r) : r; }

off_t lseek(int fd, off_t offset, int whence)
{
	int64_t pos;
	int32_t r = mv_seek(fd, offset, whence, &pos);
	return r < 0 ? fail(r) : (off_t)pos;
}

static int ok(int32_t r) { return r < 0 ? fail(r) : 0; }

int open(const char *path, int flags, ...)
{
	va_list ap;
	va_start(ap, flags);
	unsigned mode = (flags & O_CREAT) ? va_arg(ap, unsigned) : 0;
	va_end(ap);
	int32_t r = mv_open(path, (uint32_t)flags, mode);
	return r < 0 ? fail(r) : r;
}

static int st_from(int32_t r, const struct mv_stat *m, struct stat *st)
{
	if (r < 0) return fail(r);
	memset(st, 0, sizeof *st);
	st->st_dev = m->volume;
	st->st_mode = m->mode;
	st->st_nlink = 1;
	st->st_size = (off_t)m->bytes;
	st->st_blksize = 512;
	st->st_blocks = (blkcnt_t)((m->bytes + 511) / 512);
	st->st_mtim.tv_sec = st->st_atim.tv_sec = st->st_ctim.tv_sec = m->mtime;
	return 0;
}
int stat(const char *path, struct stat *st)
{
	struct mv_stat m; m.size = sizeof m;
	return st_from(mv_stat(path, &m), &m, st);
}
int lstat(const char *path, struct stat *st) { return stat(path, st); }    /* FAT: no links */
int fstat(int fd, struct stat *st)
{
	struct mv_stat m; m.size = sizeof m;
	return st_from(mv_fstat(fd, &m), &m, st);
}
int mkdir(const char *path, mode_t mode) { return ok(mv_mkdir(path, mode)); }
int rmdir(const char *path) { return ok(mv_rmdir(path)); }
int unlink(const char *path) { return ok(mv_unlink(path)); }
int rename(const char *from, const char *to) { return ok(mv_rename(from, to)); }
int chdir(const char *path) { return ok(mv_chdir(path)); }
int fsync(int fd) { return ok(mv_fsync(fd)); }
int ftruncate(int fd, off_t n) { return n < 0 ? fail(MV_EINVAL) : ok(mv_ftruncate(fd, (uint64_t)n)); }
int truncate(const char *path, off_t n)
{
	int32_t fd = mv_open(path, MV_O_WRONLY, 0);
	if (fd < 0) return fail(fd);
	int32_t r = n < 0 ? MV_EINVAL : mv_ftruncate(fd, (uint64_t)n);
	mv_close(fd);
	return ok(r);
}
/* buf NULL: a new one (size 0: as long as needed), as glibc does */
char *getcwd(char *buf, size_t size)
{
	char *own = 0;
	if (!buf) {
		if (!size) size = 512;
		if (!(buf = own = malloc(size))) { errno = ENOMEM; return 0; }
	}
	int32_t r = size ? mv_getcwd(buf, (uint32_t)size) : MV_EINVAL;
	if (r < 0) { free(own); fail(r); return 0; }
	return buf;
}
int access(const char *path, int mode)
{
	struct mv_stat m; m.size = sizeof m;
	int32_t r = mv_stat(path, &m);
	if (r < 0) return fail(r);
	if ((mode & W_OK) && (m.attr & 1)) return fail(MV_EACCES);   /* FAT read-only */
	return 0;
}

int setenv(const char *name, const char *value, int overwrite)
{
	if (!value) return fail(MV_EINVAL);
	if (!overwrite && mv_getenv(name)) return 0;
	return ok(mv_setenv(name, value));
}
int unsetenv(const char *name) { return ok(mv_setenv(name, 0)); }

/* directories: DIR of picolibc's dirent.h, its fd a directory descriptor of dos */
DIR *opendir(const char *path)
{
	int32_t dd = mv_opendir(path);
	if (dd < 0) { fail(dd); return 0; }
	DIR *d = malloc(sizeof *d);
	if (!d) { mv_close(dd); errno = ENOMEM; return 0; }
	d->fd = dd;
	return d;
}
struct dirent *readdir(DIR *d)
{
	struct mv_dirent e; e.size = sizeof e;
	int32_t r = mv_readdir(d->fd, &e);
	if (r == MV_ENOENT) return 0;           /* the end: errno unchanged */
	if (r < 0) { fail(r); return 0; }
	d->dirent.d_ino = 0;
	d->dirent.d_type = (e.mode & MV_S_IFMT) == MV_S_IFDIR ? DT_DIR : DT_REG;
	strncpy(d->dirent.d_name, e.name, sizeof d->dirent.d_name - 1);
	d->dirent.d_name[sizeof d->dirent.d_name - 1] = 0;
	return &d->dirent;
}
void rewinddir(DIR *d) { mv_rewinddir(d->fd); }
int closedir(DIR *d)
{
	int32_t r = mv_close(d->fd);
	free(d);
	return ok(r);
}
int dirfd(DIR *d) { return d->fd; }

/* the process's id (its first task) */
pid_t getpid(void)
{
	struct mv_task_info ti;
	ti.size = sizeof ti;
	return mv_task_info(mv_task_self(), &ti) < 0 ? -1 : (pid_t)ti.process;
}

/* the environment of the process is the OS's (mv_exec's envp): picolibc's own environ is not linked */
char *getenv(const char *name) { return (char *)mv_getenv(name); }

/* О5.1-О5.2: pipes, mv_fcntl, mv_poll, the small termios of the terminals (correction 55). The numbers of
 * F_*, FD_CLOEXEC, O_NONBLOCK, POLL* are picolibc's (apicheck); struct pollfd has mv_pollfd's layout. */
#include <poll.h>
#include <termios.h>

int pipe(int fd[2]) { return ok(mv_pipe((int32_t *)fd)); }

int fcntl(int fd, int cmd, ...)
{
	va_list ap;
	va_start(ap, cmd);
	int arg = cmd == F_SETFD || cmd == F_SETFL ? va_arg(ap, int) : 0;
	va_end(ap);
	int32_t r = mv_fcntl(fd, cmd, arg);
	return r < 0 ? fail(r) : r;
}

int poll(struct pollfd fds[], nfds_t n, int timeout_ms)
{
	uint32_t us = timeout_ms < 0 ? MV_FOREVER : (uint32_t)timeout_ms >= MV_FOREVER / 1000 ? MV_FOREVER - 1 : (uint32_t)timeout_ms * 1000;
	int32_t r = mv_poll((struct mv_pollfd *)fds, (uint32_t)n, us);
	return r < 0 ? fail(r) : r;
}

static int tty_of(int fd, struct mv_tty *t)
{
	t->size = sizeof *t;
	int32_t r = mv_tty_get(fd, t);
	return r < 0 ? fail(r) : 0;
}

int tcgetattr(int fd, struct termios *p)
{
	struct mv_tty t;
	if (tty_of(fd, &t)) return -1;
	memset(p, 0, sizeof *p);
	p->c_lflag = (t.mode & MV_TTY_ECHO ? ECHO | ECHOE : 0) | (t.mode & MV_TTY_CANON ? ICANON : 0) | (t.mode & MV_TTY_SIGNALS ? ISIG : 0);
	p->c_oflag = t.mode & MV_TTY_CRLF ? OPOST | ONLCR : 0;
	p->c_cc[VMIN] = 1;
	return 0;
}

/* the modes only (the rest of termios has no meaning here); every `when` is TCSANOW. The slave's mv_tty_set writes the
 * mode and fg_process: read and written under mv_forbid, so a fg_process set meanwhile (the terminal's, just after it
 * started this program) is not written back as 0 (Б1.9: o5term's Ctrl+C lost so) */
int tcsetattr(int fd, int when, const struct termios *p)
{
	(void)when;
	struct mv_tty t;
	mv_forbid();
	if (tty_of(fd, &t)) { mv_permit(); return -1; }
	t.mode = (p->c_lflag & ECHO ? MV_TTY_ECHO : 0) | (p->c_lflag & ICANON ? MV_TTY_CANON : 0) | (p->c_lflag & ISIG ? MV_TTY_SIGNALS : 0) |
	         ((p->c_oflag & (OPOST | ONLCR)) == (OPOST | ONLCR) ? MV_TTY_CRLF : 0);
	int r = ok(mv_tty_set(fd, &t));
	mv_permit();
	return r;
}

int tcgetwinsize(int fd, struct winsize *w)
{
	struct mv_tty t;
	if (tty_of(fd, &t)) return -1;
	w->ws_row = t.rows;
	w->ws_col = t.cols;
	return 0;
}
int tcsetwinsize(int fd, const struct winsize *w)   /* the master's (the terminal program's) */
{
	struct mv_tty t;
	if (tty_of(fd, &t)) return -1;
	t.rows = w->ws_row;
	t.cols = w->ws_col;
	return ok(mv_tty_set(fd, &t));
}

pid_t tcgetpgrp(int fd)
{
	struct mv_tty t;
	return tty_of(fd, &t) ? -1 : (pid_t)t.fg_process;
}
int tcsetpgrp(int fd, pid_t p)          /* the process that gets the keys and Ctrl+C (the slave's) */
{
	struct mv_tty t;
	mv_forbid();                            /* the mode kept as it is now (see tcsetattr) */
	if (tty_of(fd, &t)) { mv_permit(); return -1; }
	t.fg_process = (uint32_t)p;
	int r = ok(mv_tty_set(fd, &t));
	mv_permit();
	return r;
}
