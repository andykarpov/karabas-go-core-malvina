/* Malvina OS dos (О3): the requests the dos slots send to the fs task (os/dos/fs.c).
 *
 * A request lives on the caller's stack. The caller puts it into the fs port and waits for MV_SIG_DOS
 * until done is set; it never leaves before (fs may still write into its buffers). fs reads the request
 * and copies the caller's data only inside mv_forbid and only while the caller is alive: a caller that
 * dies (its process crashed, killed) takes its memory with it, and fs then drops the request. */
#ifndef OS_DOS_FS_H
#define OS_DOS_FS_H
#include "exec.h"
#include "dos.h"

#define MV_SIG_DOS (1u << 5)            /* a dos request is done (spec correction 37) */

enum {
	FS_OPEN = 1, FS_CLOSE, FS_READ, FS_STAT, FS_FSTAT, FS_SEEK,
	FS_OPENDIR, FS_READDIR, FS_REWINDDIR,
	FS_WRITE, FS_TRUNCATE, FS_FSYNC, FS_UNLINK, FS_RENAME, FS_MKDIR, FS_RMDIR, FS_UTIME, FS_CHATTR,
	FS_QUIT,                        /* fs ends: the tests (the kernel halts when nothing can run), mv_boot (n = 1: what is open synced first, an error: fs goes on) */
	FS_CHDIR, FS_GETCWD, FS_INHERIT, /* О3.5; from FS_CHDIR on: no descriptor */
	FS_VOLUMES, FS_VOLINFO,         /* О3.6 */
	FS_DUP,                         /* О3: mv_dup / mv_dup2 (fd -> pos, -1: the lowest free number) */
	FS_RESERVE,                     /* О5.1: the lowest free number, claimed for a pipe's end (os/exec/stream.c) */
	FS_WATCH,                       /* О6.2: mv_volume_watch (buf: the port, n: the type) */
	FS_STATE,                       /* О23: the settings live on SD2 from now on (the system's start) */
	FS_DIRWATCH,                    /* Б1.2 (correction 71): mv_dir_watch (buf: the port, n: the type, path: the folder or NULL) */
};

struct fs_req {
	struct mv_msg m;                /* type = FS_* */
	volatile int32_t done;          /* fs sets it last, then signals */
	int32_t result;                 /* >= 0 or MV_E* */
	const char *path;               /* the calls on names (relative: to the process's directory); FS_INHERIT: the directory */
	const char *path2;              /* FS_RENAME: the new name */
	void *buf;                      /* FS_READ: where to; FS_STAT / FS_FSTAT: struct mv_stat; FS_READDIR: struct mv_dirent;
	                                 * FS_GETCWD / FS_CHDIR: the path; FS_INHERIT: int32_t[3]; FS_VOLUMES: uint32_t ids[n];
	                                 * FS_VOLINFO: struct mv_volume */
	uint32_t n;                     /* FS_READ: bytes; FS_VOLUMES: ids; else the caller's size of the structure */
	int32_t fd;                     /* FS_VOLINFO: the volume id */
	uint32_t flags;                 /* FS_OPEN: MV_O_*; FS_SEEK: whence; FS_CHATTR: the bits to set; FS_CHDIR: 1 set, 0 only check */
	uint32_t clear;                 /* FS_CHATTR: the bits to clear */
	int64_t pos;                    /* FS_SEEK: in: the offset, out: the new position; FS_TRUNCATE: bytes; FS_UTIME: mtime;
	                                 * FS_DUP: the new number, -1: the lowest free one */
};

int32_t __mv_fs_call(struct fs_req *r, uint32_t type);   /* dos.c: send, wait, the result */
int32_t __mv_fs_start(void);                              /* the OS's start: the fs task; 0 or MV_E* */
int32_t __mv_state_start(void);                           /* О23: before anyone reads a setting; 1: on SD2, 0: no card (on /disk), MV_E*: on /disk */
extern mv_port_t *__mv_fs_port;

#endif
