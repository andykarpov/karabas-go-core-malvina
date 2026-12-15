/* О10.2 o10basic, the first task of the OS image: /disk/System/Bin/basic.mvx on the cases of tests/o10lang (the
 * same references as on the PC: /disk/cases.txt, /disk/w/NAME, /disk/in/NAME, /disk/ref/NAME), its -c / -l / -h,
 * Ctrl+C in a loop, in INPUT and in SLEEP, the stack of the deepest case, memory back after each run, the costs. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "libs.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_locale_load(void);

#define BAS "/disk/System/Bin/basic.mvx"
#define STACK 147456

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
	say("%-56s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void check_s(const char *what, const char *got, const char *want)
{
	int ok = !strcmp(got, want);
	say("%-56s %s\n", what, ok ? "ok" : "WRONG");
	if (!ok) { say("   got  '%s'\n", got); say("   want '%s'\n", want); bad++; }
}
static uint32_t sram_free(void)
{
	int32_t p[2];
	if (mv_pipe(p) == 0) { mv_close(p[0]); mv_close(p[1]); }
	struct mv_mem_info m = { sizeof m };
	mv_mem_info(&m);
	return m.sram_free;
}
static const char *vis(const char *s, size_t max)
{
	static char v[400];
	size_t n = 0;
	for (; *s && n < sizeof v - 6 && max; s++, max--) {
		if (*s == '\n') { v[n++] = '\\'; v[n++] = 'n'; }
		else v[n++] = *s;
	}
	v[n] = 0;
	return v;
}

/* basic with argv, cwd, stdin (a file or a descriptor), its output and errors into /ram/o */
static char out[20000];
static int32_t code;
static uint32_t most_stack, stack_size;
static const char *prog = BAS;         /* what start runs */
static mv_tid_t start(const char *const *av, const char *cwd, const char *in, int32_t infd)
{
	mv_unlink("/ram/o");
	int32_t f = mv_open("/ram/o", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	int32_t i = in ? mv_open(in, MV_O_RDONLY, 0) : infd;
	struct mv_exec x = { sizeof x, prog, av, 0, cwd, { i, f, f }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t t = mv_exec(&x);
	mv_close(f);
	if (in) mv_close(i);
	return t;
}
static const char *finish(mv_tid_t t, int tenths)
{
	code = -1000;
	if (t >= 0)
		for (int k = 0; k < tenths * 10; k++) {
			struct mv_task_info i;
			memset(&i, 0, sizeof i);
			i.size = sizeof i;
			if (k % 50 == 0 && mv_task_info(t, &i) >= 0) {   /* seldom: it reads the whole stack (costs time) */
				if (i.stack_used > most_stack) most_stack = i.stack_used;
				stack_size = i.stack_size;
			}
			if (mv_proc_wait(t, &code, 10000) == t) break;
		}
	if (code == -1000 && t >= 0) { mv_task_kill(t); mv_proc_wait(t, &code, 1000000); code = -1000; }
	int32_t f = mv_open("/ram/o", MV_O_RDONLY, 0);
	int32_t n = f >= 0 ? mv_read(f, out, sizeof out - 40) : 0;
	mv_close(f);
	out[n > 0 ? n : 0] = 0;
	mv_unlink("/ram/o");
	return out;
}
static char *slurp(const char *path, char *s, int32_t size)   /* no heap in the first task: the caller's buffer */
{
	int32_t f = mv_open(path, MV_O_RDONLY, 0);
	if (f < 0) return NULL;
	int32_t n = mv_read(f, s, (uint32_t)size - 1);
	mv_close(f);
	if (n < 0) return NULL;
	s[n] = 0;
	return s;
}
static char refbuf[20000], listbuf[2000];

/* a case of tests/o10lang: "NAME args..." */
static void one_case(char *line)
{
	const char *av[12];
	int n = 0;
	av[n++] = "basic";
	char *name = strtok(line, " ");
	if (!name) return;
	for (char *a; n < 11 && (a = strtok(NULL, " ")) != NULL; )
		if (strcmp(a, "-")) av[n++] = a;
	av[n] = 0;
	char cwd[64], in[64], ref[64], what[80];
	snprintf(cwd, sizeof cwd, "/disk/w/%s", name);
	snprintf(in, sizeof in, "/disk/in/%s", name);
	snprintf(ref, sizeof ref, "/disk/ref/%s", name);
	uint32_t m = sram_free();
	uint64_t t0 = mv_time_us();
	finish(start(av, cwd, in, -1), 600);
	uint32_t us = (uint32_t)(mv_time_us() - t0);
	size_t k = strlen(out);
	snprintf(out + k, sizeof out - k, "exit %ld\n", (long)code);
	char *want = slurp(ref, refbuf, sizeof refbuf);
	snprintf(what, sizeof what, "%s (as on the PC)", name);
	int ok = want && !strcmp(out, want);
	say("%-56s %s\n", what, ok ? "ok" : "WRONG");
	if (!ok) {
		bad++;
		size_t d = 0;
		while (want && out[d] && out[d] == want[d]) d++;
		size_t from = d > 60 ? d - 60 : 0;
		say("   got  ...'%s'\n", vis(out + from, 160));
		say("   want ...'%s'\n", want ? vis(want + from, 160) : "(no reference)");
	}
	say("cost: %s %lu ms\n", name, (unsigned long)(us / 1000));
	long d = (long)m - (long)sram_free();
	if (d) { say("   memory %ld  WRONG\n", d); bad++; }
}

/* basic on a text of its own (/ram/p.bas) */
static void put(const char *path, const char *text)
{
	int32_t f = mv_open(path, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	mv_write(f, text, (uint32_t)strlen(text));
	mv_close(f);
}
static void t_out(const char *what, const char *const *av, const char *want, int32_t want_code, int prefix)
{
	finish(start(av, "/ram", "/disk/in/guess", -1), 100);
	int ok = (prefix ? !strncmp(out, want, strlen(want)) : !strcmp(out, want)) && code == want_code;
	say("%-56s %s\n", what, ok ? "ok" : "WRONG");
	if (!ok) { bad++; say("   got  '%s' (code %ld)\n", vis(out, 300), (long)code); say("   want '%s' (code %ld)\n", vis(want, 300), (long)want_code); }
}
/* Ctrl+C after ms: the text and the code; with a pipe for stdin that never ends (INPUT waits) */
static void t_break(const char *what, const char *text, uint32_t ms, const char *want, int32_t want_code)
{
	put("/ram/p.bas", text);
	uint32_t m = sram_free();
	int32_t p[2];
	mv_pipe(p);
	const char *av[] = { "basic", "p.bas", 0 };
	mv_tid_t t = start(av, "/ram", NULL, p[0]);
	mv_close(p[0]);
	mv_sleep_us(ms * 1000);
	mv_signal(t, MV_SIG_BREAK);
	uint64_t t0 = mv_time_us();
	finish(t, 50);
	uint32_t us = (uint32_t)(mv_time_us() - t0);
	mv_close(p[1]);
	int ok = !strcmp(out, want) && code == want_code;
	say("%-56s %s\n", what, ok ? "ok" : "WRONG");
	if (!ok) { bad++; say("   got  '%s' (code %ld)\n", vis(out, 300), (long)code); say("   want '%s'\n", vis(want, 300)); }
	say("cost: %s: stopped in %lu ms\n", what, (unsigned long)(us / 1000));
	mv_unlink("/ram/p.bas");
	long d = (long)m - (long)sram_free();
	if (d) { say("   memory %ld  WRONG\n", d); bad++; }
}

/* О10.5 (found on the board): INKEY$ on a terminal (a pty). The keys come while the program sleeps between two
 * INKEY$: the terminal must stay raw (no echo; Esc and an arrow whole), and INPUT after it cooked again (its echo) */
static int32_t pty_read(int32_t m, char *b, int32_t have, int32_t size, const char *until, uint32_t ms)
{
	for (uint32_t k = 0; k < ms / 20 && have < size - 1; k++) {
		b[have] = 0;
		if (strstr(b, until)) break;
		struct mv_pollfd pf = { m, MV_POLL_IN, 0 };
		if (mv_poll(&pf, 1, 20000) > 0) {
			int32_t n = mv_read(m, b + have, (uint32_t)(size - 1 - have));
			if (n > 0) have += n;
		}
	}
	b[have] = 0;
	return have;
}
static void t_inkey(void)
{
	put("/ram/k.bas", "k$ = INKEY$\nPRINT \"R\"\nSLEEP 0.5\nDO: k$ = INKEY$: LOOP UNTIL k$ <> \"\"\n"
	                  "PRINT \"L\" & LEN(k$) & \"A\" & ASC(k$)\nSLEEP 0.3\nk$ = INKEY$\nPRINT \"E\" & LEN(k$)\n"
	                  "INPUT a$\nPRINT \"[\" & a$ & \"]\"\n");
	int32_t m, sl;
	if (mv_pty_open(&m, &sl)) { check("INKEY$: a pty", 0, 1); return; }
	const char *av[] = { "basic", "k.bas", 0 };
	struct mv_exec x = { sizeof x, BAS, av, 0, "/ram", { sl, sl, sl }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t t = mv_exec(&x);
	mv_close(sl);
	static char b[400];
	int32_t n = pty_read(m, b, 0, sizeof b, "R\r\n", 20000);
	mv_write(m, "\x1b[A", 3);                        /* an arrow while the program sleeps */
	n = pty_read(m, b, n, sizeof b, "A27\r\n", 20000);
	mv_write(m, "\x1b", 1);                          /* Esc alone */
	n = pty_read(m, b, n, sizeof b, "? ", 20000);
	mv_write(m, "xy\r", 3);
	pty_read(m, b, n, sizeof b, "]\r\n", 20000);
	int32_t c = -1;
	if (mv_proc_wait(t, &c, 20000000) != t) { mv_task_kill(t); mv_proc_wait(t, &c, 1000000); }
	mv_close(m);
	mv_unlink("/ram/k.bas");
	for (char *q = b; *q; q++) if (*q == '\r') *q = '|';   /* the CRs seen in a WRONG line */
	check_s("INKEY$ on a terminal: no echo, an arrow whole, INPUT cooked", b, "R|\nL3A27|\nE1|\n? xy|\n[xy]|\n");
	check("  its code", c, 0);
}

/* a program of its own: its output must end with want; its time a cost line */
static void t_cost(const char *what, const char *text, const char *want)
{
	put("/ram/c.bas", text);
	const char *av[] = { "basic", "c.bas", 0 };
	uint64_t t0 = mv_time_us();
	finish(start(av, "/ram", "/disk/in/guess", -1), 1200);
	uint32_t ms = (uint32_t)((mv_time_us() - t0) / 1000);
	size_t n = strlen(out), w = strlen(want);
	int ok = n >= w && !strcmp(out + n - w, want);
	say("%-56s %s\n", what, ok ? "ok" : "WRONG");
	if (!ok) { bad++; say("   got  '%s' (code %ld)\n", vis(out, 300), (long)code); say("   want '...%s'\n", vis(want, 300)); }
	say("cost: %s %lu ms\n", what, (unsigned long)ms);
	mv_unlink("/ram/c.bas");
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("c (from the pack)", __mv_lib_preload("c"), 0);
	check("the fs task", __mv_fs_start(), 0);
	mv_sleep_us(50000);
	check("the language: ru (locale.cfg), its 1 keymap", __mv_locale_load(), 1);
	uint32_t m0 = sram_free();

	/* the costs: the start (the library lua loaded), a translation only */
	put("/ram/e.bas", "' empty\n");
	const char *ae[] = { "basic", "e.bas", 0 };
	uint64_t t0 = mv_time_us();
	t_out("an empty program", ae, "", 0, 0);
	uint64_t t1 = mv_time_us();
	const char *ac[] = { "basic", "-c", "/disk/w/errors/errors.bas", 0 };
	t_out("basic -c errors.bas (translation only)", ac, "", 0, 0);
	say("cost: empty program %lu ms, basic -c errors.bas %lu ms\n", (unsigned long)((t1 - t0) / 1000),
	    (unsigned long)((mv_time_us() - t1) / 1000));
	/* the memory of a running basic: a program sleeping */
	put("/ram/s.bas", "DIM a(1000)\nSLEEP 1\n");
	const char *as[] = { "basic", "s.bas", 0 };
	uint32_t f0 = sram_free();
	mv_tid_t t = start(as, "/ram", "/disk/in/guess", -1);
	mv_sleep_us(500000);
	uint32_t small = f0 - sram_free();
	say("memory: basic running a small program: %lu bytes\n", (unsigned long)small);
	finish(t, 50);
	check("  SLEEP 1 ends", code, 0);
	/* 40 000 short strings made and dropped: the collector's blocks used again (memory as a small program's) */
	put("/ram/g.bas", "FOR i = 1 TO 20000: s$ = STR$(i) & \"x\": NEXT\nWRITEFILE \"/ram/done\", \"1\"\nSLEEP 20\n");
	const char *ag[] = { "basic", "g.bas", 0 };
	t = start(ag, "/ram", "/disk/in/guess", -1);
	struct mv_stat sd;
	memset(&sd, 0, sizeof sd);
	sd.size = sizeof sd;
	int k = 0;
	while (k++ < 300 && mv_stat("/ram/done", &sd) < 0) mv_sleep_us(100000);
	uint32_t garbage = f0 - sram_free();
	say("memory: after 40 000 strings dropped: %lu bytes\n", (unsigned long)garbage);
	check("  the loop done in 30 s", k < 300, 1);
	check("  garbage: under 64 KB more than a small program", garbage < small + 65536, 1);
	mv_signal(t, MV_SIG_BREAK);
	finish(t, 50);
	check("  stopped by Ctrl+C", code, 1);
	mv_unlink("/ram/done");
	mv_unlink("/ram/g.bas");

	t_inkey();

	const char *al[] = { "basic", "-l", "e.bas", 0 };
	t_out("basic -l: the Lua", al, "local R = ...", 0, 1);
	const char *ah[] = { "basic", "-h", 0 };
	t_out("basic -h", ah, "basic файл.bas", 0, 1);
	const char *an[] = { "basic", "нет.bas", 0 };
	t_out("basic: no file", an, "basic: нет файла «нет.bas»\n", 2, 0);
	put("/ram/x.bas", "PRINT 1\nPRINT (2\n");
	const char *ax[] = { "basic", "x.bas", 0 };
	t_out("a translation error: nothing runs", ax, "x.bas:2: ожидалось «)», а не «конец строки»\n", 1, 0);
	/* a .bas run by the shell: its #! line */
	put("/ram/h.bas", "#!/disk/System/Bin/basic\nPRINT ARGV$(0); ARGC; ARGV$(2)\nEND ARGC\n");
	prog = "/disk/System/Bin/sh.mvx";
	const char *ash[] = { "sh", "-c", "/ram/h.bas один два", 0 };
	t_out("sh runs a .bas by its #!", ash, "/ram/h.bas2два\n", 2, 0);
	const char *ash2[] = { "sh", "-c", "/ram/x.bas", 0 };
	put("/ram/x.bas", "#!/disk/System/Bin/basic\nPRINT 1 +\n");
	t_out("  its error: the file's line", ash2, "x.bas:2: строка кончилась посреди выражения\n", 1, 0);
	prog = BAS;
	mv_unlink("/ram/h.bas");
	mv_unlink("/ram/e.bas");
	mv_unlink("/ram/s.bas");
	mv_unlink("/ram/x.bas");

	/* the costs of О10.0 (lua.mvx: a loop 1.7 s, fib(20) 1.6 s), with the start (~0.5 s) */
	t_cost("a loop of 100 000 additions", "s = 0\nFOR i = 1 TO 100000: s = s + i: NEXT\nPRINT s\n", "705082704\n");
	t_cost("fib(20)", "FUNCTION F(n)\n  IF n < 2 THEN RETURN n\n  RETURN F(n - 1) + F(n - 2)\nEND FUNCTION\nPRINT F(20)\n", "6765\n");
	/* the limits: errors, not a crash; Lua's own allocator keeps a runaway recursion short (libc's: 20 s) */
	t_cost("a runaway recursion: Lua's stack (~10 000 calls)", "dd = 0\nFUNCTION D(n)\n  dd = n\n  RETURN D(n + 1) + 1\n"
	       "END FUNCTION\nTRY\n  x = D(1)\nCATCH e\n  PRINT dd > 9000; \" \"; e\nEND TRY\n", "TRUE вызовы вложены слишком глубоко\n");
	uint32_t s0 = most_stack;
	t_cost("TRY in a recursion: the C stack (Lua's 100 levels)", "dd = 0\nFUNCTION D(n)\n  dd = n\n  TRY\n    RETURN D(n + 1)\n"
	       "  CATCH e\n    ERROR 1, e\n  END TRY\nEND FUNCTION\nTRY\n  x = D(1)\nCATCH e\n  PRINT dd > 90; \" \"; e\nEND TRY\n"
	       "SLEEP 0.6\n", "TRUE вызовы вложены слишком глубоко\n");      /* the sleep: its stack seen after the deepest */
	say("stack: TRY in a recursion used %lu bytes\n", (unsigned long)most_stack);
	check("  deeper than all before it", most_stack > s0, 1);
	t_cost("an expression nested 44 deep", "x = ((((((((((((((((((((((((((((((((((((((((((((1))))))))))))))))))))))))))))))))))))))))))))\n",
	       "c.bas:1: выражение вложено слишком глубоко\n");
	t_cost("10 errors caught", "FOR i = 1 TO 10\n  TRY\n    x = 1 + \"a\"\n  CATCH e\n  END TRY\nNEXT\nPRINT e; ERR\n", "типы не совпадают13\n");
	/* the cases of the PC */
	char *list = slurp("/disk/cases.txt", listbuf, sizeof listbuf);
	check("cases.txt", list != NULL, 1);
	int cases = 0;
	for (char *p = list; p && *p; ) {
		char *e = strchr(p, '\n');
		if (e) *e = 0;
		if (*p) { one_case(p); cases++; }
		p = e ? e + 1 : p + strlen(p);
	}
	char cnt[16];
	check("cases run: all of tests/o10lang", cases, slurp("/disk/count.txt", cnt, sizeof cnt) ? atoi(cnt) : -1);
	/* the dialogue's file without CLOSE: written at EXIT */
	check_s("dialog: out.txt written at EXIT", slurp("/disk/w/dialog/out.txt", cnt, sizeof cnt) ? cnt : "", "в файл\n");
	say("stack: the deepest used %lu bytes of %lu\n", (unsigned long)most_stack, (unsigned long)stack_size);
	check("  the stack: 144 KB", (long)stack_size, STACK);
	check("  4 KB left (the deepest: seen in its SLEEP)", most_stack + 4096 <= stack_size, 1);

	/* Ctrl+C: a loop, INPUT, SLEEP; TRY does not catch it */
	t_break("Ctrl+C in a loop", "i = 0\nDO: i = i + 1: LOOP\n", 400, "p.bas:2: остановлено (Ctrl+C)\n", 1);
	t_break("Ctrl+C in INPUT", "PRINT \"?\"\nINPUT x\nPRINT x\n", 300, "?\n? \np.bas:2: остановлено (Ctrl+C)\n", 1);
	t_break("Ctrl+C in SLEEP, through TRY", "TRY\n  SLEEP 10\nCATCH\n  PRINT \"caught\"\nEND TRY\n", 300,
	        "p.bas:2: остановлено (Ctrl+C)\n", 1);
	/* in SHELL: Ctrl+C goes on to the command; the program goes on with its code */
	put("/ram/l.bas", "DO: LOOP\n");
	t_break("Ctrl+C in SHELL: to the command", "PRINT SHELL(\"/disk/System/Bin/basic.mvx l.bas\"); \" дальше\"\n", 2000,
	        "l.bas:1: остановлено (Ctrl+C)\n1 дальше\n", 0);
	mv_unlink("/ram/l.bas");
	/* the dialogue: Ctrl+C in a piece back to the prompt, at the prompt a new one */
	{
		uint32_t m = sram_free();
		int32_t p[2];
		mv_pipe(p);
		const char *av[] = { "basic", 0 };
		mv_tid_t t = start(av, "/ram", NULL, p[0]);
		mv_close(p[0]);
		mv_write(p[1], "DO: LOOP\n", 9);
		mv_sleep_us(800000);
		mv_signal(t, MV_SIG_BREAK);
		mv_sleep_us(300000);
		mv_write(p[1], "PRINT 5\n", 8);
		mv_sleep_us(300000);
		mv_signal(t, MV_SIG_BREAK);       /* at the prompt */
		mv_sleep_us(300000);
		mv_write(p[1], "PRINT 6\n", 8);
		mv_close(p[1]);
		finish(t, 50);
		const char *want = "> остановлено (Ctrl+C)\n> 5\n> > 6\n> ";   /* a pipe: no echo (a terminal gives it) */
		int ok = !strcmp(out, want) && code == 0;
		say("%-56s %s\n", "the dialogue: Ctrl+C in a piece, at the prompt", ok ? "ok" : "WRONG");
		if (!ok) { bad++; say("   got  '%s' (code %ld)\n", vis(out, 300), (long)code); say("   want '%s'\n", vis(want, 300)); }
		long d = (long)m - (long)sram_free();
		if (d) { say("   memory %ld  WRONG\n", d); bad++; }
	}

	mv_sleep_us(50000);
	check("memory back, the library gone", (long)m0 - (long)sram_free(), 0);
	say("O10BASIC END %d WRONG\n", bad);
	__mv_fs_quit();
	return bad;
}
