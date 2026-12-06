/* О5.1 o5pipe: a program the test starts with mv_exec, its 0-2 the ends of pipes. argv[1]:
 *   w N C     N bytes of the character C to stdout (in pieces of 100), then ends
 *   count     reads stdin to its end, writes the number of bytes to stdout
 *   hold      writes "ok" to stdout, then sleeps (holding its descriptors) until killed
 *   tty       mv_isatty of 0, 1: "00" for pipes
 *   mk        makes a pipe, starts "count" on its reading end (its stdout = this one's), writes 3000 bytes and
 *             ends without closing: the pipe outlives its maker
 * The exit code: 0, or 1 - an error. */
#include <string.h>
#include <stdio.h>
#include "exec.h"
#include "dos.h"

int main(int argc, char **argv)
{
	static char b[512];
	if (argc < 2) return 1;
	const char *c = argv[1];
	if (!strcmp(c, "w") && argc > 3) {
		long n = 0;
		for (const char *p = argv[2]; *p; p++) n = n * 10 + (*p - '0');
		memset(b, argv[3][0], 100);
		while (n > 0) {
			int32_t k = n < 100 ? (int32_t)n : 100, r = mv_write(1, b, (uint32_t)k);
			if (r < 0) return 1 - r;
			n -= r;
		}
	} else if (!strcmp(c, "count")) {
		long total = 0;
		int32_t r;
		while ((r = mv_read(0, b, sizeof b)) > 0) total += r;
		if (r < 0) return 1 - r;
		int k = snprintf(b, sizeof b, "%ld", total);
		mv_write(1, b, (uint32_t)k);
	} else if (!strcmp(c, "hold")) {
		mv_write(1, "ok", 2);
		for (;;) mv_sleep_us(1000000);
	} else if (!strcmp(c, "tty")) {
		b[0] = (char)('0' + (mv_isatty(0) == 1));
		b[1] = (char)('0' + (mv_isatty(1) == 1));
		mv_write(1, b, 2);
	} else if (!strcmp(c, "mk")) {
		int32_t p[2];
		mv_err_t e = mv_pipe(p);
		if (e) return 1 - e;
		const char *av[] = { "pipeprog", "count", 0 };
		struct mv_exec x = { sizeof x, "/disk/pipeprog.mvx", av, 0, 0, { p[0], 1, -1 }, 0, MV_PRI_NORMAL, { 0 } };
		mv_tid_t g = mv_exec(&x);
		if (g < 0) return 1 - g;
		mv_close(p[0]);
		memset(b, 'm', 300);
		for (int i = 0; i < 10; i++) mv_write(p[1], b, 300);
	} else return 1;
	return 0;
}
