/* О3.5 o3fs: a program on the disk image, started by fsmain.c with mv_exec. It does what argv[1] says and
 * writes the result to its stdout (which the parent has made a file):
 *   out TEXT     TEXT to stdout             slow TEXT   sleeps 30 ms first (the parent closes its copy)
 *   cat          stdin to stdout            cwd         its directory
 *   path         its file, mv_proc_path (OS-API 74: from /)
 *   rel PATH     the file PATH (relative: to its directory) to stdout
 *   tty          mv_isatty of 0, 1, 2: "1" / "0" each     hold        keeps its descriptors 60 ms
 *   env NAME     the value of NAME, "-" if not set
 *   posix        libc's POSIX calls on files, directories, the environment (a line of results)
 *   stdio        printf without a newline, fgets of stdin, printf again: exit() flushes
 * The exit code: 0, or 1 + an error. */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/stat.h>
#include "exec.h"
#include "dos.h"

static void out(const char *s) { mv_write(1, s, strlen(s)); }

int main(int argc, char **argv)
{
	static char b[512];
	if (argc < 2) return 1;
	const char *c = argv[1], *a = argc > 2 ? argv[2] : "";
	if (!strcmp(c, "out")) out(a);
	else if (!strcmp(c, "slow")) { mv_sleep_us(30000); out(a); }
	else if (!strcmp(c, "hold")) mv_sleep_us(60000);
	else if (!strcmp(c, "cat") || !strcmp(c, "rel")) {
		int32_t fd = 0, n;
		if (*c == 'r' && (fd = mv_open(a, MV_O_RDONLY, 0)) < 0) return 1 - fd;
		while ((n = mv_read(fd, b, sizeof b)) > 0) mv_write(1, b, (uint32_t)n);
		if (n < 0) return 1 - n;
	} else if (!strcmp(c, "path")) {
		int32_t n = mv_proc_path((mv_tid_t)getpid(), b, sizeof b);
		if (n < 0) return 1 - n;
		out(b);
	} else if (!strcmp(c, "cwd")) {
		int32_t n = mv_getcwd(b, sizeof b);
		if (n < 0) return 1 - n;
		out(b);
	} else if (!strcmp(c, "tty")) {
		for (int i = 0; i < 3; i++) out(mv_isatty(i) == 1 ? "1" : "0");
	} else if (!strcmp(c, "env")) {
		const char *v = mv_getenv(a);
		out(v ? v : "-");
	} else if (!strcmp(c, "stdio")) {
		char line[64];
		printf("p=%d", 7);
		if (fgets(line, sizeof line, stdin)) printf("|%s", line);
		return 0;                       /* stdout flushed by exit() */
	} else if (!strcmp(c, "posix")) {
		struct stat st;
		char line[64];
		int r = mkdir("pd", 0755);
		snprintf(b, sizeof b, "mk%d", r);
		FILE *f = fopen("pd/f.txt", "w");
		if (f) { fprintf(f, "x=%d\n", 42); fclose(f); }
		snprintf(b + strlen(b), 40, " w%ld", stat("pd/f.txt", &st) ? -1L : (long)st.st_size);
		snprintf(b + strlen(b), 40, " reg%d", S_ISREG(st.st_mode));
		snprintf(b + strlen(b), 40, " a%d", access("pd/f.txt", W_OK));
		snprintf(b + strlen(b), 40, " rn%d", rename("pd/f.txt", "pd/g.txt"));
		mkdir("pd/sd", 0755);
		DIR *d = opendir("pd");
		strcat(b, " ls:");
		struct dirent *e;
		while (d && (e = readdir(d))) { strcat(b, e->d_name); strcat(b, e->d_type == DT_REG ? "," : e->d_type == DT_DIR ? "/," : "?,"); }
		if (d) { rewinddir(d); e = readdir(d); strcat(b, e ? "rw" : "-"); snprintf(b + strlen(b), 20, "%d", dirfd(d) >= 0); closedir(d); }
		rmdir("pd/sd");
		f = fopen("pd/g.txt", "r");
		strcat(b, " rd:");
		if (f && fgets(line, sizeof line, f)) { line[strcspn(line, "\n")] = 0; strcat(b, line); }
		if (f) fclose(f);
		snprintf(b + strlen(b), 40, " tr%d", truncate("pd/g.txt", 1));
		snprintf(b + strlen(b), 40, " s%ld", stat("pd/g.txt", &st) ? -1L : (long)st.st_size);
		int fd = open("pd/h.txt", O_WRONLY | O_CREAT | O_EXCL, 0644);
		snprintf(b + strlen(b), 40, " op%d", fd >= 0);
		snprintf(b + strlen(b), 40, " ex%d", open("pd/h.txt", O_WRONLY | O_CREAT | O_EXCL, 0644) < 0 && errno == EEXIST);
		snprintf(b + strlen(b), 40, " fs%d", fstat(fd, &st) == 0 && st.st_size == 0);
		snprintf(b + strlen(b), 40, " ft%d", write(fd, "abcdef", 6) == 6 && ftruncate(fd, 2) == 0 && fsync(fd) == 0 && fstat(fd, &st) == 0 && st.st_size == 2);
		{
			int d = dup(fd), d2 = dup2(fd, 20);
			snprintf(b + strlen(b), 40, " dup%d", d > fd && d2 == 20 && lseek(d, 0, SEEK_CUR) == 2 &&
			         dup(40) < 0 && errno == EBADF && close(d) == 0 && close(d2) == 0);
		}
		close(fd);
		snprintf(b + strlen(b), 40, " ls%d", lstat("pd/h.txt", &st) == 0 && st.st_size == 2);
		mv_chattr("pd/h.txt", 1, 0);
		snprintf(b + strlen(b), 40, " ro%d", access("pd/h.txt", W_OK) < 0 && errno == EACCES && access("pd/h.txt", R_OK) == 0);
		mv_chattr("pd/h.txt", 0, 1);
		snprintf(b + strlen(b), 40, " rmne%d", rmdir("pd") < 0 && errno == ENOTEMPTY);
		snprintf(b + strlen(b), 40, " ul%d", unlink("pd/g.txt") + remove("pd/h.txt"));
		snprintf(b + strlen(b), 40, " rm%d", rmdir("pd"));
		snprintf(b + strlen(b), 40, " ne%d", stat("pd", &st) < 0 && errno == ENOENT);
		char *cw = getcwd(0, 0);
		snprintf(b + strlen(b), 80, " cwd:%s", cw ? cw : "?");
		free(cw);
		snprintf(b + strlen(b), 40, " cd%d", chdir("sub"));
		snprintf(b + strlen(b), 40, " %s", getcwd(line, sizeof line) ? line : "?");
		snprintf(b + strlen(b), 40, " sh%d", getcwd(line, 4) == 0 && errno == ERANGE);
		setenv("Q", "w", 0);
		setenv("Q", "v", 0);
		snprintf(b + strlen(b), 40, " env:%s", getenv("Q") ? getenv("Q") : "-");
		setenv("Q", "u", 1);
		snprintf(b + strlen(b), 40, ",%s", getenv("Q") ? getenv("Q") : "-");
		unsetenv("Q");
		snprintf(b + strlen(b), 40, ",%s", getenv("Q") ? getenv("Q") : "-");
		out(b);
	} else return 2;
	return 0;
}
