/* o6icons: Files' icon store (apps/files/icons.c) on the PC, the disks a folder (argv[1]), a program a made-up picture of
 * its path, size and time: the places kept between folders, the file on SD2 for the next start, changed programs, the
 * card's over the image's, no card, a damaged file, more programs than places, the file cut at every write. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/stat.h>
#include "exec.h"
#include "icon32.h"
#include "icons.h"

static const char *root;
static int bad, checks, infos, opens, writes, cut_at, nocard, openfd, locked;
static const char *busy;
static jmp_buf cut;
static DIR *dirp;

static void check(const char *what, long got, long want)
{
	checks++;
	if (got != want) { printf("%s: %ld, not %ld\n", what, got, want); bad++; }
}
static const char *real(const char *p) { static char b[1024]; snprintf(b, sizeof b, "%s%s", root, p); return b; }
static int off(const char *p) { return nocard && !strncmp(p, "/sd2", 4); }
int32_t mv_open(const char *p, uint32_t f, uint32_t m)
{
	(void)m;
	opens++;
	if (off(p)) return MV_ENOMEDIUM;
	if (locked) return MV_EBUSY;
	int fd = open(real(p), (f & 3 ? O_RDWR : O_RDONLY) | (f & MV_O_CREAT ? O_CREAT : 0), 0644);
	if (fd < 0) return MV_ENOENT;
	openfd++;
	return fd + 100;
}
int32_t mv_read(int32_t fd, void *b, uint32_t n) { return (int32_t)read(fd - 100, b, n); }
int32_t mv_write(int32_t fd, const void *b, uint32_t n)
{
	if (++writes == cut_at) { if (write(fd - 100, b, n / 2) < 0) abort(); longjmp(cut, 1); }   /* half of it reached the card */
	return (int32_t)write(fd - 100, b, n);
}
int32_t mv_seek(int32_t fd, int64_t o, int32_t w, int64_t *pos) { (void)w; (void)pos; return lseek(fd - 100, o, SEEK_SET) < 0 ? MV_EIO : 0; }
int32_t mv_close(int32_t fd) { if (fd == 50) { closedir(dirp); dirp = 0; return 0; } openfd--; return close(fd - 100); }
int32_t mv_mkdir(const char *p, uint32_t m) { (void)m; return off(p) || mkdir(real(p), 0755) ? MV_EEXIST : 0; }
static char dpath[600];
int32_t mv_opendir(const char *p) { if (off(p) || !(dirp = opendir(real(p)))) return MV_ENOENT; snprintf(dpath, sizeof dpath, "%s", p); return 50; }
int32_t mv_readdir(int32_t d, struct mv_dirent *e)
{
	(void)d;
	for (struct dirent *x; (x = readdir(dirp)); ) {
		if (x->d_name[0] == '.') continue;
		char p[900]; struct stat st;
		snprintf(p, sizeof p, "%s/%s", dpath, x->d_name);
		if (stat(real(p), &st)) abort();
		snprintf(e->name, sizeof e->name, "%s", x->d_name);
		e->mode = S_ISDIR(st.st_mode) ? MV_S_IFDIR : 0100000; e->bytes = (uint64_t)st.st_size; e->mtime = st.st_mtime;
		return 0;
	}
	return MV_ENOENT;
}

/* ---- the programs: a folder's listing made here; its picture: of the path and the version */
static struct { char dir[64], name[32]; uint32_t ver; } prog[700];
static int nprog;
static void picture(const char *path, uint32_t ver, uint16_t *big)
{
	uint32_t h = ver * 2654435761u + 77;
	for (; *path; path++) h = (h ^ (uint8_t)*path) * 16777619u;
	for (int k = 0; k < 48 * 48; k++) { h = h * 1103515245u + 12345; big[k] = (uint16_t)(h >> 13); }
}
static int plain(const char *path) { return strstr(path, "none") != 0; }        /* a program without an icon */
static uint32_t real_ver(const char *path, uint32_t ver)        /* as fs: the card's file of the image's name is opened */
{
	char p[300]; struct stat st;
	if (strncmp(path, "/disk/Programs/", 15) || nocard) return ver;
	snprintf(p, sizeof p, "/sd2/malvina%s", path + 5);
	if (stat(real(p), &st)) {               /* the name in the other case */
		char *b = strrchr(p, '/') + 1;
		*b = *b == 'P' ? 'p' : *b;
		if (stat(real(p), &st)) return ver;
	}
	return (uint32_t)st.st_size;
}
static void quarter(const uint16_t *big, uint16_t *s) { for (int k = 0; k < 256; k++) s[k] = (uint16_t)(big[k * 9] ^ 0x1111); }
int32_t mvx2_info(const char *path, char *name, uint32_t size, uint16_t *i16, uint16_t *i48)
{
	(void)name; (void)size;
	infos++;
	for (int k = 0; k < nprog; k++) {
		char p[128];
		snprintf(p, sizeof p, "%s/%s", prog[k].dir, prog[k].name);
		if (strcmp(p, path)) continue;
		if (busy && strstr(p, busy)) return MV_EBUSY;
		memset(i48, 0, 48 * 48 * 2); memset(i16, 0, 512);
		if (strstr(p, "bare")) return MV_ENOEXEC;
		if (!plain(p)) { picture(p, real_ver(p, prog[k].ver), i48); quarter(i48, i16); }
		return 0;
	}
	return MV_ENOENT;
}
static uint16_t s16[ICS][256], s32[ICS][1024];
static int common[ICS], shown;
int ic_path(int32_t e, char *p, uint32_t size) { return e < nprog && (uint32_t)snprintf(p, size, "%s/%s", prog[e].dir, prog[e].name) < size; }
void ic_show(int i, const uint16_t *a, const uint16_t *b)
{
	common[i] = !a;
	if (!a) return;
	shown++;
	memcpy(s16[i], a, 512); memcpy(s32[i], b, 2048);
}
void ic_pixels(int i, uint16_t *a, uint16_t *b) { memcpy(a, s16[i], 512); memcpy(b, s32[i], 2048); }

static int place[700];
static void go(const char *dir)         /* Files shows it */
{
	ic_begin(dir);
	for (int k = 0; k < nprog; k++) place[k] = strcmp(prog[k].dir, dir) ? -2 : ic_place(k, dir, prog[k].name, prog[k].ver / 2, 1000 + prog[k].ver);
}
static void work(void) { for (int k = 0; k < 5000 && ic_work(); k++) ic_step(); check("the work ends", ic_work(), 0); check("the file closed", openfd, 0); }
static int wrong(void)                  /* shown programs with another picture than theirs */
{
	int n = 0;
	static uint16_t big[48 * 48], a[256], b[1024];
	for (int k = 0; k < nprog; k++) {
		if (place[k] < 0) continue;
		char p[128];
		snprintf(p, sizeof p, "%s/%s", prog[k].dir, prog[k].name);
		if (plain(p) || strstr(p, "bare")) { n += !common[place[k]]; continue; }
		picture(p, real_ver(p, prog[k].ver), big); quarter(big, a); third(big, b);
		n += common[place[k]] || memcmp(a, s16[place[k]], 512) || memcmp(b, s32[place[k]], 2048);
	}
	return n;
}
static void restart(void) { ic_end(); ic_forget(); for (int k = 0; k < 5; k++) ic_begin("/ram"); infos = opens = writes = shown = 0; }
static void make(const char *dir, int n, const char *fmt) { for (int k = 0; k < n; k++, nprog++) { snprintf(prog[nprog].dir, 64, "%s", dir); snprintf(prog[nprog].name, 32, fmt, k); prog[nprog].ver = 100 + (uint32_t)k; } }
static void file_set(const char *p, long size) { int fd = open(real(p), O_CREAT | O_TRUNC | O_RDWR, 0644); if (fd < 0 || ftruncate(fd, size)) abort(); close(fd); }
static void poke(long at, int v) { int fd = open(real(IC_FILE), O_RDWR); char c = (char)v; if (fd < 0 || pwrite(fd, &c, 1, at) != 1) abort(); close(fd); }
static long size_of(void) { struct stat st; return stat(real(IC_FILE), &st) ? -1 : (long)st.st_size; }

int main(int argc, char **argv)
{
	(void)argc;
	root = argv[1];
	mkdir(real("/sd2"), 0755); mkdir(real("/sd2/malvina"), 0755); mkdir(real("/sd2/malvina/Programs"), 0755);
	const char *P = "/disk/Programs", *G = "/disk/Programs/Games";
	make(P, 16, "p%d.mvx"); make(G, 12, "g%d.mvx"); make("/ram", 3, "r%d.mvx"); make(P, 1, "none%d.mvx"); make(P, 1, "bare%d.mvx");
	strcpy(prog[5].name, "P5.mvx");

	go(P);
	check("a folder at once: the common icons", ic_left(), 18);
	check("  and nothing read", infos, 0);
	work();
	check("each program read once", infos, 18);
	check("  its icon", wrong(), 0);
	check("  kept on SD2", size_of(), 4096 + 18 * 2560);
	go(G); work();
	check("another folder: its own read", infos, 30);
	check("  right", wrong(), 0);
	opens = 0;
	go(P);
	check("back: nothing to read", ic_work(), 0);
	check("  the icons there at once", wrong(), 0);
	go(G);
	check("and back again", ic_work() + wrong() + opens, 0);
	go("/ram"); work();
	check("/ram: read, right", infos - 30 + wrong(), 3);
	check("  not kept on SD2", size_of(), 4096 + 30 * 2560);

	restart();
	go(P); work();
	check("the next start: no program opened", infos, 0);
	check("  right", wrong(), 0);
	check("  the file opened once, nothing written", opens * 10 + writes, 10);
	prog[3].ver = 102;                      /* was 103: a program changed, of the same size */
	go(P);
	check("a changed program: it alone asked", ic_left(), 1);
	check("  the common icon meanwhile", common[place[3]], 1);
	work();
	check("  read, right", infos * 10 + wrong(), 10);
	check("  in its old place in the file", size_of(), 4096 + 30 * 2560);
	restart(); go(P); work();
	check("  the next start: from the file", infos + wrong(), 0);

	file_set("/sd2/malvina/Programs/p5.mvx", 555);  /* an update of the catalogue; FAT names have no case */
	go(P);
	check("the card's over the image's: asked", ic_left(), 1);
	work();
	check("  its icon", wrong(), 0);
	restart(); go(P); work();
	check("  the next start: kept as the card's", infos + wrong(), 0);
	unlink(real("/sd2/malvina/Programs/p5.mvx"));
	go(P); work();
	check("  taken away: the image's again", wrong(), 0);

	busy = "p7"; restart(); unlink(real(IC_FILE));
	go(P); work();
	check("a busy program: the common icon", common[place[7]], 1);
	busy = 0;
	go(P); work();
	check("  asked again at the next look", wrong(), 0);
	go(P); ic_step(); ic_step();
	restart(); go(P); ic_step(); ic_step(); go(G); work();
	check("a folder left half read", wrong(), 0);
	go(P); work();
	check("  and back", wrong(), 0);

	restart(); locked = 1; unlink(real(IC_FILE)); go(P); work();
	check("the file not to be had: read from the programs", wrong(), 0);
	check("  tried once, not for each", opens, 2);
	locked = 0;
	nocard = 1; restart(); go(P); work(); go(G); work(); go(P);
	check("no card: the places still keep", infos * 100 + ic_work() + wrong(), 3000);
	nocard = 0;

	restart(); go(P); work(); go(G); work();
	static const struct { const char *what; long at; int v; } hurt[] = { { "the magic", 1, 0 }, { "the version", 4, 9 }, { "a record", 4096 + 2560 * 4 + 700, 0x5A }, { "a time", 16 * 6 + 8, 7 } };
	for (unsigned k = 0; k < sizeof hurt / sizeof hurt[0]; k++) {
		poke(hurt[k].at, hurt[k].v); poke(hurt[k].at + 1, hurt[k].v + 1);
		restart(); go(P); work();
		check(hurt[k].what, wrong() * 100 + (infos > 0), 1);
		restart(); go(P); work();
		check("  mended", infos + wrong(), 0);
	}
	if (truncate(real(IC_FILE), 4096 + 2560 * 5 + 100)) abort();
	restart(); go(P); work();
	check("cut short", wrong() * 100 + (infos > 0), 1);

	int cuts = 0;
	for (cut_at = 1; cut_at < 200; cut_at++) {      /* the power cut at each write of a start without the file, then an update */
		unlink(real(IC_FILE)); restart();
		for (volatile int v = 0; v < 2; v++) {
			prog[1].ver = 300 + (uint32_t)v;
			if (!setjmp(cut)) { go(P); work(); }
			else { cuts++; int c = cut_at; cut_at = 0; restart(); go(P); work(); if (wrong()) check("a cut at", c, 0); cut_at = c; }
		}
		if (writes < cut_at && cut_at > 60) break;
	}
	cut_at = 0;
	check("cuts tried", cuts >= 37, 1);

	int from = nprog;
	make("/disk/a", 200, "a%d.mvx"); make("/disk/b", 270, "b%d.mvx");
	unlink(real(IC_FILE)); restart();
	go("/disk/a"); work(); go(P); work(); go("/disk/a");
	check("200 + 18 programs: all kept", ic_work() + wrong(), 0);
	go("/disk/b");
	int none = 0; for (int k = from; k < nprog; k++) none += place[k] == -1;
	check("270 in one folder: the first 256 have places", none, 14);
	work();
	check("  right", wrong(), 0);
	check("  the file is full, not longer", size_of(), 4096 + 255 * 2560);
	restart(); go("/disk/b"); work(); check("  the next start: right", wrong(), 0);
	go("/disk/a"); work(); go(P); work(); check("  the others after them: right", wrong(), 0);
	restart(); go(P); work(); check("  the last ones from the file", infos + wrong(), 0);
	go("/disk/a"); go(G); go("/disk/a"); work();
	check("a place given away: the least seen", wrong(), 0);
	infos = 0; go(P); check("  not the folder just seen", ic_left(), 0);
	ic_end();
	printf("O6ICONS END %d WRONG, %d checks, %d cuts\n", bad, checks, cuts);
	return bad != 0;
}
