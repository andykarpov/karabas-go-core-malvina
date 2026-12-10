/* rmdir [-p] DIR...: removes empty folders; -p: then each parent of DIR while it empties, not a volume's root
 * ("/ram") (О9.6а) */
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include "cmd.h"

#define USAGE "rmdir [-p] DIR..."

static int rm1(const char *p)
{
	if (rmdir(p) == 0) return 0;
	int e = errno;
	if (e == ENOTDIR || (e != ENOENT && !is_dir(p) && access(p, F_OK) == 0)) return errs(p, "not a directory");
	return err(p, e);
}

int main(int argc, char **argv)
{
	cmd_name = "rmdir";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "p", USAGE, on, val), bad = 0;
	if (i == argc) cmd_usage(USAGE);
	for (int k = i; k < argc; k++) {
		char *p = argv[k];
		size_t n = strlen(p);
		while (n > 1 && p[n - 1] == '/') p[--n] = 0;
		if (rm1(p)) { bad = 1; continue; }
		while (on['p']) {                       /* a/b/c: then a/b, then a */
			char *s = strrchr(p, '/');
			if (!s || s == p) break;
			*s = 0;
			if (p[0] == '/' && !strchr(p + 1, '/')) break;   /* "/ram": a volume's root stays */
			if (rm1(p)) { bad = 1; break; }
		}
	}
	out_flush();
	return bad;
}
