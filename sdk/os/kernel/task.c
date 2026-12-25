/* Malvina OS kernel (О1): tasks, the scheduler, signals, time, exceptions, kernel calls (kernel.h). */
#include "kernel.h"
#include "mv/hw.h"
#include "os/sysslot.h"


static struct k_task tasks[K_TASKS];
static struct k_task *ready;            /* by priority, FIFO among equals; the running task is not in it */
static struct k_task *timed;            /* T_WAIT with a deadline, by deadline */
static int need;                        /* k_schedule should look for another task */
static uint32_t switch_us;
static int32_t halt_code;

#define CUR (K_PUB->cur)

#define K_VERSION 0x0019              /* the OS version 0.25 (mv_os_info.version, the log's first line; the group Demos in the menu, Shick Megademo in the image) */
#define K_PATCH 0                     /* a fixes-only release: mv_os_info.patch (0.2.2 was О17; 0.3.1: О18.2, code online; 0.15.1: О40, the calendar;
                                         0.17.1: О43, IRC chat 1.3 in the image; 0.18.2: О47, the trouble on the screen; 0.21.1: the pointers' shadow, BBS 1.2; 0.21.2: BBS 1.3 in the image) */

/* ---- time: SYS.US is 32 bits; the high word counts its wraps (looked at every tick at least).
 * О39: the board's SYS.US gives its high word one clock older than the low word: a read at the carry is 65536 us
 * behind (the low word new, the high one old). Taken for a wrap, it put the clock 71 min 35 s ahead for good
 * ("кто-то портит часы"). Behind the last read = such a read: its high word one too small (a wrap is a small step on). */
uint64_t k_time(void)
{
	uint16_t s = k_lock();
	uint32_t lo = SYS_US;
	if ((int32_t)(lo - K_PUB->time_lo_last) < 0) lo += 0x10000;
	if (lo < K_PUB->time_lo_last) K_PUB->time_hi++;
	K_PUB->time_lo_last = lo;
	uint64_t t = (uint64_t)K_PUB->time_hi << 32 | lo;
	k_unlock(s);
	return t;
}

/* ---- lists (interrupts masked by the caller or here) */
static void ready_add(struct k_task *t)
{
	struct k_task **p = &ready;
	while (*p && (*p)->priority >= t->priority) p = &(*p)->next;
	t->state = T_READY;
	t->next = *p;
	*p = t;
	if (!CUR || t->priority > CUR->priority) need = 1;
}

static void ready_del(struct k_task *t)
{
	for (struct k_task **p = &ready; *p; p = &(*p)->next)
		if (*p == t) { *p = t->next; return; }
}

static void timed_add(struct k_task *t)
{
	struct k_task **p = &timed;
	while (*p && (*p)->deadline <= t->deadline) p = &(*p)->tnext;
	t->tnext = *p;
	*p = t;
}

static void timed_del(struct k_task *t)
{
	for (struct k_task **p = &timed; *p; p = &(*p)->tnext)
		if (*p == t) { *p = t->tnext; return; }
}

/* a waiting task gets its result in d0 (and a0) and becomes ready */
static void wake(struct k_task *t, uint32_t result)
{
	if (t->state != T_WAIT) k_panic(102, t->ctx.pc, t->ctx.sr, (const uint16_t *)t, t->state);  /* О47: twice in the ready list = a silent endless loop */
	if (t->deadline) { timed_del(t); t->deadline = 0; }
	t->wait_obj = 0;
	t->sig_wait = 0;
	t->ctx.d[0] = result;
	t->ctx.a[0] = result;
	ready_add(t);
}

struct k_task *k_find(mv_tid_t id)
{
	if (id <= 0 || (id & 0xFF) >= K_TASKS) return 0;
	struct k_task *t = &tasks[id & 0xFF];
	return t->state != T_FREE && t->id == id ? t : 0;
}

/* ---- signals */
void k_signal_task(struct k_task *t, uint32_t mask)
{
	uint16_t s = k_lock();
	t->sig_recv |= mask;
	if (t->state == T_WAIT && (t->sig_recv & t->sig_wait)) {
		uint32_t got = t->sig_recv & t->sig_wait;
		t->sig_recv &= ~got;
		wake(t, got);
	}
	k_unlock(s);
}

/* ---- the end of a task: everything it owns goes, the exit code stays until it is reaped */
static void task_end(struct k_task *t, int32_t code)
{
	if (t->state == T_FREE || t->state == T_DONE) return;
	uint16_t s = k_lock();
	if (t->state == T_READY) ready_del(t);
	if (t->state == T_WAIT && t->deadline) { timed_del(t); t->deadline = 0; }
	if (t->wait_obj) k_obj_unwait(t);
	t->state = T_DONE;
	t->exit_code = code;
	K_PUB->ended++;
	k_unlock(s);
	k_obj_task_end(t);
	if (t->id == t->process && __mv_snd_proc_end(t->id)) {   /* its sound voices off before its memory goes (os/snd) */
		struct k_task *sn = k_find(K_PUB->snd_task);    /* and MIDI notes off on its channels: by the snd task */
		if (sn) k_signal_task(sn, K_PUB->snd_mask);
	}
	k_mem_free_owner(t->id);        /* its stack too: the kernel does not run on it */
	t->stack = 0;
	struct k_task *j = k_find(t->joiner);
	if (j) k_signal_task(j, MV_SIG_CHILD);
	if (t->id == t->process) {      /* a process ends with its first task: the others are stopped and forgotten */
		for (int i = 0; i < K_TASKS; i++) {
			struct k_task *u = &tasks[i];
			if (u != t && u->state != T_FREE && u->process == t->id) {
				task_end(u, MV_EXIT_KILLED);
				u->state = T_FREE;
			}
		}
		/* its child processes: ended ones are forgotten, living ones become orphans (freed at their end) */
		for (int i = 0; i < K_TASKS; i++) {
			struct k_task *u = &tasks[i];
			if (u->state == T_FREE || u->id != u->process || u == t || u->pproc != t->id) continue;
			if (u->state == T_DONE) u->state = T_FREE;
			else u->parent = 0;
		}
		/* kept for a reap while the parent PROCESS runs (any of its tasks may reap, the one that
		 * started it may be gone); MV_SIG_CHILD to that task, or else to the parent process */
		struct k_task *pp = k_find(t->pproc), *p = k_find(t->parent);
		if (pp && pp->state != T_DONE) k_signal_task(p && p->state != T_DONE ? p : pp, MV_SIG_CHILD);
		else t->state = T_FREE;         /* an orphan: nobody will reap it */
	}
	if (t == CUR) need = 1;
}

static int guards_ok(struct k_task *t)
{
	if (!t->stack) return 1;
	for (int i = 0; i < K_GUARD_WORDS; i++)
		if (t->stack[i] != K_GUARD) return 0;
	return 1;
}

static void crash(struct k_task *t, uint32_t vector, const char *why)
{
	k_debug_room(400);              /* a crash report must not be the text that is dropped */
	kprintf("CRASH task %d '%s': %s (vector %d) at %08x\n", t->id, t->name, why, vector, t->ctx.pc);
	kprintf("  d0-d7 %08x %08x %08x %08x %08x %08x %08x %08x\n", t->ctx.d[0], t->ctx.d[1], t->ctx.d[2],
	        t->ctx.d[3], t->ctx.d[4], t->ctx.d[5], t->ctx.d[6], t->ctx.d[7]);
	kprintf("  a0-a7 %08x %08x %08x %08x %08x %08x %08x %08x\n", t->ctx.a[0], t->ctx.a[1], t->ctx.a[2],
	        t->ctx.a[3], t->ctx.a[4], t->ctx.a[5], t->ctx.a[6], t->ctx.usp);
	k_diag_crash(t, why, vector);
	int32_t code = MV_EXIT_CRASHED | (int32_t)(vector << 16);
	t->crash_pc = t->ctx.pc;
	struct k_task *p = k_find(t->process);
	task_end(t, code);
	if (p && p != t) { p->crash_pc = t->crash_pc; task_end(p, code); }   /* the whole process goes */
}

/* ---- the scheduler: with interrupts masked, on the way back to user mode */
void k_schedule(void)
{
	struct k_task *c = CUR;
	if (c && c->state == T_RUN) {
		if (!need) return;              /* the fast way back: the guards are checked at switches and ticks */
		if (!guards_ok(c)) {
			crash(c, 0, "stack overflow");
		} else {
			struct k_task *h = ready;
			if (!h || h->priority < c->priority || (h->priority == c->priority && c->slice)) {
				if (!c->slice) c->slice = K_SLICE_TICKS;   /* nobody to share with: a new slice */
				need = 0;
				return;
			}
			if (K_PUB->forbid > 0) { K_PUB->resched = 1; need = 0; return; }
			ready_add(c);
		}
	}
	need = 0;
	if (c) {
		c->forbid = K_PUB->forbid;
		c->cpu_us += SYS_US - switch_us;
		if (c->state == T_WAIT && !guards_ok(c)) {
			uint16_t s = k_lock();
			crash(c, 0, "stack overflow");
			k_unlock(s);
		}
	}
	CUR = 0;
	while (!ready) {
		int live = 0;
		for (int i = 0; i < K_TASKS; i++)
			if (tasks[i].state == T_READY || tasks[i].state == T_WAIT) live = 1;
		if (!live) {                            /* nothing can ever run again */
			k_debug_room(64);
			kprintf("KERNEL HALT %d\n", halt_code);
			SYS_TIMER = 0;
			SYS_IRQ_MASK = 0;
			k_debug_flush();
			SYS_DEBUG = 4;                  /* EOT: the emulator stops */
			for (;;) __asm__ volatile("stop #0x2700");
		}
		k_idle();
	}
	struct k_task *n = ready;
	ready = n->next;
	n->state = T_RUN;
	n->slice = K_SLICE_TICKS;
	CUR = n;
	K_PUB->forbid = n->forbid;
	K_PUB->resched = 0;
	switch_us = SYS_US;
}

/* ---- interrupts */
static void tick(void)
{
	uint64_t now = k_time();
	uint16_t s = k_lock();                  /* О47: a tick seen by a lower interrupt's handler runs at that level: a disk's
	                                         * interrupt in between could wake the same task twice */
	while (timed && timed->deadline <= now) {
		struct k_task *t = timed;
		timed = t->tnext;
		t->deadline = 0;
		t->sig_wait = 0;
		if (t->wait_obj) k_obj_unwait(t);
		wake(t, (uint32_t)t->timeout_result);   /* timeout: no signal came / the object did not come */
	}
	k_obj_tick(now);
	k_debug_drain(K_DEBUG_PER_TICK);
	k_unlock(s);
	k_diag_tick(now);
	struct k_task *c = CUR;
	if (c && c->slice && !--c->slice) need = 1;
	if (c && !guards_ok(c)) need = 1;    /* k_schedule ends it */
}

/* mv_signal from supervisor mode (entry.S k_super_trap): a driver's interrupt handler */
int32_t k_super_signal(uint32_t *a)
{
	struct k_task *t = k_find((mv_tid_t)a[0]);
	if (!t || t->state == T_DONE) return MV_ESRCH;
	k_signal_task(t, a[1]);                 /* a switch, if any, on the way back to user mode */
	return 0;
}

void k_irq(uint32_t level)
{
	(void)level;
	uint32_t t0 = SYS_US;
	uint16_t st = SYS_IRQ_STAT & SYS_IRQ_MASK;
	SYS_IRQ_STAT = st;
	{                                       /* Н1.3: the entropy pool: the time of this interrupt (its jitter: Wi-Fi
	                                         * bytes, keys, the mouse, the disk), the sources; one word a time */
		struct k_pub *p = K_PUB;
		uint32_t i = p->pool_n++ & 7, x = p->pool[i];
		p->pool[i] = ((x << 7 | x >> 25) ^ t0 ^ (uint32_t)st << 16) + p->pool[(i + 5) & 7];
	}
	if (st & IRQ_TIMER) tick();
	k_driver_irq(st);                       /* drivers (О3+): input, disk, VBL, blitter, sound */
	K_PUB->irqs++;
	K_PUB->irq_us += SYS_US - t0;
}

/* ---- exceptions */
static const char *exc_name(uint32_t v)
{
	switch (v) {
	case 2: return "bus error";
	case 3: return "address error";
	case 4: return "illegal instruction";
	case 5: return "division by zero";
	case 6: return "chk";
	case 7: return "trapv";
	case 8: return "privilege violation";
	case 9: return "trace";
	case 10: return "line A";
	case 11: return "line F";
	case 100: return "a task's context in supervisor mode";
	case 101: return "an interrupt of supervisor mode in the heap";
	case 102: return "a task woken that does not wait";
	default: return v >= 33 && v <= 47 ? "trap" : "exception";
	}
}

void k_exception(uint32_t vector)
{
	crash(CUR, vector, exc_name(vector));
}

void k_panic(uint32_t vector, uint32_t pc, uint32_t sr, const uint16_t *frame, uint32_t d0)
{
	__asm__ volatile("move.w #0x2700,%%sr" : : : "cc", "memory");
	K_PUB->usb_open = 0;                    /* О25: whoever has the port, this is told */
	k_debug_room(600);
	kprintf("KERNEL PANIC: %s (vector %d) at %08x, SR %04x\n", exc_name(vector), vector, pc, sr);
	struct k_task *c = CUR;                 /* О5.8: what the board's panics need */
	if (c) kprintf("  task %d '%s' state %d: ctx PC %08x SR %04x USP %08x d0 %08x\n", c->id, c->name, c->state,
	               c->ctx.pc, c->ctx.sr, c->ctx.usp, c->ctx.d[0]);
	kprintf("  d0 %08x, frame at %08x:", d0, (uint32_t)frame);
	for (int i = 0; i < 16; i++) kprintf(" %04x", frame[i]);
	kprintf("\n");
	k_diag_panic(exc_name(vector), vector, pc, sr, frame, d0, K_VERSION, K_PATCH);    /* О47: before the port: it may be the port that hangs */
	SYS_TIMER = 0;
	SYS_IRQ_MASK = 0;
	k_debug_flush();
	SYS_DEBUG = 4;
	for (;;) __asm__ volatile("stop #0x2700");
}

/* ---- tasks */
static mv_tid_t spawn(int32_t (*entry)(void *), void *arg, uint32_t stack_size, int32_t priority,
                      const char *name, mv_tid_t process, mv_tid_t parent)
{
	int i;
	for (i = 0; i < K_TASKS && tasks[i].state != T_FREE; i++) ;
	if (i == K_TASKS) return MV_ENOMEM;
	struct k_task *t = &tasks[i];
	uint32_t gen = ((uint32_t)t->id >> 8) + 1;
	if (gen > 0x7FFFFF) gen = 1;
	mv_tid_t id = (mv_tid_t)(gen << 8 | (uint32_t)i);
	if (!stack_size) stack_size = K_STACK_DEFAULT;
	stack_size = (stack_size + 3) & ~3u;
	if (stack_size < 256) stack_size = 256;
	uint32_t *st = k_alloc(stack_size, 0, id);
	if (!st) return MV_ENOMEM;
	for (uint32_t w = 0; w < K_GUARD_WORDS; w++) st[w] = K_GUARD;
	k_fill(st + K_GUARD_WORDS, K_STACK_FILL, stack_size / 4 - K_GUARD_WORDS);
	uint8_t *p = (uint8_t *)t;
	for (uint32_t b = 0; b < sizeof *t; b++) p[b] = 0;
	t->id = id;
	t->process = process ? process : id;
	struct k_task *pt = k_find(parent);
	t->pproc = pt ? pt->process : 0;
	t->parent = parent;
	t->priority = (int8_t)(priority < -128 ? -128 : priority > 127 ? 127 : priority);
	t->sig_alloc = 0xFFFF;
	t->stack = st;
	t->stack_size = stack_size;
	t->ctx.pc = (uint32_t)__mv_task_start;
	t->ctx.a[0] = (uint32_t)entry;
	t->ctx.d[1] = (uint32_t)arg;
	t->ctx.usp = (uint32_t)st + stack_size;
	t->ctx.sr = 0x0000;
	for (int b = 0; name && name[b] && b < 31; b++) t->name[b] = name[b];
	uint16_t s = k_lock();
	ready_add(t);
	k_unlock(s);
	return id;
}

static uint32_t stack_used(struct k_task *t)
{
	if (!t->stack) return 0;
	uint32_t w = K_GUARD_WORDS;
	while (w < t->stack_size / 4 && t->stack[w] == K_STACK_FILL) w++;
	return t->stack_size - w * 4;
}

/* copy a struct the caller sized (size first): the OS fills only what the caller knows */
static void put_sized(void *dst, const void *src, uint32_t ours)
{
	uint32_t n = *(const uint32_t *)dst;
	if (n > ours) n = ours;
	const uint8_t *s = src;
	uint8_t *d = dst;
	for (uint32_t i = 4; i < n; i++) d[i] = s[i];
}

/* ---- kernel calls: a = the arguments on the user stack */

static int32_t c_yield(uint32_t *a, struct k_task *c) { (void)a; c->slice = 0; need = 1; return 0; }

static int32_t c_spawn(uint32_t *a, struct k_task *c)
{
	struct mv_spawn sp = { 0 };
	const struct mv_spawn *u = (const struct mv_spawn *)a[0];
	uint32_t n = u->size < sizeof sp ? u->size : sizeof sp;
	const uint8_t *s = (const uint8_t *)u;
	for (uint32_t i = 0; i < n; i++) ((uint8_t *)&sp)[i] = s[i];
	if (!sp.entry) return MV_EINVAL;
	/* reserved[0] bit 0: a new process (dos's mv_exec, О2; the kernel tests); bit 1: a task of the
	 * system (dos's fs task, О3): mv_task_kill refuses it */
	mv_tid_t process = (sp.reserved[0] & 1) ? 0 : c->process;
	mv_tid_t id = spawn(sp.entry, sp.arg, sp.stack_size, sp.priority, sp.name, process, c->id);
	if (id > 0 && (sp.reserved[0] & 2)) k_find(id)->flags |= K_TF_SYSTEM;
	return id;
}

static int32_t c_exit(uint32_t *a, struct k_task *c)
{
	if (c->id == c->process) halt_code = (int32_t)a[0];
	task_end(c, (int32_t)a[0]);
	return K_GONE;
}

static int32_t c_pexit(uint32_t *a, struct k_task *c)      /* the caller's process ends with this code */
{
	struct k_task *p = k_find(c->process);
	if (!p || p->state == T_DONE) p = c;
	halt_code = (int32_t)a[0];
	task_end(p, (int32_t)a[0]);     /* the caller (one of its tasks) with it */
	return K_GONE;
}

static int32_t c_reap(uint32_t *a, struct k_task *c)       /* (id, int32_t *code): MV_EAGAIN = not yet */
{
	struct k_task *t = k_find((mv_tid_t)a[0]);
	if (!t) return MV_ESRCH;
	if (t == c) return MV_EINVAL;
	/* a task of its own process, or a process started from it (any task of the parent process may wait) */
	if (t->process != c->process && t->pproc != c->process) return MV_EPERM;
	if (t->state == T_DONE) {
		if (a[1]) *(int32_t *)a[1] = t->exit_code;
		t->state = T_FREE;
		return 0;
	}
	t->joiner = c->id;
	return MV_EAGAIN;
}

/* (id): a child process of the caller's process is no longer its: nobody reaps it, nobody gets
 * MV_SIG_CHILD; it is freed at its end, like an orphan (one that has ended already: at once) */
static int32_t c_detach(uint32_t *a, struct k_task *c)
{
	struct k_task *t = k_find((mv_tid_t)a[0]);
	if (!t || t->id != t->process) return MV_ESRCH;
	if (t->pproc != c->process) return MV_EPERM;
	if (t->state == T_DONE) { t->state = T_FREE; return 0; }
	t->pproc = 0;
	t->parent = 0;
	t->joiner = 0;
	return 0;
}

/* a process and the processes it started (not detached), and theirs: correction 57. The children first, while
 * their pproc still names a living process; the depth is at most the number of tasks */
static void kill_tree(struct k_task *t)
{
	if (t->id == t->process)
		for (int i = 0; i < K_TASKS; i++) {
			struct k_task *u = &tasks[i];
			if (u->state == T_FREE || u->state == T_DONE || u->id != u->process || u == t || u->pproc != t->id) continue;
			if (!(u->flags & K_TF_SYSTEM)) kill_tree(u);
		}
	task_end(t, MV_EXIT_KILLED);
}

static int32_t c_kill(uint32_t *a, struct k_task *c)
{
	struct k_task *t = k_find((mv_tid_t)a[0]);
	if (!t || t->state == T_DONE) return MV_ESRCH;
	if (t->flags & K_TF_SYSTEM) return MV_EPERM;
	kill_tree(t);
	return c->state == T_DONE ? K_GONE : 0;
}

static int32_t c_info(uint32_t *a, struct k_task *c)
{
	struct k_task *t = a[0] ? k_find((mv_tid_t)a[0]) : c;
	if (!t) return MV_ESRCH;
	struct mv_task_info in = { 0 };
	in.size = sizeof in;
	in.id = t->id;
	in.process = t->process;
	in.state = t->state;
	in.priority = t->priority;
	in.flags = (t->flags & K_TF_SYSTEM) ? MV_TASK_F_SYSTEM : 0;
	in.stack_size = t->stack_size;
	in.stack_used = stack_used(t);
	in.cpu_us = t->cpu_us + (t == c ? SYS_US - switch_us : 0);
	in.mem_bytes = t->state == T_DONE ? 0 : k_mem_owned(t->id);
	in.vram_bytes = t->state == T_DONE ? 0 : k_vram_owned(t->id);
	in.exit_code = t->exit_code;
	in.crash_pc = t->crash_pc;
	for (int i = 0; i < 32; i++) in.name[i] = t->name[i];
	put_sized((void *)a[1], &in, sizeof in);
	return 0;
}

static int32_t c_list(uint32_t *a, struct k_task *c)
{
	(void)c;
	uint32_t *ids = (uint32_t *)a[0], n = 0;
	for (int i = 0; i < K_TASKS; i++)
		if (tasks[i].state != T_FREE) {
			if (n < a[1]) ids[n] = (uint32_t)tasks[i].id;
			n++;
		}
	return (int32_t)n;
}

static int32_t c_priority(uint32_t *a, struct k_task *c)
{
	(void)c;
	struct k_task *t = k_find((mv_tid_t)a[0]);
	if (!t || t->state == T_DONE) return MV_ESRCH;
	int32_t p = (int32_t)a[1];
	uint16_t s = k_lock();
	t->priority = (int8_t)(p < -128 ? -128 : p > 127 ? 127 : p);
	if (t->state == T_READY) { ready_del(t); ready_add(t); }
	need = 1;
	k_unlock(s);
	return 0;
}

static int32_t c_sigalloc(uint32_t *a, struct k_task *c) { (void)a; return k_sig_alloc(c); }

int32_t k_sig_alloc(struct k_task *c)
{
	for (int b = MV_SIG_USER_FIRST; b < 32; b++)
		if (!(c->sig_alloc & (1u << b))) {
			c->sig_alloc |= 1u << b;
			c->sig_recv &= ~(1u << b);
			return b;
		}
	return MV_EBUSY;
}

static int32_t c_sigfree(uint32_t *a, struct k_task *c)
{
	int32_t b = (int32_t)a[0];
	if (b >= MV_SIG_USER_FIRST && b < 32) c->sig_alloc &= ~(1u << b);
	return 0;
}

static int32_t c_signal(uint32_t *a, struct k_task *c)
{
	(void)c;
	struct k_task *t = k_find((mv_tid_t)a[0]);
	if (!t || t->state == T_DONE) return MV_ESRCH;
	k_signal_task(t, a[1]);
	return 0;
}

static int32_t c_wait(uint32_t *a, struct k_task *c)        /* (mask, timeout_us) */
{
	uint32_t mask = a[0], to = a[1];
	uint16_t s = k_lock();
	uint32_t got = c->sig_recv & mask;
	if (got || !to || !mask) {
		c->sig_recv &= ~got;
		k_unlock(s);
		return (int32_t)got;
	}
	c->sig_wait = mask;
	int32_t r = k_block(c, to, 0, 0);       /* still masked: a signal from an interrupt cannot slip in between */
	k_unlock(s);
	return r;
}

/* the caller waits: for signals (sig_wait), or on an object; the deadline gives timeout_result */
int32_t k_block(struct k_task *c, uint32_t timeout_us, int32_t timeout_result, void *obj)
{
	uint16_t s = k_lock();
	c->state = T_WAIT;
	c->wait_obj = obj;
	if (obj) c->sig_wait = 0;               /* on an object: signals stay pending, they do not wake it */
	c->timeout_result = timeout_result;
	if (timeout_us != MV_FOREVER) {
		c->deadline = k_time() + timeout_us;
		timed_add(c);
	}
	need = 1;
	k_unlock(s);
	return K_BLOCKED;
}

void k_unblock(struct k_task *t, int32_t result)
{
	uint16_t s = k_lock();
	if (t->state == T_WAIT) { t->sig_wait = 0; wake(t, (uint32_t)result); }
	k_unlock(s);
}

static int32_t c_sigcheck(uint32_t *a, struct k_task *c)
{
	uint16_t s = k_lock();
	uint32_t got = c->sig_recv & a[0];
	c->sig_recv &= ~got;
	k_unlock(s);
	return (int32_t)got;
}

static int32_t c_alloc(uint32_t *a, struct k_task *c)
{
	return (int32_t)k_alloc(a[0], a[1], (a[1] & MV_MEM_SHARED) ? 0 : (a[1] & MV_MEM_PROCESS) ? c->process : c->id);
}

static int32_t c_free(uint32_t *a, struct k_task *c)
{
	if (!a[0]) return 0;
	mv_tid_t o = k_mem_owner((void *)a[0]);
	if (o < 0) { kprintf("mv_free: task %d: %08x is not a block\n", c->id, a[0]); return MV_EINVAL; }
	if (o && o != c->id && k_find(o) && k_find(o)->process != c->process) {
		kprintf("mv_free: task %d: %08x belongs to task %d\n", c->id, a[0], o);
		return MV_EPERM;
	}
	k_free((void *)a[0]);
	return 0;
}

static int32_t c_realloc(uint32_t *a, struct k_task *c)
{
	return (int32_t)k_realloc((void *)a[0], a[1], c->id);
}

static int32_t c_memgive(uint32_t *a, struct k_task *c)
{
	mv_tid_t to = (mv_tid_t)a[1];
	if (to && (!k_find(to) || k_find(to)->state == T_DONE)) return MV_ESRCH;
	return k_mem_give((void *)a[0], to, c->id);
}

static int32_t c_meminfo(uint32_t *a, struct k_task *c)
{
	(void)c;
	struct mv_mem_info mi = { 0 };
	mi.size = sizeof mi;
	k_mem_info(&mi);
	k_vram_info(&mi);
	put_sized((void *)a[0], &mi, sizeof mi);
	return 0;
}

/* О15.6: the release build, written into AUTORUN.MVX by sdk/tools/mkrelease.sh (it finds the tag 'MVRB' + 0) */
static const volatile uint32_t rel_tag[2] = { 0x4D565242u, 0 };
static uint32_t boot_flags;             /* О28: MV_BOOT_SAFE, from the boot mailbox */
static uint32_t boot_sys;               /* О31: SYS_A..: the starter took this kernel from the card (os/start) */
static int32_t c_osinfo(uint32_t *a, struct k_task *c)
{
	(void)c;
	struct mv_os_info oi = { 0 };
	oi.size = sizeof oi;
	oi.version = K_VERSION;         /* 0.2: О15 (PLAN О15: each GitHub release 0.N + 1) */
	oi.release = rel_tag[1];
	oi.patch = K_PATCH;
	oi.boot_flags = boot_flags;
	oi.system = boot_sys;
	oi.cpu_hz = 25000000;           /* the TG68K clock (Ф2.3 PLL: cpu 25 MHz); OS-API 75 */
	const char *n = "Malvina OS";
	for (int i = 0; n[i]; i++) oi.name[i] = n[i];
	put_sized((void *)a[0], &oi, sizeof oi);
	return 0;
}

static int32_t c_debug(uint32_t *a, struct k_task *c)       /* (const char *): a line that does not tear */
{
	(void)c;
	return k_debug_line((const char *)a[0]);       /* MV_EAGAIN: no room yet, exec waits a tick */
}

/* (mv_tid_t p, uint64_t *us): the CPU time of process p (0: the caller's), its tasks ended or not, the caller's slice
 * so far too; no stack scan, no heap walk (mv_task_info's stack_used / mem_bytes: ~100 ms for libc's clock()) */
static int32_t c_proccpu(uint32_t *a, struct k_task *c)
{
	mv_tid_t p = a[0] ? (mv_tid_t)a[0] : c->process;
	uint64_t us = 0;
	int found = 0;
	for (int i = 0; i < K_TASKS; i++) {
		struct k_task *t = &tasks[i];
		if (t->state == T_FREE || t->process != p) continue;
		found = 1;
		us += t->cpu_us + (t == c ? SYS_US - switch_us : 0);
	}
	if (!found) return MV_ESRCH;
	if (a[1]) *(uint64_t *)a[1] = us;
	return 0;
}

static const k_fn calls[K_PORT_CREATE] = {
	[K_YIELD] = c_yield, [K_SPAWN] = c_spawn, [K_EXIT] = c_exit, [K_REAP] = c_reap, [K_KILL] = c_kill,
	[K_INFO] = c_info, [K_LIST] = c_list, [K_PRIORITY] = c_priority,
	[K_SIGALLOC] = c_sigalloc, [K_SIGFREE] = c_sigfree, [K_SIGNAL] = c_signal, [K_WAIT] = c_wait,
	[K_SIGCHECK] = c_sigcheck,
	[K_ALLOC] = c_alloc, [K_FREE] = c_free, [K_REALLOC] = c_realloc, [K_MEMGIVE] = c_memgive,
	[K_MEMINFO] = c_meminfo, [K_OSINFO] = c_osinfo, [K_DEBUG] = c_debug,
};

int32_t k_call(void)
{
	struct k_task *c = CUR;
	uint32_t n = c->ctx.d[0];
	uint32_t *a = (uint32_t *)(c->ctx.usp + 4);    /* above the return address of the exec stub */
	k_fn f = n < K_PORT_CREATE ? calls[n] : n <= K_CLOCKSET ? k_obj_calls[n - K_PORT_CREATE] : n == K_PEXIT ? c_pexit : n == K_DETACH ? c_detach : n == K_BOOTPIC ? c_bootpic : n == K_PROCCPU ? c_proccpu : n == K_BOOT ? c_boot : n == K_SHUTDOWN ? c_down : 0;
	int32_t r = f ? f(a, c) : MV_ENOSYS;
	if (c->state == T_RUN) {                /* waiting: whoever wakes it writes d0; ended: nothing */
		c->ctx.d[0] = (uint32_t)r;
		c->ctx.a[0] = (uint32_t)r;
	}
	return r;
}

/* ---- start: called by entry.S with interrupts masked */
extern char __bss_end[];

void k_main(void)
{
	struct k_pub *p = K_PUB;
	uint8_t *b = (uint8_t *)p;
	for (uint32_t i = 0; i < sizeof *p; i++) b[i] = 0;
	boot_flags = MV_BOOT_SAFEM == MV_BOOT_SAFEOK ? MV_BOOT_SAFE : 0;
	MV_BOOT_SAFEM = 0;                      /* this start only */
	boot_sys = (MV_BOOT_SYS & ~3u) == SYS_TOLD && (MV_BOOT_SYS & 3) <= SYS_B ? MV_BOOT_SYS & 3 : SYS_IMAGE;
	MV_BOOT_SYS = 0;
	p->version = K_PUB_VERSION;
	p->task_size = sizeof(struct k_task);
	p->tasks = tasks;
	p->ntasks = K_TASKS;
	p->time_lo_last = SYS_US;
	p->stage = "the kernel";
	k_mem_init(((uint32_t)__bss_end + 15) & ~15u, 0x400000);
	k_obj_init();
	kprintf("Malvina OS kernel %d.%d.%d: %d tasks, heap %d KB\n", K_VERSION >> 8, K_VERSION & 255, K_PATCH, K_TASKS, (0x400000 - (uint32_t)__bss_end) / 1024);
	if (boot_flags) kprintf("safe mode\n");
	if (boot_sys) kprintf("the system %c of SD2\n", (int)('A' + boot_sys - 1));
	mv_tid_t init = spawn(k_init_task, 0, 0, MV_PRI_NORMAL, "init", 0, 0);
	if (init > 0) k_find(init)->flags |= K_TF_SYSTEM;    /* correction 72: the system's (starts fs, wm, snd), not killed */
	SYS_IRQ_STAT = 0x3F;
	k_input_init();
	SYS_IRQ_MASK = IRQ_TIMER | IRQ_BLK | IRQ_INPUT | IRQ_VBL | IRQ_SND;   /* BLK: dos's fs task (О3); INPUT: wm (О4.3); VBL: the cursor (О4.5); SND: the mixer (О7.1); drv.c */
	if (FEAT(FEAT_MIDI | FEAT_SER)) { LINK_CTRL = 0x300; SYS_IRQ_MASK |= IRQ_LINK; }   /* О25 */
	SYS_TIMER = K_TICK_US;
	p->magic = K_PUB_MAGIC;
}
