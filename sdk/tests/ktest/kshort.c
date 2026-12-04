/* О1 kshort: the kernel on TG68K (src/sim/soc/run_soc.sh kernel), a few milliseconds of machine time:
 * TRAP #0 calls, task switches, a tick that comes in user mode and in the idle stop, a timed wait,
 * an exception that ends a process, mv_signal from an interrupt handler. No printf (slow in the
 * simulation): fixed lines through the kernel. The emulator runs the same file: outputs must match. */
#include "exec.h"
#include "kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
static int wrong;

static void check(const char *what, int ok)
{
	__mv_kdebug(what);
	__mv_kdebug(ok ? " ok\n" : " WRONG\n");
	if (!ok) wrong++;
}

static mv_tid_t spawn(int32_t (*fn)(void *), void *arg, int pri, int process)
{
	struct mv_spawn sp = { sizeof sp, fn, arg, 1024, (int8_t)pri, { (uint8_t)process, 0, 0 }, "t" };
	return mv_task_spawn(&sp);
}

static int32_t join(mv_tid_t t)
{
	int32_t code = -999;
	int32_t r = mv_task_wait(t, &code, MV_FOREVER);
	return r < 0 ? r : code;
}

static volatile mv_tid_t peer;
static int32_t pong(void *arg)
{
	int32_t n = 0;
	peer = mv_task_self();
	for (int i = 0; i < 5; i++) {
		if (!mv_wait(1u << 16, 100000)) break;
		n++;
		mv_signal((mv_tid_t)arg, 1u << 16);
	}
	return n;
}

static int32_t bad(void *arg) { (void)arg; __asm__ volatile("illegal"); return 0; }

static volatile mv_tid_t drv_target;
static volatile int drv_ticks;
void k_driver_irq(uint16_t st)
{
	if (drv_target && (st & IRQ_TIMER) && --drv_ticks == 0) {
		mv_signal(drv_target, 1u << 21);
		drv_target = 0;
	}
}

static volatile uint32_t spin;
static int32_t spinner(void *arg) { (void)arg; while (spin < 0x7FFFFFFF) spin++; return 0; }

int32_t k_init_task(void *arg)
{
	(void)arg;
	mv_signal_alloc();
	mv_tid_t p = spawn(pong, (void *)mv_task_self(), 0, 0);
	mv_yield();
	int n = 0;
	for (int i = 0; i < 5; i++) {
		mv_signal(peer, 1u << 16);
		if (!mv_wait(1u << 16, 100000)) break;
		n++;
	}
	check("signals: 5 rounds", n == 5 && join(p) == 5);
	uint32_t t0 = SYS_US;
	mv_sleep_us(2000);                      /* the idle stop, woken by ticks */
	uint32_t dt = SYS_US - t0;
	check("sleep 2 ms in the idle", dt >= 2000 && dt <= 3500);
	mv_tid_t s = spawn(spinner, 0, -1, 0);  /* busy below us: the tick comes in user mode */
	t0 = SYS_US;
	mv_sleep_us(2000);
	dt = SYS_US - t0;
	check("sleep 2 ms over a busy task", dt >= 2000 && dt <= 3500 && spin > 0);
	mv_task_kill(s);
	check("killed", join(s) == MV_EXIT_KILLED);
	check("illegal ends a process", join(spawn(bad, 0, 0, 1)) == (MV_EXIT_CRASHED | 4 << 16));
	drv_ticks = 2;
	drv_target = mv_task_self();
	check("mv_signal from an interrupt", mv_wait(1u << 21, 10000) == 1u << 21);
	void *m = mv_alloc(1000, MV_MEM_CLEAR);
	check("alloc", m && !((char *)m)[999]);
	mv_free(m);
	__mv_kdebug(wrong ? "KSHORT END WRONG\n" : "KSHORT END 0 WRONG\n");
	return 0;
}
