/* Malvina OS: the machine under BASIC's runtime (О10.2): libc's POSIX for the files, dos / exec for the rest */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "exec.h"
#include "dos.h"
#include "lua.h"
#include "lualib.h"
#include "lauxlib.h"
#include "basic.h"

uint32_t bsys_ticks(void) { return (uint32_t)(mv_time_us() / 1000); }
int bsys_sleep(uint32_t ms)
{
	for (; ms; ) {                          /* a second at a time: us in 32 bits */
		uint32_t k = ms < 1000 ? ms : 1000;
		if (mv_sleep_us(k * 1000u) == MV_EINTR) { mv_signal_check(MV_SIG_BREAK); return 1; }
		ms -= k;
	}
	return 0;
}
/* a key without waiting: the terminal raw for a moment (no echo, no lines), a read of what is there */
int bsys_inkey(char *buf, int size)
{
	struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
	if (mv_tty_get(0, &t) < 0) return 0;
	struct mv_tty raw = t;
	raw.mode &= ~(uint32_t)(MV_TTY_ECHO | MV_TTY_CANON);
	mv_tty_set(0, &raw);
	struct mv_pollfd p = { 0, MV_POLL_IN, 0 };
	int n = 0;
	if (mv_poll(&p, 1, 0) > 0 && (p.revents & MV_POLL_IN)) {
		int32_t r = mv_read(0, buf, (uint32_t)size);
		n = r > 0 ? (int)r : 0;
	}
	mv_tty_set(0, &t);
	return n;
}
void bsys_term_size(int *w, int *h)
{
	struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
	*w = 80;
	*h = 25;
	if (mv_tty_get(1, &t) == 0 && t.cols && t.rows) { *w = t.cols; *h = t.rows; }
}
/* SHELL: the system's shell runs it; while it runs, Ctrl+C goes on to it (as os.execute of lua: os/lua/mvlua.c),
 * the program goes on with its code */
int bsys_shell(const char *cmd)
{
	const char *av[] = { "sh", "-c", cmd, NULL };
	struct mv_exec x = { sizeof x, "/disk/System/Bin/sh.mvx", av, NULL, NULL, { -1, -1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
	fflush(stdout);
	mv_tid_t t = mv_exec(&x);
	if (t < 0) return -1;
	int32_t code = -1;
	for (;;) {
		mv_err_t r = mv_proc_wait(t, &code, 50000);
		if (r == t) return (int)code;
		if (r == MV_EINTR || mv_signal_check(MV_SIG_BREAK)) mv_signal(t, MV_SIG_BREAK);   /* the wait takes it */
	}
}
int bsys_stat(const char *path, int *isdir, long *size)
{
	struct stat s;
	if (stat(path, &s) < 0) return -1;
	*isdir = S_ISDIR(s.st_mode);
	*size = (long)s.st_size;
	return 0;
}
int bsys_dir(const char *dir, int (*f)(void *u, const char *name, int isdir), void *u)
{
	DIR *d = opendir(dir);
	if (!d) return -1;
	struct dirent *e;
	while ((e = readdir(d)) != NULL) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		if (f(u, e->d_name, e->d_type == DT_DIR)) break;
	}
	closedir(d);
	return 0;
}
int bsys_mkdir(const char *p) { return mkdir(p, 0755); }
int bsys_rmdir(const char *p) { return rmdir(p); }
int bsys_chdir(const char *p) { return chdir(p); }
int bsys_getcwd(char *b, int n) { return getcwd(b, (size_t)n) ? 0 : -1; }
int bsys_remove(const char *p) { return unlink(p); }
int bsys_rename(const char *a, const char *b) { return rename(a, b); }
int bsys_break(void) { return mv_signal_check(MV_SIG_BREAK) != 0; }
int bsys_readline(char *b, int n, const char *prompt)
{
	fputs(prompt, stdout);
	fflush(stdout);
	if (fgets(b, n, stdin)) {
		if (!isatty(0)) { fputs(b, stdout); if (!strchr(b, '\n')) fputc('\n', stdout); }   /* from a file: shown */
		return 1;
	}
	if (feof(stdin)) return 0;
	clearerr(stdin);                        /* Ctrl+C: the read ended with EINTR (the terminal echoed ^C) */
	mv_signal_check(MV_SIG_BREAK);
	return -1;
}
/* the watch: a task of this process; every 100 ms (or at once when told to stop) */
static struct watch {
	volatile int stop;
	lua_State *L;
	void (*arm)(lua_State *L);
	mv_tid_t task;
} w;
static int32_t watch_task(void *arg)
{
	(void)arg;
	while (!w.stop) {
		mv_wait(1u << 15, 100000);              /* bit 15: never the OS's; bsys_watch_stop sends it */
		if (!w.stop) w.arm(w.L);
	}
	return 0;
}
void bsys_watch_start(lua_State *L, void (*arm)(lua_State *L))
{
	w.stop = 0;
	w.L = L;
	w.arm = arm;
	struct mv_spawn sp = { sizeof sp, watch_task, NULL, 2048, MV_PRI_NORMAL, { 0 }, "basic-break" };
	w.task = mv_task_spawn(&sp);
	if (w.task < 0) arm(L);                 /* no task: the hook once at least */
}
void bsys_watch_stop(void)
{
	if (w.task < 0) return;
	w.stop = 1;
	mv_signal(w.task, 1u << 15);
	int32_t code;
	mv_task_wait(w.task, &code, MV_FOREVER);
	w.task = -1;
}

/* Lua's memory: blocks up to 256 bytes from slabs, a free list per size (8, 16, ... 256), O(1); bigger ones from
 * malloc. libc's malloc is first fit over one list of the process: Lua's thousands of small blocks (a deep
 * recursion's CallInfos: 20 s to its error) make it slow. Lua gives the old size back: no headers. */
#define SLAB   4064                             /* under libc's BIG (4096): from its chunks */
#define CLASSES 32
struct pool { void *free[CLASSES]; void *slabs; uint8_t *cur; uint32_t left; };
static void *p_alloc(void *ud, void *ptr, size_t osize, size_t nsize)
{
	struct pool *p = ud;
	if (!ptr) osize = 0;                    /* then osize is the kind of object */
	uint32_t oc = osize && osize <= 256 ? (uint32_t)(osize + 7) / 8 - 1 : CLASSES;
	if (nsize == 0) {
		if (!ptr) return NULL;
		if (oc < CLASSES) { *(void **)ptr = p->free[oc]; p->free[oc] = ptr; }
		else free(ptr);
		return NULL;
	}
	uint32_t nc = nsize <= 256 ? (uint32_t)(nsize + 7) / 8 - 1 : CLASSES;
	if (ptr && nc == oc && nc < CLASSES) return ptr;
	if (ptr && oc == CLASSES && nc == CLASSES) return realloc(ptr, nsize);
	void *q;
	if (nc < CLASSES) {
		if (p->free[nc]) { q = p->free[nc]; p->free[nc] = *(void **)q; }
		else {
			uint32_t sz = (nc + 1) * 8;
			if (p->left < sz) {
				uint8_t *s = malloc(SLAB);
				if (!s) return ptr && nsize <= osize ? ptr : NULL;
				*(void **)s = p->slabs;         /* the slabs' list: the first word of each */
				p->slabs = s;
				p->cur = s + 8;
				p->left = SLAB - 8;
			}
			q = p->cur;
			p->cur += sz;
			p->left -= sz;
		}
	} else q = malloc(nsize);
	if (!q) return ptr && nsize <= osize ? ptr : NULL;   /* Lua: a block made smaller never fails (it stays) */
	if (ptr) {
		memcpy(q, ptr, osize < nsize ? osize : nsize);
		p_alloc(ud, ptr, osize, 0);
	}
	return q;
}
static int p_panic(lua_State *L)
{
	fprintf(stderr, "basic: %s\n", lua_tostring(L, -1) ? lua_tostring(L, -1) : "?");
	return 0;
}
lua_State *bsys_newstate(void)
{
	struct pool *p = calloc(1, sizeof *p);
	if (!p) return NULL;
	lua_State *L = lua_newstate(p_alloc, p);
	if (!L) { free(p); return NULL; }
	lua_atpanic(L, p_panic);
	luaL_openlibs(L);
	return L;
}
void bsys_close(lua_State *L)
{
	void *ud;
	lua_getallocf(L, &ud);
	lua_close(L);
	struct pool *p = ud;
	while (p->slabs) { void *n = *(void **)p->slabs; free(p->slabs); p->slabs = n; }
	free(p);
}

