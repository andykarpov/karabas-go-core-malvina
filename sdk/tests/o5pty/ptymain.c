/* О5.2 o5pty, the first task of the OS image, in the terminal program's place: it holds the master of
 * terminals (os/exec/stream.c, correction 55); the line discipline in one process, then programs
 * (tests/o5pty/ttyprog.c from the disk image) on the slave end as their 0-2. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "libs.h"
#include "fs.h"
#include "kernel.h"

void __mv_kdebug(const char *s);
mv_err_t __mv_fs_quit(void);
void __mv_stream_count(uint32_t *nobj, uint32_t *nends);
extern uint32_t __mv_pty_dropped;

static int bad;
static void say(const char *f, ...)
{
	char b[300];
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
static const char *vis(const char *s)   /* control characters seen */
{
	static char v[400];
	char *o = v;
	for (; *s && o < v + sizeof v - 5; s++) {
		uint8_t c = (uint8_t)*s;
		if (c == '\r') { *o++ = '\\'; *o++ = 'r'; }
		else if (c == '\n') { *o++ = '\\'; *o++ = 'n'; }
		else if (c == '\b') { *o++ = '\\'; *o++ = 'b'; }
		else if (c < 0x20) { *o++ = '^'; *o++ = (char)(c + 64); }
		else *o++ = (char)c;
	}
	*o = 0;
	return v;
}
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-52s %s  %s\n", what, vis(got), ok ? "ok" : "WRONG");
	if (!ok) { say("    want %s\n", vis(want)); bad++; }
}
static uint32_t sram_free(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m.sram_free; }
static long in_use(void) { uint32_t a, b; __mv_stream_count(&a, &b); return (long)(a * 1000 + b); }
static void put(int32_t m, const char *s) { mv_write(m, s, strlen(s)); }

/* what there is to read now (nonblocking), as a string */
static char got[12000];
static const char *now(int32_t fd)
{
	int32_t fl = mv_fcntl(fd, MV_F_GETFL, 0);
	mv_fcntl(fd, MV_F_SETFL, MV_O_NONBLOCK);
	int32_t n = 0, r;
	while (n < (int32_t)sizeof got - 1 && (r = mv_read(fd, got + n, (uint32_t)(sizeof got - 1 - n))) > 0) n += r;
	mv_fcntl(fd, MV_F_SETFL, fl);
	got[n] = 0;
	return got;
}
static const char *one(int32_t fd)      /* one nonblocking read */
{
	int32_t fl = mv_fcntl(fd, MV_F_GETFL, 0);
	mv_fcntl(fd, MV_F_SETFL, MV_O_NONBLOCK);
	int32_t r = mv_read(fd, got, 200);
	mv_fcntl(fd, MV_F_SETFL, fl);
	got[r > 0 ? r : 0] = 0;
	if (r == 0) strcpy(got, "<0>");
	if (r == MV_EAGAIN) strcpy(got, "<again>");
	return got;
}
/* the master's output until `want` bytes came or nothing for 300 ms */
static const char *until(int32_t m, uint32_t want)
{
	uint32_t n = 0;
	while (n < want && n < sizeof got - 1) {
		struct mv_pollfd p = { m, MV_POLL_IN, 0 };
		if (mv_poll(&p, 1, 300000) != 1 || !(p.revents & MV_POLL_IN)) break;
		int32_t r = mv_read(m, got + n, (uint32_t)(sizeof got - 1 - n));
		if (r <= 0) break;
		n += (uint32_t)r;
	}
	got[n] = 0;
	return got;
}
static void mode(int32_t s, uint32_t md, mv_tid_t fg)
{
	struct mv_tty t = { sizeof t };
	mv_tty_get(s, &t);
	t.mode = md;
	t.fg_process = (uint32_t)fg;
	mv_tty_set(s, &t);
}

static mv_tid_t prog(const char *a1, int32_t s)
{
	const char *av[] = { "ttyprog", a1, 0 };
	struct mv_exec x = { sizeof x, "/disk/ttyprog.mvx", av, 0, 0, { s, s, s }, 0, MV_PRI_NORMAL, { 0 } };
	return mv_exec(&x);
}
static int32_t reap(mv_tid_t c)
{
	int32_t code = -1000;
	return c >= 0 && mv_proc_wait(c, &code, 3000000) == c ? code : -1000;
}

#define ALL (MV_TTY_ECHO | MV_TTY_CANON | MV_TTY_SIGNALS | MV_TTY_CRLF)

int32_t k_init_task(void *arg)
{
	(void)arg;
	int32_t m, s;
	char b[300];
	mv_tid_t me = K_PUB->cur->process;
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	check("the fs task starts", __mv_fs_start(), 0);
	uint32_t m0 = sram_free();

	check("mv_pty_open", mv_pty_open(&m, &s), 0);
	check("  numbers 3, 4", m * 100 + s, 304);
	check("isatty: the slave 1, the master 0", mv_isatty(s) * 10 + mv_isatty(m), 10);
	struct mv_stat st = { sizeof st };
	check("fstat: a character device", mv_fstat(s, &st) == 0 && (st.mode & MV_S_IFMT) == MV_S_IFCHR, 1);
	int64_t pos;
	check("seek: MV_ESPIPE", mv_seek(m, 0, MV_SEEK_SET, &pos), MV_ESPIPE);
	struct mv_tty t = { sizeof t };
	check("mv_tty_get: all four modes, 80x25, no fg", mv_tty_get(s, &t) == 0 && t.mode == ALL && t.cols == 80 && t.rows == 25 && !t.fg_process, 1);
	check("mv_tty_get of the console: MV_ENOTTY", mv_tty_get(1, &t), MV_ENOTTY);
	int32_t p[2];
	mv_pipe(p);
	check("mv_tty_get of a pipe: MV_ENOTTY", mv_tty_get(p[0], &t), MV_ENOTTY);
	mv_close(p[0]); mv_close(p[1]);
	check("F_GETFL: read and write", mv_fcntl(s, MV_F_GETFL, 0), MV_O_RDWR);

	/* the line discipline: canonical, echo, CRLF */
	put(m, "ab\x7f" "c\r");
	check_s("Backspace, Enter: the line", one(s), "ac\n");
	check_s("  the echo", now(m), "ab\b \bc\r\n");
	put(m, "x\xd0\xb4\x7fy\r");
	check_s("Backspace takes a whole UTF-8 character", one(s), "xy\n");
	now(m);
	put(m, "abc\x15" "d\r");
	check_s("Ctrl+U", one(s), "d\n");
	put(m, "one two  \x17" "x\r");
	check_s("Ctrl+W", one(s), "one x\n");
	now(m);
	put(m, "1\r2\r");
	check_s("a read gives one line", one(s), "1\n");
	check_s("  then the next", one(s), "2\n");
	put(m, "abcdef\r");
	check("a short read: its piece", mv_read(s, b, 3), 3);
	check_s("  the rest of the line", one(s), "def\n");
	put(m, "\x04");
	check_s("Ctrl+D on an empty line: 0", one(s), "<0>");
	put(m, "z\x04");
	check_s("Ctrl+D in a line: the line, no newline", one(s), "z");
	check_s("  the end is not sticky", one(s), "<again>");
	put(m, "ab");
	struct mv_pollfd pf = { s, MV_POLL_IN, 0 };
	check("poll: a line being edited is not ready", mv_poll(&pf, 1, 0), 0);
	put(m, "\r");
	check("  Enter: ready", mv_poll(&pf, 1, 0) * 100 + pf.revents, 100 + MV_POLL_IN);
	one(s);
	now(m);

	mode(s, ALL & ~MV_TTY_ECHO, 0);
	put(m, "q\r");
	check_s("no echo: nothing to the master", one(m), "<again>");
	check_s("  the line still", one(s), "q\n");
	mode(s, ALL & ~MV_TTY_CRLF, 0);
	check("no CRLF: the slave's write", mv_write(s, "a\nb", 3), 3);
	check_s("  as it is", now(m), "a\nb");
	mode(s, ALL, 0);
	check("CRLF: the program's bytes counted", mv_write(s, "a\nb\n", 4), 4);
	check_s("  \\n -> \\r\\n", now(m), "a\r\nb\r\n");
	mode(s, 0, 0);
	put(m, "x\x7f\x03\x04\r");
	check_s("raw: every byte as it is", now(s), "x\x7f\x03\x04\r");
	check("  Ctrl+C no signal", mv_wait(MV_SIG_BREAK, 0), 0);
	mode(s, ALL, 0);
	put(m, "pend");
	mode(s, MV_TTY_ECHO, 0);
	check_s("canonical off: the edited line goes on", now(s), "pend");
	mode(s, ALL, me);
	now(m);
	put(m, "abc\x03");
	check("Ctrl+C: MV_SIG_BREAK to fg_process", mv_wait(MV_SIG_BREAK, 0), MV_SIG_BREAK);
	check_s("  echo", now(m), "abc^C\r\n");
	put(m, "\r");
	check_s("  the line dropped", one(s), "\n");
	mode(s, ALL, 0);
	now(m);

	/* the master never waits */
	mode(s, 0, 0);
	uint32_t d0 = __mv_pty_dropped;
	uint64_t t0 = mv_time_us();
	static char big[10000];
	memset(big, 'k', sizeof big);
	check("10000 keys, nobody reads: all taken", mv_write(m, big, sizeof big), 10000);
	say("cost: 10000 keys to the master %lu us\n", (unsigned long)(mv_time_us() - t0));
	check("  what did not fit dropped", (long)(__mv_pty_dropped - d0), 10000 - 4096);
	check("  the slave reads the ring", (long)strlen(now(s)), 4096);
	mode(s, ALL, 0);
	mv_fcntl(s, MV_F_SETFL, MV_O_NONBLOCK);
	check("the slave fills the output", mv_write(s, big, 4096), 4096);
	check("  more: MV_EAGAIN", mv_write(s, big, 1), MV_EAGAIN);
	mv_fcntl(s, MV_F_SETFL, 0);
	d0 = __mv_pty_dropped;
	check("keys with the output full: taken", mv_write(m, "hi\r", 3), 3);
	check("  their echo dropped", (long)(__mv_pty_dropped - d0), 4);
	check_s("  the line still", one(s), "hi\n");
	check("  the output: as the slave wrote it", (long)strlen(now(m)), 4096);

	/* the size: the master's; the mode: the slave's */
	mode(s, ALL, me);
	t.size = sizeof t;
	mv_tty_get(m, &t);
	t.cols = 100; t.rows = 30; t.mode = 0;
	check("the master sets 100x30", mv_tty_set(m, &t), 0);
	check("  MV_SIG_WINCH to fg_process", mv_wait(MV_SIG_WINCH, 0), MV_SIG_WINCH);
	mv_tty_get(s, &t);
	check("  the slave sees it; the mode kept", t.cols * 1000 + t.rows + (t.mode == ALL) * 100000, 100030 + 100000);
	check("  the same size again: no signal", mv_tty_set(m, &t) == 0 && mv_wait(MV_SIG_WINCH, 0) == 0, 1);
	t.cols = 40; t.mode = ALL;
	mv_tty_set(s, &t);
	mv_tty_get(s, &t);
	check("the slave cannot set the size", t.cols, 100);
	t.cols = 0;
	check("a size of 0: MV_EINVAL", mv_tty_set(m, &t), MV_EINVAL);
	mode(s, ALL, 0);

	/* the master closed */
	mode(s, ALL, me);
	check("close the master", mv_close(m), 0);
	check("  MV_SIG_BREAK to fg_process", mv_wait(MV_SIG_BREAK, 0), MV_SIG_BREAK);
	check("  the slave reads 0", mv_read(s, b, 10), 0);
	check("  writes MV_EPIPE", mv_write(s, "x", 1), MV_EPIPE);
	pf.fd = s; pf.events = MV_POLL_IN;
	check("  poll: MV_POLL_HUP", mv_poll(&pf, 1, 0) * 100 + pf.revents, 100 + MV_POLL_HUP);
	mv_close(s);
	check("nothing in use", in_use(), 0);
	mv_pty_open(&m, &s);
	mv_close(s);
	pf.fd = m;
	check("the slaves closed: the master's poll MV_POLL_HUP", mv_poll(&pf, 1, 0) * 100 + pf.revents, 100 + MV_POLL_HUP);
	check("  its read 0", mv_read(m, b, 10), 0);
	mv_close(m);
	int32_t ms[9], ss[9];
	for (int i = 0; i < 8; i++) mv_pty_open(&ms[i], &ss[i]);
	check("the 9th terminal: MV_ENFILE", mv_pty_open(&ms[8], &ss[8]), MV_ENFILE);
	for (int i = 0; i < 8; i++) { mv_close(ms[i]); mv_close(ss[i]); }
	check("nothing in use", in_use(), 0);

	/* programs on the slave */
	mv_pty_open(&m, &s);
	mv_tid_t c = prog("tty", s);
	check_s("a program: isatty of 0, 1, the size", (reap(c), until(m, 8)), "11 80x25");
	c = prog("libc", s);
	check_s("libc: termios, raw mode", until(m, 1), "?");
	put(m, "k");
	check_s("  no echo in raw, then poll / pipe / fcntl", until(m, 25), "L11 W80x25 raw:k P11 F1");
	check("  ends well", reap(c), 0);
	t.size = sizeof t;
	mv_tty_get(s, &t);
	check("  the modes back to all four; fg gone with it", (t.mode == ALL) * 10 + !t.fg_process, 11);
	c = prog("lines", s);
	put(m, "hello\r");
	check_s("lines: the echo and the program's line", until(m, 16), "hello\r\n[hello\r\n]");
	put(m, "\x04");
	check_s("  Ctrl+D", until(m, 3), "<0>");
	put(m, "\x04");
	until(m, 3);
	check("  ends well", reap(c), 0);
	c = prog("flood", s);
	uint32_t n = 0, cr = 0;
	for (;;) {
		const char *g = until(m, 1);
		if (!*g) break;
		for (; *g; g++) { n++; cr += *g == '\r'; }
	}
	check("flood: 10000 bytes through a 4 KB ring, \\n -> \\r\\n", (long)n, 10200);
	check("  200 CR", (long)cr, 200);
	check("  ends well", reap(c), 0);
	c = prog("winch", s);
	check_s("winch: ready", until(m, 1), "r");
	t.size = sizeof t;
	mv_tty_get(m, &t);
	t.cols = 120; t.rows = 40;
	mv_tty_set(m, &t);
	check_s("  the program sees the new size", until(m, 6), "120x40");
	check("  ends well", reap(c), 0);
	mv_close(s);                            /* now the program holds the only slave */
	c = prog("hup", s);
	check("hup: an end the parent closed: MV_EBADF", c, MV_EBADF);
	mv_close(m);
	mv_pty_open(&m, &s);
	c = prog("hup", s);
	mv_close(s);
	check_s("hup: ready", until(m, 1), "r");
	mv_sleep_us(20000);                     /* it waits in its read */
	mv_close(m);
	check("  the terminal closed: MV_EINTR, 0, MV_EPIPE", reap(c), 0);
	mv_pty_open(&m, &s);
	c = prog("lines", s);
	mv_close(s);
	put(m, "a\r");
	until(m, 10);
	mv_task_kill(c);
	reap(c);
	pf.fd = m; pf.events = MV_POLL_IN;
	check("its program killed: the master's poll MV_POLL_HUP", mv_poll(&pf, 1, 100000) * 100 + (pf.revents & MV_POLL_HUP), 100 + MV_POLL_HUP);
	mv_close(m);

	mv_sleep_us(30000);
	check("nothing in use", in_use(), 0);
	say("memory: %ld bytes less than after fs started\n", (long)m0 - (long)sram_free());
	check("memory back", (long)m0 - (long)sram_free() <= 0, 1);
	check("fs ends", __mv_fs_quit(), 0);
	say("O5PTY END %d WRONG\n", bad);
	return bad;
}
