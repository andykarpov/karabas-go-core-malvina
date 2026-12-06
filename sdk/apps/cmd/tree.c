/* Malvina OS (О5.6): copying and removing trees, see tree.h. A directory is read whole before it is
 * changed (FAT: entries removed under an open directory). Ctrl+C is checked at every file. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "cmd.h"
#include "tree.h"

static int by_name(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

char **dir_names(const char *dir, int all, int *n)
{
	DIR *d = opendir(dir);
	if (!d) return 0;
	int cap = 16, k = 0;
	char **v = xmalloc(sizeof *v * (size_t)cap);
	struct dirent *e;
	errno = 0;
	while ((e = readdir(d))) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		if (!all && e->d_name[0] == '.') continue;
		if (k == cap) {
			char **w = realloc(v, sizeof *v * (size_t)(cap *= 2));
			if (!w) { free_names(v, k); closedir(d); errno = ENOMEM; return 0; }
			v = w;
		}
		size_t len = strlen(e->d_name) + 1;
		v[k] = xmalloc(len);
		memcpy(v[k++], e->d_name, len);
	}
	int e2 = errno;
	closedir(d);
	if (e2 && e2 != ENOENT) { free_names(v, k); errno = e2; return 0; }
	qsort(v, (size_t)k, sizeof *v, by_name);
	*n = k;
	return v;
}
void free_names(char **v, int n)
{
	for (int i = 0; i < n; i++) free(v[i]);
	free(v);
}

const char *target_of(const char *src, const char *dst, int dst_dir, char **own)
{
	*own = 0;
	if (!dst_dir) return dst;
	return *own = path_join(dst, path_base(src));
}

static int copy_file(const char *from, const char *to)
{
	int in = open(from, O_RDONLY);
	if (in < 0) return err(from, errno);
	int o = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (o < 0) { int e = errno; close(in); return err(to, e); }
	char *b = xmalloc(4096);
	ssize_t r;
	int bad = 0;
	while ((r = read(in, b, 4096)) > 0) {
		if (cmd_break()) { close(o); unlink(to); cmd_stop(); }
		for (ssize_t done = 0; done < r;) {
			ssize_t w = write(o, b + done, (size_t)(r - done));
			if (w <= 0) { bad = err(to, w < 0 ? errno : ENOSPC); break; }
			done += w;
		}
		if (bad) break;
	}
	if (r < 0 && errno == EINTR) { close(o); unlink(to); cmd_stop(); }
	if (r < 0 && !bad) bad = err(from, errno);
	free(b);
	close(in);
	if (close(o) < 0 && !bad) bad = err(to, errno);
	if (bad) unlink(to);                    /* no half file left */
	return bad;
}

int copy_tree(const char *from, const char *to, int recurse)
{
	if (cmd_break()) cmd_stop();
	struct stat st;
	if (stat(from, &st) < 0) return err(from, errno);
	char *a = path_abs(from), *b = path_abs(to);
	int same = !strcasecmp(a, b), inside = S_ISDIR(st.st_mode) && path_under(a, b);
	free(a);
	free(b);
	if (same) return errs(from, "the same file");     /* FAT: names differ in case only - one file */
	if (!S_ISDIR(st.st_mode)) return copy_file(from, to);
	if (!recurse) return errs(from, "is a directory (cp -r copies it)");
	if (inside) return errs(from, "a directory into itself");
	if (mkdir(to, 0755) < 0 && !(errno == EEXIST && is_dir(to))) return err(to, errno);
	int n, bad = 0;
	char **v = dir_names(from, 1, &n);
	if (!v) return err(from, errno);
	for (int i = 0; i < n; i++) {
		char *f = path_join(from, v[i]), *t = path_join(to, v[i]);
		bad |= copy_tree(f, t, 1);
		free(f);
		free(t);
	}
	free_names(v, n);
	return bad;
}

int remove_tree(const char *p, int recurse, int force)
{
	if (cmd_break()) cmd_stop();
	struct stat st;
	if (stat(p, &st) < 0) return force && errno == ENOENT ? 0 : err(p, errno);
	if (!S_ISDIR(st.st_mode)) return unlink(p) < 0 ? err(p, errno) : 0;
	if (!recurse) return errs(p, "is a directory (rm -r removes it)");
	int n, bad = 0;
	char **v = dir_names(p, 1, &n);
	if (!v) return err(p, errno);
	for (int i = 0; i < n; i++) {
		char *f = path_join(p, v[i]);
		bad |= remove_tree(f, 1, force);
		free(f);
	}
	free_names(v, n);
	if (!bad && rmdir(p) < 0) bad = err(p, errno);
	return bad;
}
