/* Malvina OS (О31): the system fetched to the SD2 card (csys.h). */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "exec.h"
#include "dos.h"
#include "cstore.h"
#include "csys.h"

#define BOOT "/disk/AUTORUN.MVX"        /* what the boot ROM starts: the starter, in an old image the system itself */
#define KERNEL "/disk/Malvina.mvx"
#define BOOT_NEW "/disk/AUTORUN.NEW"
#define IMG_VER "/disk/System/version.txt"

static int there(const char *p) { struct mv_stat st = { .size = sizeof st }; return mv_stat(p, &st) == 0; }
static int usable(const struct sys_now *n, const struct sys_ver *v) { return v->ver > n->img.ver && v->base == n->img.ver; }
void csys_now(struct sys_now *n)
{
	struct mv_os_info oi = { .size = sizeof oi };
	struct sysstate s;
	struct sys_ver v;
	memset(n, 0, sizeof *n);
	mv_os_info(&oi);
	n->run = (int)oi.system;
	if (sys_version(SYS_IMAGE, &n->img) < 0 && !n->run) {     /* an image without the starter: the system itself knows */
		n->img.ver = oi.release;
		snprintf(n->img.show, sizeof n->img.show, oi.patch ? "%d.%d.%d" : "%d.%d", oi.version >> 8, oi.version & 255, (int)oi.patch);
	}
	n->back = n->img;
	if (sys_state(&s) < 0) return;
	if (s.phase != SYS_BAD && s.prev && sys_version(s.prev, &v) == 0 && usable(n, &v)) n->back = v;
	if (s.phase == SYS_BAD && sys_version(s.slot, &v) == 0) { n->fell = v.ver; strcpy(n->fell_show, v.show); }
	int k = s.phase == SYS_BAD ? s.prev : s.slot;
	if (k && sys_version(k, &v) == 0 && usable(n, &v)) { n->next = k; n->card = v; }
}
static int put(const char *p, const char *t)    /* beside, then renamed */
{
	char q[120];
	uint32_t n = (uint32_t)strlen(t);
	snprintf(q, sizeof q, "%s.part", p);
	int32_t fd = mv_open(q, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return CSE_DISK;
	int ok = mv_write(fd, t, n) == (int32_t)n;
	ok &= mv_close(fd) >= 0;
	return ok && mv_rename(q, p) >= 0 ? 0 : CSE_DISK;
}
static int version_put(const char *p, uint32_t ver, const char *show, uint32_t base)
{
	char t[100], b[40] = "";
	if (base) snprintf(b, sizeof b, "base %lu\n", (unsigned long)base);
	snprintf(t, sizeof t, "ver %lu\nshow %s\n%s", (unsigned long)ver, show, b);
	return put(p, t);
}
static void place(char *o, size_t n, int k, const char *f) { snprintf(o, n, SYS_CARD "/%c/%s", 'A' + k - 1, f); }
static void dirs_of(char *p) { for (char *s = p + sizeof SYS_CARD; (s = strchr(s, '/')); s++) { *s = 0; mv_mkdir(p, 0755); *s = '/'; } }
static int is_new(const struct sysd *d, const char *f)
{
	for (int k = 0; k < d->n; k++) if (d->want[k] && !strcasecmp(d->file[k].place, f)) return 1;
	return 0;
}
static int others(const struct sysd *d, char *p, size_t root, int deep)      /* the files of an older version there: they would be read over the image's */
{
	size_t n = strlen(p);
	for (int at = 0;; at++) {               /* opened anew for each: a deletion changes it */
		struct mv_dirent de = { .size = sizeof de };
		int32_t h = mv_opendir(p), r = 0;
		if (h < 0) return h == MV_ENOENT ? 0 : CSE_DISK;
		for (int k = 0; k <= at && r == 0; k++) { de.size = sizeof de; r = mv_readdir(h, &de); }
		mv_close(h);
		if (r < 0) return 0;
		if (n + strlen(de.name) + 2 > 200) return CSE_DISK;
		p[n] = '/';
		strcpy(p + n + 1, de.name);
		int e = 0, dir = (de.mode & MV_S_IFMT) == MV_S_IFDIR;
		if (dir) e = deep ? others(d, p, root, deep - 1) : CSE_DISK;
		else if (!is_new(d, p + root)) { e = mv_unlink(p) < 0 ? CSE_DISK : 0; at--; }
		p[n] = 0;
		if (e) return e;
	}
}
static int target(const struct sys_now *n, struct sysstate *s, int *ok, int *keep)     /* the place to write to; keep: the system that stays */
{
	*ok = sys_state(s) == 0;
	*keep = n->run ? n->run : *ok && s->phase == SYS_GOOD && n->next == s->slot ? s->slot : *ok && s->phase == SYS_BAD ? n->next : SYS_IMAGE;
	return *keep == SYS_A ? SYS_B : SYS_A;
}
static int starter(const struct sysd *d, const struct sys_now *n, const struct sys_io *io)     /* an old image: the starter before its system */
{
	int a = there(BOOT), m = there(KERNEL);
	const struct cat_file *f = &d->file[SYSD_START];
	if (a && m) return 0;
	if (!a && !m) return CSE_DISK;
	int r = io->have(BOOT_NEW, f) ? 0 : io->fetch(BOOT_NEW, f);
	if (!r && !there(IMG_VER)) r = version_put(IMG_VER, n->img.ver, n->img.show, 0);
	if (r) return r;
	if (a && mv_rename(BOOT, KERNEL) < 0) return CSE_DISK;          /* cut here: the boot ROM shows the image's .mvx: Malvina.mvx starts */
	return mv_rename(BOOT_NEW, BOOT) < 0 ? CSE_DISK : 0;
}
int csys_install(const struct sysd *d, const struct sys_now *n, const struct sys_io *io)
{
	char p[200], q[200];
	struct sysstate s;
	int ok, keep, t = target(n, &s, &ok, &keep), r;
	uint32_t need = 0;
	/* nothing may start or fall back to the place that is being written */
	if (ok && s.slot == t && s.phase != SYS_BAD) {
		if (!keep) r = (int)mv_unlink("/sd2" SYS_STATE);
		else { s.slot = (uint8_t)keep; s.phase = SYS_GOOD; s.prev = SYS_IMAGE; s.told = 0; r = (int)sys_state_put(&s); }
		if (r < 0) return CSE_DISK;
	} else if (ok && s.prev == t) { s.prev = SYS_IMAGE; if (sys_state_put(&s) < 0) return CSE_DISK; }
	mv_mkdir("/sd2/malvina", 0755);
	mv_mkdir(SYS_CARD, 0755);
	place(p, sizeof p, t, "");
	p[strlen(p) - 1] = 0;
	mv_mkdir(p, 0755);
	place(q, sizeof q, t, "version.txt");
	if (there(q) && mv_unlink(q) < 0) return CSE_DISK;              /* first: no system there from now on */
	if ((r = others(d, p, strlen(p) + 1, 6))) return r;
	for (int k = 0; k < d->n; k++) {
		if (io->halt()) return CSE_STOP;
		place(p, sizeof p, t, d->file[k].place);
		if (d->want[k] && !io->have(p, &d->file[k])) need += d->file[k].bytes;
	}
	if ((r = io->room(need))) return r;
	for (int k = 0; k < d->n; k++) {
		const struct cat_file *f = &d->file[k];
		if (!d->want[k]) continue;
		if (io->halt()) return CSE_STOP;
		place(p, sizeof p, t, f->place);
		if (io->have(p, f)) { io->done(f); continue; }
		dirs_of(p);
		place(q, sizeof q, keep ? keep : t, f->place);
		if (keep && k != SYSD_KERNEL && io->copy(q, p, f)) continue;     /* the kernel has the build in it: always another one, and half a minute to find that out */
		if ((r = io->fetch(p, f))) return r;
	}
	if (io->halt()) return CSE_STOP;
	if ((r = starter(d, n, io))) return r;
	place(p, sizeof p, t, "version.txt");
	if ((r = version_put(p, d->ver, d->show, n->img.ver))) return r;
	memset(&s, 0, sizeof s);
	s.slot = (uint8_t)t;
	s.phase = SYS_NEW;
	s.prev = (uint8_t)keep;
	return sys_state_put(&s) < 0 ? CSE_DISK : 0;
}
void csys_drop(const struct sys_now *n)
{
	struct sysstate s;
	int ok, keep, t = target(n, &s, &ok, &keep);
	mv_unlink(BOOT_NEW);
	if (!ok || s.slot != t || s.phase == SYS_BAD) sys_drop(t);
}
