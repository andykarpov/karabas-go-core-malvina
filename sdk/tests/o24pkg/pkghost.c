/* О24 o24pkg: os/dos/pkg.c on the PC, the card and the image as a folder (argv[1]): the texts, installs, updates,
 * removals, an open program, what the start takes away; every sequence cut at each of its writes to the disk (a rename
 * over a file is two: the old one goes first), then the start: the package whole, old or new, nothing left over. */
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
#include "pkg.h"

static const char *root;
static int bad, checks;
static int writes, cut_at;              /* cut_at > 0: the power goes at that write */
static jmp_buf cut;
static const char *held;                /* an open file: MV_EBUSY */
static int nocard;
static DIR *dirs[4];
static void *mem[64];

static void check(const char *what, long got, long want)
{
	checks++;
	if (got != want) { printf("%s: %ld, not %ld\n", what, got, want); bad++; }
}
static const char *real(const char *p)
{
	static char b[4][1024];
	static int k;
	k = (k + 1) & 3;
	snprintf(b[k], sizeof b[k], "%s%s", root, p);
	return b[k];
}
static int32_t err(void)
{
	switch (errno) {
	case ENOENT: return MV_ENOENT;
	case EEXIST: return MV_EEXIST;
	case ENOTEMPTY: return MV_ENOTEMPTY;
	default: return MV_EIO;
	}
}
static void a_write(void) { if (++writes == cut_at) longjmp(cut, 1); }
static int off(const char *p) { return nocard && !strncmp(p, "/sd2", 4); }

void *mv_alloc(uint32_t n, uint32_t f)
{
	(void)f;
	for (int k = 0; k < 64; k++) if (!mem[k]) return mem[k] = malloc(n);
	abort();
}
void mv_free(void *p) { for (int k = 0; k < 64; k++) if (p && mem[k] == p) { free(p); mem[k] = 0; return; } if (p) abort(); }
static int leaks(int clear)
{
	int n = 0;
	for (int k = 0; k < 64; k++) if (mem[k]) { n++; if (clear) { free(mem[k]); mem[k] = 0; } }
	for (int k = 0; k < 4; k++) if (dirs[k]) { n++; if (clear) { closedir(dirs[k]); dirs[k] = 0; } }
	return n;
}
int32_t mv_open(const char *p, uint32_t f, uint32_t m)
{
	(void)f; (void)m;
	if (off(p)) return MV_ENOMEDIUM;
	int fd = open(real(p), O_RDONLY);
	return fd < 0 ? err() : fd + 100;
}
int32_t mv_read(int32_t fd, void *b, uint32_t n) { return (int32_t)read(fd - 100, b, n); }
int32_t mv_close(int32_t fd)
{
	if (fd < 100) { closedir(dirs[fd]); dirs[fd] = 0; return 0; }
	return close(fd - 100);
}
int32_t mv_stat(const char *p, struct mv_stat *s) { struct stat st; (void)s; return off(p) ? MV_ENOMEDIUM : stat(real(p), &st) ? err() : 0; }
int32_t mv_unlink(const char *p)
{
	if (off(p)) return MV_ENOMEDIUM;
	if (held && !strcmp(p, held) && !access(real(p), F_OK)) return MV_EBUSY;
	if (access(real(p), F_OK)) return MV_ENOENT;
	a_write();
	return unlink(real(p)) ? err() : 0;
}
int32_t mv_rename(const char *a, const char *b)
{
	if (off(a)) return MV_ENOMEDIUM;
	if (access(real(a), F_OK)) return MV_ENOENT;
	if (!access(real(b), F_OK)) { int32_t r = mv_unlink(b); if (r < 0) return r; }
	a_write();
	return rename(real(a), real(b)) ? err() : 0;
}
int32_t mv_mkdir(const char *p, uint32_t m)
{
	(void)m;
	if (!access(real(p), F_OK)) return MV_EEXIST;
	a_write();
	return mkdir(real(p), 0755) ? err() : 0;
}
int32_t mv_rmdir(const char *p)
{
	if (access(real(p), F_OK)) return MV_ENOENT;
	a_write();
	return rmdir(real(p)) ? err() : 0;
}
int32_t mv_opendir(const char *p)
{
	if (off(p)) return MV_ENOMEDIUM;
	for (int k = 0; k < 4; k++) if (!dirs[k]) { dirs[k] = opendir(real(p)); return dirs[k] ? k : err(); }
	abort();
}
int32_t mv_readdir(int32_t d, struct mv_dirent *e)
{
	struct dirent *x;
	do x = readdir(dirs[d]); while (x && x->d_name[0] == '.');
	if (!x) return MV_ENOENT;
	snprintf(e->name, sizeof e->name, "%s", x->d_name);
	return 0;
}

/* the disk */
static void put(const char *p, const char *text)
{
	char b[1024];
	snprintf(b, sizeof b, "%s", real(p));
	for (char *s = b + strlen(root) + 1; (s = strchr(s, '/')); s++) { *s = 0; mkdir(b, 0755); *s = '/'; }
	FILE *f = fopen(b, "w");
	if (!f) abort();
	fputs(text, f);
	fclose(f);
}
static const char *get(const char *p)   /* "" none */
{
	static char b[8192];
	FILE *f = fopen(real(p), "r");
	if (!f) return "";
	b[fread(b, 1, sizeof b - 1, f)] = 0;
	fclose(f);
	return b;
}
static int files_in(const char *p)      /* all the names under p */
{
	DIR *d = opendir(real(p));
	struct dirent *e;
	int n = 0;
	char q[700];
	if (!d) return 0;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.') continue;
		snprintf(q, sizeof q, "%s/%s", p, e->d_name);
		n++;
		if (e->d_type == DT_DIR) n += files_in(q);
	}
	closedir(d);
	return n;
}
static void wipe(void)
{
	char c[1100];
	snprintf(c, sizeof c, "rm -rf -- '%s/disk' '%s/sd2'", root, root);
	if (system(c)) abort();
	put("/disk/System/packages.txt", "paint 5 1.4\nworkshop 10 1.0\ndoom2 4 1.0\nships 3\n");
	if (mkdir(real("/sd2"), 0755) || mkdir(real("/sd2/malvina"), 0755) || mkdir(real(PKG_DIR), 0755)) abort();
}
/* a version of "workshop": 1 = three files, 2 = one gone, one added in a new folder */
static const char *const TEXT[3] = { 0,
	"ver 11\nos 0.6\nfile Programs/Workshop.mvx\nfile Programs/Workshop.dat\nfile System/Locale/ru/workshop.cat\n",
	"ver 12\nos 0.6\nfile Programs/Workshop.mvx\nfile System/Games/new/a.dat\nfile System/Locale/ru/workshop.cat\n" };
static void stage(int v)
{
	char p[200], t[16];
	for (int k = 0; k < 3; k++) {
		snprintf(p, sizeof p, PKG_DIR "/workshop.new/%d", k);
		snprintf(t, sizeof t, "v%d f%d", v, k);
		put(p, t);
	}
	put(PKG_DIR "/workshop.do", TEXT[v]);
}
static int whole(void)                  /* 0 no trace, 1 / 2 that version whole and nothing else, -1 anything else */
{
	const char *t = get(PKG_DIR "/workshop.pkg");
	int v = !*t ? 0 : !strcmp(t, TEXT[1]) ? 1 : !strcmp(t, TEXT[2]) ? 2 : -1;
	if (v < 0 || files_in(PKG_DIR) != (v > 0)) return -1;
	const char *const f[4] = { "/sd2/malvina/Programs/Workshop.mvx", "/sd2/malvina/Programs/Workshop.dat", "/sd2/malvina/System/Games/new/a.dat", "/sd2/malvina/System/Locale/ru/workshop.cat" };
	static const int has[3][4] = { { -1, -1, -1, -1 }, { 0, 1, -1, 2 }, { 0, -1, 1, 2 } };
	for (int k = 0; k < 4; k++) {
		char t2[16] = "";
		if (has[v][k] >= 0) snprintf(t2, sizeof t2, "v%d f%d", v, has[v][k]);
		if (strcmp(get(f[k]), t2)) return -1;
	}
	return v;
}
static int32_t run(int what) { return what == 0 ? pkg_commit("workshop") : what == 1 ? pkg_remove("workshop") : pkg_start(0x0006); }
static void prepare(int from, int what)
{
	wipe();
	cut_at = 0;
	if (from) { stage(from); if (pkg_commit("workshop")) abort(); }
	if (what == 0) stage(from ? 2 : 1);
	if (what == 2) put("/disk/System/packages.txt", "workshop 12\n");
}

static void texts(void)
{
	static const struct { const char *t; int ok; } T[] = {
		{ "ver 1\nos 0.6\nfile Programs/a.mvx\n", 1 }, { "ver 1\nos 0.6\nfile Programs/a.mvx", 0 }, { "ver 1\nos 0.6\nfile Programs/a.mvx\nfile Programs/b", 0 }, { "ver 0\nos 0.6\nfile Programs/a.mvx\n", 0 },
		{ "ver 1x\nos 0.6\nfile Programs/a.mvx\n", 0 }, { "ver 1000000\nos 0.6\nfile Programs/a.mvx\n", 0 }, { "ver 1\nfile Programs/a.mvx\n", 0 },
		{ "ver 1\nos 0.256\nfile Programs/a.mvx\n", 0 }, { "ver 1\nos 0\nfile Programs/a.mvx\n", 0 }, { "ver 1\nos 0.6\n", 0 }, { "", 0 },
		{ "ver 1\nos 0.6\nfile Programs/a.mvx\nrun x\n", 0 }, { "ver 1\nshow 12345678901\nos 0.6\nfile Programs/a.mvx\n", 1 }, { "ver 1\nshow 123456789012\nos 0.6\nfile Programs/a.mvx\n", 0 },
		{ "ver 1\nos 0.6\nfile Programs/../a.mvx\n", 0 }, { "ver 1\nos 0.6\nfile System/Settings/net.cfg\n", 0 }, { "ver 1\nos 0.6\nfile /Programs/a.mvx\n", 0 },
		{ "ver 1\nos 0.6\nfile Programs/\n", 0 }, { "ver 1\nos 0.6\nfile Programs/a/\n", 0 }, { "ver 1\nos 0.6\nfile Programs//a\n", 0 }, { "ver 1\nos 0.6\nfile Programs/.a\n", 0 },
		{ "ver 1\nos 0.6\nfile Programs/a\\b\n", 0 }, { "ver 1\nos 0.6\nfile Programs/a\tb\n", 0 }, { "ver 1\nos 0.6\nfile System/Bin/ls.mvx\n", 1 },
		{ "ver 1\nos 0.6\nfile System/Games/Игра/б.dat\n", 1 } };
	struct pkg p;
	for (unsigned k = 0; k < sizeof T / sizeof T[0]; k++) check(T[k].t, pkg_parse(T[k].t, &p), T[k].ok);
	char big[PKG_TEXT * 2] = "ver 7\nos 1.2\n", line[128];
	for (int k = 0; k < PKG_FILES; k++) { snprintf(line, sizeof line, "file Programs/f%d\n", k); strcat(big, line); }
	check("16 files", pkg_parse(big, &p) && p.nfiles == 16 && p.ver == 7 && p.os == 0x0102 && !strcmp(p.file[15], "Programs/f15"), 1);
	strcat(big, "file Programs/g\n");
	check("17 files", pkg_parse(big, &p), 0);
	memset(line, 'a', sizeof line);
	memcpy(line, "Programs/", 9);
	line[PKG_PATH] = 0;
	check("a path of 80", pkg_path_ok(line), 1);
	line[PKG_PATH] = 'a'; line[PKG_PATH + 1] = 0;
	check("a path of 81", pkg_path_ok(line), 0);
	check("ids", pkg_id_ok("a-1") && !pkg_id_ok("") && !pkg_id_ok("A") && !pkg_id_ok("../x") && pkg_id_ok("abcdefghijklmnopqrstuvwx") && !pkg_id_ok("abcdefghijklmnopqrstuvwxy"), 1);
}

int main(int argc, char **argv)
{
	if (argc != 2) return 2;
	root = argv[1];
	texts();
	wipe();
	check("the image: the first, the last", pkg_image_ver("paint") * 100 + pkg_image_ver("ships"), 503);
	check("the image: a part of a name, none", pkg_image_ver("work") + pkg_image_ver("doo") + pkg_image_ver("pain") + pkg_image_ver("zz"), 0);

	int cuts = 0;
	static const struct { const char *name; int from, what, a, b; } S[] = {
		{ "an install", 0, 0, 1, 1 }, { "an update", 1, 0, 2, 2 }, { "a removal", 1, 1, 0, 0 }, { "the image's newer", 1, 2, 0, 0 } };
	for (unsigned s = 0; s < sizeof S / sizeof S[0]; s++)
		for (volatile int at = 0;; at++) {
			char what[80];
			prepare(S[s].from, S[s].what);
			writes = 0;
			cut_at = at;
			if (!setjmp(cut)) {
				int32_t r = run(S[s].what);
				snprintf(what, sizeof what, "%s: what it returned", S[s].name);
				check(what, r, S[s].what == 2);
				check("memory and folders given back", leaks(0), 0);
				cut_at = 0;
				check(S[s].name, whole(), S[s].a);
				if (at) break;                  /* past its last write */
				continue;
			}
			cuts++;
			leaks(1);
			for (volatile int again = 1; again; ) {         /* the start, cut itself at its first write, then whole */
				writes = 0;
				cut_at = again == 1 ? 1 : 0;
				if (!setjmp(cut)) { if (pkg_start(0x0006) < 0) check("the start", -1, 0); again = 0; }
				else { leaks(1); again = 2; }
			}
			snprintf(what, sizeof what, "%s cut at write %d, after the start", S[s].name, at);
			int v = whole();
			/* cut before anything was done: a removal not begun leaves the old one */
			check(what, v == S[s].a || v == S[s].b || (S[s].what == 1 && at == 1 && v == 1), 1);
		}

	/* a program that runs */
	prepare(1, 0);
	held = "/sd2/malvina/Programs/Workshop.mvx";
	check("an update of a running program", pkg_commit("workshop"), MV_EBUSY);
	held = 0;
	check("then the start", pkg_start(0x0006), 0);
	check("then the start: the new one", whole(), 2);
	prepare(1, 1);
	held = "/sd2/malvina/Programs/Workshop.dat";
	check("a removal of a running program", pkg_remove("workshop"), MV_EBUSY);
	held = 0;
	stage(2);
	check("installed again over the half removed", pkg_commit("workshop"), 0);
	check("installed again", whole(), 2);
	check("the start leaves it", pkg_start(0x0006) == 0 && whole() == 2, 1);

	/* what the start takes away */
	prepare(1, 1);
	check("an older OS", pkg_start(0x0005) == 1 && whole() == 0, 1);
	prepare(1, 1);
	put("/disk/System/packages.txt", "workshop 11\n");
	check("the image has the same", pkg_start(0x0006) == 1 && whole() == 0, 1);
	prepare(1, 1);
	put("/disk/System/packages.txt", "workshop 10\n");
	check("the image has an older one", pkg_start(0x0006) == 0 && whole() == 1, 1);
	prepare(1, 1);
	put("/sd2/malvina/Programs/Mine.mvx", "mine");
	put(PKG_DIR "/zz.pkg", "nonsense");
	put(PKG_DIR "/Bad Name.pkg", TEXT[1]);
	for (int k = 0; k < 6; k++) {
		char p[100], t[100];
		snprintf(p, sizeof p, PKG_DIR "/p%d.pkg", k);
		snprintf(t, sizeof t, "ver 1\nos 9.0\nfile Programs/p%d.mvx\n", k);
		put(p, t);
		snprintf(p, sizeof p, "/sd2/malvina/Programs/p%d.mvx", k);
		put(p, "x");
	}
	check("six of eight, the broken kept", pkg_start(0x0006), 6);
	check("the user's own program stays", strcmp(get("/sd2/malvina/Programs/Mine.mvx"), "mine"), 0);
	check("the files left", files_in("/sd2/malvina/Programs"), 3);
	nocard = 1;
	check("no card", pkg_start(0x0006), MV_ENOMEDIUM);
	nocard = 0;
	if (rmdir(real(PKG_DIR))) { char c[1100]; snprintf(c, sizeof c, "rm -rf -- '%s" PKG_DIR "'", root); if (system(c)) abort(); }
	check("no folder of packages", pkg_start(0x0006), 0);
	check("memory and folders given back", leaks(0), 0);
	printf("O24PKG END %d WRONG, %d checks, %d cuts\n", bad, checks, cuts);
	return bad != 0;
}
