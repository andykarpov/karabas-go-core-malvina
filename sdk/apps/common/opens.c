/* Malvina OS, Files.mvx and Malvina Commander (apps/common, О9.2; OS-API 61 р): which programs open which files. The programs of /disk/Programs say it in
 * their MVX2 header (mvx2_opens: "txt md:open lua sh:run"); read again when the folder's .mvx files changed
 * (their names, sizes, times) or a medium did. The user's
 * choice per extension in /disk/System/Settings/open.cfg ("txt = /disk/Programs/Notepad.mvx", a line each);
 * without one the first program (by name) that says the extension. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "exec.h"
#include "dos.h"
#include "os/mvx2info.h"
#include "fileops.h"

static struct prog P[PROGS_MAX];
static int np = -1;                     /* -1: not read */
static uint32_t stamp;                  /* of the folder's .mvx files when read */

void progs_forget(void) { np = -1; }
static int by_name(const void *a, const void *b) { return strcasecmp(((const struct prog *)a)->name, ((const struct prog *)b)->name); }
/* О23.4: the card's programs too: listed there, named as in PROGS (fs reads them so, the card's first) */
static const char *const dirs[2] = { PROGS, "/sd2/malvina/Programs" };
static void scan_dir(const char *dir)
{
	int32_t d = mv_opendir(dir);
	if (d < 0) return;
	struct mv_dirent de = { .size = sizeof de };
	while (np < PROGS_MAX && mv_readdir(d, &de) == 0) {
		size_t l = strlen(de.name);
		if (l < 5 || strcasecmp(de.name + l - 4, ".mvx") || (de.mode & MV_S_IFMT) == MV_S_IFDIR) continue;
		struct prog *p = &P[np];
		if ((size_t)snprintf(p->path, sizeof p->path, PROGS "/%s", de.name) >= sizeof p->path) continue;
		int had = 0;
		for (int i = 0; i < np && !had; i++) had = !strcasecmp(P[i].path, p->path);
		if (had) continue;
		if (mvx2_opens(p->path, p->opens, sizeof p->opens) <= 0) continue;   /* opens nothing */
		if (mvx2_info(p->path, p->name, sizeof p->name, p->icon, 0) < 0) continue;
		np++;
	}
	mv_close(d);
}
static void scan(void)
{
	np = 0;
	scan_dir(dirs[0]);
	scan_dir(dirs[1]);
	qsort(P, (size_t)np, sizeof P[0], by_name);
}
static uint32_t stamp_now(void)         /* the folder's listing only: cheap */
{
	uint32_t h = 2166136261u;
	for (int k = 0; k < 2; k++) {
		int32_t d = mv_opendir(dirs[k]);
		if (d < 0) continue;
		struct mv_dirent de = { .size = sizeof de };
		while (mv_readdir(d, &de) == 0) {
			size_t l = strlen(de.name);
			if (l < 5 || strcasecmp(de.name + l - 4, ".mvx")) continue;
			for (const char *p = de.name; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
			h = (h ^ (uint32_t)de.bytes) * 16777619u;
			h = (h ^ (uint32_t)de.mtime) * 16777619u;
		}
		mv_close(d);
		h = (h ^ (uint32_t)k) * 16777619u;
	}
	return h;
}
int progs_n(void)
{
	uint32_t s = stamp_now();
	if (np < 0 || s != stamp) { scan(); stamp = s; }
	return np;
}
const struct prog *prog_at(int k) { return k >= 0 && k < np ? &P[k] : 0; }   /* as last read (progs_n, prog_default, progs_for) */
const char *prog_verb(int k, const char *ext) { return k >= 0 && k < np ? mvx2_verb(P[k].opens, ext) : 0; }

/* the user's choice for ext: its program's index, -1: none (or that program is gone / no longer says ext) */
static int cfg_get(const char *ext)
{
	char b[1024];
	int32_t fd = mv_open(OPEN_CFG, MV_O_RDONLY, 0), n = fd < 0 ? fd : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	if (n <= 0) return -1;
	b[n] = 0;
	size_t el = strlen(ext);
	for (char *l = b; l && *l; ) {
		char *nl = strchr(l, '\n');
		if (nl) *nl = 0;
		while (*l == ' ') l++;
		if (!strncasecmp(l, ext, el) && (l[el] == ' ' || l[el] == '=')) {
			char *v = strchr(l, '=');
			if (v) {
				v++;
				while (*v == ' ') v++;
				size_t vl = strlen(v);
				while (vl && (v[vl - 1] == ' ' || v[vl - 1] == '\r')) v[--vl] = 0;
				for (int k = 0; k < np; k++) if (!strcasecmp(P[k].path, v) && mvx2_verb(P[k].opens, ext)) return k;
			}
			return -1;
		}
		l = nl ? nl + 1 : 0;
	}
	return -1;
}
int prog_default(const char *ext)
{
	if (!ext || !*ext) return -1;
	progs_n();
	int k = cfg_get(ext);
	if (k >= 0) return k;
	int best = -1, br = 0;                  /* О15.1: no choice -> run > open > show, then by name (.lua: the Terminal runs it, Notepad only edits) */
	for (k = 0; k < np; k++) {
		const char *v = mvx2_verb(P[k].opens, ext);
		int r = !v ? 0 : !strcmp(v, "run") ? 3 : !strcmp(v, "open") ? 2 : 1;
		if (r > br) { br = r; best = k; }
	}
	return best;
}
int progs_for(const char *ext, int *out, int max)   /* the programs that say ext, the default first */
{
	int n = 0, d = prog_default(ext);
	if (d >= 0 && n < max) out[n++] = d;
	for (int k = 0; k < np && n < max; k++) if (k != d && mvx2_verb(P[k].opens, ext)) out[n++] = k;
	return n;
}
/* ext = path written (its old line replaced, the others kept) */
int32_t open_cfg_set(const char *ext, const char *path)
{
	static char b[1024], o[1100];
	int32_t fd = mv_open(OPEN_CFG, MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	if (n < 0) n = 0;
	b[n] = 0;
	size_t el = strlen(ext), on = 0;
	for (char *l = b; l && *l; ) {
		char *nl = strchr(l, '\n');
		if (nl) *nl = 0;
		const char *t = l;
		while (*t == ' ') t++;
		int same = !strncasecmp(t, ext, el) && (t[el] == ' ' || t[el] == '=');
		if (!same && *l && on + strlen(l) + 2 < sizeof o) { strcpy(o + on, l); on += strlen(l); o[on++] = '\n'; }
		l = nl ? nl + 1 : 0;
	}
	int w = snprintf(o + on, sizeof o - on, "%s = %s\n", ext, path);
	if (w < 0 || (size_t)w >= sizeof o - on) return MV_EINVAL;
	on += (size_t)w;
	mv_mkdir("/disk/System/Settings", 0755);
	fd = mv_open(OPEN_CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return fd;
	int32_t r = mv_write(fd, o, (uint32_t)on);
	mv_close(fd);
	return r < 0 ? r : (uint32_t)r == on ? 0 : MV_ENOSPC;
}
