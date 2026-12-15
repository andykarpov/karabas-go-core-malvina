/* О10.1 o10lang: the machine under BASIC's runtime on the PC (POSIX) */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "basic.h"

uint32_t bsys_ticks(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}
void bsys_sleep(uint32_t ms) { usleep(ms * 1000); }
int bsys_inkey(char *buf, int size) { (void)buf; (void)size; return 0; }
void bsys_term_size(int *w, int *h) { *w = 80; *h = 25; }
int bsys_shell(const char *cmd) { int r = system(cmd); return r < 0 ? -1 : WEXITSTATUS(r); }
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
int bsys_break(void) { return 0; }
