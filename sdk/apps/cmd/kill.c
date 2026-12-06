/* kill [-KILL | -9 | -BREAK | -INT] ID...: by default Ctrl+C to the process (it may finish its work or not
 * stop at all); -KILL (-9) stops it at once with all the processes it started (correction 57). The ids:
 * from ps. A task of the system is not stopped. */
#include <stdlib.h>
#include <string.h>
#include "cmd.h"
#include "exec.h"

#define USAGE "kill [-KILL | -9 | -BREAK | -INT] ID..."

int main(int argc, char **argv)
{
	cmd_name = "kill";
	int i = 1, hard = 0;
	if (i < argc && argv[i][0] == '-' && argv[i][1]) {
		const char *s = argv[i] + 1;
		if (!strcmp(s, "KILL") || !strcmp(s, "9")) hard = 1;
		else if (strcmp(s, "BREAK") && strcmp(s, "INT") && strcmp(s, "2")) { errs(argv[i], "unknown signal"); cmd_usage(USAGE); }
		i++;
	}
	if (i == argc) cmd_usage(USAGE);
	int bad = 0;
	for (; i < argc; i++) {
		char *e;
		long id = strtol(argv[i], &e, 10);
		if (*e || id <= 0) { bad = errs(argv[i], "not a process id"); continue; }
		mv_err_t r = hard ? mv_task_kill((mv_tid_t)id) : mv_signal((mv_tid_t)id, MV_SIG_BREAK);
		if (r == MV_EPERM) bad = errs(argv[i], "a task of the system");
		else if (r < 0) bad = err(argv[i], (int)-r);
	}
	return bad;
}
