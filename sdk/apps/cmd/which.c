/* which NAME...: the file sh would run for each name (PATH: the name, then with .mvx); none: nothing printed,
 * the code 1 (О9.6а) */
#include "cmd.h"

#define USAGE "which NAME..."

int main(int argc, char **argv)
{
	cmd_name = "which";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "", USAGE, on, val), bad = 0;
	if (i == argc) cmd_usage(USAGE);
	char p[1024];
	for (int k = i; k < argc; k++) {
		if (cmd_which(argv[k], p, sizeof p)) { outs(p); outc('\n'); }
		else bad = 1;
	}
	out_flush();
	return bad;
}
