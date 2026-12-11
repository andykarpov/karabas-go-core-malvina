/* О3 o3fs, the first task of the OS image: dos's files through the fs task (os/dos/fs.c), on the FAT
 * image the emulator mounts as BLK (tests/o3fs/mkimg.sh), and programs run from it. c comes from the
 * pack in the image. Every case also checks that nothing stays behind: free SRAM, task slots. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "libs.h"
#include "fs.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
mv_err_t __mv_fs_quit(void);
extern uint32_t __mv_fs_blk_timeouts, __mv_fs_cache_hits, __mv_fs_cache_misses;

static int bad;
static void say(const char *f, ...)
{
	char b[256];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-48s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-48s %s  %s\n", what, got, ok ? "ok" : "WRONG");
	if (!ok) { say("    want %s\n", want); bad++; }
}
static uint32_t sram_free(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m.sram_free; }
static int32_t ntasks(void) { uint32_t ids[64]; return mv_task_list(ids, 64); }

/* big.bin: BIG bytes of this generator (tests/o3fs/mkimg.sh makes the same) */
#define BIG 100000
static uint8_t big_at(uint32_t i, uint32_t *x) { (void)i; *x = *x * 1103515245u + 12345u; return (uint8_t)(*x >> 16); }
static uint8_t big[BIG];
static int big_same(const uint8_t *b, uint32_t from, uint32_t n)
{
	uint32_t x = 1;
	for (uint32_t i = 0; i < from; i++) big_at(i, &x);
	for (uint32_t i = 0; i < n; i++) if (b[i] != big_at(from + i, &x)) return 0;
	return 1;
}

static int32_t read_all(const char *path, uint8_t *to, uint32_t max, uint32_t step)
{
	int32_t fd = mv_open(path, MV_O_RDONLY, 0);
	if (fd < 0) return fd;
	uint32_t n = 0;
	for (;;) {
		int32_t got = mv_read(fd, to + n, n + step > max ? max - n : step);
		if (got < 0) { mv_close(fd); return got; }
		if (!got) break;
		n += (uint32_t)got;
	}
	mv_close(fd);
	return (int32_t)n;
}

/* a thread that reads big.bin while the first task reads other files */
static uint8_t big2[BIG];
static int32_t reader(void *arg)
{
	(void)arg;
	return read_all("/disk/big.bin", big2, BIG, 3000) == BIG && big_same(big2, 0, BIG) ? 0 : 1;
}

/* another process that opens files and ends without closing them */
static int32_t leaver(void *arg)
{
	(void)arg;
	for (int i = 0; i < 3; i++) if (mv_open("/disk/hello.txt", MV_O_RDONLY, 0) < 0) return 1;
	return mv_opendir("/disk/dir") < 0 ? 2 : 0;
}

/* a process that dies (a thread crashes, or it is killed) while fs reads big.bin into its buffer */
static uint8_t *volatile victim_buf;
static volatile uint32_t victim_delay;
static int32_t victim_reader(void *arg)
{
	(void)arg;
	for (;;) read_all("/disk/big.bin", victim_buf, BIG, BIG);
	return 0;
}
static int32_t victim(void *arg)
{
	victim_buf = mv_alloc(BIG, 0);          /* the process's memory: freed when it dies */
	struct mv_spawn sp = { sizeof sp, victim_reader, 0, 0, MV_PRI_NORMAL, { 0 }, "victim_reader" };
	mv_task_spawn(&sp);
	mv_sleep_us(victim_delay);
	if (arg) __asm__ volatile ("illegal");  /* the whole process goes, its reader inside fs */
	for (;;) mv_sleep_us(100000);           /* killed from outside */
	return 0;
}
static mv_tid_t fs_tid(void)
{
	uint32_t ids[64];
	int32_t n = mv_task_list(ids, 64);
	for (int32_t i = 0; i < n; i++) {
		struct mv_task_info ti = { sizeof ti };
		if (mv_task_info(ids[i], &ti) == 0 && !strcmp(ti.name, "fs")) return ids[i];
	}
	return 0;
}

/* another process while the first task has descriptors 3 and 4 open: its own 3, not their 4 */
static int32_t own_fds(void *arg)
{
	(void)arg;
	uint8_t x[4];
	int32_t fd = mv_open("/disk/big.bin", MV_O_RDONLY, 0);
	if (fd != 3) return 1;
	if (mv_read(fd, x, 4) != 4 || !big_same(x, 0, 4)) return 2;
	if (mv_read(4, x, 4) != MV_EBADF) return 3;
	return mv_close(fd) ? 4 : 0;
}

/* a process that dies while it writes: one thread appends 1000 bytes at a time, another crashes it */
static volatile uint32_t writer_delay;
static int32_t writer_thread(void *arg)
{
	(void)arg;
	int32_t fd = mv_open("/disk/dying.bin", MV_O_WRONLY | MV_O_CREAT | MV_O_APPEND, 0644);
	for (;;) mv_write(fd, big, 1000);
	return 0;
}
static int32_t writer(void *arg)
{
	(void)arg;
	struct mv_spawn sp = { sizeof sp, writer_thread, 0, 0, MV_PRI_NORMAL, { 0 }, "writer_thread" };
	mv_task_spawn(&sp);
	mv_sleep_us(writer_delay);
	__asm__ volatile ("illegal");
	return 0;
}

static int32_t write_all(const char *path, uint32_t flags, const void *b, uint32_t n, uint32_t step)
{
	int32_t fd = mv_open(path, flags, 0644);
	if (fd < 0) return fd;
	uint32_t done = 0;
	while (done < n) {
		int32_t put = mv_write(fd, (const uint8_t *)b + done, n - done < step ? n - done : step);
		if (put <= 0) { mv_close(fd); return put ? put : MV_EIO; }
		done += (uint32_t)put;
	}
	int32_t e = mv_close(fd);
	return e ? e : (int32_t)done;
}
static long size_of(const char *path)
{
	struct mv_stat st = { sizeof st };
	int32_t e = mv_stat(path, &st);
	return e ? e : (long)st.bytes;
}

static const char *const env[] = { "HOME=/home/andy", "LANG=ru", 0 };

void __mv_con_set(mv_tid_t proc, uint32_t mask);
extern int32_t (*__mv_tz_offset_fn)(int64_t t);
static int32_t tz_test(int64_t t) { return t < 946684800 ? 7200 : 10800; }   /* +2 h before 2000, +3 h after */
uint32_t __mv_con_of(mv_tid_t proc);

/* О3.5: /disk/dir/child.mvx (tests/o3fs/child.c) with argv[1..2], its 0-2 = fd[], its directory = dir */
static const char *const *child_env = env;   /* NULL: the caller's */
static const char *child_path = "/disk/dir/child.mvx";
static uint32_t child_flags;
static int32_t child_go(const char *cmd, const char *arg, int32_t f0, int32_t f1, int32_t f2, const char *dir)
{
	const char *av[] = { "child", cmd, arg, 0 };
	struct mv_exec x = { sizeof x, child_path, av, child_env, dir, { f0, f1, f2 }, child_flags, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&x);
}
static int32_t child_run(const char *cmd, const char *arg, int32_t f0, int32_t f1, int32_t f2, const char *dir)
{
	int32_t c = child_go(cmd, arg, f0, f1, f2, dir), code = -1000;
	if (c < 0) return c;
	return mv_proc_wait(c, &code, 2000000) == c ? code : -1000;
}
/* the child's stdout into a new /disk/o.txt; what it holds after */
static char ob[600];
static const char *child_out(const char *cmd, const char *arg, int32_t f0, const char *dir, int32_t *code)
{
	int32_t o = mv_open("/disk/o.txt", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	*code = child_run(cmd, arg, f0, o, -1, dir);
	mv_close(o);
	memset(ob, 0, sizeof ob);
	if (read_all("/disk/o.txt", (uint8_t *)ob, sizeof ob - 1, 64) < 0) strcpy(ob, "?");
	return ob;
}
static char out[200];

int32_t k_init_task(void *arg)
{
	(void)arg;
	int32_t code;
	char hex[12];
	check("before fs: mv_open MV_ENOSYS", mv_open("/disk/hello.txt", MV_O_RDONLY, 0), MV_ENOSYS);
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	int32_t t0 = ntasks();
	check("the fs task starts", __mv_fs_start(), 0);
	check("  one task more", ntasks(), t0 + 1);
	uint32_t m0 = sram_free();

	/* stat */
	struct mv_stat st = { sizeof st };
	check("stat /disk: a directory", mv_stat("/disk", &st) == 0 && (st.mode & MV_S_IFMT) == MV_S_IFDIR, 1);
	st.size = sizeof st;
	check("stat hello.txt", mv_stat("/disk/hello.txt", &st), 0);
	check("  a file of 26 bytes", (st.mode & MV_S_IFMT) == MV_S_IFREG && st.bytes == 26, 1);
	check("  its time (2026-12-04 12:34:56 in the image)", (long)st.mtime, 1796387696);
	check("stat of nothing: MV_ENOENT", mv_stat("/disk/nothere.txt", &st), MV_ENOENT);
	check("stat outside the volumes: MV_ENOENT", mv_stat("/nothere/x", &st), MV_ENOENT);
	st.size = 8;
	st.mode = 0x1234;
	check("stat with an old, short mv_stat: size + mode only", mv_stat("/disk/hello.txt", &st) == 0 && st.size == 8 && (st.mode & MV_S_IFMT) == MV_S_IFREG, 1);

	/* read */
	char b[64];
	int32_t fd = mv_open("/disk/hello.txt", MV_O_RDONLY, 0);
	check("open hello.txt: descriptor 3", fd, 3);
	memset(b, 0, sizeof b);
	check("  read 64: 26", mv_read(fd, b, sizeof b), 26);
	check_s("  its text", b, "hello from the fs task :)\n");
	check("  read at the end: 0", mv_read(fd, b, sizeof b), 0);
	int64_t pos = -1;
	check("  seek to 6", mv_seek(fd, 6, MV_SEEK_SET, &pos) == 0 && pos == 6, 1);
	memset(b, 0, sizeof b);
	check("  read 4 at an odd address", mv_read(fd, b + 1, 4), 4);
	check_s("  the 4 bytes", b + 1, "from");
	check("  seek -3 from the end", mv_seek(fd, -3, MV_SEEK_END, &pos) == 0 && pos == 23, 1);
	st.size = sizeof st;
	check("  fstat: 26 bytes, its time", mv_fstat(fd, &st) == 0 && st.bytes == 26 && st.mtime == 1796387696, 1);
	check("  isatty: 0", mv_isatty(fd), 0);
	check("  write: MV_EBADF (opened read only)", mv_write(fd, "x", 1), MV_EBADF);
	check("  close", mv_close(fd), 0);
	check("  closed twice: MV_EBADF", mv_close(fd), MV_EBADF);
	check("  read after close: MV_EBADF", mv_read(fd, b, 1), MV_EBADF);
	check("read of a descriptor never opened: MV_EBADF", mv_read(17, b, 1), MV_EBADF);

	check("big.bin in steps of 1000", read_all("/disk/big.bin", big, BIG, 1000), BIG);
	check("  its bytes", big_same(big, 0, BIG), 1);
	check("  in one read", read_all("/disk/big.bin", big, BIG, BIG) == BIG && big_same(big, 0, BIG), 1);
	fd = mv_open("/disk/big.bin", MV_O_RDONLY, 0);
	check("  from the middle (seek 54321)", mv_seek(fd, 54321, MV_SEEK_SET, 0) == 0 && mv_read(fd, big, 777) == 777 && big_same(big, 54321, 777), 1);
	check("  one read of 10000 gives 10000 (a file: no short reads)", mv_seek(fd, 0, MV_SEEK_SET, 0) == 0 ? mv_read(fd, big, 10000) : -1, 10000);
	mv_close(fd);
	check("a long UTF-8 name (12 bytes of UTF-8)", read_all("/disk/Привет, Мальвина.txt", (uint8_t *)b, sizeof b - 1, 64), 12);
	check("a file two directories down", read_all("/disk/dir/sub/deep.txt", (uint8_t *)b, sizeof b - 1, 64), 5);
	check("case is not significant (FAT)", read_all("/disk/DIR/Sub/DEEP.TXT", (uint8_t *)b, sizeof b - 1, 64), 5);

	/* directories (О3.3) */
	struct mv_dirent de = { sizeof de };
	int32_t dd = mv_opendir("/disk");
	check("opendir /disk", dd >= 3, 1);
	char names[512] = "";
	int found = 0, nent = 0;
	while (de.size = sizeof de, mv_readdir(dd, &de) == 0) {
		nent++;
		strncat(names, de.name, sizeof names - strlen(names) - 2);
		strcat(names, ";");
		if (!strcmp(de.name, "hello.txt") && (de.mode & MV_S_IFMT) == MV_S_IFREG && de.bytes == 26 && de.mtime == 1796387696) found |= 1;
		if (!strcmp(de.name, "big.bin") && de.bytes == BIG) found |= 2;
		if (!strcmp(de.name, "Привет, Мальвина.txt")) found |= 4;
		if (!strcmp(de.name, "dir") && (de.mode & MV_S_IFMT) == MV_S_IFDIR) found |= 8;
		if (!strcmp(de.name, "args.mvx")) found |= 16;
	}
	say("    /disk: %s\n", names);
	check("  5 entries: hello.txt, big.bin, the long name, dir, args.mvx", nent == 5 ? found : -nent, 31);
	check("  then MV_ENOENT again", mv_readdir(dd, &de), MV_ENOENT);
	check("  rewinddir: the first again", mv_rewinddir(dd) == 0 && (de.size = sizeof de, mv_readdir(dd, &de)) == 0 && !strcmp(de.name, names[0] ? strtok(names, ";") : "?"), 1);
	check("  read of a directory: MV_EISDIR", mv_read(dd, b, 1), MV_EISDIR);
	check("  fstat: a directory", (st.size = sizeof st, mv_fstat(dd, &st)) == 0 && (st.mode & MV_S_IFMT) == MV_S_IFDIR, 1);
	check("  close", mv_close(dd), 0);
	dd = mv_opendir("/disk/dir/sub");
	check("opendir two down: deep.txt only", dd >= 3 && (de.size = sizeof de, mv_readdir(dd, &de)) == 0 && !strcmp(de.name, "deep.txt") && de.bytes == 5 && mv_readdir(dd, &de) == MV_ENOENT, 1);
	mv_close(dd);
	struct { uint32_t size, mode; uint64_t bytes; int64_t mtime; uint32_t attr; char name[8]; } small = { 8 };
	dd = mv_opendir("/disk/dir");
	check("readdir with an old, short mv_dirent: size + mode", mv_readdir(dd, (struct mv_dirent *)&small) == 0 && small.size == 8 && (small.mode & MV_S_IFMT) == MV_S_IFDIR && !small.name[0], 1);
	mv_close(dd);
	check("opendir of a file: MV_ENOTDIR", mv_opendir("/disk/hello.txt"), MV_ENOTDIR);
	check("opendir of nothing: MV_ENOENT", mv_opendir("/disk/nothere"), MV_ENOENT);
	fd = mv_open("/disk/hello.txt", MV_O_RDONLY, 0);
	check("readdir of a file: MV_ENOTDIR", mv_readdir(fd, &de), MV_ENOTDIR);
	mv_close(fd);
	dd = mv_opendir("/");
	check("opendir /: the volumes (disk, ram)", dd >= 3 && (de.size = sizeof de, mv_readdir(dd, &de)) == 0 && !strcmp(de.name, "disk") && (de.mode & MV_S_IFMT) == MV_S_IFDIR &&
	      mv_readdir(dd, &de) == 0 && !strcmp(de.name, "ram") && mv_readdir(dd, &de) == MV_ENOENT, 1);
	mv_close(dd);
	check("stat /: a directory", (st.size = sizeof st, mv_stat("/", &st)) == 0 && (st.mode & MV_S_IFMT) == MV_S_IFDIR, 1);
	check("open /: MV_EISDIR", mv_open("/", MV_O_RDONLY, 0), MV_EISDIR);
	check("memory back", sram_free(), m0);

	/* writes (О3.4) */
	const uint32_t WR = MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC;
	check("create new.txt, write 4 bytes", write_all("/disk/new.txt", WR, "abc\n", 4, 4), 4);
	check("  its size", size_of("/disk/new.txt"), 4);
	check("  its time: the RTC's (within 5 s)", (st.size = sizeof st, mv_stat("/disk/new.txt", &st)) == 0 && st.mtime >= mv_clock() - 5 && st.mtime <= mv_clock() + 1, 1);
	memset(b, 0, sizeof b);
	check_s("  read back", read_all("/disk/new.txt", (uint8_t *)b, sizeof b - 1, 64) == 4 ? b : "?", "abc\n");
	check("O_EXCL on it: MV_EEXIST", mv_open("/disk/new.txt", WR | MV_O_EXCL, 0644), MV_EEXIST);
	check("O_APPEND: 4 more at the end", write_all("/disk/new.txt", MV_O_WRONLY | MV_O_APPEND, "def\n", 4, 4) == 4 && size_of("/disk/new.txt") == 8, 1);
	memset(b, 0, sizeof b);
	check_s("  read back", read_all("/disk/new.txt", (uint8_t *)b, sizeof b - 1, 3) == 8 ? b : "?", "abc\ndef\n");
	fd = mv_open("/disk/new.txt", MV_O_RDWR, 0);
	check("O_RDWR: write over the start, read on", fd >= 3 && mv_write(fd, "X", 1) == 1 && mv_read(fd, b, 3) == 3 && !memcmp(b, "bc\n", 3), 1);
	check("  seek and read what was written", mv_seek(fd, 0, MV_SEEK_SET, 0) == 0 && mv_read(fd, b, 2) == 2 && !memcmp(b, "Xb", 2), 1);
	check("  fsync", mv_fsync(fd), 0);
	check("  unlink while open: MV_EBUSY", mv_unlink("/disk/new.txt"), MV_EBUSY);
	check("  O_CREAT | O_EXCL while open: MV_EEXIST", mv_open("/disk/new.txt", MV_O_WRONLY | MV_O_CREAT | MV_O_EXCL, 0644), MV_EEXIST);
	mv_close(fd);
	fd = mv_open("/disk/new.txt", MV_O_RDONLY, 0);
	check("write to a descriptor opened read only: MV_EBADF", mv_write(fd, "x", 1), MV_EBADF);
	mv_close(fd);
	fd = mv_open("/disk/new.txt", MV_O_WRONLY, 0);
	check("read from one opened write only: MV_EBADF", mv_read(fd, b, 1), MV_EBADF);
	check("ftruncate to 2, then to 3000 (grows)", mv_ftruncate(fd, 2) == 0 && size_of("/disk/new.txt") == 2 && mv_ftruncate(fd, 3000) == 0, 1);
	mv_close(fd);
	check("  size 3000", size_of("/disk/new.txt"), 3000);
	memset(big2, 0xEE, 3000);
	check("  what it grew by reads as zeros", read_all("/disk/new.txt", big2, 3000, 3000) == 3000 && big2[0] == 'X' && big2[1] == 'b' && !big2[2] && !big2[2999], 1);
	fd = mv_open("/disk/new.txt", MV_O_RDWR, 0);
	int64_t at = 0;
	check("ftruncate below the position: the position goes to the end", mv_seek(fd, 2500, MV_SEEK_SET, 0) == 0 && mv_ftruncate(fd, 1000) == 0 &&
	      mv_seek(fd, 0, MV_SEEK_CUR, &at) == 0 && at == 1000, 1);
	mv_close(fd);
	check("  size 1000 after close", size_of("/disk/new.txt"), 1000);
	check("O_TRUNC: size 0", write_all("/disk/new.txt", MV_O_WRONLY | MV_O_TRUNC, "", 0, 1) == 0 && size_of("/disk/new.txt") == 0, 1);
	for (uint32_t i = 0, x = 1; i < 50000; i++) big[i] = big_at(i, &x);
	check("50000 bytes in steps of 999, from an odd address", write_all("/disk/keep.bin", WR, big + 1, 49999, 999), 49999);
	check("  read back", read_all("/disk/keep.bin", big2, BIG, 4096) == 49999 && big_same(big2, 1, 49999), 1);
	check("a long UTF-8 name", write_all("/disk/Новый файл.txt", WR, "новый\n", 11, 11), 11);
	check("mkdir", mv_mkdir("/disk/newdir", 0755), 0);
	check("  again: MV_EEXIST", mv_mkdir("/disk/newdir", 0755), MV_EEXIST);
	check("  a file in it", write_all("/disk/newdir/in.txt", WR, "in\n", 3, 3), 3);
	check("  rmdir while not empty: MV_ENOTEMPTY", mv_rmdir("/disk/newdir"), MV_ENOTEMPTY);
	check("  unlink of a directory: MV_EISDIR", mv_unlink("/disk/newdir"), MV_EISDIR);
	check("  rmdir of a file: MV_ENOTDIR", mv_rmdir("/disk/newdir/in.txt"), MV_ENOTDIR);
	check("  unlink the file, rmdir", mv_unlink("/disk/newdir/in.txt") == 0 && mv_rmdir("/disk/newdir") == 0 && size_of("/disk/newdir") == MV_ENOENT, 1);
	check("rmdir of nothing: MV_ENOENT", mv_rmdir("/disk/newdir"), MV_ENOENT);
	check("rename new.txt -> renamed.txt", mv_rename("/disk/new.txt", "/disk/renamed.txt") == 0 && size_of("/disk/new.txt") == MV_ENOENT && size_of("/disk/renamed.txt") == 0, 1);
	check("rename onto an existing file: replaces it", write_all("/disk/a.txt", WR, "AAAA", 4, 4) == 4 && mv_rename("/disk/a.txt", "/disk/renamed.txt") == 0 &&
	      size_of("/disk/a.txt") == MV_ENOENT && size_of("/disk/renamed.txt") == 4, 1);
	check("rename onto a directory: MV_EISDIR", mv_rename("/disk/renamed.txt", "/disk/dir"), MV_EISDIR);
	check("rename of nothing: MV_ENOENT", mv_rename("/disk/nothere", "/disk/x"), MV_ENOENT);
	/* a failed rename leaves the target where it was */
	check("rename of nothing onto hello.txt: MV_ENOENT, hello.txt stays", mv_rename("/disk/nothere", "/disk/hello.txt") == MV_ENOENT && size_of("/disk/hello.txt") == 26, 1);
	check("rename onto itself: the file stays", write_all("/disk/same.txt", WR, "same", 4, 4) == 4 && mv_rename("/disk/same.txt", "/disk/same.txt") == 0 &&
	      size_of("/disk/same.txt") == 4, 1);
	check("  onto itself in another case: renamed, not lost", mv_rename("/disk/same.txt", "/disk/SAME.TXT") == 0 && size_of("/disk/same.txt") == 4, 1);
	fd = mv_open("/disk/same.txt", MV_O_RDONLY, 0);
	check("rename of an open file onto another: MV_EBUSY, both stay", mv_rename("/disk/same.txt", "/disk/hello.txt") == MV_EBUSY &&
	      size_of("/disk/hello.txt") == 26 && size_of("/disk/same.txt") == 4, 1);
	mv_close(fd);
	check("rename of a directory onto a file: MV_ENOTDIR, the file stays", mv_rename("/disk/dir", "/disk/same.txt") == MV_ENOTDIR && size_of("/disk/same.txt") == 4, 1);
	check("rename of a directory into itself: MV_EINVAL", mv_rename("/disk/dir", "/disk/DIR/sub/x"), MV_EINVAL);
	check("  dir/sub still there", size_of("/disk/dir/sub/deep.txt") > 0, 1);
	check("rename of a directory into itself, another case of Cyrillic: MV_EINVAL", mv_mkdir("/disk/Папка", 0755) == 0 &&
	      write_all("/disk/Папка/ф.txt", WR, "ф", 2, 2) == 2 ? mv_rename("/disk/Папка", "/disk/пАПКА/x") : -1, MV_EINVAL);
	check("  by its short name: MV_EINVAL", mv_rename("/disk/Папка", "/disk/ПАПКА/x"), MV_EINVAL);
	check("  its file still there", size_of("/disk/Папка/ф.txt"), 2);
	mv_unlink("/disk/same.txt");
	check("utime 2020-01-02 03:04:06", mv_utime("/disk/renamed.txt", 1577934246) == 0 && (st.size = sizeof st, mv_stat("/disk/renamed.txt", &st)) == 0 ? (long)st.mtime : -1, 1577934246);
	check("chattr read-only", mv_chattr("/disk/renamed.txt", 1, 0) == 0 && (st.size = sizeof st, mv_stat("/disk/renamed.txt", &st)) == 0 && (st.attr & 1) && (st.mode & 0777) == 0444, 1);
	check("  open for writing: MV_EACCES", mv_open("/disk/renamed.txt", MV_O_WRONLY, 0), MV_EACCES);
	check("  unlink: MV_EACCES", mv_unlink("/disk/renamed.txt"), MV_EACCES);
	check("  cleared: unlink", mv_chattr("/disk/renamed.txt", 0, 1) == 0 && mv_unlink("/disk/renamed.txt") == 0, 1);
	check("unlink of /disk: MV_EBUSY", mv_unlink("/disk"), MV_EBUSY);
	check("memory back", sram_free(), m0);

	/* a process dies while it writes: its file is closed by fs, the volume stays clean (run.sh: fsck) */
	static const uint32_t wdelays[] = { 5000, 13000, 31000 };
	for (int k = 0; k < 3; k++) {
		writer_delay = wdelays[k];
		struct mv_spawn wp = { sizeof wp, writer, 0, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "writer" };
		mv_task_wait(mv_task_spawn(&wp), &code, 2000000);
	}
	long dsz = size_of("/disk/dying.bin");
	say("    dying.bin: %ld bytes\n", dsz);
	check("a writer crashed 3 times: its file is whole thousands", dsz > 0 && dsz % 1000 == 0, 1);
	check("  memory back", sram_free(), m0);

	/* refusals */
	check("open a directory: MV_EISDIR", mv_open("/disk/dir", MV_O_RDONLY, 0), MV_EISDIR);
	check("open /disk: MV_EISDIR", mv_open("/disk", MV_O_RDONLY, 0), MV_EISDIR);
	check("open with both O_WRONLY and O_RDWR bits: MV_EINVAL", mv_open("/disk/hello.txt", 3, 0), MV_EINVAL);
	check("open of nothing: MV_ENOENT", mv_open("/disk/no/such.txt", MV_O_RDONLY, 0), MV_ENOENT);
	check("a path NULL: MV_EFAULT", mv_open(0, MV_O_RDONLY, 0), MV_EFAULT);
	fd = mv_open("/disk/hello.txt", MV_O_RDONLY, 0);
	check("read into I/O space: MV_EFAULT", mv_read(fd, (void *)0xE00000, 4), MV_EFAULT);
	mv_close(fd);
	int fds[40], n = 0;
	while (n < 40 && (fds[n] = mv_open("/disk/hello.txt", MV_O_RDONLY, 0)) >= 0) n++;
	check("29 open at once (3 .. 31), then MV_EMFILE", n == 29 && fds[n] == MV_EMFILE, 1);
	while (n) mv_close(fds[--n]);
	int again = 0;
	for (int i = 0; i < 200; i++) { int32_t q = mv_open("/disk/hello.txt", MV_O_RDONLY, 0); if (q == 3 && mv_close(q) == 0) again++; }
	check("200 opens and closes: the slots are used again", again, 200);
	int32_t f3 = mv_open("/disk/hello.txt", MV_O_RDONLY, 0), f4 = mv_open("/disk/hello.txt", MV_O_RDONLY, 0);
	struct mv_spawn op = { sizeof op, own_fds, 0, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "own_fds" };
	mv_tid_t of = mv_task_spawn(&op);
	check("descriptors per process: another one gets its own 3", f3 == 3 && f4 == 4 && mv_task_wait(of, &code, 2000000) == 0 ? code : -1, 0);
	memset(b, 0, sizeof b);
	check("  and ours still read hello", mv_read(f3, b, 5) == 5 && !strcmp(b, "hello"), 1);
	mv_close(f3);
	mv_close(f4);
	check("memory back", sram_free(), m0);

	/* two tasks of the process at once */
	struct mv_spawn sp = { sizeof sp, reader, 0, 0, MV_PRI_NORMAL, { 0 }, "reader" };
	mv_tid_t r = mv_task_spawn(&sp);
	int same = 1;
	for (int i = 0; i < 20; i++) {
		memset(b, 0, sizeof b);
		if (read_all("/disk/hello.txt", (uint8_t *)b, sizeof b - 1, 7) != 26 || strcmp(b, "hello from the fs task :)\n")) same = 0;
	}
	check("a thread reads big.bin meanwhile: both right", mv_task_wait(r, &code, 5000000) == 0 && code == 0 && same, 1);
	check("  memory back", sram_free(), m0);

	/* a process that ends with files open: fs closes them at its next request */
	struct mv_spawn lp = { sizeof lp, leaver, 0, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "leaver" };
	mv_tid_t l = mv_task_spawn(&lp);
	check("a process ends with 3 files and a directory open", mv_task_wait(l, &code, 2000000) == 0 && code == 0, 1);
	st.size = sizeof st;
	mv_stat("/disk", &st);
	check("  closed by fs: memory back", sram_free(), m0);

	/* О3.2: a process dies while fs reads into its memory. The memory is taken again at once (with a
	 * pattern); fs must not write a byte more into it, and goes on serving others. */
	check("fs is a task of the system: mv_task_kill refuses", mv_task_kill(fs_tid()), MV_EPERM);
	static const uint32_t delays[] = { 3000, 9000, 17000, 41000, 3000, 23000 };
	int clean = 1, reused = 0;
	for (int k = 0; k < 6; k++) {
		victim_delay = delays[k];
		victim_buf = 0;
		int crash = k < 4;
		struct mv_spawn vp = { sizeof vp, victim, crash ? (void *)1 : 0, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "victim" };
		mv_tid_t v = mv_task_spawn(&vp);
		if (!crash) { mv_sleep_us(victim_delay + 2000); mv_task_kill(v); }
		mv_task_wait(v, &code, 2000000);
		uint8_t *old = victim_buf, *p = mv_alloc(BIG, 0);
		if (!p) { clean = 0; break; }
		memset(p, 0x5A, BIG);
		if (old && p < old + BIG && old < p + BIG) reused++;
		mv_sleep_us(150000);            /* fs would have finished that read by now */
		for (uint32_t i = 0; i < BIG; i++) if (p[i] != 0x5A) { clean = 0; break; }
		mv_free(p);
	}
	check("a process dies mid-read (4 crashes, 2 kills): its memory, taken again, untouched", clean, 1);
	check("  the memory was taken again where its buffer was", reused >= 4, 1);
	memset(b, 0, sizeof b);
	check("  fs goes on", read_all("/disk/hello.txt", (uint8_t *)b, sizeof b - 1, 64) == 26 && !strcmp(b, "hello from the fs task :)\n"), 1);
	st.size = sizeof st;
	mv_stat("/disk", &st);
	check("  memory back", sram_free(), m0);

	/* programs from the volume */
	snprintf(hex, sizeof hex, "%lx", (unsigned long)out);
	const char *argv[] = { "/disk/args.mvx", hex, "x", 0 };
	struct mv_exec e = { sizeof e, "/disk/args.mvx", argv, env, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t c = mv_exec(&e);
	check("exec /disk/args.mvx", c > 0, 1);
	check("  its code", mv_proc_wait(c, &code, 2000000) == c ? code : -1, 43);
	char want[200];
	snprintf(want, sizeof want, "3|/disk/args.mvx|%s|x|/home/andy|ru", hex);
	check_s("  its output", out, want);
	check("  memory back", sram_free(), m0);
	/* while it runs, a program from the volume holds no more than one from the pack (its file is freed once loaded) */
	uint32_t held[2];
	for (int k = 0; k < 2; k++) {
		const char *p = k ? "/disk/args.mvx" : "args";
		const char *av[] = { p, hex, "~", 0 };   /* "~": it sleeps 50 ms first */
		struct mv_exec x = { sizeof x, p, av, env, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
		mv_tid_t y = mv_exec(&x);
		struct mv_task_info ti = { sizeof ti };
		mv_sleep_us(10000);
		held[k] = y > 0 && mv_task_info(y, &ti) == 0 ? ti.mem_bytes : 0;
		mv_proc_wait(y, &code, 2000000);
	}
	say("    held: pack %lu, volume %lu\n", (unsigned long)held[0], (unsigned long)held[1]);
	check("  running, it holds what one from the pack holds", held[0] && held[1] >= held[0] && held[1] - held[0] < 64, 1);
	e.path = "/disk/nothere.mvx";
	check("exec of nothing: MV_ENOENT", mv_exec(&e), MV_ENOENT);
	e.path = "/disk/hello.txt";
	check("exec of a text: MV_ENOEXEC", mv_exec(&e), MV_ENOEXEC);
	check("  memory back", sram_free(), m0);

	/* О3.5: the descriptors of a child, the working directory */
	int32_t cc;
	check_s("a child's stdout to a file", child_out("out", "hi", -1, 0, &cc), "hi");
	check("  its code", cc, 0);
	check_s("  stdin from a file too (cat)", (fd = mv_open("/disk/hello.txt", MV_O_RDONLY, 0), child_out("cat", "", fd, 0, &cc)), "hello from the fs task :)\n");
	mv_close(fd);
	check_s("  isatty of its 0, 1, 2", child_out("tty", "", -1, 0, &cc), "101");
	fd = mv_open("/disk/o.txt", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	mv_write(fd, "A", 1);
	cc = child_run("out", "B", -1, fd, -1, 0);
	mv_write(fd, "C", 1);
	mv_close(fd);
	memset(ob, 0, sizeof ob);
	read_all("/disk/o.txt", (uint8_t *)ob, sizeof ob - 1, 64);
	check_s("parent A, child B, parent C: one position", ob, "ABC");
	fd = mv_open("/disk/o.txt", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	int32_t ch = child_go("slow", "late", -1, fd, -1, 0);
	check("the parent closes its copy at once: 0", mv_close(fd), 0);
	mv_proc_wait(ch, &code, 2000000);
	memset(ob, 0, sizeof ob);
	read_all("/disk/o.txt", (uint8_t *)ob, sizeof ob - 1, 64);
	check_s("  the child still wrote", ob, "late");
	check("a descriptor not open: MV_EBADF", child_run("out", "x", -1, 17, -1, 0), MV_EBADF);
	check("  a negative one: MV_EBADF", child_run("out", "x", -1, -5, -1, 0), MV_EBADF);
	fd = mv_open("/disk/o.txt", MV_O_RDWR, 0);
	ch = child_go("hold", "", fd, fd, fd, 0);
	mv_close(fd);
	check("one file as a child's 0, 1, 2: unlink while it holds: MV_EBUSY", mv_unlink("/disk/o.txt"), MV_EBUSY);
	mv_proc_wait(ch, &code, 2000000);
	check("  after its end: 0", mv_unlink("/disk/o.txt"), 0);
	int enf = 0;
	for (int i = 0; i < 100 && !enf; i++) {
		fd = mv_open("/disk/hello.txt", MV_O_RDONLY, 0);
		int32_t r = child_run("hold0", "", fd, -1, -1, 0);   /* an unknown command: code 2 */
		mv_close(fd);
		if (r != 2) { enf = 1; say("    run %d: %ld\n", i, (long)r); }
	}
	check("100 children given a file: no descriptor left behind", enf, 0);
	check("  memory back", sram_free(), m0);
	mv_tid_t me = mv_task_self();
	check("its own stdin closed: the next open takes 0", mv_close(0) == 0 && (fd = mv_open("/disk/hello.txt", MV_O_RDONLY, 0)) == 0, 1);
	check("  and reads the file there", mv_read(0, b, 5) == 5 && !memcmp(b, "hello", 5), 1);
	mv_close(0);
	__mv_con_set(me, __mv_con_of(me) | 1);
	check("  0 the console again: isatty", mv_isatty(0), 1);

	char cw[64];
	check_s("cwd at the start", mv_getcwd(cw, sizeof cw) > 0 ? cw : "?", "/");
	check("chdir /disk/dir", mv_chdir("/disk/dir"), 0);
	check_s("  getcwd", mv_getcwd(cw, sizeof cw) > 0 ? cw : "?", "/disk/dir");
	check("  its length", mv_getcwd(cw, sizeof cw), 9);
	check("  a buffer too small: MV_ERANGE", mv_getcwd(cw, 9), MV_ERANGE);
	check("  open sub/deep.txt", read_all("sub/deep.txt", (uint8_t *)b, sizeof b, 64), 5);
	check("  stat ../hello.txt", size_of("../hello.txt"), 26);
	check("  stat ./sub/../../dir//sub/./deep.txt", size_of("./sub/../../dir//sub/./deep.txt"), 5);
	check("  stat /../disk/hello.txt (.. of / is /)", size_of("/../disk/hello.txt"), 26);
	check_s("a child gets it", child_out("cwd", "", -1, 0, &cc), "/disk/dir");
	check_s("  or the given one (relative)", child_out("cwd", "", -1, "sub/", &cc), "/disk/dir/sub");
	check_s("  and opens relative to it", child_out("rel", "deep.txt", -1, "sub", &cc), "deep\n");
	check("  a given one that is not there: MV_ENOENT", child_run("cwd", "", -1, -1, -1, "nothere"), MV_ENOENT);
	check("  a file: MV_ENOTDIR", child_run("cwd", "", -1, -1, -1, "/disk/hello.txt"), MV_ENOTDIR);
	check_s("libc's POSIX calls in a child", child_out("posix", "", -1, 0, &cc),
	        "mk0 w5 reg1 a0 rn0 ls:sd/,g.txt,rw1 rd:x=42 tr0 s1 op1 ex1 fs1 ft1 dup1 ls1 ro1 rmne1 ul0 rm0 ne1 cwd:/disk/dir cd0 /disk/dir/sub sh1 env:w,u,-");
	check_s("libc's stdio on a redirected stdin / stdout, flushed by exit()",
	        (fd = mv_open("/disk/hello.txt", MV_O_RDONLY, 0), child_out("stdio", "", fd, 0, &cc)), "p=7|hello from the fs task :)\n");
	mv_close(fd);
	check("exec of a relative path", child_run("out", "", -1, -1, -1, 0) == 0 && ({ const char *av[] = { "c", "out", "", 0 };
	      struct mv_exec x = { sizeof x, "./child.mvx", av, env, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	      int32_t y = mv_exec(&x); y > 0 && mv_proc_wait(y, &code, 2000000) == y && code == 0; }), 1);
	/* OS-API 74: the program's file kept from / (its directory made plain from the caller's), not as given */
	child_path = "./child.mvx";
	check_s("mv_proc_path of \"./child.mvx\": from /", child_out("path", "", -1, 0, &cc), "/disk/dir/child.mvx");
	child_path = "sub/../child.mvx";
	check_s("  of \"sub/../child.mvx\"", child_out("path", "", -1, 0, &cc), "/disk/dir/child.mvx");
	child_path = "../dir/./child.mvx";
	check_s("  of \"../dir/./child.mvx\"", child_out("path", "", -1, "/disk", &cc), "/disk/dir/child.mvx");
	child_path = "/disk/dir/child.mvx";
	check_s("  of \"/disk/dir/child.mvx\": as it is", child_out("path", "", -1, 0, &cc), "/disk/dir/child.mvx");
	check("chdir to a file: MV_ENOTDIR", mv_chdir("../hello.txt"), MV_ENOTDIR);
	check("chdir to nothing: MV_ENOENT", mv_chdir("nothere"), MV_ENOENT);
	check("chdir ..", mv_chdir(".."), 0);
	check_s("  getcwd", mv_getcwd(cw, sizeof cw) > 0 ? cw : "?", "/disk");
	check("chdir /", mv_chdir("/") == 0 && mv_getcwd(cw, sizeof cw) == 1, 1);
	check("  stat disk/hello.txt from /", size_of("disk/hello.txt"), 26);
	check("  memory back", sram_free(), m0);

	/* О3.5: the zone of FAT times (the locale's setting; here +3 h, and +2 h before 2000) */
	check("the zone UTC: hello.txt's time as mkimg.sh wrote it", (st.size = sizeof st, mv_stat("/disk/hello.txt", &st)) == 0 ? (long)st.mtime : -1, 1796387696);
	__mv_tz_offset_fn = tz_test;
	check("  +3 h: 3 hours earlier in UTC", (st.size = sizeof st, mv_stat("/disk/hello.txt", &st)) == 0 ? (long)st.mtime : -1, 1796387696 - 10800);
	check("  utime and stat agree", write_all("/disk/tz.txt", WR, "z", 1, 1) == 1 && mv_utime("/disk/tz.txt", 1577934246) == 0 &&
	      (st.size = sizeof st, mv_stat("/disk/tz.txt", &st)) == 0 ? (long)st.mtime : -1, 1577934246);
	check("  a new file: its time is the RTC's (within 5 s)", write_all("/disk/tz2.txt", WR, "z", 1, 1) == 1 &&
	      (st.size = sizeof st, mv_stat("/disk/tz2.txt", &st)) == 0 && st.mtime >= mv_clock() - 5 && st.mtime <= mv_clock() + 1, 1);
	check("  1999 (+2 h then)", mv_utime("/disk/tz2.txt", 946000000) == 0 && (st.size = sizeof st, mv_stat("/disk/tz2.txt", &st)) == 0 ? (long)st.mtime : -1, 946000000);
	__mv_tz_offset_fn = 0;
	check("  UTC again: tz.txt's FAT time was 3 h ahead", (st.size = sizeof st, mv_stat("/disk/tz.txt", &st)) == 0 ? (long)st.mtime : -1, 1577934246 + 10800);
	check("  memory back", sram_free(), m0);

	/* О3.5: the environment, PATH, MV_EXEC_DETACH */
	check("getenv of nothing: NULL", mv_getenv("A") == 0, 1);
	check("setenv A=1", mv_setenv("A", "1") == 0 && mv_getenv("A") && !strcmp(mv_getenv("A"), "1"), 1);
	check("  A=22", mv_setenv("A", "22") == 0 && !strcmp(mv_getenv("A"), "22"), 1);
	check("  AB=3: A is still 22", mv_setenv("AB", "3") == 0 && !strcmp(mv_getenv("A"), "22") && !strcmp(mv_getenv("AB"), "3"), 1);
	{                                       /* correction 72: fs is a task of the system */
		uint32_t ids[64];
		int32_t n = mv_task_list(ids, 64), fsf = -1;
		for (int32_t k = 0; k < n && k < 64; k++) {
			struct mv_task_info ti = { sizeof ti };
			if (mv_task_info((mv_tid_t)ids[k], &ti) == 0 && !strcmp(ti.name, "fs")) fsf = ti.flags;
		}
		check("mv_task_info: fs flagged MV_TASK_F_SYSTEM", fsf, MV_TASK_F_SYSTEM);
		struct mv_task_info me = { sizeof me };
		check("  init (the caller) too: the system's", mv_task_info(0, &me) == 0 ? me.flags : -1, MV_TASK_F_SYSTEM);
		check("  init not killed", mv_task_kill(me.id), MV_EPERM);
	}
	{                                       /* correction 69: the list holds both, once each */
		int a = 0, ab = 0, n = 0;
		for (const char *const *e = mv_environ(); *e; e++, n++) { a += !strcmp(*e, "A=22"); ab += !strcmp(*e, "AB=3"); }
		check("mv_environ: A=22 and AB=3 there, once", a == 1 && ab == 1 && n >= 2, 1);
		mv_setenv("AB", 0);
		ab = 0;
		for (const char *const *e = mv_environ(); *e; e++) ab += !strncmp(*e, "AB=", 3);
		check("  AB unset: gone from the list", ab, 0);
		mv_setenv("AB", "3");
	}
	check("  a name with '=': MV_EINVAL", mv_setenv("A=B", "x"), MV_EINVAL);
	check("  an empty name: MV_EINVAL", mv_setenv("", "x"), MV_EINVAL);
	child_env = 0;
	check_s("  a child gets them (envp NULL)", child_out("env", "AB", -1, 0, &cc), "3");
	child_env = env;
	check_s("  not when envp is given", child_out("env", "AB", -1, 0, &cc), "-");
	check("  unset A", mv_setenv("A", 0) == 0 && mv_getenv("A") == 0 && !strcmp(mv_getenv("AB"), "3"), 1);
	mv_setenv("AB", 0);
	mv_setenv("X", "a long value of the variable"); mv_setenv("Y", "y"); mv_setenv("X", 0); mv_setenv("Y", 0);
	uint32_t me0 = sram_free();
	for (int i = 0; i < 50; i++) { mv_setenv("X", "a long value of the variable"); mv_setenv("Y", "y"); mv_setenv("X", 0); mv_setenv("Y", 0); }
	check("  50 sets and unsets: no memory lost", sram_free(), me0);
	check("  all unset: the table gone too", sram_free(), m0);
	child_path = "child";
	check("PATH not set: a name not in the pack: MV_ENOENT", child_run("out", "", -1, -1, -1, 0), MV_ENOENT);
	mv_setenv("PATH", "/disk/nothere:/disk/hello.txt::/disk/dir");
	child_env = 0;
	check_s("PATH=/disk/nothere:/disk/hello.txt::/disk/dir: \"child\" found", child_out("out", "via PATH", -1, 0, &cc), "via PATH");
	child_path = "child.mvx";
	check_s("  \"child.mvx\" too", child_out("out", "ext", -1, 0, &cc), "ext");
	mv_setenv("PATH", "/disk:/disk/dir");
	check_s("  a directory /disk/child.mvx earlier in PATH: on to the program", mv_mkdir("/disk/child.mvx", 0755) == 0 ? child_out("out", "past", -1, 0, &cc) : "?", "past");
	child_path = "child";
	check_s("  the same for \"child\"", child_out("out", "past2", -1, 0, &cc), "past2");
	mv_rmdir("/disk/child.mvx");
	child_path = "nosuch";
	check("  \"nosuch\": MV_ENOENT", child_run("out", "", -1, -1, -1, 0), MV_ENOENT);
	child_path = "args";
	check("  a name of the pack: the pack's (args' code 40 + argc)", child_run("x", "y", -1, -1, -1, 0) >= 40, 1);
	mv_setenv("PATH", 0);
	child_env = env;
	child_path = "/disk/dir/child.mvx";
	fd = mv_open("/disk/o.txt", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	child_flags = MV_EXEC_DETACH;
	ch = child_go("slow", "detached", -1, fd, -1, 0);
	child_flags = 0;
	mv_close(fd);
	check("MV_EXEC_DETACH: it runs", ch > 0, 1);
	check("  mv_proc_wait for it: MV_ESRCH", mv_proc_wait(ch, &code, 0), MV_ESRCH);
	check("  mv_proc_wait for any: MV_ESRCH", mv_proc_wait(-1, &code, 0), MV_ESRCH);
	mv_sleep_us(100000);
	memset(ob, 0, sizeof ob);
	read_all("/disk/o.txt", (uint8_t *)ob, sizeof ob - 1, 64);
	check_s("  it wrote", ob, "detached");
	check("  ended: its task slot freed", ntasks(), t0 + 1);
	mv_unlink("/disk/o.txt");
	check("  memory back", sram_free(), m0);

	/* /ram (О3.7): 4 MB of video memory at its first use; the program keeps its own VRAM_BANK (per task, О4) */
	struct mv_mem_info mi = { sizeof mi };
	mv_mem_info(&mi);
	uint32_t vfree0 = mi.vram_free;
	struct mv_volume rv = { sizeof rv };
	check("/ram before its first use: info", mv_volume_info(3, &rv), 0);
	check("  present, 4 MB free, no file system yet", rv.flags == MV_VOL_PRESENT && rv.free_bytes == 0x400000 && !rv.fs[0], 1);
	mv_mem_info(&mi);
	check("  stat /ram: a directory", (st.size = sizeof st, mv_stat("/ram", &st)) == 0 && (st.mode & MV_S_IFMT) == MV_S_IFDIR && st.volume == 3, 1);
	mv_mem_info(&mi);
	check("  no video memory taken for asking", mi.vram_free, vfree0);
	uint32_t vtest = mv_vram_alloc(0x300020, 0);    /* video memory in use before /ram: not at a bank's start */
	check("a program's 3 MB + 32 of video memory", vtest != 0xFFFFFFFFu, 1);
	volatile uint32_t *win = (volatile uint32_t *)0x800000;
	VID_VRAM_BANK = (uint16_t)(vtest >> 22);  /* the first 64 KB of its block: a pattern that must stay */
	for (uint32_t i = 0; i < 16384; i++) win[((vtest & 0x3FFFFFu) >> 2) + i] = i * 2654435761u;
	VID_VRAM_BANK = 5;                      /* a program's own: its bank and its bytes there stay */
	win[0] = 0x12345678u;
	win[1] = 0x9ABCDEF0u;
	check("read big.bin for /ram", read_all("/disk/big.bin", big, BIG, BIG), BIG);
	int32_t rf = mv_open("/ram/big.bin", MV_O_WRONLY | MV_O_CREAT, 0644);
	uint64_t r0 = mv_time_us();
	check("/ram: write 100000 bytes", rf >= 3 ? mv_write(rf, big, BIG) : rf, BIG);
	uint64_t r1 = mv_time_us();
	mv_close(rf);
	memset(big2, 0, BIG);
	uint64_t r2 = mv_time_us();
	int32_t rn = read_all("/ram/big.bin", big2, BIG, BIG);
	uint64_t r3 = mv_time_us();
	check("  read back", rn == BIG && big_same(big2, 0, BIG), 1);
	rf = mv_open("/ram/big.bin", MV_O_WRONLY, 0);
	uint64_t r4 = mv_time_us();
	mv_write(rf, big, BIG);                 /* again: the clusters are there */
	mv_close(rf);
	uint64_t r5 = mv_time_us();
	say("cost: /ram: write 100000 bytes %lu us (the first: VRAM + mkfs), again %lu us, read %lu us\n", (unsigned long)(r1 - r0), (unsigned long)(r5 - r4), (unsigned long)(r3 - r2));
	rf = mv_open("/ram/huge.bin", MV_O_RDWR | MV_O_CREAT, 0644);   /* 1.1 MB: past the first 4 MB bank's end if /ram were not in one */
	int hok = rf >= 3;
	for (int i = 0; i < 11 && hok; i++) hok = mv_write(rf, big, BIG) == BIG;
	hok = hok && mv_seek(rf, 0, MV_SEEK_SET, 0) == 0;
	for (int i = 0; i < 11 && hok; i++) hok = mv_read(rf, big2, BIG) == BIG && !memcmp(big, big2, BIG);
	mv_close(rf);
	check("  1.1 MB written and read back", hok, 1);
	check("  unlink it", mv_unlink("/ram/huge.bin"), 0);
	check("  VRAM_BANK still the program's", VID_VRAM_BANK, 5);
	check("  its bytes in the window untouched", win[0] == 0x12345678u && win[1] == 0x9ABCDEF0u, 1);
	VID_VRAM_BANK = (uint16_t)(vtest >> 22);
	int vok = 1;
	for (uint32_t i = 0; i < 16384; i++) vok &= win[((vtest & 0x3FFFFFu) >> 2) + i] == i * 2654435761u;
	VID_VRAM_BANK = 5;
	check("  its other video memory untouched (fs writes /ram in its own bank)", vok, 1);
	mv_mem_info(&mi);
	check("  4 MB of video memory taken", vfree0 - mi.vram_free, 0x400000 + 0x300020);
	check("  mkdir /ram/d, a file in it", mv_mkdir("/ram/d", 0755) == 0 && (rf = mv_open("/ram/d/Привет.txt", MV_O_WRONLY | MV_O_CREAT, 0644)) >= 3 &&
	      mv_write(rf, "ram", 3) == 3 && mv_close(rf) == 0, 1);
	check("  stat: 3 bytes, volume 3", (st.size = sizeof st, mv_stat("/ram/d/привет.txt", &st)) == 0 && st.bytes == 3 && st.volume == 3, 1);
	check("  rename /ram -> /disk: MV_EXDEV", mv_rename("/ram/big.bin", "/disk/big2.bin"), MV_EXDEV);
	rv.size = sizeof rv;
	check("  info", mv_volume_info(3, &rv), 0);
	check_s("    mount", rv.mount, "/ram");
	check_s("    file system", rv.fs, "FAT12");
	check_s("    label", rv.label, "RAM");
	check("    flags: present only", rv.flags, MV_VOL_PRESENT);
	check("    total: 4 MB less FAT", rv.total_bytes > 4000000 && rv.total_bytes < 0x400000, 1);
	check("    free: less the files", rv.total_bytes - rv.free_bytes >= BIG + 3, 1);
	check("  unlink", mv_unlink("/ram/big.bin"), 0);
	mv_vram_free(vtest);
	mv_mem_info(&mi);
	check("  the video memory kept (the disk lives on)", vfree0 - mi.vram_free, 0x400000);
	check_s("  /ram", (read_all("/ram/d/Привет.txt", (uint8_t *)ob, 3, 3), ob[3] = 0, ob), "ram");
	VID_VRAM_BANK = 0;

	/* mv_dup / mv_dup2: a file's copy shares its position (POSIX); the console's numbers too */
	{
		struct mv_stat s2;
		char b[4] = { 0 };
		int32_t a = mv_open("/disk/hello.txt", MV_O_RDONLY, 0);
		check("dup: a file", a >= 0 && mv_read(a, b, 3) == 3, 1);
		int32_t d = mv_dup(a);
		check("  the lowest free number", d, a + 1);
		check_s("  the copy reads on from the same position", (mv_read(d, b, 3), b), "lo ");
		check_s("  the first closed, the copy goes on", (mv_close(a), mv_read(d, b, 3), b), "fro");
		check("  the first number is free again: dup takes it", mv_dup(d), a);
		check("  close it", mv_close(a), 0);
		check("dup2 onto itself", mv_dup2(d, d), d);
		check("dup of a closed number: MV_EBADF", mv_dup(a), MV_EBADF);
		check("dup2 to 32: MV_EBADF", mv_dup2(d, 32), MV_EBADF);
		check("dup2 to -1: MV_EBADF", mv_dup2(d, -1), MV_EBADF);
		int32_t c = mv_dup(1);
		s2.size = sizeof s2;
		check("dup of the console (1)", c >= 0 && mv_fstat(c, &s2) == 0 && (s2.mode & MV_S_IFMT) == MV_S_IFCHR, 1);
		check("dup2: the file onto 1", mv_dup2(d, 1), 1);
		s2.size = sizeof s2;
		check("  1 is the file", mv_fstat(1, &s2) == 0 && (s2.mode & MV_S_IFMT) == MV_S_IFREG, 1);
		check_s("  and reads on from the shared position", (mv_read(1, b, 3), b), "m t");
		check("dup2: the console back onto 1", mv_dup2(c, 1), 1);
		s2.size = sizeof s2;
		check("  1 is the console", mv_fstat(1, &s2) == 0 && (s2.mode & MV_S_IFMT) == MV_S_IFCHR, 1);
		check("0 closed: dup takes 0", (mv_close(0), mv_dup(d)), 0);
		check("  the console back onto 0", mv_dup2(c, 0), 0);
		s2.size = sizeof s2;
		check("  0 is the console", mv_fstat(0, &s2) == 0 && (s2.mode & MV_S_IFMT) == MV_S_IFCHR, 1);
		check("close the copies", mv_close(c) == 0 && mv_close(d) == 0, 1);
		check("  the file is closed", mv_read(d, b, 1), MV_EBADF);
	}
	check("memory back", sram_free(), m0);

	/* costs (not checks): the emulator models the board's BLK (~1 MB/s read, 0.5 MB/s write) */
	uint32_t h0 = __mv_fs_cache_hits, m0c = __mv_fs_cache_misses;
	uint64_t u0 = mv_time_us();
	for (int i = 0; i < 20; i++) { int32_t q = mv_open("/disk/dir/sub/deep.txt", MV_O_RDONLY, 0); mv_close(q); }
	uint64_t u1 = mv_time_us();
	uint32_t miss20 = __mv_fs_cache_misses - m0c;
	say("cost: 20 opens: %lu hits, %lu misses\n", (unsigned long)(__mv_fs_cache_hits - h0), (unsigned long)miss20);
	check("the sector cache: 20 opens of one file read at most 3 sectors", miss20 <= 3, 1);
	u0 = mv_time_us();
	for (int i = 0; i < 20; i++) { st.size = sizeof st; mv_fstat(9, &st); }
	say("cost: a call that fs answers at once (fstat of a bad fd) %lu us\n", (unsigned long)((mv_time_us() - u0) / 20));
	u0 = mv_time_us();
	for (int i = 0; i < 20; i++) { st.size = sizeof st; mv_stat("/disk", &st); }
	say("cost: stat /disk (no FatFs) %lu us\n", (unsigned long)((mv_time_us() - u0) / 20));
	u0 = mv_time_us();
	for (int i = 0; i < 20; i++) { int32_t q = mv_open("/disk/dir/sub/deep.txt", MV_O_RDONLY, 0); mv_close(q); }
	u1 = mv_time_us();
	read_all("/disk/big.bin", big, BIG, BIG);
	uint64_t u2 = mv_time_us();
	for (int i = 0; i < 20; i++) { st.size = sizeof st; mv_stat("/disk/hello.txt", &st); }
	uint64_t u3 = mv_time_us();
	say("cost: open + close two down %lu us, read 100000 bytes %lu us, stat %lu us; cache %lu hits, %lu misses\n", (unsigned long)((u1 - u0) / 20),
	    (unsigned long)(u2 - u1), (unsigned long)((u3 - u2) / 20), (unsigned long)__mv_fs_cache_hits, (unsigned long)__mv_fs_cache_misses);
	check("every BLK transfer ended by its interrupt", (long)__mv_fs_blk_timeouts, 0);
	check("tasks: fs and this one", ntasks(), t0 + 1);
	check("fs ends", __mv_fs_quit(), 0);
	check("  then mv_open: MV_ENOSYS", mv_open("/disk/hello.txt", MV_O_RDONLY, 0), MV_ENOSYS);
	say("O3FS END %d WRONG\n", bad);
	return bad;
}
