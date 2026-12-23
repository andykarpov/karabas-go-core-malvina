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
#include <strings.h>
#include "ff.h"
#include "diskio.h"
#include "fs.h"
#include "libs.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"
#include "os/sd2svc.h"

mv_port_t *__mv_fs_port;
void __mv_pause_us(uint32_t us);

/* ---- BLK: one request at a time (only fs uses it), done = its interrupt (kernel k_driver_irq) */
static uint32_t blk_mask;
uint32_t __mv_fs_blk_timeouts;          /* waits for BLK that ended without its interrupt (the tests: 0) */
uint32_t __mv_fs_blk_errors;            /* BLK requests that ended with an error (the tests: a refused write) */

static int blk_io(uint16_t cmd, uint32_t lba, void *buf, uint32_t n)
{
	while (n) {
		uint16_t k = n > 64 ? 64 : (uint16_t)n;
		mv_signal_check(blk_mask);
		struct k_pub *p = K_PUB;        /* О47: what diag.c shows */
		p->blk_lba = lba; p->blk_us = SYS_US; p->blk_n++; p->blk_busy = 1;
		BLK_LBA = lba;
		BLK_ADDR = (uint32_t)buf;
		BLK_COUNT = k;
		BLK_CMD = cmd;
		while (BLK_STATUS & 1)          /* the timeout: a lost interrupt only slows it */
			if (!mv_wait(blk_mask, 20000)) __mv_fs_blk_timeouts++;
		p->blk_took = SYS_US - p->blk_us; p->blk_busy = 0;
		if (BLK_STATUS & 2) { p->blk_errs++; p->blk_row++; p->blk_bad = lba; return -1; }
		p->blk_row = 0;
		lba += k;
		buf = (uint8_t *)buf + 512u * k;
		n -= k;
	}
	return 0;
}

/* ---- the disks (О3.6): pdrv 0 = the image (/disk); 1 = the SD2 card (/sd2) in the two-disk mode of BLK
 * (docs/HW.md: SECTORS = FFFFFFFF, SD2 from sector 80000000, the service sector FFFFFFFE). A medium may
 * change under fs (the OSD, the card slot): the service sector's counters say so. fs reads it at a BLK
 * error and before a request when 100 ms have passed; a change makes the volume's open files stale (their
 * FatFs blocks freed unflushed, MV_ESTALE), drops its cached sectors and mounts it anew. The firmware
 * refuses writes to a changed medium until the service sector is read: what fs held for the old medium
 * never reaches the new one. Without the two-disk mode (older firmware): the image only; a change of
 * SECTORS counts as a change of the medium. */
#define NV 3                            /* /disk, /sd2 (BLK), /ram (video memory, О3.7) */
#define NBLK 2                          /* the ones behind BLK */
#define RAMV 2
static struct vol {
	FATFS fs;
	const char *name;               /* the mount point under "/" */
	uint32_t base;                  /* its first sector in BLK */
	uint32_t sectors;               /* 0: no medium */
	uint32_t seen;                  /* the service sector's counter of it, last seen */
	uint32_t changes;               /* mv_volume.changes */
	uint8_t wp;
} vols[NV] __attribute__((aligned(4))) = { { .name = "disk" }, { .name = "sd2", .base = SD2SVC_SD2_BASE }, { .name = "ram" } };
static int two_disks;                   /* the firmware's two-disk mode */
volatile uint32_t __mv_fs_media = 1u << RAMV;   /* О6.2: the volumes with a medium (bit id - 1): wm reads it, never waits for fs */
/* О6.2 mv_volume_watch: up to 8 ports told of every change of a medium; a dead task's go */
#define NWATCH 8
static struct watch { mv_port_t *port; uint32_t type; mv_tid_t task; } watches[NWATCH];
static void watch_prune(void)
{
	for (int k = 0; k < NWATCH; k++)
		if (watches[k].port && (!__mv_alive(watches[k].task) || !mv_port_signal(watches[k].port))) watches[k].port = 0;
}
static int32_t do_watch(const struct fs_req *q, mv_tid_t t)
{
	mv_port_t *p = (mv_port_t *)q->buf;
	watch_prune();
	if (!p) {                               /* stop: the caller's */
		for (int k = 0; k < NWATCH; k++) if (watches[k].task == t) watches[k].port = 0;
		return 0;
	}
	if (!mv_port_signal(p)) return MV_EINVAL;
	int free_k = -1;
	for (int k = 0; k < NWATCH; k++) {
		if (watches[k].port == p) { watches[k].type = q->n; watches[k].task = t; return 0; }
		if (!watches[k].port && free_k < 0) free_k = k;
	}
	if (free_k < 0) return MV_EBUSY;
	watches[free_k] = (struct watch){ p, q->n, t };
	return 0;
}
static void watch_tell(uint32_t d)      /* the volume d's medium changed: a message to each port, its task's to free */
{
	watch_prune();
	for (int k = 0; k < NWATCH; k++) {
		struct watch *w = &watches[k];
		if (!w->port) continue;
		struct mv_volume_msg *m = mv_alloc(sizeof *m, MV_MEM_CLEAR);
		if (!m) continue;
		m->m.size = sizeof *m;
		m->m.type = w->type;
		m->volume = d + 1;
		mv_forbid();                    /* the task and its port still there as the message goes */
		if (__mv_alive(w->task) && mv_port_signal(w->port) && mv_mem_give(m, w->task) == 0) { mv_msg_put(w->port, &m->m); m = 0; }
		mv_permit();
		if (m) { mv_free(m); w->port = 0; }
	}
}
static uint32_t media_pending;          /* changed volumes (bits), not yet dealt with */
static uint64_t media_at;               /* when the service sector was last read */
uint32_t __mv_fs_media_poll_us = 100000;   /* the tests may stop it */

static int vol_known(uint32_t d) { return d < NV && (d != 1 || two_disks); }
DSTATUS disk_status(BYTE pdrv)
{
	if (pdrv == RAMV) return 0;             /* always there: made at its first use (ram_ready) */
	if (!vol_known(pdrv) || !vols[pdrv].sectors) return STA_NOINIT | STA_NODISK;
	return vols[pdrv].wp ? STA_PROTECT : 0;
}
DSTATUS disk_initialize(BYTE pdrv) { return disk_status(pdrv); }

/* the service sector -> the volumes; changed ones go into media_pending. 0: not read */
static int media_poll(void)
{
	static struct sd2svc sv __attribute__((aligned(4)));
	media_at = mv_time_us();
	uint32_t sec[NBLK] = { 0, 0 }, cnt[NBLK] = { 0, 0 }, wp[NBLK] = { 0, 0 };
	if (!two_disks) {
		sec[0] = (BLK_STATUS & 4) ? BLK_SECTORS : 0;
		cnt[0] = vols[0].seen + (sec[0] != vols[0].sectors);
	} else {
		if (blk_io(1, SD2SVC_SECTOR, &sv, 1) || sv.magic != SD2SVC_MAGIC) return 0;
		sec[0] = sv.img_sectors; cnt[0] = sv.img_changes; wp[0] = sv.img_wp;
		sec[1] = sv.sd2_sectors; cnt[1] = sv.sd2_changes; wp[1] = sv.sd2_wp;
	}
	for (int d = 0; d < NBLK; d++) {
		if (!vol_known(d)) continue;
		if (cnt[d] != vols[d].seen || sec[d] != vols[d].sectors) media_pending |= 1u << d;
		vols[d].seen = cnt[d];
		vols[d].sectors = sec[d];
		vols[d].wp = (uint8_t)wp[d];
		if (sec[d]) __mv_fs_media |= 1u << d; else __mv_fs_media &= ~(1u << d);
	}
	return 1;
}
static void media_start(void)
{
	two_disks = (BLK_STATUS & 4) && BLK_SECTORS == 0xFFFFFFFFu;
	if (two_disks && !media_poll()) two_disks = 0;  /* no service sector: one disk that big */
	if (!two_disks) media_poll();
	media_pending = 0;                      /* what is there at the start is no change */
}

/* ---- /ram (О3.7): a FAT disk in video memory, RAM_BYTES taken at its first use and kept. The CPU copies
 * through the window at 800000; VIDEO.VRAM_BANK belongs to the task (the kernel keeps it per task, О4),
 * so fs sets its own and nobody else sees it. */
#define RAM_BYTES 0x400000u
#define NO_VRAM 0xFFFFFFFFu
static uint32_t ram_vram = NO_VRAM;     /* its address in video memory */
static void ram_copy(uint32_t sector, BYTE *buf, UINT count, int wr)
{
	for (UINT i = 0; i < count; i++, buf += 512) {
		uint32_t a = ram_vram + (sector + i) * 512u;    /* in its one bank */
		void *w = (void *)(0x800000u + (a & 0x3FFFFFu));
		VID_VRAM_BANK = (uint16_t)(a >> 22);
		if (wr) memcpy(w, buf, 512); else memcpy(buf, w, 512);
	}
}

/* the sector cache: single sectors only (what FatFs reads one at a time: the FAT, directories), write-
 * through (a write goes to the disk at once and refreshes a cached copy), so the order of writes on the
 * disk stays FatFs's own. Whole runs of data go past it. Keyed by the BLK sector; a volume's sectors are
 * dropped when its medium changes. */
#define CACHE_N 32
static struct { uint32_t lba, age; uint8_t used; } cache[CACHE_N];
static uint8_t cache_data[CACHE_N][512] __attribute__((aligned(4)));
static uint32_t cache_clock;
uint32_t __mv_fs_cache_hits, __mv_fs_cache_misses;     /* the tests */

static void cache_drop(uint32_t d)
{
	for (int i = 0; i < CACHE_N; i++)
		if (cache[i].used && (cache[i].lba >= SD2SVC_SD2_BASE) == (d == 1)) cache[i].used = 0;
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
/* a BLK error: was it a change of the medium? Until fs has dealt with it (media_apply, after the FatFs
 * call), nothing more goes to that volume */
static DRESULT blk_failed(void)
{
	__mv_fs_blk_errors++;
	media_poll();
	return RES_ERROR;
}
DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{
	if (!vol_known(pdrv)) return RES_PARERR;
	if (pdrv == RAMV) { ram_copy((uint32_t)sector, buff, count, 0); return RES_OK; }
	if (media_pending & (1u << pdrv)) return RES_ERROR;
	uint32_t lba = vols[pdrv].base + (uint32_t)sector;
	if (count != 1) return blk_read(buff, lba, count) ? blk_failed() : RES_OK;
	int i = cache_find(lba);
	if (i >= 0) {
		memcpy(buff, cache_data[i], 512);
		cache[i].age = ++cache_clock;
		__mv_fs_cache_hits++;
		return RES_OK;
	}
	__mv_fs_cache_misses++;
	if (blk_read(buff, lba, 1)) return blk_failed();
	cache_put(lba, buff);
	return RES_OK;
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
	if (!vol_known(pdrv)) return RES_PARERR;
	if (pdrv == RAMV) { ram_copy((uint32_t)sector, (BYTE *)buff, count, 1); return RES_OK; }
	if (media_pending & (1u << pdrv)) return RES_ERROR;
	uint32_t lba = vols[pdrv].base + (uint32_t)sector;
	DRESULT r = blk_write(buff, lba, count);
	for (UINT k = 0; k < count; k++) {    /* cached copies: the new data, or gone if the write failed */
		int i = cache_find(lba + k);
		if (i < 0) continue;
		if (r == RES_OK) memcpy(cache_data[i], buff + 512 * k, 512);
		else cache[i].used = 0;
	}
	return r == RES_OK ? r : blk_failed();
}
DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
	if (!vol_known(pdrv)) return RES_PARERR;
	switch (cmd) {
	case CTRL_SYNC: return RES_OK;
	case GET_SECTOR_COUNT: *(LBA_t *)buff = vols[pdrv].sectors; return RES_OK;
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
_Static_assert(offsetof(struct vol, fs) == 0 && offsetof(FATFS, win) % 2 == 0, "BLK writes to an even address");
_Static_assert(FF_VOLUMES >= NV && FF_FS_EXFAT && !FF_FS_RPATH && FF_USE_MKFS, "os/dos/ffconf.h, not the SDK's (-Ios/dos first)");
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

static uint8_t xfer[4096] __attribute__((aligned(4)));

/* /ram made at its first use: video memory, then an empty FAT (4 KB clusters: FAT12, ~1000 files) labelled RAM */
static int32_t ram_ready(void)
{
	if (ram_vram != NO_VRAM) return 0;
	/* a whole 4 MB bank (a "surface" of 4 MB starts at a bank): a sector never runs past the window.
	 * fs's (a system task's): never freed */
	uint32_t a = mv_vram_alloc(RAM_BYTES, MV_VRAM_SURFACE);
	if (a == NO_VRAM) return MV_ENOMEM;
	ram_vram = a;
	vols[RAMV].sectors = RAM_BYTES / 512;
	static const MKFS_PARM p = { FM_FAT | FM_SFD, 1, 0, 512, 4096 };   /* FAT12, 4 KB clusters: ~20 % faster than 512 */
	FRESULT fr = f_mkfs("2:", &p, xfer, sizeof xfer);
	if (fr == FR_OK) fr = f_setlabel("2:RAM");
	if (fr != FR_OK) { mv_vram_free(a); ram_vram = NO_VRAM; vols[RAMV].sectors = 0; return fr_err(fr); }
	return 0;
}

static int bare_stat;                   /* do_stat asks: "/ram" itself needs no disk made */

/* a path of the caller -> a FatFs path ("0:/..."); 1: "/", the root of the names (the volumes);
 * MV_ENOENT: not on a volume fs knows */
#define PATH_MAX_ 512
static int32_t fat_path(const char *p, char *out)
{
	const char *q = p;
	while (*q == '/') q++;
	if (*p == '/' && !*q) return 1;
	int d = 0;
	size_t l = 0;
	for (; d < NV; d++) {
		l = strlen(vols[d].name);
		if (vol_known(d) && p[0] == '/' && !strncmp(p + 1, vols[d].name, l) && (!p[l + 1] || p[l + 1] == '/')) break;
	}
	if (d == NV) return MV_ENOENT;
	p += l + 1;
	while (*p == '/') p++;
	if (d == RAMV && (*p || !bare_stat)) { int32_t r = ram_ready(); if (r < 0) return r; }   /* a stat of /ram itself takes nothing */
	out[0] = (char)('0' + d); out[1] = ':'; out[2] = '/';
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

/* ---- О23: the state on SD2. A new system image replaces /disk whole, so what the user has set lives on the second card:
 * /disk/System/Settings (and all in it) and /disk/System/esp32.net are /sd2/malvina/Settings and esp32.net in it. Decided
 * once, at the system's start (FS_STATE), and kept: a card put in later changes nothing under running programs; taken out:
 * MV_ENOMEDIUM, never a second copy on /disk. No card, or a write-protected one: all stays on /disk. */
#define STATE_DIR "1:/malvina/Settings"
static int state_on;
static int state_path(const char *p, char *out)  /* p: plain, absolute; 1: it lives on SD2, out is where */
{
	static const char dir[] = "/disk/System/Settings", net[] = "/disk/System/esp32.net";
	size_t n = sizeof dir - 1;
	if (!state_on || strncmp(p, "/disk/", 6)) return 0;           /* a volume is named as it is, FAT names in any case */
	if (!strncasecmp(p, dir, n) && (!p[n] || p[n] == '/')) {
		strcpy(out, STATE_DIR);
		strcpy(out + sizeof STATE_DIR - 1, p + n);      /* shorter than p */
		return 1;
	}
	if (strcasecmp(p, net)) return 0;
	strcpy(out, STATE_DIR "/esp32.net");
	return 1;
}

/* ---- О23.4: the programs of SD2 over the image's. A file of these folders of /disk that is read (or asked about) is taken
 * from the same place in /sd2/malvina when it is there: an updated program starts, a new one is found, by the paths the
 * menus, the Dock and open.cfg know. Only files, only reading: a folder listed, a file written, renamed or deleted is the
 * one named. The card out: the image's own again. */
#define OVER_DIR "1:/malvina"
int32_t __mv_safe_mode(void);            /* dos.c */
static int safe_mode;                    /* О28: the image's own programs only (set with the state, FS_STATE) */
int32_t __mv_system(void);               /* dos.c */
static int sys_card;                     /* О31: SYS_A..: this system is the card's: its files of /disk/System, /disk/Programs from its own place */
static int over_try(char *path, const char *dir)
{
	static char up[PATH_MAX_];
	static FILINFO fi;
	if (strlen(path) + strlen(dir) >= sizeof up) return 0;
	strcpy(up, dir);
	strcat(up, path + 2);
	if (f_stat(up, &fi) != FR_OK || (fi.fattrib & AM_DIR)) return 0;
	strcpy(path, up);
	return 1;
}
static int over_path(char *path)        /* path_of's "0:/..."; 1: changed to the card's */
{
	static const char *const dirs[] = { "Programs/", "System/Games/", "System/Locale/", "System/Bin/" };
	if (path[0] != '0' || !two_disks || !vols[1].sectors || safe_mode) return 0;
	for (unsigned k = 0; k < sizeof dirs / sizeof dirs[0]; k++) {
		size_t n = strlen(dirs[k]);
		if (strncasecmp(path + 3, dirs[k], n) || !path[3 + n]) continue;
		if (over_try(path, OVER_DIR)) return 1;         /* a package's */
		break;
	}
	return sys_card && (!strncasecmp(path + 3, "System/", 7) || !strncasecmp(path + 3, "Programs/", 9)) && over_try(path, sys_card == 1 ? "1:/malvina/System/A" : "1:/malvina/System/B");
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
	return r ? r : state_path(norm, out) ? 0 : fat_path(norm, out);
}

/* ---- Б1.2 mv_dir_watch (correction 71): a port told when an entry of its folder changes. The folder is kept as
 * FatFs names it ("0:/A/b"; a volume's root "0:/"), compared without ASCII case (FatFs finds names so), and as a hash
 * for the files written (their folder's hash kept at open: told at close). At most one unread message a port: the
 * next one goes only when the last was taken (__mv_msg_queued); a change meanwhile is in the unread one's reread. */
#define NDIRW 16
int __mv_msg_queued(const void *port, const struct mv_msg *m);   /* os/kernel/obj.c */
static struct dirw {
	mv_port_t *port;                /* 0: free */
	uint32_t type;
	mv_tid_t task, proc;            /* the caller; its process's own changes not told */
	uint32_t hash;                  /* of path */
	uint8_t dirty, gone;            /* to tell; the folder itself went */
	struct mv_msg *last;            /* the last message sent (may be taken and freed: only compared) */
	char path[PATH_MAX_];
} dirw[NDIRW];
static int dirw_any;                    /* a watch dirty: dirw_send has work */
static int lc(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static uint32_t dir_hash(const char *p, size_t n)   /* FNV-1a, ASCII case folded */
{
	uint32_t h = 2166136261u;
	for (size_t i = 0; i < n; i++) { h ^= (uint8_t)lc((uint8_t)p[i]); h *= 16777619u; }
	return h;
}
static size_t parent_len(const char *p)  /* "0:/a/b" -> 4 ("0:/a"), "0:/a" -> 3 ("0:/") */
{
	const char *s = strrchr(p, '/');
	size_t n = (size_t)(s - p);
	return n < 3 ? 3 : n;
}
static uint32_t parent_hash(const char *p) { return dir_hash(p, parent_len(p)); }
static void dirw_prune(void)
{
	for (int k = 0; k < NDIRW; k++)
		if (dirw[k].port && (!__mv_alive(dirw[k].task) || !mv_port_signal(dirw[k].port))) dirw[k].port = 0;
}
static void dirw_mark(uint32_t h)       /* an entry of the folder with this hash changed (not by the watcher itself) */
{
	for (int k = 0; k < NDIRW; k++)
		if (dirw[k].port && dirw[k].hash == h && dirw[k].proc != cur_proc) { dirw[k].dirty = 1; dirw_any = 1; }
}
static void dirw_gone(const char *p)    /* the folder p went (removed, renamed): its watch and those inside it */
{
	size_t n = strlen(p);
	for (int k = 0; k < NDIRW; k++) {
		struct dirw *w = &dirw[k];
		if (!w->port || w->proc == cur_proc) continue;
		size_t i = 0;
		while (i < n && w->path[i] && lc((uint8_t)w->path[i]) == lc((uint8_t)p[i])) i++;
		if (i == n && (!w->path[n] || w->path[n] == '/')) { w->gone = 1; w->dirty = 1; dirw_any = 1; }
	}
}
static void dirw_send(void)             /* the dirty watches told: a message unless their last is still unread */
{
	if (!dirw_any) return;
	dirw_any = 0;
	for (int k = 0; k < NDIRW; k++) {
		struct dirw *w = &dirw[k];
		if (!w->port || !w->dirty) continue;
		mv_forbid();
		int unread = w->last && __mv_msg_queued(w->port, w->last);   /* a port gone: not queued, the send below drops it */
		if (unread && w->gone) ((struct mv_dir_msg *)w->last)->gone = 1;   /* not taken yet: still fs's to change */
		mv_permit();
		if (unread) { w->dirty = 0; continue; }
		struct mv_dir_msg *m = mv_alloc(sizeof *m, MV_MEM_CLEAR);
		if (!m) { dirw_any = 1; continue; }     /* no memory now: later */
		m->m.size = sizeof *m;
		m->m.type = w->type;
		m->gone = w->gone;
		mv_forbid();
		if (__mv_alive(w->task) && mv_port_signal(w->port) && mv_mem_give(m, w->task) == 0) { mv_msg_put(w->port, &m->m); w->last = &m->m; m = 0; }
		mv_permit();
		if (m) { mv_free(m); w->port = 0; continue; }
		w->dirty = 0; w->gone = 0;
	}
}
static int32_t do_dirwatch(const struct fs_req *q, mv_tid_t t, mv_tid_t proc)
{
	static char path[PATH_MAX_];
	static FILINFO fi;
	mv_port_t *p = (mv_port_t *)q->buf;
	dirw_prune();
	if (!mv_port_signal(p)) return MV_EINVAL;
	int at = -1, free_k = -1;
	for (int k = 0; k < NDIRW; k++) {
		if (dirw[k].port == p) at = k;
		if (!dirw[k].port && free_k < 0) free_k = k;
	}
	if (!q->path) { if (at >= 0) dirw[at].port = 0; return 0; }   /* stop */
	int32_t r = path_of(t, q->path, path);
	if (r < 0) return r;
	if (r == 1) return MV_EINVAL;           /* "/": the volumes (mv_volume_watch) */
	if (path[3]) {
		FRESULT fr = f_stat(path, &fi);
		if (fr != FR_OK) return fr_err(fr);
		if (!(fi.fattrib & AM_DIR)) return MV_ENOTDIR;
	}
	size_t n = strlen(path);
	while (n > 3 && path[n - 1] == '/') path[--n] = 0;
	if (at < 0) at = free_k;
	if (at < 0) return MV_EBUSY;
	struct dirw *w = &dirw[at];
	w->port = p; w->type = q->n; w->task = t; w->proc = proc;
	w->dirty = 0; w->gone = 0; w->last = 0;
	memcpy(w->path, path, n + 1);
	w->hash = dir_hash(path, n);
	return 0;
}

/* ---- open files: an object (a FatFs file or directory, fs's memory) and the descriptors naming it
 * (one per process and number; several may name one object - О3.5 inheritance - sharing its position) */
#define NOBJS 64
_Static_assert(FF_FS_LOCK >= NOBJS, "a FatFs lock for every open object");
#define NFDS 128
uint32_t __mv_con_of(mv_tid_t proc);   /* os/exec/fd.c: the descriptors of a process that are the console */
void __mv_con_set(mv_tid_t proc, uint32_t mask);
uint32_t __mv_loc_of(mv_tid_t proc);   /* os/exec/stream.c: the numbers of its pipes' ends (not fs's to give) */
void __mv_loc_claim(mv_tid_t proc, int32_t fd);
#define FD_MAX 32
enum { O_FILE = 1, O_DIR, O_ROOT };     /* a file, a directory of a volume, "/" (the volumes) */
static struct fobj {
	uint8_t refs;                   /* descriptors naming it; 0: free */
	uint8_t kind, attr;
	uint8_t rd, wr, append;         /* O_FILE: open for reading, for writing; MV_O_APPEND */
	uint8_t vol;                    /* O_FILE / O_DIR: its volume (pdrv) */
	uint8_t stale;                  /* its medium changed: f / d freed, every call MV_ESTALE but close */
	uint8_t wrote;                  /* Б1.2: written / truncated: its folder told at close */
	uint32_t dirh;                  /* Б1.2: its folder's hash (dir_hash) */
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
/* a descriptor's entry by its process's task slot and number (+ 1; 0: none): fd_of without a scan of fde.
 * It is not cleared: an entry closed or reused since has another proc / fd, which fd_of checks. */
static uint8_t fdix[K_TASKS][FD_MAX];
_Static_assert(NFDS < 256, "fdix holds an index + 1 in a byte");

static void put_obj(struct fobj *o)    /* one descriptor less; the last one closes it */
{
	if (--o->refs) return;
	if (o->kind == O_FILE && !o->stale) { f_close(o->f); mv_free(o->f); }
	if (o->kind == O_FILE && o->wrote) dirw_mark(o->dirh);   /* closed after a write: its folder's watchers */
	o->wrote = 0;
	if (o->kind == O_DIR && !o->stale) { f_closedir(o->d); mv_free(o->d); }
	o->f = 0;
	o->d = 0;
	o->kind = 0;
	o->stale = 0;
}
static void drop_fd(struct fdent *e)
{
	put_obj(e->o);
	e->o = 0;
	e->proc = 0;
}
static mv_err_t sync_all(void)           /* the first error, after all of them */
{
	mv_err_t e = 0;
	for (int i = 0; i < NOBJS; i++)
		if (obj[i].refs && obj[i].kind == O_FILE && obj[i].wr && !obj[i].stale) {
			mv_err_t r = fr_err(f_sync(obj[i].f));
			if (!e) e = r;
		}
	return e;
}
/* the changed volumes (media_pending): their open files stale, their sectors out of the cache, mounted
 * anew at the next use. Never inside a FatFs call. */
static void media_apply(void)
{
	uint32_t m = media_pending;
	media_pending = 0;
	for (int d = 0; d < NV; d++) {
		if (!(m >> d & 1)) continue;
		vols[d].changes++;
		cache_drop((uint32_t)d);
		for (int i = 0; i < NOBJS; i++) {
			struct fobj *o = &obj[i];
			if (!o->refs || o->stale || o->vol != d || (o->kind != O_FILE && o->kind != O_DIR)) continue;
			mv_free(o->f);          /* unflushed: its data was for the old medium */
			mv_free(o->d);
			o->f = 0;
			o->d = 0;
			o->stale = 1;
		}
		char dr[3] = { (char)('0' + d), ':', 0 };
		f_mount(&vols[d].fs, dr, 0);    /* forgets the old medium (its file locks too) without a write */
		watch_tell((uint32_t)d);
	}
}
static void media_due(void)             /* before a request: the service sector at most every MEDIA_POLL_US */
{
	if (!two_disks || mv_time_us() - media_at >= __mv_fs_media_poll_us) media_poll();   /* one disk: SECTORS, a register */
	if (media_pending) media_apply();
}
static uint32_t reaped_at = ~0u;
static void reap_files(void)            /* the descriptors and directories of dead processes: only after a task ended */
{
	uint32_t e = K_PUB->ended;      /* read first: a task that ends during the scan makes the next request look again */
	if (e == reaped_at) return;
	reaped_at = e;
	for (int i = 0; i < NFDS; i++)
		if (fde[i].proc && !__mv_alive(fde[i].proc)) drop_fd(&fde[i]);
	for (int i = 0; i < K_TASKS; i++)
		if (cwd[i].path && !__mv_alive(cwd[i].proc)) { mv_free(cwd[i].path); cwd[i].path = 0; cwd[i].proc = 0; }
}
static struct fdent *fd_of(mv_tid_t proc, int32_t fd)
{
	if (fd < 0 || fd >= FD_MAX || (proc & 0xFF) >= K_TASKS) return 0;
	int i = fdix[proc & 0xFF][fd];
	if (i && fde[i - 1].proc == proc && fde[i - 1].fd == fd) return &fde[i - 1];
	return 0;
}

static void stat_fill(struct mv_stat *st, uint32_t mode, uint64_t bytes, int64_t mtime, uint8_t attr, uint32_t vol)
{
	memset(st, 0, sizeof *st);
	st->size = sizeof *st;
	st->mode = mode;
	st->bytes = bytes;
	st->mtime = mtime;
	st->volume = vol;                /* the id of mv_volumes: pdrv + 1; "/": 0 */
	st->attr = attr & (AM_RDO | AM_HID | AM_SYS | AM_ARC);
}
static uint32_t mode_of(uint8_t attr) { return attr & AM_DIR ? MV_S_IFDIR | 0755 : MV_S_IFREG | (attr & AM_RDO ? 0444 : 0644); }

static int32_t st_out(const struct fs_req *q, mv_tid_t t, struct mv_stat *st);

/* a new object for the lowest free descriptor of the process (MV_EMFILE / MV_ENFILE); it counts once
 * new_fd() has named it */
static int32_t new_obj(mv_tid_t proc, struct fobj **out)
{
	int fd = 0;
	uint32_t c = __mv_con_of(proc) | __mv_loc_of(proc);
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
		if (!fde[i].proc) {
			fde[i].proc = proc; fde[i].fd = fd; fde[i].o = o; o->refs++;
			fdix[proc & 0xFF][fd] = (uint8_t)(i + 1);
			return 1;
		}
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
	if (acc == MV_O_RDONLY && !(q->flags & (MV_O_CREAT | MV_O_TRUNC))) over_path(path);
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
	int existed = fr == FR_OK;
	FIL *f = mv_alloc(sizeof *f, 0);
	if (!f) return MV_ENOMEM;
	fr = f_open(f, path, mode);
	if (fr == FR_OK && (q->flags & MV_O_TRUNC) && !(mode & FA_CREATE_ALWAYS) && acc != MV_O_RDONLY) fr = f_truncate(f);
	if (fr != FR_OK) { mv_free(f); return fr_err(fr); }
	o->dirh = parent_hash(path);
	o->wrote = !existed || ((q->flags & MV_O_TRUNC) && acc != MV_O_RDONLY);   /* its folder told at close */
	if (!existed) dirw_mark(o->dirh);       /* a new entry: its folder's watchers now */
	if (f_stat(path, &fi) != FR_OK) fi.fdate = fi.ftime = fi.fattrib = 0;
	o->kind = O_FILE;
	o->vol = (uint8_t)(path[0] - '0');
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
	o->vol = (uint8_t)(r == 1 ? 0 : path[0] - '0');
	o->d = d;
	o->next = 0;
	new_fd(proc, fd, o);
	return fd;
}

/* the volumes listed in "/" */
static int vol_present(uint32_t d) { return !(disk_status((BYTE)d) & STA_NODISK); }

static int32_t do_readdir(const struct fs_req *q, mv_tid_t t, struct fobj *o)
{
	if (q->n < 8 || !in_ram(q->buf, q->n)) return MV_EINVAL;
	static struct mv_dirent e;
	memset(&e, 0, sizeof e);
	if (o->kind == O_ROOT) {
		while (o->next < NV && !vol_present(o->next)) o->next++;   /* only the present ones */
		if (o->next >= NV) return MV_ENOENT;
		e.mode = MV_S_IFDIR | 0755;
		e.attr = AM_DIR;
		strcpy(e.name, vols[o->next++].name);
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
	if (q->n) o->wrote = 1;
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
	o->wrote = 1;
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
 * short alias. 1 / 0; MV_E*: cannot tell (a directory open takes one of FatFs's locks: all taken) */
static int32_t in_subtree(const char *dir, const char *to)
{
	static DIR a, b;
	static char pre[PATH_MAX_];
	FRESULT fr = f_opendir(&a, dir);
	if (fr != FR_OK) return fr_err(fr);
	DWORD cl = a.obj.sclust;
	f_closedir(&a);
	size_t n = strlen(to);
	for (size_t i = 3; i <= n; i++) {       /* "0:/a", "0:/a/b" ... up to the new place's parent */
		if (to[i] != '/') continue;
		memcpy(pre, to, i);
		pre[i] = 0;
		fr = f_opendir(&b, pre);
		if (fr == FR_NO_PATH || fr == FR_NO_FILE) return 0;   /* not there: rename says so */
		if (fr != FR_OK) return fr_err(fr);
		DWORD c = b.obj.sclust;
		f_closedir(&b);
		if (c == cl) return 1;
	}
	return 0;
}

/* the calls on names: one path (two for rename) */
static int32_t names(const struct fs_req *q, mv_tid_t t, char *path, char *path2, int *dir);
static int32_t do_names(const struct fs_req *q, mv_tid_t t)   /* Б1.2: done: the folders' watchers told */
{
	static char p1[PATH_MAX_], p2[PATH_MAX_];
	int dir = 0;
	p1[0] = p2[0] = 0;
	int32_t r = names(q, t, p1, p2, &dir);
	if (r < 0 || !p1[0]) return r;
	dirw_mark(parent_hash(p1));
	if (p2[0]) dirw_mark(parent_hash(p2));
	if (dir && (q->m.type == FS_RMDIR || q->m.type == FS_RENAME)) dirw_gone(p1);
	return r;
}
static int32_t names(const struct fs_req *q, mv_tid_t t, char *path, char *path2, int *dir)
{
	static FILINFO fi;
	int32_t r = path_of(t, q->path, path);
	if (r < 0) return r;
	if (r == 1 || !path[3]) return q->m.type == FS_MKDIR ? MV_EEXIST : MV_EBUSY;   /* "/", the root of a volume */
	FRESULT fr = f_stat(path, &fi);
	*dir = fr == FR_OK && (fi.fattrib & AM_DIR);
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
		if (path[0] != path2[0]) return MV_EXDEV;   /* FatFs would take the new name on the old one's volume */
		if (fi.fattrib & AM_DIR) {
			int32_t in = in_subtree(path, path2);
			if (in) return in < 0 ? in : MV_EINVAL;   /* a directory into itself */
		}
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
	bare_stat = 1;
	int32_t r = path_of(t, q->path, path);
	bare_stat = 0;
	if (r < 0) return r;
	struct mv_stat st;
	if (r == 1) stat_fill(&st, MV_S_IFDIR | 0755, 0, 0, AM_DIR, 0);   /* "/" */
	else if (!path[3]) {                    /* a volume itself: its medium there? */
		if (disk_status((BYTE)(path[0] - '0')) & STA_NODISK) return MV_ENOMEDIUM;
		stat_fill(&st, MV_S_IFDIR | 0755, 0, 0, AM_DIR, (uint32_t)(path[0] - '0' + 1));
	}
	else {
		FILINFO fi;
		over_path(path);
		FRESULT fr = f_stat(path, &fi);
		if (fr != FR_OK) return fr_err(fr);
		stat_fill(&st, mode_of(fi.fattrib), fi.fsize, fat_time(fi.fdate, fi.ftime), fi.fattrib, (uint32_t)(path[0] - '0' + 1));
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

/* FS_DUP: mv_dup (pos -1: the lowest free number) / mv_dup2 (pos: that number, closed first). A file's copy
 * names the same object: one position, one open file (POSIX); a console's copy is a bit of exec's mask. */
static int32_t do_dup(const struct fs_req *q, mv_tid_t proc)
{
	int32_t fd = q->fd, to = (int32_t)q->pos;
	if (fd < 0 || fd >= FD_MAX) return MV_EBADF;
	uint32_t con = __mv_con_of(proc);
	int console = con >> fd & 1;
	struct fdent *e = console ? 0 : fd_of(proc, fd);
	if (!console && !e) return MV_EBADF;
	if (q->pos == -1) {
		uint32_t skip = con | __mv_loc_of(proc);
		for (to = 0; to < FD_MAX && ((skip >> to & 1) || fd_of(proc, to)); to++) ;
		if (to == FD_MAX) return MV_EMFILE;
		if (!console && !new_fd(proc, to, e->o)) return MV_ENFILE;
	} else {
		if (to < 0 || to >= FD_MAX || q->pos != to) return MV_EBADF;
		if (to == fd) return to;
		struct fdent *old = fd_of(proc, to);
		if (old) drop_fd(old);  /* its entry is free now: new_fd finds one */
		con &= ~(1u << to);
		if (!console) new_fd(proc, to, e->o);
	}
	if (console) con |= 1u << to;
	if (con != __mv_con_of(proc)) __mv_con_set(proc, con);
	return to;
}

/* FS_RESERVE: the lowest number free of files, directories, the console and pipes, claimed for a pipe's end
 * (in fs: no other request picks a number meanwhile) */
static int32_t do_reserve(mv_tid_t proc)
{
	uint32_t skip = __mv_con_of(proc) | __mv_loc_of(proc);
	int32_t fd = 0;
	while (fd < FD_MAX && ((skip >> fd & 1) || fd_of(proc, fd))) fd++;
	if (fd == FD_MAX) return MV_EMFILE;
	mv_forbid();
	__mv_loc_claim(proc, fd);
	mv_permit();
	return fd;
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

/* FS_STATE. The first start with this card: the settings of /disk are copied into Settings.new, which then gets its
 * name: a cut before that leaves nothing that counts, the next start begins again */
static FRESULT state_copy(const char *from, const char *to)
{
	struct two { FIL a, b; } *f = mv_alloc(sizeof *f, 0);
	UINT n = 0, w;
	if (!f) return FR_NOT_ENOUGH_CORE;
	FRESULT r = f_open(&f->a, from, FA_READ), c;
	if (r == FR_OK) {
		if ((r = f_open(&f->b, to, FA_WRITE | FA_CREATE_ALWAYS)) == FR_OK) {
			do {
				if ((r = f_read(&f->a, xfer, sizeof xfer, &n)) != FR_OK || !n) break;
				if ((r = f_write(&f->b, xfer, n, &w)) == FR_OK && w != n) r = FR_DENIED;   /* the card is full */
			} while (r == FR_OK);
			c = f_close(&f->b);
			if (r == FR_OK) r = c;
		}
		f_close(&f->a);
	}
	mv_free(f);
	return r;
}
static FRESULT state_make(void)
{
	static const char nw[] = STATE_DIR ".new", old[] = "0:/System/Settings";
	static DIR d;
	static FILINFO e;
	static char a[sizeof old + FF_MAX_LFN + 2], b[sizeof nw + FF_MAX_LFN + 2];
	FRESULT r = f_mkdir("1:/malvina");
	if (r != FR_OK && r != FR_EXIST) return r;
	r = f_mkdir(nw);                        /* there already: of a start that was cut, its files are written again */
	if (r != FR_OK && r != FR_EXIST) return r;
	r = f_opendir(&d, old);
	if (r == FR_OK) {
		while ((r = f_readdir(&d, &e)) == FR_OK && e.fname[0]) {
			if (e.fattrib & AM_DIR) continue;
			strcpy(a, old); strcat(a, "/"); strcat(a, e.fname);
			strcpy(b, nw); strcat(b, "/"); strcat(b, e.fname);
			if ((r = state_copy(a, b)) != FR_OK) break;
		}
		f_closedir(&d);
	} else if (r == FR_NO_PATH || r == FR_NO_FILE) r = FR_OK;
	if (r != FR_OK) return r;
	strcpy(b, nw); strcat(b, "/esp32.net");
	r = state_copy("0:/System/esp32.net", b);
	if (r != FR_OK && r != FR_NO_FILE && r != FR_NO_PATH) return r;
	/* О28: the settings were put back to the image's (apps/power: Settings renamed to Settings.old): the language with the
	 * time zone, the network and the games' player go on */
	static const char *const keep[] = { "/locale.cfg", "/esp32.net", "/games.cfg" };
	for (unsigned k = 0; k < sizeof keep / sizeof keep[0]; k++) {
		strcpy(a, STATE_DIR ".old"); strcat(a, keep[k]);
		strcpy(b, nw); strcat(b, keep[k]);
		r = state_copy(a, b);
		if (r != FR_OK && r != FR_NO_FILE && r != FR_NO_PATH) return r;
	}
	return f_rename(nw, STATE_DIR);
}
static int32_t do_state(void)
{
	static FILINFO fi;
	safe_mode = __mv_safe_mode();
	sys_card = safe_mode ? 0 : __mv_system();
	if (state_on) return 1;
	if (!two_disks || !vols[1].sectors || vols[1].wp) return 0;
	FRESULT r = f_stat(STATE_DIR, &fi);
	if (r == FR_OK && !(fi.fattrib & AM_DIR)) return MV_ENOTDIR;
	if (r == FR_NO_FILE || r == FR_NO_PATH) r = state_make();
	if (r != FR_OK) return fr_err(r);       /* not FAT, full, broken: as without a card */
	f_mkdir("1:/malvina/Documents");        /* there already: as it is */
	f_mkdir(OVER_DIR "/Programs");
	f_mkdir(OVER_DIR "/Packages");          /* О24: pkg.h; wm watches it */
	state_on = 1;
	return 1;
}

/* FS_VOLUMES: the ids of the volumes fs knows (present or not), up to n of them; their number */
static int32_t do_volumes(const struct fs_req *q, mv_tid_t t)
{
	uint32_t ids[NV], n = 0;
	for (uint32_t d = 0; d < NV; d++) if (vol_known(d)) ids[n++] = d + 1;
	uint32_t k = q->n < n ? q->n : n;
	if (k && (!in_ram(q->buf, k * 4) || !to_caller(t, q->buf, ids, k * 4))) return MV_EFAULT;
	return (int32_t)n;
}

/* FS_VOLINFO: the volume as it is now (the service sector read first) */
static int32_t do_volinfo(const struct fs_req *q, mv_tid_t t)
{
	uint32_t d = (uint32_t)q->fd - 1;
	if (q->n < 8 || !in_ram(q->buf, q->n)) return MV_EINVAL;
	if (!vol_known(d)) return MV_ENOENT;
	if (d != RAMV) media_poll();
	if (media_pending) media_apply();
	static struct mv_volume v;
	memset(&v, 0, sizeof v);
	v.id = d + 1;
	v.flags = (d != RAMV ? MV_VOL_REMOVABLE : 0) | (vols[d].wp ? MV_VOL_READONLY : 0) | (d == 0 ? MV_VOL_SYSTEM : 0);
	v.changes = vols[d].changes;
	v.mount[0] = '/';
	strcpy(v.mount + 1, vols[d].name);
	if (d == RAMV && ram_vram == NO_VRAM) {   /* not made yet: what it will be, nothing taken for asking */
		v.flags |= MV_VOL_PRESENT;
		v.total_bytes = v.free_bytes = RAM_BYTES;
		strcpy(v.label, "RAM");
	} else if (vols[d].sectors) {
		v.flags |= MV_VOL_PRESENT;
		char dr[3] = { (char)('0' + d), ':', 0 };
		DWORD nfree;
		FATFS *fs;
		if (f_getfree(dr, &nfree, &fs) == FR_OK) {      /* not FAT: present, no file system */
			uint64_t cl = (uint64_t)fs->csize * 512;
			v.total_bytes = (fs->n_fatent - 2) * cl;
			v.free_bytes = nfree * cl;
			strcpy(v.fs, fs->fs_type == FS_FAT12 ? "FAT12" : fs->fs_type == FS_FAT16 ? "FAT16" : fs->fs_type == FS_FAT32 ? "FAT32" : "exFAT");
			static char lb[40];
			if (f_getlabel(dr, lb, 0) == FR_OK) {
				size_t l = strlen(lb);
				if (l > sizeof v.label - 1) {       /* cut on a whole UTF-8 character */
					l = sizeof v.label - 1;
					while (l && ((uint8_t)lb[l] & 0xC0) == 0x80) l--;
				}
				memcpy(v.label, lb, l);
			}
		}
	}
	uint32_t n = q->n < sizeof v ? q->n : sizeof v;
	v.size = n;
	return to_caller(t, q->buf, &v, n) ? 0 : MV_ESRCH;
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
	mv_forbid();
	K_PUB->blk_task = mv_task_self();       /* BLK's interrupt signals fs from here on */
	K_PUB->blk_mask = blk_mask;
	mv_permit();
	media_start();
	f_mount(&vols[0].fs, "0:", 0);          /* mounted at the first use */
	f_mount(&vols[1].fs, "1:", 0);
	f_mount(&vols[2].fs, "2:", 0);
	mv_forbid();
	__mv_fs_port = port;
	mv_permit();
	uint32_t pm = mv_port_signal(port);
	while (!quit) {
		if (!mv_wait(pm, FS_IDLE_US)) {         /* no request for a while: what FatFs holds goes to the disk */
			media_due();
			sync_all();
			if (media_pending) media_apply();
			dirw_send();                    /* Б1.2: one left for memory, a dead process's files closed */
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
			media_due();
			cur_proc = 0;                   /* a dead process's files: told to all */
			reap_files();
			if (q.m.type == FS_STAT || q.m.type == FS_OPENDIR || q.m.type == FS_OPEN || (q.m.type >= FS_UNLINK && q.m.type <= FS_CHATTR))
				sync_all();             /* a name sees what the open files have written (size, time) */
			if (media_pending) media_apply();
			int32_t res;
			struct fobj *o = 0;
			struct fdent *e = 0;
			int named = q.m.type == FS_OPEN || q.m.type == FS_STAT || q.m.type == FS_OPENDIR || q.m.type == FS_QUIT ||
			            (q.m.type >= FS_UNLINK && q.m.type <= FS_CHATTR) || q.m.type >= FS_CHDIR;
			cur_proc = proc;
			for (int pass = 0;; pass++) {
				o = 0;
				e = 0;
				int wr_op = q.m.type == FS_WRITE || q.m.type == FS_TRUNCATE;
				int dir_op = q.m.type == FS_READDIR || q.m.type == FS_REWINDDIR;
				if (!named && !(e = fd_of(proc, q.fd))) res = MV_EBADF;
				else if ((o = e ? e->o : 0), o && o->stale && q.m.type != FS_CLOSE) res = MV_ESTALE;
				else if ((o = e ? e->o : 0), o && dir_op && o->kind == O_FILE) res = MV_ENOTDIR;
				else if (o && (q.m.type == FS_READ || q.m.type == FS_SEEK || wr_op || q.m.type == FS_FSYNC) && o->kind != O_FILE) res = MV_EISDIR;
				else if (o && ((wr_op && !o->wr) || (q.m.type == FS_READ && !o->rd))) res = MV_EBADF;   /* not open for it */
				else switch (q.m.type) {
				case FS_OPEN: res = do_open(&q, t, proc); break;
				case FS_CHDIR: res = do_chdir(&q, t, proc); break;
				case FS_GETCWD: res = str_out(&q, t, cwd_get(proc)); break;
				case FS_INHERIT: res = do_inherit(&q, t, proc); break;
				case FS_DUP: res = do_dup(&q, proc); break;
				case FS_RESERVE: res = do_reserve(proc); break;
				case FS_WATCH: res = do_watch(&q, t); break;
				case FS_DIRWATCH: res = do_dirwatch(&q, t, proc); break;
				case FS_STATE: res = do_state(); break;
				case FS_VOLUMES: res = do_volumes(&q, t); break;
				case FS_VOLINFO: res = do_volinfo(&q, t); break;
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
					if (o->kind == O_FILE) stat_fill(&st, mode_of(o->attr), f_size(o->f), o->mtime, o->attr, o->vol + 1u);
					else stat_fill(&st, MV_S_IFDIR | 0755, 0, 0, AM_DIR, o->kind == O_DIR ? o->vol + 1u : 0);
					res = st_out(&q, t, &st);
					break;
				}
				case FS_QUIT:                   /* the tests: the kernel halts when nothing can run; mv_boot (n = 1): the files of all written first */
					if (q.n && (res = sync_all()) < 0 && q.n != 2) break;
					if (q.n == 3) {                 /* О28: only tried: mv_shutdown, before its screen */
						for (int i = 0; i < NOBJS && !res; i++)         /* its card was taken out: what was written is lost */
							if (obj[i].refs && obj[i].kind == O_FILE && obj[i].wr && obj[i].stale) res = MV_ESTALE;
						break;
					}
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
				if (!media_pending) break;
				media_apply();          /* the medium changed under this call */
				if (o && o->stale && q.m.type != FS_CLOSE) { res = MV_ESTALE; break; }
				if (!named || pass) break;   /* a call on names met the old medium: once more, on the new one */
			}
			answer(r, t, res, &q);
			dirw_send();                    /* Б1.2: the folders changed by it */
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
