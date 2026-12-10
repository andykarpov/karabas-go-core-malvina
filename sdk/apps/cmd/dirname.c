/* dirname NAME: the path without its last part: "a/b" -> "a", "b" -> ".", "/b" -> "/" (О9.6а) */
#include <string.h>
#include "cmd.h"

#define USAGE "dirname NAME"

int main(int argc, char **argv)
{
	cmd_name = "dirname";
	unsigned char on[128];
	char *val[128];
	int i = cmd_opts(argc, argv, "", USAGE, on, val);
	if (argc - i != 1) cmd_usage(USAGE);
	char *p = argv[i];
	size_t n = strlen(p);
	while (n > 1 && p[n - 1] == '/') n--;           /* the trailing '/' */
	while (n && p[n - 1] != '/') n--;               /* the last part */
	while (n > 1 && p[n - 1] == '/') n--;           /* the '/' before it */
	if (!n) outs(p[0] == '/' ? "/" : ".");
	else out(p, n);
	outc('\n');
	out_flush();
	return 0;
}
