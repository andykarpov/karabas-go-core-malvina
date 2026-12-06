/* Malvina OS dos (О2, О3.5): what a descriptor is. The console - the debug console of the board: reads
 * give the end of file at once, writes go out by lines (exec's __mv_kdebug: waits for room, keeps
 * MV_SIG_BREAK) - is known here, in the caller, by a mask per process: a console write never makes the
 * round trip to fs. Every other open descriptor is fs's (os/dos/fs.c), which skips the console's numbers
 * when it picks the lowest free one.
 *
 * A process starts with 0, 1, 2 on the console; mv_exec may give its child files instead (the child sets
 * its mask from its process block before its program runs: __mv_con_set). Pipes (О5.1): os/exec/stream.c,
 * known by a mask of the process too (__mv_loc_of), so a file's read pays no look at the pipes. */
#include "exec.h"
#include "dos.h"
#include "../kernel/kernel.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_read(int32_t fd, void *buf, uint32_t n);
int32_t __mv_fs_write(int32_t fd, const void *buf, uint32_t n);
mv_err_t __mv_fs_close(int32_t fd);
mv_err_t __mv_fs_seek(int32_t fd, int64_t offset, int32_t whence, int64_t *pos);
mv_err_t __mv_fs_fstat(int32_t fd, struct mv_stat *st);
mv_err_t __mv_fs_fsync(int32_t fd);
mv_err_t __mv_fs_ftruncate(int32_t fd, uint64_t bytes);
uint32_t __mv_loc_of(mv_tid_t proc);
int32_t __mv_stream_read(int32_t fd, void *buf, uint32_t n);
int32_t __mv_stream_write(int32_t fd, const void *buf, uint32_t n);
mv_err_t __mv_stream_close(int32_t fd);
mv_err_t __mv_stream_fstat(int32_t fd, struct mv_stat *st);
int32_t __mv_stream_isatty(int32_t fd);

/* the console's descriptors of a process, by its slot; an entry counts only while its id is the
 * process's (a process that never changed them: 0, 1, 2) */
static struct { mv_tid_t proc; uint32_t mask; } con[K_TASKS];
#define CON_START 7u

uint32_t __mv_con_of(mv_tid_t proc)
{
	return con[proc & 0xFF].proc == proc ? con[proc & 0xFF].mask : CON_START;
}
void __mv_con_set(mv_tid_t proc, uint32_t mask)
{
	mv_forbid();
	con[proc & 0xFF].proc = proc;
	con[proc & 0xFF].mask = mask;
	mv_permit();
}
static int is_con(int32_t fd)
{
	return fd >= 0 && fd < 32 && (__mv_con_of(K_PUB->cur->process) >> fd & 1);
}
static int is_str(int32_t fd)
{
	return fd >= 0 && fd < 32 && (__mv_loc_of(K_PUB->cur->process) >> fd & 1);
}

int32_t mv_write(int32_t fd, const void *buf, uint32_t n)
{
	if (is_str(fd)) return __mv_stream_write(fd, buf, n);
	if (!is_con(fd)) return __mv_fs_write(fd, buf, n);
	const uint8_t *b = buf;
	char line[129];
	uint32_t k = 0;
	for (uint32_t i = 0; i < n; i++) {
		if (b[i]) line[k++] = (char)b[i];
		if (k == sizeof line - 1 || (k && (b[i] == '\n' || i == n - 1))) { line[k] = 0; __mv_kdebug(line); k = 0; }
	}
	return (int32_t)n;
}

int32_t mv_read(int32_t fd, void *buf, uint32_t n)
{
	if (is_str(fd)) return __mv_stream_read(fd, buf, n);
	return is_con(fd) ? 0 : __mv_fs_read(fd, buf, n);    /* the console: nothing to read yet */
}
mv_err_t mv_close(int32_t fd)
{
	if (is_str(fd)) return __mv_stream_close(fd);
	if (!is_con(fd)) return __mv_fs_close(fd);
	mv_tid_t p = K_PUB->cur->process;
	__mv_con_set(p, __mv_con_of(p) & ~(1u << fd));
	return 0;
}
mv_err_t mv_seek(int32_t fd, int64_t offset, int32_t whence, int64_t *pos)
{
	if (is_str(fd)) return MV_ESPIPE;
	return is_con(fd) ? MV_EINVAL : __mv_fs_seek(fd, offset, whence, pos);  /* a console has no position */
}
mv_err_t mv_fstat(int32_t fd, struct mv_stat *st)
{
	if (is_str(fd)) return __mv_stream_fstat(fd, st);
	if (!is_con(fd)) return __mv_fs_fstat(fd, st);
	if (!st || st->size < 8) return MV_EINVAL;
	uint32_t n = st->size < sizeof *st ? st->size : sizeof *st;
	struct mv_stat c = { n, MV_S_IFCHR | 0666, 0, 0, 0, 0 };
	for (uint32_t i = 0; i < n; i++) ((uint8_t *)st)[i] = ((uint8_t *)&c)[i];
	return 0;
}
mv_err_t mv_fsync(int32_t fd) { return is_str(fd) ? MV_EINVAL : is_con(fd) ? 0 : __mv_fs_fsync(fd); }
mv_err_t mv_ftruncate(int32_t fd, uint64_t bytes) { return is_str(fd) ? MV_EINVAL : is_con(fd) ? MV_EINVAL : __mv_fs_ftruncate(fd, bytes); }
int32_t mv_isatty(int32_t fd)
{
	if (is_str(fd)) return __mv_stream_isatty(fd);   /* a terminal's slave end: 1; a pipe, a master: 0 */
	if (is_con(fd)) return 1;
	struct mv_stat st = { 8 };
	int32_t r = __mv_fs_fstat(fd, &st);
	return r < 0 ? r : 0;
}
