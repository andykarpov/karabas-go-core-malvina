/* О5.1 o5pipe, the first task of the OS image: pipes (os/exec/stream.c, correction 55) in one process,
 * between threads, and between processes the shell's way (tests/o5pipe/pipeprog.c from the disk image). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "libs.h"
#include "fs.h"

void __mv_kdebug(const char *s);
mv_err_t __mv_fs_quit(void);
void __mv_stream_count(uint32_t *npipes, uint32_t *nends);
extern uint32_t __mv_stream_wait_full;

static int bad;
static void say(const char *f, ...)
{
	char b[256];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-52s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-52s %s  %s\n", what, got, ok ? "ok" : "WRONG");
	if (!ok) { say("    want %s\n", want); bad++; }
}
static uint32_t sram_free(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m.sram_free; }
static long in_use(void) { uint32_t a, b; __mv_stream_count(&a, &b); return (long)(a * 1000 + b); }

static mv_tid_t prog(const char *a1, const char *a2, const char *a3, int32_t f0, int32_t f1)
{
	const char *av[] = { "pipeprog", a1, a2, a3, 0 };
	struct mv_exec x = { sizeof x, "/disk/pipeprog.mvx", av, 0, 0, { f0, f1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&x);
}
static int32_t reap(mv_tid_t c)
{
	int32_t code = -1000;
	return c >= 0 && mv_proc_wait(c, &code, 3000000) == c ? code : -1000;
}
static int32_t read_all(int32_t fd, char *to, uint32_t max)
{
	uint32_t n = 0;
	for (;;) {
		int32_t r = mv_read(fd, to + n, max - 1 - n);
		if (r < 0) return r;
		if (!r) break;
		n += (uint32_t)r;
	}
	to[n] = 0;
	return (int32_t)n;
}

/* threads */
static int32_t the_fd;
static mv_tid_t main_task;
static int32_t t_break(void *a) { (void)a; mv_sleep_us(30000); mv_signal(main_task, MV_SIG_BREAK); return 0; }
static int32_t t_kill(void *a) { mv_sleep_us(50000); mv_task_kill((mv_tid_t)(intptr_t)a); return 0; }
static uint64_t t_at;                   /* when a thread did its part */
static int32_t t_write(void *a) { (void)a; mv_sleep_us(30000); t_at = mv_time_us(); return mv_write(the_fd, "late", 4); }
static int32_t t_drain(void *a) { (void)a; static char x[200]; mv_sleep_us(30000); t_at = mv_time_us(); return mv_read(the_fd, x, sizeof x); }
static int32_t t_close(void *a) { (void)a; mv_sleep_us(30000); t_at = mv_time_us(); return mv_close(the_fd); }
#define NREAD 20
static int32_t got1[NREAD];
static int32_t t_read1(void *a)
{
	char c;
	got1[(intptr_t)a] = mv_read(the_fd, &c, 1) == 1 ? c : -1;
	return 0;
}
static mv_tid_t spawn(int32_t (*f)(void *), void *a)
{
	struct mv_spawn sp = { sizeof sp, f, a, 4096, MV_PRI_NORMAL, { 0 }, "t" };
	return mv_task_spawn(&sp);
}

static char big[10000];

int32_t k_init_task(void *arg)
{
	(void)arg;
	int32_t p[2], q[2], r;
	char b[64];
	main_task = mv_task_self();
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	check("before fs: mv_pipe (numbers here)", mv_pipe(p), 0);
	check("  the numbers after the console", p[0] * 100 + p[1], 304);
	mv_close(p[0]); mv_close(p[1]);
	check("the fs task starts", __mv_fs_start(), 0);
	check("nothing in use", in_use(), 0);
	uint32_t m0 = sram_free();

	/* one process */
	check("mv_pipe", mv_pipe(p), 0);
	check("  numbers 3, 4", p[0] * 100 + p[1], 304);
	int32_t f = mv_open("/disk/hello.txt", MV_O_RDONLY, 0);
	check("a file after it: 5", f, 5);
	check("write 3", mv_write(p[1], "abc", 3), 3);
	check("read 2", mv_read(p[0], b, 2), 2);
	check("read the rest", mv_read(p[0], b + 2, 10), 1);
	b[3] = 0;
	check_s("  the bytes", b, "abc");
	check("read on the writing end: MV_EBADF", mv_read(p[1], b, 1), MV_EBADF);
	check("write on the reading end: MV_EBADF", mv_write(p[0], b, 1), MV_EBADF);
	int64_t pos;
	check("seek: MV_ESPIPE", mv_seek(p[0], 0, MV_SEEK_SET, &pos), MV_ESPIPE);
	struct mv_stat st = { sizeof st };
	check("fstat: a FIFO", mv_fstat(p[0], &st) == 0 && (st.mode & MV_S_IFMT) == MV_S_IFIFO, 1);
	check("isatty: 0", mv_isatty(p[1]), 0);
	check("F_GETFL: read only", mv_fcntl(p[0], MV_F_GETFL, 0), MV_O_RDONLY);
	check("F_SETFL nonblock", mv_fcntl(p[0], MV_F_SETFL, MV_O_NONBLOCK), 0);
	check("  F_GETFL", mv_fcntl(p[0], MV_F_GETFL, 0), MV_O_RDONLY | MV_O_NONBLOCK);
	check("  empty: MV_EAGAIN", mv_read(p[0], b, 1), MV_EAGAIN);
	check("F_SETFD cloexec", mv_fcntl(p[1], MV_F_SETFD, MV_FD_CLOEXEC), 0);
	check("  F_GETFD", mv_fcntl(p[1], MV_F_GETFD, 0), MV_FD_CLOEXEC);
	check("fcntl of a file: F_GETFD 0", mv_fcntl(f, MV_F_GETFD, 0), 0);
	check("fcntl of nothing: MV_EBADF", mv_fcntl(20, MV_F_GETFD, 0), MV_EBADF);

	/* full, atomic, poll */
	mv_fcntl(p[1], MV_F_SETFL, MV_O_NONBLOCK);
	memset(big, 'x', sizeof big);
	check("4000 fit", mv_write(p[1], big, 4000), 4000);
	check("100 do not: MV_EAGAIN, nothing written", mv_write(p[1], big, 100), MV_EAGAIN);
	check("96 fit", mv_write(p[1], big, 96), 96);
	struct mv_pollfd pf[3] = { { p[0], MV_POLL_IN, 0 }, { p[1], MV_POLL_OUT, 0 }, { f, MV_POLL_IN, 0 } };
	check("poll: the reader and the file", mv_poll(pf, 3, 0), 2);
	check("  revents", pf[0].revents * 100 + pf[1].revents * 10 + pf[2].revents, MV_POLL_IN * 100 + MV_POLL_IN);
	check("read 4096", mv_read(p[0], big, sizeof big), 4096);
	check("poll: the writer only, at once", mv_poll(pf, 2, 1000000), 1);
	check("  revents", pf[0].revents * 100 + pf[1].revents, MV_POLL_OUT);
	pf[1].events = 0;
	uint64_t t0 = mv_time_us();
	check("poll for nothing: 0 after the time", mv_poll(pf, 2, 40000), 0);
	check("  after 40 ms", mv_time_us() - t0 >= 40000, 1);
	mv_fcntl(p[0], MV_F_SETFL, 0);
	mv_fcntl(p[1], MV_F_SETFL, 0);

	/* a blocked reader: a write wakes it; Ctrl+C ends the wait */
	the_fd = p[1];
	spawn(t_write, 0);
	check("a blocked read woken by a write", mv_read(p[0], b, sizeof b), 4);
	check("  at once", mv_time_us() - t_at < 5000, 1);
	check("fill it", mv_write(p[1], big, 4096), 4096);
	the_fd = p[0];
	spawn(t_drain, 0);
	check("a blocked write woken by a read", mv_write(p[1], big, 100), 100);
	check("  at once", mv_time_us() - t_at < 5000, 1);
	check("  the rest read", mv_read(p[0], big, sizeof big), 4096 - 200 + 100);
	the_fd = p[1];
	spawn(t_write, 0);
	pf[0].events = MV_POLL_IN;
	check("a blocked poll woken by a write", mv_poll(pf, 1, MV_FOREVER), 1);
	check("  at once, MV_POLL_IN", (mv_time_us() - t_at < 5000) * 100 + pf[0].revents, 100 + MV_POLL_IN);
	check("  the bytes", mv_read(p[0], b, sizeof b), 4);
	spawn(t_break, 0);
	check("MV_SIG_BREAK: MV_EINTR", mv_read(p[0], b, sizeof b), MV_EINTR);
	check("  and it stays for the program", mv_wait(MV_SIG_BREAK, 0), MV_SIG_BREAK);
	pf[0].events = MV_POLL_IN;
	spawn(t_break, 0);
	check("MV_SIG_BREAK in poll: MV_EINTR", mv_poll(pf, 1, MV_FOREVER), MV_EINTR);
	mv_wait(MV_SIG_BREAK, 0);

	/* more than the waits' table: all are served */
	the_fd = p[0];
	__mv_stream_wait_full = 0;
	for (int i = 0; i < NREAD; i++) { got1[i] = -2; spawn(t_read1, (void *)(intptr_t)i); }
	mv_sleep_us(20000);
	check("20 readers, 16 waits: some without one", __mv_stream_wait_full > 0, 1);
	check("20 bytes", mv_write(p[1], "abcdefghijklmnopqrst", 20), 20);
	for (int i = 0; i < 100; i++) {
		int all = 1;
		for (int k = 0; k < NREAD; k++) all &= got1[k] >= 0;
		if (all) break;
		mv_sleep_us(5000);
	}
	int sum = 0, ok = 1;
	for (int i = 0; i < NREAD; i++) { sum += got1[i]; ok &= got1[i] >= 'a' && got1[i] <= 't'; }
	check("  each got one byte", ok && sum == 20 * 'a' + 190, 1);
	mv_sleep_us(5000);

	/* dup, dup2, the ends' counts */
	int32_t d = mv_dup(p[1]);
	check("dup of the writing end: 6", d, 6);
	check("  not cloexec", mv_fcntl(d, MV_F_GETFD, 0), 0);
	check("close the first", mv_close(p[1]), 0);
	check("  a file now takes 4", r = mv_open("/disk/hello.txt", MV_O_RDONLY, 0), 4);
	mv_close(r);
	check("write through the copy", mv_write(d, "zz", 2), 2);
	check("dup2 of a file onto the copy", mv_dup2(f, d), d);
	check("  it is the file", mv_read(d, b, 5) == 5 && !memcmp(b, "hello", 5), 1);
	pf[0].fd = p[0]; pf[0].events = MV_POLL_IN;
	check("poll, no writer: data and MV_POLL_HUP", mv_poll(pf, 1, 0) * 100 + pf[0].revents, 100 + (MV_POLL_IN | MV_POLL_HUP));
	check("  the pipe: no writer, the rest then 0", mv_read(p[0], b, 10) * 10 + mv_read(p[0], b, 10), 20);
	check("  then MV_POLL_HUP only", mv_poll(pf, 1, MV_FOREVER) * 100 + pf[0].revents, 100 + MV_POLL_HUP);
	{                                       /* a writer closed by a thread wakes a blocked reader */
		int32_t w[2];
		mv_pipe(w);
		the_fd = w[1];
		spawn(t_close, 0);
		check("a blocked read woken by the last close: 0", mv_read(w[0], b, sizeof b), 0);
		check("  at once", mv_time_us() - t_at < 5000, 1);
		mv_close(w[0]);
	}
	check("dup2 of the reader onto the file's copy", mv_dup2(p[0], d), d);
	check("  closed: the end, then nothing", mv_close(d) == 0 && mv_close(d) == MV_EBADF, 1);
	check("close twice", mv_close(p[0]) * 10 + mv_close(p[0]), MV_EBADF);
	check("no pipe left", in_use(), 0);

	/* no reader */
	mv_pipe(p);
	mv_close(p[0]);
	check("write, no reader: MV_EPIPE", mv_write(p[1], "a", 1), MV_EPIPE);
	pf[0].fd = p[1]; pf[0].events = MV_POLL_OUT;
	check("  poll: MV_POLL_OUT | MV_POLL_HUP", mv_poll(pf, 1, 0) * 100 + pf[0].revents, 100 + (MV_POLL_OUT | MV_POLL_HUP));
	mv_close(p[1]);

	/* the shell's way: w | count | (here) */
	mv_pipe(p);
	mv_pipe(q);
	mv_tid_t c1 = prog("w", "10000", "y", -1, p[1]);
	mv_tid_t c2 = prog("count", 0, 0, p[0], q[1]);
	check("two programs start", c1 > 0 && c2 > 0, 1);
	mv_close(p[0]); mv_close(p[1]); mv_close(q[1]);
	check("w 10000 | count", read_all(q[0], b, sizeof b), 5);
	check_s("  the count", b, "10000");
	check("  both end well", reap(c1) * 10 + reap(c2), 0);
	mv_close(q[0]);
	check("no pipe left", in_use(), 0);

	/* a big write in one call to a program that counts */
	mv_pipe(p);
	mv_pipe(q);
	c2 = prog("count", 0, 0, p[0], q[1]);
	mv_close(p[0]); mv_close(q[1]);
	check("10000 bytes in one write", mv_write(p[1], big, sizeof big), (long)sizeof big);
	mv_close(p[1]);
	read_all(q[0], b, sizeof b);
	check_s("  counted", b, "10000");
	check("  ends well", reap(c2), 0);
	mv_close(q[0]);

	/* pipes are no terminals */
	mv_pipe(q);
	c2 = prog("tty", 0, 0, q[0], q[1]);
	mv_close(q[1]);
	read_all(q[0], b, sizeof b);
	check_s("a program's isatty of its pipes", b, "00");
	reap(c2);
	mv_close(q[0]);

	/* a writer killed: its reader wakes with 0 */
	mv_pipe(q);
	c1 = prog("hold", 0, 0, -1, q[1]);
	mv_close(q[1]);
	check("hold: ok", mv_read(q[0], b, 2), 2);
	spawn(t_kill, (void *)(intptr_t)c1);
	t0 = mv_time_us();
	check("the writer killed: read 0", mv_read(q[0], b, sizeof b), 0);
	check("  within 100 ms", mv_time_us() - t0 < 100000, 1);
	reap(c1);
	mv_close(q[0]);

	/* a writer blocked on a full pipe: its reader killed, it wakes with MV_EPIPE */
	mv_pipe(q);
	c1 = prog("hold", 0, 0, q[0], -1);
	mv_close(q[0]);
	check("full", mv_write(q[1], big, 4096), 4096);
	spawn(t_kill, (void *)(intptr_t)c1);
	t0 = mv_time_us();
	check("blocked, the reader killed: MV_EPIPE", mv_write(q[1], big, 100), MV_EPIPE);
	check("  within 100 ms", mv_time_us() - t0 < 100000, 1);
	reap(c1);
	mv_close(q[1]);

	/* a pipe outlives the program that made it */
	mv_pipe(q);
	c1 = prog("mk", 0, 0, -1, q[1]);
	mv_close(q[1]);
	check("the maker ends well", reap(c1), 0);
	read_all(q[0], b, sizeof b);
	check_s("  its grandchild counted after it", b, "3000");
	mv_close(q[0]);
	mv_sleep_us(30000);

	/* the ends of a dead program go with it */
	mv_pipe(q);
	c1 = prog("hold", 0, 0, q[0], q[1]);
	mv_close(q[0]);
	mv_sleep_us(20000);
	mv_task_kill(c1);
	reap(c1);
	check("its reader killed: MV_EPIPE", mv_write(q[1], "a", 1), MV_EPIPE);
	mv_close(q[1]);
	check("an end that is not: mv_exec MV_EBADF", prog("tty", 0, 0, 9, 1), MV_EBADF);

	mv_close(f);
	mv_sleep_us(20000);
	check("no pipe left", in_use(), 0);
	say("memory: %ld bytes less than after fs started\n", (long)m0 - (long)sram_free());
	check("memory back", (long)m0 - (long)sram_free() <= 0, 1);
	check("fs ends", __mv_fs_quit(), 0);
	say("O5PIPE END %d WRONG\n", bad);
	return bad;
}
