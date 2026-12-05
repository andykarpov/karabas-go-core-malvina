/* О5.2 o5pty: a program the test starts with mv_exec, its 0-2 the slave end of a terminal. argv[1]:
 *   lines   each read of 0 shown as "[...]"; 0 bytes as "<0>"; MV_EINTR as "<I>"; ends after the second "<0>"
 *   hup     becomes fg_process, writes "r", then: read MV_EINTR, read 0, write MV_EPIPE (the master closed)
 *   winch   becomes fg_process, writes "r", waits for MV_SIG_WINCH, writes the size "COLSxROWS"
 *   flood   10000 bytes, a line of 49 'x' + '\n' each 50
 *   tty     "11 80x25": mv_isatty of 0 and 1, the size
 *   libc    libc's termios / poll / pipe / fcntl: "L<lflag ok><oflag ok> W80x25 raw:<byte> P<poll> F<fl>"; cooked again at the end
 * The exit code: 0, or 10 + the step that went wrong. */
#include <string.h>
#include <stdio.h>
#include <termios.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include "exec.h"
#include "dos.h"

static void out(const char *s) { mv_write(1, s, strlen(s)); }
static int32_t self(void);
static int fg_me(void)
{
	struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
	if (mv_tty_get(0, &t)) return 0;
	t.fg_process = (uint32_t)self();
	return mv_tty_set(0, &t) == 0;
}

int main(int argc, char **argv)
{
	static char b[256];
	if (argc < 2) return 1;
	const char *c = argv[1];
	if (!strcmp(c, "lines")) {
		int eofs = 0;
		while (eofs < 2) {
			int32_t r = mv_read(0, b + 1, 200);
			if (r == MV_EINTR) { mv_wait(MV_SIG_BREAK, 0); out("<I>"); continue; }
			if (r < 0) return 11;
			if (!r) { eofs++; out("<0>"); continue; }
			b[0] = '[';
			b[r + 1] = ']';
			mv_write(1, b, (uint32_t)r + 2);
		}
	} else if (!strcmp(c, "hup")) {
		if (!fg_me()) return 10;
		out("r");
		int32_t r = mv_read(0, b, 10);
		if (r != MV_EINTR) return r < 0 ? 100 - r : 50 + r;   /* the tests: what came instead */
		if (mv_wait(MV_SIG_BREAK, 0) != MV_SIG_BREAK) return 12;
		if (mv_read(0, b, 10) != 0) return 13;
		if (mv_write(1, "x", 1) != MV_EPIPE) return 14;
	} else if (!strcmp(c, "winch")) {
		if (!fg_me()) return 10;
		out("r");
		if (!(mv_wait(MV_SIG_WINCH, 2000000) & MV_SIG_WINCH)) return 11;
		struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
		mv_tty_get(1, &t);
		snprintf(b, sizeof b, "%ux%u", t.cols, t.rows);
		out(b);
	} else if (!strcmp(c, "flood")) {
		memset(b, 'x', 49);
		b[49] = '\n';
		for (int i = 0; i < 200; i++) if (mv_write(1, b, 50) != 50) return 11;
	} else if (!strcmp(c, "tty")) {
		struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
		if (mv_tty_get(0, &t)) return 11;
		snprintf(b, sizeof b, "%d%d %ux%u", (int)mv_isatty(0), (int)mv_isatty(1), t.cols, t.rows);
		out(b);
	} else if (!strcmp(c, "libc")) {
		struct termios t, raw;
		struct winsize w;
		if (tcgetattr(0, &t) || tcgetwinsize(1, &w)) return 11;
		int lf = (t.c_lflag & (ECHO | ICANON | ISIG)) == (ECHO | ICANON | ISIG), of = (t.c_oflag & (OPOST | ONLCR)) == (OPOST | ONLCR);
		raw = t;
		raw.c_lflag &= ~(tcflag_t)(ECHO | ICANON);
		if (tcsetattr(0, TCSANOW, &raw)) return 12;
		if (tcgetpgrp(0) != 0 || tcsetpgrp(0, (pid_t)mv_task_self()) || tcgetpgrp(0) != (pid_t)mv_task_self()) return 13;
		out("?");
		struct pollfd pf = { 0, POLLIN, 0 };
		int pr = poll(&pf, 1, 2000);
		char k = 0;
		if (read(0, &k, 1) != 1) return 14;
		tcsetattr(0, TCSANOW, &t);
		int p[2];
		if (pipe(p)) return 15;
		int fl = fcntl(p[0], F_SETFL, O_NONBLOCK) == 0 && fcntl(p[0], F_GETFL) == (O_RDONLY | O_NONBLOCK) && read(p[0], b, 1) < 0;
		close(p[0]); close(p[1]);
		snprintf(b, sizeof b, "L%d%d W%ux%u raw:%c P%d%d F%d", lf, of, w.ws_col, w.ws_row, k, pr, pf.revents, fl);
		out(b);
	} else return 1;
	return 0;
}

/* this process's id: the id mv_exec gave the parent = the first task's */
static int32_t self(void) { return mv_task_self(); }
