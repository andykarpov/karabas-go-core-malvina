/* tail [-n [+]N | -N] [-c [+]N] [-f] [FILE...]: the last N lines (10) or bytes of each; +N: from the Nth on.
 * A file that can seek is read from its end (a big one is not read through); a pipe keeps only the last N.
 * -f: then waits for more (the last file; not for a pipe) until Ctrl+C, the file open only while read (a writer
 * can open it); a file cut shorter: read again from its start. With more than one file "==> name <==" before each. (О9.6а) */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <sys/stat.h>
#include <fcntl.h>
#include "cmd.h"

#define USAGE "tail [-n N] [-c N] [-f] [FILE...]"
#define CH 4096

static char buf[CH];
static int copy(int fd, const char *name)       /* the rest of fd to stdout */
{
	ssize_t r;
	while ((r = cmd_read(fd, buf, sizeof buf)) > 0) out(buf, (size_t)r);
	return r < 0 ? err(name, errno) : 0;
}
static int skip(int fd, long n, int bytes, const char *name)    /* +N: the first n-1 lines / bytes passed over */
{
	if (bytes) {
		while (n > 1) {
			ssize_t r = cmd_read(fd, buf, n - 1 < CH ? (size_t)(n - 1) : CH);
			if (r < 0) return err(name, errno);
			if (!r) return 0;
			n -= r;
		}
		return copy(fd, name);
	}
	struct lines l;
	lines_open(&l, fd);
	char *s;
	ssize_t r = 1;
	for (long k = 1; (r = lines_next(&l, &s)) > 0; k++) if (k >= n) out(s, (size_t)r);
	int e = r < 0 ? errno : 0;
	lines_close(&l);
	return e ? err(name, e) : 0;
}
/* a file that seeks: where its last n lines / bytes start */
static off_t from_end(int fd, off_t size, long n, int bytes)
{
	if (bytes) return size > n ? size - n : 0;
	if (!n) return size;
	off_t pos = size;
	long seen = 0;
	int first = 1;
	while (pos > 0) {
		size_t k = pos > CH ? CH : (size_t)pos;
		pos -= (off_t)k;
		if (lseek(fd, pos, SEEK_SET) < 0 || cmd_read(fd, buf, k) != (ssize_t)k) return -1;
		for (size_t i = k; i-- > 0; ) {
			if (first) { first = 0; if (buf[i] == '\n') continue; }   /* the file's last '\n' ends its last line */
			if (buf[i] == '\n' && ++seen == n) return pos + (off_t)i + 1;
		}
	}
	return 0;
}
/* a pipe: the last n lines kept (each its own block), or the last n bytes in a ring */
static int last_of_pipe(int fd, long n, int bytes, const char *name)
{
	if (bytes) {
		char *ring = n ? xmalloc((size_t)n) : 0;
		long at = 0, len = 0;
		ssize_t r;
		while ((r = cmd_read(fd, buf, sizeof buf)) > 0)
			for (ssize_t i = 0; i < r && n; i++) { ring[at] = buf[i]; at = (at + 1) % n; if (len < n) len++; }
		if (r < 0) { free(ring); return err(name, errno); }
		long s = (at - len + n) % (n ? n : 1);
		for (long i = 0; i < len; i++) outc(ring[(s + i) % n]);
		free(ring);
		return 0;
	}
	char **ln = n ? xmalloc((size_t)n * sizeof *ln) : 0;
	size_t *lz = n ? xmalloc((size_t)n * sizeof *lz) : 0;
	long at = 0, len = 0;
	struct lines l;
	lines_open(&l, fd);
	char *s;
	ssize_t r;
	while ((r = lines_next(&l, &s)) > 0) {
		if (!n) continue;
		if (len == n) free(ln[at]); else len++;
		ln[at] = xmalloc((size_t)r);
		memcpy(ln[at], s, (size_t)r);
		lz[at] = (size_t)r;
		at = (at + 1) % n;
	}
	int e = r < 0 ? errno : 0;
	lines_close(&l);
	for (long i = 0; i < len; i++) { long k = (at - len + i + n) % n; out(ln[k], lz[k]); free(ln[k]); }
	free(ln);
	free(lz);
	return e ? err(name, e) : 0;
}
static int tail(int fd, long n, int plus, int bytes, const char *name)
{
	if (plus) return skip(fd, n, bytes, name);
	struct stat st;
	off_t size;
	if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && (size = lseek(fd, 0, SEEK_END)) >= 0) {
		off_t s = from_end(fd, size, n, bytes);
		if (s < 0 || lseek(fd, s, SEEK_SET) < 0) return err(name, errno ? errno : EIO);
		return copy(fd, name);
	}
	return last_of_pipe(fd, n, bytes, name);
}
static void follow(int fd, const char *name)    /* -f: more as it comes, until Ctrl+C */
{
	struct stat st;
	if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) return;
	off_t at = lseek(fd, 0, SEEK_CUR);
	close(fd);                              /* not kept open: FAT locks a file open for reading against writers */
	for (;;) {
		out_flush();
		struct timespec t = { 0, 200000000 };
		if (nanosleep(&t, 0) < 0 && errno == EINTR) cmd_stop();
		if (cmd_break()) cmd_stop();
		if (stat(name, &st) != 0 || st.st_size == at) continue;
		if (st.st_size < at) { errs(name, "file truncated"); at = 0; }
		if ((fd = open(name, O_RDONLY)) < 0) continue;
		ssize_t r = 0;
		if (lseek(fd, at, SEEK_SET) >= 0)
			while ((r = cmd_read(fd, buf, sizeof buf)) > 0) { out(buf, (size_t)r); at += r; }
		close(fd);
	}
}

int main(int argc, char **argv)
{
	cmd_name = "tail";
	long n = 10;
	char *nv = 0;
	if (argc > 1 && argv[1][0] == '-' && argv[1][1] >= '0' && argv[1][1] <= '9') {   /* -N */
		nv = argv[1] + 1;
		argv[1] = argv[0];
		argv++;
		argc--;
	}
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "n:c:f", USAGE, on, val), bad = 0, bytes = 0, plus = 0;
	if (val['n']) nv = val['n'];
	if (val['c']) { nv = val['c']; bytes = 1; }
	if (nv) {
		char *e;
		if (*nv == '+') { plus = 1; nv++; }
		n = strtol(nv, &e, 10);
		if (*e || e == nv || n < 0) { errs(nv, bytes ? "not a number of bytes" : "not a number of lines"); cmd_usage(USAGE); }
	}
	int many = argc - i > 1, last = -1;
	if (i == argc) bad |= tail(0, n, plus, bytes, "stdin");
	for (int k = i; k < argc; k++) {
		int fd = cmd_open_in(argv[k]);
		if (fd < 0) { bad = 1; continue; }
		if (many) outf("%s==> %s <==\n", k > i ? "\n" : "", argv[k]);
		bad |= tail(fd, n, plus, bytes, argv[k]);
		if (on['f'] && k == argc - 1) last = fd;
		else if (fd) close(fd);
	}
	if (on['f'] && last >= 0) follow(last, argv[argc - 1]);
	out_flush();
	return bad;
}
