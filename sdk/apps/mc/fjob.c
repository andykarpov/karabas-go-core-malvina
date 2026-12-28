/* О70.3 (fjob.h). The folders are read first (their files and bytes for the bar), then the files go one after another; a file not
 * brought whole is deleted. A link of the server is a file here: a folder behind it is not entered (it may lead round in a ring). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "fjob.h"

struct it { uint32_t name; uint8_t dir, link; uint64_t bytes; int64_t mtime; };       /* name: in the pool, its path from the first folder */
static struct it *V;
static char *pool;
static uint32_t pn, pcap;
static int32_t vn, vcap;
static const char *base;                /* the folder being read, as a path from the first one: "" or "gnu/" */
static int oom;

static void list_free(void) { free(V); free(pool); V = 0; pool = 0; pn = pcap = 0; vn = vcap = 0; oom = 0; }
static int add(const char *dir, const char *name, int isdir, int link, uint64_t bytes, int64_t mtime)
{
	uint32_t a = (uint32_t)strlen(dir), b = (uint32_t)strlen(name) + 1;
	if (vn == vcap) {
		struct it *q = realloc(V, (size_t)(vcap + 128) * sizeof *V);
		if (!q) return oom = 1;
		V = q; vcap += 128;
	}
	if (pn + a + b > pcap) {
		uint32_t c = pn + a + b + 4096;
		char *q = realloc(pool, c);
		if (!q) return oom = 1;
		pool = q; pcap = c;
	}
	V[vn++] = (struct it){ pn, (uint8_t)isdir, (uint8_t)link, isdir || link ? 0 : bytes, mtime };   /* a link's size is its own */
	memcpy(pool + pn, dir, a);
	memcpy(pool + pn + a, name, b);
	pn += a + b;
	return 0;
}
static int seen(void *c, const struct ftp_ent *e) { (void)c; return add(base, e->name, e->dir, e->link, e->bytes, e->mtime); }
static int fail(struct fj *j, const char *name, int r) { snprintf(j->failed, sizeof j->failed, "%s", name); return r; }
static int disk(struct fj *j, const char *name, int32_t r) { j->f->err = (int)r; return fail(j, name, FTP_DISK); }
static int path(char *o, const char *dir, const char *rel) { return (size_t)snprintf(o, FPATH, "%s%s%s", dir, dir[strlen(dir) - 1] == '/' ? "" : "/", rel) < FPATH; }
int64_t fj_now(void) { return mv_clock(); }

/* the items and all in their folders, a folder before what is in it */
static int gather(struct fj *j, const char *dir, const struct fj_item *v, int32_t n, int remote)
{
	list_free();
	j->files = j->at = 0;
	j->bytes = j->done = 0;
	j->failed[0] = 0;
	j->looking = 1;
	int64_t now = fj_now();
	for (int32_t i = 0; i < n; i++) if (add("", v[i].name, v[i].dir, v[i].link, v[i].bytes, v[i].mtime)) return disk(j, v[i].name, MV_ENOMEM);
	for (int32_t i = 0; i < vn; i++) {
		static char p[FPATH], b[FPATH];         /* a small stack: these and the ones below are static */
		if (!V[i].dir) { j->files++; j->bytes += V[i].bytes; continue; }
		snprintf(j->failed, sizeof j->failed, "%s", pool + V[i].name);
		j->name = j->failed;                    /* not the pool's: it moves as it grows */
		if (!path(p, dir, pool + V[i].name)) return FTP_BAD;
		snprintf(b, sizeof b, "%s/", pool + V[i].name);
		base = b;
		if (remote) {
			int r = ftp_list(j->f, p, now, seen, 0);
			if (oom) return disk(j, j->failed, MV_ENOMEM);
			if (r) return r;
		} else {
			struct mv_dirent e = { .size = sizeof e };
			int32_t d = mv_opendir(p), r = 0;
			if (d < 0) return disk(j, j->failed, d);
			while (!oom && (r = mv_readdir(d, &e)) == 0)
				if (strcmp(e.name, ".") && strcmp(e.name, "..")) add(b, e.name, (e.mode & MV_S_IFMT) == MV_S_IFDIR, 0, e.bytes, e.mtime);
			mv_close(d);
			if (oom || r != MV_ENOENT) return disk(j, j->failed, oom ? MV_ENOMEM : r);
			if (j->f->tick && j->f->tick(j->f->ctx)) return FTP_STOP;
		}
		j->failed[0] = 0;
	}
	j->looking = 0;
	j->name = 0;
	return 0;
}
static int ended(struct fj *j, int r) { j->looking = 0; j->name = 0; list_free(); return r; }

void fj_local(char *o, size_t n, const char *name)
{
	size_t k = 0;
	for (; *name && k + 1 < n; name++) o[k++] = strchr("\\:*?\"<>|", *name) || (uint8_t)*name < 32 ? '_' : *name;
	o[k] = 0;
	while (k && (o[k - 1] == ' ' || o[k - 1] == '.')) o[--k] = '_';         /* FAT cuts them off */
}
static int local_path(char *o, const char *dir, const char *rel)
{
	size_t k = strlen(dir);
	if (k >= FPATH) return 0;
	memcpy(o, dir, k + 1);
	while (*rel) {
		char name[256], ours[256];
		size_t n = strcspn(rel, "/");
		if (n >= sizeof name) return 0;
		memcpy(name, rel, n);
		name[n] = 0;
		fj_local(ours, sizeof ours, name);
		if (k + strlen(ours) + 2 > FPATH) return 0;
		o[k++] = '/';
		strcpy(o + k, ours);
		k += strlen(ours);
		rel += n + (rel[n] == '/');
	}
	return 1;
}
static const char *last(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }
static void dir_of(char *o, const char *p) { snprintf(o, FPATH, "%.*s", (int)(last(p) - p > 1 ? last(p) - p - 1 : 1), p); }

struct sink { struct fj *j; int32_t fd; uint64_t from; uint64_t n; };
static int put(void *c, const char *b, size_t n)
{
	struct sink *s = c;
	int32_t r = mv_write(s->fd, b, (uint32_t)n);
	if (r != (int32_t)n) { s->j->f->err = r < 0 ? r : MV_ENOSPC; return 1; }
	s->n += n;
	s->j->done = s->from + s->n;
	return 0;
}
static long get(void *c, char *b, size_t n)
{
	struct sink *s = c;
	int32_t r = mv_read(s->fd, b, (uint32_t)n);
	if (r < 0) { s->j->f->err = r; return -1; }
	s->n += (uint32_t)r;
	s->j->done = s->from + s->n;
	return r;
}
/* a file brought: a part of it is not left. want: the size a listing gave (a link's is its own, not the file's: -1) */
static int bring(struct fj *j, const char *from, const char *to, int64_t want)
{
	struct sink s = { j, mv_open(to, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644), j->done, 0 };
	if (s.fd < 0) { j->f->err = s.fd; return FTP_DISK; }
	int64_t k = ftp_get(j->f, "RETR", from, put, &s, want);
	int32_t r = mv_close(s.fd);
	if (k >= 0 && r < 0) { j->f->err = r; k = FTP_DISK; }
	if (k < 0) mv_unlink(to);
	return k < 0 ? (int)k : 0;
}
int fj_file(struct fj *j, const char *rpath, uint64_t bytes, const char *local)
{
	j->files = j->at = 1;
	j->bytes = bytes;
	j->done = 0;
	j->looking = 0;
	j->name = last(rpath);
	snprintf(j->failed, sizeof j->failed, "%s", j->name);
	int r = bring(j, rpath, local, bytes ? (int64_t)bytes : -1);
	j->name = 0;
	return r;
}
int fj_down(struct fj *j, const char *rdir, const struct fj_item *v, int32_t n, const char *ldir)
{
	int r = gather(j, rdir, v, n, 1), all = -1;
	for (int32_t i = 0; !r && i < vn; i++) {
		const char *rel = pool + V[i].name;
		static char from[FPATH], to[FPATH], d[FPATH];
		struct mv_stat st = { .size = sizeof st };
		if (!path(from, rdir, rel) || !local_path(to, ldir, rel)) { r = fail(j, rel, FTP_BAD); break; }
		int there = mv_stat(to, &st) == 0, isdir = there && (st.mode & MV_S_IFMT) == MV_S_IFDIR;
		if (V[i].dir) {
			int32_t k = isdir ? 0 : there ? MV_EEXIST : mv_mkdir(to, 0755);
			if (k) r = disk(j, rel, k);
			continue;
		}
		j->name = rel;
		j->at++;
		uint64_t from_done = j->done;
		if (isdir) { r = disk(j, rel, MV_EEXIST); break; }
		if (there) {
			dir_of(d, to);
			int a = all >= 0 ? all : j->taken(j, d, last(to), st.bytes, st.mtime, V[i].bytes, V[i].mtime);
			if (a >= 16) all = a -= 16;             /* the same for the others */
			if (a == CP_STOP) { r = FTP_STOP; break; }
			if (a == CP_SKIP) { j->done = from_done + V[i].bytes; continue; }
		}
		if ((r = bring(j, from, to, V[i].link ? -1 : (int64_t)V[i].bytes)) != 0) { fail(j, rel, r); break; }
		if (V[i].mtime) mv_utime(to, V[i].mtime);
		j->done = from_done + V[i].bytes;
	}
	return ended(j, r);
}
int fj_up(struct fj *j, const char *ldir, const struct fj_item *v, int32_t n, const char *rdir)
{
	int r = gather(j, ldir, v, n, 0), all = -1;
	for (int32_t i = 0; !r && i < vn; i++) {
		const char *rel = pool + V[i].name;
		static char from[FPATH], to[FPATH], d[FPATH];
		if (!path(from, ldir, rel) || !path(to, rdir, rel)) { r = fail(j, rel, FTP_BAD); break; }
		if (V[i].dir) {
			int c = ftp_cmd(j->f, "MKD", to);
			if (c >= 0 && c != 257 && c != 250) c = ftp_cmd(j->f, "CWD", to);       /* there already */
			if (c < 0 || c >= 300) r = fail(j, rel, c < 0 ? c : FTP_NO);
			continue;
		}
		j->name = rel;
		j->at++;
		uint64_t from_done = j->done;
		int64_t there = ftp_size(j->f, to);
		if (there < -1) { r = fail(j, rel, (int)(there + 100)); break; }
		if (there >= 0) {
			dir_of(d, to);
			int a = all >= 0 ? all : j->taken(j, d, last(to), (uint64_t)there, 0, V[i].bytes, V[i].mtime);
			if (a >= 16) all = a -= 16;
			if (a == CP_STOP) { r = FTP_STOP; break; }
			if (a == CP_SKIP) { j->done = from_done + V[i].bytes; continue; }
		}
		struct sink s = { j, mv_open(from, MV_O_RDONLY, 0), j->done, 0 };
		if (s.fd < 0) { r = disk(j, rel, s.fd); break; }
		int64_t k = ftp_put(j->f, to, get, &s);
		mv_close(s.fd);
		if (k < 0) {
			int e = j->f->err;
			static char said[sizeof j->f->last];
			strcpy(said, j->f->last);
			r = fail(j, rel, (int)k);
			if (k != FTP_NO && j->f->fd >= 0) {     /* a part of it is there: not left */
				int (*tick)(void *) = j->f->tick;
				j->f->tick = 0;
				ftp_cmd(j->f, "DELE", to);
				j->f->tick = tick;
			}
			strcpy(j->f->last, said);
			j->f->err = e;
			break;
		}
		j->done = from_done + V[i].bytes;
	}
	return ended(j, r);
}
int fj_delete(struct fj *j, const char *rdir, const struct fj_item *v, int32_t n)
{
	int r = gather(j, rdir, v, n, 1);
	j->files = vn;
	j->bytes = 0;
	for (int32_t i = vn - 1; !r && i >= 0; i--) {
		const char *rel = pool + V[i].name;
		char p[FPATH];
		if (!path(p, rdir, rel)) { r = fail(j, rel, FTP_BAD); break; }
		j->name = rel;
		j->at++;
		int c = ftp_cmd(j->f, V[i].dir ? "RMD" : "DELE", p);
		if (c < 0 || c >= 300) r = fail(j, rel, c < 0 ? c : FTP_NO);
	}
	return ended(j, r);
}
