/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: types shared by all OS libraries (О0 specification, docs/OS-PLAN.md).
 *
 * ABI rules (docs/OS-PLAN.md 3.3, checked by tools/apicheck.py and tools/mklib.py):
 *  - every structure that crosses the OS boundary uses fixed-width types only: no int / long / short,
 *    no enum, no bool, no bitfields (gcc and vbcc agree on these; the rest may drift);
 *  - an extensible structure starts with  uint32_t size;  = sizeof as the caller knows it. The OS reads
 *    only that many bytes and fills only that many: old programs keep working when a field is added at
 *    the end. Structures that will never grow say  / * fixed * /  on their first line;
 *  - no structure by value in arguments or results; callbacks return integers only;
 *  - results: >= 0 success (a value or 0), < 0 an error, MV_E* below (= minus the errno of picolibc);
 *  - strings are UTF-8, zero-terminated; sizes in bytes unless the name says otherwise;
 *  - time: microseconds since boot (uint64_t), wall clock: seconds since 1970-01-01 UTC (int64_t). */
#ifndef OS_TYPES_H
#define OS_TYPES_H
#include <stdint.h>
#include <stddef.h>

typedef int32_t mv_err_t;               /* >= 0 ok, < 0 MV_E* */

#define MV_OK         0
#define MV_EPERM     -1                 /* not allowed (not the owner, a system object) */
#define MV_ENOENT    -2                 /* no such file / name */
#define MV_ESRCH     -3                 /* no such task / process (it has ended) */
#define MV_EINTR     -4                 /* a wait ended by a signal or a break */
#define MV_EIO       -5                 /* device error */
#define MV_ENOEXEC   -8                 /* not an MVX2 file of this OS, or a damaged one (О2) */
#define MV_EBADF     -9                 /* not an open descriptor / handle */
#define MV_ENOMEM   -12                 /* no memory */
#define MV_EACCES   -13                 /* read-only, protected */
#define MV_EFAULT   -14                 /* a bad pointer (best effort: no MMU) */
#define MV_EBUSY    -16                 /* in use (a layer, a sprite, a volume) */
#define MV_EEXIST   -17                 /* already exists */
#define MV_EXDEV    -18                 /* a rename across volumes (О3.6) */
#define MV_ENOTDIR  -20
#define MV_EISDIR   -21
#define MV_EINVAL   -22                 /* a bad argument */
#define MV_ENFILE   -23                 /* the system table is full */
#define MV_ENOTTY   -25                 /* not a terminal (correction 55) */
#define MV_EMFILE   -24                 /* too many open descriptors in this process */
#define MV_ENOSPC   -28                 /* no space on the volume */
#define MV_ESPIPE   -29                 /* no position: a pipe, a terminal (correction 55) */
#define MV_EPIPE    -32                 /* the other end of a pipe is closed */
#define MV_ERANGE   -34                 /* a value / buffer too small */
#define MV_ELIBBAD  -84                 /* a library it needs: none, too old (few slots), or an empty slot (О2) */
#define MV_ENOSYS   -88                 /* not in this version of the OS */
#define MV_ENOTEMPTY -90
#define MV_ETIMEDOUT -116               /* a wait with a timeout ended without the event */
#define MV_EAGAIN   -11                 /* nothing ready (MV_O_NONBLOCK) */
#define MV_ENOMEDIUM -135               /* no card / no image */
#define MV_ESTALE   -133                /* the medium was changed under an open file / directory */
/* Н1.2: the network (lib net) */
#define MV_ENODEV   -19                 /* no such module on this board (ESP32 on a board without it) */
#define MV_EMSGSIZE -122                /* a datagram too long */
#define MV_ECONNRESET -104              /* the link broke (the module closed it, a send failed) */
#define MV_ECONNREFUSED -111            /* the peer refused (the module: ERROR on CIPSTART) */
#define MV_EHOSTUNREACH -118            /* the name / address cannot be reached (DNS Fail) */
#define MV_ENETDOWN -115                /* no network: the module is not joined, or none answers */
#define MV_EINPROGRESS -119             /* a connect goes on (MV_O_NONBLOCK): mv_poll MV_POLL_OUT, then mv_net_error */
#define MV_EALREADY -120                /* a connect goes on already */
#define MV_EISCONN  -127                /* connected already */
/* Н1.3: TLS (lib tls) */
#define MV_EPROTO   -71                 /* TLS failed: mv_tls_info says why */
#define MV_ENOTCONN -128                /* not connected */
#define MV_ENOTSOCK -108                /* not a socket */

#define MV_FOREVER   0xFFFFFFFFu        /* a timeout that never ends */

typedef struct mv_rect {                /* fixed */
	int16_t x, y;
	int16_t w, h;
} mv_rect_t;

typedef uint32_t mv_color_t;            /* 0xAARRGGBB; AA = 255 opaque */
#define MV_RGB(r, g, b)     (0xFF000000u | (uint32_t)(r) << 16 | (uint32_t)(g) << 8 | (uint32_t)(b))
#define MV_ARGB(a, r, g, b) ((uint32_t)(a) << 24 | (uint32_t)(r) << 16 | (uint32_t)(g) << 8 | (uint32_t)(b))

/* Tasks and processes are named by ids (> 0, like a POSIX pid): an id of a task that has ended gives
 * MV_ESRCH, never a crash. A process id is the id of its first task. 0 = "the system" where it fits.
 * An id = slot in the task table (low 8 bits) + a generation (the bits above, 1..0x7FFFFF): a freed
 * slot comes back with the next generation, so an old id names no new task until the generation wraps
 * (8 million starts of that slot). The lookup is a table index + compare: no lock, so mv_signal works
 * from an interrupt handler. */
typedef int32_t mv_tid_t;

/* Other handles are pointers to objects of the OS; their insides are not part of the ABI. They live
 * until closed / deleted by their owner, or until the owning process ends. */
typedef struct mv_port mv_port_t;
typedef struct mv_sem mv_sem_t;
typedef struct mv_lib mv_lib_t;
typedef struct mv_surface mv_surface_t;
typedef struct mv_font mv_font_t;
typedef struct mv_win mv_win_t;
typedef struct mv_stream mv_stream_t;
typedef struct mv_catalog mv_catalog_t;

#endif
