/* Malvina OS (О31): the system on the SD2 card (sysup.h). */
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "sysup.h"

#define STATE_F "/sd2" SYS_STATE

int32_t sys_state(struct sysstate *s)
{
	int32_t fd = mv_open(STATE_F, MV_O_RDONLY, 0);
	if (fd < 0) return fd;
	int32_t n = mv_read(fd, s, sizeof *s);
	mv_close(fd);
	return n < 0 ? n : n == (int32_t)sizeof *s && sys_ok(s) ? 0 : MV_EINVAL;
}
int32_t sys_state_put(struct sysstate *s)
{
	struct mv_stat st = { .size = sizeof st };
	int there = mv_stat(STATE_F, &st) == 0 && st.bytes == sizeof *s;        /* its sector is known to the starter: written over, never moved */
	const char *f = there ? STATE_F : STATE_F ".new";
	s->magic = SYS_MAGIC;
	s->sum = sys_sum(s);
	if (!there) { mv_mkdir("/sd2/malvina", 0755); mv_mkdir(SYS_CARD, 0755); }
	int32_t fd = mv_open(f, there ? MV_O_WRONLY : MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return fd;
	int32_t n = mv_write(fd, s, sizeof *s), r = mv_close(fd);
	if (n != (int32_t)sizeof *s) return n < 0 ? n : MV_ENOSPC;
	if (r < 0 || there) return r;
	return mv_rename(f, STATE_F);
}
static void name_of(char *o, int k) { strcpy(o, SYS_CARD "/A"); o[sizeof SYS_CARD] = (char)('A' + k - 1); }
static const char *line(const char *b, const char *key)
{
	size_t n = strlen(key);
	for (; b; b = strchr(b, '\n') ? strchr(b, '\n') + 1 : 0) if (!strncmp(b, key, n)) return b + n;
	return 0;
}
static uint32_t num(const char *p)
{
	uint32_t v = 0;
	while (p && *p >= '0' && *p <= '9') v = v * 10 + (uint32_t)(*p++ - '0');
	return v;
}
int32_t sys_version(int k, struct sys_ver *v)
{
	char p[sizeof SYS_CARD + 24], b[256];
	memset(v, 0, sizeof *v);
	if (k) { name_of(p, k); strcat(p, "/version.txt"); }
	else strcpy(p, "/disk/System/version.txt");
	int32_t fd = mv_open(p, MV_O_RDONLY, 0);
	if (fd < 0) return fd;
	int32_t n = mv_read(fd, b, sizeof b - 1);
	mv_close(fd);
	if (n < 0) return n;
	b[n] = 0;
	v->ver = num(line(b, "ver "));
	v->base = num(line(b, "base "));
	const char *s = line(b, "show ");
	for (int i = 0; s && i < 11 && (uint8_t)s[i] > ' '; i++) v->show[i] = s[i];
	return v->ver ? 0 : MV_EINVAL;
}
static int32_t tree(char *p, uint32_t max, int deep)    /* p with all in it; p is as it was after */
{
	size_t n = strlen(p);
	for (;;) {                              /* opened anew after each: a deletion changes it */
		struct mv_dirent de;
		int32_t d = mv_opendir(p), r;
		if (d < 0) return d == MV_ENOENT ? 0 : d;
		de.size = sizeof de;
		r = mv_readdir(d, &de);
		mv_close(d);
		if (r < 0) break;
		if (n + strlen(de.name) + 2 > max) return MV_EINVAL;
		p[n] = '/';
		strcpy(p + n + 1, de.name);
		r = (de.mode & MV_S_IFMT) != MV_S_IFDIR ? mv_unlink(p) : deep ? tree(p, max, deep - 1) : MV_EINVAL;
		p[n] = 0;
		if (r < 0) return r;
	}
	return mv_rmdir(p);
}
int32_t sys_drop(int k)
{
	char p[200];
	if (k < SYS_A || k > SYS_B) return MV_EINVAL;
	name_of(p, k);
	return tree(p, sizeof p, 6);
}
int32_t sys_take(int now)
{
	struct sysstate s;
	int32_t r = sys_state(&s);
	if (r < 0) return r;
	int k = s.slot;
	if (s.prev) {                           /* it came up once: it was running when this one was fetched */
		s.slot = s.prev; s.phase = SYS_GOOD; s.prev = SYS_IMAGE; s.told = 0;
		r = sys_state_put(&s);
	} else r = mv_unlink(STATE_F);
	return r < 0 || k == now ? r : sys_drop(k);     /* after the state: a cut here leaves files that nothing starts (sys_clean) */
}
static int whole(int k) { struct sys_ver v; return sys_version(k, &v) == 0; }  /* a fetch that was cut has no version.txt: it goes on later */
int32_t sys_clean(int now)
{
	struct sysstate s;
	int32_t r = sys_state(&s), e = 0;
	if (r < 0 && r != MV_ENOENT && r != MV_EINVAL) return r;
	for (int k = SYS_A; k <= SYS_B; k++)
		if (k != now && (r < 0 || (k != s.slot && k != s.prev)) && whole(k)) { int32_t x = sys_drop(k); if (x < 0) e = x; }
	return e;
}
int32_t sys_up(int now)
{
	struct sysstate s;
	int32_t r = now ? sys_state(&s) : MV_ENOENT;
	if (r < 0) return r;
	if (s.slot != now || s.phase != SYS_TRY) return 0;
	s.phase = SYS_GOOD;
	s.told = 0;
	return sys_state_put(&s);
}
int32_t sys_fell(void)
{
	struct sysstate s;
	return sys_state(&s) == 0 && s.phase == SYS_BAD && !s.told ? s.slot : 0;
}
