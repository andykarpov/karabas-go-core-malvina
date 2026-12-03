/* О1 ktest: the kernel's tests, run as its first task (k_init_task). Every check prints one line;
 * the last one is "KTEST END <n> WRONG"; then init returns, the kernel halts ("KERNEL HALT 0").
 * Lines go through the kernel (__mv_kdebug), so tasks never tear each other's lines. */
#include <stdarg.h>
#include <stdio.h>
#include "exec.h"
#include "kernel.h"

void __mv_kdebug(const char *s);
static int wrong;

static void say(const char *f, ...)
{
	char b[160];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}

static void check(const char *what, long got, long want)
{
	say("%-34s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) wrong++;
}

static void check_range(const char *what, long got, long lo, long hi)
{
	int ok = got >= lo && got <= hi;
	say("%-34s %10ld  %ld..%ld  %s\n", what, got, lo, hi, ok ? "ok" : "WRONG");
	if (!ok) wrong++;
}

static mv_tid_t spawn(int32_t (*fn)(void *), void *arg, int pri, const char *name, int process, uint32_t stack)
{
	struct mv_spawn sp = { sizeof sp, fn, arg, stack, (int8_t)pri, { (uint8_t)process, 0, 0 }, name };
	return mv_task_spawn(&sp);
}

static int32_t join(mv_tid_t t)
{
	int32_t code = -999;
	int32_t r = mv_task_wait(t, &code, MV_FOREVER);
	return r < 0 ? r : code;
}

/* ---- ping-pong with signals */
#define ROUNDS 500
static volatile mv_tid_t peer;
static int32_t pong(void *arg)
{
	mv_tid_t a = (mv_tid_t)arg;
	int32_t bit = mv_signal_alloc(), n = 0;
	peer = mv_task_self();
	for (int i = 0; i < ROUNDS; i++) {
		if (!mv_wait(1u << bit, 1000000)) break;
		n++;
		mv_signal(a, 1u << 16);
	}
	return n;
}

/* ---- order of priorities */
static char order[8];
static volatile int nord;
static int32_t mark(void *arg) { order[nord++] = (char)(int)arg; return 0; }

/* ---- round robin */
static volatile uint32_t rr_cnt[2];
static int32_t spinner(void *arg)
{
	int me = (int)arg, other = 1 - me;
	uint32_t seen = rr_cnt[other], changes = 0;
	uint64_t end = mv_time_us() + 50000;
	while (mv_time_us() < end) {
		rr_cnt[me]++;
		if (rr_cnt[other] != seen) { seen = rr_cnt[other]; changes++; }
	}
	return (int32_t)changes;
}

/* ---- task wait */
static int32_t ret42(void *arg) { (void)arg; return 42; }
static int32_t sleep50(void *arg) { (void)arg; mv_sleep_us(50000); return 7; }
static int32_t sleeper(void *arg) { (void)arg; mv_wait(0x80000000u, MV_FOREVER); return 1; }

/* ---- crashes: each in a process of its own (a crash takes the whole process) */
static volatile mv_tid_t orphan;
static int32_t do_illegal(void *arg)
{
	(void)arg;
	orphan = spawn(sleeper, 0, 0, "thread", 0, 0);   /* a task of this process: must go with it */
	mv_yield();
	__asm__ volatile("illegal");
	return 0;
}
static int32_t do_overflow(void *arg)
{
	(void)arg;
	K_PUB->cur->stack[1] = 0;       /* as if the stack had run over the guard words */
	mv_yield();
	return 0;
}
static int32_t do_div0(void *arg) { volatile int z = 0; return 5 / z + (int)arg; }

/* ---- memory */
static int32_t hoarder(void *arg)
{
	(void)arg;
	char *a = mv_alloc(1000, 0), *b = mv_alloc(50000, MV_MEM_CLEAR), *c = mv_alloc(300, MV_MEM_ALIGN16);
	if (!a || !b || !c || ((uint32_t)c & 15) || b[49999]) return -1;
	for (int i = 0; i < 1000; i++) a[i] = (char)i;
	a = mv_realloc(a, 20000);
	for (int i = 0; i < 1000; i++) if (a[i] != (char)i) return -2;
	struct mv_task_info in = { sizeof in };
	mv_task_info(0, &in);
	return (int32_t)in.mem_bytes;    /* its stack + the three blocks; nothing freed */
}
static void *gift;
static int32_t taker(void *arg) { (void)arg; mv_wait(MV_SIG_BREAK, MV_FOREVER); return 0; }

/* ---- forbid */
static volatile uint32_t fb_cnt;
static volatile int fb_stop;
static int32_t counter(void *arg) { (void)arg; while (!fb_stop) fb_cnt++; return 0; }

/* ---- preemption by a timed wake-up */
static volatile uint64_t slept_at, woke_at;
static int32_t waker(void *arg) { (void)arg; slept_at = mv_time_us(); mv_sleep_us(5000); woke_at = mv_time_us(); return 0; }

/* ---- errno per task */
static int32_t errno9(void *arg) { (void)arg; *__mv_errno() = 9; mv_yield(); return *__mv_errno(); }

static uint32_t sram_free(void)
{
	struct mv_mem_info mi = { sizeof mi };
	mv_mem_info(&mi);
	return mi.sram_free;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	struct mv_task_info in = { sizeof in };
	mv_task_info(0, &in);
	check("init: id = process", in.id == in.process && in.id > 0, 1);
	check("init: running", in.state, MV_TASK_RUNNING);
	uint32_t free0 = sram_free();

	/* signals */
	int32_t bit = mv_signal_alloc();
	check("signal_alloc: first user bit", bit, 16);
	mv_tid_t p = spawn(pong, (void *)mv_task_self(), 0, "pong", 0, 0);
	mv_yield();
	int n = 0;
	for (int i = 0; i < ROUNDS; i++) {
		mv_signal(peer, 1u << 16);
		if (!mv_wait(1u << bit, 1000000)) break;
		n++;
	}
	check("ping-pong rounds", n, ROUNDS);
	check("ping-pong: pong's count", join(p), ROUNDS);
	check("wait: a pending signal at once", (mv_signal(mv_task_self(), 1u << 17), mv_wait(1u << 17, 0)), 1 << 17);
	check("signal_check: nothing", mv_signal_check(0xFFFF0000u), 0);

	/* priorities */
	nord = 0;
	mv_tid_t h = spawn(mark, (void *)'H', 5, "high", 0, 0);
	order[nord++] = 'I';
	mv_tid_t l = spawn(mark, (void *)'L', -5, "low", 0, 0);
	order[nord++] = 'I';
	join(h);
	join(l);
	order[nord] = 0;
	check("priority: high first, low last", order[0] == 'H' && order[1] == 'I' && order[2] == 'I' && order[3] == 'L', 1);

	/* round robin among equals */
	mv_tid_t s0 = spawn(spinner, (void *)0, 0, "spin0", 0, 0), s1 = spawn(spinner, (void *)1, 0, "spin1", 0, 0);
	int32_t c0 = join(s0), c1 = join(s1);
	check_range("round robin: switches seen by 0", c0, 3, 100);
	check_range("round robin: switches seen by 1", c1, 3, 100);

	/* time */
	uint64_t t0 = mv_time_us();
	mv_sleep_us(20000);
	check_range("sleep 20 ms (us)", (long)(mv_time_us() - t0), 20000, 22500);
	t0 = mv_time_us();
	check("wait with timeout: no signal", mv_wait(1u << 20, 5000), 0);
	check_range("wait 5 ms (us)", (long)(mv_time_us() - t0), 5000, 7500);

	/* task wait */
	mv_tid_t r = spawn(ret42, 0, 0, "ret42", 0, 0);
	check("task_wait: exit code", join(r), 42);
	check("task_wait again: gone", mv_task_wait(r, 0, 0), MV_ESRCH);
	r = spawn(sleep50, 0, 0, "sleep50", 0, 0);
	check("task_wait 10 ms: timeout", mv_task_wait(r, 0, 10000), MV_ETIMEDOUT);
	check("task_wait: then the code", join(r), 7);
	check("signal to an ended task", mv_signal(r, 1), MV_ESRCH);
	mv_tid_t r2 = spawn(ret42, 0, 0, "ret42", 0, 0);
	check("ids: a slot again, a new id", r2 != r && (r2 & 0xFF) == (r & 0xFF), 1);
	join(r2);

	/* kill */
	mv_tid_t k = spawn(sleeper, 0, 0, "victim", 0, 0);
	mv_yield();
	check("kill", mv_task_kill(k), 0);
	check("killed: exit code", join(k), MV_EXIT_KILLED);

	/* crashes */
	mv_tid_t c = spawn(do_illegal, 0, 0, "illegal", 1, 0);
	check("crash illegal: code", join(c), MV_EXIT_CRASHED | 4 << 16);
	check("crash: its thread is gone", mv_task_info(orphan, &in), MV_ESRCH);
	c = spawn(do_div0, 0, 0, "div0", 1, 0);
	check("crash div0: code", join(c), MV_EXIT_CRASHED | 5 << 16);
	c = spawn(do_overflow, 0, 0, "overflow", 1, 1024);
	check("stack guard: code", join(c), MV_EXIT_CRASHED);

	/* memory with owners */
	c = spawn(hoarder, 0, 0, "hoarder", 1, 4096);
	int32_t owned = join(c);
	check_range("memory: owned by the task", owned, 4096 + 20000 + 50000 + 300, 4096 + 20000 + 50000 + 300 + 64);
	check("memory: all back after its end", sram_free(), free0);
	gift = mv_alloc(10000, 0);
	mv_tid_t g = spawn(taker, 0, 0, "taker", 0, 0);
	check("mem_give", mv_mem_give(gift, g), 0);
	mv_signal(g, MV_SIG_BREAK);
	join(g);
	check("memory: a given block goes with the taker", sram_free(), free0);

	/* forbid */
	fb_stop = 0;
	fb_cnt = 0;
	mv_tid_t f = spawn(counter, 0, 0, "counter", 0, 0);
	mv_yield();
	mv_forbid();
	uint32_t before = fb_cnt;
	t0 = mv_time_us();
	while (mv_time_us() - t0 < 15000) ;
	uint32_t during = fb_cnt - before;
	mv_permit();
	t0 = mv_time_us();
	while (mv_time_us() - t0 < 15000) ;
	uint32_t after = fb_cnt;
	fb_stop = 1;
	join(f);
	check("forbid: no other task ran", during, 0);
	check("permit: it runs again", after > before, 1);

	/* a higher priority task wakes up and takes the CPU from a busy one */
	woke_at = 0;
	mv_tid_t w = spawn(waker, 0, 5, "waker", 0, 0);
	t0 = mv_time_us();
	while (mv_time_us() - t0 < 20000) ;     /* busy: only a preemption lets the waker run in time */
	check_range("wake-up latency (us)", (long)(woke_at - slept_at), 5000, 7000);
	check("woke while init was busy", woke_at > t0 && woke_at < t0 + 20000, 1);
	join(w);

	/* errno */
	*__mv_errno() = 5;
	mv_tid_t e = spawn(errno9, 0, 0, "errno", 0, 0);
	mv_yield();
	check("errno: the other task's", join(e), 9);
	check("errno: ours", *__mv_errno(), 5);

	/* list */
	uint32_t ids[K_TASKS];
	int32_t nt = mv_task_list(ids, K_TASKS);
	check("task_list: only init left", nt == 1 && (mv_tid_t)ids[0] == mv_task_self(), 1);
	check("memory: nothing leaked", sram_free(), free0);

	/* costs (printed, not checked) */
	t0 = mv_time_us();
	for (int i = 0; i < 1000; i++) mv_signal_check(0);
	uint32_t call_us = (uint32_t)(mv_time_us() - t0);
	uint32_t i0 = K_PUB->irqs, u0 = K_PUB->irq_us;
	t0 = mv_time_us();
	while (mv_time_us() - t0 < 100000) ;
	uint32_t ni = K_PUB->irqs - i0, nu = K_PUB->irq_us - u0;
	t0 = mv_time_us();
	mv_tid_t sp = spawn(ret42, 0, 0, "cost", 0, 0);
	uint32_t spawn_us = (uint32_t)(mv_time_us() - t0);
	join(sp);
	say("COST kernel call %u.%u us, tick %u us (%u ticks in 100 ms: %u.%u %% of the CPU), spawn 16 KB %u us\n",
	    call_us / 1000, call_us % 1000 / 100, ni ? nu / ni : 0, ni, nu / 1000, nu % 1000 / 100, spawn_us);
	say("KTEST END %d WRONG\n", wrong);
	return 0;
}
