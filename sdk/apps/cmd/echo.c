/* echo [-n] [WORD...]: the words, one space between, a new line (not with -n) */
#include <string.h>
#include "cmd.h"

int main(int argc, char **argv)
{
	cmd_name = "echo";
	int i = 1, nl = 1;
	if (i < argc && !strcmp(argv[i], "-n")) { nl = 0; i++; }
	for (int k = i; k < argc; k++) {
		if (k > i) outc(' ');
		outs(argv[k]);
	}
	if (nl) outc('\n');
	out_flush();
	return 0;
}
