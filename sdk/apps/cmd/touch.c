/* touch [-c] FILE...: the time of each set to now; a file not there is made (-c: not) (О9.6а) */
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include "cmd.h"
#ifdef __MALVINA_OS
#include "dos.h"
static int set_now(const char *p) { int32_t r = mv_utime(p, (int64_t)time(0)); if (r < 0) { errno = -r; return -1; } return 0; }
#else
#include <utime.h>
static int set_now(const char *p) { return utime(p, 0); }
#endif

#define USAGE "touch [-c] FILE..."

int main(int argc, char **argv)
{
	cmd_name = "touch";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "c", USAGE, on, val), bad = 0;
	if (i == argc) cmd_usage(USAGE);
	for (int k = i; k < argc; k++) {
		const char *p = argv[k];
		if (access(p, F_OK) != 0) {
			if (on['c']) continue;
			int fd = open(p, O_WRONLY | O_CREAT, 0644);
			if (fd < 0) { bad |= err(p, errno); continue; }
			close(fd);
		}
		if (set_now(p) < 0) bad |= err(p, errno);
	}
	out_flush();
	return bad;
}
