/* Malvina OS sh (О5.5, docs/OS-PLAN.md): the shell. parse.c / expand.c / glob.c: the language; edit.c: the line
 * editor; here: reading, running, the builtins, jobs.
 *   sh                 interactive on a terminal (else: commands from stdin)
 *   sh -c TEXT [ARGS]  TEXT, $0.. from ARGS
 *   sh FILE [ARGS]     a script
 *
 * No fork: every command is an mv_exec, a pipeline's stages are joined by pipes (О5.1). The external stages of
 * a pipeline start first, then its builtins run in the shell with their own descriptors (a builtin writing more
 * than a pipe holds waits for a reader that already runs). The shell's copy of a pipe's end or of a redirected
 * file is closed right after the mv_exec that took it.
 *
 * Ctrl+C: at the prompt the editor sees it (raw mode). While a command runs the terminal is in its usual mode
 * and the shell is its foreground process: MV_SIG_BREAK comes to the shell, which sends it to every process of
 * the command; a second Ctrl+C before they end kills them (the user's decision 2026-12-06). A loop of the shell
 * itself stops at its next command and the shell goes back to the prompt. The terminal closed (a read of 0, or
 * MV_POLL_HUP): every job is killed and the shell ends - a job would keep the terminal. exit does the same. */
#include <dirent.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "exec.h"
#include "dos.h"
#include "sh.h"
#include "edit.h"

#define NJOBS 8
#define NSTAGE 16
#define SRCDEPTH 8                      /* source inside source */
#define PATH_DEFAULT "/disk/System/Bin:."

struct job { int id; mv_tid_t t[NSTAGE]; int n; char text[64]; };

static struct {
	int status;                     /* $? */
	int interactive;
	int intr;                       /* Ctrl+C: unwind to the prompt */
	int hup;                        /* the terminal is gone */
	int quit, quit_code;            /* exit */
	int32_t errfd;                  /* where err() writes: 2, or a stage's 2 while it is set up or runs */
	unsigned char pend[64];         /* keys read after an Enter: the next line's (a paste, typed ahead) */
	int npend;
	const char *name;               /* $0 */
	const char *const *args;        /* $1 ... */
	int nargs;
	int srcdepth;
	struct job jobs[NJOBS];
	int nextjob;
	struct ed ed;
	char **vn, **vv;                /* the shell's own variables (not exported) */
	int nv, capv;
	char prompt[160];
} S;

/* ---------------------------------------------------------------- output */
static void wr(int32_t fd, const char *s) { mv_write(fd, s, (uint32_t)strlen(s)); }
static void err(const char *a, const char *b, const char *c)
{
	char m[300];
	snprintf(m, sizeof m, "sh: %s%s%s\n", a, b ? b : "", c ? c : "");
	wr(S.errfd, m);
}

/* ---------------------------------------------------------------- variables */
static int find_var(const char *n)
{
	for (int i = 0; i < S.nv; i++) if (!strcmp(S.vn[i], n)) return i;
	return -1;
}
static char *dup_(const char *s) { size_t n = strlen(s) + 1; char *d = malloc(n); if (d) memcpy(d, s, n); return d; }
static void unset_var(const char *n)
{
	int i = find_var(n);
	if (i >= 0) {
		free(S.vn[i]);
		free(S.vv[i]);
		S.vn[i] = S.vn[--S.nv];
		S.vv[i] = S.vv[S.nv];
	}
	mv_setenv(n, 0);
}
static void set_var(const char *n, const char *v)
{
	if (mv_getenv(n)) { mv_setenv(n, v); return; }           /* exported: it stays so */
	int i = find_var(n);
	if (i >= 0) { char *d = dup_(v); if (d) { free(S.vv[i]); S.vv[i] = d; } return; }
	if (S.nv == S.capv) {
		int cap = S.capv ? S.capv * 2 : 16;
		char **a = realloc(S.vn, sizeof *a * (size_t)cap), **b = a ? realloc(S.vv, sizeof *b * (size_t)cap) : 0;
		if (a) S.vn = a;
		if (b) S.vv = b;
		if (!a || !b) return;
		S.capv = cap;
	}
	S.vn[S.nv] = dup_(n);
	S.vv[S.nv] = dup_(v);
	if (S.vn[S.nv] && S.vv[S.nv]) S.nv++;
}
static void export_var(const char *n, const char *v)
{
	int i = find_var(n);
	const char *val = v ? v : i >= 0 ? S.vv[i] : mv_getenv(n) ? mv_getenv(n) : "";
	char *keep = dup_(val);
	if (i >= 0) { free(S.vn[i]); free(S.vv[i]); S.vn[i] = S.vn[--S.nv]; S.vv[i] = S.vv[S.nv]; }
	mv_setenv(n, keep ? keep : "");
	free(keep);
}

static const char *get(void *ctx, const char *n)
{
	(void)ctx;
	static char num[16];
	if (!strcmp(n, "?")) { snprintf(num, sizeof num, "%d", S.status); return num; }
	if (!strcmp(n, "$")) { snprintf(num, sizeof num, "%d", (int)getpid()); return num; }
	if (!strcmp(n, "0")) return S.name;
	int i = find_var(n);
	if (i >= 0) return S.vv[i];
	return mv_getenv(n);
}
static int args(void *ctx, const char *const **v) { (void)ctx; *v = S.args; return S.nargs; }
static const struct sh_env ENV = { get, args, 0 };

/* ---------------------------------------------------------------- the terminal */
static void tty_mode(uint32_t mode)          /* and the shell its foreground process */
{
	if (!S.interactive) return;
	struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
	if (mv_tty_get(0, &t) < 0) return;
	t.mode = mode;
	t.fg_process = (uint32_t)getpid();
	mv_tty_set(0, &t);
}
static int tty_cols(void)
{
	struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
	return mv_tty_get(0, &t) < 0 || !t.cols ? 80 : t.cols;
}
static int hung_up(void)
{
	if (S.hup) return 1;
	if (!S.interactive) return 0;
	struct mv_pollfd p = { 0, MV_POLL_IN, 0 };
	if (mv_poll(&p, 1, 0) > 0 && (p.revents & MV_POLL_HUP)) S.hup = 1;
	return S.hup;
}

/* ---------------------------------------------------------------- jobs */
static void kill_all(mv_tid_t *t, int n)
{
	for (int i = 0; i < n; i++) if (t[i] > 0) { mv_task_kill(t[i]); mv_proc_wait(t[i], 0, 1000000); t[i] = 0; }
}
static void end_jobs(void)
{
	for (int j = 0; j < NJOBS; j++) if (S.jobs[j].id) { kill_all(S.jobs[j].t, S.jobs[j].n); S.jobs[j].id = 0; }
}
/* the finished background jobs, told at the prompt */
static void reap(int tell)
{
	for (int j = 0; j < NJOBS; j++) {
		struct job *b = &S.jobs[j];
		if (!b->id) continue;
		int alive = 0;
		for (int i = 0; i < b->n; i++) {
			int32_t c;
			if (b->t[i] > 0 && mv_proc_wait(b->t[i], &c, 0) == b->t[i]) b->t[i] = 0;
			if (b->t[i] > 0) alive = 1;
		}
		if (!alive) {
			if (tell) { char m[100]; snprintf(m, sizeof m, "[%d] done  %s\n", b->id, b->text); wr(2, m); }
			b->id = 0;
		}
	}
}

/* wait for the processes of a foreground command: Ctrl+C sent on, a second kills; the last one's code */
static int wait_fg(mv_tid_t *t, int n)
{
	int breaks = 0, code = 0, killed = 0;
	for (;;) {
		int alive = 0;
		for (int i = 0; i < n; i++) {
			int32_t c = 0;
			if (t[i] > 0 && mv_proc_wait(t[i], &c, 0) == t[i]) { t[i] = 0; if (i == n - 1) code = c; }
			if (t[i] > 0) alive = 1;
		}
		if (!alive) break;
		uint32_t s = mv_wait(MV_SIG_BREAK | MV_SIG_WINCH | MV_SIG_CHILD, 50000);
		if (s & MV_SIG_WINCH) for (int i = 0; i < n; i++) if (t[i] > 0) mv_signal(t[i], MV_SIG_WINCH);
		if (s & MV_SIG_BREAK) {
			if (hung_up()) { kill_all(t, n); killed = 1; break; }
			S.intr = 1;
			for (int i = 0; i < n; i++) if (t[i] > 0) mv_signal(t[i], MV_SIG_BREAK);
			if (++breaks >= 2) {    /* a second: they get it too, then killed. The shell of the terminal gives
				                           them 200 ms (a shell among them kills its own at once), others none */
				for (int k = 0; k < (S.interactive ? 4 : 0); k++) {
					int left = 0;
					for (int i = 0; i < n; i++) {
						int32_t c;
						if (t[i] > 0 && mv_proc_wait(t[i], &c, 0) == t[i]) t[i] = 0;
						if (t[i] > 0) left = 1;
					}
					if (!left) break;
					mv_wait(MV_SIG_CHILD, 50000);
				}
				kill_all(t, n);
				killed = 1;
				break;
			}
		}
	}
	mv_signal_check(MV_SIG_CHILD);
	if (killed) return 130;
	if (code < 0 || code > 255) return code < 0 && breaks ? 130 : 128 + (code & 0x7F);
	return code;
}

/* ---------------------------------------------------------------- builtins */
static int b_echo(char **v, int32_t out)
{
	int nl = 1, i = 1;
	if (v[1] && !strcmp(v[1], "-n")) { nl = 0; i = 2; }
	for (int first = 1; v[i]; i++, first = 0) { if (!first) wr(out, " "); wr(out, v[i]); }
	if (nl) wr(out, "\n");
	return 0;
}
static int b_cd(char **v)
{
	const char *d = v[1] ? v[1] : get(0, "HOME") ? get(0, "HOME") : "/";
	int32_t r = mv_chdir(d);
	if (r < 0) { err("cd: ", d, r == MV_ENOTDIR ? ": not a directory" : ": no such directory"); return 1; }
	return 0;
}
static int b_pwd(int32_t out)
{
	char b[256];
	if (mv_getcwd(b, sizeof b) < 0) return 1;
	wr(out, b);
	wr(out, "\n");
	return 0;
}
static int is_num(const char *s) { if (*s == '-') s++; if (!*s) return 0; for (; *s; s++) if (*s < '0' || *s > '9') return 0; return 1; }
/* test / [: one expression, ! in front */
static int b_test(char **v, int n)
{
	if (!strcmp(v[0], "[")) {
		if (n < 2 || strcmp(v[n - 1], "]")) { err("[: no ]", 0, 0); return 2; }
		n--;
	}
	v++; n--;
	int neg = 0;
	if (n && !strcmp(v[0], "!")) { neg = 1; v++; n--; }
	int r;
	if (n == 0) r = 0;
	else if (n == 1) r = v[0][0] != 0;
	else if (n == 2) {
		struct mv_stat st;
		memset(&st, 0, sizeof st);
		st.size = sizeof st;
		const char *o = v[0];
		if (!strcmp(o, "-z")) r = !v[1][0];
		else if (!strcmp(o, "-n")) r = v[1][0] != 0;
		else if (!strcmp(o, "-e")) r = mv_stat(v[1], &st) >= 0;
		else if (!strcmp(o, "-f")) r = mv_stat(v[1], &st) >= 0 && (st.mode & MV_S_IFMT) == MV_S_IFREG;
		else if (!strcmp(o, "-d")) r = mv_stat(v[1], &st) >= 0 && (st.mode & MV_S_IFMT) == MV_S_IFDIR;
		else { err("test: unknown ", o, 0); return 2; }
	} else if (n == 3) {
		const char *a = v[0], *o = v[1], *b = v[2];
		if (!strcmp(o, "=")) r = !strcmp(a, b);
		else if (!strcmp(o, "!=")) r = strcmp(a, b) != 0;
		else {
			if (!is_num(a) || !is_num(b)) { err("test: a number wanted: ", is_num(a) ? b : a, 0); return 2; }
			long x = atol(a), y = atol(b);
			if (!strcmp(o, "-eq")) r = x == y;
			else if (!strcmp(o, "-ne")) r = x != y;
			else if (!strcmp(o, "-lt")) r = x < y;
			else if (!strcmp(o, "-le")) r = x <= y;
			else if (!strcmp(o, "-gt")) r = x > y;
			else if (!strcmp(o, "-ge")) r = x >= y;
			else { err("test: unknown ", o, 0); return 2; }
		}
	} else { err("test: too many arguments", 0, 0); return 2; }
	return neg ? r : !r;
}
static int run_text(const char *text, int fd);
static int b_source(char **v, int n)
{
	if (n < 2) { err("source: a file wanted", 0, 0); return 2; }
	if (S.srcdepth >= SRCDEPTH) { err("source: nested too deep", 0, 0); return 2; }
	int32_t f = mv_open(v[1], MV_O_RDONLY, 0);
	if (f < 0) { err(v[1], ": cannot open", 0); return 1; }
	const char *const *oa = S.args;
	int on = S.nargs;
	if (n > 2) { S.args = (const char *const *)v + 2; S.nargs = n - 2; }
	S.srcdepth++;
	int r = run_text(0, f);
	S.srcdepth--;
	mv_close(f);
	S.args = oa;
	S.nargs = on;
	return r;
}
static int b_jobs(int32_t out)
{
	reap(0);
	for (int j = 0; j < NJOBS; j++)
		if (S.jobs[j].id) { char m[100]; snprintf(m, sizeof m, "[%d] running  %s\n", S.jobs[j].id, S.jobs[j].text); wr(out, m); }
	return 0;
}
static int b_wait(void)
{
	int r = 0;
	for (int j = 0; j < NJOBS; j++)
		if (S.jobs[j].id) { r = wait_fg(S.jobs[j].t, S.jobs[j].n); S.jobs[j].id = 0; if (S.intr) break; }
	return r;
}
static int b_set(int32_t out)
{
	for (int i = 0; i < S.nv; i++) { wr(out, S.vn[i]); wr(out, "="); wr(out, S.vv[i]); wr(out, "\n"); }
	return 0;
}
static int b_history(int32_t out)
{
	for (int i = 0; i < S.ed.nhist; i++) { char m[16]; snprintf(m, sizeof m, "%4d  ", i + 1); wr(out, m); wr(out, S.ed.hist[i]); wr(out, "\n"); }
	return 0;
}
static int b_exit(char **v)
{
	S.quit = 1;
	S.quit_code = v[1] ? atoi(v[1]) : S.status;
	return S.quit_code;
}
static int b_export(char **v, int n, int unset)
{
	for (int i = 1; i < n; i++) {
		char *eq = strchr(v[i], '=');
		size_t k = eq ? (size_t)(eq - v[i]) : strlen(v[i]);
		if (!sh_is_name(v[i], k)) { err(unset ? "unset: " : "export: ", v[i], ": not a name"); return 1; }
		char name[64];
		if (k >= sizeof name) return 1;
		memcpy(name, v[i], k);
		name[k] = 0;
		if (unset) unset_var(name);
		else export_var(name, eq ? eq + 1 : 0);
	}
	return 0;
}

static const char *const BUILTINS[] = { "cd", "pwd", "exit", "export", "unset", "set", "echo", "true", "false",
	"test", "[", "source", ".", "jobs", "wait", "history", 0 };
static int builtin(const char *n) { for (int i = 0; BUILTINS[i]; i++) if (!strcmp(BUILTINS[i], n)) return 1; return 0; }
static int run_builtin(char **v, int n, int32_t out)
{
	const char *c = v[0];
	if (!strcmp(c, "echo")) return b_echo(v, out);
	if (!strcmp(c, "cd")) return b_cd(v);
	if (!strcmp(c, "pwd")) return b_pwd(out);
	if (!strcmp(c, "true")) return 0;
	if (!strcmp(c, "false")) return 1;
	if (!strcmp(c, "test") || !strcmp(c, "[")) return b_test(v, n);
	if (!strcmp(c, "source") || !strcmp(c, ".")) return b_source(v, n);
	if (!strcmp(c, "jobs")) return b_jobs(out);
	if (!strcmp(c, "wait")) return b_wait();
	if (!strcmp(c, "set")) return b_set(out);
	if (!strcmp(c, "history")) return b_history(out);
	if (!strcmp(c, "exit")) return b_exit(v);
	if (!strcmp(c, "export")) return b_export(v, n, 0);
	return b_export(v, n, 1);
}

/* ---------------------------------------------------------------- one pipeline */
struct stage {
	char **v;                       /* the fields; NULL: only assignments */
	int n, nassign;                 /* the leading NAME=value words */
	int32_t fd[3];                  /* its 0, 1, 2 */
	int32_t own[8];                 /* descriptors the shell opened for it (closed after): 2 pipes' ends, 6 files */
	int nown;
};

static void close_own(struct stage *s) { for (int i = 0; i < s->nown; i++) mv_close(s->own[i]); s->nown = 0; }

/* ---------------------------------------------------------------- scripts run by name */
static int is_file(const char *p)
{
	struct mv_stat st;
	memset(&st, 0, sizeof st);
	st.size = sizeof st;
	return mv_stat(p, &st) >= 0 && (st.mode & MV_S_IFMT) == MV_S_IFREG;
}
/* the file mv_exec took for name (the pack aside): with '/' the name; else a directory of PATH, the name as it
 * is, then with .mvx (os/exec/proc.c) */
static int found(const char *name, char *out, size_t size)
{
	if (strchr(name, '/')) { snprintf(out, size, "%s", name); return is_file(out); }
	const char *path = get(0, "PATH");
	for (const char *p = path ? path : PATH_DEFAULT; *p; ) {
		const char *e = strchr(p, ':');
		int l = (int)(e ? (size_t)(e - p) : strlen(p));
		snprintf(out, size, "%.*s/%s", l, p, name);
		if (is_file(out)) return 1;
		snprintf(out, size, "%.*s/%s.mvx", l, p, name);
		if (is_file(out)) return 1;
		p += l + (e ? 1 : 0);
	}
	return 0;
}
/* correction 91 in the shell (2026-12-22): a program for the bare machine (MVX1, a demo) is started instead of the system, as
 * Files do it: asked first on the terminal; only alone (no pipe, no redirection, not in the background), from a terminal */
#define MVX1_MAGIC 0x4D565831u
static int is_bare(const char *name, char *file, size_t size)
{
	unsigned char m[4];
	if (!found(name, file, size)) return 0;
	int32_t f = mv_open(file, MV_O_RDONLY, 0);
	if (f < 0) return 0;
	int32_t n = mv_read(f, m, 4);
	mv_close(f);
	return n == 4 && ((uint32_t)m[0] << 24 | (uint32_t)m[1] << 16 | (uint32_t)m[2] << 8 | m[3]) == MVX1_MAGIC;
}
__attribute__((noinline)) static int run_bare(const char *name, const char *file, int alone)    /* 0 not asked to, 126 */
{
	if (!alone || !S.interactive) {
		err(name, ": a program for the bare machine (Malvina closes): start it alone, from the terminal", 0);
		return 126;
	}
	char q[400], a[16];
	snprintf(q, sizeof q, "%s takes the whole machine: Malvina closes, what is not saved is lost. F12 brings Malvina back.\n"
	         "Start it? [y/N] ", name);
	wr(2, q);
	int32_t n = mv_read(0, a, sizeof a);
	int i = 0;
	while (i < n && (a[i] == ' ' || a[i] == '\t')) i++;
	if (n <= 0 || i >= n || (a[i] != 'y' && a[i] != 'Y')) { wr(2, "Not started.\n"); return 0; }
	mv_err_t r = mv_boot(file);             /* does not come back, unless it cannot */
	err(name, r == MV_ENOMEM ? ": does not start: not enough memory" : r == MV_ENOEXEC ? ": does not start: the program is damaged"
	    : ": does not start", 0);
	return 126;
}
/* a program by its path, and with .mvx if there is none such */
static mv_tid_t exec_mvx(struct mv_exec *x)
{
	mv_tid_t t = mv_exec(x);
	size_t n = strlen(x->path);
	if (t != MV_ENOENT || !strchr(x->path, '/') || (n > 4 && !strcmp(x->path + n - 4, ".mvx"))) return t;
	char p[260];
	snprintf(p, sizeof p, "%s.mvx", x->path);
	const char *keep = x->path;
	x->path = p;
	t = mv_exec(x);
	x->path = keep;
	return t;
}
/* not a program: a script. Its first line "#!interpreter [one argument]", else sh; run as
 * interpreter [argument] file args... */
__attribute__((noinline)) static mv_tid_t exec_script(struct mv_exec *x)      /* its buffers off the frame of run_pipeline */
{
	char file[260], line[128];
	if (!found(x->argv[0], file, sizeof file)) return MV_ENOEXEC;
	int na = 0;
	while (x->argv[na]) na++;
	const char **av = malloc(sizeof *av * (size_t)(na + 4));      /* not on the stack (source nests) */
	if (!av) return MV_ENOMEM;
	int32_t f = mv_open(file, MV_O_RDONLY, 0);
	if (f < 0) { free(av); return MV_ENOEXEC; }
	int32_t n = mv_read(f, line, sizeof line - 1);
	mv_close(f);
	if (n > 0 && memchr(line, 0, (size_t)n)) { free(av); return MV_ENOEXEC; }   /* binary: no script */
	line[n > 0 ? n : 0] = 0;
	char *nl = strchr(line, '\n');
	if (nl) { *nl = 0; if (nl > line && nl[-1] == '\r') nl[-1] = 0; }
	else if (n == sizeof line - 1) line[0] = 0;          /* a first line too long: no #! */
	int k = 0;
	if (line[0] == '#' && line[1] == '!') {
		char *s = line + 2;
		for (int w = 0; w < 2; w++) {
			while (*s == ' ' || *s == '\t') s++;
			if (!*s) break;
			av[k++] = s;
			while (*s && *s != ' ' && *s != '\t') s++;
			if (*s) *s++ = 0;
		}
	}
	if (!k) av[k++] = "sh";
	av[k++] = file;
	for (int i = 1; i < na; i++) av[k++] = x->argv[i];
	av[k] = 0;
	struct mv_exec y = *x;
	y.path = av[0];
	y.argv = av;
	mv_tid_t t = exec_mvx(&y);
	free(av);
	return t == MV_ENOENT ? MV_ENOEXEC : t;              /* the interpreter missing: the script cannot run */
}

static int is_assign(const char *w)
{
	const char *eq = strchr(w, '=');
	return eq && eq != w && sh_is_name(w, (size_t)(eq - w));
}

/* redirections of one command onto s->fd; 0 or -1 (told) */
static int redirect(struct stage *s, const struct sh_redir *r, struct sh_arena *ar)
{
	for (; r; r = r->next) {
		if (r->fd > 2) { err("only 0, 1 and 2 can be redirected", 0, 0); return -1; }
		if (r->op == 'D') {
			if (r->dup > 2) { err("only 0, 1 and 2 can be redirected", 0, 0); return -1; }
			s->fd[r->fd] = s->fd[r->dup];
			continue;
		}
		const char *e;
		char *name = sh_expand1(r->word, &ENV, ar, &e);
		if (!name) { err(e, 0, 0); return -1; }
		uint32_t fl = r->op == '<' ? MV_O_RDONLY : MV_O_WRONLY | MV_O_CREAT | (r->op == 'A' ? MV_O_APPEND : MV_O_TRUNC);
		int32_t f = mv_open(name, fl, 0644);
		if (f < 0) { err(name, r->op == '<' ? ": cannot open" : ": cannot write", 0); return -1; }
		if (s->nown == 8) { mv_close(f); err("too many redirections", 0, 0); return -1; }
		s->own[s->nown++] = f;
		s->fd[r->fd] = f;
	}
	return 0;
}

static void job_text(char *b, size_t size, const struct sh_node *p)
{
	size_t n = 0;
	b[0] = 0;
	for (; p; p = p->type == N_PIPE ? p->b : 0) {
		const struct sh_node *c = p->type == N_PIPE ? p->a : p;
		if (n && n + 3 < size) { memcpy(b + n, " | ", 3); n += 3; }
		for (int i = 0; i < c->argc && n + 2 < size; i++) {
			if (i) b[n++] = ' ';
			size_t k = strlen(c->argv[i]);
			if (n + k >= size) k = size - n - 1;
			memcpy(b + n, c->argv[i], k);
			n += k;
		}
		b[n] = 0;
	}
}

static int run_pipeline(const struct sh_node *p, int bg)
{
	const struct sh_node *cmd[NSTAGE], *whole = p;
	int n = 0;
	if (p->type == N_PIPE) { for (; p; p = p->b) { if (n == NSTAGE) { err("a pipeline of more than 16", 0, 0); return 2; } cmd[n++] = p->a; } }
	else cmd[n++] = p;
	struct sh_arena ar = { 0 };
	struct stage *st = sh_alloc(&ar, sizeof *st * (size_t)n);     /* not on the stack: source nests pipelines */
	mv_tid_t *tid = sh_alloc(&ar, sizeof *tid * (size_t)n);
	if (!st || !tid) { err("out of memory", 0, 0); sh_arena_free(&ar); return 1; }
	memset(st, 0, sizeof *st * (size_t)n);
	int status = 0, fail = 0;
	int32_t prev = -1;
	/* expand, make the pipes, redirect */
	for (int i = 0; i < n && !fail; i++) {
		struct stage *s = &st[i];
		const char *e;
		s->fd[0] = prev >= 0 ? prev : 0;
		s->fd[1] = 1;
		s->fd[2] = 2;
		if (prev >= 0) s->own[s->nown++] = prev;
		prev = -1;
		if (bg && i == 0) {             /* a job does not read the terminal: an empty stdin (redirections may change it) */
			int32_t pp[2];
			if (mv_pipe(pp) == 0) { mv_close(pp[1]); s->fd[0] = pp[0]; s->own[s->nown++] = pp[0]; }
		}
		if (i < n - 1) {
			int32_t pp[2];
			if (mv_pipe(pp) < 0) { err("no pipe", 0, 0); fail = 1; break; }
			s->fd[1] = pp[1];
			s->own[s->nown++] = pp[1];
			prev = pp[0];
		}
		int k = sh_expand(cmd[i]->argv, cmd[i]->argc, &ENV, &ar, &s->v, &e);
		if (k < 0) { err(e, 0, 0); fail = 1; break; }
		s->n = k;
		while (s->nassign < k && is_assign(s->v[s->nassign])) s->nassign++;
		if (redirect(s, cmd[i]->redir, &ar) < 0) { fail = 1; break; }
	}
	if (prev >= 0) mv_close(prev);
	if (fail) { for (int i = 0; i < n; i++) close_own(&st[i]); sh_arena_free(&ar); return 1; }
	/* the external commands first */
	for (int i = 0; i < n; i++) {
		struct stage *s = &st[i];
		tid[i] = 0;
		if (s->nassign == s->n || builtin(s->v[s->nassign])) continue;
		char bf[260];
		if (is_bare(s->v[s->nassign], bf, sizeof bf)) {
			S.errfd = s->fd[2];
			status = run_bare(s->v[s->nassign], bf, n == 1 && !bg && !cmd[i]->redir && s->fd[0] == 0 && s->fd[1] == 1 && s->fd[2] == 2);
			S.errfd = 2;
			close_own(s);
			continue;
		}
		char *old[8];
		int na = s->nassign < 8 ? s->nassign : 8;
		for (int a = 0; a < na; a++) {          /* VAR=x cmd: in its environment only */
			char *eq = strchr(s->v[a], '=');
			*eq = 0;
			const char *o = mv_getenv(s->v[a]);
			old[a] = o ? dup_(o) : 0;
			mv_setenv(s->v[a], eq + 1);
			*eq = '=';
		}
		const char *const *argv = (const char *const *)s->v + s->nassign;
		struct mv_exec x = { sizeof x, argv[0], argv, 0, 0, { s->fd[0], s->fd[1], s->fd[2] }, 0, MV_PRI_NORMAL, { 0 } };
		mv_tid_t t = mv_exec(&x);
		if (t == MV_ENOEXEC) t = exec_script(&x);
		for (int a = 0; a < na; a++) {
			char *eq = strchr(s->v[a], '=');
			*eq = 0;
			mv_setenv(s->v[a], old[a]);
			free(old[a]);
			*eq = '=';
		}
		if (t < 0) {
			S.errfd = s->fd[2];
			err(argv[0], t == MV_ENOENT ? ": not found" : t == MV_ENOEXEC ? ": not a program" : ": cannot run", 0);
			status = t == MV_ENOENT ? 127 : 126;
			S.errfd = 2;
			tid[i] = 0;
		} else tid[i] = t;
		close_own(s);
	}
	/* then the builtins and the assignments, in the shell */
	for (int i = 0; i < n; i++) {
		struct stage *s = &st[i];
		if (s->nassign < s->n && !builtin(s->v[s->nassign])) continue;
		if (s->nassign == s->n) {
			for (int a = 0; a < s->nassign; a++) {
				char *eq = strchr(s->v[a], '=');
				*eq = 0;
				set_var(s->v[a], eq + 1);
			}
			status = 0;
		} else {
			S.errfd = s->fd[2];
			int r = run_builtin(s->v + s->nassign, s->n - s->nassign, s->fd[1]);
			S.errfd = 2;
			if (i == n - 1) status = r;
		}
		close_own(s);
	}
	int any = 0;
	for (int i = 0; i < n; i++) if (tid[i] > 0) any = 1;
	if (any && bg) {
		int j = 0;
		while (j < NJOBS && S.jobs[j].id) j++;
		if (j == NJOBS) { err("too many jobs: this one runs on unwatched", 0, 0); }
		else {
			struct job *b = &S.jobs[j];
			b->id = j + 1;          /* the lowest free number, as bash does once jobs end */
			b->n = n;
			memcpy(b->t, tid, sizeof tid[0] * (size_t)n);
			job_text(b->text, sizeof b->text, whole);
			if (S.interactive) { char m[40]; snprintf(m, sizeof m, "[%d] %d\n", b->id, (int)tid[n - 1]); wr(2, m); }
		}
		status = 0;
	} else if (any) {
		int last = tid[n - 1] > 0;          /* wait_fg clears tid */
		int r = wait_fg(tid, n);
		if (last) status = r;
	}
	sh_arena_free(&ar);
	return status;
}

/* ---------------------------------------------------------------- the tree */
static int run(const struct sh_node *n);
static int interrupted(void)
{
	if (mv_signal_check(MV_SIG_BREAK)) { if (hung_up()) S.hup = 1; S.intr = 1; }
	return S.intr || S.quit || S.hup;
}

static int run(const struct sh_node *n)
{
	while (n) {
		if (interrupted()) return S.status = 130;
		switch (n->type) {
		case N_SEQ:                     /* a chain: no recursion along it */
			run(n->a);
			n = n->b;
			continue;
		case N_CMD:
		case N_PIPE:
			return S.status = run_pipeline(n, 0);
		case N_BG:
			if (n->a->type != N_CMD && n->a->type != N_PIPE) { err("only a pipeline can run in the background", 0, 0); return S.status = 2; }
			return S.status = run_pipeline(n->a, 1);
		case N_NOT:
			run(n->a);
			return S.status = !S.status;
		case N_AND:
		case N_OR: {                    /* a && b || c ...: the chain leans left; walked, not recursed */
			int k = 0;
			const struct sh_node *m;
			for (m = n; m->type == N_AND || m->type == N_OR; m = m->a) k++;
			const struct sh_node **up = malloc(sizeof *up * (size_t)k);
			if (!up) { err("out of memory", 0, 0); return S.status = 1; }
			int i = k;
			for (m = n; m->type == N_AND || m->type == N_OR; m = m->a) up[--i] = m;
			run(m);
			for (i = 0; i < k && !interrupted(); i++)
				if ((up[i]->type == N_AND) == (S.status == 0)) run(up[i]->b);
			free(up);
			return S.status;
		}
		case N_IF:
			for (;;) {
				run(n->a);
				if (interrupted()) return S.status = 130;
				if (S.status == 0) return run(n->b);
				if (!n->c) return S.status = 0;
				if (n->c->type != N_IF) return run(n->c);
				n = n->c;
			}
		case N_WHILE: {
			int r = 0;
			for (;;) {
				run(n->a);
				if (interrupted()) return S.status = 130;
				if (S.status != 0) break;
				r = run(n->b);
			}
			return S.status = r;
		}
		case N_FOR: {
			struct sh_arena ar = { 0 };
			char **v;
			const char *e;
			int k;
			if (n->in) k = sh_expand(n->words, n->nwords, &ENV, &ar, &v, &e);
			else { const char *w = "\"$@\""; k = sh_expand(&w, 1, &ENV, &ar, &v, &e); }
			if (k < 0) { err(e, 0, 0); sh_arena_free(&ar); return S.status = 1; }
			int r = 0;
			for (int i = 0; i < k && !interrupted(); i++) { set_var(n->var, v[i]); r = run(n->b); }
			sh_arena_free(&ar);
			return S.status = interrupted() ? 130 : r;
		}
		}
		return S.status;
	}
	return S.status;
}

/* ---------------------------------------------------------------- reading */
/* a file the shell opened (a script, source) is read 256 bytes at a time; stdin a byte at a time: the commands
 * read the rest of it */
struct rbuf { int32_t n, i; char b[256]; };
/* one line from fd into *buf (grown); 1 a line, 0 the end */
static int read_line(int32_t fd, struct rbuf *rb, char **buf, size_t *cap)
{
	size_t n = 0;
	for (;;) {
		char c;
		int32_t r;
		if (rb) {
			if (rb->i == rb->n) { rb->n = mv_read(fd, rb->b, sizeof rb->b); rb->i = 0; }
			r = rb->n;
			if (r > 0) c = rb->b[rb->i++];
			else rb->n = rb->i = 0;
		} else r = mv_read(fd, &c, 1);
		if (r == MV_EINTR) { mv_signal_check(MV_SIG_BREAK); continue; }
		if (r <= 0) { if (!n) return 0; break; }
		if (c == '\n') break;
		if (n + 2 > *cap) {
			size_t nc = *cap ? *cap * 2 : 256;
			char *b = realloc(*buf, nc);
			if (!b) return 0;
			*buf = b;
			*cap = nc;
		}
		(*buf)[n++] = c;
	}
	if (!*buf) { *buf = malloc(1); *cap = 1; if (!*buf) return 0; }
	(*buf)[n] = 0;
	return 1;
}

static const char *make_prompt(int more)
{
	if (more) return "> ";
	const char *ps = get(0, "PS1");
	if (ps) return ps;
	char cwd[100];
	if (mv_getcwd(cwd, sizeof cwd) < 0) strcpy(cwd, "?");
	snprintf(S.prompt, sizeof S.prompt, "\033[1;34m%s>\033[0m ", cwd);
	return S.prompt;
}

/* a line typed: 1, 0 the end of input (Ctrl+D, the terminal gone); Ctrl+C: an empty line */
static int edit_line(int more, char **buf, size_t *cap)
{
	reap(1);
	tty_mode(MV_TTY_CRLF);
	S.ed.cols = tty_cols();
	ed_start(&S.ed, make_prompt(more));
	for (;;) {
		unsigned char c[64];
		int32_t r;
		if (S.npend) { r = S.npend; memcpy(c, S.pend, (size_t)r); S.npend = 0; }
		else {
			r = mv_read(0, c, sizeof c);
			if (mv_signal_check(MV_SIG_WINCH)) ed_resize(&S.ed, tty_cols());
			if (r == MV_EINTR) { mv_signal_check(MV_SIG_BREAK); if (hung_up()) return 0; continue; }
			if (r <= 0) { S.hup = 1; return 0; }
		}
		for (int32_t i = 0; i < r; i++) {
			int k = ed_key(&S.ed, c[i]);
			if (k == ED_NONE) continue;
			S.npend = r - i - 1;
			memcpy(S.pend, c + i + 1, (size_t)S.npend);
			if (k == ED_EOF) return more ? 2 : 0;          /* at "> ": the unfinished command dropped */
			size_t n = k == ED_DONE ? (size_t)S.ed.len : 0;
			if (n + 1 > *cap) { char *b = realloc(*buf, n + 1); if (!b) return 0; *buf = b; *cap = n + 1; }
			memcpy(*buf, S.ed.line, n);
			(*buf)[n] = 0;
			if (k == ED_INT) S.intr = 1;
			return 1;
		}
	}
}

/* commands from fd (0 interactive: the editor), or the text: each complete command as soon as it is whole */
static int run_text(const char *text, int fd)
{
	char *line = 0, *acc = 0;
	size_t cap = 0, alen = 0;
	struct rbuf *rb = !text && fd != 0 ? calloc(1, sizeof *rb) : 0;   /* not on the stack: source nests */
	int lineno = 0, first = 1, r = 0;           /* first: the line where the command being read began */
	const char *rest = text;
	for (;;) {
		int got;
		if (text) {
			if (!*rest) got = 0;
			else {
				const char *e = strchr(rest, '\n');
				size_t k = e ? (size_t)(e - rest) : strlen(rest);
				char *b = realloc(line, k + 1);
				if (!b) break;
				line = b;
				memcpy(line, rest, k);
				line[k] = 0;
				rest += k + (e ? 1 : 0);
				got = 1;
			}
		} else if (fd == 0 && S.interactive) got = edit_line(alen != 0, &line, &cap);
		else got = read_line(fd, rb, &line, &cap);
		if (got == 2) { err("the unfinished command dropped", 0, 0); alen = 0; continue; }
		if (!got) {
			if (alen) { err("the input ends inside a command", 0, 0); r = S.status = 2; }
			break;
		}
		lineno++;
		if (S.intr && fd == 0 && S.interactive) { S.intr = 0; alen = 0; continue; }   /* Ctrl+C at the prompt */
		if (fd == 0 && S.interactive) ed_history_add(&S.ed, line);                 /* each line typed */
		if (!alen) first = lineno;
		size_t k = strlen(line);
		char *b = realloc(acc, alen + k + 2);
		if (!b) break;
		acc = b;
		memcpy(acc + alen, line, k);
		alen += k;
		acc[alen++] = '\n';
		acc[alen] = 0;
		struct sh_arena ar = { 0 };
		struct sh_node *t;
		const char *e;
		int l;
		int p = sh_parse(acc, &ar, &t, &e, &l);
		if (p == SH_MORE) { sh_arena_free(&ar); continue; }
		alen = 0;
		if (p == SH_ERR) {
			char m[32];
			snprintf(m, sizeof m, "line %d: ", first + l - 1);
			err(S.interactive && fd == 0 ? "" : m, e, 0);
			r = S.status = 2;
			sh_arena_free(&ar);
			if (!S.interactive || fd != 0) break;
			continue;
		}
		if (t) {
			tty_mode(MV_TTY_ECHO | MV_TTY_CANON | MV_TTY_SIGNALS | MV_TTY_CRLF);
			S.intr = 0;
			mv_signal_check(MV_SIG_BREAK);
			r = run(t);
		}
		sh_arena_free(&ar);
		if (S.quit || S.hup) break;
		if (S.intr && !(fd == 0 && S.interactive)) break;       /* a script stops at Ctrl+C */
		S.intr = 0;
	}
	free(rb);
	free(line);
	free(acc);
	return r;
}

/* ---------------------------------------------------------------- Tab */
static char cbuf[4096];
static size_t cn;
static char *cadd(const char *a, size_t na, const char *b)
{
	size_t nb = strlen(b);
	if (cn + na + nb + 1 > sizeof cbuf) return 0;
	char *p = cbuf + cn;
	memcpy(p, a, na);
	memcpy(p + na, b, nb + 1);
	cn += na + nb + 1;
	return p;
}
/* names in dir starting with pre: into c (with head before each), directories with '/' */
static int names(const char *dir, const char *head, size_t nh, const char *pre, size_t np, int progs, char **c, int k, int max)
{
	DIR *d = opendir(*dir ? dir : ".");
	if (!d) return k;
	struct dirent *e;
	while ((e = readdir(d)) && k < max) {
		const char *nm = e->d_name;
		if (nm[0] == '.' && (np == 0 || pre[0] != '.')) continue;
		if (strncmp(nm, pre, np)) continue;
		char full[300], name[260];
		snprintf(full, sizeof full, "%s%s%s", *dir ? dir : ".", "/", nm);
		struct stat stt;
		int isdir = stat(full, &stt) == 0 && S_ISDIR(stt.st_mode);
		snprintf(name, sizeof name, "%s%s", nm, isdir ? "/" : "");
		size_t l = strlen(name);
		if (progs && !isdir) {
			if (l > 4 && !strcmp(name + l - 4, ".mvx")) name[l - 4] = 0;
			else continue;
		}
		int dup = 0;
		for (int i = 0; i < k; i++) if (!strcmp(c[i] + nh, name)) dup = 1;
		if (dup) continue;
		char *p = cadd(head, nh, name);
		if (p) c[k++] = p;
	}
	closedir(d);
	return k;
}
static int complete(void *ctx, const char *w, size_t n, int cmd, char **c, int max)
{
	(void)ctx;
	cn = 0;
	int k = 0;
	const char *slash = 0;
	for (size_t i = 0; i < n; i++) if (w[i] == '/') slash = w + i;
	if (cmd && !slash) {
		for (int i = 0; BUILTINS[i] && k < max; i++)
			if (!strncmp(BUILTINS[i], w, n)) { char *p = cadd("", 0, BUILTINS[i]); if (p) c[k++] = p; }
		const char *path = get(0, "PATH");
		char dir[200];
		for (const char *p = path ? path : PATH_DEFAULT; *p; ) {
			const char *e = strchr(p, ':');
			size_t l = e ? (size_t)(e - p) : strlen(p);
			if (l < sizeof dir) { memcpy(dir, p, l); dir[l] = 0; k = names(dir, "", 0, w, n, 1, c, k, max); }
			p += l + (e ? 1 : 0);
		}
		return k;
	}
	char dir[256];
	size_t hl = slash ? (size_t)(slash - w + 1) : 0;
	if (hl >= sizeof dir) return 0;
	memcpy(dir, w, hl);
	dir[hl] = 0;
	if (hl > 1) dir[hl - 1] = 0;            /* "a/b/" -> "a/b"; "/" stays */
	return names(dir, w, hl, w + hl, n - hl, 0, c, k, max);
}
static void ed_out(void *ctx, const char *s, size_t n) { (void)ctx; mv_write(1, s, (uint32_t)n); }

int main(int argc, char **argv)
{
	S.name = argv[0] ? argv[0] : "sh";
	S.errfd = 2;
	if (!mv_getenv("PATH")) mv_setenv("PATH", PATH_DEFAULT);
	ed_init(&S.ed, 80);
	S.ed.out = ed_out;
	S.ed.complete = complete;
	int r;
	if (argc > 2 && !strcmp(argv[1], "-c")) {
		if (argc > 3) { S.name = argv[3]; S.args = (const char *const *)argv + 4; S.nargs = argc - 4; }
		r = run_text(argv[2], -1);
	} else if (argc > 1) {
		int32_t f = mv_open(argv[1], MV_O_RDONLY, 0);
		if (f < 0) { err(argv[1], ": cannot open", 0); return 127; }
		S.name = argv[1];
		S.args = (const char *const *)argv + 2;
		S.nargs = argc - 2;
		r = run_text(0, f);
		mv_close(f);
	} else {
		S.interactive = mv_isatty(0) == 1;
		r = run_text(0, 0);
		if (S.interactive && !S.hup && !S.quit) wr(1, "exit\n");
	}
	end_jobs();
	if (S.interactive && !S.hup) tty_mode(MV_TTY_ECHO | MV_TTY_CANON | MV_TTY_SIGNALS | MV_TTY_CRLF);
	ed_free(&S.ed);
	return S.quit ? S.quit_code : r;
}
