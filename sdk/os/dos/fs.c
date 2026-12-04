/* Malvina OS dos (О3): the fs task, the one task that runs FatFs and drives BLK (spec correction 37).
 *
 * Every dos call on a file is a request (os/dos/fs.h) on the caller's stack, put into the fs port. fs
 * takes it, copies it and the caller's data only inside mv_forbid and only while the caller is alive, so
 * a caller that dies mid-call (its process crashed or was killed, its memory freed at once) never makes
 * fs write into memory that is no longer its. BLK writes only into fs's own buffers (the volumes'
 * windows, the files' buffers, xfer), never into a program's. FatFs's deep stack is fs's, not the 4 KB
 * of a child's.
 *
 * Open files belong to fs (their FIL blocks are fs's memory); a descriptor names one for a process.
 * The files of a process that has ended are closed at the next request.
 *
 * О3.1: /disk (BLK, the image on SD1): open, read, seek, close, stat, fstat; directories (О3.3):
 * opendir / readdir / rewinddir, "/" lists the volumes present; writes (О3.4): write, truncate, fsync,
 * unlink, rename, mkdir, rmdir, utime, chattr.
 *
 * Writes: BLK writes every sector at once (no write-back cache below FatFs). FatFs keeps one sector of
 * the volume (FAT / a directory) and one of each file until it moves on; fs flushes them at close,
 * fsync, and when it has had no request for FS_IDLE_US. Order on the disk: data, then the FAT, then the
 * directory entry - a cut anywhere leaves at most clusters no file owns (fsck: "lost"). */
#include <string.h>
#include "ff.h"
#include "diskio.h"
#include "fs.h"
#include "libs.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

mv_port_t *__mv_fs_port;
void __mv_pause_us(uint32_t us);

/* ---- BLK: one request at a time (only fs uses it), done = its interrupt (kernel k_driver_irq) */
static uint32_t blk_mask;
uint32_t __mv_fs_blk_timeouts;          /* waits for BLK that ended without its interrupt (the tests: 0) */

static int blk_io(uint16_t cmd, uint32_t lba, void *buf, uint32_t n)
{
	while (n) {
		uint16_t k = n > 64 ? 64 : (uint16_t)n;
		mv_signal_check(blk_mask);
		BLK_LBA = lba;
		BLK_ADDR = (uint32_t)buf;
		BLK_COUNT = k;
		BLK_CMD = cmd;
		while (BLK_STATUS & 1)          /* the timeout: a lost interrupt only slows it */
			if (!mv_wait(blk_mask, 20000)) __mv_fs_blk_timeouts++;
		if (BLK_STATUS & 2) return -1;
		lba += k;
		buf = (uint8_t *)buf + 512u * k;
		n -= k;
	}
	return 0;
}

DSTATUS disk_status(BYTE pdrv) { return pdrv || !(BLK_STATUS & 4) ? STA_NOINIT | STA_NODISK : 0; }
DSTATUS disk_initialize(BYTE pdrv) { return disk_status(pdrv); }
/* the sector cache: single sectors only (what FatFs reads one at a time: the FAT, directories), write-
 * through (a write goes to the disk at once and refreshes a cached copy), so the order of writes on the
 * disk stays FatFs's own. Whole runs of data go past it. Dropped when the medium may have changed. */
#define CACHE_N 32
static struct { uint32_t lba, age; uint8_t used; } cache[CACHE_N];
static uint8_t cache_data[CACHE_N][512] __attribute__((aligned(4)));
static uint32_t cache_clock, cache_sectors;
uint32_t __mv_fs_cache_hits, __mv_fs_cache_misses;     /* the tests */

static void cache_check(void)            /* another image in the OSD: the size changes (О3.6: the service sector's counters) */
{
	uint32_t n = (BLK_STATUS & 4) ? BLK_SECTORS : 0;
	if (n != cache_sectors) { memset(cache, 0, sizeof cache); cache_sectors = n; }
}
static int cache_find(uint32_t lba)
{
	for (int i = 0; i < CACHE_N; i++) if (cache[i].used && cache[i].lba == lba) return i;
	return -1;
}
static void cache_put(uint32_t lba, const uint8_t *b)
{
	int i = cache_find(lba);
	if (i < 0) {                            /* the oldest */
		i = 0;
		for (int k = 1; k < CACHE_N; k++) if (!cache[k].used || (cache[i].used && cache[k].age < cache[i].age)) i = k;
	}
	cache[i].lba = lba;
	cache[i].used = 1;
	cache[i].age = ++cache_clock;
	memcpy(cache_data[i], b, 512);
}

/* BLK needs an even address: FatFs reads / writes whole sectors straight into a caller's buffer at any
 * offset (xfer + an odd count of bytes already done): those go through one sector at a time */
static uint8_t bounce[512] __attribute__((aligned(4)));
static DRESULT blk_read(BYTE *buff, LBA_t sector, UINT count)
{
	if (!((uint32_t)buff & 1)) return blk_io(1, sector, buff, count) ? RES_ERROR : RES_OK;
	for (UINT i = 0; i < count; i++, buff += 512) {
		if (blk_io(1, sector + i, bounce, 1)) return RES_ERROR;
		memcpy(buff, bounce, 512);
	}
	return RES_OK;
}
DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
	if (pdrv) return RES_PARERR;
	cache_check();
	if (count != 1) return blk_read(buff, sector, count);
	int i = cache_find(sector);
	if (i >= 0) {
		memcpy(buff, cache_data[i], 512);
		cache[i].age = ++cache_clock;
		__mv_fs_cache_hits++;
		return RES_OK;
	}
	__mv_fs_cache_misses++;
	DRESULT r = blk_read(buff, sector, 1);
	if (r == RES_OK) cache_put(sector, buff);
	return r;
}
static DRESULT blk_write(const BYTE *buff, LBA_t sector, UINT count)
{
	if (!((uint32_t)buff & 1)) return blk_io(2, sector, (void *)buff, count) ? RES_ERROR : RES_OK;
	for (UINT i = 0; i < count; i++, buff += 512) {
		memcpy(bounce, buff, 512);
		if (blk_io(2, sector + i, bounce, 1)) return RES_ERROR;
	}
	return RES_OK;
}
DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{
	if (pdrv) return RES_PARERR;
	cache_check();
	DRESULT r = blk_write(buff, sector, count);
	for (UINT k = 0; k < count; k++) {    /* cached copies: the new data, or gone if the write failed */
		int i = cache_find(sector + k);
		if (i < 0) continue;
		if (r == RES_OK) memcpy(cache_data[i], buff + 512 * k, 512);
		else cache[i].used = 0;
	}
	return r;
}
DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
	if (pdrv) return RES_PARERR;
	switch (cmd) {
	case CTRL_SYNC: return RES_OK;
	case GET_SECTOR_COUNT: *(LBA_t *)buff = BLK_SECTORS; return RES_OK;
	case GET_SECTOR_SIZE: *(WORD *)buff = 512; return RES_OK;
	case GET_BLOCK_SIZE: *(DWORD *)buff = 1; return RES_OK;
	}
	return RES_PARERR;
}

/* ---- time: FAT keeps local time, dos gives UTC (mv_stat, mv_utime, the RTC). The offset of the zone at a
 * time comes from __mv_tz_offset_fn (the locale library's setting, mv_tz_offset); none set: UTC. */
int32_t (*__mv_tz_offset_fn)(int64_t t);   /* seconds east of UTC at t */
static int32_t tz_at(int64_t t) { int32_t (*f)(int64_t) = __mv_tz_offset_fn; return f ? f(t) : 0; }
static int64_t days_from_civil(int y, unsigned m, unsigned d)
{
	y -= m <= 2;
	const int era = (y >= 0 ? y : y - 399) / 400;
	const unsigned yoe = (unsigned)(y - era * 400);
	const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return (int64_t)era * 146097 + (int64_t)doe - 719468;
}
static int64_t fat_time(WORD date, WORD time)    /* local -> UTC */
{
	if (!date) return 0;
	int64_t d = days_from_civil(1980 + (date >> 9), (date >> 5) & 15, date & 31);
	int64_t local = d * 86400 + (time >> 11) * 3600 + ((time >> 5) & 63) * 60 + (time & 31) * 2;
	return local - tz_at(local - tz_at(local));   /* the offset at the UTC time, found from the local one */
}
static DWORD fat_pack(int64_t t)                 /* UTC -> local */
{
	t += tz_at(t);
	if (t < 0) t = 0;
	int64_t days = t / 86400, s = t % 86400;
	/* civil_from_days */
	days += 719468;
	int64_t era = (days >= 0 ? days : days - 146096) / 146097;
	unsigned doe = (unsigned)(days - era * 146097);
	unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	int y = (int)yoe + (int)era * 400;
	unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	unsigned mp = (5 * doy + 2) / 153;
	unsigned d = doy - (153 * mp + 2) / 5 + 1, m = mp + (mp < 10 ? 3 : -9);
	y += m <= 2;
	if (y < 1980) return (DWORD)(1 << 21 | 1 << 16);
	return (DWORD)(y - 1980) << 25 | (DWORD)m << 21 | (DWORD)d << 16 | (DWORD)(s / 3600) << 11 | (DWORD)(s / 60 % 60) << 5 | (DWORD)(s % 60 / 2);
}
DWORD get_fattime(void) { return fat_pack(mv_clock()); }

/* ---- volumes */
static FATFS vol_disk __attribute__((aligned(4)));
_Static_assert(offsetof(FATFS, win) % 2 == 0, "BLK writes to an even address");
_Static_assert(offsetof(FIL, buf) % 2 == 0, "BLK writes to an even address");

static int32_t fr_err(FRESULT r)
{
	switch (r) {
	case FR_OK: return 0;
	case FR_NO_FILE: case FR_NO_PATH: return MV_ENOENT;
	case FR_INVALID_NAME: case FR_INVALID_PARAMETER: case FR_INVALID_OBJECT: return MV_EINVAL;
	case FR_DENIED: case FR_WRITE_PROTECTED: return MV_EACCES;
	case FR_DISK_ERR: return MV_EIO;
	case FR_EXIST: return MV_EEXIST;
	case FR_NOT_READY: case FR_INVALID_DRIVE: case FR_NOT_ENABLED: return MV_ENOMEDIUM;
	case FR_NOT_ENOUGH_CORE: return MV_ENOMEM;
	case FR_TOO_MANY_OPEN_FILES: return MV_ENFILE;
	case FR_LOCKED: return MV_EBUSY;
	default: return MV_EIO;            /* FR_DISK_ERR, FR_INT_ERR, FR_NO_FILESYSTEM, FR_MKFS_ABORTED, FR_TIMEOUT */
	}
}

/* a path of the caller -> a FatFs path ("0:/..."); 1: "/", the root of the names (the volumes);
 * MV_ENOENT: not on a volume fs knows */
#define PATH_MAX_ 512
static int32_t fat_path(const char *p, char *out)
{
	const char *q = p;
	while (*q == '/') q++;
	if (*p == '/' && !*q) return 1;
	if (strncmp(p, "/disk", 5) || (p[5] && p[5] != '/')) return MV_ENOENT;
	p += 5;
	out[0] = '0'; out[1] = ':'; out[2] = '/';
	while (*p == '/') p++;
	size_t n = strlen(p);
	if (n + 4 > PATH_MAX_) return MV_EINVAL;
	memcpy(out + 3, p, n + 1);
	return 0;
}

/* ---- the caller's memory: only inside forbid, only while it is alive */
static int in_ram(const void *p, uint32_t n) { return (uint32_t)p >= 0x1000 && (uint32_t)p + n <= 0x400000 && (uint32_t)p + n >= (uint32_t)p; }

static int to_caller(mv_tid_t t, void *to, const void *from, uint32_t n)
{
	mv_forbid();
	int ok = __mv_alive(t);
	if (ok) memcpy(to, from, n);
	mv_permit();
	return ok;
}
static int from_caller(mv_tid_t t, void *to, const void *from, uint32_t n)
{
	mv_forbid();
	int ok = __mv_alive(t);
	if (ok) memcpy(to, from, n);
	mv_permit();
	return ok;
}
/* ---- the working directory of a process (О3.5): fs's block, set by FS_CHDIR / FS_INHERIT, "/" when none */
static struct { mv_tid_t proc; char *path; } cwd[K_TASKS];
static const char *cwd_get(mv_tid_t p) { return cwd[p & 0xFF].proc == p && cwd[p & 0xFF].path ? cwd[p & 0xFF].path : "/"; }
static int32_t cwd_put(mv_tid_t p, const char *s)
{
	size_t n = strlen(s) + 1;
	char *b = 0;
	if (strcmp(s, "/")) {                   /* "/" is the default: no block */
		if (!(b = mv_alloc(n, 0))) return MV_ENOMEM;
		memcpy(b, s, n);
	}
	mv_free(cwd[p & 0xFF].path);            /* this process's old one, or a dead one's */
	cwd[p & 0xFF].path = b;
	cwd[p & 0xFF].proc = p;
	return 0;
}

/* a path of the caller made absolute (from the directory of its process) and plain: no "." / ".." / "//" */
static int32_t norm_path(const char *dir, const char *p, char *out)
{
	static char tmp[PATH_MAX_];
	size_t n = 0, m = strlen(p), o = 0;
	if (*p != '/') {
		n = strlen(dir);
		if (n + 1 >= PATH_MAX_) return MV_EINVAL;
		memcpy(tmp, dir, n);
		tmp[n++] = '/';
	}
	if (n + m + 1 > PATH_MAX_) return MV_EINVAL;
	memcpy(tmp + n, p, m + 1);
	for (const char *s = tmp; *s; ) {
		while (*s == '/') s++;
		if (!*s) break;
		const char *e = s;
		while (*e && *e != '/') e++;
		size_t l = (size_t)(e - s);
		if (l == 2 && s[0] == '.' && s[1] == '.') {   /* up: "/" stays "/" */
			while (o && out[o - 1] != '/') o--;
			if (o) o--;
		} else if (!(l == 1 && s[0] == '.')) {
			if (o + 1 + l + 1 > PATH_MAX_) return MV_EINVAL;
			out[o++] = '/';
			memcpy(out + o, s, l);
			o += l;
		}
		s = e;
	}
	if (!o) out[o++] = '/';
	out[o] = 0;
	return 0;
}

static mv_tid_t cur_proc;               /* the process of the request being served */
static char norm[PATH_MAX_];            /* the last path path_of made plain */
static int32_t path_of(mv_tid_t t, const char *p, char *out)
{
	static char tmp[PATH_MAX_];
	if (!in_ram(p, 1)) return MV_EFAULT;
	mv_forbid();
	int ok = __mv_alive(t);
	uint32_t i = 0;
	if (ok)
		for (; i < sizeof tmp && (uint32_t)p + i < 0x400000 && (tmp[i] = p[i]); i++) ;
	mv_permit();
	if (!ok) return MV_ESRCH;
	if (i == sizeof tmp || (uint32_t)p + i >= 0x400000) return MV_EINVAL;
	if (!tmp[0]) return MV_ENOENT;
	int32_t r = norm_path(cwd_get(cur_proc), tmp, norm);
	return r ? r : fat_path(norm, out);
}

/* ---- open files: an object (a FatFs file or directory, fs's memory) and the descriptors naming it
 * (one per process and number; several may name one object - О3.5 inheritance - sharing its position) */
#define NOBJS 64
#define NFDS 128
uint32_t __mv_con_of(mv_tid_t proc);   /* os/exec/fd.c: the descriptors of a process that are the console */
#define FD_MAX 32
enum { O_FILE = 1, O_DIR, O_ROOT };     /* a file, a directory of a volume, "/" (the volumes) */
static struct fobj {
	uint8_t refs;                   /* descriptors naming it; 0: free */
	uint8_t kind, attr;
	uint8_t rd, wr, append;         /* O_FILE: open for reading, for writing; MV_O_APPEND */
	uint32_t next;                  /* O_ROOT: the next volume to list */
	FIL *f;                         /* O_FILE: fs's block */
	DIR *d;                         /* O_DIR: fs's block */
	int64_t mtime;
} obj[NOBJS];
static struct fdent {
	mv_tid_t proc;                  /* 0: free */
	int32_t fd;
	struct fobj *o;
} fde[NFDS];

static void put_obj(struct fobj *o)    /* one descriptor less; the last one closes it */
{
	if (--o->refs) return;
	if (o->kind == O_FILE) { f_close(o->f); mv_free(o->f); }
	if (o->kind == O_DIR) { f_closedir(o->d); mv_free(o->d); }
	o->f = 0;
	o->d = 0;
	o->kind = 0;
}
static void drop_fd(struct fdent *e)
{
	put_obj(e->o);
	e->o = 0;
	e->proc = 0;
}
static void sync_all(void)
{
	for (int i = 0; i < NOBJS; i++)
		if (obj[i].refs && obj[i].kind == O_FILE && obj[i].wr) f_sync(obj[i].f);
}
static void reap_files(void)
{
	for (int i = 0; i < NFDS; i++)
		if (fde[i].proc && !__mv_alive(fde[i].proc)) drop_fd(&fde[i]);
	for (int i = 0; i < K_TASKS; i++)
		if (cwd[i].path && !__mv_alive(cwd[i].proc)) { mv_free(cwd[i].path); cwd[i].path = 0; cwd[i].proc = 0; }
}
static struct fdent *fd_of(mv_tid_t proc, int32_t fd)
{
	for (int i = 0; i < NFDS; i++)
		if (fde[i].proc == proc && fde[i].fd == fd) return &fde[i];
	return 0;
}

static void stat_fill(struct mv_stat *st, uint32_t mode, uint64_t bytes, int64_t mtime, uint8_t attr)
{
	memset(st, 0, sizeof *st);
	st->size = sizeof *st;
	st->mode = mode;
	st->bytes = bytes;
	st->mtime = mtime;
	st->volume = 1;
	st->attr = attr & (AM_RDO | AM_HID | AM_SYS | AM_ARC);
}
static uint32_t mode_of(uint8_t attr) { return attr & AM_DIR ? MV_S_IFDIR | 0755 : MV_S_IFREG | (attr & AM_RDO ? 0444 : 0644); }

static uint8_t xfer[4096] __attribute__((aligned(4)));
static int32_t st_out(const struct fs_req *q, mv_tid_t t, struct mv_stat *st);

/* a new object for the lowest free descriptor of the process (MV_EMFILE / MV_ENFILE); it counts once
 * new_fd() has named it */
static int32_t new_obj(mv_tid_t proc, struct fobj **out)
{
	int fd = 0;
	uint32_t c = __mv_con_of(proc);
	while (fd < FD_MAX && ((c >> fd & 1) || fd_of(proc, fd))) fd++;
	if (fd == FD_MAX) return MV_EMFILE;
	struct fobj *o = 0;
	for (int i = 0; i < NOBJS && !o; i++) if (!obj[i].refs) o = &obj[i];
	int any = 0;
	for (int i = 0; i < NFDS && !any; i++) any = !fde[i].proc;
	if (!o || !any) return MV_ENFILE;
	memset(o, 0, sizeof *o);
	*out = o;
	return fd;
}
static int new_fd(mv_tid_t proc, int32_t fd, struct fobj *o)
{
	for (int i = 0; i < NFDS; i++)
		if (!fde[i].proc) { fde[i].proc = proc; fde[i].fd = fd; fde[i].o = o; o->refs++; return 1; }
	return 0;
}

static int32_t do_open(const struct fs_req *q, mv_tid_t t, mv_tid_t proc)
{
	static char path[PATH_MAX_];
	int32_t r = path_of(t, q->path, path);
	if (r < 0) return r;
	if (r == 1) return MV_EISDIR;           /* "/" */
	uint32_t acc = q->flags & 3;
	if (acc == 3) return MV_EINVAL;
	BYTE mode = acc == MV_O_RDONLY ? FA_READ : acc == MV_O_WRONLY ? FA_WRITE : FA_READ | FA_WRITE;
	if (q->flags & MV_O_CREAT) {
		if (acc == MV_O_RDONLY) mode |= FA_WRITE;   /* FatFs creates only with write access; reads stay refused below */
		mode |= q->flags & MV_O_EXCL ? FA_CREATE_NEW : q->flags & MV_O_TRUNC ? FA_CREATE_ALWAYS : FA_OPEN_ALWAYS;
	}
	struct fobj *o;
	int32_t fd = new_obj(proc, &o);
	if (fd < 0) return fd;
	static FILINFO fi;
	if (!path[3]) return MV_EISDIR;         /* the root of the volume */
	FRESULT fr = f_stat(path, &fi);
	if (fr == FR_OK && (q->flags & MV_O_CREAT) && (q->flags & MV_O_EXCL)) return MV_EEXIST;   /* before FatFs's lock check */
	if (fr == FR_OK && (fi.fattrib & AM_DIR)) return MV_EISDIR;
	if (fr == FR_OK && (fi.fattrib & AM_RDO) && (mode & FA_WRITE)) return MV_EACCES;
	FIL *f = mv_alloc(sizeof *f, 0);
	if (!f) return MV_ENOMEM;
	fr = f_open(f, path, mode);
	if (fr == FR_OK && (q->flags & MV_O_TRUNC) && !(mode & FA_CREATE_ALWAYS) && acc != MV_O_RDONLY) fr = f_truncate(f);
	if (fr != FR_OK) { mv_free(f); return fr_err(fr); }
	if (f_stat(path, &fi) != FR_OK) fi.fdate = fi.ftime = fi.fattrib = 0;
	o->kind = O_FILE;
	o->f = f;
	o->mtime = fat_time(fi.fdate, fi.ftime);
	o->attr = fi.fattrib;
	o->wr = acc != MV_O_RDONLY;
	o->rd = acc != MV_O_WRONLY;
	o->append = (q->flags & MV_O_APPEND) != 0;
	new_fd(proc, fd, o);
	return fd;
}

static int32_t do_opendir(const struct fs_req *q, mv_tid_t t, mv_tid_t proc)
{
	static char path[PATH_MAX_];
	int32_t r = path_of(t, q->path, path);
	if (r < 0) return r;
	struct fobj *o;
	int32_t fd = new_obj(proc, &o);
	if (fd < 0) return fd;
	DIR *d = 0;
	if (r != 1) {
		if (path[3]) {                  /* not the root of the volume: a directory? */
			FILINFO fi;
			FRESULT fr = f_stat(path, &fi);
			if (fr != FR_OK) return fr_err(fr);
			if (!(fi.fattrib & AM_DIR)) return MV_ENOTDIR;
		}
		if (!(d = mv_alloc(sizeof *d, 0))) return MV_ENOMEM;
		FRESULT fr = f_opendir(d, path);
		if (fr != FR_OK) { mv_free(d); return fr_err(fr); }
	}
	o->kind = r == 1 ? O_ROOT : O_DIR;
	o->d = d;
	o->next = 0;
	new_fd(proc, fd, o);
	return fd;
}

/* the volumes listed in "/" */
static const char *const vol_names[] = { "disk" };
#define NVOLS 1
static int vol_present(uint32_t i) { return i == 0 && !disk_status(0); }

static int32_t do_readdir(const struct fs_req *q, mv_tid_t t, struct fobj *o)
{
	if (q->n < 8 || !in_ram(q->buf, q->n)) return MV_EINVAL;
	static struct mv_dirent e;
	memset(&e, 0, sizeof e);
	if (o->kind == O_ROOT) {
		while (o->next < NVOLS && !vol_present(o->next)) o->next++;   /* only the present ones */
		if (o->next >= NVOLS) return MV_ENOENT;
		e.mode = MV_S_IFDIR | 0755;
		e.attr = AM_DIR;
		strcpy(e.name, vol_names[o->next++]);
	} else {
		static FILINFO fi;
		FRESULT fr = f_readdir(o->d, &fi);
		if (fr != FR_OK) return fr_err(fr);
		if (!fi.fname[0]) return MV_ENOENT;
		e.mode = mode_of(fi.fattrib);
		e.bytes = fi.fattrib & AM_DIR ? 0 : fi.fsize;
		e.mtime = fat_time(fi.fdate, fi.ftime);
		e.attr = fi.fattrib & (AM_RDO | AM_HID | AM_SYS | AM_ARC);
		strncpy(e.name, fi.fname, sizeof e.name - 1);
	}
	uint32_t n = q->n < sizeof e ? q->n : sizeof e;
	e.size = n;
	return to_caller(t, q->buf, &e, n) ? 0 : MV_ESRCH;
}

static int32_t do_read(const struct fs_req *q, mv_tid_t t, struct fobj *o)
{
	if (!in_ram(q->buf, q->n)) return MV_EFAULT;
	uint32_t done = 0;
	while (done < q->n) {
		UINT want = q->n - done > sizeof xfer ? sizeof xfer : q->n - done, got = 0;
		FRESULT fr = f_read(o->f, xfer, want, &got);
		if (fr != FR_OK) return done ? (int32_t)done : fr_err(fr);
		if (got && !to_caller(t, (uint8_t *)q->buf + done, xfer, got)) return MV_ESRCH;
		done += got;
		if (got < want) break;
	}
	return (int32_t)done;
}

static int32_t do_write(const struct fs_req *q, mv_tid_t t, struct fobj *o)
{
	if (!in_ram(q->buf, q->n)) return MV_EFAULT;
	if (o->append) f_lseek(o->f, f_size(o->f));
	uint32_t done = 0;
	while (done < q->n) {
		UINT want = q->n - done > sizeof xfer ? sizeof xfer : q->n - done, put = 0;
		if (!from_caller(t, xfer, (const uint8_t *)q->buf + done, want)) return MV_ESRCH;
		FRESULT fr = f_write(o->f, xfer, want, &put);
		done += put;
		if (fr != FR_OK) return done ? (int32_t)done : fr_err(fr);
		if (put < want) return done ? (int32_t)done : MV_ENOSPC;   /* the volume is full */
	}
	return (int32_t)done;
}

static int32_t do_truncate(const struct fs_req *q, struct fobj *o)
{
	if (q->pos < 0 || q->pos > 0xFFFFFFFFLL) return MV_EINVAL;
	FSIZE_t at = f_tell(o->f), to = (FSIZE_t)q->pos, size = f_size(o->f);
	FRESULT fr = FR_OK;
	if (to < size) {
		fr = f_lseek(o->f, to);
		if (fr == FR_OK) fr = f_truncate(o->f);
	} else if (to > size) {                 /* grows with zeros (FatFs would leave what the clusters held) */
		fr = f_lseek(o->f, size);
		memset(xfer, 0, sizeof xfer);
		while (fr == FR_OK && size < to) {
			UINT n = to - size > sizeof xfer ? sizeof xfer : (UINT)(to - size), put = 0;
			fr = f_write(o->f, xfer, n, &put);
			if (fr == FR_OK && put < n) return MV_ENOSPC;
			size += put;
		}
	}
	/* the position stays, but not past the new end: FatFs cannot keep one there without growing the file */
	if (fr == FR_OK) fr = f_lseek(o->f, at < f_size(o->f) ? at : f_size(o->f));
	return fr_err(fr);
}

/* is the new place of a directory inside it? Compared as objects (the start cluster of every directory on
 * the way to the new place), not as strings: FatFs finds names in any case (Cyrillic too) and by their
 * short alias. 1 / 0. */
static int in_subtree(const char *dir, const char *to)
{
	static DIR a, b;
	static char pre[PATH_MAX_];
	if (f_opendir(&a, dir) != FR_OK) return 0;
	DWORD cl = a.obj.sclust;
	f_closedir(&a);
	size_t n = strlen(to);
	for (size_t i = 3; i <= n; i++) {       /* "0:/a", "0:/a/b" ... up to the new place's parent */
		if (to[i] != '/') continue;
		memcpy(pre, to, i);
		pre[i] = 0;
		if (f_opendir(&b, pre) != FR_OK) return 0;
		DWORD c = b.obj.sclust;
		f_closedir(&b);
		if (c == cl) return 1;
	}
	return 0;
}

/* the calls on names: one path (two for rename) */
static int32_t do_names(const struct fs_req *q, mv_tid_t t)
{
	static char path[PATH_MAX_], path2[PATH_MAX_];
	static FILINFO fi;
	int32_t r = path_of(t, q->path, path);
	if (r < 0) return r;
	if (r == 1 || !path[3]) return q->m.type == FS_MKDIR ? MV_EEXIST : MV_EBUSY;   /* "/", the root of a volume */
	FRESULT fr = f_stat(path, &fi);
	switch (q->m.type) {
	case FS_MKDIR:
		return fr == FR_OK ? MV_EEXIST : fr_err(f_mkdir(path));
	case FS_UNLINK:
		if (fr != FR_OK) return fr_err(fr);
		if (fi.fattrib & AM_DIR) return MV_EISDIR;
		return fr_err(f_unlink(path));  /* open: FR_LOCKED -> MV_EBUSY; read-only: MV_EACCES */
	case FS_RMDIR: {
		if (fr != FR_OK) return fr_err(fr);
		if (!(fi.fattrib & AM_DIR)) return MV_ENOTDIR;
		static DIR d;
		static FILINFO e;
		fr = f_opendir(&d, path);
		if (fr == FR_OK) fr = f_readdir(&d, &e);
		f_closedir(&d);
		if (fr != FR_OK) return fr_err(fr);
		if (e.fname[0]) return MV_ENOTEMPTY;
		return fr_err(f_unlink(path));
	}
	case FS_RENAME: {
		if (fr != FR_OK) return fr_err(fr);
		int32_t r2 = path_of(t, q->path2, path2);
		if (r2 < 0) return r2;
		if (r2 == 1 || !path2[3]) return MV_EBUSY;
		if ((fi.fattrib & AM_DIR) && in_subtree(path, path2)) return MV_EINVAL;   /* a directory into itself */
		/* FatFs first: it refuses an open source (FR_LOCKED) and takes the same object under another
		 * case as free; only FR_EXIST means another file is there, which then goes first (a cut between
		 * the two steps leaves the new one under its old name) */
		FRESULT r = f_rename(path, path2);
		if (r != FR_EXIST) return fr_err(r);
		static FILINFO fi2;
		if (f_stat(path2, &fi2) != FR_OK) return MV_EIO;
		if ((fi2.fattrib & AM_DIR) || (fi.fattrib & AM_DIR)) return (fi2.fattrib & AM_DIR) ? MV_EISDIR : MV_ENOTDIR;
		FRESULT u = f_unlink(path2);
		if (u != FR_OK) return fr_err(u);
		return fr_err(f_rename(path, path2));
	}
	case FS_UTIME: {
		if (fr != FR_OK) return fr_err(fr);
		DWORD p = fat_pack(q->pos);
		fi.fdate = (WORD)(p >> 16);
		fi.ftime = (WORD)p;
		return fr_err(f_utime(path, &fi));
	}
	case FS_CHATTR: {
		if (fr != FR_OK) return fr_err(fr);
		BYTE m = AM_RDO | AM_HID | AM_SYS | AM_ARC;
		BYTE set = (BYTE)(q->flags & m), clr = (BYTE)(q->clear & m);
		return fr_err(f_chmod(path, set, set | clr));
	}
	}
	return MV_ENOSYS;
}

static int32_t do_stat(const struct fs_req *q, mv_tid_t t)
{
	static char path[PATH_MAX_];
	int32_t r = path_of(t, q->path, path);
	if (r < 0) return r;
	struct mv_stat st;
	if (r == 1 || !path[3]) stat_fill(&st, MV_S_IFDIR | 0755, 0, 0, AM_DIR);   /* "/", /disk itself */
	else {
		FILINFO fi;
		FRESULT fr = f_stat(path, &fi);
		if (fr != FR_OK) return fr_err(fr);
		stat_fill(&st, mode_of(fi.fattrib), fi.fsize, fat_time(fi.fdate, fi.ftime), fi.fattrib);
	}
	return st_out(q, t, &st);
}

static int32_t st_out(const struct fs_req *q, mv_tid_t t, struct mv_stat *st)
{
	if (q->n < 8 || !in_ram(q->buf, q->n)) return MV_EINVAL;
	uint32_t n = q->n < sizeof *st ? q->n : sizeof *st;
	st->size = n;
	return to_caller(t, q->buf, st, n) ? 0 : MV_ESRCH;
}

static int32_t do_seek(struct fs_req *q, struct fobj *o)
{
	int64_t base = q->flags == MV_SEEK_SET ? 0 : q->flags == MV_SEEK_CUR ? (int64_t)f_tell(o->f) :
	               q->flags == MV_SEEK_END ? (int64_t)f_size(o->f) : -1;
	if (base < 0) return MV_EINVAL;
	int64_t p = base + q->pos;
	if (p < 0 || p > 0xFFFFFFFFLL) return MV_EINVAL;
	FRESULT fr = f_lseek(o->f, (FSIZE_t)p);
	if (fr != FR_OK) return fr_err(fr);
	q->pos = p;
	return 0;
}

/* a string to the caller's buffer: its length, MV_ERANGE if it does not fit */
static int32_t str_out(const struct fs_req *q, mv_tid_t t, const char *str)
{
	uint32_t n = (uint32_t)strlen(str) + 1;
	if (!in_ram(q->buf, q->n ? q->n : 1)) return MV_EFAULT;
	if (q->n < n) return MV_ERANGE;
	return to_caller(t, q->buf, str, n) ? (int32_t)n - 1 : MV_ESRCH;
}

/* FS_CHDIR: flags 1: the process's directory; 0: only the plain path into buf (mv_exec checks cwd) */
static int32_t do_chdir(const struct fs_req *q, mv_tid_t t, mv_tid_t proc)
{
	static char path[PATH_MAX_];
	int32_t r = path_of(t, q->path, path);
	if (r < 0) return r;
	if (r == 0) {
		static FILINFO fi;
		static DIR d;
		if (path[3]) {
			FRESULT fr = f_stat(path, &fi);
			if (fr != FR_OK) return fr_err(fr);
			if (!(fi.fattrib & AM_DIR)) return MV_ENOTDIR;
		} else {                        /* the root of a volume: is it there? */
			FRESULT fr = f_opendir(&d, path);
			if (fr != FR_OK) return fr_err(fr);
			f_closedir(&d);
		}
	}
	return q->flags ? cwd_put(proc, norm) : str_out(q, t, norm);
}

/* FS_INHERIT: the first request of a process started by mv_exec, before its program runs: its 0-2 name
 * what the given descriptors of the parent process name (buf: int32_t[3], -1: none), path: its directory */
static int32_t do_inherit(const struct fs_req *q, mv_tid_t t, mv_tid_t proc)
{
	int32_t map[3];
	if (!in_ram(q->buf, sizeof map)) return MV_EFAULT;
	if (!from_caller(t, map, q->buf, sizeof map)) return MV_ESRCH;
	mv_tid_t parent = K_PUB->tasks[proc & 0xFF].pproc;
	if (!parent || !__mv_alive(parent)) return MV_ESRCH;
	for (int i = 0; i < 3; i++) {
		struct fdent *pe = map[i] >= 0 ? fd_of(parent, map[i]) : 0, *old = fd_of(proc, i);
		if (!pe) continue;
		if (old) drop_fd(old);
		if (!new_fd(proc, i, pe->o)) return MV_ENFILE;
	}
	if (!q->path) return 0;
	static char path[PATH_MAX_];
	int32_t r = path_of(t, q->path, path);
	return r < 0 ? r : cwd_put(proc, norm);
}

/* the answer: inside forbid, only while the caller is alive (its request is on its stack) */
static void answer(struct fs_req *r, mv_tid_t t, int32_t result, const struct fs_req *q)
{
	mv_forbid();
	if (__mv_alive(t)) {
		r->result = result;
		r->pos = q->pos;
		r->done = 1;
		mv_signal(t, MV_SIG_DOS);
	}
	mv_permit();
}

#define FS_PRI 15                       /* above programs and the UI: it mostly waits for BLK */
#define FS_IDLE_US 300000               /* idle this long: files open for writing are synced */
static volatile int quit;

static int32_t fs_main(void *arg)
{
	(void)arg;
	mv_port_t *port = mv_port_create(0);    /* fs's own: a port and a signal belong to their task */
	int32_t bit = mv_signal_alloc();
	if (!port || bit < 0) return MV_ENOMEM;
	blk_mask = 1u << bit;
	f_mount(&vol_disk, "0:", 0);            /* mounted at the first use */
	mv_forbid();
	K_PUB->blk_task = mv_task_self();
	K_PUB->blk_mask = blk_mask;
	__mv_fs_port = port;
	mv_permit();
	uint32_t pm = mv_port_signal(port);
	while (!quit) {
		if (!mv_wait(pm, FS_IDLE_US)) {         /* no request for a while: what FatFs holds goes to the disk */
			sync_all();
			continue;
		}
		for (;;) {
			struct fs_req q, *r;
			mv_tid_t t = 0, proc = 0;
			mv_forbid();                    /* a message of a task that died has left the port with it */
			r = (struct fs_req *)mv_msg_get(__mv_fs_port);
			if (r) {
				t = r->m.sender;
				if (__mv_alive(t)) { q = *r; proc = K_PUB->tasks[t & 0xFF].process; }
				else r = 0;
			}
			mv_permit();
			if (!r) { if (t) continue; break; }
			reap_files();
			if (q.m.type == FS_STAT || q.m.type == FS_OPENDIR || q.m.type == FS_OPEN || (q.m.type >= FS_UNLINK && q.m.type <= FS_CHATTR))
				sync_all();             /* a name sees what the open files have written (size, time) */
			int32_t res;
			struct fobj *o = 0;
			struct fdent *e = 0;
			int named = q.m.type == FS_OPEN || q.m.type == FS_STAT || q.m.type == FS_OPENDIR || q.m.type == FS_QUIT ||
			            (q.m.type >= FS_UNLINK && q.m.type <= FS_CHATTR) || q.m.type >= FS_CHDIR;
			cur_proc = proc;
			int wr_op = q.m.type == FS_WRITE || q.m.type == FS_TRUNCATE;
			int dir_op = q.m.type == FS_READDIR || q.m.type == FS_REWINDDIR;
			if (!named && !(e = fd_of(proc, q.fd))) res = MV_EBADF;
			else if ((o = e ? e->o : 0), o && dir_op && o->kind == O_FILE) res = MV_ENOTDIR;
			else if (o && (q.m.type == FS_READ || q.m.type == FS_SEEK || wr_op || q.m.type == FS_FSYNC) && o->kind != O_FILE) res = MV_EISDIR;
			else if (o && ((wr_op && !o->wr) || (q.m.type == FS_READ && !o->rd))) res = MV_EBADF;   /* not open for it */
			else switch (q.m.type) {
			case FS_OPEN: res = do_open(&q, t, proc); break;
			case FS_CHDIR: res = do_chdir(&q, t, proc); break;
			case FS_GETCWD: res = str_out(&q, t, cwd_get(proc)); break;
			case FS_INHERIT: res = do_inherit(&q, t, proc); break;
			case FS_OPENDIR: res = do_opendir(&q, t, proc); break;
			case FS_STAT: res = do_stat(&q, t); break;
			case FS_READ: res = do_read(&q, t, o); break;
			case FS_SEEK: res = do_seek(&q, o); break;
			case FS_READDIR: res = do_readdir(&q, t, o); break;
			case FS_WRITE: res = do_write(&q, t, o); break;
			case FS_TRUNCATE: res = do_truncate(&q, o); break;
			case FS_FSYNC: res = fr_err(f_sync(o->f)); break;
			case FS_UNLINK: case FS_RENAME: case FS_MKDIR: case FS_RMDIR: case FS_UTIME: case FS_CHATTR:
				res = do_names(&q, t);
				break;
			case FS_REWINDDIR:
				if (o->kind == O_DIR) res = fr_err(f_rewinddir(o->d));
				else { o->next = 0; res = 0; }
				break;
			case FS_FSTAT: {
				struct mv_stat st;
				if (o->kind == O_FILE) stat_fill(&st, mode_of(o->attr), f_size(o->f), o->mtime, o->attr);
				else stat_fill(&st, MV_S_IFDIR | 0755, 0, 0, AM_DIR);
				res = st_out(&q, t, &st);
				break;
			}
			case FS_QUIT:                   /* the tests: the kernel halts when nothing can run */
				mv_forbid();
				__mv_fs_port = 0;
				K_PUB->blk_task = 0;
				mv_permit();
				quit = 1;
				res = 0;
				break;
			case FS_CLOSE:
				drop_fd(e);
				res = 0;
				break;
			default: res = MV_ENOSYS;
			}
			answer(r, t, res, &q);
			if (quit) break;
		}
	}
	mv_port_delete(port);
	return 0;
}

int32_t __mv_fs_start(void)
{
	if (__mv_fs_port) return 0;
	struct mv_spawn sp = { sizeof sp, fs_main, 0, 8192, FS_PRI, { 3, 0, 0 }, "fs" };   /* its own process, of the system (not killed) */
	mv_tid_t t = mv_task_spawn(&sp);
	if (t < 0) return t;
	while (!__mv_fs_port && __mv_alive(t)) __mv_pause_us(1000);
	return __mv_fs_port ? 0 : MV_ENOMEM;
}
