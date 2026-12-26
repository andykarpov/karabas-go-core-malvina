/* О1 ktest: the kernel's tests, run as its first task (k_init_task). Every check prints one line;
 * the last one is "KTEST END <n> WRONG"; then init returns, the kernel halts ("KERNEL HALT 0").
 * Lines go through the kernel (__mv_kdebug), so tasks never tear each other's lines. */
#include <stdarg.h>
#include <stdio.h>
#include "exec.h"
#include "kernel.h"
#include "mv/hw.h"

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

/* О4: VIDEO.VRAM_BANK belongs to the task: set its own, then many switches (0: right) */
static int32_t own_bank(void *arg)
{
	uint16_t b = (uint16_t)(uint32_t)arg;
	VID_VRAM_BANK = b;
	int wrong = 0;
	for (int i = 0; i < 200; i++) { mv_yield(); if (VID_VRAM_BANK != b) wrong++; }
	return wrong;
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

/* ---- ports */
struct num_msg { struct mv_msg h; int32_t v; };
static int32_t echo_server(void *arg)
{
	(void)arg;
	mv_port_t *p = mv_port_create("echo");
	if (!p) return -1;
	int32_t n = 0;
	for (;;) {
		struct num_msg *m = (struct num_msg *)mv_msg_wait(p, MV_FOREVER);
		if (!m) return -2;
		if (m->h.type == 0) { mv_msg_reply(&m->h); return n; }
		m->v *= 2;
		n++;
		mv_msg_reply(&m->h);
	}
}
static mv_port_t *dead_port_target;
static int32_t leaves_messages(void *arg)
{
	struct num_msg *m = mv_alloc(sizeof *m, MV_MEM_CLEAR);          /* in a block of its own */
	struct num_msg sm = { { sizeof sm, 0, 1, 0, 0 }, 5 };          /* on its stack */
	m->h.size = sizeof *m;
	m->h.type = 1;
	mv_msg_put(dead_port_target, &m->h);
	mv_msg_put(dead_port_target, &sm.h);
	return (int32_t)arg;
}

/* ---- semaphores */
static mv_sem_t *sem;
static volatile int32_t shared;
static int32_t sem_worker(void *arg)
{
	for (int i = 0; i < (int)arg; i++) {
		if (mv_sem_obtain(sem, MV_FOREVER) < 0) return -1;
		int32_t v = shared;
		mv_yield();                     /* the others run here: only the lock keeps the count right */
		shared = v + 1;
		mv_sem_release(sem);
	}
	return 0;
}
static int32_t sem_holder_dies(void *arg) { (void)arg; mv_sem_obtain(sem, MV_FOREVER); mv_sleep_us(5000); return 0; }
static char sem_order[4];
static volatile int nsem;
static int32_t sem_waiter(void *arg)
{
	if (mv_sem_obtain(sem, MV_FOREVER) < 0) return -1;
	sem_order[nsem++] = (char)(int)arg;
	mv_sem_release(sem);
	return 0;
}

/* ---- timers, video memory of a task that ends */
static int32_t leaves_timers(void *arg)
{
	(void)arg;
	for (int i = 0; i < 5; i++) mv_timer_start(1000000, 1000000, 0);
	return mv_vram_alloc(65536, 0) == 0xFFFFFFFFu ? -1 : 0;
}

/* О61: a program that takes video memory blocks until refused, and keeps them until told */
static volatile int hog_n, hog_go;
static volatile uint32_t hog_us;        /* the longest call */
static int32_t vram_hog(void *arg)
{
	(void)arg;
	int n = 0;
	for (int on = 1; on && n < 2000; n += on) {
		uint32_t t = SYS_US;
		on = mv_vram_alloc(32, 0) != 0xFFFFFFFFu;
		t = SYS_US - t;
		if (t > hog_us) hog_us = t;
	}
	hog_n = n;
	while (!hog_go) mv_sleep_us(1000);
	return 0;
}

/* ---- a "driver": the kernel calls k_test_irq (os/kernel/drv.c) in every interrupt; this one signals a task from
 * supervisor mode (mv_signal through TRAP #0 in supervisor) after a number of ticks */
static volatile mv_tid_t drv_target;
static volatile int drv_ticks;
void k_test_irq(uint16_t st)
{
	if (drv_target && (st & IRQ_TIMER) && --drv_ticks == 0) {
		mv_signal(drv_target, 1u << 21);
		drv_target = 0;
	}
}

/* ---- a task waiting on a semaphore is not woken by a signal */
static int32_t sem_then_signal(void *arg)
{
	(void)arg;
	mv_wait(1u << 22, MV_FOREVER);          /* an earlier wait for the same bit, ended by the signal */
	return mv_sem_obtain(sem, MV_FOREVER);  /* 0: it got the semaphore (not the signal) */
}

/* ---- an equal-priority task wakes up while init has run alone for a while */
static volatile uint64_t eq_woke;
static int32_t eq_sleeper(void *arg) { (void)arg; mv_sleep_us(10000); eq_woke = mv_time_us(); return 0; }

/* ---- a high-priority task's wake-ups while another one allocates cleared megabytes */
static volatile uint32_t lat_max;
static volatile int lat_stop;
static int32_t lat_probe(void *arg)
{
	(void)arg;
	while (!lat_stop) {
		uint64_t t = mv_time_us();
		mv_sleep_us(2000);
		uint32_t late = (uint32_t)(mv_time_us() - t) - 2000;
		if (late > lat_max) lat_max = late;
	}
	return 0;
}

int32_t kv_check(void);                 /* kv.c, built by vbcc */

static uint32_t sram_free(void)
{
	struct mv_mem_info mi = { sizeof mi };
	mv_mem_info(&mi);
	return mi.sram_free;
}

/* ---- orphans: child processes of an ended process */
static int used_slots(void)
{
	int n = 0;
	for (int i = 0; i < K_TASKS; i++) if (K_PUB->tasks[i].state != 0) n++;
	return n;
}
static int32_t sleeper5(void *arg) { (void)arg; mv_sleep_us(5000); return 0; }
static int32_t orphan_maker(void *arg)
{
	(void)arg;
	spawn(sleeper5, 0, 0, "osleep", 1, 0);   /* still running when this process ends */
	spawn(sleeper5, 0, 0, "osleep", 1, 0);
	mv_tid_t q = spawn(ret42, 0, 0, "oquick", 1, 0);
	struct mv_task_info in = { sizeof in };
	while (mv_task_info(q, &in) == 0 && in.state != MV_TASK_DONE) mv_yield();   /* ended, never reaped */
	return 0;
}

/* О3.7: the OS image's memcpy / memmove / memset (os/kernel/string.S) against byte loops, every parity of
 * both ends, lengths 0-70 and large, guard bytes on both sides, the result; memmove over itself both ways */
#include <string.h>
static uint8_t sa[3000], sb[3000], sr[3000];
static void ref_move(volatile uint8_t *d, const volatile uint8_t *s, uint32_t n)
{
	if (d < s) for (uint32_t i = 0; i < n; i++) d[i] = s[i];
	else for (uint32_t i = n; i--; ) d[i] = s[i];
}
static void fill_pat(uint8_t *b, uint32_t n, uint32_t k) { for (uint32_t i = 0; i < n; i++) b[i] = (uint8_t)(i * 7 + k * 13 + 1); }
static int same(const uint8_t *a, const uint8_t *b, uint32_t n) { for (uint32_t i = 0; i < n; i++) if (a[i] != b[i]) return 0; return 1; }
static int string_tests(void)
{
	static const uint32_t lens[] = { 0, 1, 2, 3, 4, 5, 7, 15, 16, 17, 31, 32, 33, 47, 63, 64, 65, 70, 255, 1000, 2500 };
	int bad = 0;
	for (unsigned li = 0; li < sizeof lens / sizeof lens[0]; li++)
		for (uint32_t so = 0; so < 4; so++)
			for (uint32_t d0 = 0; d0 < 4; d0++) {
				uint32_t n = lens[li], k = li * 16 + so * 4 + d0, m = n + 128;   /* the bytes looked at */
				/* memcpy: sb gets sa's bytes at d0 .. d0 + n, nothing else changes */
				fill_pat(sa, m, k);
				fill_pat(sb, m, k + 99);
				for (uint32_t i = 0; i < m; i++) sr[i] = sb[i];
				ref_move(sr + 8 + d0, sa + 8 + so, n);
				if (memcpy(sb + 8 + d0, sa + 8 + so, n) != sb + 8 + d0 || !same(sb, sr, m)) bad |= 1;
				/* memset */
				for (uint32_t i = 0; i < m; i++) sr[i] = sb[i];
				for (uint32_t i = 0; i < n; i++) sr[8 + d0 + i] = (uint8_t)(0xA5 + k);
				if (memset(sb + 8 + d0, 0x1A5 + (int)k, n) != sb + 8 + d0 || !same(sb, sr, m)) bad |= 2;
				/* memmove inside one buffer, both ways */
				for (int dir = 0; dir < 2; dir++) {
					uint32_t from = 100 + (dir ? so : d0 + 5), to = 100 + (dir ? d0 + 5 : so);
					fill_pat(sa, m, k + 7);
					for (uint32_t i = 0; i < m; i++) sr[i] = sa[i];
					ref_move(sr + to, sr + from, n);
					if (memmove(sa + to, sa + from, n) != sa + to || !same(sa, sr, m)) bad |= 4;
				}
			}
	return bad;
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
	for (int i = 0; i < 15; i++) mv_signal_alloc();      /* up to bit 31 */
	mv_signal(mv_task_self(), 0x80000001u);
	check("wait: bit 31 + BREAK come back", (long)mv_wait(0x80000001u, 0), (long)0x80000001u);
	for (int i = 17; i < 32; i++) mv_signal_free(i);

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

	/* ports and messages */
	mv_tid_t es = spawn(echo_server, 0, 1, "echo", 0, 0);   /* higher: its port exists when spawn returns */
	mv_port_t *echo = mv_port_find("echo"), *rp = mv_port_create(0);
	check("port_find a public port", echo != 0 && rp != 0, 1);
	check("public names are unique", mv_port_create("echo") == 0, 1);
	struct num_msg m = { { sizeof m, rp, 1, 0, 0 }, 0 };
	int good = 0;
	for (int i = 1; i <= 100; i++) {
		m.v = i;
		mv_msg_put(echo, &m.h);
		struct mv_msg *back = mv_msg_wait(rp, 100000);
		if (back == &m.h && m.v == 2 * i && m.h.sender == mv_task_self()) good++;
	}
	check("100 messages there and back", good, 100);
	t0 = mv_time_us();
	check("msg_wait 5 ms: nothing", mv_msg_wait(rp, 5000) == 0, 1);
	check_range("msg_wait 5 ms (us)", (long)(mv_time_us() - t0), 5000, 7000);
	m.h.type = 0;
	mv_msg_put(echo, &m.h);
	check("echo server: messages served", join(es), 100);
	check("its port went with it", mv_port_find("echo") == 0, 1);
	check("a stale port: no signal", mv_port_signal(echo), 0);
	check("the quit message came back", mv_msg_get(rp) == &m.h, 1);
	dead_port_target = rp;
	check("messages of an ended task", join(spawn(leaves_messages, (void *)3, 0, "leaver", 1, 0)), 3);
	check("... are taken out of the port", mv_msg_get(rp) == 0, 1);
	mv_port_delete(rp);

	/* semaphores */
	sem = mv_sem_create();
	shared = 0;
	mv_tid_t w1 = spawn(sem_worker, (void *)100, 0, "w1", 0, 0), w2 = spawn(sem_worker, (void *)100, 0, "w2", 0, 0),
		 w3 = spawn(sem_worker, (void *)100, 0, "w3", 0, 0);
	join(w1); join(w2); join(w3);
	check("semaphore: 3 x 100 increments", shared, 300);
	check("obtain", mv_sem_obtain(sem, 0), 0);
	check("obtain again (nested)", mv_sem_obtain(sem, 0), 0);
	mv_sem_release(sem);
	mv_tid_t tw = spawn(sem_holder_dies, 0, 1, "tryer", 0, 0);   /* waits: we still hold it once */
	check("held: another task waits", (mv_task_info(tw, &in), in.state), MV_TASK_WAITING);
	mv_sem_release(sem);                    /* now it gets it, holds it 5 ms and ends */
	t0 = mv_time_us();
	check("obtain 1 ms while held: timeout", mv_sem_obtain(sem, 1000), MV_ETIMEDOUT);
	check("a holder that ends lets it go", mv_sem_obtain(sem, MV_FOREVER), 0);
	join(tw);
	nsem = 0;
	mv_tid_t lo = spawn(sem_waiter, (void *)'l', 1, "low", 0, 0), hi = spawn(sem_waiter, (void *)'h', 2, "high", 0, 0);
	mv_sem_release(sem);                    /* both wait: the higher one first */
	join(lo); join(hi);
	check("waiters by priority", sem_order[0] == 'h' && sem_order[1] == 'l', 1);
	mv_sem_delete(sem);
	check("a deleted semaphore", mv_sem_try(sem), MV_EINVAL);

	/* timers */
	t0 = mv_time_us();
	int32_t tm = mv_timer_start(10000, 0, 0);
	check("timer: one shot", mv_wait(MV_SIG_TIMER, 50000), MV_SIG_TIMER);
	check_range("timer 10 ms (us)", (long)(mv_time_us() - t0), 10000, 12000);
	tm = mv_timer_start(5000, 5000, 1u << 18);
	int ticks = 0;
	t0 = mv_time_us();
	for (uint64_t now2; (now2 = mv_time_us()) < t0 + 52000; )     /* due at 5, 10 .. 50 ms */
		if (mv_wait(1u << 18, (uint32_t)(t0 + 52000 - now2))) ticks++;
	mv_timer_stop(tm);
	check("timer every 5 ms in 52 ms", ticks, 10);
	check("stopped: no more", mv_wait(1u << 18, 12000), 0);
	join(spawn(leaves_timers, 0, 0, "timers", 1, 0));
	int32_t ids_t[64], nt2 = 0;
	while (nt2 < 64 && (ids_t[nt2] = mv_timer_start(1000000, 0, 1u << 19)) > 0) nt2++;
	check("timers of an ended task are free", nt2, 64);
	for (int i = 0; i < nt2; i++) mv_timer_stop(ids_t[i]);

	/* video memory */
	struct mv_mem_info vm0 = { sizeof vm0 }, vm1 = { sizeof vm1 };
	mv_mem_info(&vm0);
	uint32_t va = mv_vram_alloc(2000000, 0),   /* the next 3 MB would cross 4 MB */
		 vs1 = mv_vram_alloc(3 << 20, MV_VRAM_SURFACE), vs2 = mv_vram_alloc(3 << 20, MV_VRAM_SURFACE);
	check("vram: 32-byte aligned", ((va | vs1 | vs2) & 31) == 0 && va != 0xFFFFFFFFu, 1);
	check("vram: a surface in one 4 MB bank", vs1 >> 22 == (vs1 + (3 << 20) - 1) >> 22 && vs2 >> 22 == (vs2 + (3 << 20) - 1) >> 22, 1);
	mv_task_info(0, &in);
	check("vram: owned by the task", in.vram_bytes, (2000000 + 31) / 32 * 32 + 2 * (3 << 20));
	mv_vram_free(va); mv_vram_free(vs1); mv_vram_free(vs2);
	mv_mem_info(&vm1);
	check("vram: all free again", vm1.vram_free, vm0.vram_free);
	check("vram: 32 MB", vm1.vram_total, 32 << 20);

	/* О4: a block freed while the blitter runs is not given again until the blitter is idle */
	uint32_t vf = mv_vram_alloc(960000, MV_VRAM_SURFACE);
	while (BLT_STATUS & 1) ;
	BLT_DST = vf; BLT_DSTRIDE = 1600; BLT_W = 800; BLT_H = 600; BLT_COLOR = 0xFF123456u; BLT_CMD = 1;
	int busy = BLT_STATUS & 1;
	mv_vram_free(vf);
	uint32_t vg = mv_vram_alloc(960000, MV_VRAM_SURFACE);
	check("vram freed under a running blitter: not given again", busy && vg != vf, 1);
	mv_vram_free(vg);
	while (BLT_STATUS & 1) ;
	mv_mem_info(&vm1);
	check("  free once the blitter is idle", vm1.vram_free, vm0.vram_free);
	check("  then given again", (vg = mv_vram_alloc(960000, MV_VRAM_SURFACE)) == vf, 1);
	mv_vram_free(vg);

	/* О61: the last 64 blocks of the kernel's table are the system's */
	static uint32_t vsp[80];
	mv_tid_t hog = spawn(vram_hog, 0, 0, "vhog", 1, 0);
	for (int i = 0; i < 3000 && !hog_n; i++) mv_sleep_us(1000);
	int nsp = 0;
	while (nsp < 80 && (vsp[nsp] = mv_vram_alloc(32, 0)) != 0xFFFFFFFFu) nsp++;
	check("vram: a program takes hundreds of blocks, then is refused", hog_n > 400 && hog_n < 2000, 1);
	check("  the system still has its 64", nsp, 64);
	for (int i = 0; i < nsp; i++) mv_vram_free(vsp[i]);
	say("vram: %d blocks taken by a program, the longest call %d us\n", hog_n, (int)hog_us);
	uint32_t ht = SYS_US;
	hog_go = 1;
	join(hog);
	say("vram: the program ended in %d us\n", (int)(SYS_US - ht));
	mv_mem_info(&vm1);
	check("  all free again", vm1.vram_free, vm0.vram_free);

	/* О4: the CPU's window into video memory (VRAM_BANK) is per task */
	VID_VRAM_BANK = 5;
	mv_tid_t tb2 = spawn(own_bank, (void *)2, MV_PRI_NORMAL, "bank2", 0, 0), tb6 = spawn(own_bank, (void *)6, MV_PRI_NORMAL, "bank6", 0, 0);
	int wrong = 0;
	for (int i = 0; i < 200; i++) { mv_yield(); if (VID_VRAM_BANK != 5) wrong++; }
	check("VRAM_BANK per task: two tasks with their own, switching", join(tb2) + join(tb6) + wrong, 0);
	VID_VRAM_BANK = 0;
	check("  the blitter's lock is there (a system semaphore)", K_PUB->blit_sem != 0 && mv_sem_try(K_PUB->blit_sem) == 0, 1);
	mv_sem_release(K_PUB->blit_sem);

	/* the wall clock */
	int64_t now = mv_clock();
	check("clock: after 2026-01-01", now >= 1767225600LL, 1);
	check("clock_set", mv_clock_set(1800000000LL), 0);
	check_range("clock after the set", (long)(mv_clock() - 1800000000LL), 0, 1);
	check("clock_set before 2000: refused", mv_clock_set(100), MV_EINVAL);
	mv_clock_set(now);                   /* the MCU's clock is every core's: back as it was */
	check("memory: nothing leaked (objects)", sram_free(), free0);

	/* no lost wake-up: the signal (a timer, set in the tick) lands at every phase of mv_wait's call */
	int lost = 0;
	for (int d = 0; d < 180; d++) {          /* 70 us by steps of 0.4: the window is a few instructions wide, SYS_US too coarse */
		uint32_t i1 = K_PUB->irqs;
		while (K_PUB->irqs == i1) ;      /* a tick just came: the next is 1000 us away */
		uint32_t tt = SYS_US;
		mv_timer_start(500, 0, 1u << 23);    /* due at the next tick */
		while (SYS_US - tt < 1000u - 85) ;
		for (int k = d; k; k--) __asm__ volatile("");   /* subq + bne: 10-14 clocks */
		if (!mv_wait(1u << 23, 3000)) lost++;
	}
	check("no lost wake-ups (180 phases)", lost, 0);

	/* a signal does not wake a task that waits on a semaphore */
	sem = mv_sem_create();
	mv_sem_obtain(sem, 0);
	mv_tid_t ss = spawn(sem_then_signal, 0, 1, "semsig", 0, 0);   /* runs at once, waits for the bit */
	mv_signal(ss, 1u << 22);                /* it wakes (higher), then waits on the semaphore */
	mv_signal(ss, 1u << 22);                /* the same bit again: must not wake it now */
	mv_yield();
	check("signal while on a semaphore: still waits", (mv_task_info(ss, &in), in.state), MV_TASK_WAITING);
	mv_sem_release(sem);
	check("... then gets the semaphore", join(ss), 0);
	mv_sem_delete(sem);

	/* time slices after running alone */
	eq_woke = 0;
	mv_tid_t eq = spawn(eq_sleeper, 0, 0, "eq", 0, 0);
	mv_yield();                             /* it sleeps now */
	t0 = mv_time_us();
	while (mv_time_us() - t0 < 30000) ;     /* alone for 10 ms (slices run out), then shared */
	check_range("equal priority runs within a slice (us)", (long)(eq_woke - t0), 10000, 16500);
	join(eq);

	/* mv_signal from an interrupt handler (supervisor mode) */
	drv_ticks = 3;
	drv_target = mv_task_self();
	check("mv_signal from an interrupt handler", mv_wait(1u << 21, 20000), 1 << 21);

	/* explicit free, merging, realloc */
	struct mv_mem_info m0 = { sizeof m0 }, m1 = { sizeof m1 };
	mv_mem_info(&m0);
	char *b1 = mv_alloc(10000, 0), *b2 = mv_alloc(10000, 0), *b3 = mv_alloc(10000, 0);
	mv_free(b2);
	mv_free(b1);
	char *b4 = mv_alloc(19000, 0);          /* fits only where b1 + b2 were merged */
	check("free: neighbours merge (first fit)", b4 == b1, 1);
	mv_free(b4);
	char *x = mv_alloc(1000, 0), *y = mv_alloc(1000, 0), *z;
	for (int i = 0; i < 1000; i++) x[i] = (char)(i * 7);
	mv_free(y);
	check("realloc: grows in place", mv_realloc(x, 1800) == x, 1);
	check("realloc: shrinks in place", mv_realloc(x, 100) == x, 1);
	z = mv_alloc(100000, 0);
	char *x2 = mv_realloc(x, 200000);
	int same = x2 && x2 != x;
	for (int i = 0; i < 100 && same; i++) same = x2[i] == (char)(i * 7);
	check("realloc: moves, keeps the bytes", same, 1);
	mv_free(x2); mv_free(z); mv_free(b3);
	mv_mem_info(&m1);
	check("free: all back, one piece again", m1.sram_free == m0.sram_free && m1.sram_largest == m0.sram_largest, 1);

	/* priority change, signal bits, os info */
	nord = 0;
	mv_tid_t pl = spawn(mark, (void *)'P', -5, "prio", 0, 0);
	order[nord++] = 'I';
	mv_task_priority(pl, 5);                /* now above init: runs at once */
	order[nord++] = 'I';
	join(pl);
	check("task_priority: runs at once", order[0] == 'I' && order[1] == 'P' && order[2] == 'I', 1);
	int32_t b17 = mv_signal_alloc();
	mv_signal_free(b17);
	check("signal_free: the bit comes back", mv_signal_alloc() == b17, 1);
	struct mv_os_info oi = { sizeof oi };
	mv_os_info(&oi);
	check("os_info", oi.name[0] == 'M' && oi.name[8] == 'O' && oi.version == 0x001B, 1);   /* 0.27 */

	/* long work of one task does not hold a higher one (MV_MEM_CLEAR is done in user mode) */
	lat_max = 0; lat_stop = 0;
	mv_tid_t lp = spawn(lat_probe, 0, 10, "probe", 0, 0);
	for (int i = 0; i < 6; i++) { void *big = mv_alloc(512 * 1024, MV_MEM_CLEAR); mv_free(big); }
	lat_stop = 1;
	join(lp);
	check_range("wake-up late while 512 KB are cleared (us)", (long)lat_max, 0, 1500);

	/* the exec slots from vbcc code (pointer results in d0 / a0, 64 bits in d0:d1) */
	check("exec from vbcc", kv_check(), 0);

	/* orphans (О2): a process that ends without waiting for its child processes leaves no task slot behind */
	int base_used = used_slots();
	for (int r = 0; r < 50; r++) {
		mv_tid_t a = spawn(orphan_maker, 0, 0, "omaker", 1, 0);
		if (a < 0) { check("orphans: spawn failed in round", r, -1); break; }
		join(a);
	}
	mv_sleep_us(20000);                     /* the last sleepers end */
	check("orphans: no task slot left behind (50 rounds)", used_slots(), base_used);

	/* costs (printed, not checked) */
	t0 = mv_time_us();
	for (int i = 0; i < 1000; i++) mv_signal_check(0);
	uint32_t call_us = (uint32_t)(mv_time_us() - t0);
	uint32_t i0 = K_PUB->irqs, u0 = K_PUB->irq_us;
	mv_sleep_us(300000);                    /* the console ring empty: the tick only ticks */
	t0 = mv_time_us();
	while (mv_time_us() - t0 < 100000) ;
	uint32_t ni = K_PUB->irqs - i0, nu = K_PUB->irq_us - u0;
	t0 = mv_time_us();
	mv_tid_t sp = spawn(ret42, 0, 0, "cost", 0, 0);
	uint32_t spawn_us = (uint32_t)(mv_time_us() - t0);
	join(sp);
	say("COST kernel call %u.%u us, tick %u us (%u ticks in 100 ms: %u.%u %% of the CPU), spawn 16 KB %u us\n",
	    call_us / 1000, call_us % 1000 / 100, ni ? nu / ni : 0, ni, nu / 1000, nu % 1000 / 100, spawn_us);
	check("memcpy / memset / memmove of the OS image (string.S): 0 = all right", string_tests(), 0);
	{       /* О39: SYS.US read at its carry is 65536 us behind on the board (run.sh: --us-tear widens it): no wrap;
	         * mv_time_us never steps back nor jumps; 300 ms: four carries and more */
		uint64_t p = mv_time_us(), e = p + 300000;
		int bad = 0;
		while (p < e) {
			uint64_t q = mv_time_us();
			if (q < p || q - p > 50000) bad++;
			p = q;
		}
		check("time: torn SYS.US reads are no wraps (steps back / jumps + the kernel's high word)", bad + (long)K_PUB->time_hi, 0);
	}
	/* О2: 150 lines (6 KB, more than the kernel's console ring) at once: each must get out whole, at
	 * the console's pace (run.sh counts them and runs the emulator with the board's FIFO) */
	mv_signal(mv_task_self(), MV_SIG_BREAK);       /* a Ctrl+C pending while the lines wait for room */
	for (int i = 0; i < 150; i++) say("flood %03d .................................\n", i);
	check("console waits keep MV_SIG_BREAK", mv_signal_check(MV_SIG_BREAK), MV_SIG_BREAK);
	say("KTEST END %d WRONG\n", wrong);
	return 0;
}
