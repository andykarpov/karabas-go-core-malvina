/* О31 o31inst: a system fetched to the SD2 card (apps/catalog/csys.c, os/dos/sysup.c) on the PC: the card and the image as a
 * folder (argv[1]); seven ways to come to it, each cut at each of its writes. After a cut: what the starter takes is whole (the
 * system before, or the new one), then the same install again: the new one whole, nothing of older ones left in its place. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/stat.h>
#include "exec.h"
#include "dos.h"
#include "cstore.h"
#include "csys.h"

static const char *root;
static int bad, checks, writes, cut_at, fetched, copied_;
static jmp_buf cut;
static DIR *dirs[4];
static int fds[8], nfds;
static struct mv_os_info os;

static void check(const char *what, long got, long want)
{
	checks++;
	if (got != want) { printf("%s: %ld, not %ld\n", what, got, want); bad++; }
}
static const char *real(const char *p)
{
	static char b[8][1024];
	static int k;
	k = (k + 1) & 7;
	snprintf(b[k], sizeof b[k], "%s%s", root, p);
	return b[k];
}
static int32_t err(void) { return errno == ENOENT ? MV_ENOENT : errno == EEXIST ? MV_EEXIST : errno == ENOTEMPTY ? MV_ENOTEMPTY : MV_EIO; }
static void a_write(void) { if (++writes == cut_at) longjmp(cut, 1); }
static void put(const char *p, const char *text)        /* the test's own hand */
{
	char b[1024];
	snprintf(b, sizeof b, "%s", real(p));
	for (char *s = b + strlen(root) + 1; (s = strchr(s, '/')); s++) { *s = 0; mkdir(b, 0755); *s = '/'; }
	FILE *f = fopen(b, "w");
	if (!f) { perror(b); abort(); }
	fputs(text, f);
	fclose(f);
}
static const char *get(const char *p)
{
	static char b[4][2048];
	static int k;
	k = (k + 1) & 3;
	b[k][0] = 0;
	FILE *f = fopen(real(p), "r");
	if (!f) return b[k];
	b[k][fread(b[k], 1, sizeof b[k] - 1, f)] = 0;
	fclose(f);
	return b[k];
}
/* the calls of the OS */
int32_t mv_os_info(struct mv_os_info *o) { *o = os; return 0; }
int32_t mv_open(const char *p, uint32_t f, uint32_t m)
{
	(void)m;
	if ((f & MV_O_CREAT) && (access(real(p), F_OK) || (f & MV_O_TRUNC))) a_write();
	int fd = open(real(p), (f & MV_O_WRONLY ? O_WRONLY : O_RDONLY) | (f & MV_O_CREAT ? O_CREAT : 0) | (f & MV_O_TRUNC ? O_TRUNC : 0), 0644);
	if (fd < 0) return err();
	fds[nfds++ & 7] = fd;
	return fd + 100;
}
int32_t mv_read(int32_t fd, void *b, uint32_t n) { return (int32_t)read(fd - 100, b, n); }
int32_t mv_write(int32_t fd, const void *b, uint32_t n)
{
	if (writes + 1 == cut_at && n != 512 && write(fd - 100, b, n / 2) < 0) abort();        /* a sector: the old or the new */
	a_write();
	return (int32_t)write(fd - 100, b, n);
}
int32_t mv_close(int32_t fd)
{
	if (fd < 100) { closedir(dirs[fd]); dirs[fd] = 0; return 0; }
	return close(fd - 100);
}
int32_t mv_stat(const char *p, struct mv_stat *s)
{
	struct stat st;
	if (stat(real(p), &st)) return err();
	s->bytes = (uint64_t)st.st_size;
	return 0;
}
int32_t mv_unlink(const char *p) { if (access(real(p), F_OK)) return MV_ENOENT; a_write(); return unlink(real(p)) ? err() : 0; }
int32_t mv_rename(const char *a, const char *b)
{
	if (access(real(a), F_OK)) return MV_ENOENT;
	if (!access(real(b), F_OK)) { int32_t r = mv_unlink(b); if (r < 0) return r; }
	a_write();
	return rename(real(a), real(b)) ? err() : 0;
}
int32_t mv_mkdir(const char *p, uint32_t m) { (void)m; if (!access(real(p), F_OK)) return MV_EEXIST; a_write(); return mkdir(real(p), 0755) ? err() : 0; }
int32_t mv_rmdir(const char *p) { if (access(real(p), F_OK)) return MV_ENOENT; a_write(); return rmdir(real(p)) ? err() : 0; }
int32_t mv_opendir(const char *p)
{
	for (int k = 0; k < 4; k++) if (!dirs[k]) { dirs[k] = opendir(real(p)); return dirs[k] ? k : err(); }
	abort();
}
int32_t mv_readdir(int32_t d, struct mv_dirent *e)
{
	struct dirent *x;
	do x = readdir(dirs[d]); while (x && x->d_name[0] == '.');
	if (!x) return MV_ENOENT;
	snprintf(e->name, sizeof e->name, "%s", x->d_name);
	e->mode = x->d_type == DT_DIR ? MV_S_IFDIR : MV_S_IFREG;
	return 0;
}
static void leaks(void) { for (int k = 0; k < 4; k++) if (dirs[k]) { closedir(dirs[k]); dirs[k] = 0; } for (int k = 0; k < 8; k++) if (fds[k]) { close(fds[k]); fds[k] = 0; } nfds = 0; }

/* the systems 1 (the image's) to 4: which text each file has; 0: the system has not that file */
enum { NF = 6 };
static const char *const F[NF] = { "kernel.mvx", "start.mvx", "System/Bin/cat.mvx", "System/Power.mvx", "Programs/Terminal.mvx", "System/Bin/new.mvx" };
static const char HAS[5][NF] = { { 0 }, { 1, 9, 1, 1, 1, 0 }, { 2, 9, 2, 1, 2, 2 }, { 3, 9, 1, 3, 2, 2 }, { 4, 9, 4, 1, 1, 4 } };
static const char *body(int f, int v) { static char b[4][64]; static int k; k = (k + 1) & 3; snprintf(b[k], sizeof b[k], "%s of %d, a text of it", F[f], v); return b[k]; }
static void desc(struct sysd *d, int v)
{
	static const char *const show[5] = { 0, "0.1", "0.2", "0.3", "0.4" };
	memset(d, 0, sizeof *d);
	d->ver = 100u + (uint32_t)v;
	d->show = show[v];
	for (int k = 0; k < NF; k++) {
		d->file[k].place = F[k];
		d->file[k].sum[0] = (uint8_t)k;
		d->file[k].sum[1] = (uint8_t)HAS[v][k];
		d->file[k].bytes = (uint32_t)strlen(body(k, HAS[v][k]));
		d->want[k] = k != 1 && HAS[v][k] != HAS[1][k];
	}
	d->n = NF;
}
static int have(const char *p, const struct cat_file *f) { return !strcmp(get(p), body(f->sum[0], f->sum[1])); }
static int save(const char *p, const char *t)
{
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) { check(p, fd, 0); return CSE_DISK; }
	mv_write(fd, t, (uint32_t)strlen(t));
	mv_close(fd);
	return 0;
}
static int copy(const char *a, const char *b, const struct cat_file *f) { if (!f->sum[0]) check("the kernel: not looked for on the card", 0, 1); if (!have(a, f)) return 0; copied_++; return !save(b, body(f->sum[0], f->sum[1])); }
static int fetch(const char *p, const struct cat_file *f) { fetched++; return save(p, body(f->sum[0], f->sum[1])); }
static int room_is;
static int room(uint32_t need) { return room_is && need > (uint32_t)room_is ? CSE_FULL : 0; }
static int halt_at, halts;
static int halt(void) { return ++halts == halt_at; }
static void done(const struct cat_file *f) { (void)f; }
static const struct sys_io io = { have, copy, fetch, room, halt, done };

static void image(int starter)
{
	for (int k = 2; k < NF; k++) if (HAS[1][k]) { char p[100]; snprintf(p, sizeof p, "/disk/%s", F[k]); put(p, body(k, 1)); }
	put(starter ? "/disk/Malvina.mvx" : "/disk/AUTORUN.MVX", body(0, 1));
	if (starter) { put("/disk/AUTORUN.MVX", body(1, 9)); put("/disk/System/version.txt", "ver 101\nshow 0.1\n"); }
}
static void slot(int k, int v)          /* the system v whole at the place k */
{
	char p[120], t[80];
	for (int f = 0; f < NF; f++) if (f != 1 && HAS[v][f] != HAS[1][f]) { snprintf(p, sizeof p, "/sd2/malvina/System/%c/%s", 'A' + k - 1, F[f]); put(p, body(f, HAS[v][f])); }
	snprintf(p, sizeof p, "/sd2/malvina/System/%c/version.txt", 'A' + k - 1);
	snprintf(t, sizeof t, "ver %d\nshow 0.%d\nbase 101\n", 100 + v, v);
	put(p, t);
}
static void state(int s, int phase, int prev) { struct sysstate x; memset(&x, 0, sizeof x); x.slot = (uint8_t)s; x.phase = (uint8_t)phase; x.prev = (uint8_t)prev; if (sys_state_put(&x) < 0) abort(); }
static int whole(int k, int strict)     /* which system is at k (0 the image); -1: a half one */
{
	char p[120];
	for (int v = 1; v < 5; v++) {
		int ok = 1;
		if (!k != (v == 1)) continue;
		for (int f = 0; f < NF && ok; f++) {
			const char *got = "";
			if (f == 1) continue;
			if (k) { snprintf(p, sizeof p, "/sd2/malvina/System/%c/%s", 'A' + k - 1, F[f]); got = get(p); if (strict && *got && HAS[v][f] == HAS[1][f]) ok = 0; }
			if (!*got && f) { snprintf(p, sizeof p, "/disk/%s", F[f]); got = get(p); }
			else if (!*got && !k) got = *get("/disk/Malvina.mvx") ? get("/disk/Malvina.mvx") : get("/disk/AUTORUN.MVX");
			ok &= !strcmp(got, HAS[v][f] ? body(f, HAS[v][f]) : "");
		}
		if (ok) return v;
	}
	return -1;
}
static int boots(int try_)              /* what comes at the next start, as os/start/start.c does it; try_: the first start of a new one */
{
	const char *b = get("/disk/AUTORUN.MVX");
	struct sysstate s;
	struct sys_ver v, i;
	if (strcmp(b, body(1, 9))) return whole(0, 1);                          /* no starter (yet) */
	if (!*get("/disk/Malvina.mvx")) return -1;
	if (sys_state(&s) < 0) return whole(0, 1);
	int k = s.phase == SYS_BAD || s.phase == SYS_TRY || (s.phase == SYS_NEW && !try_) ? s.prev : s.slot;
	if (!k || sys_version(0, &i) < 0 || sys_version(k, &v) < 0 || v.ver <= i.ver || v.base != i.ver) return whole(0, 1);
	return whole(k, 1);
}
static void prepare(int way)
{
	char c[1100];
	snprintf(c, sizeof c, "rm -rf -- '%s/disk' '%s/sd2'", root, root);
	if (system(c) || mkdir(real("/sd2"), 0755)) abort();
	os = (struct mv_os_info){ .version = 1, .release = 101 };
	image(way != 0);
	cut_at = 0;
	switch (way) {
	case 2: slot(1, 2); state(1, SYS_GOOD, 0); os.system = 1; break;
	case 3: slot(1, 2); slot(2, 3); state(2, SYS_GOOD, 1); os.system = 2; break;
	case 4: slot(1, 2); state(1, SYS_NEW, 0); break;
	case 5: slot(1, 2); state(1, SYS_BAD, 0); break;
	case 6: slot(1, 2); slot(2, 3); state(2, SYS_NEW, 1); os.system = 1; break;
	case 7: slot(1, 2); state(1, SYS_GOOD, 0); break;       /* safe mode: the image runs, the card's is good */
	}
}
int main(int argc, char **argv)
{
	static struct sysd d;
	static const struct { const char *name; int was, to, at, stays; } W[] = {
		{ "an old image", 1, 2, 1, 0 }, { "the first one", 1, 2, 1, 0 }, { "over one on the card", 2, 3, 2, 1 }, { "the third", 3, 4, 1, 2 },
		{ "over one not started yet", 1, 3, 1, 0 }, { "over one that fell", 1, 3, 1, 0 }, { "a newer one before the restart", 2, 4, 2, 1 }, { "from safe mode", 2, 3, 2, 1 } };
	struct sys_now n;
	struct sysstate s;
	static int cuts;
	char what[120];
	if (argc != 2) return 2;
	root = argv[1];
	for (volatile int w = 0; w < 8; w++) {
		desc(&d, W[w].to);
		for (volatile int at = 0;; at++) {
			prepare(w);
			writes = fetched = copied_ = halts = 0;
			if (!at) check(W[w].name, boots(0), W[w].was);
			csys_now(&n);
			if (!at) check("the image's version", n.img.ver * 10 + (n.img.show[2] - '0'), 1011);
			if (!at) check("what fell", n.fell, w == 5 ? 102 : 0);
			writes = 0;
			cut_at = at;
			if (!setjmp(cut)) {
				int r = csys_install(&d, &n, &io);
				int past = !cut_at || writes < cut_at;
				cut_at = 0;
				check(W[w].name, r, 0);
				check("the new one, first start", boots(1), W[w].to);
				check("the new one not coming up: the one before", boots(0), W[w].was);
				check("the state", sys_state(&s) == 0 && s.slot == W[w].at && s.phase == SYS_NEW && s.prev == W[w].stays, 1);
				if (!at) check("fetched, copied", fetched * 10 + copied_, (int[]){ 50, 40, 22, 30, 20, 20, 30, 22 }[w]);
				csys_now(&n);
				check("the next start's", n.next * 1000 + (int)n.card.ver, W[w].at * 1000 + 100 + W[w].to);
				if (at && past) break;
				continue;
			}
			cuts++;
			leaks();
			snprintf(what, sizeof what, "%s, cut at write %d", W[w].name, at);
			int b = boots(1);
			check(what, b == W[w].was || b == W[w].to || (w == 4 && b == 2) || (w == 6 && b == 3), 1);
			cut_at = 0;
			for (int k = 1; k < 3; k++) { struct sys_ver v; if (sys_version(k, &v) == 0) check("a place with a version is whole", whole(k, 1), (long)v.ver - 100); }
			if (sys_state(&s) == 0 && s.prev) { struct sys_ver v; check("the one to fall back to is there", sys_version(s.prev, &v), 0); }
			csys_now(&n);
			check("again", csys_install(&d, &n, &io), 0);
			strcat(what, ", again");
			check(what, boots(1), W[w].to);
		}
	}
	/* not wanted any more, no room */
	desc(&d, 3);
	prepare(2);
	csys_now(&n);
	halts = 0; halt_at = 9;
	check("stopped", csys_install(&d, &n, &io), CSE_STOP);
	halt_at = 0;
	csys_drop(&n);
	check("the place given back", access(real("/sd2/malvina/System/B"), F_OK) != 0 && boots(0) == 2, 1);
	room_is = 10;
	check("no room", csys_install(&d, &n, &io), CSE_FULL);
	check("no room: the one before", boots(0), 2);
	room_is = 0;
	prepare(2);
	put("/disk/System/version.txt", "ver 100\nshow 0.0\n");
	csys_now(&n);
	check("another image: the card's is not its", n.next * 1000 + (int)n.card.ver, 0);
	/* taken away */
	prepare(3); check("taken away", sys_take(2) == 0 && boots(0) == 2 && sys_take(2) == 0 && boots(0) == 1, 1);
	check("its files stay while it runs", access(real("/sd2/malvina/System/B/kernel.mvx"), F_OK) == 0 && access(real("/sd2/malvina/System/A"), F_OK) != 0, 1);
	check("cleaned at the next start", sys_clean(0) == 0 && access(real("/sd2/malvina/System/B"), F_OK) != 0, 1);
	prepare(3);
	if (unlink(real("/sd2/malvina/System/A/version.txt"))) abort();
	state(2, SYS_GOOD, 0);
	check("a cut fetch is not cleaned", sys_clean(2) == 0 && access(real("/sd2/malvina/System/A/kernel.mvx"), F_OK) == 0, 1);
	printf("O31INST END %d WRONG, %d checks, %d cuts\n", bad, checks, cuts);
	return bad != 0;
}
