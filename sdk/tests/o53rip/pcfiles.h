/* О53: the files of ripfile.c in a folder of the PC, for riphost.c and ripview.c */
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "ripfile.h"
static struct ripf F;
static char pc_dir[400];
static FILE *pc_f[16];
static char pc_n[16][500];
static int pc_open;                     /* open now: none must be left */
static int pc_fail = -1;                /* a write that fails, counted down */
static int pf_open(void *c, const char *n, int w)
{
	(void)c;
	for (int i = 0; i < 16; i++) if (!pc_f[i]) {
		snprintf(pc_n[i], sizeof pc_n[i], "%s/%s", pc_dir, n);
		if (!(pc_f[i] = fopen(pc_n[i], w ? "wb" : "rb"))) return -1;
		pc_open++;
		return i;
	}
	return -1;
}
static int32_t pf_read(void *c, int h, uint8_t *b, uint32_t n) { (void)c; return (int32_t)fread(b, 1, n, pc_f[h]); }
static int pf_write(void *c, int h, const uint8_t *b, uint32_t n) { (void)c; if (pc_fail >= 0 && !pc_fail--) return -1; return fwrite(b, 1, n, pc_f[h]) == n ? 0 : -1; }
static int pf_close(void *c, int h, int whole) { (void)c; int r = fclose(pc_f[h]); pc_f[h] = 0; pc_open--; if (!whole) remove(pc_n[h]); return r ? -1 : 0; }
static int pf_stat(void *c, const char *n, struct ripf_stat *s)
{
	char p[500];
	struct stat st;
	(void)c;
	snprintf(p, sizeof p, "%s/%s", pc_dir, n);
	if (stat(p, &st) || !S_ISREG(st.st_mode)) return -1;
	*s = (struct ripf_stat){ (uint32_t)st.st_size, 2026, 12, 24, 0, 10, 20 };
	return 0;
}
static void pf_scan(void *c, uint32_t *files, uint32_t *bytes)
{
	DIR *d = opendir(pc_dir);
	struct ripf_stat s;
	(void)c;
	for (struct dirent *e; d && (e = readdir(d));) if (pf_stat(0, e->d_name, &s) == 0) { ++*files; *bytes += s.size; }
	if (d) closedir(d);
}
static int pf_icon(void *c, const char *s, int n, int x, int y, int hot, int *x1, int *y1) { (void)c; return ripf_icon(&F, s, n, x, y, hot, x1, y1); }
static void pc_files(const char *dir, struct rip *r)
{
	snprintf(pc_dir, sizeof pc_dir, "%s", dir);
	ripf_init(&F, r);
	F.open = pf_open; F.read = pf_read; F.write = pf_write; F.close = pf_close; F.stat = pf_stat; F.scan = pf_scan;
	r->icon = pf_icon;
}
