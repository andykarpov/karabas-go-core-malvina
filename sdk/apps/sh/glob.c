/* Malvina OS sh (О5.5): names of files by a pattern, one directory level per part of it (opendir / readdir /
 * fnmatch: POSIX, so the same file runs on the PC in tests/o5sh). A part without * ? [ is taken as it is
 * (its \ removed) and checked at the end; names starting with '.' only by a pattern starting with '.'. */
#include <dirent.h>
#include <fnmatch.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "sh.h"

#define PATHMAX 256
#define PARTS 32

struct g {
	char *part[PARTS];
	int nparts;
	struct sh_arena *ar;
	char **out;
	int n, max;
};

static int wild(const char *s)
{
	for (; *s; s++) {
		if (*s == '\\' && s[1]) { s++; continue; }
		if (*s == '*' || *s == '?' || *s == '[') return 1;
	}
	return 0;
}

static void walk(struct g *G, char *path, size_t len, int k, int check)
{
	if (G->n >= G->max) return;
	if (k == G->nparts) {
		struct stat st;
		if (check && stat(path, &st) != 0) return;
		G->out[G->n++] = sh_strndup(G->ar, path, len);
		return;
	}
	const char *p = G->part[k];
	size_t at = len;
	if (len && path[len - 1] != '/') { if (len + 1 >= PATHMAX) return; path[at++] = '/'; }
	if (!wild(p)) {
		size_t m = at;
		for (; *p; p++) {
			if (*p == '\\' && p[1]) p++;
			if (m + 1 >= PATHMAX) return;
			path[m++] = *p;
		}
		path[m] = 0;
		walk(G, path, m, k + 1, 1);
		return;
	}
	path[len] = 0;
	DIR *d = opendir(len ? path : ".");
	if (at > len) path[len] = '/';
	if (!d) return;
	struct dirent *e;
	while ((e = readdir(d)) && G->n < G->max) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		if (fnmatch(p, e->d_name, FNM_PERIOD)) continue;
		size_t m = strlen(e->d_name);
		if (at + m >= PATHMAX) continue;
		memcpy(path + at, e->d_name, m + 1);
		walk(G, path, at + m, k + 1, 0);
	}
	closedir(d);
}

static int cmp(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

int sh_glob(const char *pattern, struct sh_arena *ar, char **out, int max)
{
	struct g G;
	char path[PATHMAX];
	size_t len = 0;
	memset(&G, 0, sizeof G);
	G.ar = ar;
	G.out = out;
	G.max = max;
	const char *s = pattern;
	if (*s == '/') { path[len++] = '/'; while (*s == '/') s++; }
	while (*s) {
		const char *e = strchr(s, '/');
		size_t n = e ? (size_t)(e - s) : strlen(s);
		if (G.nparts == PARTS) return 0;
		if (!(G.part[G.nparts++] = sh_strndup(ar, s, n))) return 0;
		s += n;
		while (*s == '/') s++;
	}
	if (G.nparts && pattern[strlen(pattern) - 1] == '/' && G.nparts < PARTS) G.part[G.nparts++] = (char *)"";   /* a pattern ending in a slash: directories only */
	path[len] = 0;
	if (!G.nparts) return 0;
	walk(&G, path, len, 0, 0);
	qsort(out, (size_t)G.n, sizeof *out, cmp);
	return G.n;
}
