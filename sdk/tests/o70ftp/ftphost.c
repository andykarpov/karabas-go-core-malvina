/* О70.3 o70ftp: common/ftpcore.c and mc/fjob.c on the PC against ftpsrv.py: ftphost <port> <server's folder> <our folder> <mode>, or ftphost -t: the
 * lines of listings, the names. The folders are looked at from here (the server's is on the same disk). */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "dos.h"
#include "exec.h"
#include "fjob.h"

static int32_t er(long r) { return r >= 0 ? (int32_t)r : errno == ENOENT ? MV_ENOENT : errno == EEXIST ? MV_EEXIST : errno == ENOSPC ? MV_ENOSPC : MV_EIO; }
int64_t mv_clock(void) { return 1798459200; }           /* 2026-12-28 12:00 */
static long room = -1;                                  /* bytes our disk still takes, -1: any */
int32_t mv_open(const char *p, uint32_t f, uint32_t m) { (void)m; return er(open(p, (int)(f & 3) | (f & MV_O_CREAT ? O_CREAT : 0) | (f & MV_O_TRUNC ? O_TRUNC : 0), 0644)); }
static DIR *dirs[4];
mv_err_t mv_close(int32_t d) { if (d >= 1000) { closedir(dirs[d - 1000]); dirs[d - 1000] = 0; return 0; } return er(close(d)); }
int32_t mv_read(int32_t d, void *b, uint32_t n) { return er(read(d, b, n)); }
int32_t mv_write(int32_t d, const void *b, uint32_t n) { if (room >= 0 && (room -= (long)n) < 0) { room = 0; return MV_ENOSPC; } return er(write(d, b, n)); }
mv_err_t mv_stat(const char *p, struct mv_stat *s)
{
	struct stat t;
	if (stat(p, &t)) return er(-1);
	s->mode = S_ISDIR(t.st_mode) ? MV_S_IFDIR : MV_S_IFREG;
	s->bytes = (uint64_t)t.st_size;
	s->mtime = t.st_mtime;
	return 0;
}
mv_err_t mv_unlink(const char *p) { return er(unlink(p)); }
mv_err_t mv_mkdir(const char *p, uint32_t m) { return er(mkdir(p, m)); }
mv_err_t mv_utime(const char *p, int64_t t) { struct timeval v[2] = { { t, 0 }, { t, 0 } }; return er(utimes(p, v)); }
int32_t mv_opendir(const char *p) { int k = 0; while (k < 4 && dirs[k]) k++; if (k == 4) abort(); return (dirs[k] = opendir(p)) ? 1000 + k : er(-1); }
mv_err_t mv_readdir(int32_t d, struct mv_dirent *e)
{
	struct dirent *q = readdir(dirs[d - 1000]);
	struct stat t;
	if (!q) return MV_ENOENT;
	fstatat(dirfd(dirs[d - 1000]), q->d_name, &t, 0);
	e->mode = S_ISDIR(t.st_mode) ? MV_S_IFDIR : MV_S_IFREG;
	e->bytes = (uint64_t)t.st_size;
	e->mtime = t.st_mtime;
	strcpy(e->name, q->d_name);
	return 0;
}

static int bad, all;
static void check(const char *what, long long got, long long want) { all++; if (got != want) { printf("%s: %lld, not %lld  WRONG\n", what, got, want); bad++; } }
static char *at(const char *dir, const char *name) { static char b[4][1200]; static int k; k = (k + 1) & 3; snprintf(b[k], sizeof b[k], "%s/%s", dir, name); return b[k]; }
static int same(const char *a, const char *b)
{
	static char x[1 << 20], y[1 << 20];
	FILE *f = fopen(a, "rb"), *g = fopen(b, "rb");
	size_t n = f ? fread(x, 1, sizeof x, f) : 0, m = g ? fread(y, 1, sizeof y, g) : 1;
	if (f) fclose(f);
	if (g) fclose(g);
	return n == m && !memcmp(x, y, n);
}
static long size(const char *p) { struct stat t; return stat(p, &t) ? -1 : (long)t.st_size; }
static long mtime(const char *p) { struct stat t; return stat(p, &t) ? -1 : (long)t.st_mtime; }

static struct ftp_ent got[64];
static int ngot;
static int one(void *c, const struct ftp_ent *e) { (void)c; if (ngot < 64) got[ngot++] = *e; return 0; }
static struct ftp_ent *of(const char *n) { for (int i = 0; i < ngot; i++) if (!strcmp(got[i].name, n)) return &got[i]; return 0; }

static struct ftp F;
static struct fj J = { .f = &F };
static int asked, say_, all_;
static uint64_t there_;
static int taken(struct fj *j, const char *dir, const char *name, uint64_t there, int64_t tt, uint64_t b, int64_t t)
{ (void)j; (void)dir; (void)name; (void)tt; (void)b; (void)t; asked++; there_ = there; return say_ + (all_ ? 16 : 0); }
static uint64_t stop_at;
static int tick(void *c) { (void)c; return stop_at && J.done >= stop_at; }

static void line(const char *l, int m, int want, const char *name, int dir, long long bytes, const char *when)
{
	struct ftp_ent e;
	char b[40] = "";
	int r = ftp_line(l, m, 1798459200, &e);
	check(l, r, want);
	if (!want || !r) return;
	time_t t = (time_t)e.mtime;
	if (t) strftime(b, sizeof b, "%Y-%m-%d %H:%M", gmtime(&t));
	check("  its name", !strcmp(e.name, name), 1);
	check("  a folder", e.dir, dir);
	check("  bytes", (long long)e.bytes, bytes);
	if (strcmp(b, when)) { printf("  %s: %s, not %s  WRONG\n", l, b, when); bad++; }
	all++;
}
static void self(void)
{
	line("-rw-r--r--    1 0        0            2925 Jul 20  2005 README", 0, 1, "README", 0, 2925, "2005-07-20 00:00");
	line("drwxr-xr-x  325 0        0           12288 Nov 14 12:49 gnu", 0, 1, "gnu", 1, 0, "2026-11-14 12:49");
	line("-rw-r--r-- 1 ftp ftp 10 Dec 31 23:59 old", 0, 1, "old", 0, 10, "2025-12-31 23:59");
	line("-rw-r--r-- 1 ftp ftp 10 Dec 28 20:00 east", 0, 1, "east", 0, 10, "2026-12-28 20:00");
	line("lrwxrwxrwx 1 0 0 11 Mar  2  2021 pub -> ../some/pub", 0, 1, "pub", 0, 11, "2021-03-02 00:00");
	line("-rw-r--r-- 1 user group with spaces 77 May  5  2020   two  spaces.txt", 0, 1, "  two  spaces.txt", 0, 77, "2020-05-05 00:00");
	line("-rw-r--r-- 1 owner 4294967296 May  5  2020 dvd.iso", 0, 1, "dvd.iso", 0, 4294967296ll, "2020-05-05 00:00");
	line("-rwxrwxrwx   1 u g  5 2024-02-29 15:04 iso date", 0, 1, "iso date", 0, 5, "2024-02-29 15:04");
	line("-rw-r--r-- 1 May Jun 12 May  5  2020 Jun 7 2001 x", 0, 1, "Jun 7 2001 x", 0, 12, "2020-05-05 00:00");
	line("total 48", 0, 0, 0, 0, 0, 0);
	line("", 0, 0, 0, 0, 0, 0);
	line("-rw-r--r-- 1 0 0 1 Jul 20 2005 ../x", 0, 0, 0, 0, 0, 0);
	line("drwxr-xr-x 1 0 0 1 Jul 20 2005 ..", 0, 0, 0, 0, 0, 0);
	line("07-04-23  03:04PM       <DIR>          My folder", 0, 1, "My folder", 1, 0, "2023-07-04 15:04");
	line("07-04-1999  12:04AM               1234 file.txt", 0, 1, "file.txt", 0, 1234, "1999-07-04 00:04");
	line("type=file;size=12345;modify=20240229123456;perm=r; a; b.txt", 1, 1, "a; b.txt", 0, 12345, "2024-02-29 12:34");
	line("Type=dir;Modify=20240229123456.789; sub", 1, 1, "sub", 1, 0, "2024-02-29 12:34");
	line("type=cdir;modify=20240229123456; /", 1, 0, 0, 0, 0, 0);
	line("type=pdir; ..", 1, 0, 0, 0, 0, 0);
	line("size=5; ../../etc/passwd", 1, 0, 0, 0, 0, 0);
	char b[64];
	check("CP1251", ftp_1251(b, sizeof b, "\xCF\xF0\xE8\xB3\xBF\xBA\xB4\xA8") && !strcmp(b, "Приіїєґ"
	      "Ё"), 1);
	check("  no room", ftp_1251(b, 8, "\xCF\xF0\xE8\xE2\xE5\xF2"), 0);
	check("UTF-8", ftp_utf8("Привет €"), 1);
	check("  not", ftp_utf8("\xCF\xF0"), 0);
	fj_local(b, sizeof b, "a\\b:c?. .");
	check("a name for FAT", strcmp(b, "a_b_c____"), 0);
	srandom(5);                             /* anything at all */
	for (int i = 0; i < 300000; i++) {
		static const char *const w[] = { "-rw-r--r--", "drwx", "l", " ", "  ", "1", "Jan", "May ", "12:", "2020", "<DIR>", "07-04-23", "03:04PM", "x", ":", "-", "type=", "dir;", "size=", "modify=", "99999999999999", "->", " -> ", "\xCF", "/" };
		char l[200] = "";
		for (int k = (int)(random() % 12); k > 0; k--) strcat(strcat(l, w[random() % 25]), random() % 2 ? " " : "");
		char *x = strdup(l);
		struct ftp_ent e;
		for (int m = 0; m < 2; m++) if (ftp_line(x, m, 1798459200, &e)) if (!e.name[0] || strchr(e.name, '/')) check(l, 0, 1);
		free(x);
	}
}

int main(int c, char **v)
{
	setvbuf(stdout, 0, _IOLBF, 0);
	if (c < 5) { self(); printf("%d checks, %d WRONG\n", all, bad); return bad != 0; }
	const char *srv = v[2], *our = v[3], *m = v[4];
	int cp = strstr(m, "1251") != 0, evil = strstr(m, "evil") != 0;
	ftp_init(&F);
	strcpy(F.host, "127.0.0.1");
	strcpy(F.port, "1");
	check("nobody there", ftp_open(&F), FTP_NOLINK);
	strcpy(F.port, v[1]);
	F.tick = tick;
	J.taken = taken;
	check("opened", ftp_open(&F), 0);
	check("a wrong password", ftp_login(&F, "user", "x"), FTP_LOGIN);
	check("a password asked for", ftp_login(&F, "user", 0), 1);
	check("in", ftp_login(&F, "user", "secret"), 0);
	check("what it can", ftp_ask(&F), 0);
	check("  MLSD", F.mlsd, strstr(m, "mlsd") || strstr(m, "liar"));
	check("the root", ftp_list(&F, "/", mv_clock(), one, 0), 0);
	check("  names", ngot, evil ? 7 : 6);
	struct ftp_ent *e = of("Привет мир.txt");
	check("  a Russian one", e && e->bytes == 7 && !e->dir, 1);
	check("  its names are in CP1251", F.cp1251, cp);
	e = of("sub");
	check("  a folder", e && e->dir, 1);
	e = of("link");
	check("  a link", e && (e->link || strstr(m, "dos")) && !e->dir, 1);
	e = of("big.bin");
	check("  a file", e && e->bytes == 200000 && e->mtime / 60 == 1672628646 / 60 - (strchr(m, 'm') || strstr(m, "dos") ? 0 : 184), 1);
	check("no such folder", ftp_list(&F, "/nowhere", 0, one, 0), FTP_NO);
	check("  what it said", !strncmp(F.last, "550", 3), 1);

	/* down: a folder with folders, files, a link */
	struct fj_item it[4] = { { "sub", 1, 0, 0, 0 }, { "big.bin", 0, 0, 200000, 1672628646 }, { "Привет мир.txt", 0, 0, 7, 1672628646 }, { "link", 0, 1, 11, 0 } };
	check("down", fj_down(&J, "/", it, 4, our), 0);
	check("  files", J.files, 6);
	check("  bytes counted", (long long)J.done, 200000 + 7 + 6 + 5000 + 1);
	check("  the same", same(at(srv, "big.bin"), at(our, "big.bin")) && same(at(srv, "sub/deep/x y.bin"), at(our, "sub/deep/x y.bin")) && same(at(srv, "sub/Місто.txt"), at(our, "sub/Місто.txt"))
	      && same(at(srv, "Привет мир.txt"), at(our, "Привет мир.txt")) && same(at(srv, "readme.txt"), at(our, "link")), 1);
	check("  an empty folder", size(at(our, "sub/empty")) >= 0, 1);
	check("  the time", mtime(at(our, "big.bin")), 1672628646);
	check("  nothing asked", asked, 0);
	/* again: skipped for all; then replaced */
	say_ = CP_SKIP; all_ = 1;
	check("cut", truncate(at(our, "big.bin"), 5), 0);
	check("again, skipped", fj_down(&J, "/", it, 4, our), 0);
	check("  asked once", asked, 1);
	check("  not touched", size(at(our, "big.bin")), 5);
	say_ = CP_REPLACE; all_ = 0; asked = 0;
	check("again, replaced", fj_down(&J, "/", it + 1, 2, our), 0);
	check("  asked for each", asked, 2);
	check("  whole again", size(at(our, "big.bin")), 200000);
	say_ = CP_STOP;
	check("again, stopped", fj_down(&J, "/", it + 1, 2, our), FTP_STOP);
	unlink(at(our, "big.bin"));
	stop_at = 20000;
	check("stopped in the middle", fj_down(&J, "/", it + 1, 1, our), FTP_STOP);
	stop_at = 0;
	check("  no part of it left", size(at(our, "big.bin")), -1);
	room = 100000;
	check("no room", fj_down(&J, "/", it + 1, 1, our), FTP_DISK);
	check("  why", F.err, MV_ENOSPC);
	check("  at what", strcmp(J.failed, "big.bin"), 0);
	check("  no part of it left", size(at(our, "big.bin")), -1);
	room = -1;
	check("the connection is still good", ftp_cmd(&F, "NOOP", 0), 200);
	struct fj_item no = { "none.txt", 0, 0, 5, 0 };
	check("no such file", fj_down(&J, "/", &no, 1, our), FTP_NO);
	check("  not made here", size(at(our, "none.txt")), -1);
	if (evil) {
		struct fj_item x = { "a\\b:c?.txt", 0, 0, 7, 0 };
		check("a name FAT has not", fj_down(&J, "/", &x, 1, our), 0);
		check("  as", size(at(our, "a_b_c_.txt")) > 0, 1);
	}

	/* up */
	struct fj_item up[2] = { { "sub", 1, 0, 0, 0 }, { "Привет мир.txt", 0, 0, 7, 0 } };
	say_ = CP_REPLACE; asked = 0;
	check("up", fj_up(&J, our, up, 2, "/into"), FTP_NO);
	check("  a folder first", ftp_cmd(&F, "MKD", "/into"), 257);
	check("up", fj_up(&J, our, up, 2, "/into"), 0);
	check("  the same", same(at(srv, "into/sub/deep/x y.bin"), at(our, "sub/deep/x y.bin")) && same(at(srv, "into/Привет мир.txt"), at(our, "Привет мир.txt")), 1);
	check("  nothing asked", asked, 0);
	check("again", fj_up(&J, our, up, 2, "/into"), 0);
	check("  asked", asked, strstr(m, "nosize") ? 0 : 4);
	if (!strstr(m, "nosize")) check("  what is there", there_ > 0 && there_ != 200000, 1);
	struct fj_item den = { "denied.txt", 0, 0, 3, 0 };
	close(open(at(our, "denied.txt"), O_CREAT | O_WRONLY, 0644));
	check("not allowed", fj_up(&J, our, &den, 1, "/into"), FTP_NO);
	check("  what it said", !strncmp(F.last, "553", 3), 1);
	struct fj_item big = { "huge.bin", 0, 0, 3000000, 0 };
	close(open(at(our, "huge.bin"), O_CREAT | O_WRONLY, 0644));
	check("cut", truncate(at(our, "huge.bin"), 3000000), 0);
	stop_at = 100000;
	check("up, stopped", fj_up(&J, our, &big, 1, "/into"), FTP_STOP);
	stop_at = 0;
	check("  no part of it left there", size(at(srv, "into/huge.bin")), -1);

	/* a name, deleting */
	check("a new name", ftp_cmd(&F, "RNFR", "/into/sub/Місто.txt"), 350);
	check("  to", ftp_cmd(&F, "RNTO", "/into/sub/Город.txt"), 250);
	check("  it is there", size(at(srv, "into/sub/Город.txt")), 6);
	check("a line end in a name", ftp_cmd(&F, "DELE", "x\r\nDELE readme.txt"), FTP_BAD);
	struct fj_item del = { "into", 1, 0, 0, 0 };
	check("a folder deleted", fj_delete(&J, "/", &del, 1), 0);
	check("  it is gone", size(at(srv, "into")), -1);
	check("  the rest is not", size(at(srv, "sub/deep/x y.bin")), 5000);

	/* F3's file */
	check("one file", fj_file(&J, "/sub/deep/x y.bin", 5000, at(our, "view")), 0);
	check("  the same", same(at(srv, "sub/deep/x y.bin"), at(our, "view")), 1);
	ftp_close(&F, 1);
	check("closed", F.fd, -1);
	check("  a command then", ftp_cmd(&F, "NOOP", 0), FTP_LOST);
	printf("%d checks, %d WRONG\n", all, bad);
	return bad != 0;
}
