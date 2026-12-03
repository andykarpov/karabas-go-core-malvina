/* Malvina OS exec (О1): the slots that run in user mode without entering the kernel, and the waits
 * built on mv_wait (kernel/kernel.h). Slots of later steps answer MV_ENOSYS for now. */
#include "exec.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

int32_t __mv_reap(mv_tid_t t, int32_t *code);

mv_tid_t mv_task_self(void) { return K_PUB->cur->id; }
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

/* --- О1.4: ports, semaphores, video memory, libraries, timers, the clock */
mv_port_t *mv_port_create(const char *name) { (void)name; return 0; }
void mv_port_delete(mv_port_t *p) { (void)p; }
mv_port_t *mv_port_find(const char *name) { (void)name; return 0; }
uint32_t mv_port_signal(mv_port_t *p) { (void)p; return 0; }
void mv_msg_put(mv_port_t *p, struct mv_msg *m) { (void)p; (void)m; }
struct mv_msg *mv_msg_get(mv_port_t *p) { (void)p; return 0; }
void mv_msg_reply(struct mv_msg *m) { (void)m; }
struct mv_msg *mv_msg_wait(mv_port_t *p, uint32_t timeout_us) { (void)p; (void)timeout_us; return 0; }
mv_sem_t *mv_sem_create(void) { return 0; }
void mv_sem_delete(mv_sem_t *s) { (void)s; }
mv_err_t mv_sem_obtain(mv_sem_t *s, uint32_t timeout_us) { (void)s; (void)timeout_us; return MV_ENOSYS; }
mv_err_t mv_sem_try(mv_sem_t *s) { (void)s; return MV_ENOSYS; }
void mv_sem_release(mv_sem_t *s) { (void)s; }
uint32_t mv_vram_alloc(uint32_t size, uint32_t flags) { (void)size; (void)flags; return 0xFFFFFFFFu; }
void mv_vram_free(uint32_t addr) { (void)addr; }
mv_lib_t *mv_lib_open(const char *name, uint32_t slots) { (void)name; (void)slots; return 0; }
void *mv_lib_slot(mv_lib_t *l, uint32_t slot) { (void)l; (void)slot; return 0; }
void mv_lib_close(mv_lib_t *l) { (void)l; }
int32_t mv_timer_start(uint32_t us, uint32_t repeat_us, uint32_t mask) { (void)us; (void)repeat_us; (void)mask; return MV_ENOSYS; }
void mv_timer_stop(int32_t id) { (void)id; }
int64_t mv_clock(void) { return 0; }
mv_err_t mv_clock_set(int64_t t) { (void)t; return MV_ENOSYS; }
