/* Malvina OS, Files.mvx and Malvina Commander (apps/common, О9.2; О6.2 в, slice 4): a copy / a move to another volume, in steps between events (OS-API 61 з),
 * no window here. cp_start lists what goes (the files and folders under the source, with sizes); cp_step copies for a
 * given time and says what is next: more, a question (the name is taken there), done, an error. A move to another
 * volume is a copy, each file deleted after it is copied, the folders at the end (those left empty: skipped files stay).
 * A file's time is kept. Cancelled: the file being copied is deleted, the ones done stay.
 * OS-API 61 с: several items of one folder at once (cp_start_many); a move on one volume renames them (no copy), its
 * taken names asked as a copy's. */
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "fileops.h"

#define BUF (16 * 1024)

struct item { uint32_t rel; uint8_t dir; uint16_t top; uint64_t bytes; int64_t mtime; };
struct top { uint32_t rel, as; };       /* a source item's name, its name there (a copy into its own folder: "имя (2)") */
static struct {
	int on, move, asking, same;     /* same: a move on one volume (renamed) */
	int all;                        /* "Так же для остальных": 1 + CP_REPLACE / CP_SKIP, 0: ask each */
	char src[FPATH], dst[FPATH];    /* the source's folder, the target folder */
	char top[FPATH];                /* the source's name there (a copy into its own folder: "имя (2)") */
	struct item *it;
	int32_t n, cap, k;              /* the items, the one being done */
	struct top *tp;
	int32_t ntop, cur_top;          /* the tops; the one whose items are added */
	char *pool;
	uint32_t pool_n, pool_cap;
	int32_t in, out;                /* the file being copied: descriptors, -1 */
	int32_t skip_dir;               /* a folder skipped: its items too (-1) */
	struct cp_info info;
	char cur_dst[FPATH];
} C = { .in = -1, .out = -1, .skip_dir = -1 };
static uint8_t *buf;

const struct cp_info *cp_info(void) { return &C.info; }
int cp_running(void) { return C.on; }

static int add(const char *rel, int dir, uint64_t bytes, int64_t mtime)
{
	if (C.n == C.cap) {
		int32_t c = C.cap ? C.cap * 2 : 64;
		struct item *t = realloc(C.it, sizeof *t * (size_t)c);
		if (!t) return 0;
		C.it = t; C.cap = c;
	}
	uint32_t l = (uint32_t)strlen(rel) + 1;
	if (C.pool_n + l > C.pool_cap) {
		uint32_t c = C.pool_cap ? C.pool_cap * 2 : 4096;
		while (c < C.pool_n + l) c *= 2;
		char *p = realloc(C.pool, c);
		if (!p) return 0;
		C.pool = p; C.pool_cap = c;
	}
	memcpy(C.pool + C.pool_n, rel, l);
	C.it[C.n++] = (struct item){ C.pool_n, (uint8_t)dir, (uint16_t)C.cur_top, bytes, mtime };
	C.pool_n += l;
	if (!dir || C.same) { C.info.files++; C.info.bytes += dir ? 0 : bytes; }
	return 1;
}
static uint32_t pool_put(const char *s)         /* a name into the pool: its place, ~0u none */
{
	uint32_t l = (uint32_t)strlen(s) + 1;
	if (C.pool_n + l > C.pool_cap) {
		uint32_t c = C.pool_cap ? C.pool_cap * 2 : 4096;
		while (c < C.pool_n + l) c *= 2;
		char *p = realloc(C.pool, c);
		if (!p) return ~0u;
		C.pool = p; C.pool_cap = c;
	}
	memcpy(C.pool + C.pool_n, s, l);
	C.pool_n += l;
	return C.pool_n - l;
}
/* a folder's items after it, depth first; one directory open at a time (its names read first) */
static int32_t scan(const char *rel)
{
	char p[FPATH];
	if (!join(p, C.src, rel)) return MV_EINVAL;
	int32_t d = mv_opendir(p);
	if (d < 0) return d;
	struct mv_dirent de = { .size = sizeof de };
	int32_t first = C.n, r;
	while ((r = mv_readdir(d, &de)) == 0) {
		if (!strcmp(de.name, ".") || !strcmp(de.name, "..")) continue;
		char q[FPATH];
		if (!join(q, rel, de.name)) { r = MV_EINVAL; break; }
		if (!add(q, (de.mode & MV_S_IFMT) == MV_S_IFDIR, de.bytes, de.mtime)) { r = MV_ENOMEM; break; }
	}
	mv_close(d);
	if (r != MV_ENOENT) return r;
	int32_t last = C.n;
	for (int32_t k = first; k < last; k++)
		if (C.it[k].dir) {
			char q[FPATH];
			strcpy(q, C.pool + C.it[k].rel);
			if ((r = scan(q)) < 0) return r;
		}
	return 0;
}
static void reset(void)
{
	if (C.in >= 0) mv_close(C.in);
	if (C.out >= 0) mv_close(C.out);
	C.in = C.out = -1;
	free(C.it); free(C.pool); free(C.tp);
	C.it = 0; C.pool = 0; C.tp = 0; C.n = C.cap = 0; C.pool_n = C.pool_cap = 0; C.ntop = 0;
	C.on = 0; C.asking = 0; C.skip_dir = -1; C.all = 0; C.same = 0;
	free(buf); buf = 0;
}

static char *names;                     /* the tops' names there, kept after the end (Files selects them) */
static int32_t nnames;
static int vol_same(const char *a, const char *b)   /* the first path element: /disk, /sd2, /ram */
{
	const char *x = strchr(a + 1, '/'), *y = strchr(b + 1, '/');
	size_t la = x ? (size_t)(x - a) : strlen(a), lb = y ? (size_t)(y - b) : strlen(b);
	return la == lb && !strncasecmp(a, b, la);
}
int32_t cp_start_many(const char *dir, const char *const *name, int32_t n, const char *dst, int move)
{
	reset();
	memset(&C.info, 0, sizeof C.info);
	C.top[0] = 0;
	free(names); names = 0; nnames = 0;
	if (n < 1 || n > 4096 || strlen(dir) >= FPATH || strlen(dst) >= FPATH) return MV_EINVAL;
	strcpy(C.src, dir);
	strcpy(C.dst, dst);
	C.move = move;
	C.same = move && vol_same(dir, dst);
	for (int32_t k = 0; k < n; k++) {          /* a folder into itself / under itself */
		char p[FPATH];
		if (!join(p, dir, name[k])) return MV_EINVAL;
		size_t pl = strlen(p);
		if (!strncasecmp(dst, p, pl) && (dst[pl] == 0 || dst[pl] == '/')) { strcpy(C.top, name[k]); return CP_EINTO; }
	}
	if (!(buf = malloc(BUF)) || !(C.tp = malloc(sizeof *C.tp * (size_t)n))) { reset(); return MV_ENOMEM; }
	int32_t r = 0;
	for (int32_t k = 0; k < n && r >= 0; k++) {
		char p[FPATH], as[FPATH];
		struct mv_stat st = { .size = sizeof st };
		if (!join(p, dir, name[k]) || (r = mv_stat(p, &st)) < 0) { r = r < 0 ? r : MV_EINVAL; break; }
		int d = (st.mode & MV_S_IFMT) == MV_S_IFDIR;
		strcpy(as, name[k]);
		if (!strcasecmp(C.src, C.dst) && !free_name(as, C.dst, name[k])) { r = MV_EINVAL; break; }   /* into its own folder: a copy beside */
		C.cur_top = k;
		uint32_t tr = pool_put(name[k]), ta = pool_put(as);
		if (tr == ~0u || ta == ~0u) { r = MV_ENOMEM; break; }
		C.tp[k] = (struct top){ tr, ta };
		C.ntop = k + 1;
		if (!add(name[k], d, st.bytes, st.mtime)) { r = MV_ENOMEM; break; }
		if (d && !C.same) r = scan(name[k]);
	}
	if (r < 0) { reset(); return r; }
	uint32_t tl = 0;                        /* the names there, kept */
	for (int32_t k = 0; k < C.ntop; k++) tl += (uint32_t)strlen(C.pool + C.tp[k].as) + 1;
	if ((names = malloc(tl ? tl : 1))) {
		char *o = names;
		for (int32_t k = 0; k < C.ntop; k++) { strcpy(o, C.pool + C.tp[k].as); o += strlen(o) + 1; }
		nnames = C.ntop;
	}
	strcpy(C.top, C.pool + C.tp[0].as);
	C.on = 1;
	C.k = 0;
	return 0;
}
int32_t cp_start(const char *path, const char *dst, int move)
{
	const char *s = strrchr(path, '/');
	char d[FPATH];
	if (!s || (size_t)(s - path) >= FPATH) return MV_EINVAL;
	memcpy(d, path, (size_t)(s - path)); d[s - path] = 0;
	const char *nm = s + 1;
	return cp_start_many(d, &nm, 1, dst, move);
}
int cp_tops(void) { return nnames; }
const char *cp_top_at(int k)
{
	const char *o = names;
	if (!o || k < 0 || k >= nnames) return "";
	while (k--) o += strlen(o) + 1;
	return o;
}

static int dst_of(char *o, int32_t k)          /* the target path of item k: its top's name replaced */
{
	const struct top *t = &C.tp[C.it[k].top];
	const char *rel = C.pool + C.it[k].rel, *as = C.pool + t->as;
	size_t tl = strlen(C.pool + t->rel);
	char r[FPATH];
	if (strlen(as) + strlen(rel + tl) >= FPATH) return 0;
	strcpy(r, as); strcat(r, rel + tl);
	return join(o, C.dst, r);
}
static void done_file(void)                     /* a file copied: closed, its time, the source gone (a move) */
{
	struct item *t = &C.it[C.k];
	mv_close(C.in); mv_close(C.out);
	C.in = C.out = -1;
	mv_utime(C.cur_dst, t->mtime);
	if (C.move) { char p[FPATH]; if (join(p, C.src, C.pool + t->rel)) mv_unlink(p); }
	C.k++;
}
static int32_t finish(void)
{
	if (C.move && !C.same)                  /* the folders left, deepest first: not empty (skipped files) stay */
		for (int32_t k = C.n - 1; k >= 0; k--)
			if (C.it[k].dir) { char p[FPATH]; if (join(p, C.src, C.pool + C.it[k].rel)) mv_rmdir(p); }
	reset();
	return CP_DONE;
}
static char err_name[FPATH];
static int32_t fail(int32_t r)
{
	if (C.info.name) { strncpy(err_name, C.info.name, FPATH - 1); C.info.name = err_name; }   /* the pool goes */
	if (C.out >= 0) { mv_close(C.out); C.out = -1; mv_unlink(C.cur_dst); }
	reset();
	return r;
}

static void skip(void)                          /* the item k left (a folder: all in it) */
{
	if (C.it[C.k].dir) C.skip_dir = C.k;
	if (!C.it[C.k].dir || C.same) { C.info.at++; C.info.done += C.it[C.k].dir ? 0 : C.it[C.k].bytes; }
	C.k++;
}
int cp_more_taken(void)                         /* a name taken after the one asked about: "Так же для остальных" */
{
	const char *cur = C.pool + C.it[C.k].rel;
	size_t cl = strlen(cur);
	for (int32_t k = C.k + 1; k < C.n; k++) {
		const char *r = C.pool + C.it[k].rel;
		if (C.it[C.k].dir && !strncmp(r, cur, cl) && r[cl] == '/') continue;   /* inside the one asked about */
		char p[FPATH];
		struct mv_stat st = { .size = sizeof st };
		if (!dst_of(p, k) || mv_stat(p, &st) < 0) continue;
		if (C.it[k].dir && (st.mode & MV_S_IFMT) == MV_S_IFDIR && !C.same) continue;    /* merged, not asked */
		return 1;
	}
	return 0;
}
/* the next item started (a folder made); CP_ASK when its name is taken */
static int32_t begin(int replace)
{
	struct item *t = &C.it[C.k];
	const char *rel = C.pool + t->rel;
	char sp[FPATH];
	if (!dst_of(C.cur_dst, C.k) || !join(sp, C.src, rel)) return MV_EINVAL;
	const char *b = strrchr(rel, '/');
	C.info.name = b ? b + 1 : rel;
	static char dir[FPATH];                 /* its target folder: the question names it */
	strcpy(dir, C.cur_dst);
	*strrchr(dir, '/') = 0;
	C.info.dir = dir;
	static char srcp[FPATH];
	strcpy(srcp, sp);
	C.info.src = srcp;
	struct mv_stat st = { .size = sizeof st };
	int there = mv_stat(C.cur_dst, &st) == 0, there_dir = there && (st.mode & MV_S_IFMT) == MV_S_IFDIR;
	if (C.same && !strcasecmp(sp, C.cur_dst)) { C.info.at++; C.k++; return CP_MORE; }   /* moved to where it is */
	if (t->dir && there_dir && !C.same) { C.k++; return CP_MORE; }   /* folders merged */
	if (there && !replace && C.all == 1 + CP_REPLACE) replace = 1;
	if (there && !replace && C.all == 1 + CP_SKIP) { skip(); return CP_MORE; }
	if (there && !replace) { C.asking = 1; return CP_ASK; }
	if (there) { int32_t r = rm_tree(C.cur_dst); if (r < 0) return r; }
	if (C.same) {                           /* one volume: renamed */
		int32_t r = mv_rename(sp, C.cur_dst);
		if (r < 0) return r;
		C.info.at++; C.info.done += t->dir ? 0 : t->bytes;
		C.k++;
		return CP_MORE;
	}
	if (t->dir) {
		int32_t r = mv_mkdir(C.cur_dst, 0755);
		if (r < 0) return r;
		C.k++;
		return CP_MORE;
	}
	C.info.at++;
	if ((C.in = mv_open(sp, MV_O_RDONLY, 0)) < 0) { int32_t r = C.in; C.in = -1; return r; }
	if ((C.out = mv_open(C.cur_dst, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644)) < 0) { int32_t r = C.out; C.out = -1; return r; }
	return CP_MORE;
}

int32_t cp_step(uint32_t budget_us)
{
	if (!C.on) return CP_DONE;
	if (C.asking) return CP_ASK;
	uint64_t t0 = mv_time_us();
	do {
		if (C.in < 0) {                 /* between items */
			while (C.k < C.n && C.skip_dir >= 0) {   /* a skipped folder's items */
				const char *d = C.pool + C.it[C.skip_dir].rel, *r = C.pool + C.it[C.k].rel;
				size_t l = strlen(d);
				if (strncmp(r, d, l) || r[l] != '/') { C.skip_dir = -1; break; }
				if (!C.it[C.k].dir) { C.info.at++; C.info.done += C.it[C.k].bytes; }
				C.k++;
			}
			if (C.k == C.n) return finish();
			int32_t r = begin(0);
			if (r == CP_ASK) return r;
			if (r < 0) return fail(r);
			continue;
		}
		int32_t n = mv_read(C.in, buf, BUF);
		if (n < 0) return fail(n);
		if (n == 0) { done_file(); continue; }
		int32_t w = mv_write(C.out, buf, (uint32_t)n);
		if (w < 0) return fail(w);
		if (w != n) return fail(MV_ENOSPC);
		C.info.done += (uint32_t)n;
	} while (mv_time_us() - t0 < budget_us);
	return CP_MORE;
}

int32_t cp_answer(int a, int all)               /* CP_REPLACE, CP_SKIP, CP_STOP; all: the same for the next ones */
{
	if (!C.on || !C.asking) return 0;
	C.asking = 0;
	if (a == CP_STOP) { reset(); return 0; }
	if (all) C.all = 1 + a;
	if (a == CP_SKIP) { skip(); return 0; }
	int32_t r = begin(1);
	return r < 0 ? fail(r) : 0;
}
void cp_cancel(void) { fail(0); }
const char *cp_where(void) { return C.dst; }
const char *cp_top(void) { return C.top; }
