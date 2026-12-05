/* Malvina OS dos (О5.1, correction 55): pipes - and in О5.2 terminals - in the calling task, not in fs.
 *
 * An end of a pipe is an entry (process, number) -> object; the object counts its reading and writing ends
 * and owns a 4 KB ring in system memory (freed with the last end). The numbers are fs's to give: a new end
 * asks fs for the lowest free one (FS_RESERVE: fs skips the console's and these, so two tasks of one process
 * never get the same number); without fs they are picked here.
 *
 * Everything is under mv_forbid (one CPU: no other task runs inside). A task that must wait registers
 * (task, object) and waits for the internal MV_SIG_STREAM; whoever changes the object signals its waiters.
 * The wait is bounded (WAIT_US): the ends of a process that died are released by the next look after a task
 * ended (k_pub.ended), so a reader whose writer was killed wakes even if no other task calls dos.
 * MV_SIG_BREAK ends a wait with MV_EINTR and stays pending for the program. MV_SIG_IO is not touched. */
#include "exec.h"
#include "dos.h"
#include "../kernel/kernel.h"

int __mv_alive(mv_tid_t id);
int32_t __mv_fs_reserve(void);          /* os/dos/dos.c: FS_RESERVE, the lowest free number (claimed here by fs) */

#define MV_SIG_STREAM (1u << 8)         /* internal: a stream changed (OS bits: 5 dos, 6 wm, 8 streams; exec_types.h) */
#define NPIPE 32
#define NEND 128
#define NWAIT 16
#define RING 4096
#define WAIT_US 20000

enum { S_READ = 1, S_WRITE = 2 };
enum { E_NONBLOCK = 1, E_CLOEXEC = 2 };

static struct pipe {
	uint8_t used, gen;
	uint16_t readers, writers;
	uint16_t head, len;
	uint8_t *buf;
} pipes[NPIPE];
static struct end {
	mv_tid_t proc;                  /* 0: free */
	int8_t fd;
	uint8_t obj, side, fl;
} ends[NEND];
static struct { mv_tid_t proc; uint32_t mask; } loc[K_TASKS];   /* numbers taken by ends (or reserved) */
static struct { mv_tid_t task; uint8_t obj; } waits[NWAIT];
static uint32_t seen_ended = ~0u;
uint32_t __mv_stream_wait_full;         /* the tests: waits that found no room to register (bounded wait only) */

static mv_tid_t proc_self(void) { return K_PUB->cur->process; }

uint32_t __mv_loc_of(mv_tid_t proc)     /* fs: numbers it must not give */
{
	return loc[proc & 0xFF].proc == proc ? loc[proc & 0xFF].mask : 0;
}
void __mv_loc_claim(mv_tid_t proc, int32_t fd)   /* fs (FS_RESERVE), forbidden by fs or here */
{
	if (loc[proc & 0xFF].proc != proc) { loc[proc & 0xFF].proc = proc; loc[proc & 0xFF].mask = 0; }
	loc[proc & 0xFF].mask |= 1u << fd;
}
static void loc_drop(mv_tid_t proc, int32_t fd)
{
	if (loc[proc & 0xFF].proc == proc) loc[proc & 0xFF].mask &= ~(1u << fd);
}

static void wake(int obj)
{
	for (int i = 0; i < NWAIT; i++)
		if (waits[i].task && waits[i].obj == obj) mv_signal(waits[i].task, MV_SIG_STREAM);
}

static void end_free(struct end *e)     /* forbidden */
{
	struct pipe *p = &pipes[e->obj];
	if (e->side == S_READ) p->readers--; else p->writers--;
	loc_drop(e->proc, e->fd);
	e->proc = 0;
	wake(e->obj);
	if (!p->readers && !p->writers) {
		if (p->buf) mv_free(p->buf);
		p->buf = 0;
		p->used = 0;
		p->gen++;
	}
}

static void gc(void)                    /* forbidden: the ends of dead processes, the waits of dead tasks */
{
	uint32_t e = K_PUB->ended;
	if (e == seen_ended) return;
	seen_ended = e;
	for (int i = 0; i < NEND; i++) if (ends[i].proc && !__mv_alive(ends[i].proc)) end_free(&ends[i]);
	for (int i = 0; i < NWAIT; i++) if (waits[i].task && !__mv_alive(waits[i].task)) waits[i].task = 0;
	for (int i = 0; i < K_TASKS; i++) if (loc[i].proc && !__mv_alive(loc[i].proc)) loc[i].proc = 0, loc[i].mask = 0;
}

static struct end *end_of(mv_tid_t proc, int32_t fd)
{
	if (fd < 0 || fd >= 32) return 0;
	for (int i = 0; i < NEND; i++) if (ends[i].proc == proc && ends[i].fd == fd) return &ends[i];
	return 0;
}

int __mv_stream_is(int32_t fd)
{
	mv_forbid();
	gc();
	int r = end_of(proc_self(), fd) != 0;
	mv_permit();
	return r;
}

/* register in the waits (several for mv_poll); 0: no room (the wait stays bounded) */
static int wait_add(uint8_t obj)
{
	for (int i = 0; i < NWAIT; i++)
		if (!waits[i].task) { waits[i].task = mv_task_self(); waits[i].obj = obj; return 1; }
	__mv_stream_wait_full++;
	return 0;
}
static void wait_drop_mine(void)
{
	mv_tid_t me = mv_task_self();
	for (int i = 0; i < NWAIT; i++) if (waits[i].task == me) waits[i].task = 0;
}
/* the wait itself, not forbidden: 1 MV_SIG_BREAK came (sent again, MV_EINTR), 0 something else / time */
static int wait_now(uint32_t us)
{
	uint32_t s = mv_wait(MV_SIG_STREAM | MV_SIG_BREAK, us);
	mv_forbid();
	wait_drop_mine();
	mv_permit();
	if (s & MV_SIG_BREAK) { mv_signal(mv_task_self(), MV_SIG_BREAK); return 1; }
	return 0;
}

/* a new pipe: [0] the reading end, [1] the writing end; the numbers from fs */
static int32_t number(mv_tid_t proc)
{
	int32_t r = __mv_fs_reserve();
	if (r != MV_ENOSYS) return r;
	mv_forbid();                            /* no fs: no files either, only the console's numbers */
	uint32_t taken = __mv_loc_of(proc);
	extern uint32_t __mv_con_of(mv_tid_t proc);
	taken |= __mv_con_of(proc);
	int32_t fd = 0;
	while (fd < 32 && (taken >> fd & 1)) fd++;
	if (fd < 32) __mv_loc_claim(proc, fd);
	mv_permit();
	return fd < 32 ? fd : MV_EMFILE;
}

static struct end *end_new(void)
{
	for (int i = 0; i < NEND; i++) if (!ends[i].proc) return &ends[i];
	return 0;
}

mv_err_t mv_pipe(int32_t fd[2])
{
	if (!fd) return MV_EFAULT;
	mv_tid_t proc = proc_self();
	uint8_t *buf = mv_alloc(RING, MV_MEM_SHARED);
	if (!buf) return MV_ENOMEM;
	int32_t a = number(proc), b = a >= 0 ? number(proc) : a;
	mv_forbid();
	gc();
	int k = -1, free_ends = 0;
	for (int i = 0; i < NPIPE && k < 0; i++) if (!pipes[i].used) k = i;
	for (int i = 0; i < NEND; i++) free_ends += !ends[i].proc;
	int32_t r = a < 0 ? a : b < 0 ? b : k < 0 || free_ends < 2 ? MV_ENFILE : 0;
	if (r) {
		if (a >= 0) loc_drop(proc, a);
		if (b >= 0) loc_drop(proc, b);
		mv_permit();
		mv_free(buf);
		return r;
	}
	struct pipe *p = &pipes[k];
	p->used = 1; p->readers = p->writers = 1; p->head = p->len = 0; p->buf = buf;
	struct end *er = end_new();
	*er = (struct end){ proc, (int8_t)a, (uint8_t)k, S_READ, 0 };
	struct end *ew = end_new();
	*ew = (struct end){ proc, (int8_t)b, (uint8_t)k, S_WRITE, 0 };
	mv_permit();
	fd[0] = a;
	fd[1] = b;
	return 0;
}

int32_t __mv_stream_read(int32_t fd, void *buf, uint32_t n)
{
	for (;;) {
		mv_forbid();
		gc();
		struct end *e = end_of(proc_self(), fd);
		if (!e) { mv_permit(); return MV_EBADF; }
		if (e->side != S_READ) { mv_permit(); return MV_EBADF; }
		struct pipe *p = &pipes[e->obj];
		if (!n) { mv_permit(); return 0; }
		if (p->len) {
			uint32_t k = n < p->len ? n : p->len;
			for (uint32_t i = 0; i < k; i++) ((uint8_t *)buf)[i] = p->buf[(p->head + i) & (RING - 1)];
			p->head = (uint16_t)((p->head + k) & (RING - 1));
			p->len = (uint16_t)(p->len - k);
			wake(e->obj);                   /* room for the writers */
			mv_permit();
			return (int32_t)k;
		}
		if (!p->writers) { mv_permit(); return 0; }
		if (e->fl & E_NONBLOCK) { mv_permit(); return MV_EAGAIN; }
		wait_add(e->obj);
		mv_permit();
		if (wait_now(WAIT_US)) return MV_EINTR;
	}
}

/* up to RING bytes go in one piece (no other writer between); more: in pieces as room comes */
int32_t __mv_stream_write(int32_t fd, const void *buf, uint32_t n)
{
	uint32_t done = 0;
	for (;;) {
		mv_forbid();
		gc();
		struct end *e = end_of(proc_self(), fd);
		if (!e || e->side != S_WRITE) { mv_permit(); return done ? (int32_t)done : MV_EBADF; }
		struct pipe *p = &pipes[e->obj];
		if (!p->readers) { mv_permit(); return done ? (int32_t)done : MV_EPIPE; }
		if (done == n) { mv_permit(); return (int32_t)n; }
		uint32_t room = RING - p->len, left = n - done;
		uint32_t k = n <= RING ? (room >= left ? left : 0) : (left < room ? left : room);
		if (k) {
			uint32_t t = (uint32_t)(p->head + p->len);
			for (uint32_t i = 0; i < k; i++) p->buf[(t + i) & (RING - 1)] = ((const uint8_t *)buf)[done + i];
			p->len = (uint16_t)(p->len + k);
			done += k;
			wake(e->obj);
			mv_permit();
			continue;
		}
		if (e->fl & E_NONBLOCK) { mv_permit(); return done ? (int32_t)done : MV_EAGAIN; }
		wait_add(e->obj);
		mv_permit();
		if (wait_now(WAIT_US)) return done ? (int32_t)done : MV_EINTR;
	}
}

mv_err_t __mv_stream_close(int32_t fd)
{
	mv_forbid();
	gc();
	struct end *e = end_of(proc_self(), fd);
	if (e) end_free(e);
	mv_permit();
	return e ? 0 : MV_EBADF;
}

/* dup / dup2 of an end: to < 0 the lowest free number; to given: it is free already (dos.c closed it) */
int32_t __mv_stream_dup(int32_t fd, int32_t to)
{
	mv_tid_t proc = proc_self();
	if (to < 0) {
		to = number(proc);
		if (to < 0) return to;
	} else {
		mv_forbid();
		__mv_loc_claim(proc, to);
		mv_permit();
	}
	mv_forbid();
	gc();
	struct end *e = end_of(proc, fd), *d = e ? end_new() : 0;
	if (!e || !d) { loc_drop(proc, to); mv_permit(); return e ? MV_ENFILE : MV_EBADF; }
	*d = *e;
	d->fd = (int8_t)to;
	d->fl &= (uint8_t)~E_CLOEXEC;           /* POSIX: the copy is inherited */
	if (e->side == S_READ) pipes[e->obj].readers++; else pipes[e->obj].writers++;
	mv_permit();
	return to;
}

int32_t __mv_stream_fcntl(int32_t fd, int32_t cmd, int32_t arg)
{
	mv_forbid();
	gc();
	struct end *e = end_of(proc_self(), fd);
	int32_t r = MV_EBADF;
	if (e) switch (cmd) {
	case MV_F_GETFD: r = e->fl & E_CLOEXEC ? MV_FD_CLOEXEC : 0; break;
	case MV_F_SETFD: e->fl = (uint8_t)((e->fl & ~E_CLOEXEC) | (arg & MV_FD_CLOEXEC ? E_CLOEXEC : 0)); r = 0; break;
	case MV_F_GETFL: r = (e->side == S_READ ? MV_O_RDONLY : MV_O_WRONLY) | (e->fl & E_NONBLOCK ? MV_O_NONBLOCK : 0); break;
	case MV_F_SETFL: e->fl = (uint8_t)((e->fl & ~E_NONBLOCK) | (arg & MV_O_NONBLOCK ? E_NONBLOCK : 0)); r = 0; break;
	default: r = MV_EINVAL;
	}
	mv_permit();
	return r;
}

/* mv_poll's look at one end, forbidden: MV_POLL_* ready; -1 not an end */
static int ready(mv_tid_t proc, int32_t fd, uint16_t ev, uint8_t *obj)
{
	struct end *e = end_of(proc, fd);
	if (!e) return -1;
	struct pipe *p = &pipes[e->obj];
	int r = 0;
	*obj = e->obj;
	if (e->side == S_READ) {
		if ((ev & MV_POLL_IN) && p->len) r |= MV_POLL_IN;
		if (!p->writers) r |= MV_POLL_HUP;
	} else {
		if ((ev & MV_POLL_OUT) && p->len < RING) r |= MV_POLL_OUT;
		if (!p->readers) r |= MV_POLL_HUP;
	}
	return r;
}

/* the streams' part of mv_poll; other[i]: what a descriptor that is not an end gives (dos.c looked) */
int32_t __mv_stream_poll(struct mv_pollfd *fds, uint32_t n, uint32_t timeout_us, const uint16_t *other)
{
	uint64_t t0 = mv_time_us();
	mv_tid_t proc = proc_self();
	for (;;) {
		int32_t count = 0;
		mv_forbid();
		gc();
		for (uint32_t i = 0; i < n; i++) {
			uint8_t obj;
			int r = fds[i].fd < 0 ? 0 : ready(proc, fds[i].fd, fds[i].events, &obj);
			fds[i].revents = (uint16_t)(r < 0 ? other[i] : r);
			count += fds[i].revents != 0;
		}
		uint64_t spent = mv_time_us() - t0;
		if (count || timeout_us == 0 || (timeout_us != MV_FOREVER && spent >= timeout_us)) { mv_permit(); return count; }
		for (uint32_t i = 0; i < n; i++) {
			uint8_t obj;
			if (fds[i].fd >= 0 && ready(proc, fds[i].fd, fds[i].events, &obj) >= 0) wait_add(obj);
		}
		mv_permit();
		uint32_t us = WAIT_US;
		if (timeout_us != MV_FOREVER && timeout_us - spent < us) us = (uint32_t)(timeout_us - spent);
		if (wait_now(us)) return MV_EINTR;
	}
}

mv_err_t __mv_stream_fstat(int32_t fd, struct mv_stat *st)
{
	if (!__mv_stream_is(fd)) return MV_EBADF;
	if (!st || st->size < 8) return MV_EINVAL;
	uint32_t n = st->size < sizeof *st ? st->size : sizeof *st;
	struct mv_stat c = { n, MV_S_IFIFO | 0600, 0, 0, 0, 0 };
	for (uint32_t i = 0; i < n; i++) ((uint8_t *)st)[i] = ((uint8_t *)&c)[i];
	return 0;
}

/* mv_exec: what the child's 0-2 take from the parent's end fd (the parent's side, in mv_exec) */
int __mv_stream_peek(int32_t fd, uint8_t *obj, uint8_t *side, uint8_t *gen)
{
	mv_forbid();
	gc();
	struct end *e = end_of(proc_self(), fd);
	if (e) { *obj = e->obj; *side = e->side; *gen = pipes[e->obj].gen; }
	mv_permit();
	return e != 0;
}
/* the child's side, before its program runs: its number i names the same object, if it still is */
mv_err_t __mv_stream_adopt(int32_t i, uint8_t obj, uint8_t side, uint8_t gen)
{
	mv_tid_t proc = proc_self();
	mv_forbid();
	gc();
	struct pipe *p = &pipes[obj];
	struct end *d = end_new();
	mv_err_t r = 0;
	if (!p->used || p->gen != gen || !(side == S_READ ? p->readers : p->writers)) r = MV_EBADF;   /* its parent's end went */
	else if (!d) r = MV_ENFILE;
	else {
		*d = (struct end){ proc, (int8_t)i, obj, side, 0 };
		if (side == S_READ) p->readers++; else p->writers++;
		__mv_loc_claim(proc, i);
	}
	mv_permit();
	return r;
}

/* the tests: pipes in use, ends in use */
void __mv_stream_count(uint32_t *npipes, uint32_t *nends)
{
	mv_forbid();
	gc();
	uint32_t a = 0, b = 0;
	for (int i = 0; i < NPIPE; i++) a += pipes[i].used;
	for (int i = 0; i < NEND; i++) b += ends[i].proc != 0;
	mv_permit();
	*npipes = a;
	*nends = b;
}
