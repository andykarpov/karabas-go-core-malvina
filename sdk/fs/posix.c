/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* The POSIX file calls picolibc's stdio needs (fopen / fread / fwrite / fseek / fclose / remove /
 * rename) and a few more (stat, mkdir, chdir, getcwd), on FatFs (Ф6.5). The disk is mounted on the
 * first call. Descriptors 0-2 are the console (keyboard in, debug console out), files are 3 and up. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <time.h>
#include "mvfs.h"
#include "mv.h"

#define NFILE 8
static FATFS fs;
static int mounted;
static FIL files[NFILE];
static uint8_t used[NFILE];

static int fail(FRESULT r)
{
	static const int map[] = {
		[FR_OK] = 0, [FR_DISK_ERR] = EIO, [FR_INT_ERR] = EIO, [FR_NOT_READY] = ENODEV, [FR_NO_FILE] = ENOENT,
		[FR_NO_PATH] = ENOENT, [FR_INVALID_NAME] = EINVAL, [FR_DENIED] = EACCES, [FR_EXIST] = EEXIST,
		[FR_INVALID_OBJECT] = EBADF, [FR_WRITE_PROTECTED] = EROFS, [FR_INVALID_DRIVE] = ENODEV,
		[FR_NOT_ENABLED] = ENODEV, [FR_NO_FILESYSTEM] = ENODEV, [FR_MKFS_ABORTED] = EIO, [FR_TIMEOUT] = EBUSY,
		[FR_LOCKED] = EBUSY, [FR_NOT_ENOUGH_CORE] = ENOMEM, [FR_TOO_MANY_OPEN_FILES] = EMFILE,
		[FR_INVALID_PARAMETER] = EINVAL,
	};
	errno = (unsigned)r < sizeof map / sizeof map[0] ? map[r] : EIO;
	return -1;
}

static int mount(void)
{
	if (mounted) return 0;
	FRESULT r = f_mount(&fs, "", 1);
	if (r) return fail(r);
	mounted = 1;
	return 0;
}

/* libmv's _exit: the files left open are closed (FatFs writes their size to the directory only then) */
void mvfs_close_all(void)
{
	for (int i = 0; i < NFILE; i++) if (used[i]) { f_close(&files[i]); used[i] = 0; }
}

/* for programs that change the disk (a new image mounted in the OSD): forget the old one */
void mvfs_unmount(void) { mvfs_close_all(); if (mounted) f_mount(0, "", 0); mounted = 0; }

static FIL *file(int fd)
{
	fd -= 3;
	if (fd < 0 || fd >= NFILE || !used[fd]) { errno = EBADF; return 0; }
	return &files[fd];
}

int open(const char *path, int flags, ...)
{
	if (mount()) return -1;
	int i;
	for (i = 0; i < NFILE && used[i]; i++) ;
	if (i == NFILE) { errno = EMFILE; return -1; }
	BYTE mode = 0;
	switch (flags & O_ACCMODE) {
	case O_RDONLY: mode = FA_READ; break;
	case O_WRONLY: mode = FA_WRITE; break;
	default: mode = FA_READ | FA_WRITE; break;
	}
	if ((flags & O_CREAT) && (flags & O_EXCL)) mode |= FA_CREATE_NEW;
	else if ((flags & O_CREAT) && (flags & O_TRUNC)) mode |= FA_CREATE_ALWAYS;
	else if (flags & O_CREAT) mode |= FA_OPEN_ALWAYS;
	else mode |= FA_OPEN_EXISTING;
	FRESULT r = f_open(&files[i], path, mode);
	if (r) return fail(r);
	if ((flags & O_TRUNC) && !(flags & O_CREAT)) { f_lseek(&files[i], 0); f_truncate(&files[i]); }
	if (flags & O_APPEND) f_lseek(&files[i], f_size(&files[i]));
	used[i] = 1;
	return i + 3;
}

int close(int fd)
{
	if (fd >= 0 && fd < 3) return 0;
	FIL *f = file(fd);
	if (!f) return -1;
	used[fd - 3] = 0;
	FRESULT r = f_close(f);
	return r ? fail(r) : 0;
}

ssize_t read(int fd, void *buf, size_t n)
{
	if (fd == 0) {                                      /* the keyboard: one character a call */
		if (!n) return 0;
		int c = mv_getchar();
		*(char *)buf = (char)(c == '\r' ? '\n' : c);
		return 1;
	}
	FIL *f = file(fd);
	if (!f) return -1;
	UINT got;
	FRESULT r = f_read(f, buf, n, &got);
	return r ? fail(r) : (ssize_t)got;
}

ssize_t write(int fd, const void *buf, size_t n)
{
	if (fd == 1 || fd == 2) {
		for (size_t i = 0; i < n; i++) mv_debug_putc(((const unsigned char *)buf)[i]);
		return (ssize_t)n;
	}
	FIL *f = file(fd);
	if (!f) return -1;
	UINT put;
	FRESULT r = f_write(f, buf, n, &put);
	if (r) return fail(r);
	if (put < n) { errno = ENOSPC; return put ? (ssize_t)put : -1; }
	return (ssize_t)put;
}

off_t lseek(int fd, off_t off, int whence)
{
	FIL *f = file(fd);
	if (!f) return -1;
	FSIZE_t base = whence == SEEK_CUR ? f_tell(f) : whence == SEEK_END ? f_size(f) : 0;
	if (whence != SEEK_SET && whence != SEEK_CUR && whence != SEEK_END) { errno = EINVAL; return -1; }
	if ((off < 0 && (FSIZE_t)-off > base)) { errno = EINVAL; return -1; }
	FRESULT r = f_lseek(f, base + off);
	return r ? fail(r) : (off_t)f_tell(f);
}

int isatty(int fd) { return fd >= 0 && fd < 3; }

int unlink(const char *path) { if (mount()) return -1; FRESULT r = f_unlink(path); return r ? fail(r) : 0; }
int rmdir(const char *path) { return unlink(path); }
int mkdir(const char *path, mode_t mode) { (void)mode; if (mount()) return -1; FRESULT r = f_mkdir(path); return r ? fail(r) : 0; }
int chdir(const char *path) { if (mount()) return -1; FRESULT r = f_chdir(path); return r ? fail(r) : 0; }

/* POSIX: an existing target is replaced. FatFs refuses (FR_EXIST), so: from -> a temporary name next to
 * the target, the target removed, the temporary -> to. A missing from fails before anything is touched;
 * rename(a, a) ends where it began; a target that cannot be removed (a directory with files) puts from back. */
int rename(const char *from, const char *to)
{
	if (mount()) return -1;
	FRESULT r = f_rename(from, to);
	if (r != FR_EXIST) return r ? fail(r) : 0;
	static char tmp[FF_MAX_LFN + 16];
	size_t n = strlen(to);
	while (n && to[n - 1] != '/') n--;
	if (n + 12 > sizeof tmp) { errno = ENAMETOOLONG; return -1; }
	memcpy(tmp, to, n);
	strcpy(tmp + n, "~mvren~.tmp");
	if ((r = f_rename(from, tmp))) return fail(r);
	r = f_unlink(to);
	if (r && r != FR_NO_FILE) { f_rename(tmp, from); return fail(r); }
	if ((r = f_rename(tmp, to))) return fail(r);
	return 0;
}

char *getcwd(char *buf, size_t n)
{
	if (mount()) return 0;
	FRESULT r = f_getcwd(buf, n);
	if (r) { fail(r); return 0; }
	return buf;
}

static time_t fat_time(WORD d, WORD t)
{
	struct tm tm = { .tm_year = (d >> 9) + 80, .tm_mon = (d >> 5 & 15) - 1, .tm_mday = d & 31,
	                 .tm_hour = t >> 11, .tm_min = t >> 5 & 63, .tm_sec = (t & 31) * 2 };
	return timegm(&tm);
}

int stat(const char *path, struct stat *st)
{
	if (mount()) return -1;
	memset(st, 0, sizeof *st);
	if (!strcmp(path, "/") || !strcmp(path, "")) { st->st_mode = S_IFDIR | 0755; return 0; }
	FILINFO fi;
	FRESULT r = f_stat(path, &fi);
	if (r) return fail(r);
	st->st_mode = (fi.fattrib & AM_DIR ? S_IFDIR | 0755 : S_IFREG | 0644) & ~(fi.fattrib & AM_RDO ? 0222 : 0);
	st->st_size = (off_t)fi.fsize;
	st->st_nlink = 1;
	st->st_mtime = fat_time(fi.fdate, fi.ftime);
	return 0;
}

int fstat(int fd, struct stat *st)
{
	memset(st, 0, sizeof *st);
	if (fd >= 0 && fd < 3) { st->st_mode = S_IFCHR | 0666; return 0; }
	FIL *f = file(fd);
	if (!f) return -1;
	st->st_mode = S_IFREG | 0644;
	st->st_size = (off_t)f_size(f);
	st->st_nlink = 1;
	return 0;
}
