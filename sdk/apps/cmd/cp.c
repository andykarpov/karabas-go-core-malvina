/* cp [-r] FROM TO | cp [-r] FROM... DIR: files; -r directories with all in them. Into a directory: under the
 * same name. */
#include <stdlib.h>
#include <errno.h>
#include "cmd.h"
#include "tree.h"

int main(int argc, char **argv)
{
	cmd_name = "cp";
	unsigned char on[128];
	char *val[128];
	const char *usage = "cp [-r] FROM TO | cp [-r] FROM... DIR";
	int i = cmd_opts(argc, argv, "rR", usage, on, val), bad = 0;
	if (argc - i < 2) cmd_usage(usage);
	const char *dst = argv[argc - 1];
	int dir = is_dir(dst);
	if (argc - i > 2 && !dir) return err(dst, ENOTDIR);
	for (; i < argc - 1; i++) {
		char *own;
		const char *t = target_of(argv[i], dst, dir, &own);
		bad |= copy_tree(argv[i], t, on['r'] || on['R']);
		free(own);
	}
	return bad;
}
