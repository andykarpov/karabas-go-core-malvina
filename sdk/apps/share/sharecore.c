/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О70 «Общий доступ»: sharecore.h. The wire: little-endian, read by bytes; a path: u16 length, CP866, '/' or '\\', from the shared folder;
 * the operations and their answers: vfs_request.h and vfs_bridge.cpp of the server. The server opens one file at a time. */
#include <string.h>
#include <strings.h>
#include "dos.h"
#include "exec.h"
#include "sharecore.h"

enum { OP_STAT = 0x40, OP_READDIR, OP_OPEN, OP_READ, OP_WRITE, OP_CLOSE, OP_DELETE, OP_MKDIR, OP_RMDIR, OP_STATFS, OP_RENAME, OP_TRUNC, OP_SETMETA,
       OP_CAPACITY, OP_WRITE_ALIGNED, OP_TRUNC_PROGRESS, OP_BANKED };
/* 16 KB, aligned writes, a file grown by parts, writes of 15 KB anywhere in one command (0x50); no reserved uploads */
#define CAPACITY (16384u | 0x80000000u | 0x40000000u | 0x10000000u | 0x08000000u | 1u)
#define CLUSTER 32768u                  /* the size of the volume is told in these */
#define PATH 512

volatile int sh_readonly;
struct sh_info sh_info;
volatile uint32_t sh_count;

static char root[32];
static int32_t fd = -1;                 /* the open file */
static uint32_t handle;
static int fd_write, fd_dirty;
static char fd_path[PATH];
static uint32_t fd_at;                  /* its position, as we know it */
static int32_t dd = -1;                 /* the folder being listed: the next page goes on from here */
static char dd_path[PATH];
static uint32_t dd_at;
static struct mv_dirent dd_e;           /* read, but did not fit into the page */
static int dd_have;

static uint32_t r16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t r32(const uint8_t *p) { return r16(p) | r16(p + 2) << 16; }
static void w16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void w32(uint8_t *p, uint32_t v) { w16(p, v); w16(p + 2, v >> 16); }

/* ---------------------------------------------------------------- the names */
static const uint16_t cp866[128] = {
	0x0410,0x0411,0x0412,0x0413,0x0414,0x0415,0x0416,0x0417,0x0418,0x0419,0x041a,0x041b,0x041c,0x041d,0x041e,0x041f,
	0x0420,0x0421,0x0422,0x0423,0x0424,0x0425,0x0426,0x0427,0x0428,0x0429,0x042a,0x042b,0x042c,0x042d,0x042e,0x042f,
	0x0430,0x0431,0x0432,0x0433,0x0434,0x0435,0x0436,0x0437,0x0438,0x0439,0x043a,0x043b,0x043c,0x043d,0x043e,0x043f,
	0x2591,0x2592,0x2593,0x2502,0x2524,0x2561,0x2562,0x2556,0x2555,0x2563,0x2551,0x2557,0x255d,0x255c,0x255b,0x2510,
	0x2514,0x2534,0x252c,0x251c,0x2500,0x253c,0x255e,0x255f,0x255a,0x2554,0x2569,0x2566,0x2560,0x2550,0x256c,0x2567,
	0x2568,0x2564,0x2565,0x2559,0x2558,0x2552,0x2553,0x256b,0x256a,0x2518,0x250c,0x2588,0x2584,0x258c,0x2590,0x2580,
	0x0440,0x0441,0x0442,0x0443,0x0444,0x0445,0x0446,0x0447,0x0448,0x0449,0x044a,0x044b,0x044c,0x044d,0x044e,0x044f,
	0x0401,0x0451,0x0404,0x0454,0x0407,0x0457,0x040e,0x045e,0x00b0,0x2219,0x00b7,0x221a,0x2116,0x00a4,0x25a0,0x00a0,
};
static uint32_t take(const char **s)    /* a character of UTF-8, 0xFFFD: broken */
{
	const uint8_t *p = (const uint8_t *)*s;
	uint32_t c = *p++;
	int n = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
	if (n > 0) c &= 0x3Fu >> n;
	for (int k = 0; k < n; k++) {
		if ((*p & 0xC0) != 0x80) { n = -1; break; }
		c = c << 6 | (*p++ & 0x3F);
	}
	*s = (const char *)p;
	return n < 0 ? 0xFFFD : c;
}
int sh_name_out(const char *u, char *cp, int max)
{
	int n = 0, lost = 0, dot = -1;
	uint32_t h = 2166136261u;
	for (const char *s = u; *s;) {
		uint32_t c = take(&s), k = 0;
		h = (h ^ c) * 16777619u;
		if (c >= 128) {
			while (k < 128 && cp866[k] != c) k++;
			if (k < 128) c = 128 + k;
			else {
				lost = 1;
				c = c == 0x456 ? 'i' : c == 0x406 ? 'I' : c == 0x491 ? 0xA3 : c == 0x490 ? 0x83 : '_';
			}
		}
		if (n >= max) return 0;
		if (c == '.') dot = n;
		cp[n++] = (char)c;
	}
	if (!lost) return n;
	if (n + 5 > max) return 0;
	if (dot <= 0) dot = n;
	memmove(cp + dot + 5, cp + dot, (size_t)(n - dot));
	cp[dot] = '~';
	for (int k = 0; k < 4; k++) cp[dot + 1 + k] = "0123456789ABCDEF"[(h ^ h >> 16) >> (12 - 4 * k) & 15];
	return n + 5;
}
int sh_name_in(const char *cp, int n, char *u, int max)
{
	int k = 0;
	for (int i = 0; i < n; i++) {
		uint32_t c = (uint8_t)cp[i];
		if (c >= 128) c = cp866[c - 128];
		if (k + 4 > max || !c) return 0;
		if (c < 0x80) u[k++] = (char)c;
		else if (c < 0x800) { u[k++] = (char)(0xC0 | c >> 6); u[k++] = (char)(0x80 | (c & 63)); }
		else { u[k++] = (char)(0xE0 | c >> 12); u[k++] = (char)(0x80 | (c >> 6 & 63)); u[k++] = (char)(0x80 | (c & 63)); }
	}
	u[k] = 0;
	return k;
}
static int stand_in(const char *cp, int n)      /* does it look like "name~1A2B.ext" */
{
	for (int i = n - 5; i >= 0; i--) {
		if (cp[i] != '~' || (i + 5 < n && cp[i + 5] != '.')) continue;
		int k = 1;
		while (k < 5 && ((cp[i + k] >= '0' && cp[i + k] <= '9') || (cp[i + k] >= 'A' && cp[i + k] <= 'F'))) k++;
		if (k == 5) return 1;
	}
	return 0;
}
/* a secret of this machine's: the pass to the gateway's chats (apps/telega). For those outside there is no such file, in any folder */
static int hidden(const char *s, size_t n)
{
	while (n && (s[n - 1] == '.' || s[n - 1] == ' ')) n--;  /* dos opens it by "telega.cfg." too */
	return n == 10 && !strncasecmp(s, "telega.cfg", 10);
}
static struct mv_stat st;
static int32_t look(const char *p) { st.size = sizeof st; return mv_stat(p, &st); }
/* the last stand-in found: a file is asked about many times in a row */
static char al_dir[PATH], al_cp[256], al_name[256];
static void real_name(const char *dir, const char *cp, int n, char *name, int max)
{
	static struct mv_dirent e;
	char b[256];
	if ((int)strlen(al_cp) == n && !memcmp(al_cp, cp, (size_t)n) && !strcmp(al_dir, dir)) { if ((int)strlen(al_name) < max) strcpy(name, al_name); return; }
	int32_t d = mv_opendir(dir);
	if (d < 0) return;
	e.size = sizeof e;
	while (mv_readdir(d, &e) == 0) {
		if (sh_name_out(e.name, b, sizeof b) != n || memcmp(b, cp, (size_t)n) || (int)strlen(e.name) >= max) continue;
		strcpy(name, e.name);
		if (n < (int)sizeof al_cp) { strcpy(al_dir, dir); memcpy(al_cp, cp, (size_t)n); al_cp[n] = 0; strcpy(al_name, e.name); }
		break;
	}
	mv_close(d);
}
static int path_in(const char *cp, uint32_t n, char *out)       /* the path on the card; 0: not one */
{
	int o = (int)strlen(root);
	strcpy(out, root);
	for (uint32_t i = 0; i < n;) {
		uint32_t e = i;
		while (e < n && cp[e] != '/' && cp[e] != '\\') e++;
		int k = (int)(e - i);
		if (k) {
			if (cp[i] == '.' && (k == 1 || (k == 2 && cp[i + 1] == '.'))) return 0;         /* never out of the folder */
			if (o + 2 >= PATH) return 0;
			out[o] = 0;
			char *name = out + o + 1;
			if (!sh_name_in(cp + i, k, name, PATH - o - 1)) return 0;
			if (stand_in(cp + i, k)) {
				out[o] = '/';
				int32_t r = look(out);
				out[o] = 0;
				if (r) real_name(out, cp + i, k, name, PATH - o - 1);
			}
			if (hidden(name, strlen(name))) return 0;
			out[o] = '/';
			o += 1 + (int)strlen(name);
		}
		i = e + 1;
	}
	return 1;
}

/* ---------------------------------------------------------------- the time: FAT's fields in UTC (the server reads them so) */
volatile int32_t sh_zone;
static void fat_of(int64_t t, uint8_t *time, uint8_t *date)
{
	t -= sh_zone;
	if (t < 315532800) t = 315532800;                       /* 1980 */
	if (t > 4354819198) t = 4354819198;                     /* 2107 */
	uint32_t s = (uint32_t)(t % 86400), z = (uint32_t)(t / 86400) + 719468;         /* days from 1 March 0 */
	uint32_t era = z / 146097, d = z - era * 146097, y = (d - d / 1460 + d / 36524 - d / 146096) / 365;
	d -= 365 * y + y / 4 - y / 100;
	uint32_t m = (5 * d + 2) / 153;
	uint32_t day = d - (153 * m + 2) / 5 + 1, mon = m < 10 ? m + 3 : m - 9, year = y + era * 400 + (m >= 10);
	w16(time, s / 3600 << 11 | s / 60 % 60 << 5 | s % 60 / 2);
	w16(date, (year - 1980) << 9 | mon << 5 | day);
}
static int64_t of_fat(uint32_t time, uint32_t date)
{
	int32_t y = (int32_t)(date >> 9) + 1980, m = (int32_t)(date >> 5 & 15), d = (int32_t)(date & 31);
	y -= m <= 2;
	int32_t e = y / 400, yo = y - e * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	int64_t days = (int64_t)e * 146097 + yo * 365 + yo / 4 - yo / 100 + doy - 719468;
	return days * 86400 + (time >> 11) * 3600 + (time >> 5 & 63) * 60 + (time & 31) * 2 + sh_zone;
}

/* ---------------------------------------------------------------- what is open */
static void told(int what, const char *path, uint32_t size)
{
	const char *s = path + strlen(root);
	sh_info.what = what;
	sh_info.going = what == SH_READ || what == SH_WRITE;
	sh_info.failed = 0;
	sh_info.got = 0;
	sh_info.size = size;
	strncpy(sh_info.name, *s == '/' ? s + 1 : s, sizeof sh_info.name - 1);
	sh_count++;
}
static int bad(int32_t r) { if (r < 0 && r != MV_ENOENT) { sh_info.failed = r; sh_count++; } return 1; }
static void list_end(void) { if (dd >= 0) mv_close(dd); dd = -1; dd_have = 0; dd_path[0] = 0; }
static int32_t file_end(void)
{
	int32_t r = fd >= 0 ? mv_close(fd) : 0;
	fd = -1;
	fd_path[0] = 0;
	fd_dirty = 0;
	if (sh_info.going) { sh_info.going = 0; sh_count++; }
	if (r < 0) bad(r);
	return r;
}
static int32_t file_open(const char *path)
{
	fd_write = !sh_readonly;
	fd = mv_open(path, fd_write ? MV_O_RDWR : MV_O_RDONLY, 0);
	if (fd < 0 && fd_write) { fd_write = 0; fd = mv_open(path, MV_O_RDONLY, 0); }       /* a read-only one */
	fd_at = 0;
	fd_dirty = 0;
	if (fd >= 0 && path != fd_path) strcpy(fd_path, path);
	return fd;
}
static int within(const char *p, const char *dir)               /* p is dir or in it */
{
	size_t n = strlen(dir);
	return !strncasecmp(p, dir, n) && (!p[n] || p[n] == '/');
}
static int32_t go(uint32_t at)
{
	int64_t now;
	if (fd_at == at) return 0;
	int32_t r = mv_seek(fd, at, MV_SEEK_SET, &now);
	if (!r && now != (int64_t)at) r = MV_EINVAL;            /* past the end */
	fd_at = r ? 0xFFFFFFFFu : at;
	return r;
}
void sh_start(const char *r)
{
	strncpy(root, r, sizeof root - 1);
	al_cp[0] = 0;
	memset(&sh_info, 0, sizeof sh_info);
	sh_count++;
}
void sh_end(void) { list_end(); file_end(); }

/* ---------------------------------------------------------------- the operations */
static int do_stat(const char *path, uint8_t *a, uint32_t *n)
{
	if (fd_dirty && !strcasecmp(path, fd_path) && mv_fsync(fd) == 0) fd_dirty = 0;  /* its size is in the folder only then */
	int32_t r = look(path);
	if (r == MV_ENOENT || r == MV_ENOTDIR) return 2;
	if (r) return bad(r);
	int dir = (st.mode & MV_S_IFMT) == MV_S_IFDIR;
	memset(a, 0, 41);
	a[0] = (uint8_t)dir;
	if (!dir) { w32(a + 1, (uint32_t)st.bytes); w32(a + 5, (uint32_t)(st.bytes >> 32)); }
	uint8_t *e = a + 9;                                     /* the entry of FAT: attributes, times, the size */
	e[11] = (uint8_t)((st.attr & 0x27) | (dir ? 0x10 : 0) | (sh_readonly && !dir ? 1 : 0));
	fat_of(st.mtime, e + 22, e + 24);
	memcpy(e + 14, e + 22, 4);
	memcpy(e + 18, e + 24, 2);
	w32(e + 28, dir ? 0 : (uint32_t)st.bytes);
	*n = 41;
	return 0;
}
static int do_list(const char *path, uint32_t skip, uint8_t *a, uint32_t *n)
{
	if (fd_dirty && mv_fsync(fd) == 0) fd_dirty = 0;
	if (dd < 0 || skip != dd_at || strcmp(path, dd_path)) {
		list_end();
		dd = mv_opendir(path);
		if (dd < 0) return bad(dd);
		strcpy(dd_path, path);
		dd_at = 0;
	}
	uint32_t count = 0, o = 2, t0 = (uint32_t)(mv_time_us() / 1000);
	int32_t r = 0;
	for (;;) {
		char b[255];
		if (!dd_have) {
			dd_e.size = sizeof dd_e;
			if ((r = mv_readdir(dd, &dd_e)) != 0) break;
			if (dd_e.name[0] == '.' && (!dd_e.name[1] || (dd_e.name[1] == '.' && !dd_e.name[2]))) continue;
		}
		dd_have = 0;
		int k = sh_name_out(dd_e.name, b, sizeof b);
		if (!k || hidden(dd_e.name, strlen(dd_e.name))) continue;
		if (dd_at < skip) { dd_at++; continue; }
		if (o + 14 + (uint32_t)k > SH_ANS || (count && (uint32_t)(mv_time_us() / 1000) - t0 > 1000)) { dd_have = 1; break; }
		uint8_t *p = a + o;
		int dir = (dd_e.mode & MV_S_IFMT) == MV_S_IFDIR;
		*p++ = (uint8_t)k;
		memcpy(p, b, (size_t)k);
		p += k;
		*p++ = (uint8_t)dir;
		w32(p, dir ? 0 : (uint32_t)dd_e.bytes);
		w32(p + 4, dir ? 0 : (uint32_t)(dd_e.bytes >> 32));
		fat_of(dd_e.mtime, p + 10, p + 8);
		o += 14 + (uint32_t)k;
		dd_at++;
		count++;
	}
	if (r && r != MV_ENOENT) { list_end(); return bad(r); }
	if (!count) list_end();
	w16(a, count);
	*n = o;
	return 0;
}
static int do_open(const char *path, uint32_t flags, uint8_t *a, uint32_t *n)
{
	int32_t r;
	file_end();
	r = look(path);
	if (r && (r != MV_ENOENT || !(flags & 1))) return bad(r);
	if (!r && (st.mode & MV_S_IFMT) == MV_S_IFDIR) return 1;
	uint32_t size = r ? 0 : (uint32_t)st.bytes;
	if (r || flags & 2) {                                   /* made or emptied */
		if (sh_readonly) return 1;
		list_end();
		fd = mv_open(path, MV_O_RDWR | MV_O_CREAT | (flags & 2 ? MV_O_TRUNC : 0), 0644);
		fd_write = 1;
		fd_at = 0;
		size = 0;
		if (fd >= 0) { strcpy(fd_path, path); fd_dirty = 1; told(SH_WRITE, path, 0); }
	} else {
		file_open(path);
		if (fd >= 0) told(SH_READ, path, size);
	}
	if (fd < 0) return bad(fd);
	w32(a, ++handle);
	*n = 4;
	return 0;
}
static int do_read(uint32_t at, uint32_t size, uint8_t *a, uint32_t *n)
{
	int32_t r = size > SH_ANS ? MV_EINVAL : go(at);
	if (r == MV_EINVAL && size <= SH_ANS) { *n = 0; return 0; }     /* past the end: nothing */
	if (!r) r = mv_read(fd, a, size);
	if (r < 0) { fd_at = 0xFFFFFFFFu; return bad(r); }
	fd_at += (uint32_t)r;
	*n = (uint32_t)r;
	if (sh_info.what == SH_READ) { sh_info.got += (uint32_t)r; sh_count++; }
	return 0;
}
static int do_write(uint32_t at, const uint8_t *b, uint32_t size, uint8_t *a, uint32_t *n)
{
	if (sh_readonly || !fd_write) return 1;
	if (sh_info.what != SH_WRITE || !sh_info.going) told(SH_WRITE, fd_path, 0);
	int32_t r = go(at);
	if (!r) r = mv_write(fd, b, size);
	if (r != (int32_t)size) { fd_at = 0xFFFFFFFFu; return bad(r < 0 ? r : MV_ENOSPC); }
	fd_at += size;
	fd_dirty = 1;
	w32(a, size);
	*n = 4;
	sh_info.got += size;
	sh_count++;
	return 0;
}
static int do_trunc(const char *path, uint32_t size, uint32_t whole)
{
	int mine = fd >= 0 && fd_write && !strcasecmp(path, fd_path);
	int32_t f = mine ? fd : mv_open(path, MV_O_RDWR, 0);
	if (f < 0) return bad(f);
	int32_t r = mv_ftruncate(f, size);
	if (mine) {
		fd_at = 0xFFFFFFFFu;
		fd_dirty = 1;
		if (sh_info.what != SH_WRITE || !sh_info.going) told(SH_WRITE, path, 0);
		sh_info.size = whole;
		sh_count++;
	} else {
		int32_t c = mv_close(f);
		if (!r) r = c;
	}
	return r ? bad(r) : 0;
}
static int do_rename(const char *from, const char *to, int replace)
{
	int open = fd >= 0 && within(fd_path, from), going = sh_info.going;
	char was[PATH];
	if (!from[strlen(root)] || !to[strlen(root)]) return 1;
	if (!replace && strcasecmp(from, to) && !look(to)) return 1;
	list_end();
	al_cp[0] = 0;
	if (fd >= 0 && within(fd_path, to) && !open) file_end();
	if (open) {
		strcpy(was, fd_path);
		sh_info.going = 0;
		mv_close(fd);
		fd = -1;
	}
	int32_t r = mv_rename(from, to);
	if (open) {                                             /* its handle goes on with the new name */
		if (!r && strlen(to) + strlen(was + strlen(from)) < PATH) {
			char b[PATH];
			strcpy(b, to);
			strcat(b, was + strlen(from));
			file_open(b);
		} else file_open(was);
		if (fd < 0) fd_path[0] = 0;
	}
	if (r) { sh_info.going = going; return bad(r); }
	told(SH_RENAMED, to, 0);
	return 0;
}
static int do_delete(const char *path)
{
	if (!path[strlen(root)]) return 1;
	int32_t r = look(path);
	if (r) return bad(r);
	list_end();
	al_cp[0] = 0;
	if (fd >= 0 && within(fd_path, path)) file_end();
	r = (st.mode & MV_S_IFMT) == MV_S_IFDIR ? mv_rmdir(path) : mv_unlink(path);
	if (r == MV_ENOTEMPTY) return 2;
	if (r) return bad(r);
	told(SH_DELETED, path, 0);
	return 0;
}
static int do_meta(const char *path, const uint8_t *m, uint32_t n)
{
	if (n < 16 || m[0] < 16) return 1;
	if (fd_dirty && !strcasecmp(path, fd_path) && mv_fsync(fd) == 0) fd_dirty = 0;
	int32_t r = 0;
	if (m[1]) r = mv_chattr(path, m[2] & m[1] & 0x27u, ~(uint32_t)m[2] & m[1] & 0x27u);
	if (!r && m[3] & 4 && r16(m + 13)) {
		int open = fd >= 0 && !strcasecmp(path, fd_path);       /* its close would set the time again */
		int going = sh_info.going;
		if (open) mv_close(fd);
		r = mv_utime(path, of_fat(r16(m + 11), r16(m + 13)));
		if (open) { file_open(fd_path); sh_info.going = going; }
	}
	return r ? bad(r) : 0;
}
static int do_volume(uint8_t *a, uint32_t *n)
{
	struct mv_volume v = { .size = sizeof v };
	if (look(root)) return 1;
	int32_t r = mv_volume_info(st.volume, &v);
	if (r) return bad(r);
	w32(a, (uint32_t)(v.total_bytes / CLUSTER));
	w32(a + 4, sh_readonly || v.flags & MV_VOL_READONLY ? 0 : (uint32_t)(v.free_bytes / CLUSTER));
	a[8] = CLUSTER / 512;
	w16(a + 9, 512);
	*n = 11;
	return 0;
}
int sh_answer(const uint8_t *q, uint32_t qn, uint8_t *a, uint32_t *n)
{
	static char path[PATH], to[PATH];
	const uint8_t *more = 0;                                /* after the path */
	uint32_t mn = 0, op = qn ? q[0] : 0, k;
	*n = 0;
	switch (op) {
	case OP_CAPACITY:
		w32(a, CAPACITY);
		*n = 4;
		return 0;
	case OP_STATFS:
		return do_volume(a, n);
	case OP_CLOSE:
		if (qn < 5) return 1;
		if (fd < 0 || r32(q + 1) != handle) return 1;           /* the server takes it as closed long ago */
		file_end();
		return 0;
	case OP_READ:
		if (qn < 17 || fd < 0 || r32(q + 1) != handle || r32(q + 9)) return 1;
		return do_read(r32(q + 5), r32(q + 13), a, n);
	case OP_WRITE: case OP_WRITE_ALIGNED:
		k = op == OP_WRITE ? 17 : 18;
		if (qn < k || fd < 0 || r32(q + 1) != handle || r32(q + 9) || r32(q + 13) != qn - k) return 1;
		return do_write(r32(q + 5), q + k, qn - k, a, n);
	case OP_BANKED:
		if (qn < 16 || fd < 0 || r32(q + 1) != handle || q[5] != 0x85 || r16(q + 14) != qn - 16) return 1;
		return do_write(r32(q + 6), q + 16, qn - 16, a, n);
	}
	if (qn < 3) return 1;
	k = r16(q + 1);
	if (3 + k > qn) return 1;
	if (!path_in((const char *)q + 3, k, path)) return op == OP_STAT ? 2 : 1;
	more = q + 3 + k;
	mn = qn - 3 - k;
	switch (op) {
	case OP_STAT: return do_stat(path, a, n);
	case OP_READDIR: return mn < 2 ? 1 : do_list(path, r16(more), a, n);
	case OP_OPEN: return mn < 1 ? 1 : do_open(path, more[0], a, n);
	}
	if (sh_readonly) return 1;
	switch (op) {
	case OP_DELETE: case OP_RMDIR: return do_delete(path);
	case OP_MKDIR: {
		list_end();
		int32_t r = mv_mkdir(path, 0755);
		if (r) return bad(r);
		told(SH_MADE, path, 0);
		return 0;
	}
	case OP_RENAME: {
		if (mn < 3) return 1;
		k = 1;
		while (k < mn && more[k]) k++;
		if (k == mn || !path_in((const char *)more + 1, k - 1, to)) return 1;
		return do_rename(path, to, more[0]);
	}
	case OP_TRUNC: return mn < 4 ? 1 : do_trunc(path, r32(more), r32(more));
	case OP_TRUNC_PROGRESS: return mn < 8 ? 1 : do_trunc(path, r32(more), r32(more + 4));
	case OP_SETMETA: return do_meta(path, more, mn);
	}
	return 1;
}
