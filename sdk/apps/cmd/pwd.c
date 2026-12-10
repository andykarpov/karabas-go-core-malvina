/* pwd: the current folder (О9.6а) */
#include <unistd.h>
#include <errno.h>
#include "cmd.h"

#define USAGE "pwd"

int main(int argc, char **argv)
{
	cmd_name = "pwd";
	unsigned char on[128];
	char *val[128];
	if (cmd_opts(argc, argv, "LP", USAGE, on, val) != argc) cmd_usage(USAGE);
	char b[1024];
	if (!getcwd(b, sizeof b)) return err(".", errno);
	outs(b);
	outc('\n');
	out_flush();
	return 0;
}
