/* Malvina OS, Files.mvx and Malvina Commander (apps/common, О9.2; О6.2 в, slice 3): what is done to files, no window here. OS-API 61 (г): the trash is the
 * folder .Trash in the root of each volume (made at its first use); a name taken there: "имя (2).txt", "имя (3).txt"…;
 * where it came from: the line "<name in the trash> = <old path>" in .Trash/.info. Restored: to the old path (its
 * folders made); emptied: all gone, .info too. A folder is deleted depth first; its entries are read before going
 * down (one directory open at a time: a process has 32 descriptors). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "fileops.h"

#define INFO_MAX 65536                  /* .info read whole: 64 KB at most (~500 entries of long paths) */

#define LOWER(c) ((c) >= 'A' && (c) <= 'Z' ? (c) + 32 : (c))
static uint32_t cp_next(const char **s)  /* a UTF-8 character, folded for comparing (Latin, Cyrillic) */
{
	const uint8_t *p = (const uint8_t *)*s;
	uint32_t c = *p++;
	if (c >= 0xC0 && (*p & 0xC0) == 0x80) {
		if (c < 0xE0) c = (c & 0x1F) << 6 | (*p++ & 0x3F);
		else if (c < 0xF0 && (p[1] & 0xC0) == 0x80) { c = (c & 0x0F) << 12 | (p[0] & 0x3F) << 6 | (p[1] & 0x3F); p += 2; }
	}
	*s = (const char *)p;
	c = LOWER(c);
	if (c >= 0x410 && c <= 0x42F) c += 0x20;
	else if (c >= 0x400 && c <= 0x40F) c += 0x50;
	if (c == 0x451) c = 0x435 * 2 + 1;     /* ё right after е */
	else if (c >= 0x436 && c < 0x450) c = c * 2 + 2;
	else if (c >= 0x430 && c <= 0x435) c = c * 2;
	return c;
}
/* О9.2: from files.c, shared with Malvina Commander */
int name_cmp(const char *a, const char *b)
{
	while (*a && *b) {
		uint32_t x = (uint8_t)*a, y = (uint8_t)*b;
		if (x < 0x80 && y < 0x80) {     /* the usual case: no decoding */
			x = LOWER(x); y = LOWER(y);
			if (x != y) return x < y ? -1 : 1;
			a++; b++;
			continue;
		}
		x = cp_next(&a); y = cp_next(&b);
		if (x != y) return x < y ? -1 : 1;
	}
	return *a ? 1 : *b ? -1 : 0;
}
int name_ok(const char *s)
{
	if (!s[0] || !strcmp(s, ".") || !strcmp(s, "..")) return 0;
	for (; *s; s++) if (strchr("/\\:*?\"<>|", *s) || (uint8_t)*s < 32) return 0;
	return 1;
}
int exists(const char *p)
{
	struct mv_stat st = { .size = sizeof st };
	return mv_stat(p, &st) == 0;
}
static int is_dir(const char *p)
{
	struct mv_stat st = { .size = sizeof st };
	return mv_stat(p, &st) == 0 && (st.mode & MV_S_IFMT) == MV_S_IFDIR;
}
int join(char *o, const char *dir, const char *name)
{
	return (size_t)snprintf(o, FPATH, "%s/%s", dir, name) < FPATH;
}

/* the names in a folder (not . / ..): a malloc'd block of names one after another, *n of them; NULL: none / error */
static char *names(const char *dir, int32_t *n, int32_t *err)
{
	int32_t d = mv_opendir(dir);
	*n = 0;
	if (d < 0) { *err = d; return 0; }
	struct mv_dirent de = { .size = sizeof de };
	char *b = 0;
	uint32_t used = 0, cap = 0;
	int32_t r;
	while ((r = mv_readdir(d, &de)) == 0) {
		if (!strcmp(de.name, ".") || !strcmp(de.name, "..")) continue;
		uint32_t l = (uint32_t)strlen(de.name) + 1;
		if (used + l > cap) {
			uint32_t c = cap ? cap * 2 : 1024;
			while (c < used + l) c *= 2;
			char *nb = realloc(b, c);
			if (!nb) { r = MV_ENOMEM; break; }
			b = nb; cap = c;
		}
		memcpy(b + used, de.name, l);
		used += l;
		(*n)++;
	}
	mv_close(d);
	*err = r == MV_ENOENT ? 0 : r;
	if (*err) { free(b); *n = 0; return 0; }
	return b;
}

int32_t rm_tree(const char *p)
{
	if (!is_dir(p)) return mv_unlink(p);
	int32_t n, err;
	char *b = names(p, &n, &err);
	if (err) return err;
	char *s = b;
	for (int32_t k = 0; k < n && !err; k++, s += strlen(s) + 1) {
		char c[FPATH];
		err = join(c, p, s) ? rm_tree(c) : MV_EINVAL;
	}
	free(b);
	return err ? err : mv_rmdir(p);
}
int32_t count_in(const char *dir)       /* entries, MV_E* */
{
	int32_t n, err;
	free(names(dir, &n, &err));
	return err ? err : n;
}

/* ---------------------------------------------------------------- the trash */
int trash_of(char *t, const char *p)    /* "/<volume>/.Trash" of p: 1, 0 (not on a volume) */
{
	const char *s = strchr(p + 1, '/');
	size_t l = s ? (size_t)(s - p) : strlen(p);
	if (p[0] != '/' || l + 8 > FPATH) return 0;
	memcpy(t, p, l);
	strcpy(t + l, "/.Trash");
	return 1;
}
int in_a_trash(const char *p)           /* p is a trash or in one */
{
	char t[FPATH];
	size_t l;
	return trash_of(t, p) && !strncasecmp(p, t, l = strlen(t)) && (p[l] == 0 || p[l] == '/');
}
static int32_t info_read(const char *t, char **out, int32_t *len)
{
	char ip[FPATH];
	*out = 0; *len = 0;
	if (!join(ip, t, ".info")) return MV_EINVAL;
	int32_t fd = mv_open(ip, MV_O_RDONLY, 0);
	if (fd == MV_ENOENT) return 0;
	if (fd < 0) return fd;
	char *b = malloc(INFO_MAX + 1);
	int32_t n = b ? mv_read(fd, b, INFO_MAX) : MV_ENOMEM;
	mv_close(fd);
	if (n < 0) { free(b); return n; }
	b[n] = 0;
	*out = b; *len = n;
	return 0;
}
static int32_t info_write(const char *t, const char *b, int32_t n)
{
	char ip[FPATH];
	if (!join(ip, t, ".info")) return MV_EINVAL;
	if (!n) { int32_t r = mv_unlink(ip); return r == MV_ENOENT ? 0 : r; }
	int32_t fd = mv_open(ip, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return fd;
	int32_t r = mv_write(fd, b, (uint32_t)n);
	mv_close(fd);
	return r < 0 ? r : r == n ? 0 : MV_EIO;
}
/* the line of name in the .info text: its start, its end (after \n), the old path in old; NULL: none */
static char *info_find(char *b, const char *name, char **end, char *old)
{
	size_t l = strlen(name);
	for (char *s = b; s && *s; ) {
		char *e = strchr(s, '\n');
		e = e ? e + 1 : s + strlen(s);
		if (!strncmp(s, name, l) && !strncmp(s + l, " = ", 3)) {
			size_t m = (size_t)(e - s) - l - 3;
			while (m && (s[l + 3 + m - 1] == '\n' || s[l + 3 + m - 1] == '\r')) m--;
			if (m >= FPATH) return 0;
			memcpy(old, s + l + 3, m);
			old[m] = 0;
			*end = e;
			return s;
		}
		s = e;
	}
	return 0;
}
int32_t trash_info(const char *t, char **out)   /* О34: the trash t's .info text (malloc; NULL none) */
{
	int32_t n;
	return info_read(t, out, &n);
}
int trash_note(char *b, const char *name, char *old)   /* О34: where name came from, by that text: 1, 0 no note */
{
	char *end;
	return b && info_find(b, name, &end, old) != 0;
}
/* a free name in dir for name: name, "name (2).ext", "name (3).ext"… */
int free_name(char *o, const char *dir, const char *name)
{
	char p[FPATH];
	if (!join(p, dir, name)) return 0;
	if (!exists(p)) { strcpy(o, name); return 1; }
	const char *dot = strrchr(name, '.');
	size_t stem = dot && dot != name ? (size_t)(dot - name) : strlen(name);
	for (int k = 2; k < 1000; k++) {
		if ((size_t)snprintf(o, FPATH, "%.*s (%d)%s", (int)stem, name, k, name + stem) >= FPATH || !join(p, dir, o)) return 0;
		if (!exists(p)) return 1;
	}
	return 0;
}
int32_t trash_put(const char *p, char *got)
{
	char t[FPATH], to[FPATH];
	const char *name = strrchr(p, '/');
	if (!name || !trash_of(t, p)) return MV_EINVAL;
	name++;
	int32_t r = mv_mkdir(t, 0755);          /* at the first use */
	if (r < 0 && r != MV_EEXIST) return r;
	if (!free_name(got, t, name) || !join(to, t, got)) return MV_EINVAL;
	char *b;
	int32_t n;
	if ((r = info_read(t, &b, &n)) < 0) return r;
	if ((r = mv_rename(p, to)) < 0) { free(b); return r; }
	size_t ll = strlen(got) + strlen(p) + 5;
	char *nb = realloc(b, (size_t)n + ll + 1);
	if (!nb) { free(b); return MV_ENOMEM; }
	n += sprintf(nb + n, "%s = %s\n", got, p);
	r = info_write(t, nb, n);
	free(nb);
	return r;
}
static int32_t mkdirs(const char *p)    /* p's folders made (not p) */
{
	char q[FPATH];
	strcpy(q, p);
	for (char *s = strchr(q + 1, '/'); s; s = strchr(s + 1, '/')) {
		char *n = strchr(s + 1, '/');
		if (!n) break;
		*n = 0;
		int32_t r = mv_mkdir(q, 0755);
		*n = '/';
		if (r < 0 && r != MV_EEXIST) return r;
	}
	return 0;
}
int32_t trash_restore(const char *t, const char *name, char *old)
{
	char *b, *end, from[FPATH];
	int32_t n, r;
	if ((r = info_read(t, &b, &n)) < 0) return r;
	char *s = b ? info_find(b, name, &end, old) : 0;
	if (!s) { free(b); return MV_ENOENT; }
	if (exists(old)) { free(b); return MV_EEXIST; }
	if (!join(from, t, name) || (r = mkdirs(old)) < 0 || (r = mv_rename(from, old)) < 0) { free(b); return r < 0 ? r : MV_EINVAL; }
	memmove(s, end, strlen(end) + 1);
	r = info_write(t, b, (int32_t)strlen(b));
	free(b);
	return r;
}
int32_t trash_forget(const char *t, const char *name)   /* its line out of .info (deleted from the trash) */
{
	char *b, *end, old[FPATH];
	int32_t n, r;
	if ((r = info_read(t, &b, &n)) < 0 || !b) return r;
	char *s = info_find(b, name, &end, old);
	if (s) { memmove(s, end, strlen(end) + 1); r = info_write(t, b, (int32_t)strlen(b)); }
	free(b);
	return r;
}
int32_t trash_empty(const char *t)
{
	int32_t n, err;
	char *b = names(t, &n, &err);
	if (err) return err == MV_ENOENT ? 0 : err;
	char *s = b;
	for (int32_t k = 0; k < n && !err; k++, s += strlen(s) + 1) {
		char c[FPATH];
		if (!strcmp(s, ".info")) continue;
		err = join(c, t, s) ? rm_tree(c) : MV_EINVAL;
	}
	free(b);
	return err ? err : info_write(t, "", 0);
}
