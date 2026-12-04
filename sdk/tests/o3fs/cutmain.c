/* О3 o3cut, the first task of the OS image: a fixed sequence of writes on /disk, "STEP k" on the console
 * after each one has returned. tests/o3fs/cut.sh cuts the power after every N-th sector write and checks
 * the image on the host: what the finished steps wrote is there, whole; what was being written is old or
 * a correct beginning; fsck finds at most clusters no file owns. Contents: byte i of a file = (i * 7 + k)
 * & 0xFF, k = the file's own number. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "fs.h"

void __mv_kdebug(const char *s);
mv_err_t __mv_fs_quit(void);

static uint8_t data[20000];
static void fill(uint32_t k, uint32_t from, uint32_t n) { for (uint32_t i = 0; i < n; i++) data[i] = (uint8_t)((from + i) * 7 + k); }
static int bad;
static void step(int k, int ok)
{
	char b[48];
	snprintf(b, sizeof b, "STEP %d%s\n", k, ok ? "" : " FAILED");
	__mv_kdebug(b);
	if (!ok) bad++;
}
static int put(int32_t fd, uint32_t k, uint32_t from, uint32_t n, uint32_t chunk)
{
	for (uint32_t done = 0; done < n; done += chunk) {
		uint32_t c = n - done < chunk ? n - done : chunk;
		fill(k, from + done, c);
		if (mv_write(fd, data, c) != (int32_t)c) return 0;
	}
	return 1;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	const uint32_t WR = MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC;
	if (__mv_fs_start()) { __mv_kdebug("fs: no start\n"); return 1; }
	int32_t fd = mv_open("/disk/w1.bin", WR, 0644);
	step(1, fd >= 3 && put(fd, 1, 0, 3000, 3000) && mv_close(fd) == 0);
	fd = mv_open("/disk/w2.bin", WR, 0644);
	step(2, fd >= 3 && put(fd, 2, 0, 20000, 1000) && mv_close(fd) == 0);
	step(3, mv_mkdir("/disk/d", 0755) == 0 && (fd = mv_open("/disk/d/w3.bin", WR, 0644)) >= 3 && put(fd, 3, 0, 7000, 7000) && mv_close(fd) == 0);
	fd = mv_open("/disk/w1.bin", MV_O_WRONLY | MV_O_APPEND, 0);
	step(4, fd >= 3 && put(fd, 1, 3000, 2000, 500) && mv_close(fd) == 0);
	step(5, mv_rename("/disk/w2.bin", "/disk/w2r.bin") == 0);
	step(6, mv_unlink("/disk/d/w3.bin") == 0 && mv_rmdir("/disk/d") == 0);
	fd = mv_open("/disk/w4.bin", WR, 0644);
	step(7, fd >= 3 && put(fd, 4, 0, 10000, 4096) && mv_ftruncate(fd, 4000) == 0 && mv_close(fd) == 0);
	__mv_fs_quit();
	char b[32];
	snprintf(b, sizeof b, "O3CUT END %d\n", bad);
	__mv_kdebug(b);
	return bad;
}
