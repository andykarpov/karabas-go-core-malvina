/* Malvina OS dos (О5.1-О5.2, correction 55): pipes and terminals in the calling task, not in fs.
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
 * MV_SIG_BREAK ends a wait with MV_EINTR and stays pending for the program. MV_SIG_IO is not touched.
 *
 * A terminal (О5.2) is an object of its own (ids from NPIPE on): a master end (the terminal program) and slave
 * ends (the shell and its children). Two rings: `in` to the slave after the line discipline, `out` from the slave.
 * The master never waits: what does not fit (input, echo) is dropped. In MV_TTY_CANON the input is records
 * (rec[]: a line, or 0 = Ctrl+D on an empty line), a read gives at most one.
 *
 * A socket (Н1.2, sock.h) is the third kind (ids from SOCK0 on): one object, its ends read and write it; the net task
 * (os/net/net.c) fills `in` and sends `out`, and alone frees it (gone: no ends left), after closing its link.
 *
 * /dev/usb (О25, OS-API 93) is the fourth (USB0, one object, opened once): the board's USB serial port. The readers and
 * writers use the hardware's queues themselves (1024 bytes in, 256 out); a waiting reader is woken by the LINK interrupt. */
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "../kernel/kernel.h"
#include "sock.h"
#include "mv/hw.h"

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
#define NPTY 8
#define LINE 256
#define NREC 64
enum { S_MASTER = 3, S_SLAVE = 4 };
struct ring { uint16_t head, len; uint8_t *buf; };
static struct pty {
	uint8_t used, gen;
	uint16_t masters, slaves;
	struct ring in, out;
	uint8_t *line;                  /* the line being edited (MV_TTY_CANON) */
	uint16_t llen;
	uint16_t rec[NREC];             /* the records in `in` (CANON): bytes, 0 = the end of input */
	uint8_t rhead, rn;
	uint32_t mode;
	uint16_t cols, rows;
	mv_tid_t fg;
} ptys[NPTY];
uint32_t __mv_pty_dropped;              /* the tests: bytes the master's side dropped (no room) */
#define SOCK0 (NPIPE + NPTY)
enum { S_SOCK = 5 };
struct k_sock __mv_socks[K_NSOCK];
#define USB0 (SOCK0 + K_NSOCK)          /* the last kind: looked for before the sockets */
enum { S_USB = 6 };
static struct { uint16_t ends; uint8_t gen; } usb;
static struct k_sock *sk(uint8_t obj) { return &__mv_socks[obj - SOCK0]; }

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

static void pty_end_free(struct end *e);
static void sock_end_free(struct end *e);
static void usb_end_free(struct end *e);
static void end_free(struct end *e)     /* forbidden */
{
	if (e->obj == USB0) { usb_end_free(e); return; }
	if (e->obj >= SOCK0) { sock_end_free(e); return; }
	if (e->obj >= NPIPE) { pty_end_free(e); return; }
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
	if (!(s & MV_SIG_BREAK)) s |= mv_wait(MV_SIG_BREAK, 0);   /* it came as the wait ended (time, a wake) */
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

/* ---------------------------------------------------------------- terminals (О5.2) */
static int ring_put(struct ring *r, uint8_t c)
{
	if (r->len == RING) return 0;
	r->buf[(r->head + r->len) & (RING - 1)] = c;
	r->len++;
	return 1;
}
static uint8_t ring_get(struct ring *r)
{
	uint8_t c = r->buf[r->head];
	r->head = (uint16_t)((r->head + 1) & (RING - 1));
	r->len--;
	return c;
}
static int fg_alive(struct pty *t) { return t->fg && __mv_alive(t->fg); }

/* the master's side, forbidden: what the slave shows (an echo); no room: dropped */
static void echo(struct pty *t, uint8_t c)
{
	int crlf = c == '\n' && (t->mode & MV_TTY_CRLF);
	if ((uint32_t)(RING - t->out.len) < 1u + crlf) { __mv_pty_dropped += 1u + crlf; return; }   /* all of it or nothing */
	if (crlf) ring_put(&t->out, '\r');
	ring_put(&t->out, c);
}
static void echo_s(struct pty *t, const char *s) { while (*s) echo(t, (uint8_t)*s++); }

/* a record of `in` (CANON): the line (k bytes) or 0 = the end of input; no room: dropped */
static void commit(struct pty *t, uint16_t k)
{
	if (t->rn == NREC || RING - t->in.len < k) { __mv_pty_dropped += k ? k : 1; t->llen = 0; return; }
	for (uint16_t i = 0; i < k; i++) ring_put(&t->in, t->line[i]);
	t->rec[(t->rhead + t->rn) % NREC] = k;
	t->rn++;
	t->llen = 0;
}
static void rub(struct pty *t)          /* one character (all its UTF-8 bytes) off the line */
{
	if (!t->llen) return;
	while (t->llen && (t->line[t->llen - 1] & 0xC0) == 0x80) t->llen--;
	if (t->llen) t->llen--;
	if (t->mode & MV_TTY_ECHO) echo_s(t, "\b \b");
}
static void canon_on(struct pty *t)     /* raw -> canon: what is in `in` is one record */
{
	t->rn = 0;
	t->rhead = 0;
	if (t->in.len) { t->rec[0] = t->in.len; t->rn = 1; }
}
static void canon_off(struct pty *t)    /* canon -> raw: the line being edited goes to `in` too */
{
	for (uint16_t i = 0; i < t->llen; i++) if (!ring_put(&t->in, t->line[i])) __mv_pty_dropped++;
	t->llen = 0;
	t->rn = 0;
}

/* a byte the terminal program writes to the master (a key), forbidden */
static void key(struct pty *t, uint8_t c)
{
	uint32_t m = t->mode;
	if ((m & MV_TTY_SIGNALS) && c == 3) {             /* Ctrl+C */
		t->llen = 0;
		if (m & MV_TTY_ECHO) echo_s(t, "^C\n");
		if (fg_alive(t)) mv_signal(t->fg, MV_SIG_BREAK);
		return;
	}
	if (!(m & MV_TTY_CANON)) {
		if (!ring_put(&t->in, c)) { __mv_pty_dropped++; return; }
		if (m & MV_TTY_ECHO) echo(t, c);
		return;
	}
	if (c == '\r' || c == '\n') {
		if (t->llen < LINE) t->line[t->llen++] = '\n';
		if (m & MV_TTY_ECHO) echo(t, '\n');
		commit(t, t->llen);
	} else if (c == 4) commit(t, t->llen);           /* Ctrl+D: the line as it is; an empty one: the end */
	else if (c == 0x7F || c == 8) rub(t);
	else if (c == 0x15) while (t->llen) rub(t);      /* Ctrl+U */
	else if (c == 0x17) {                             /* Ctrl+W: the spaces, then the word */
		while (t->llen && t->line[t->llen - 1] == ' ') rub(t);
		while (t->llen && t->line[t->llen - 1] != ' ') rub(t);
	} else if (c >= 0x20 || c == '\t') {
		if (t->llen >= LINE - 1) { __mv_pty_dropped++; return; }   /* the last byte: room for the newline */
		t->line[t->llen++] = c;
		if (m & MV_TTY_ECHO) echo(t, c);
	}
}

static void pty_count(uint8_t obj, uint8_t side, int d)
{
	struct pty *t = &ptys[obj - NPIPE];
	if (side == S_MASTER) t->masters = (uint16_t)(t->masters + d); else t->slaves = (uint16_t)(t->slaves + d);
}

static void pty_end_free(struct end *e) /* forbidden */
{
	struct pty *t = &ptys[e->obj - NPIPE];
	pty_count(e->obj, e->side, -1);
	loc_drop(e->proc, e->fd);
	e->proc = 0;
	if (e->side == S_MASTER && !t->masters && fg_alive(t)) mv_signal(t->fg, MV_SIG_BREAK);   /* the terminal went; first: */
	wake(e->obj);                                     /* a woken reader must see MV_SIG_BREAK already */
	if (!t->masters && !t->slaves) {
		mv_free(t->in.buf);             /* one block: in, out, line */
		t->in.buf = t->out.buf = t->line = 0;
		t->used = 0;
		t->gen++;
	}
}

static int pty_ready(struct end *e, uint16_t ev)
{
	struct pty *t = &ptys[e->obj - NPIPE];
	int r = 0;
	if (e->side == S_MASTER) {
		if ((ev & MV_POLL_IN) && t->out.len) r |= MV_POLL_IN;
		if (ev & MV_POLL_OUT) r |= MV_POLL_OUT;          /* the master never waits */
		if (!t->slaves) r |= MV_POLL_HUP;
	} else {
		if ((ev & MV_POLL_IN) && ((t->mode & MV_TTY_CANON) ? t->rn != 0 : t->in.len != 0)) r |= MV_POLL_IN;
		if ((ev & MV_POLL_OUT) && t->out.len < RING) r |= MV_POLL_OUT;
		if (!t->masters) r |= MV_POLL_HUP;
	}
	return r;
}

static int32_t pty_read(int32_t fd, void *buf, uint32_t n)
{
	uint8_t *b = buf;
	for (;;) {
		mv_forbid();
		gc();
		struct end *e = end_of(proc_self(), fd);
		if (!e) { mv_permit(); return MV_EBADF; }
		struct pty *t = &ptys[e->obj - NPIPE];
		if (!n) { mv_permit(); return 0; }
		uint32_t k = 0;
		if (e->side == S_MASTER) {
			while (k < n && t->out.len) b[k++] = ring_get(&t->out);
			if (k || !t->slaves) { if (k) wake(e->obj); mv_permit(); return (int32_t)k; }
		} else if (t->mode & MV_TTY_CANON) {
			if (t->rn) {
				uint16_t *r = &t->rec[t->rhead];
				while (k < n && k < *r) b[k++] = ring_get(&t->in);
				*r = (uint16_t)(*r - k);
				if (!*r) { t->rhead = (uint8_t)((t->rhead + 1) % NREC); t->rn--; }
				mv_permit();
				return (int32_t)k;                  /* a line, its piece, or 0 = Ctrl+D */
			}
			if (!t->masters) { mv_permit(); return 0; }
		} else {
			while (k < n && t->in.len) b[k++] = ring_get(&t->in);
			if (k || !t->masters) { mv_permit(); return (int32_t)k; }
		}
		if (e->fl & E_NONBLOCK) { mv_permit(); return MV_EAGAIN; }
		wait_add(e->obj);
		mv_permit();
		if (wait_now(WAIT_US)) return MV_EINTR;
	}
}

/* the master: the keys through the discipline, never waits (returns n); the slave: to `out`, \n -> \r\n with
 * MV_TTY_CRLF, up to RING bytes (after it) in one piece; returns the program's bytes */
static int32_t pty_write(int32_t fd, const void *buf, uint32_t n)
{
	const uint8_t *b = buf;
	uint32_t done = 0;
	for (;;) {
		mv_forbid();
		gc();
		struct end *e = end_of(proc_self(), fd);
		if (!e) { mv_permit(); return done ? (int32_t)done : MV_EBADF; }
		struct pty *t = &ptys[e->obj - NPIPE];
		if (e->side == S_MASTER) {
			for (uint32_t i = 0; i < n; i++) key(t, b[i]);
			wake(e->obj);
			mv_permit();
			return (int32_t)n;
		}
		if (!t->masters) { mv_permit(); return done ? (int32_t)done : MV_EPIPE; }
		if (done == n) { mv_permit(); return (int32_t)n; }
		int crlf = (t->mode & MV_TTY_CRLF) != 0;
		uint32_t room = RING - t->out.len, need = 0, k = 0;
		for (uint32_t i = done; i < n; i++) need += 1 + (crlf && b[i] == '\n');
		if (need <= room || need > RING)            /* all of it, or (too big for one piece) what fits */
			while (done + k < n && room >= 1u + (crlf && b[done + k] == '\n')) {
				uint8_t c = b[done + k];
				if (crlf && c == '\n') { ring_put(&t->out, '\r'); room--; }
				ring_put(&t->out, c);
				room--;
				k++;
			}
		if (k) { done += k; wake(e->obj); mv_permit(); continue; }
		if (e->fl & E_NONBLOCK) { mv_permit(); return done ? (int32_t)done : MV_EAGAIN; }
		wait_add(e->obj);
		mv_permit();
		if (wait_now(WAIT_US)) return done ? (int32_t)done : MV_EINTR;
	}
}

static mv_err_t pty_adopt(mv_tid_t proc, int32_t i, uint8_t obj, uint8_t side, uint8_t gen)
{
	mv_forbid();
	gc();
	struct pty *t = &ptys[obj - NPIPE];
	struct end *d = end_new();
	mv_err_t r = 0;
	if (!t->used || t->gen != gen || !(side == S_MASTER ? t->masters : t->slaves)) r = MV_EBADF;
	else if (!d) r = MV_ENFILE;
	else {
		*d = (struct end){ proc, (int8_t)i, obj, side, 0 };
		pty_count(obj, side, 1);
		__mv_loc_claim(proc, i);
	}
	mv_permit();
	return r;
}

mv_err_t mv_pty_open(int32_t *master, int32_t *slave)
{
	if (!master || !slave) return MV_EFAULT;
	mv_tid_t proc = proc_self();
	uint8_t *buf = mv_alloc(2 * RING + LINE, MV_MEM_SHARED);
	if (!buf) return MV_ENOMEM;
	int32_t a = number(proc), b = a >= 0 ? number(proc) : a;
	mv_forbid();
	gc();
	int k = -1, free_ends = 0;
	for (int i = 0; i < NPTY && k < 0; i++) if (!ptys[i].used) k = i;
	for (int i = 0; i < NEND; i++) free_ends += !ends[i].proc;
	int32_t r = a < 0 ? a : b < 0 ? b : k < 0 || free_ends < 2 ? MV_ENFILE : 0;
	if (r) {
		if (a >= 0) loc_drop(proc, a);
		if (b >= 0) loc_drop(proc, b);
		mv_permit();
		mv_free(buf);
		return r;
	}
	struct pty *t = &ptys[k];
	uint8_t gen = t->gen;
	for (uint32_t i = 0; i < sizeof *t; i++) ((uint8_t *)t)[i] = 0;
	t->gen = gen;
	t->used = 1;
	t->masters = t->slaves = 1;
	t->in.buf = buf;
	t->out.buf = buf + RING;
	t->line = buf + 2 * RING;
	t->mode = MV_TTY_ECHO | MV_TTY_CANON | MV_TTY_SIGNALS | MV_TTY_CRLF;
	t->cols = 80;
	t->rows = 25;
	*end_new() = (struct end){ proc, (int8_t)a, (uint8_t)(NPIPE + k), S_MASTER, 0 };
	*end_new() = (struct end){ proc, (int8_t)b, (uint8_t)(NPIPE + k), S_SLAVE, 0 };
	mv_permit();
	*master = a;
	*slave = b;
	return 0;
}

static struct pty *pty_of(int32_t fd, uint8_t *side)   /* forbidden */
{
	gc();
	struct end *e = end_of(proc_self(), fd);
	if (!e || e->obj < NPIPE || e->obj >= SOCK0) return 0;
	*side = e->side;
	return &ptys[e->obj - NPIPE];
}

mv_err_t mv_tty_get(int32_t fd, struct mv_tty *u)
{
	if (!u || u->size < sizeof *u) return MV_EINVAL;
	uint8_t side;
	mv_forbid();
	struct pty *t = pty_of(fd, &side);
	if (t) { u->mode = t->mode; u->cols = t->cols; u->rows = t->rows; u->fg_process = fg_alive(t) ? (uint32_t)t->fg : 0; }
	mv_permit();
	return t ? 0 : MV_ENOTTY;
}

/* the master sets the size only (a change: MV_SIG_WINCH to fg_process), the slave the mode and fg_process
 * only: neither writes back what the other may have changed meanwhile */
mv_err_t mv_tty_set(int32_t fd, const struct mv_tty *u)
{
	if (!u || u->size < sizeof *u) return MV_EINVAL;
	uint8_t side;
	mv_forbid();
	struct pty *t = pty_of(fd, &side);
	mv_err_t r = t ? 0 : MV_ENOTTY;
	if (t && side == S_MASTER) {
		if (!u->cols || !u->rows) r = MV_EINVAL;
		else if (u->cols != t->cols || u->rows != t->rows) {
			t->cols = u->cols;
			t->rows = u->rows;
			if (fg_alive(t)) mv_signal(t->fg, MV_SIG_WINCH);
		}
	} else if (t) {
		uint32_t m = u->mode & (MV_TTY_ECHO | MV_TTY_CANON | MV_TTY_SIGNALS | MV_TTY_CRLF);
		if ((m & MV_TTY_CANON) && !(t->mode & MV_TTY_CANON)) canon_on(t);
		if (!(m & MV_TTY_CANON) && (t->mode & MV_TTY_CANON)) canon_off(t);
		t->mode = m;
		t->fg = (mv_tid_t)u->fg_process;
		wake((int)(t - ptys) + NPIPE);
	}
	mv_permit();
	return r;
}

int32_t __mv_stream_isatty(int32_t fd)  /* 1: a terminal's slave end */
{
	uint8_t side = 0;
	mv_forbid();
	struct pty *t = pty_of(fd, &side);
	mv_permit();
	return t && side == S_SLAVE;
}

/* ---------------------------------------------------------------- sockets (Н1.2) */
void __mv_net_kick(void)
{
	mv_tid_t t = K_PUB->net_task;
	if (t) mv_signal(t, K_SIG_NET);
}

static void sock_end_free(struct end *e) /* forbidden */
{
	struct k_sock *s = sk(e->obj);
	s->ends--;
	loc_drop(e->proc, e->fd);
	e->proc = 0;
	wake(e->obj);
	if (!s->ends) { s->gone = 1; __mv_net_kick(); }   /* the net task closes its link and frees it */
}

void __mv_sock_free(struct k_sock *s)   /* forbidden, the net task */
{
	if (s->buf) mv_free(s->buf);
	s->buf = 0;
	s->state = K_SK_FREE;
	s->gone = 0;
	s->gen++;
}

void __mv_sock_wake(struct k_sock *s) { wake((int)(s - __mv_socks) + SOCK0); }

int32_t __mv_sock_new(uint32_t type)
{
	mv_tid_t proc = proc_self();
	uint8_t *buf = mv_alloc(type == MV_NET_MODULE ? K_MOD_BUF : K_SOCK_RING + (type == MV_NET_PLAY ? K_PLAY_RING : K_SOCK_RING), MV_MEM_SHARED);
	if (!buf) return MV_ENOMEM;
	int32_t a = number(proc);
	mv_forbid();
	gc();
	int k = -1;
	for (int i = 0; i < K_NSOCK && k < 0; i++) if (__mv_socks[i].state == K_SK_FREE) k = i;
	struct end *d = end_new();
	int32_t r = a < 0 ? a : k < 0 || !d ? MV_ENFILE : 0;
	if (r) {
		if (a >= 0) loc_drop(proc, a);
		mv_permit();
		mv_free(buf);
		return r;
	}
	struct k_sock *s = &__mv_socks[k];
	uint8_t gen = s->gen;
	for (uint32_t i = 0; i < sizeof *s; i++) ((uint8_t *)s)[i] = 0;
	s->gen = gen;
	s->state = K_SK_NEW;
	s->type = (uint8_t)type;
	s->ends = 1;
	s->buf = buf;
	*d = (struct end){ proc, (int8_t)a, (uint8_t)(SOCK0 + k), S_SOCK, 0 };
	mv_permit();
	return a;
}

struct k_sock *__mv_sock_of(int32_t fd, int *nonblock)   /* forbidden */
{
	gc();
	struct end *e = end_of(proc_self(), fd);
	if (!e || e->obj < SOCK0 || e->obj == USB0) return 0;
	if (nonblock) *nonblock = (e->fl & E_NONBLOCK) != 0;
	return sk(e->obj);
}

int __mv_sock_wait(struct k_sock *s, uint32_t us)   /* forbidden on entry */
{
	wait_add((uint8_t)((s - __mv_socks) + SOCK0));
	mv_permit();
	return wait_now(us);
}

static int sock_ready(struct k_sock *s, uint16_t ev)
{
	int r = 0, down = s->state == K_SK_DOWN;
	uint32_t room = k_oring(s) - s->out_len;
	if ((ev & MV_POLL_IN) && (s->in_len || down)) r |= MV_POLL_IN;
	int out = s->type != MV_NET_FETCH && s->type != MV_NET_MODULE && (s->type != MV_NET_PLAY || s->mode <= MV_PLAY_MODULE);
	if ((ev & MV_POLL_OUT) && out && (down || (s->state == K_SK_OPEN && room >= (s->type == MV_NET_UDP ? MV_NET_DGRAM + 2u : 1u))))
		r |= MV_POLL_OUT;
	if (down) r |= MV_POLL_HUP;
	return r;
}

static uint8_t ring_at(const uint8_t *b, uint32_t i) { return b[i & (K_SOCK_RING - 1)]; }

static int32_t sock_read(int32_t fd, void *buf, uint32_t n)
{
	uint8_t *b = buf;
	for (;;) {
		mv_forbid();
		int nb;
		struct k_sock *s = __mv_sock_of(fd, &nb);
		if (!s || s->type == MV_NET_PLAY || s->type == MV_NET_MODULE) { mv_permit(); return MV_EBADF; }   /* Н2.2: write only; О70: mv_net_module_next */
		if (!n) { mv_permit(); return 0; }
		if (s->in_len) {
			uint32_t k, skip = 0, h = s->in_head;
			if (s->type == MV_NET_UDP) {       /* one datagram; what does not fit is lost */
				uint32_t len = (uint32_t)ring_at(s->buf, h) << 8 | ring_at(s->buf, h + 1);
				h += 2;
				k = len < n ? len : n;
				skip = 2 + len - k;
			} else k = n < s->in_len ? n : s->in_len;
			for (uint32_t i = 0; i < k; i++) b[i] = ring_at(s->buf, h + i);
			s->in_head = (uint16_t)((s->in_head + k + skip) & (K_SOCK_RING - 1));
			s->in_len = (uint16_t)(s->in_len - k - skip);
			__mv_net_kick();                   /* room: the module may give more */
			mv_permit();
			return (int32_t)k;
		}
		if (s->state == K_SK_DOWN) { int32_t r = s->err; mv_permit(); return r; }   /* 0: the end */
		if (s->state == K_SK_NEW) { mv_permit(); return MV_ENOTCONN; }
		if (nb) { mv_permit(); return MV_EAGAIN; }
		if (__mv_sock_wait(s, WAIT_US)) return MV_EINTR;
	}
}

/* TCP: up to a ring in one piece, more in pieces as room comes (as a pipe); UDP: one datagram a write */
static int32_t sock_write(int32_t fd, const void *buf, uint32_t n)
{
	const uint8_t *b = buf;
	uint32_t done = 0;
	for (;;) {
		mv_forbid();
		int nb;
		struct k_sock *s = __mv_sock_of(fd, &nb);
		if (!s) { mv_permit(); return done ? (int32_t)done : MV_EBADF; }
		if (s->type == MV_NET_FETCH || s->type == MV_NET_MODULE) { mv_permit(); return MV_EBADF; }   /* Н1.4: read only */
		if (s->type == MV_NET_PLAY) {    /* Н2.2: the file / the module; the radio and a URL take none */
			if (s->mode > MV_PLAY_MODULE) { mv_permit(); return MV_EBADF; }
			if (s->fin && s->state != K_SK_DOWN) { mv_permit(); return done ? (int32_t)done : MV_EPIPE; }
			if (!done && n > s->total - s->got) { mv_permit(); return MV_EINVAL; }   /* past the module's size */
		}
		if (s->state == K_SK_DOWN) { int32_t r = s->err ? s->err : MV_EPIPE; mv_permit(); return done ? (int32_t)done : r; }
		if (s->state == K_SK_NEW) { mv_permit(); return MV_ENOTCONN; }
		int udp = s->type == MV_NET_UDP;
		if (udp && n > MV_NET_DGRAM) { mv_permit(); return MV_EMSGSIZE; }
		if (!udp && done == n) { mv_permit(); return (int32_t)n; }
		uint32_t R = k_oring(s), room = s->state == K_SK_OPEN ? R - s->out_len : 0, left = n - done, k;
		if (udp) k = room >= n + 2 ? n + 2 : 0;
		else k = n <= R ? (room >= left ? left : 0) : (left < room ? left : room);
		if (k) {
			uint32_t t = (uint32_t)(s->out_head + s->out_len);
			uint8_t *o = s->buf + K_SOCK_RING;
			if (udp) {
				o[t & (R - 1)] = (uint8_t)(n >> 8);
				o[(t + 1) & (R - 1)] = (uint8_t)n;
				for (uint32_t i = 0; i < n; i++) o[(t + 2 + i) & (R - 1)] = b[i];
			} else {
				uint32_t at = t & (R - 1), k1 = R - at < k ? R - at : k;   /* up to the ring's end, the rest from its start */
				memcpy(o + at, b + done, k1);
				memcpy(o, b + done + k1, k - k1);
				done += k;
				s->got += k;             /* MV_NET_PLAY: written (the others: not read) */
			}
			s->out_len = (uint16_t)(s->out_len + k);
			__mv_net_kick();
			mv_permit();
			if (udp) return (int32_t)n;
			continue;
		}
		if (nb) { mv_permit(); return done ? (int32_t)done : MV_EAGAIN; }
		if (__mv_sock_wait(s, WAIT_US)) return done ? (int32_t)done : MV_EINTR;
	}
}

static mv_err_t sock_adopt(mv_tid_t proc, int32_t i, uint8_t obj, uint8_t gen)
{
	mv_forbid();
	gc();
	struct k_sock *s = sk(obj);
	struct end *d = end_new();
	mv_err_t r = 0;
	if (s->state == K_SK_FREE || s->gone || s->gen != gen || !s->ends) r = MV_EBADF;
	else if (!d) r = MV_ENFILE;
	else {
		*d = (struct end){ proc, (int8_t)i, obj, S_SOCK, 0 };
		s->ends++;
		__mv_loc_claim(proc, i);
	}
	mv_permit();
	return r;
}

/* ---------------------------------------------------------------- /dev/usb (О25) */
int32_t __mv_usb_open(uint32_t flags)
{
	if (!FEAT(FEAT_SER)) return MV_ENODEV;
	mv_tid_t proc = proc_self();
	int32_t a = number(proc);
	if (a < 0) return a;
	mv_forbid();
	gc();
	struct end *d = end_new();
	int32_t r = usb.ends ? MV_EBUSY : !d ? MV_ENFILE : a;
	if (r < 0) loc_drop(proc, a);
	else {
		usb.ends = 1;
		usb.gen++;
		*d = (struct end){ proc, (int8_t)a, USB0, S_USB, flags & MV_O_NONBLOCK ? E_NONBLOCK : 0 };
		link_ctrl_on(0x200);            /* what came before is nobody's */
		K_PUB->usb_open = 1;
	}
	mv_permit();
	return r;
}
static void usb_end_free(struct end *e) /* forbidden */
{
	loc_drop(e->proc, e->fd);
	e->proc = 0;
	wake(USB0);
	if (--usb.ends) return;
	link_ctrl_off(2);
	K_PUB->ser_task = 0;
	K_PUB->usb_open = 0;
}
static void usb_arm(void)               /* forbidden: a byte wakes the caller (one task; the others look every WAIT_US) */
{
	K_PUB->ser_task = mv_task_self();
	link_ctrl_on(2);
}
static int usb_ready(uint16_t ev)
{
	return ((ev & MV_POLL_IN) && LINK_SER_COUNT ? MV_POLL_IN : 0) | ((ev & MV_POLL_OUT) && !(LINK_STATUS & 2) ? MV_POLL_OUT : 0);
}
static int32_t usb_read(int32_t fd, uint8_t *b, uint32_t n)
{
	for (;;) {
		mv_forbid();
		struct end *e = end_of(proc_self(), fd);
		if (!e) { mv_permit(); return MV_EBADF; }
		uint32_t k = LINK_SER_COUNT;
		if (k > n) k = n;
		for (uint32_t i = 0; i < k; i++) b[i] = (uint8_t)LINK_SER_DATA;
		if (k || !n) { mv_permit(); return (int32_t)k; }
		if (e->fl & E_NONBLOCK) { mv_permit(); return MV_EAGAIN; }
		wait_add(USB0);
		usb_arm();
		mv_permit();
		if (wait_now(WAIT_US)) return MV_EINTR;
	}
}
static int32_t usb_write(int32_t fd, const uint8_t *b, uint32_t n)
{
	uint32_t done = 0;
	for (;;) {
		mv_forbid();
		struct end *e = end_of(proc_self(), fd);
		if (!e) { mv_permit(); return done ? (int32_t)done : MV_EBADF; }
		for (uint32_t k = 0; done < n && k < 256 && !(LINK_STATUS & 2); k++) SYS_DEBUG = b[done++];
		int full = (LINK_STATUS & 2) != 0, nb = e->fl & E_NONBLOCK;
		mv_permit();
		if (done == n) return (int32_t)n;
		if (!full) continue;
		if (nb) return done ? (int32_t)done : MV_EAGAIN;
		if (wait_now(1000)) return done ? (int32_t)done : MV_EINTR;     /* the MCU takes it by blocks */
	}
}
static mv_err_t usb_adopt(mv_tid_t proc, int32_t i, uint8_t gen)
{
	mv_forbid();
	gc();
	struct end *d = end_new();
	mv_err_t r = !usb.ends || usb.gen != gen ? MV_EBADF : !d ? MV_ENFILE : 0;
	if (!r) {
		*d = (struct end){ proc, (int8_t)i, USB0, S_USB, 0 };
		usb.ends++;
		__mv_loc_claim(proc, i);
	}
	mv_permit();
	return r;
}
int32_t __mv_usb_held(void) { return usb.ends; }   /* the tests: /dev/usb's open ends, read without a gc (o25dev) */
void __mv_stream_gc(void)               /* wm, after a task ended: the port back to the console though nobody calls dos */
{
	mv_forbid();
	gc();
	mv_permit();
}

int32_t __mv_stream_read(int32_t fd, void *buf, uint32_t n)
{
	for (;;) {
		mv_forbid();
		gc();
		struct end *e = end_of(proc_self(), fd);
		if (!e) { mv_permit(); return MV_EBADF; }
		if (e->obj == USB0) { mv_permit(); return usb_read(fd, buf, n); }
		if (e->obj >= SOCK0) { mv_permit(); return sock_read(fd, buf, n); }
		if (e->obj >= NPIPE) { mv_permit(); return pty_read(fd, buf, n); }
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
		if (e && e->obj == USB0) { mv_permit(); return usb_write(fd, buf, n); }
		if (e && e->obj >= SOCK0) { mv_permit(); return sock_write(fd, buf, n); }
		if (e && e->obj >= NPIPE) { mv_permit(); return pty_write(fd, buf, n); }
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
	if (e->obj == USB0) usb.ends++;
	else if (e->obj >= SOCK0) sk(e->obj)->ends++;
	else if (e->obj >= NPIPE) pty_count(e->obj, e->side, 1);
	else if (e->side == S_READ) pipes[e->obj].readers++; else pipes[e->obj].writers++;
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
	case MV_F_GETFL: r = (e->obj >= NPIPE ? MV_O_RDWR : e->side == S_READ ? MV_O_RDONLY : MV_O_WRONLY) | (e->fl & E_NONBLOCK ? MV_O_NONBLOCK : 0); break;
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
	*obj = e->obj;
	if (e->obj == USB0) return usb_ready(ev);
	if (e->obj >= SOCK0) return sock_ready(sk(e->obj), ev);
	if (e->obj >= NPIPE) return pty_ready(e, ev);
	struct pipe *p = &pipes[e->obj];
	int r = 0;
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
			if (fds[i].fd >= 0 && ready(proc, fds[i].fd, fds[i].events, &obj) >= 0) {
				wait_add(obj);
				if (obj == USB0 && (fds[i].events & MV_POLL_IN)) usb_arm();
			}
		}
		mv_permit();
		uint32_t us = WAIT_US;
		if (timeout_us != MV_FOREVER && timeout_us - spent < us) us = (uint32_t)(timeout_us - spent);
		if (wait_now(us)) return MV_EINTR;
	}
}

mv_err_t __mv_stream_fstat(int32_t fd, struct mv_stat *st)
{
	mv_forbid();
	gc();
	struct end *e = end_of(proc_self(), fd);
	int tty = e && e->obj >= NPIPE, sock = e && e->obj >= SOCK0 && e->obj != USB0;
	mv_permit();
	if (!e) return MV_EBADF;
	if (!st || st->size < 8) return MV_EINVAL;
	uint32_t n = st->size < sizeof *st ? st->size : sizeof *st;
	struct mv_stat c = { n, (sock ? MV_S_IFSOCK : tty ? MV_S_IFCHR : MV_S_IFIFO) | 0600, 0, 0, 0, 0 };
	for (uint32_t i = 0; i < n; i++) ((uint8_t *)st)[i] = ((uint8_t *)&c)[i];
	return 0;
}

/* mv_exec: what the child's 0-2 take from the parent's end fd (the parent's side, in mv_exec) */
int __mv_stream_peek(int32_t fd, uint8_t *obj, uint8_t *side, uint8_t *gen)
{
	mv_forbid();
	gc();
	struct end *e = end_of(proc_self(), fd);
	if (e) { *obj = e->obj; *side = e->side; *gen = e->obj == USB0 ? usb.gen : e->obj >= SOCK0 ? sk(e->obj)->gen : e->obj >= NPIPE ? ptys[e->obj - NPIPE].gen : pipes[e->obj].gen; }
	mv_permit();
	return e != 0;
}
/* the child's side, before its program runs: its number i names the same object, if it still is */
mv_err_t __mv_stream_adopt(int32_t i, uint8_t obj, uint8_t side, uint8_t gen)
{
	mv_tid_t proc = proc_self();
	if (obj == USB0) return usb_adopt(proc, i, gen);
	if (obj >= SOCK0) return sock_adopt(proc, i, obj, gen);
	if (obj >= NPIPE) return pty_adopt(proc, i, obj, side, gen);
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
	for (int i = 0; i < NPTY; i++) a += ptys[i].used;
	for (int i = 0; i < K_NSOCK; i++) a += __mv_socks[i].state != K_SK_FREE;
	for (int i = 0; i < NEND; i++) b += ends[i].proc != 0;
	mv_permit();
	*npipes = a;
	*nends = b;
}
