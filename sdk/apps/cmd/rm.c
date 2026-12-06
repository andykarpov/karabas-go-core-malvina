/* rm [-rf] PATH...: files; -r directories with all in them; -f quiet about a missing one. "/", a volume's
 * root, "." and ".." are refused. */
#include <string.h>
#include <stdlib.h>
#include "cmd.h"
#include "tree.h"

int main(int argc, char **argv)
{
	cmd_name = "rm";
	unsigned char on[128];
	char *val[128];
	const char *usage = "rm [-rf] PATH...";
	int i = cmd_opts(argc, argv, "rRf", usage, on, val), bad = 0;
	if (i == argc && !on['f']) cmd_usage(usage);
	for (; i < argc; i++) {
		const char *b = path_base(argv[i]);
		char *a = path_abs(argv[i]);
		int root = !strchr(a + 1, '/');         /* "/" or "/disk" */
		free(a);
		if (!strcmp(b, ".") || !strcmp(b, "..")) { bad = errs(argv[i], "not removed (. or ..)"); continue; }
		if (root) { bad = errs(argv[i], "a volume's root is not removed"); continue; }
		bad |= remove_tree(argv[i], on['r'] || on['R'], on['f']);
	}
	return bad;
}
