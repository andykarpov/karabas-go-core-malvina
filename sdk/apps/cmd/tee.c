/* tee [-a] FILE...: the input to the output and to each file (-a: added to its end); a file not opened: a message,
 * the others go on (О9.6а) */
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include "cmd.h"

#define USAGE "tee [-a] [FILE...]"
#define MAXF 16

int main(int argc, char **argv)
{
	cmd_name = "tee";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "a", USAGE, on, val), bad = 0, fd[MAXF], nf = 0;
	const char *nm[MAXF];
	for (int k = i; k < argc; k++) {
		if (nf == MAXF) { bad |= errs(argv[k], "too many files"); continue; }
		int f = open(argv[k], O_WRONLY | O_CREAT | (on['a'] ? O_APPEND : O_TRUNC), 0644);
		if (f < 0) { bad |= err(argv[k], errno); continue; }
		nm[nf] = argv[k];
		fd[nf++] = f;
	}
	char b[4096];
	ssize_t r;
	while ((r = cmd_read(0, b, sizeof b)) > 0) {
		out(b, (size_t)r);
		out_flush();
		for (int k = 0; k < nf; k++) {
			if (fd[k] < 0) continue;
			ssize_t o = 0, w = 0;
			while (o < r && (w = write(fd[k], b + o, (size_t)(r - o))) > 0) o += w;
			if (o < r) { bad |= err(nm[k], w < 0 ? errno : ENOSPC); close(fd[k]); fd[k] = -1; }
		}
	}
	if (r < 0) bad |= err("stdin", errno);
	for (int k = 0; k < nf; k++) if (fd[k] >= 0 && close(fd[k]) < 0) bad |= err(nm[k], errno);
	out_flush();
	return bad;
}
