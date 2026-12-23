/* Malvina OS exec (О1): the slots that run in user mode without entering the kernel, and the waits
 * built on mv_wait (kernel/kernel.h). mv_lib_*: libs.c, the dos part of processes: proc.c (О2). */
#include "exec.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

int32_t __mv_reap(mv_tid_t t, int32_t *code);

void *__mv_k_alloc(uint32_t size, uint32_t flags);
void __mv_fill(void *p, uint32_t value, uint32_t words);

mv_tid_t mv_task_self(void) { return K_PUB->cur->id; }

void __mv_pause_us(uint32_t us);
/* a line to the debug console; waits while the kernel's ring is full (kernel/kdebug.c) */
int32_t __mv_kdebug_try(const char *s);
void __mv_kdebug(const char *s)
{
	while (__mv_kdebug_try(s) == MV_EAGAIN) __mv_pause_us(1000);
}

/* exec's own short waits (the console ring, a library being loaded): a sleep that leaves every signal
 * alone, MV_SIG_BREAK included (mv_sleep_us would take it: a Ctrl+C lost inside printf). Bit 15 of
 * the OS's signals is never sent by the OS; if a program sends it, the pause just ends early. */
void __mv_pause_us(uint32_t us) { mv_wait(1u << 15, us); }
void __mv_stage(const char *s) { K_PUB->stage = s; }   /* О47: a constant text: what the start does now (kernel/diag.c); 0: started */

void *mv_alloc(uint32_t size, uint32_t flags)
{
	void *p = __mv_k_alloc(size, flags & ~MV_MEM_CLEAR);
	if (p && (flags & MV_MEM_CLEAR)) __mv_fill(p, 0, (size + 3) / 4);   /* here, preemptible */
	return p;
}
int32_t *__mv_errno(void) { return &K_PUB->cur->errno_; }

/* libc's block of the calling task's process: a field of the process's first task (os/libc/proc.c) */
void **__mv_proc_libc(void) { return &K_PUB->tasks[K_PUB->cur->process & 0xFF].libc; }

/* 64-bit time without the kernel: the kernel keeps the high word (every tick) */
uint64_t mv_time_us(void)
{
	uint32_t hi, last, lo;
	do {
		hi = K_PUB->time_hi;
		last = K_PUB->time_lo_last;
		lo = SYS_US;
	} while (hi != K_PUB->time_hi);
	if ((int32_t)(lo - last) < 0) lo += 0x10000;    /* О39: a read torn at the carry (task.c k_time) */
	if (lo < last) hi++;
	return (uint64_t)hi << 32 | lo;
}

/* Н1.3 (exec slot 51): the entropy pool raw (up to 32 bytes; the caller hashes it), stirred with the time of
 * the call; how many interrupts went into it */
uint32_t mv_entropy(void *buf, uint32_t n)
{
	uint32_t w[8], c;
	mv_forbid();
	for (int i = 0; i < 8; i++) w[i] = K_PUB->pool[i];
	c = K_PUB->pool_n;
	mv_permit();
	w[c & 7] ^= SYS_US;
	if (n > sizeof w) n = sizeof w;
	for (uint32_t i = 0; i < n; i++) ((uint8_t *)buf)[i] = ((const uint8_t *)w)[i];
	return c;
}

/* forbid: a counter the kernel reads before it switches (addq / subq on memory: one instruction) */
void mv_forbid(void) { K_PUB->forbid++; }

void mv_permit(void)
{
	if (--K_PUB->forbid == 0 && K_PUB->resched) mv_yield();
}

mv_err_t mv_sleep_us(uint32_t us)
{
	if (!us) return 0;
	return (mv_wait(MV_SIG_BREAK, us) & MV_SIG_BREAK) ? MV_EINTR : 0;
}

mv_err_t mv_task_wait(mv_tid_t t, int32_t *code, uint32_t timeout_us)
{
	uint64_t end = timeout_us == MV_FOREVER ? 0 : mv_time_us() + timeout_us;
	for (;;) {
		int32_t r = __mv_reap(t, code);
		if (r != MV_EAGAIN) return r;
		uint32_t left = MV_FOREVER;
		if (timeout_us != MV_FOREVER) {
			uint64_t now = mv_time_us();
			if (now >= end) return MV_ETIMEDOUT;
			left = (uint32_t)(end - now);
		}
		if (mv_wait(MV_SIG_CHILD | MV_SIG_BREAK, left) & MV_SIG_BREAK) return MV_EINTR;
	}
}

/* a message, waiting up to timeout_us; NULL: timeout or MV_SIG_BREAK */
struct mv_msg *mv_msg_wait(mv_port_t *p, uint32_t timeout_us)
{
	uint32_t mask = mv_port_signal(p);
	if (!mask) return 0;
	uint64_t end = timeout_us == MV_FOREVER ? 0 : mv_time_us() + timeout_us;
	for (;;) {
		struct mv_msg *m = mv_msg_get(p);
		if (m) return m;
		uint32_t left = MV_FOREVER;
		if (timeout_us != MV_FOREVER) {
			uint64_t now = mv_time_us();
			if (now >= end) return 0;
			left = (uint32_t)(end - now);
		}
		if (mv_wait(mask | MV_SIG_BREAK, left) & MV_SIG_BREAK) return 0;
	}
}

/* О25 (OS-API 93): the board and its core */
mv_err_t mv_hw_info(struct mv_hw_info *i)
{
	if (!i || i->size < sizeof *i) return MV_EINVAL;
	int old = (SYS_FEATURES & 0x8000) != 0;         /* a core before О25: the registers read FFFF */
	i->features = old ? 0 : SYS_FEATURES;
	i->board = old ? 0 : SYS_BOARD;
	for (int k = 0; k < 12; k++) i->build[k] = 0;
	if (!old) for (int k = 0; k < 4; k++) {
		uint16_t v = SYS_BUILD(k);
		i->build[2 * k] = (char)(v >> 8);
		i->build[2 * k + 1] = (char)v;
	}
	return 0;
}
