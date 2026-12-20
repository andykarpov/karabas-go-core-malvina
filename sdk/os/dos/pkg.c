/* Malvina OS (О24): the packages on SD2 (pkg.h). */
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "pkg.h"

int pkg_id_ok(const char *id)
{
	size_t n = strlen(id);
	if (!n || n > PKG_ID) return 0;
	for (; *id; id++) if (!((*id >= 'a' && *id <= 'z') || (*id >= '0' && *id <= '9') || *id == '-')) return 0;
	return 1;
}
int pkg_path_ok(const char *p)
{
	static const char *const roots[] = { "Programs/", "System/Games/", "System/Locale/", "System/Bin/" };
	size_t n = strlen(p), r = 0;
	if (n > PKG_PATH || p[n ? n - 1 : 0] == '/') return 0;
	for (unsigned k = 0; k < sizeof roots / sizeof roots[0]; k++) if (!strncmp(p, roots[k], strlen(roots[k]))) r = strlen(roots[k]);
	if (!r || !p[r]) return 0;
	for (const char *s = p; *s; s++) {
		if ((uint8_t)*s < 32 || strchr("\\:*?\"<>|", *s)) return 0;
		if (*s == '/' && (s[1] == '/' || s[1] == '.')) return 0;
	}
	return 1;
}
static const char *num(const char *s, int32_t *v)   /* 0: no number, or over 999999 */
{
	int32_t n = 0;
	if (*s < '0' || *s > '9') return 0;
	for (; *s >= '0' && *s <= '9'; s++) if ((n = n * 10 + *s - '0') > 999999) return 0;
	*v = n;
	return s;
}
int pkg_parse(const char *s, struct pkg *p)
{
	memset(p, 0, sizeof *p);
	p->os = -1;
	while (*s) {
		const char *e = strchr(s, '\n');
		if (!e) return 0;                       /* cut short */
		size_t n = (size_t)(e - s);
		if (!strncmp(s, "ver ", 4)) { if (num(s + 4, &p->ver) != e) return 0; }
		else if (!strncmp(s, "os ", 3)) {
			int32_t a, b;
			const char *q = num(s + 3, &a);
			if (!q || *q != '.' || num(q + 1, &b) != e || a > 255 || b > 255) return 0;
			p->os = a << 8 | b;
		} else if (!strncmp(s, "show ", 5)) {
			if (n - 5 > PKG_SHOW) return 0;
			memcpy(p->show, s + 5, n - 5);
			p->show[n - 5] = 0;
		} else if (!strncmp(s, "file ", 5)) {
			if (p->nfiles == PKG_FILES || n - 5 > PKG_PATH) return 0;
			memcpy(p->file[p->nfiles], s + 5, n - 5);
			p->file[p->nfiles][n - 5] = 0;
			if (!pkg_path_ok(p->file[p->nfiles++])) return 0;
		} else return 0;
		s = e + 1;
	}
	return p->ver > 0 && p->os >= 0 && p->nfiles > 0;
}

static void name_of(char *o, const char *id, const char *ext) { strcpy(o, PKG_DIR "/"); strcat(o, id); strcat(o, ext); }
static void place(char *o, const char *file) { strcpy(o, PKG_ROOT); strcat(o, file); }
static void staged(char *o, const char *id, int k)
{
	name_of(o, id, ".new/");
	char d[3] = { (char)(k < 10 ? '0' + k : '1'), (char)(k < 10 ? 0 : '0' + k - 10), 0 };
	strcat(o, d);
}
static int is_there(const char *p) { struct mv_stat st = { .size = sizeof st }; return mv_stat(p, &st) == 0; }
static int32_t text_of(const char *path, char *b, uint32_t max)
{
	int32_t fd = mv_open(path, MV_O_RDONLY, 0);
	if (fd < 0) return fd;
	int32_t n = mv_read(fd, b, max);
	mv_close(fd);
	b[n < 0 ? 0 : n] = 0;
	return n;
}
int32_t pkg_read(const char *id, const char *ext, struct pkg *p)
{
	char name[sizeof PKG_DIR + PKG_ID + 8];
	if (!pkg_id_ok(id)) return MV_EINVAL;
	name_of(name, id, ext);
	char *b = mv_alloc(PKG_TEXT + 1, 0);
	if (!b) return MV_ENOMEM;
	int32_t n = text_of(name, b, PKG_TEXT);
	if (n >= 0) n = n < PKG_TEXT && pkg_parse(b, p) ? 0 : MV_EINVAL;
	mv_free(b);
	return n;
}
static int32_t gone(const char *p) { int32_t r = mv_unlink(p); return r == MV_ENOENT ? 0 : r; }
static void dirs_of(char *p)            /* p's folders made */
{
	for (char *s = p + sizeof PKG_ROOT - 1; (s = strchr(s, '/')); s++) { *s = 0; mv_mkdir(p, 0755); *s = '/'; }
}

int32_t pkg_commit(const char *id)
{
	char a[sizeof PKG_DIR + PKG_ID + 12], b[sizeof PKG_ROOT + PKG_PATH + 1], c[sizeof a];
	struct pkg *p = mv_alloc(2 * sizeof *p, 0), *old = p + 1;
	if (!p) return MV_ENOMEM;
	int32_t r = pkg_read(id, ".do", p);
	for (int k = 0; r >= 0 && k < p->nfiles; k++) {
		staged(a, id, k);
		place(b, p->file[k]);
		if (!is_there(a)) { if (!is_there(b)) r = MV_ENOENT; continue; }   /* in its place already */
		dirs_of(b);
		r = mv_rename(a, b);            /* over the old one */
	}
	/* what the old version had and this one has not; the old one may be half deleted (.del: a removal that met an open file) */
	if (r >= 0 && (pkg_read(id, ".pkg", old) == 0 || pkg_read(id, ".del", old) == 0))
		for (int k = 0; r >= 0 && k < old->nfiles; k++) {
			int keep = 0;
			for (int i = 0; i < p->nfiles; i++) keep |= !strcmp(old->file[k], p->file[i]);
			if (!keep) { place(b, old->file[k]); r = gone(b); }
		}
	if (r >= 0) { name_of(a, id, ".del"); r = gone(a); }    /* else the next start would take the new one away */
	if (r >= 0) {
		name_of(a, id, ".new"); mv_rmdir(a);    /* before the end is written: nobody looks for it after */
		name_of(a, id, ".do"); name_of(c, id, ".pkg");
		r = mv_rename(a, c);
	}
	mv_free(p);
	return r < 0 ? r : 0;
}
int32_t pkg_remove(const char *id)
{
	char a[sizeof PKG_DIR + PKG_ID + 12], b[sizeof PKG_ROOT + PKG_PATH + 1];
	struct pkg *p = mv_alloc(sizeof *p, 0);
	if (!p) return MV_ENOMEM;
	int32_t r = pkg_read(id, ".pkg", p);
	if (r >= 0) { name_of(b, id, ".pkg"); name_of(a, id, ".del"); r = mv_rename(b, a); }
	else if (r == MV_ENOENT) r = pkg_read(id, ".del", p);
	for (int k = 0; r >= 0 && k < p->nfiles; k++) { place(b, p->file[k]); r = gone(b); }
	if (r >= 0) { name_of(a, id, ".del"); r = gone(a); }
	mv_free(p);
	return r < 0 ? r : 0;
}

int32_t pkg_image_ver(const char *id)
{
	char *b = mv_alloc(4097, 0);
	int32_t v = 0;
	if (!b) return 0;
	if (text_of(PKG_IMAGE, b, 4096) > 0) {
		size_t n = strlen(id);
		for (const char *s = b; s; s = strchr(s, '\n')) {
			if (*s == '\n') s++;
			if (!strncmp(s, id, n) && s[n] == ' ' && num(s + n + 1, &v)) break;
		}
	}
	mv_free(b);
	return v;
}
int32_t pkg_start(int32_t os)
{
	char id[PKG_ID + 1];
	int32_t taken = 0;
	struct pkg *p = mv_alloc(sizeof *p, 0);
	if (!p) return MV_ENOMEM;
	for (int pass = 0; pass < 3; pass++) {          /* the cut installs, the cut removals, then the versions */
		static const char *const ext[3] = { ".do", ".del", ".pkg" };
		for (int at = 0;; at++) {               /* the at-th name of the folder: opened anew, a pass changes it */
			struct mv_dirent de;
			int32_t d = mv_opendir(PKG_DIR), r;
			if (d < 0) { mv_free(p); return d == MV_ENOENT ? 0 : d; }
			int k = 0;
			while (de.size = sizeof de, (r = mv_readdir(d, &de)) == 0 && k++ < at) ;
			mv_close(d);
			if (r < 0) break;
			size_t n = strlen(de.name), x = strlen(ext[pass]);
			if (n <= x || n - x > PKG_ID || strcmp(de.name + n - x, ext[pass])) continue;
			memcpy(id, de.name, n - x);
			id[n - x] = 0;
			if (!pkg_id_ok(id)) continue;
			if (pass == 0) r = pkg_commit(id);
			else if (pass == 1) r = pkg_remove(id);
			else {
				if (pkg_read(id, ".pkg", p) < 0) continue;
				if (p->os <= os && pkg_image_ver(id) < p->ver) continue;
				r = pkg_remove(id);
				if (r >= 0) taken++;
			}
			if (r >= 0) at--;               /* its entry is gone */
			else if (r == MV_ENOMEDIUM) { mv_free(p); return r; }
		}
	}
	mv_free(p);
	return taken;
}
