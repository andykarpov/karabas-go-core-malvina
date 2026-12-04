/* Malvina OS exec (О1): the slots that run in user mode without entering the kernel, and the waits
 * built on mv_wait (kernel/kernel.h). mv_lib_* come with the MVX2 loader (О2). */
#include "exec.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

int32_t __mv_reap(mv_tid_t t, int32_t *code);

void *__mv_k_alloc(uint32_t size, uint32_t flags);
void __mv_fill(void *p, uint32_t value, uint32_t words);

mv_tid_t mv_task_self(void) { return K_PUB->cur->id; }

void *mv_alloc(uint32_t size, uint32_t flags)
{
	void *p = __mv_k_alloc(size, flags & ~MV_MEM_CLEAR);
	if (p && (flags & MV_MEM_CLEAR)) __mv_fill(p, 0, (size + 3) / 4);   /* here, preemptible */
	return p;
}
int32_t *__mv_errno(void) { return &K_PUB->cur->errno_; }

/* 64-bit time without the kernel: the kernel keeps the high word (every tick) */
uint64_t mv_time_us(void)
{
	uint32_t hi, last, lo;
	do {
		hi = K_PUB->time_hi;
		last = K_PUB->time_lo_last;
		lo = SYS_US;
	} while (hi != K_PUB->time_hi);
	if (lo < last) hi++;
	return (uint64_t)hi << 32 | lo;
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

/* --- О2: libraries not bound at load */
mv_lib_t *mv_lib_open(const char *name, uint32_t slots) { (void)name; (void)slots; return 0; }
void *mv_lib_slot(mv_lib_t *l, uint32_t slot) { (void)l; (void)slot; return 0; }
void mv_lib_close(mv_lib_t *l) { (void)l; }
