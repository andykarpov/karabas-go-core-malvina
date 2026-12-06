/* О5.5 o5sh, the first task of the OS image: /disk/System/Bin/sh.mvx with the small programs of tool.c.
 * Part 1: sh -c and a script, their output through a file of /ram. Part 2: sh on a terminal (this task holds
 * the master, as apps/term/term.c does): the editor, Ctrl+C to a program, to a stubborn one (twice), to a loop
 * of the shell, background jobs, Ctrl+D, the terminal closed under a running program. Memory back after all. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "libs.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);

#define SH "/disk/System/Bin/sh.mvx"

static int bad;
static void say(const char *f, ...)
{
	char b[400];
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
static const char *vis(const char *s)
{
	static char v[1200];
	size_t n = 0;
	for (; *s && n < sizeof v - 6; s++) {
		if (*s == '\n') { v[n++] = '\\'; v[n++] = 'n'; }
		else if (*s == '\r') { v[n++] = '\\'; v[n++] = 'r'; }
		else if (*s == 27) { v[n++] = '\\'; v[n++] = 'e'; }
		else if ((unsigned char)*s < 32) n += (size_t)snprintf(v + n, 6, "^%c", *s + '@');
		else v[n++] = *s;
	}
	v[n] = 0;
	return v;
}
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-52s %s\n", what, ok ? "ok" : "WRONG");
	if (!ok) { say("   got  '%s'\n", vis(got)); say("   want '%s'\n", vis(want)); bad++; }
}
/* the free SRAM once the ends of dead processes are let go (os/exec/stream.c does it at the next call) */
static uint32_t sram_free(void)
{
	int32_t p[2];
	if (mv_pipe(p) == 0) { mv_close(p[0]); mv_close(p[1]); }
	struct mv_mem_info m = { sizeof m };
	mv_mem_info(&m);
	return m.sram_free;
}
static int32_t ends(mv_tid_t t, uint32_t us)
{
	int32_t code = -1000;
	return t >= 0 && mv_proc_wait(t, &code, us) == t ? code : -1000;
}
static int alive(mv_tid_t t)
{
	struct mv_task_info i;
	memset(&i, 0, sizeof i);
	i.size = sizeof i;
	return mv_task_info(t, &i) >= 0;
}
/* processes of this name alive */
static int count(const char *name)
{
	uint32_t ids[64];
	int32_t n = mv_task_list(ids, 64), k = 0;
	for (int32_t j = 0; j < n; j++) {
		struct mv_task_info i;
		memset(&i, 0, sizeof i);
		i.size = sizeof i;
		if (mv_task_info((mv_tid_t)ids[j], &i) >= 0 && i.state != MV_TASK_DONE && i.id == i.process && !strcmp(i.name, name)) k++;
	}
	return k;
}
static uint32_t most_stack;
static void stack_of(mv_tid_t t)
{
	struct mv_task_info i;
	memset(&i, 0, sizeof i);
	i.size = sizeof i;
	if (mv_task_info(t, &i) >= 0 && i.stack_used > most_stack) most_stack = i.stack_used;
}

/* ---------------------------------------------------------------- part 1: output through /ram/o */
static char out[6000];
static int32_t code;
static const char *run(const char *const *av)
{
	mv_unlink("/ram/o");
	int32_t f = mv_open("/ram/o", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	int32_t in = mv_open("/disk/empty.txt", MV_O_RDONLY, 0);
	struct mv_exec x = { sizeof x, SH, av, 0, "/disk", { in, f, f }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t t = mv_exec(&x);
	mv_close(f);
	mv_close(in);
	code = -1000;
	if (t >= 0) {
		for (int k = 0; k < 2000; k++) {
			stack_of(t);
			if (mv_proc_wait(t, &code, 10000) == t) break;
		}
	}
	f = mv_open("/ram/o", MV_O_RDONLY, 0);
	int32_t n = f >= 0 ? mv_read(f, out, sizeof out - 1) : 0;
	mv_close(f);
	out[n > 0 ? n : 0] = 0;
	return out;
}
static const char *shc(const char *text) { const char *av[] = { "sh", "-c", text, 0 }; return run(av); }
static void t1(const char *text, const char *want, int32_t want_code)
{
	char what[80];
	snprintf(what, sizeof what, "%.60s", vis(text));
	uint32_t m = sram_free();
	check_s(what, shc(text), want);
	mv_unlink("/ram/o");
	if (m != sram_free()) say("   memory %ld\n", (long)m - (long)sram_free());
	if (code != want_code) { say("   code %ld, want %ld  WRONG\n", (long)code, (long)want_code); bad++; }
}

/* ---------------------------------------------------------------- part 2: a terminal */
static int32_t M;
static char acc[65536];                  /* a session's output: the editor redraws its row at each key */
static size_t an;
static void put(const char *s) { mv_write(M, s, (uint32_t)strlen(s)); }
static void drain(uint32_t us)          /* what comes in us */
{
	uint64_t end = mv_time_us() + us;
	for (;;) {
		uint64_t now = mv_time_us();
		if (now >= end) break;
		struct mv_pollfd p = { M, MV_POLL_IN, 0 };
		if (mv_poll(&p, 1, (uint32_t)(end - now)) != 1 || !(p.revents & MV_POLL_IN)) break;
		int32_t r = mv_read(M, acc + an, (uint32_t)(sizeof acc - 1 - an));
		if (r <= 0) break;
		an += (size_t)r;
		acc[an] = 0;
	}
}
/* the first `want` after `from` (in 3 s), NULL */
static const char *expect(size_t from, const char *want)
{
	uint64_t end = mv_time_us() + 3000000;
	const char *p;
	while (!(p = strstr(acc + from, want))) {
		uint64_t now = mv_time_us();
		if (now >= end || an >= sizeof acc - 1) return 0;
		struct mv_pollfd q = { M, MV_POLL_IN, 0 };
		if (mv_poll(&q, 1, (uint32_t)(end - now)) != 1 || !(q.revents & MV_POLL_IN)) return 0;
		int32_t r = mv_read(M, acc + an, (uint32_t)(sizeof acc - 1 - an));
		if (r <= 0) return 0;
		an += (size_t)r;
		acc[an] = 0;
	}
	return p;
}
static size_t mark, pmark;               /* mark: where the last keys were typed; pmark: after the last new prompt */
static void typ(const char *keys) { mark = an; put(keys); }
static void see(const char *what, const char *want)
{
	int ok = expect(mark, want) != 0;
	say("%-52s %s\n", what, ok ? "ok" : "WRONG");
	if (!ok) { say("   want '%s' in\n", vis(want)); say("   '%s'\n", vis(acc + mark)); bad++; }
}
/* a new prompt: an empty line */
static const char PROMPT[] = "/disk>\033[0m \033[K";
static void prompt(const char *what)
{
	const char *p = expect(pmark, PROMPT);
	int n = 0;
	while (p) {                         /* the last of them (two lines at once give two) */
		n++;
		pmark = (size_t)(p - acc) + sizeof PROMPT - 1;
		drain(100000);
		p = strstr(acc + pmark, PROMPT);
	}
	if (n > 1) say("   (%d prompts)\n", n);
	p = n ? acc : 0;
	say("%-52s %s\n", what, p ? "ok" : "WRONG");
	if (!p) { say("   no new prompt in '%s'\n", vis(acc + pmark)); bad++; }
}
static mv_tid_t shell(void)
{
	int32_t s;
	if (mv_pty_open(&M, &s)) return -1;
	const char *av[] = { "sh", 0 };
	struct mv_exec x = { sizeof x, SH, av, 0, "/disk", { s, s, s }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t t = mv_exec(&x);
	struct mv_tty tt = { sizeof tt, 0, 0, 0, 0 };
	mv_tty_get(s, &tt);
	tt.fg_process = (uint32_t)t;
	mv_tty_set(s, &tt);
	mv_close(s);
	an = mark = pmark = 0;
	acc[0] = 0;
	return t;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	check("the fs task", __mv_fs_start(), 0);
	mv_sleep_us(50000);
	uint32_t m0 = sram_free();

	uint64_t t0 = mv_time_us();
	t1("true", "", 0);
	say("cost: sh -c true %lu us\n", (unsigned long)(mv_time_us() - t0));
	t0 = mv_time_us();
	t1("code 0", "", 0);
	say("cost: sh -c 'code 0' (one program) %lu us\n", (unsigned long)(mv_time_us() - t0));

	t1("echo hello   world", "hello world\n", 0);
	t1("echo -n a; echo b", "ab\n", 0);
	t1("echo a   b | cat | wc", "1 2 4\n", 0);
	t1("code 3; echo $?", "3\n", 0);
	t1("code 3", "", 3);
	t1("code 3 && echo no || echo yes", "yes\n", 0);
	t1("! code 3 && echo inverted", "inverted\n", 0);
	t1("for i in 1 2 3; do echo $i; done", "1\n2\n3\n", 0);
	t1("if code 1; then echo a; elif code 0; then echo b; else echo c; fi", "b\n", 0);
	t1("for x in a b; do while false; do echo no; done; echo $x; done", "a\nb\n", 0);
	t1("X=1; env1 X; export X; env1 X; Y=2 env1 Y; env1 Y; unset X; env1 X; echo $X.", "-\n1\n2\n-\n-\n.\n", 0);
	t1("a=1; a=$a$a; echo $a ${a}x", "11 11x\n", 0);
	t1("export Z=q; echo $Z; Z=w; env1 Z", "q\nw\n", 0);
	t1("echo x > /ram/f; echo y >> /ram/f; cat < /ram/f; wc < /ram/f; cat /ram/f > /ram/g; cat /ram/g", "x\ny\n2 2 4\nx\ny\n", 0);
	t1("nosuch; echo $?", "sh: nosuch: not found\n127\n", 0);
	t1("nosuch 2>&1 | wc", "1 4 22\n", 0);
	t1("cat < /nope; echo $?", "sh: /nope: cannot open\n1\n", 0);
	t1("cd /disk/g; pwd; echo *.txt; echo '*.txt' z* .*", "/disk/g\na.txt b.txt\n*.txt z* .hidden\n", 0);
	t1("cd /nope; echo $?", "sh: cd: /nope: no such directory\n1\n", 0);
	t1("[ 3 -lt 10 ] && [ abc != x ] && [ -d /disk/g ] && [ -f /disk/g/a.txt ] && [ ! -e /nope ] && test -z '' && echo ok", "ok\n", 0);
	t1("[ 3 -lt x ]; echo $?", "sh: test: a number wanted: x\n2\n", 0);
	t1("yes 3000 | wc", "3000 3000 6000\n", 0);
	t1("yes 2 | echo hi", "hi\n", 0);
	t1("echo a b c | wc", "1 3 6\n", 0);
	t1("echo a; exit 5; echo b", "a\n", 5);
	t1("source /disk/lib.sh; echo $LIBVAR; . /disk/lib.sh; echo $?", "set\n0\n", 0);
	t1("echo (", "sh: line 1: ( ) are not in this sh\n", 2);
	t1("echo a\necho b\nfi", "a\nb\nsh: line 3: unexpected fi\n", 2);
	t1("for i in 1 2; do", "sh: the input ends inside a command\n", 2);
	t1("echo $PATH", "/disk/System/Bin:.\n", 0);
	t1("showargs a 'b c' \"\"", "<a><b c><>\n", 0);
	t1("showargs x; echo y", "<x>\ny\n", 0);
	t1("stubborn > /ram/x & jobs", "[1] running  stubborn\n", 0);
	t0 = mv_time_us();
	t1(". /disk/long.sh", "100\n", 0);
	say("cost: a script of 100 lines (assignments) %lu us\n", (unsigned long)(mv_time_us() - t0));
	t1("hello a b", "hello a 2\n", 0);
	t1("/disk/plain.sh x; ./plain.sh y; echo $?", "plain x\nplain y\n0\n", 0);
	t1("/disk/badint; echo $?", "sh: /disk/badint: not a program\n126\n", 0);
	t1("/disk/bin.dat; echo $?", "sh: /disk/bin.dat: not a program\n126\n", 0);
	t1("echo x >/ram/r1 >/ram/r2 >/ram/r3 >/ram/r4 >/ram/r5 >/ram/r6 >/ram/r7 >/ram/r8 >/ram/r9; echo $?; cat /ram/r8",
	   "sh: too many redirections\n1\n", 0);
	t1("echo y >/ram/r1 >/ram/r2 >/ram/r3 >/ram/r4 >/ram/r5 >/ram/r6 >/ram/r7 >/ram/r8; cat /ram/r8 /ram/r1", "y\n", 0);
	for (int i = 1; i <= 9; i++) { char f[16]; snprintf(f, sizeof f, "/ram/r%d", i); mv_unlink(f); }
	{
		static char chain[3000];
		size_t k = 0;
		for (int i = 0; i < 300; i++) { memcpy(chain + k, "true && ", 8); k += 8; }
		memcpy(chain + k, "echo end || echo no", 20);
		most_stack = 0;
		t1(chain, "end\n", 0);
		say("stack: sh at most %lu bytes, 300 && in a row\n", (unsigned long)most_stack);
	}
	{
		const char *av[] = { "sh", "-c", "showargs \"$@\"; echo $# $0 $2", "nm", "a", "b c", 0 };
		check_s("sh -c TEXT NAME ARGS", run(av), "<a><b c>\n2 nm b c\n");
	}
	{
		const char *av[] = { "sh", "/disk/s.sh", "one", "two", 0 };
		check_s("a script", run(av), "start one\n[one]\n[two]\ntwo\n");
		check("  its exit code", code, 4);
	}
	say("stack: sh at most %lu bytes\n", (unsigned long)most_stack);
	most_stack = 0;
	t1(". /disk/r.sh x", "sh: source: nested too deep\nback deeper\ndeep 0\nback xxxxxx\nback xxxxx\nback xxxx\nback xxx\nback xx\nback x\n", 0);
	say("stack: sh at most %lu bytes, source 8 deep, if 16 deep\n", (unsigned long)most_stack);
	mv_sleep_us(50000);
	mv_unlink("/ram/o");
	mv_unlink("/ram/f");
	mv_unlink("/ram/g");
	mv_unlink("/ram/x");
	check("memory back (the stubborn job killed at the end)", (long)m0 - (long)sram_free(), 0);

	/* correction 57: a killed process takes the processes it started; correction 58: the name from the header */
	{
		int32_t f = mv_open("/ram/o", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
		const char *av[] = { "sh", "-c", "sh -c 'sh -c stubborn'", 0 };
		struct mv_exec x = { sizeof x, SH, av, 0, "/disk", { f, f, f }, 0, MV_PRI_NORMAL, { 0 } };
		mv_tid_t t = mv_exec(&x);
		mv_close(f);
		mv_sleep_us(500000);
		struct mv_task_info i;
		memset(&i, 0, sizeof i);
		i.size = sizeof i;
		mv_task_info(t, &i);
		check_s("the name of a process: the header's (sh)", i.name, "sh");
		check("three processes: sh, sh, sh and stubborn (tool)", count("sh") * 10 + count("tool"), 31);
		check("mv_task_kill of the outer sh", mv_task_kill(t), 0);
		check("  its code", ends(t, 1000000), MV_EXIT_KILLED);
		check("  none of them left", count("sh") * 10 + count("tool"), 0);
		mv_sleep_us(100000);
		mv_unlink("/ram/o");
		check("  the two shells and stubborn under it gone: memory back", (long)m0 - (long)sram_free(), 0);
	}

	/* ---------------- on a terminal */
	mv_tid_t sh = shell();
	check("sh on a terminal", sh > 0, 1);
	prompt("the prompt");
	typ("echo hi\r"); see("echo", "hi\r\n"); prompt("  the prompt again");
	typ("spin\r"); see("a program", "spinning\r\n");
	mv_sleep_us(100000);
	typ("\003"); prompt("  Ctrl+C: it ends, the prompt");
	typ("echo $?\r"); see("  $? 130", "130\r\n"); prompt("  the prompt");
	typ("stubborn\r"); see("a stubborn program", "stubborn\r\n");
	mv_sleep_us(100000);
	typ("\003");
	drain(300000);
	check("  one Ctrl+C: it stays", strstr(acc + pmark, PROMPT) == 0, 1);
	typ("\003"); prompt("  a second Ctrl+C: killed, the prompt");
	typ("echo $?\r"); see("  $? 130", "130\r\n"); prompt("  the prompt");
	typ("while true; do true; done\r");
	mv_sleep_us(200000);
	typ("\003"); prompt("a loop of the shell: Ctrl+C, the prompt");
	typ("echo $?\r"); see("  $? 130", "130\r\n"); prompt("  the prompt");
	typ("ec\t"); see("Tab", "echo");
	typ("zz\r"); see("  the line run", "zz\r\n"); prompt("  the prompt");
	typ("\033[A"); see("Up: the last line", "echo zz");
	typ("\r"); see("  run again", "zz\r\n"); prompt("  the prompt");
	typ("for i in 1 2\r"); see("a command on two lines", "> ");
	typ("do echo n$i; done\r"); see("  its end", "n1\r\nn2\r\n"); prompt("  the prompt");
	typ("\033[A"); see("  Up: its last line", "do echo n$i; done");
	typ("\025\r"); prompt("  the prompt");
	typ("for i in 1\r"); see("Ctrl+D at > ", "> ");
	typ("\004"); see("  the command dropped", "dropped"); prompt("  the prompt");
	typ("echo one\recho two\r"); see("two lines at once", "two\r\n");
	check("  the first too", strstr(acc + mark, "one\r\n") != 0, 1);
	prompt("  a prompt after each");
	typ("cat &\r"); prompt("a job reading stdin: none for it");
	typ("wait; echo waited\r"); see("  wait", "waited\r\n"); prompt("  the prompt");
	typ("sh -c stubborn\r"); see("a shell in a shell", "stubborn\r\n");
	mv_sleep_us(100000);
	typ("\003");
	mv_sleep_us(200000);
	typ("\003"); prompt("  Ctrl+C twice: the prompt");
	mv_sleep_us(100000);
	typ("abc\003"); see("Ctrl+C in a line", "abc\033[K\r\033[10C^C\r"); prompt("  a new prompt");
	typ("spin &\r"); see("a job", "[1] "); prompt("  the prompt");
	mv_tid_t job = 0;
	{
		const char *p = strstr(acc + mark, "[1] ");
		if (p) for (p += 4; *p >= '0' && *p <= '9'; p++) job = job * 10 + (*p - '0');
	}
	check("  its process", job > 0 && alive(job), 1);
	typ("jobs\r"); see("  jobs", "[1] running  spin\r\n"); prompt("  the prompt");
	typ("\004"); see("Ctrl+D: the end", "exit");
	check("  sh ends 0", ends(sh, 3000000), 0);
	check("  the output fits the buffer", an < sizeof acc - 1, 1);
	check("  the job killed", alive(job), 0);
	mv_close(M);

	sh = shell();
	prompt("another sh");
	typ("stubborn\r"); see("the terminal closed under a program", "stubborn\r\n");
	mv_sleep_us(100000);
	uint64_t tc = mv_time_us();
	mv_close(M);
	check("  sh ends", ends(sh, 2000000) != -1000, 1);
	say("cost: sh gone %lu us after the terminal closed\n", (unsigned long)(mv_time_us() - tc));

	sh = shell();
	prompt("another sh");
	typ("exit 7\r");
	check("  the code", ends(sh, 3000000), 7);
	mv_close(M);

	mv_sleep_us(100000);
	check("memory back after all", (long)m0 - (long)sram_free(), 0);
	say("O5SH END %d WRONG\n", bad);
	__mv_fs_quit();
	return bad;
}
