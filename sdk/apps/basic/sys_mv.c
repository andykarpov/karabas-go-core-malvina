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
#include "luabreak.h"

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
/* a key without waiting, a read of what is there. О10.5 (the board): the terminal stays raw (no echo, no lines) from
 * the first INKEY$ until a line is read (INPUT, LINE INPUT, the dialogue), SHELL or the end (bsys_cooked): raw only
 * for the poll left the keys pressed between two polls to the line editing, which echoed them and ate Esc and the
 * arrows' Esc */
static struct mv_tty cooked;
static int raw_on;
void bsys_cooked(void)
{
	if (raw_on) { mv_tty_set(0, &cooked); raw_on = 0; }
}
int bsys_inkey(char *buf, int size)
{
	if (!raw_on) {
		struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
		if (mv_tty_get(0, &t) < 0) return 0;
		struct mv_tty raw = t;
		raw.mode &= ~(uint32_t)(MV_TTY_ECHO | MV_TTY_CANON);
		if (mv_tty_set(0, &raw) < 0) return 0;
		cooked = t;
		raw_on = 1;
	}
	struct mv_pollfd p = { 0, MV_POLL_IN, 0 };
	int n = 0;
	if (mv_poll(&p, 1, 0) > 0 && (p.revents & MV_POLL_IN)) {
		int32_t r = mv_read(0, buf, (uint32_t)size);
		n = r > 0 ? (int)r : 0;
	}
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
	bsys_cooked();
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
	bsys_cooked();
	fputs(prompt, stdout);
	fflush(stdout);
	if (fgets(b, n, stdin)) return 1;       /* the terminal echoes; a pipe shows nothing (the PC's test layer does) */
	if (feof(stdin)) return 0;
	clearerr(stdin);                        /* Ctrl+C: the read ended with EINTR (the terminal echoed ^C) */
	mv_signal_check(MV_SIG_BREAK);
	return -1;
}
/* Ctrl+C: the watch of os/lua/luabreak.c (shared with lua.mvx) */
void bsys_watch_start(lua_State *L, void (*arm)(lua_State *L)) { __mv_lua_break_start(L, arm); }
void bsys_watch_stop(void) { __mv_lua_break_stop(); }

static int p_panic(lua_State *L)
{
	fprintf(stderr, "basic: %s\n", lua_tostring(L, -1) ? lua_tostring(L, -1) : "?");
	return 0;
}
/* Lua's memory: libc's malloc (bins since О10.2: an own pool here was only 1-6 % faster) */
lua_State *bsys_newstate(void)
{
	lua_State *L = luaL_newstate();
	if (!L) return NULL;
	lua_atpanic(L, p_panic);
	luaL_openlibs(L);
	return L;
}
void bsys_close(lua_State *L) { bsys_cooked(); lua_close(L); }

