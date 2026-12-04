/* Malvina OS libc (О2): the POSIX calls picolibc's stdio makes (bufio: read / write / lseek / close),
 * on the descriptors of dos. errno = -MV_E* (the codes are POSIX numbers). */
#include <unistd.h>
#include <stdlib.h>
#include <errno.h>
#include <sys/stat.h>
#include "exec.h"
#include "dos.h"

static int fail(int32_t r) { errno = (int)-r; return -1; }

ssize_t read(int fd, void *buf, size_t n) { int32_t r = mv_read(fd, buf, n); return r < 0 ? fail(r) : r; }
ssize_t write(int fd, const void *buf, size_t n) { int32_t r = mv_write(fd, buf, n); return r < 0 ? fail(r) : r; }
int close(int fd) { int32_t r = mv_close(fd); return r < 0 ? fail(r) : 0; }
int isatty(int fd) { return mv_isatty(fd) == 1; }

off_t lseek(int fd, off_t offset, int whence)
{
	int64_t pos;
	int32_t r = mv_seek(fd, offset, whence, &pos);
	return r < 0 ? fail(r) : (off_t)pos;
}

int fstat(int fd, struct stat *st) { (void)fd; (void)st; return fail(MV_ENOSYS); }   /* О3 (mv_fstat) */

/* the process's id (its first task) */
pid_t getpid(void)
{
	struct mv_task_info ti;
	ti.size = sizeof ti;
	return mv_task_info(mv_task_self(), &ti) < 0 ? -1 : (pid_t)ti.process;
}

/* the environment of the process is the OS's (mv_exec's envp): picolibc's own environ is not linked */
char *getenv(const char *name) { return (char *)mv_getenv(name); }
