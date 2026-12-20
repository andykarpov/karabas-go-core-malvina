/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: types of the dos library (files, volumes, processes, pipes, terminals). О0 specification.
 * Paths are Unix-like: /disk (the image on SD1, the system in /disk/System), /sd2 (the second card),
 * /ram (a RAM disk in video memory); names UTF-8, up to 255 bytes; '/' separates, case is kept but not
 * significant (FAT). The POSIX functions of libc (open, read, stat, opendir ...) are built on these. */
#ifndef OS_DOS_TYPES_H
#define OS_DOS_TYPES_H
#include "os/exec_types.h"

/* open flags: the values of picolibc's fcntl.h */
#define MV_O_RDONLY   0x0000
#define MV_O_WRONLY   0x0001
#define MV_O_RDWR     0x0002
#define MV_O_APPEND   0x0400
#define MV_O_CREAT    0x0040
#define MV_O_TRUNC    0x0200
#define MV_O_EXCL     0x0800
#define MV_O_NONBLOCK 0x4000            /* pipes, terminals: a read with nothing ready gives MV_EAGAIN */
#define MV_O_CLOEXEC  0x40000           /* not inherited by mv_exec (picolibc _FNOINHERIT) */

/* mv_fcntl (correction 55): picolibc's numbers */
#define MV_F_GETFD    1
#define MV_F_SETFD    2
#define MV_F_GETFL    3
#define MV_F_SETFL    4                 /* MV_O_NONBLOCK only */
#define MV_FD_CLOEXEC 1

#define MV_SEEK_SET 0
#define MV_SEEK_CUR 1
#define MV_SEEK_END 2

#define MV_S_IFMT  0xF000
#define MV_S_IFDIR 0x4000
#define MV_S_IFREG 0x8000
#define MV_S_IFIFO 0x1000
#define MV_S_IFCHR 0x2000               /* a terminal, a device */
#define MV_S_IFSOCK 0xC000              /* a socket (Н1.2) */

struct mv_stat {
	uint32_t size;                  /* of this structure */
	uint32_t mode;                  /* MV_S_IF* | permission bits (0644 / 0444 read-only / 0755 dirs) */
	uint64_t bytes;                 /* file size */
	int64_t mtime;                  /* seconds since 1970 UTC */
	uint32_t volume;                /* the volume id (mv_volumes) */
	uint32_t attr;                  /* FAT attributes: 1 read-only, 2 hidden, 4 system, 32 archive */
};

struct mv_dirent {
	uint32_t size;
	uint32_t mode;                  /* as in mv_stat */
	uint64_t bytes;
	int64_t mtime;
	uint32_t attr;
	char name[256];                 /* UTF-8 */
};

#define MV_VOL_REMOVABLE 0x0001
#define MV_VOL_READONLY  0x0002
#define MV_VOL_PRESENT   0x0004         /* a medium is in */
#define MV_VOL_SYSTEM    0x0008         /* the volume the OS booted from */

struct mv_volume {
	uint32_t size;
	uint32_t id;
	uint32_t flags;                 /* MV_VOL_* */
	uint32_t changes;               /* + 1 at every change of the medium */
	uint64_t total_bytes, free_bytes;   /* free: may be slow the first time on FAT32 (counts clusters) */
	char mount[16];                 /* "/disk" */
	char label[16];
	char fs[8];                     /* "FAT16", "FAT32", "exFAT", "RAM" */
};
/* mv_volume_watch's message (OS-API 61): the receiver frees it (mv_free); no reply */
struct mv_volume_msg {                  /* fixed (a message: its size in m.size) */
	struct mv_msg m;                /* type: the one given to mv_volume_watch */
	uint32_t volume;                /* the volume id whose medium changed (inserted, taken out, another) */
};
/* mv_dir_watch's message (OS-API 71): the receiver frees it (mv_free); no reply; at most one unread per port */
struct mv_dir_msg {                     /* fixed (a message: its size in m.size) */
	struct mv_msg m;                /* type: the one given to mv_dir_watch */
	uint32_t gone;                  /* 1: the folder itself removed or renamed (the watch goes on, on its old name) */
};

/* a program to run: the new process gets argv, env, its directory and the descriptors 0-2 */
struct mv_exec {
	uint32_t size;
	const char *path;               /* the .mvx (MVX2); a name without '/' is looked up in PATH */
	const char *const *argv;        /* argv[0] = the name; NULL-terminated */
	const char *const *envp;        /* NULL: a copy of the caller's */
	const char *cwd;                /* NULL: the caller's */
	int32_t fd[3];                  /* stdin, stdout, stderr of the child: descriptors of the caller (-1: the same numbers) */
	uint32_t flags;                 /* MV_EXEC_* */
	int8_t priority;
	uint8_t reserved[3];
};
#define MV_EXEC_DETACH  0x0001          /* no MV_SIG_CHILD, not waited for (the desktop starting a program) */

/* terminal modes (a small termios) */
#define MV_TTY_ECHO    0x0001
#define MV_TTY_CANON   0x0002           /* line editing, read returns whole lines */
#define MV_TTY_SIGNALS 0x0004           /* Ctrl+C -> MV_SIG_BREAK to the foreground process */
#define MV_TTY_CRLF    0x0008           /* output \n -> \r\n */

struct mv_tty {
	uint32_t size;
	uint32_t mode;                  /* MV_TTY_* */
	uint16_t cols, rows;
	uint32_t fg_process;            /* the process that gets the keys and MV_SIG_BREAK */
};

/* mv_poll */
#define MV_POLL_IN  0x0001
#define MV_POLL_OUT 0x0004
#define MV_POLL_HUP 0x0010
struct mv_pollfd {                      /* fixed */
	int32_t fd;
	uint16_t events, revents;
};

/* О28 (OS-API 96) mv_shutdown */
#define MV_DOWN_OFF     0               /* the screen "the power can be switched off"; a key starts the system again */
#define MV_DOWN_RESTART 1
#define MV_DOWN_SAFE    2               /* restarted in safe mode (MV_BOOT_SAFE) */
#define MV_DOWN_FORCE   0x100           /* with one of them: also when the open files could not be written */
#endif
