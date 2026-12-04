/* О3.5 o3fs: a program on the disk image, started by fsmain.c with mv_exec. It does what argv[1] says and
 * writes the result to its stdout (which the parent has made a file):
 *   out TEXT     TEXT to stdout             slow TEXT   sleeps 30 ms first (the parent closes its copy)
 *   cat          stdin to stdout            cwd         its directory
 *   rel PATH     the file PATH (relative: to its directory) to stdout
 *   tty          mv_isatty of 0, 1, 2: "1" / "0" each     hold        keeps its descriptors 60 ms
 *   env NAME     the value of NAME, "-" if not set
 * The exit code: 0, or 1 + an error. */
#include <string.h>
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
	} else if (!strcmp(c, "cwd")) {
		int32_t n = mv_getcwd(b, sizeof b);
		if (n < 0) return 1 - n;
		out(b);
	} else if (!strcmp(c, "tty")) {
		for (int i = 0; i < 3; i++) out(mv_isatty(i) == 1 ? "1" : "0");
	} else if (!strcmp(c, "env")) {
		const char *v = mv_getenv(a);
		out(v ? v : "-");
	} else return 2;
	return 0;
}
