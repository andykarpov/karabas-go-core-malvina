/* Malvina OS (О5.6): the commands' shared part, see cmd.h */
#include "cmd.h"
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __MALVINA_OS
#include "exec.h"
#include "dos.h"
#else
#include <sys/ioctl.h>
#include <sys/wait.h>
extern char **environ;
#endif

const char *cmd_name = "cmd";

void cmd_usage(const char *usage)
{
	out_flush();
	char b[200];
	int n = snprintf(b, sizeof b, "usage: %s\n", usage);
	if (n > 0 && write(2, b, (size_t)n < sizeof b ? (size_t)n : sizeof b - 1) < 0) { /* nowhere to tell */ }
	exit(2);
}

int cmd_opts(int argc, char **argv, const char *spec, const char *usage, unsigned char on[128], char *val[128])
{
	memset(on, 0, 128);
	memset(val, 0, 128 * sizeof *val);
	int i = 1;
	for (; i < argc; i++) {
		const char *a = argv[i];
		if (a[0] != '-' || !a[1]) break;
		if (!strcmp(a, "--")) { i++; break; }
		for (const char *p = a + 1; *p; p++) {
			const char *s = (unsigned char)*p < 128 && *p != ':' ? strchr(spec, *p) : 0;
			if (!s) {
				char w[40];
				snprintf(w, sizeof w, "-%c", *p);
				errs(w, "bad option");
				cmd_usage(usage);
			}
			if (on[(int)*p] < 255) on[(int)*p]++;
			if (s[1] == ':') {
				if (p[1]) val[(int)*p] = (char *)p + 1;
				else if (i + 1 < argc) val[(int)*p] = argv[++i];
				else {
					char w[40];
					snprintf(w, sizeof w, "-%c", *p);
					errs(w, "needs a value");
					cmd_usage(usage);
				}
				break;
			}
		}
	}
	return i;
}

/* ---- output */
static char ob[1024];
static size_t on_;

static void put_all(int fd, const char *p, size_t n)
{
	while (n) {
		ssize_t r = write(fd, p, n);
		if (r < 0 && errno == EINTR) cmd_stop();
		if (r <= 0) {
			int e = r < 0 ? errno : EIO;
			if (fd == 1 && e != EPIPE) { on_ = 0; err("write", e); }
			exit(fd == 1 && e == EPIPE ? 0 : 1);    /* the reader went (head): done, as a Unix SIGPIPE ends it */
		}
		p += r;
		n -= (size_t)r;
	}
}
void out_flush(void)
{
	size_t n = on_;
	on_ = 0;
	if (n) put_all(1, ob, n);
}
void out(const void *p, size_t n)
{
	const char *s = p;
	while (n) {
		if (on_ == sizeof ob) out_flush();
		size_t k = sizeof ob - on_ < n ? sizeof ob - on_ : n;
		memcpy(ob + on_, s, k);
		on_ += k;
		s += k;
		n -= k;
	}
}
void outs(const char *s) { out(s, strlen(s)); }
void outc(char c) { out(&c, 1); }
void outf(const char *f, ...)
{
	char b[512];
	va_list ap;
	va_start(ap, f);
	int n = vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	if (n > 0) out(b, (size_t)n < sizeof b ? (size_t)n : sizeof b - 1);
}

/* ---- messages */
const char *cmd_strerror(int e)
{
	switch (e) {
	case ENOENT: return "no such file or directory";
	case EEXIST: return "already exists";
	case ENOTDIR: return "not a directory";
	case EISDIR: return "is a directory";
	case ENOTEMPTY: return "directory not empty";
	case EACCES: case EPERM: return "not allowed";
	case ENOSPC: return "no room left";
	case EROFS: return "read-only volume";
	case EXDEV: return "on another volume";
	case ENOMEM: return "out of memory";
	case EBUSY: return "busy";
	case EINVAL: return "invalid";
	case EIO: return "input / output error";
	case ENAMETOOLONG: return "name too long";
	case EMFILE: case ENFILE: return "too many open files";
	case ESRCH: return "no such process";
	case ENODEV: case ENXIO: return "no medium";
	default: return strerror(e);
	}
}
int errs(const char *what, const char *why)
{
	out_flush();
	char b[600];
	int n = snprintf(b, sizeof b, "%s: %s: %s\n", cmd_name, what, why);
	if (n > 0 && write(2, b, (size_t)n < sizeof b ? (size_t)n : sizeof b - 1) < 0) { /* nowhere to tell */ }
	return 1;
}
int err(const char *what, int e) { return errs(what, cmd_strerror(e)); }

void *xmalloc(size_t n)
{
	void *p = malloc(n ? n : 1);
	if (!p) { errs("memory", cmd_strerror(ENOMEM)); exit(1); }
	return p;
}

/* ---- Ctrl+C */
int cmd_break(void)
{
#ifdef __MALVINA_OS
	return mv_signal_check(MV_SIG_BREAK) != 0;
#else
	return 0;
#endif
}
void cmd_stop(void)
{
	on_ = 0;                                /* what is not out yet is dropped: the user asked to stop */
	exit(130);
}

ssize_t cmd_read(int fd, void *p, size_t n)
{
	out_flush();
	for (;;) {
		ssize_t r = read(fd, p, n);
		if (r < 0 && errno == EINTR) cmd_stop();
		if (r >= 0 && cmd_break()) cmd_stop();
		return r;
	}
}

int cmd_open_in(const char *path)
{
	if (!strcmp(path, "-")) return 0;
	int fd = open(path, O_RDONLY);
	if (fd < 0) { err(path, errno); return -1; }
	struct stat st;
	if (fstat(fd, &st) == 0 && S_ISDIR(st.st_mode)) { close(fd); err(path, EISDIR); return -1; }
	return fd;
}

/* ---- lines */
void lines_open(struct lines *l, int fd)
{
	memset(l, 0, sizeof *l);
	l->fd = fd;
	l->cap = 4096;
	l->buf = xmalloc(l->cap);
}
ssize_t lines_next(struct lines *l, char **line)
{
	/* the line given last time passed over: no move per line (on the 68000 that was most of the time of head);
	 * what is left is moved to the start only when the buffer must take more */
	l->at += l->len;
	l->len = 0;
	size_t from = l->at;
	for (;;) {
		char *nl = memchr(l->buf + from, '\n', l->n - from);
		if (nl) { l->len = (size_t)(nl - (l->buf + l->at)) + 1; break; }
		if (l->end) { l->len = l->n - l->at; break; }
		if (l->at) {
			memmove(l->buf, l->buf + l->at, l->n - l->at);
			l->n -= l->at;
			l->at = 0;
		}
		from = l->n;
		if (l->n + 1 >= l->cap) {          /* a byte always free past the data: a caller may put a 0 after a line */
			char *b = realloc(l->buf, l->cap * 2);
			if (!b) { errno = ENOMEM; return -1; }
			l->buf = b;
			l->cap *= 2;
		}
		ssize_t r = cmd_read(l->fd, l->buf + l->n, l->cap - l->n - 1);
		if (r < 0) return -1;
		if (r == 0) l->end = 1;
		l->n += (size_t)r;
	}
	*line = l->buf + l->at;
	return (ssize_t)l->len;
}
void lines_close(struct lines *l) { free(l->buf); l->buf = 0; }

/* ---- paths */
char *path_join(const char *a, const char *b)
{
	size_t na = strlen(a), nb = strlen(b);
	while (na > 1 && a[na - 1] == '/') na--;
	char *p = xmalloc(na + nb + 2);
	memcpy(p, a, na);
	size_t k = na;
	if (!(na == 1 && a[0] == '/')) p[k++] = '/';
	memcpy(p + k, b, nb + 1);
	return p;
}
const char *path_base(const char *p)
{
	const char *b = p;
	for (const char *s = p; *s; s++) if (*s == '/' && s[1]) b = s + 1;
	return b;
}
char *path_abs(const char *p)
{
	char cwd[512];
	const char *base = "";
	if (p[0] != '/') { if (!getcwd(cwd, sizeof cwd)) strcpy(cwd, "/"); base = cwd; }
	size_t n = strlen(base) + strlen(p) + 3;
	char *in = xmalloc(n), *o = xmalloc(n);
	snprintf(in, n, "%s/%s", base, p);
	size_t k = 0;
	for (char *s = in; *s;) {
		while (*s == '/') s++;
		if (!*s) break;
		char *e = s;
		while (*e && *e != '/') e++;
		size_t len = (size_t)(e - s);
		if (len == 1 && s[0] == '.') ;
		else if (len == 2 && s[0] == '.' && s[1] == '.') { while (k && o[k - 1] != '/') k--; if (k) k--; }
		else { o[k++] = '/'; memcpy(o + k, s, len); k += len; }
		s = e;
	}
	if (!k) o[k++] = '/';
	o[k] = 0;
	free(in);
	return o;
}
int path_under(const char *dir, const char *p)
{
	size_t n = strlen(dir);
	if (n == 1) return 1;                   /* "/" */
	return !strncasecmp(dir, p, n) && (p[n] == 0 || p[n] == '/');
}

int is_dir(const char *p)
{
	struct stat st;
	return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

int term_cols(int fd)
{
	if (!isatty(fd)) return 0;
#ifdef __MALVINA_OS
	struct mv_tty t;
	memset(&t, 0, sizeof t);
	t.size = sizeof t;
	return mv_tty_get(fd, &t) == 0 && t.cols ? t.cols : 80;
#else
	struct winsize w;
	return ioctl(fd, TIOCGWINSZ, &w) == 0 && w.ws_col ? w.ws_col : 80;
#endif
}

size_t u8_cols(const char *s)
{
	size_t n = 0;
	for (; *s; s++) if (((unsigned char)*s & 0xC0) != 0x80) n++;
	return n;
}

void u8_fold(char *s, size_t n)
{
	unsigned char *p = (unsigned char *)s;
	for (size_t i = 0; i < n; i++) {
		if (p[i] >= 'A' && p[i] <= 'Z') p[i] += 32;
		else if (p[i] == 0xD0 && i + 1 < n) {
			unsigned char c = p[i + 1];
			if (c >= 0x90 && c <= 0x9F) p[i + 1] = c + 0x20;                         /* А-П -> а-п */
			else if (c >= 0xA0 && c <= 0xAF) { p[i] = 0xD1; p[i + 1] = c - 0x20; }    /* Р-Я -> р-я */
			else if (c >= 0x80 && c <= 0x8F) { p[i] = 0xD1; p[i + 1] = c + 0x10; }    /* Ѐ-Џ (Ё) -> ѐ-џ (ё) */
			i++;
		}
	}
}

/* ---- О9.6а: programs */
static int is_prog(const char *p)
{
	struct stat st;
	if (stat(p, &st) != 0 || !S_ISREG(st.st_mode)) return 0;
#ifdef __MALVINA_OS
	return 1;
#else
	return access(p, X_OK) == 0;
#endif
}
int cmd_which(const char *name, char *out, size_t n)
{
	if (!*name) return 0;
	if (strchr(name, '/')) { snprintf(out, n, "%s", name); return is_prog(out); }
	const char *path = getenv("PATH");
#ifdef __MALVINA_OS
	if (!path) path = "/disk/System/Bin:.";
#else
	if (!path) path = "/usr/bin:/bin";
#endif
	for (const char *p = path; *p; ) {
		const char *e = strchr(p, ':');
		int l = (int)(e ? (size_t)(e - p) : strlen(p));
		if (l) {
			snprintf(out, n, "%.*s/%s", l, p, name);
			if (is_prog(out)) return 1;
#ifdef __MALVINA_OS
			snprintf(out, n, "%.*s/%s.mvx", l, p, name);
			if (is_prog(out)) return 1;
#endif
		}
		p += l + (e ? 1 : 0);
	}
	return 0;
}
char *const *cmd_environ(void)
{
#ifdef __MALVINA_OS
	return (char *const *)mv_environ();
#else
	return environ;
#endif
}
int cmd_run(char *const *argv, char *const *envp)
{
	char path[1024];
	out_flush();
	if (!cmd_which(argv[0], path, sizeof path)) { errs(argv[0], "not found"); return 127; }
#ifdef __MALVINA_OS
	struct mv_exec x = { sizeof x, path, (const char *const *)argv, (const char *const *)envp, 0, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t t = mv_exec(&x);
	if (t < 0) { errs(argv[0], t == MV_ENOENT ? "not found" : "cannot run"); return t == MV_ENOENT ? 127 : 126; }
	int32_t code = 0, r;
	int broke = 0;
	while ((r = mv_proc_wait(t, &code, 50000)) != t) {
		/* Ctrl+C (the wait ends with MV_EINTR, or it came between): to the child, it decides */
		if (r == MV_EINTR || (r == MV_ETIMEDOUT && mv_signal_check(MV_SIG_BREAK))) { broke = 1; mv_signal(t, MV_SIG_BREAK); continue; }
		if (r != MV_ETIMEDOUT) return 126;
	}
	if (code < 0 || code > 255) return code < 0 && broke ? 130 : 128 + (code & 0x7F);   /* as sh (wait_fg) */
	return (int)code;
#else
	pid_t p = fork();
	if (p < 0) { err(argv[0], errno); return 126; }
	if (!p) {
		if (envp) environ = (char **)envp;
		execv(path, argv);
		_exit(126);
	}
	int st = 0;
	while (waitpid(p, &st, 0) < 0 && errno == EINTR) ;
	return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
#endif
}
