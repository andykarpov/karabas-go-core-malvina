/* Malvina OS (О2): processes, the dos slots mv_exec / mv_proc_wait / mv_proc_args / mv_getenv. They
 * live in the OS image next to exec (a partial dos table: the other dos slots come with О3).
 *
 * mv_exec checks the file, builds the block of the new process (path, argv, envp: one mv_alloc), then
 * in one forbid spawns the process's first task and hands the block over to it: from then on it is
 * the child's and goes when the child ends. The child loads itself (__mv_proc_start: its libraries,
 * referenced by its process, then the program into its own memory), sets `started` in its entry of
 * exec's process table (static: it outlives the child, which may end before the parent looks),
 * signals the parent (MV_SIG_CHILD) and jumps to the program. A child that ends without that mark
 * (its file is bad, a library is missing, it crashed while loading) is reaped by mv_exec and its exit
 * code (MV_E*) is mv_exec's result. Neither side touches the other's memory.
 *
 * Files: a path with '/' is read through dos (the fs task, О3) by the parent into a block of its own,
 * handed to the child with its process block (the child frees it once loaded); a name without '/' is
 * looked up in the pack of the OS image (until PATH, О3.5). cwd, the descriptors and MV_EXEC_DETACH:
 * MV_ENOSYS until О3.5. */
#include <stddef.h>
#include "exec.h"
#include "dos.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"
#include "os/mvx2.h"
#include "libs.h"

int32_t __mv_reap(mv_tid_t t, int32_t *code);
int32_t __mv_detach(mv_tid_t t);
uint32_t __mv_con_of(mv_tid_t proc);
void __mv_con_set(mv_tid_t proc, uint32_t mask);
uint32_t __mv_loc_of(mv_tid_t proc);
int __mv_stream_peek(int32_t fd, uint8_t *obj, uint8_t *side, uint8_t *gen);
mv_err_t __mv_stream_adopt(int32_t i, uint8_t obj, uint8_t side, uint8_t gen);
int32_t __mv_fs_realdir(const char *path, char *buf, uint32_t size);
mv_err_t __mv_fs_inherit(const int32_t *map, const char *dir);
mv_err_t __mv_fs_fstat(int32_t fd, struct mv_stat *st);

#define PB_MAGIC 0x4D565042u            /* 'MVPB' */
struct pblk {                           /* owned by the process's first task */
	uint32_t magic;
	mv_tid_t parent;                /* the task in mv_exec */
	int32_t argc;
	const char **argv;              /* argc + 1 pointers */
	const char **envp;              /* NULL-terminated */
	const char *path;
	uint8_t *file;                  /* the program read from a volume (the child's, freed once loaded), or NULL: the pack */
	uint32_t file_len;
	uint32_t con;                   /* which of the child's 0-2 are the console */
	int32_t map[3];                 /* the parent's descriptors (of fs) the child's 0-2 name, -1: none */
	uint8_t sobj[3], sside[3], sgen[3];   /* О5.1: the child's 0-2 that are pipes' ends: the object (sside 0: none) */
	const char *cwd;                /* the child's directory (absolute, plain), NULL: "/" (no fs) */
	const char *end;                /* the block's end: its strings are not mv_setenv's blocks */
};

/* the processes started by mv_exec, by task slot; an entry counts only while its id is the task's.
 * `given`: mv_exec has returned its id; until then mv_proc_wait leaves it alone (mv_exec reaps a
 * child that fails, and must not lose one that ran and ended quickly to a waiting sibling task) */
static struct { mv_tid_t id, pproc; struct pblk *b; volatile int32_t started, given; uint8_t *icon; } procs[K_TASKS];

/* the icon of a running program (MVX2_ICON_BYTES, in its memory), 0: none or not running. wm copies it
 * under mv_forbid: the block goes with the process. */
const uint8_t *__mv_proc_icon(mv_tid_t p)
{
	return p > 0 && procs[p & 0xFF].id == p && __mv_alive(p) ? procs[p & 0xFF].icon : 0;
}
/* the file of a running program from / (OS-API 74: a relative one made full; as PATH found it) into buf: its length, MV_ESRCH not
 * running, MV_EINVAL longer than n - 1 (wm: the Dock's pins, OS-API 61) */
int32_t mv_proc_path(mv_tid_t p, char *buf, uint32_t n)       /* exec slot 50 (correction 72) */
{
	int32_t r = MV_ESRCH;
	mv_forbid();                            /* its block goes with it */
	if (p > 0 && procs[p & 0xFF].id == p && __mv_alive(p) && procs[p & 0xFF].b && n) {
		const char *s = procs[p & 0xFF].b->path;
		uint32_t k = 0;
		while (s[k] && k < n - 1) { buf[k] = s[k]; k++; }
		buf[k] = 0;
		r = s[k] ? MV_EINVAL : (int32_t)k;
	}
	mv_permit();
	return r;
}
#define MIN_STACK 4096                  /* the child loads itself on its program's stack first */

static uint32_t slen(const char *s) { uint32_t n = 0; while (s[n]) n++; return n; }

/* a whole file of a volume into a new block of the caller (MV_E*: none, too big, no memory) */
int32_t __mv_file_read(const char *path, uint8_t **out, uint32_t *len)
{
	int32_t fd = mv_open(path, MV_O_RDONLY, 0);
	if (fd < 0) return fd;
	struct mv_stat st = { sizeof st };
	int32_t r = mv_fstat(fd, &st);
	uint8_t *b = 0;
	if (!r && st.bytes > 0x200000) r = MV_ENOMEM;
	if (!r && !(b = mv_alloc(st.bytes ? (uint32_t)st.bytes : 1, 0))) r = MV_ENOMEM;
	if (!r) {
		int32_t got = mv_read(fd, b, (uint32_t)st.bytes);
		if (got < 0) r = got;
		else if ((uint32_t)got != st.bytes) r = MV_EIO;
	}
	mv_close(fd);
	if (r) { mv_free(b); return r; }
	*out = b;
	*len = (uint32_t)st.bytes;
	return 0;
}
/* correction 91: an MVX1 program (a demo, a test: the whole machine is its own) instead of the system, as the boot ROM
 * starts it. All that may fail is before fs stops, and the kernel checks the header by itself both times. */
int32_t __mv_k_boot(const uint8_t *file, uint32_t n, int32_t go);
mv_err_t __mv_fs_end(int32_t how);      /* dos.c: 1 synced and ended, 2 also after an error, 3 synced only */
mv_err_t mv_boot(const char *path)
{
	uint32_t h[8];
	int32_t fd = mv_open(path, MV_O_RDONLY, 0);
	if (fd < 0) return fd;
	struct mv_stat st = { sizeof st };
	int32_t r = mv_fstat(fd, &st), got = r ? r : mv_read(fd, h, sizeof h);
	uint8_t *b = 0;
	uint32_t n = sizeof h + h[3];           /* what follows the program in the file is not read */
	if (got < 0) r = got;
	else if (got != (int32_t)sizeof h || h[3] > 0x400000 || st.bytes < n) r = MV_ENOEXEC;
	else if (!(r = __mv_k_boot((const uint8_t *)h, n, 0))) {
		if (!(b = mv_alloc(n + 4, 0))) r = MV_ENOMEM;       /* + 4: copied by longs */
		else {
			for (uint32_t i = 0; i < 8; i++) ((uint32_t *)b)[i] = h[i];
			got = mv_read(fd, b + sizeof h, h[3]);
			r = got < 0 ? got : (uint32_t)got != h[3] ? MV_EIO : 0;
		}
	}
	mv_close(fd);
	if (!r) r = __mv_fs_end(1);
	if (!r) r = __mv_k_boot(b, n, 1);       /* does not return */
	mv_free(b);
	return r;
}
/* О25 (OS-API 93): what is open written, then the MCU loads the core from the card again: the machine starts anew */
mv_err_t mv_core_reload(void)
{
	if (!FEAT(FEAT_RELOAD)) return MV_ENOSYS;
	int32_t r = __mv_fs_end(1);
	if (r) return r;
	LINK_RELOAD = 0x4B47;
	for (;;) mv_sleep_us(1000000);
}
/* О28 (OS-API 96): the end of the work. The last screen is wm's and needs the disk: the files are tried first, so that an error
 * leaves the desktop as it was */
int32_t __mv_k_down(uint32_t how);
int32_t (*__mv_down_screen)(int32_t on);        /* wm's, set at its start; none in a system without it */
mv_err_t mv_shutdown(uint32_t how)
{
	uint32_t force = how & MV_DOWN_FORCE, to = how & ~MV_DOWN_FORCE;
	if (to > MV_DOWN_SAFE) return MV_EINVAL;
	int32_t r = __mv_fs_end(3);
	if (r && !force) return r;
	if (to == MV_DOWN_OFF && __mv_down_screen) __mv_down_screen(1);
	r = __mv_fs_end(force ? 2 : 1);
	if (!r) r = __mv_k_down(to);            /* does not return */
	if (to == MV_DOWN_OFF && __mv_down_screen) __mv_down_screen(0);
	return r;
}
static int has_slash(const char *s) { for (; *s; s++) if (*s == '/') return 1; return 0; }

static struct pblk *mine(void)
{
	mv_tid_t p = K_PUB->cur->process;
	return procs[p & 0xFF].id == p ? procs[p & 0xFF].b : 0;
}

/* ---- the environment of a process: its block's envp until mv_setenv makes it a table of its own (the
 * array and every string set: blocks given to the process's first task, so they go with the process) */
static struct { mv_tid_t proc; const char **env; } envs[K_TASKS];

static const char *const *env_of(mv_tid_t p)
{
	static const char *const none[1] = { 0 };
	if (envs[p & 0xFF].proc == p && envs[p & 0xFF].env) return envs[p & 0xFF].env;
	struct pblk *b = procs[p & 0xFF].id == p ? procs[p & 0xFF].b : 0;
	return b ? b->envp : none;
}
static int env_match(const char *e, const char *name)    /* "NAME=..." */
{
	uint32_t k = 0;
	while (name[k] && e[k] == name[k]) k++;
	return !name[k] && e[k] == '=';
}

mv_err_t mv_setenv(const char *name, const char *value)
{
	if (!name || !*name) return MV_EINVAL;
	for (const char *q = name; *q; q++) if (*q == '=') return MV_EINVAL;
	mv_tid_t p = K_PUB->cur->process;
	char *str = 0;
	if (value) {                            /* "NAME=value", the process's */
		uint32_t nl = slen(name), vl = slen(value);
		if (!(str = mv_alloc(nl + vl + 2, 0))) return MV_ENOMEM;
		for (uint32_t i = 0; i < nl; i++) str[i] = name[i];
		str[nl] = '=';
		for (uint32_t i = 0; i <= vl; i++) str[nl + 1 + i] = value[i];
		mv_mem_give(str, p);
	}
	mv_forbid();                            /* one table at a time per process */
	const char *const *old = env_of(p);
	struct pblk *b = procs[p & 0xFF].id == p ? procs[p & 0xFF].b : 0;
	uint32_t n = 0;
	while (old[n]) n++;
	const char **t = mv_alloc(4 * (n + 2), 0);
	if (!t) { mv_permit(); mv_free(str); return MV_ENOMEM; }
	uint32_t k = 0;
	const char *gone = 0;
	for (uint32_t i = 0; i < n; i++) {
		if (env_match(old[i], name)) { gone = old[i]; continue; }
		t[k++] = old[i];
	}
	if (str) t[k++] = str;
	t[k] = 0;
	if (!k && !b) { mv_free(t); t = 0; }   /* empty, and no block to fall back to: no table at all */
	else mv_mem_give(t, p);
	const char **was = envs[p & 0xFF].proc == p ? envs[p & 0xFF].env : 0;
	envs[p & 0xFF].proc = p;
	envs[p & 0xFF].env = t;
	mv_permit();
	mv_free(was);                           /* the old table, and the old string if it was a set one */
	if (gone && !(b && gone >= (const char *)b && gone < b->end)) mv_free((void *)gone);
	return 0;
}

/* ---- the child's side: the first task of the new process */
static int32_t p_need(uint8_t id, uint16_t slots, void *ctx)
{
	int32_t r = __mv_lib_get(id, slots, *(mv_tid_t *)ctx);
	return r < 0 ? r : 0;
}
static void *p_alloc(uint32_t size, void *ctx) { (void)ctx; return mv_alloc(size, 0); }   /* goes with the process */
static void p_free(void *p, void *ctx) { (void)ctx; mv_free(p); }
static uint32_t p_addr(const void *p, void *ctx) { (void)ctx; return (uint32_t)p; }

static int32_t __mv_proc_start(void *arg)
{
	struct pblk *b = arg;
	mv_tid_t me0 = K_PUB->cur->process;
	__mv_con_set(me0, b->con);              /* before its program runs: a parent may close its own at once */
	for (int i = 0; i < 3; i++)             /* pipes' ends: counted before `started` (the parent waits for it) */
		if (b->sside[i]) { mv_err_t r = __mv_stream_adopt(i, b->sobj[i], b->sside[i], b->sgen[i]); if (r) return r; }
	if (b->map[0] >= 0 || b->map[1] >= 0 || b->map[2] >= 0 || b->cwd) {
		int32_t r = __mv_fs_inherit(b->map, b->cwd);
		if (r && !(r == MV_ENOSYS && b->map[0] < 0 && b->map[1] < 0 && b->map[2] < 0)) return r;
	}
	uint32_t len = b->file_len;
	const uint8_t *f = b->file ? b->file : __mv_file(b->path, &len);
	if (!f) return MV_ENOENT;
	mv_tid_t me = K_PUB->cur->process;
	int32_t r = mvx2_requires(f, len, p_need, &me);
	if (r) return r;
	struct mvx2_env env = { p_alloc, p_free, __mv_lib_find, p_addr, 0 };
	struct mvx2_loaded L;
	r = mvx2_load(f, len, &env, &L);
	uint8_t *icon = 0;
	if (!r && L.icon && (icon = mv_alloc(MVX2_ICON_BYTES, 0)) != 0)   /* goes with the process; none: the common one */
		for (uint32_t i = 0; i < MVX2_ICON_BYTES; i++) icon[i] = L.icon[i];
	if (b->file) { mv_free(b->file); b->file = 0; }   /* loaded: the program is in its own blocks now */
	if (r) return r;
	if ((L.flags & MVX2_F_LIBRARY) || !L.entry) return MV_ENOEXEC;
	mv_forbid();
	mv_tid_t id = mv_task_self();
	if (procs[id & 0xFF].id == id) { procs[id & 0xFF].started = 1; procs[id & 0xFF].icon = icon; }   /* the program runs: mv_exec may return */
	mv_signal(b->parent, MV_SIG_CHILD);     /* MV_ESRCH if it is gone: nobody waits */
	mv_permit();
	return ((int32_t (*)(void))L.entry)();  /* crt0: argv from mv_proc_args, main */
}

/* ---- the parent's side */
/* О29: the last program started on its own (from the menu, the Dock, Files, Programs ...) and when: wm shows the pointer
 * "starting" until its first window, its end or 10 s; -1: being read */
volatile mv_tid_t __mv_start_pid;
volatile uint32_t __mv_start_us;
static int32_t exec_do(const struct mv_exec *ue);
int32_t mv_exec(const struct mv_exec *ue)
{
	int det = ue && ue->size >= offsetof(struct mv_exec, flags) + sizeof ue->flags && (ue->flags & MV_EXEC_DETACH);
	if (det) { __mv_start_us = (uint32_t)mv_time_us(); __mv_start_pid = -1; }
	int32_t r = exec_do(ue);
	if (det && __mv_start_pid == -1) __mv_start_pid = r > 0 ? r : 0;
	return r;
}
static int32_t exec_do(const struct mv_exec *ue)
{
	struct mv_exec e = { 0 };
	if (!ue || ue->size < offsetof(struct mv_exec, envp)) return MV_EINVAL;
	uint32_t n = ue->size < sizeof e ? ue->size : sizeof e;
	for (uint32_t i = 0; i < n; i++) ((uint8_t *)&e)[i] = ((const uint8_t *)ue)[i];
	if (!e.path) return MV_EINVAL;
	if (n < offsetof(struct mv_exec, flags)) e.fd[0] = e.fd[1] = e.fd[2] = -1;   /* an older structure: the same numbers */
	if (e.flags & ~MV_EXEC_DETACH) return MV_EINVAL;
	__mv_lib_gc();                          /* libraries of children nobody reaped (detached ones) */
	/* the child's 0-2: the console, or a descriptor of fs it will name too (the caller's, checked now) */
	mv_tid_t self = K_PUB->cur->process;
	uint32_t ccon = 0, mycon = __mv_con_of(self), mystr = __mv_loc_of(self);
	int32_t map[3];
	uint8_t sobj[3] = { 0 }, sside[3] = { 0 }, sgen[3] = { 0 };
	for (int i = 0; i < 3; i++) {
		int32_t src = e.fd[i] == -1 ? i : e.fd[i];
		map[i] = -1;
		if (src < 0 || src >= 32) return MV_EBADF;
		if (mystr >> src & 1) {            /* a pipe's end: the child names the same object */
			if (!__mv_stream_peek(src, &sobj[i], &sside[i], &sgen[i])) { if (e.fd[i] != -1) return MV_EBADF; sside[i] = 0; }
			continue;
		}
		if (mycon >> src & 1) { ccon |= 1u << i; continue; }
		struct mv_stat st = { 8 };
		int32_t r = __mv_fs_fstat(src, &st);
		if (r == 0) map[i] = src;
		else if (e.fd[i] != -1) return r == MV_ENOSYS ? MV_EBADF : r;   /* given, but not open */
	}
	/* its directory: the given one (checked) or the caller's */
	char *dir = mv_alloc(512, 0);
	if (!dir) return MV_ENOMEM;
	int32_t dl = e.cwd ? __mv_fs_realdir(e.cwd, dir, 512) : mv_getcwd(dir, 512);
	if (dl == MV_ENOSYS && !e.cwd) dl = -1;  /* no fs: no directories */
	else if (dl < 0) { mv_free(dir); return dl; }
	uint32_t len, stack;
	uint16_t fl;
	uint8_t lid;
	uint8_t *own = 0;
	const uint8_t *f;
	const char *path = e.path;
	char *cand = 0;                         /* the file PATH found */
	if (has_slash(path)) {
		int32_t r = __mv_file_read(path, &own, &len);
		if (r) { mv_free(dir); return r; }
		f = own;
		if (path[0] != '/' && (cand = mv_alloc(512 + 256, 0))) {   /* OS-API 74: kept from /: its directory made plain
		                                                               * from the caller's (into cand), the name after it */
			uint32_t b = 0, nl = slen(path);
			for (uint32_t i = 0; i < nl; i++) if (path[i] == '/') b = i;   /* a '/' is there, not first */
			int32_t cl = -1;
			if (b < 256) {
				for (uint32_t i = 0; i < b; i++) cand[512 + i] = path[i];
				cand[512 + b] = 0;
				cl = __mv_fs_realdir(cand + 512, cand, 512);
			}
			if (cl > 0 && (uint32_t)cl + 1 + (nl - b - 1) + 1 <= 512) {
				uint32_t k = (uint32_t)cl;
				if (cand[k - 1] != '/') cand[k++] = '/';
				for (uint32_t i = b + 1; i <= nl; i++) cand[k++] = path[i];
				path = cand;
			}                               /* no fs, too long: as it was given */
		}
	} else if (!(f = __mv_file(path, &len))) {
		/* not in the pack of the OS image: the directories of PATH, the name as it is, then with .mvx */
		int32_t r = MV_ENOENT;
		const char *pp = mv_getenv("PATH");
		uint32_t nl = slen(path);
		int ext = nl > 4 && path[nl - 4] == '.' && path[nl - 3] == 'm' && path[nl - 2] == 'v' && path[nl - 1] == 'x';
		if (pp && !(cand = mv_alloc(512, 0))) r = MV_ENOMEM;
		while (cand && *pp && r == MV_ENOENT) {
			uint32_t dl2 = 0;
			while (pp[dl2] && pp[dl2] != ':') dl2++;
			if (dl2 && dl2 + 1 + nl + 5 <= 512) {
				for (uint32_t i = 0; i < dl2; i++) cand[i] = pp[i];
				cand[dl2] = '/';
				for (uint32_t i = 0; i <= nl; i++) cand[dl2 + 1 + i] = path[i];
				r = __mv_file_read(cand, &own, &len);
				if ((r == MV_ENOENT || r == MV_ENOTDIR || r == MV_EISDIR) && !ext) {
					const char *x = ".mvx";
					for (uint32_t i = 0; i < 5; i++) cand[dl2 + 1 + nl + i] = x[i];
					r = __mv_file_read(cand, &own, &len);
				}
				if (r == MV_ENOTDIR || r == MV_EISDIR) r = MV_ENOENT;   /* not a program here: on */
			}
			pp += dl2;
			if (*pp) pp++;
		}
		if (r) { mv_free(cand); mv_free(dir); return r; }
		f = own;
		path = cand;
	}
	if (mvx2_peek(f, len, &stack, &fl, &lid) || (fl & MVX2_F_LIBRARY)) { mv_free(own); mv_free(cand); mv_free(dir); return MV_ENOEXEC; }
	if (stack && stack < MIN_STACK) stack = MIN_STACK;

	/* the block: header, argv[], envp[], the strings */
	static const char *const none[1] = { 0 };
	const char *const *argv = e.argv ? e.argv : none;
	const char *const *envp = e.envp ? e.envp : env_of(self);
	uint32_t argc = 0, envc = 0, sz = sizeof(struct pblk) + slen(path) + 1;
	while (argv[argc]) sz += slen(argv[argc++]) + 1;
	while (envp[envc]) sz += slen(envp[envc++]) + 1;
	if (!argc) sz += slen(path) + 1;        /* no argv: argv[0] = the path */
	sz += 4 * (argc + 1 + 1 + envc + 1);
	if (dl >= 0) sz += (uint32_t)dl + 1;
	struct pblk *b = mv_alloc(sz, 0);
	if (!b) { mv_free(own); mv_free(cand); mv_free(dir); return MV_ENOMEM; }
	b->magic = PB_MAGIC;
	b->file = own;
	b->file_len = len;
	b->parent = mv_task_self();
	b->argv = (const char **)(b + 1);
	b->envp = b->argv + (argc ? argc : 1) + 1;
	char *s = (char *)(b->envp + envc + 1);
	b->argc = (int32_t)(argc ? argc : 1);
	for (uint32_t i = 0; i < (argc ? argc : 1) + envc; i++) {
		const char *from = i < argc ? argv[i] : !argc && !i ? path : envp[i - (argc ? argc : 1)];
		const char **to = i < (argc ? argc : 1) ? &b->argv[i] : &b->envp[i - (argc ? argc : 1)];
		*to = s;
		for (uint32_t k = 0; (*s++ = from[k]); k++) ;
	}
	b->argv[b->argc] = 0;
	b->envp[envc] = 0;
	b->path = s;
	for (uint32_t k = 0; (*s++ = path[k]); k++) ;
	b->cwd = 0;
	if (dl >= 0) { b->cwd = s; for (uint32_t k = 0; (*s++ = dir[k]); k++) ; }
	b->end = s;
	mv_free(dir);
	mv_free(cand);
	path = b->path;
	b->con = ccon;
	for (int i = 0; i < 3; i++) { b->map[i] = map[i]; b->sobj[i] = sobj[i]; b->sside[i] = sside[i]; b->sgen[i] = sgen[i]; }
	/* its name (correction 58): the header's, else the file's without .mvx */
	char name[32];
	if (!mvx2_name(f, len, name, sizeof name)) {
		const char *base = path;
		for (const char *p = path; *p; p++) if (*p == '/') base = p + 1;
		uint32_t n = 0;
		while (base[n] && n < sizeof name - 1) { name[n] = base[n]; n++; }
		name[n] = 0;
		if (n > 4 && name[n - 4] == '.' && name[n - 3] == 'm' && name[n - 2] == 'v' && name[n - 1] == 'x') name[n - 4] = 0;
	}

	struct mv_spawn sp = { sizeof sp, __mv_proc_start, b, stack, e.priority, { 1, 0, 0 }, name };   /* reserved[0] 1: a new process */
	mv_forbid();                            /* the child does not run before it owns its block */
	mv_tid_t t = mv_task_spawn(&sp);
	if (t < 0) { mv_permit(); mv_free(own); mv_free(b); return t; }
	mv_mem_give(b, t);
	if (own) mv_mem_give(own, t);
	procs[t & 0xFF].id = t;
	procs[t & 0xFF].pproc = K_PUB->cur->process;
	procs[t & 0xFF].b = b;
	procs[t & 0xFF].started = 0;
	procs[t & 0xFF].given = 0;
	procs[t & 0xFF].icon = 0;
	mv_permit();

	/* its report: `started` in its block, or its end */
	uint32_t got = 0;
	for (;;) {
		mv_forbid();
		int alive = __mv_alive(t), started = procs[t & 0xFF].id == t && procs[t & 0xFF].started;
		mv_permit();
		if (started) break;
		if (!alive) {
			int32_t code = MV_ENOEXEC;
			__mv_reap(t, &code);
			procs[t & 0xFF].id = 0;
			__mv_lib_gc();
			if (got) mv_signal(mv_task_self(), MV_SIG_CHILD);
			return code < 0 ? code : MV_ENOEXEC;   /* a crash or a kill while loading: MV_ENOEXEC */
		}
		got |= mv_wait(MV_SIG_CHILD, MV_FOREVER);
	}
	/* the MV_SIG_CHILD it took may have been another child's end too: give it back (a spurious wake
	 * is harmless, mv_proc_wait reaps before it waits) */
	if (e.flags & MV_EXEC_DETACH) {         /* nobody waits for it: the kernel frees it at its end */
		mv_forbid();
		if (procs[t & 0xFF].id == t) procs[t & 0xFF].pproc = 0;   /* its entry stays: its block, its environment */
		__mv_detach(t);
		mv_permit();
	}
	procs[t & 0xFF].given = 1;
	if (got) mv_signal(mv_task_self(), MV_SIG_CHILD);
	return t;
}

/* id > 0: that child process; -1: any. The id of the reaped child, or MV_E* */
mv_err_t mv_proc_wait(mv_tid_t id, int32_t *code, uint32_t timeout_us)
{
	mv_tid_t me = K_PUB->cur->process;
	if (id != -1) {
		if (id <= 0 || procs[id & 0xFF].id != id || procs[id & 0xFF].pproc != me || !procs[id & 0xFF].given) return MV_ESRCH;
		int32_t r = mv_task_wait(id, code, timeout_us);
		if (r == 0 || r == MV_ESRCH) { procs[id & 0xFF].id = 0; __mv_lib_gc(); }
		return r ? r : id;
	}
	uint64_t end = timeout_us == MV_FOREVER ? 0 : mv_time_us() + timeout_us;
	for (;;) {
		int living = 0, starting = 0;
		mv_tid_t done = 0;
		mv_forbid();
		for (int i = 0; i < K_TASKS && !done; i++) {
			if (!procs[i].id || procs[i].pproc != me) continue;
			if (!procs[i].given) { starting = 1; continue; }   /* still in mv_exec: not ours to reap */
			int32_t r = __mv_reap(procs[i].id, code);   /* not yet: it signals us at its end (joiner) */
			if (r == MV_EAGAIN) living = 1;
			else { if (!r) done = procs[i].id; procs[i].id = 0; }
		}
		mv_permit();
		if (done) { __mv_lib_gc(); return done; }
		if (!living && !starting) return MV_ESRCH;
		uint32_t left = MV_FOREVER;
		if (timeout_us != MV_FOREVER) {
			uint64_t now = mv_time_us();
			if (now >= end) return MV_ETIMEDOUT;
			left = (uint32_t)(end - now);
		}
		if (starting && left > 10000) left = 10000;   /* nobody signals us when mv_exec gives it: look again */
		if (mv_wait(MV_SIG_CHILD | MV_SIG_BREAK, left) & MV_SIG_BREAK) return MV_EINTR;
	}
}

int32_t mv_proc_args(const char *const **argv)
{
	static const char *const none[1] = { 0 };
	struct pblk *b = mine();
	*argv = b ? b->argv : none;
	return b ? b->argc : 0;
}

const char *const *mv_environ(void)     /* correction 69: the whole list (env, export) */
{
	return env_of(K_PUB->cur->process);
}
const char *mv_getenv(const char *name)
{
	if (!name || !*name) return 0;
	for (const char *const *e = env_of(K_PUB->cur->process); *e; e++)
		if (env_match(*e, name)) return *e + slen(name) + 1;
	return 0;
}
