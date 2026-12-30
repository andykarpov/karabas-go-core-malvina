/* О70 o70share: sharecore.c on the PC against the real server (host.cpp): this program is the machine, a folder of the PC the card.
 *   corehost <socket> <folder> [ro]     until the server hangs up or SIGTERM; then its counts
 *   corehost -t                         the names, broken requests */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "dos.h"
#include "exec.h"
#include "sharecore.h"

static char base[256];                          /* "/sd2" is this folder */
static const char *on(const char *p)
{
	static char b[4][1024];
	static int k;
	k = (k + 1) & 3;
	if (strncmp(p, "/sd2", 4) || (p[4] && p[4] != '/') || strstr(p, "/..")) { printf("OUTSIDE %s\n", p); abort(); }
	snprintf(b[k], sizeof b[k], "%s%s", base, p + 4);
	return b[k];
}
static int32_t er(int r) { return r >= 0 ? r : errno == ENOENT ? MV_ENOENT : errno == ENOTEMPTY ? MV_ENOTEMPTY : errno == EEXIST ? MV_EEXIST : errno == ENOTDIR ? MV_ENOTDIR : errno == EACCES ? MV_EACCES : MV_EIO; }
static DIR *dirs[8];
static int nopen;
uint64_t mv_time_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000; }
int32_t mv_open(const char *p, uint32_t f, uint32_t m) { (void)m; int r = open(on(p), (int)(f & 3) | (f & MV_O_CREAT ? O_CREAT : 0) | (f & MV_O_TRUNC ? O_TRUNC : 0), 0644); nopen += r >= 0; return er(r); }
/* as FatFs: the size a written file has in its folder is the old one until fsync or close */
static int late_fd = -1;
static ino_t late_ino;
static off_t late_size;
static void wrote(int d) { struct stat s; if (late_fd != d && !fstat(d, &s)) { late_fd = d; late_ino = s.st_ino; late_size = s.st_size; } }
static uint64_t size_of(const struct stat *t) { return (uint64_t)(late_fd >= 0 && t->st_ino == late_ino ? late_size : t->st_size); }
mv_err_t mv_close(int32_t d)
{
	nopen--;
	if (d == late_fd) late_fd = -1;
	if (d >= 1000) { closedir(dirs[d - 1000]); dirs[d - 1000] = 0; return 0; }
	return er(close(d));
}
int32_t mv_read(int32_t d, void *b, uint32_t n) { return er((int)read(d, b, n)); }
int32_t mv_write(int32_t d, const void *b, uint32_t n) { wrote(d); return er((int)write(d, b, n)); }
mv_err_t mv_seek(int32_t d, int64_t o, int32_t w, int64_t *pos)
{
	struct stat s;
	fstat(d, &s);
	if (o > s.st_size) o = s.st_size;               /* as FatFs: not past the end */
	*pos = lseek(d, o, w);
	return 0;
}
mv_err_t mv_ftruncate(int32_t d, uint64_t n) { wrote(d); return er(ftruncate(d, (off_t)n)); }
mv_err_t mv_fsync(int32_t d) { if (d == late_fd) late_fd = -1; return 0; }
mv_err_t mv_stat(const char *p, struct mv_stat *s)
{
	struct stat t;
	if (stat(on(p), &t)) return er(-1);
	s->mode = S_ISDIR(t.st_mode) ? MV_S_IFDIR | 0755 : MV_S_IFREG | 0644;
	s->bytes = size_of(&t);
	s->mtime = t.st_mtime;
	s->volume = 2;
	s->attr = S_ISDIR(t.st_mode) ? 0 : t.st_mode & 0200 ? 32 : 33;
	return 0;
}
mv_err_t mv_unlink(const char *p) { return er(unlink(on(p))); }
mv_err_t mv_rename(const char *a, const char *b) { return er(rename(on(a), on(b))); }
mv_err_t mv_mkdir(const char *p, uint32_t m) { return er(mkdir(on(p), m)); }
mv_err_t mv_rmdir(const char *p) { return er(rmdir(on(p))); }
mv_err_t mv_utime(const char *p, int64_t t) { struct timeval v[2] = { { t, 0 }, { t, 0 } }; return er(utimes(on(p), v)); }
mv_err_t mv_chattr(const char *p, uint32_t set, uint32_t clear) { struct stat t; return stat(on(p), &t) ? er(-1) : S_ISDIR(t.st_mode) ? 0 : set & 1 ? er(chmod(on(p), 0444)) : clear & 1 ? er(chmod(on(p), 0644)) : 0; }
int32_t mv_opendir(const char *p)
{
	int k = 0;
	while (k < 8 && dirs[k]) k++;
	if (k == 8) { printf("DIRS LEAK\n"); abort(); }
	if (!(dirs[k] = opendir(on(p)))) return er(-1);
	nopen++;
	return 1000 + k;
}
mv_err_t mv_readdir(int32_t d, struct mv_dirent *e)
{
	struct dirent *q = readdir(dirs[d - 1000]);
	struct stat t;
	if (!q) return MV_ENOENT;
	fstatat(dirfd(dirs[d - 1000]), q->d_name, &t, 0);
	e->mode = S_ISDIR(t.st_mode) ? MV_S_IFDIR : MV_S_IFREG;
	e->bytes = size_of(&t);
	e->mtime = t.st_mtime;
	strcpy(e->name, q->d_name);
	return 0;
}
mv_err_t mv_volume_info(uint32_t id, struct mv_volume *v) { (void)id; v->flags = MV_VOL_PRESENT; v->total_bytes = 7400000000ull; v->free_bytes = 1700000000ull; return 0; }

static uint8_t rq[SH_REQ + 1], an[SH_ANS + 64];
static int sock;
static int get(void *b, size_t n) { for (size_t i = 0; i < n;) { ssize_t k = recv(sock, (char *)b + i, n - i, 0); if (k <= 0) return 0; i += (size_t)k; } return 1; }
static int bad;
static void check(const char *what, long got, long want) { if (got != want) { printf("%s: %ld, not %ld  WRONG\n", what, got, want); bad++; } }
static int ask(int op, const char *path, const char *more, int mn, uint32_t *n)         /* a request with a path */
{
	int k = (int)strlen(path);
	uint8_t *q = malloc((size_t)(3 + k + mn));      /* exactly as long: a read past it is caught */
	q[0] = (uint8_t)op; q[1] = (uint8_t)k; q[2] = (uint8_t)(k >> 8);
	memcpy(q + 3, path, (size_t)k);
	if (mn) memcpy(q + 3 + k, more, (size_t)mn);
	int r = sh_answer(q, (uint32_t)(3 + k + mn), an, n);
	free(q);
	return r;
}
static void self(void)
{
	char b[256], u[800];
	uint32_t n;
	check("a plain name", sh_name_out("Theme.MOD", b, sizeof b), 9);
	check("Russian", sh_name_out("Ёлка.txt", b, sizeof b) == 8 && !memcmp(b, "\xF0\xAB\xAA\xA0.txt", 8), 1);
	check("  and back", sh_name_in(b, 8, u, sizeof u) && !strcmp(u, "Ёлка.txt"), 1);
	int k = sh_name_out("Місто.txt", b, sizeof b);
	check("Ukrainian: a stand-in", k == 14 && b[5] == '~' && !memcmp(b + 10, ".txt", 4) && b[1] == 'i', 1);
	char c[256];
	sh_name_out("日.txt", b, sizeof b);
	k = sh_name_out("本.txt", c, sizeof c);
	check("  another name, another one", k == 10 && memcmp(b, c, 10) != 0, 1);
	check("  no dot", sh_name_out("日本", b, sizeof b), 7);
	check("  hidden", sh_name_out(".日", b, sizeof b), 7);
	char lng[400];
	memset(lng, 'a', 252); strcpy(lng + 252, "日");
	check("  too long", sh_name_out(lng, b, 255), 0);
	for (int i = 128; i < 256; i++) { char x = (char)i; if (sh_name_in(&x, 1, u, sizeof u) == 0 || sh_name_out(u, b, sizeof b) != 1 || b[0] != x) check("every letter", i, 0); }
	/* out of the folder: never */
	static const char *const out[] = { "..", "../x", "a/../../x", "a\\..\\..\\x", ".", "a/." };
	for (int i = 0; i < 6; i++) {
		check(out[i], ask(0x40, out[i], 0, 0, &n), 2);
		check(out[i], ask(0x42, out[i], "\1", 1, &n), 1);
		check(out[i], ask(0x46, out[i], 0, 0, &n), 1);
		check(out[i], ask(0x47, out[i], 0, 0, &n), 1);
	}
	check("the folder itself deleted", ask(0x46, "", 0, 0, &n), 1);
	check("  by its slash", ask(0x46, "/", 0, 0, &n), 1);
	check("  renamed", ask(0x4A, "", "\1x", 3, &n), 1);
	/* the pass to the chats: no such file */
	mkdir(on("/sd2/hide"), 0755);
	close(open(on("/sd2/hide/telega.cfg"), O_CREAT | O_WRONLY, 0644));
	close(open(on("/sd2/hide/telega.cfg2"), O_CREAT | O_WRONLY, 0644));
	static const char *const pass[] = { "hide/telega.cfg", "hide\\TELEGA.CFG", "hide/telega.cfg.", "hide/Telega.cfg. ." };
	for (int i = 0; i < 4; i++) {
		check(pass[i], ask(0x40, pass[i], 0, 0, &n), 2);
		check(pass[i], ask(0x42, pass[i], "\0", 1, &n), 1);
		check(pass[i], ask(0x42, pass[i], "\3", 1, &n), 1);
		check(pass[i], ask(0x46, pass[i], 0, 0, &n), 1);
		check(pass[i], ask(0x4A, pass[i], "\1hide/x", 8, &n), 1);
	}
	check("  nor under its name", ask(0x4A, "hide/telega.cfg2", "\1hide/telega.cfg", 17, &n), 1);
	check("  listed: the other one alone", ask(0x41, "hide", "\0\0", 2, &n) == 0 && an[0] == 1 && an[2] == 11 && !memcmp(an + 3, "telega.cfg2", 11), 1);
	unlink(on("/sd2/hide/telega.cfg")); unlink(on("/sd2/hide/telega.cfg2")); rmdir(on("/sd2/hide"));
	/* a file being written: its size as it is now, asked and listed */
	check("a file made", ask(0x42, "grow", "\3", 1, &n), 0);
	uint8_t wr[17 + 10] = { 0x44, an[0], an[1], an[2], an[3], [13] = 10 };
	check("  written", sh_answer(wr, sizeof wr, an, &n), 0);
	check("  asked", ask(0x40, "grow", 0, 0, &n) == 0 && an[1] == 10, 1);
	wr[5] = 10;
	check("  written on", sh_answer(wr, sizeof wr, an, &n), 0);
	check("  listed", ask(0x41, "", "\0", 2, &n) == 0 && an[0] == 1 && an[8] == 20, 1);
	uint8_t rd[17] = { 0x43, wr[1], wr[2], wr[3], wr[4], 0, 0, 0, 0, 0, 0, 0, 0, 4 };
	wr[5] = 0;
	memcpy(wr + 17, "abcdefghij", 10);
	check("  written over", sh_answer(wr, sizeof wr, an, &n), 0);
	for (int i = 0; i < 2; i++) check("  the same place read twice", sh_answer(rd, sizeof rd, an, &n) == 0 && n == 4 && !memcmp(an, "abcd", 4), 1);
	check("  another", ask(0x42, "grow2", "\3", 1, &n), 0);
	check("  renamed over it: no", ask(0x4A, "grow", "\0/grow2", 8, &n), 1);
	check("  yes, when told so", ask(0x4A, "grow", "\1/grow2", 8, &n), 0);
	check("  deleted", ask(0x46, "grow2", 0, 0, &n), 0);
	/* anything at all: no crash, no answer too long */
	srandom(7);
	for (int i = 0; i < 200000; i++) {
		int m = (int)(random() % 40);
		uint8_t *q = malloc((size_t)m + 1);
		for (int j = 0; j < m; j++) q[j] = (uint8_t)(random() % 3 ? random() % 4 : random());
		if (m) q[0] = (uint8_t)(0x40 + random() % 18);
		n = 0;
		int r = sh_answer(q, (uint32_t)m, an, &n);
		if (r < 0 || r > 2 || n > SH_ANS) check("a broken request", r, 0);
		free(q);
	}
	sh_end();
	check("nothing left open", nopen, 0);
}
static void leave(int s) { (void)s; shutdown(sock, SHUT_RDWR); }
int main(int c, char **v)
{
	setvbuf(stdout, 0, _IOLBF, 0);
	if (c == 3 && !strcmp(v[1], "-t")) {
		snprintf(base, sizeof base, "%s", v[2]);
		sh_start("/sd2");
		self();
		printf("SELF END %d WRONG\n", bad);
		return bad != 0;
	}
	if (c < 3) return 2;
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	snprintf(a.sun_path, sizeof a.sun_path, "%s", v[1]);
	snprintf(base, sizeof base, "%s", v[2]);
	sock = socket(AF_UNIX, SOCK_STREAM, 0);
	if (connect(sock, (struct sockaddr *)&a, sizeof a)) { perror(v[1]); return 1; }
	signal(SIGTERM, leave);
	sh_start("/sd2");
	sh_readonly = c > 3;
	sh_zone = getenv("SH_ZONE") ? atoi(getenv("SH_ZONE")) : 0;
	if (send(sock, "\3\0\0\0SD2", 7, 0) != 7) return 1;
	printf("READY\n");
	uint8_t h[5];
	while (get(h, 4)) {
		uint32_t n = h[0] | (uint32_t)h[1] << 8 | (uint32_t)h[2] << 16;
		if (n > SH_REQ || !get(rq, n)) break;
		uint32_t m = 0;
		int s = sh_answer(rq, n, an, &m);
		h[0] = (uint8_t)(m + 1); h[1] = (uint8_t)((m + 1) >> 8); h[2] = (uint8_t)((m + 1) >> 16); h[3] = 0; h[4] = (uint8_t)s;
		if (send(sock, h, 5, MSG_NOSIGNAL) != 5 || send(sock, an, m, MSG_NOSIGNAL) != (ssize_t)m) break;
	}
	sh_end();
	printf("LAST %d %d %u %u %s\nOPEN %d\n", sh_info.what, sh_info.failed, sh_info.got, sh_info.size, sh_info.name, nopen);
	return nopen != 0;
}
