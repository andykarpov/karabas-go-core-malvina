/* Malvina OS kernel (О1): tasks, scheduler, signals, time, memory with owners, exceptions.
 *
 * The kernel runs in supervisor mode on one stack (k_sstack); tasks run in user mode, each on its own
 * stack. Every entry from user mode (TRAP #0, an interrupt, an exception) saves the task's registers
 * into its struct k_task (entry.S); the way back goes through k_schedule(), which may pick another
 * task. An interrupt that comes while the kernel runs (or the idle stop) is handled on the kernel stack
 * and never switches: the kernel is not preemptive, task switches happen only on the way to user mode.
 *
 * A kernel call: TRAP #0 with the call number (K_*) in d0, the arguments where the C caller of the
 * exec stub left them (the user stack: return address, then the arguments). The result goes back in
 * d0, and in a0 too (gcc reads a pointer result there, vbcc d0); 64-bit results d0:d1. The numbers
 * are private to exec and the kernel: programs call the exec library (docs/OS-API.md).
 *
 * A call that waits (k_wait) leaves the task WAITING; whoever wakes it (k_signal, the tick at the
 * deadline) writes the result into its saved d0. Everything else that waits (mv_sleep_us,
 * mv_task_wait, ports, semaphores) is built in exec on k_wait.
 *
 * struct k_pub at 0x000400 is the contract with exec (user mode reads it directly: the current task,
 * the forbid count) and with debuggers (the emulator's gdb stub finds the task table through it). */
#ifndef MV_KERNEL_H
#define MV_KERNEL_H
#include "os/exec_types.h"

#define K_TASKS        64               /* task table; an id = slot | generation << 8 */
#define K_SLICE_TICKS   5               /* equal priorities share the CPU in 5 ms slices */
#define K_TICK_US    1000               /* TIMER period: the resolution of timeouts and sleeps */
#define K_DEBUG_PER_TICK 24             /* console bytes sent per tick (kdebug.c): 24 KB/s; the board takes
                                         * ~33 KB/s (32 B/ms whole, 64 B/ms half lost: tests/dbgrate,
                                         * docs/img/o2_board_dbgrate.txt) */
#define K_STACK_DEFAULT (16 * 1024)
#define K_GUARD_WORDS   4               /* at the bottom of every task stack, checked at each switch */
#define K_GUARD      0x4D564753u        /* 'MVGS' */
#define K_STACK_FILL 0x5A5A5A5Au        /* the rest of a new stack: stack_used = what is not 5A any more */

#include "kcalls.h"                     /* call numbers (TRAP #0, d0) */

/* task states (the MV_TASK_* of the API where they match) */
#define T_FREE    0
#define T_RUN     MV_TASK_RUNNING
#define T_READY   MV_TASK_READY
#define T_WAIT    MV_TASK_WAITING
#define T_DONE    MV_TASK_DONE          /* ended, exit code kept until mv_task_wait / the process ends */

struct k_ctx {                          /* entry.S knows these offsets */
	uint32_t d[8];                  /*  0 */
	uint32_t a[7];                  /* 32 */
	uint32_t usp;                   /* 60 */
	uint32_t pc;                    /* 64 */
	uint16_t sr;                    /* 68 */
	uint16_t bank;                  /* 70: VIDEO.VRAM_BANK of the task (О4: saved / set by entry.S) */
};

struct k_task {
	struct k_ctx ctx;               /* first: entry.S saves into k_pub.cur directly */
	int32_t forbid;                 /* the forbid count while it is not running */
	int32_t errno_;                 /* errno of the task (__mv_errno) */
	mv_tid_t id;
	mv_tid_t process;               /* the id of its first task */
	uint8_t state;                  /* T_* */
	int8_t priority;
	uint8_t slice;                  /* ticks left of its slice */
	uint8_t flags;                  /* K_TF_* */
	uint32_t sig_alloc;             /* allocated signal bits (0-15 always) */
	uint32_t sig_recv;
	uint32_t sig_wait;              /* T_WAIT: the mask it waits for */
	uint64_t deadline;              /* T_WAIT with a timeout: when (k_time); else 0 */
	struct k_task *next;            /* the ready list */
	struct k_task *tnext;           /* the list of timed waits, by deadline */
	void *wait_obj;                 /* T_WAIT on a kernel object (a semaphore): obj.c unlinks it */
	int32_t timeout_result;         /* T_WAIT: d0 when the deadline comes (k_wait: 0) */
	mv_tid_t parent;                /* the task that spawned it */
	mv_tid_t joiner;                /* the task in mv_task_wait for this one (signalled MV_SIG_CHILD) */
	int32_t exit_code;
	uint32_t crash_pc;
	uint32_t *stack;                /* the lowest word (guards), K_GUARD_WORDS of them */
	uint32_t stack_size;
	uint64_t cpu_us;
	void *tls;                      /* TLS pointer of libc (block + 0x7000), set by libc in user mode (О2) */
	mv_tid_t pproc;                 /* the process of the task that spawned it (a child process ends as an orphan with it) */
	void *libc;                     /* the first task of a process: libc's block of the process (exec __mv_proc_libc) */
	char name[32];                  /* last: gdb.c finds it at task_size - 32 */
};
#define K_TF_LOOK   0x02                /* О27, a process's first task: it called mv_look, so ui and MV_EV_LOOK follow the look for it */
#define K_TF_SYSTEM 0x01                /* a task of the system (init, fs, wm, snd): mv_task_kill refuses it */
#include <stddef.h>
#include "os/kabi.h"
_Static_assert(offsetof(struct k_task, id) == MV_KTASK_ID, "kabi.h");
_Static_assert(offsetof(struct k_task, state) == MV_KTASK_STATE, "kabi.h");
_Static_assert(offsetof(struct k_task, tls) == MV_KTASK_TLS, "kabi.h");
_Static_assert(offsetof(struct k_task, name) + 32 == sizeof(struct k_task), "gdb.c: the name is last");

#define K_PUB_MAGIC   0x4D564B50u       /* 'MVKP' */
#define K_PUB_VERSION 1
struct k_pub {                          /* at 0x000400, fixed layout: exec and debuggers read it */
	uint32_t magic;                 /* K_PUB_MAGIC once the kernel runs */
	uint16_t version;               /* K_PUB_VERSION */
	uint16_t task_size;             /* sizeof(struct k_task) */
	struct k_task *cur;             /* the running task (NULL inside the idle) */
	volatile int32_t forbid;        /* > 0: no task switch (mv_forbid / mv_permit, in user mode) */
	volatile int32_t resched;       /* a switch was held back by forbid: mv_permit yields */
	struct k_task *tasks;           /* the table, K_TASKS entries */
	uint32_t ntasks;
	volatile uint32_t time_hi;      /* the high word of the 64-bit microsecond time (SYS.US is the low) */
	volatile uint32_t time_lo_last; /* SYS.US when time_hi was last checked */
	volatile uint32_t irqs;         /* interrupts handled */
	volatile uint32_t irq_us;       /* microseconds spent in them (the load of the system, a task monitor) */
	volatile mv_tid_t blk_task;     /* dos's fs task (О3): the BLK interrupt signals it blk_mask */
	volatile uint32_t blk_mask;
	volatile uint32_t ended;        /* + 1 at the end of every task: fs looks for dead owners only after one */
	void *blit_sem;                 /* О4: the blitter's lock, a semaphore of the system (gfx); never deleted */
	volatile mv_tid_t input_task;   /* О4.3: wm's task; the INPUT interrupt signals it input_mask */
	volatile uint32_t input_mask;
	struct k_input *input;          /* the ring the INPUT interrupt fills (drv.c) */
	void *font_sem;                 /* О4.6: the font cache's lock (gfx), as blit_sem */
	volatile mv_tid_t snd_task;     /* О7.1: the mixer (snd); the SND interrupt signals it snd_mask */
	volatile uint32_t snd_mask;
	void *midi_sem;                 /* О7.2: the MIDI out's lock (snd: a call's messages go out in one piece), as blit_sem */
	volatile uint32_t blit_wait[2]; /* Б2.3 (correction 77): the task slots waiting for the blitter's end (gfx sets a bit
	                                 * with one or.l, then IRQ_BLIT in IRQ_MASK); the BLIT interrupt signals them K_SIG_BLIT,
	                                 * clears the set and takes IRQ_BLIT out of the mask again */
	volatile uint32_t blit_irqs;    /* BLIT interrupts handled (the tests) */
	volatile mv_tid_t net_task;     /* Н1.2: the net task; the NET interrupt takes IRQ_NET out of the mask and signals it
	                                 * net_mask (the task drains RX and puts IRQ_NET back) */
	volatile uint32_t net_mask;
	volatile uint32_t pool[8];      /* Н1.3: the entropy pool: every interrupt stirs its microsecond time into it (k_irq);
	                                 * mv_entropy (exec) hands it out raw, for a DRBG's seed */
	volatile uint32_t pool_n;       /* interrupts stirred in */
	volatile mv_tid_t midi_task;    /* О25: bytes of USB MIDI: the LINK interrupt turns its enable off and signals this task
	                                 * midi_mask (snd's thread: it empties the queue and turns the enable on again) */
	volatile uint32_t midi_mask;
	volatile mv_tid_t ser_task;     /* О25: the task waiting for a byte of /dev/usb (exec's stream.c), K_SIG_STREAM */
	volatile uint32_t usb_open;     /* /dev/usb is open: the debug console keeps silent (a panic, a halt: 0 again) */
	const char *volatile stage;     /* О47: what the start does now (exec __mv_stage); 0: the desktop is there. diag.c shows it, */
	volatile uint32_t blk_n, blk_errs, blk_row, blk_bad;    /* the disk's requests, errors, errors in a row, the last bad sector, */
	volatile uint32_t blk_lba, blk_us, blk_took, blk_busy;  /* the request now: its sector, SYS.US at its start; the last one's time (dos/fs.c); */
	volatile uint32_t input_us;     /* SYS.US of the last INPUT interrupt */
};
_Static_assert(offsetof(struct k_pub, usb_open) == MV_KPUB_USB, "kabi.h");
_Static_assert(offsetof(struct k_pub, input) == MV_KPUB_INPUT, "kabi.h");
#define K_SIG_STREAM (1u << 8)          /* internal: exec's stream.c (MV_SIG_STREAM) */
#define K_SIG_BLIT (1u << 10)           /* internal: the blitter ended (OS bits: 5 dos, 6 wm, 8 streams, 9 snd, 10 gfx, 11 net) */
#define K_SIG_NET (1u << 11)            /* internal: Н1.2: to the net task (IRQ NET, a socket changed, a request); from it
                                         * to a task waiting for its request */

/* О4.3: input as the interrupt saw it. One producer (the INPUT interrupt: it writes an entry, then head),
 * one consumer (wm: it reads an entry, then tail). Full: a key is lost (lost + 1); the mouse waits - its
 * counters are absolute, the next entry carries the whole motion and the buttons as they are then. */
#define K_INPUT_N 64
struct k_input_ev {
	uint8_t type;                   /* K_IN_KEY, K_IN_MOUSE, K_IN_JOY */
	uint8_t buttons;                /* MOUSE: the buttons now; JOY: the port (2: the board's buttons) */
	uint16_t key;                   /* KEY: KBD_DATA (bit 15 = released); JOY: its state now */
	int16_t dx, dy, wheel;          /* MOUSE: since the previous entry */
	int16_t x, y;                   /* MOUSE: the pointer after it (clamped to the screen by the interrupt) */
	uint16_t pad;
	uint32_t us;                    /* SYS.US when the interrupt saw it */
};
#define K_IN_KEY 1
#define K_IN_MOUSE 2
#define K_IN_JOY 3                      /* О25 */
/* О4.5: the pointer, the cursor (sprite 0) and a dragged window are the interrupts' own: INPUT moves the
 * pointer, VBL writes sprite 0 and the dragged layer every frame, so they follow the mouse however busy
 * wm is. wm cannot mask interrupts: each state it gives is one long written last (VBL, level 4, may come
 * inside INPUT, level 2), and a cursor record is never changed while published. */
#define K_CUR_N 16
struct k_cursor { uint32_t base; int16_t hx, hy; };
struct k_input {
	volatile uint16_t head, tail;
	volatile uint32_t lost;
	struct k_input_ev ev[K_INPUT_N];
	volatile uint32_t screen;       /* w << 16 | h from wm; 0: the pointer stays (before wm) */
	volatile uint32_t pos;          /* the pointer: x << 16 | y */
	volatile uint32_t cur;          /* bit 31 shown, bits 3-0 the record in ctab */
	volatile uint32_t drag;         /* bit 31 on, bits 26-24 the layer, 23-12 / 11-0 the pointer's offset in it */
	struct k_cursor ctab[K_CUR_N];
	volatile uint32_t vbls, vbl_us;         /* VBL handlers run, their time (SYS.US) */
	volatile uint32_t vbl_late;             /* VBL handlers that ended after the blanking (their writes miss the latch) */
	volatile uint16_t vbl_line_max;         /* the latest line a VBL handler ended on (in the blanking) */
	volatile uint32_t dlim;         /* О4.7: bit 31 on, bits 27-16 / 11-0 the dragged layer's highest / lowest y (the windows' field); written before drag */
};
_Static_assert(offsetof(struct k_input, screen) == MV_KINPUT_SCREEN && offsetof(struct k_input, pos) == MV_KINPUT_SCREEN + 4, "kabi.h");
#define K_PUB ((struct k_pub *)0x400)
void k_input_init(void);

/* О47 diag.c: the trouble on the screen */
#define K_DIAG_BYTES 0x40000u           /* the top of the video memory, kept for it when the system starts from the boot screen */
#define K_DIAG_VRAM (0x2000000u - K_DIAG_BYTES)
void k_diag_init(uint32_t pic);
void k_diag_tick(uint64_t now);
void k_diag_vbl(void);
void k_diag_crash(const struct k_task *t, const char *why, uint32_t vector);
void k_diag_panic(const char *why, uint32_t vector, uint32_t pc, uint32_t sr, const uint16_t *f, uint32_t d0, uint32_t version, uint32_t patch);

/* kernel internals */
void k_schedule(void);                  /* entry.S, with interrupts masked */
void k_idle(void);                      /* entry.S: stop until an interrupt, masked again after it */
int32_t k_call(void);                   /* entry.S: TRAP #0 from user mode */
void k_irq(uint32_t level);             /* entry.S: an interrupt (user mode or nested) */
int __mv_snd_proc_end(mv_tid_t proc);   /* os/snd: a process ends, before its memory goes: its sound voices off;
                                          * 1: the snd task to be woken (MIDI notes off on its channels) */
void k_driver_irq(uint16_t st);         /* the drivers' part of an interrupt (drv.c: disk; О4: input ...) */
int32_t k_super_signal(uint32_t *a);    /* entry.S: mv_signal from supervisor mode */
void k_exception(uint32_t vector);      /* entry.S: an exception in user mode */
void k_panic(uint32_t vector, uint32_t pc, uint32_t sr, const uint16_t *frame, uint32_t d0);  /* in supervisor mode: halts */
uint64_t k_time(void);
void k_fill(uint32_t *p, uint32_t v, uint32_t words);    /* entry.S: movem, 48 bytes a step */
void kprintf(const char *fmt, ...);
void kputs(const char *s);
void k_debug_drain(uint32_t n);          /* the tick: send up to n console bytes */
void k_debug_flush(void);               /* a halt / panic: send them all now */
void k_debug_room(uint32_t n);          /* make room for n bytes now (a crash report, the halt) */
int32_t k_debug_line(const char *s);    /* a task's line, whole or not at all (MV_EAGAIN) */

/* for obj.c: blocking on an object, tasks by id, signals */
/* what a call that does not finish returns; k_call writes d0 only while the caller is still running,
 * so these are just names (any value would do: a signal mask may look the same) */
#define K_BLOCKED 0
#define K_GONE    0
int32_t k_block(struct k_task *c, uint32_t timeout_us, int32_t timeout_result, void *obj);
void k_unblock(struct k_task *t, int32_t result);
struct k_task *k_find(mv_tid_t id);
void k_signal_task(struct k_task *t, uint32_t mask);
int32_t k_sig_alloc(struct k_task *t);
typedef int32_t (*k_fn)(uint32_t *a, struct k_task *c);
extern const k_fn k_obj_calls[];        /* K_PORT_CREATE .. K_CLOCKSET */
void k_obj_init(void);
void k_obj_task_end(struct k_task *t);  /* its ports, semaphores, timers, video memory */
void k_obj_unwait(struct k_task *t);    /* a task leaves the object it waits on (timeout, end) */
void k_obj_tick(uint64_t now);          /* timers */
void k_vram_info(struct mv_mem_info *mi);

/* memory (mem.c): runs with interrupts on, never from an interrupt handler */
void k_mem_init(uint32_t start, uint32_t end);
void *k_alloc(uint32_t size, uint32_t flags, mv_tid_t owner);
void k_free(void *p);
void *k_realloc(void *p, uint32_t size, mv_tid_t owner);
int32_t k_mem_give(void *p, mv_tid_t to, mv_tid_t from);
void k_mem_free_owner(mv_tid_t owner);
uint32_t k_mem_owned(mv_tid_t owner);
void k_mem_info(struct mv_mem_info *mi);
mv_tid_t k_mem_owner(void *p);
mv_tid_t k_mem_owner_at(const void *a);
uint32_t k_vram_owned(mv_tid_t owner);
int32_t c_bootpic(uint32_t *a, struct k_task *c);   /* K_BOOTPIC (О8) */
int32_t c_boot(uint32_t *a, struct k_task *c);      /* K_BOOT (correction 91, boot.c) */
int32_t c_down(uint32_t *a, struct k_task *c);      /* K_SHUTDOWN (correction 96, boot.c) */

/* the system's first task: the image linked with the kernel gives it (О1: a test; later: Startup) */
int32_t k_init_task(void *arg);
/* exec: where every task starts (user mode): entry in a0, arg in d1; calls mv_task_exit(entry(arg)) */
void __mv_task_start(void);

static inline uint16_t k_lock(void)
{
	uint16_t sr;
	__asm__ volatile("move.w %%sr,%0\n\tori.w #0x0700,%%sr" : "=d"(sr) : : "memory", "cc");
	return sr;
}
static inline void k_unlock(uint16_t sr) { __asm__ volatile("move.w %0,%%sr" : : "d"(sr) : "memory", "cc"); }
#endif
