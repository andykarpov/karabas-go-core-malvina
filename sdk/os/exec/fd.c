/* Malvina OS dos (О2): descriptors, only the console so far. 0 = stdin: nothing to read yet (end of
 * file); 1, 2 = stdout / stderr: the debug console (exec's __mv_kdebug: waits for room, keeps
 * MV_SIG_BREAK). Files, pipes, terminals and per-process tables: О3. */
#include "exec.h"
#include "dos.h"

void __mv_kdebug(const char *s);

int32_t mv_write(int32_t fd, const void *buf, uint32_t n)
{
	if (fd != 1 && fd != 2) return MV_EBADF;
	const uint8_t *b = buf;
	char line[129];
	uint32_t k = 0;
	for (uint32_t i = 0; i < n; i++) {
		if (b[i]) line[k++] = (char)b[i];
		if (k == sizeof line - 1 || (k && (b[i] == '\n' || i == n - 1))) { line[k] = 0; __mv_kdebug(line); k = 0; }
	}
	return (int32_t)n;
}

int32_t mv_read(int32_t fd, void *buf, uint32_t n) { (void)buf; (void)n; return fd == 0 ? 0 : MV_EBADF; }
mv_err_t mv_close(int32_t fd) { return fd >= 0 && fd <= 2 ? 0 : MV_EBADF; }
mv_err_t mv_seek(int32_t fd, int64_t offset, int32_t whence, int64_t *pos)
{
	(void)offset; (void)whence; (void)pos;
	return fd >= 0 && fd <= 2 ? MV_EINVAL : MV_EBADF;   /* a console has no position */
}
int32_t mv_isatty(int32_t fd) { return fd >= 0 && fd <= 2 ? 1 : MV_EBADF; }
