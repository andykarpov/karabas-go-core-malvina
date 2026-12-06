/* mv FROM TO | mv FROM... DIR: renames; to another volume: copies, then removes the original (only when
 * all was copied). Into a directory: under the same name. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "cmd.h"
#include "tree.h"

static int move(const char *from, const char *to)
{
	struct stat st;
	if (stat(from, &st) < 0) return err(from, errno);
	char *a = path_abs(from), *b = path_abs(to);
	int inside = S_ISDIR(st.st_mode) && path_under(a, b) && strcasecmp(a, b);
	free(a);
	free(b);
	if (inside) return errs(from, "a directory into itself");
	if (rename(from, to) == 0) return 0;
	if (errno != EXDEV) return err(from, errno);
	if (copy_tree(from, to, 1)) return 1;
	return remove_tree(from, 1, 0);
}

int main(int argc, char **argv)
{
	cmd_name = "mv";
	unsigned char on[128];
	char *val[128];
	const char *usage = "mv FROM TO | mv FROM... DIR";
	int i = cmd_opts(argc, argv, "", usage, on, val), bad = 0;
	if (argc - i < 2) cmd_usage(usage);
	const char *dst = argv[argc - 1];
	int dir = is_dir(dst);
	if (argc - i == 2 && dir) {             /* FAT: "mv d D" names the directory itself in another case */
		char *a = path_abs(argv[i]), *b = path_abs(dst);
		if (!strcasecmp(a, b)) dir = 0;
		free(a);
		free(b);
	}
	if (argc - i > 2 && !dir) return err(dst, ENOTDIR);
	for (; i < argc - 1; i++) {
		char *own;
		const char *t = target_of(argv[i], dst, dir, &own);
		bad |= move(argv[i], t);
		free(own);
	}
	return bad;
}
