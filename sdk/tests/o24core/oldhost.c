/* О34 o24core: a Catalogue released before (its ccore.c from a release tag) reads a catalogue with "old" lines as before:
 * oldhost <folder of run.sh> <catalogue>: "<cat_open> <packages> <files> <ver> <files> <bytes> of the first". */
#include <stdio.h>
#include <stdlib.h>
#include "ccore.h"
#include "key.h"

int main(int argc, char **argv)
{
	static struct cat c;
	static char t[CAT_TEXT + 1];
	char p[600];
	if (argc != 3) return 2;
	snprintf(p, sizeof p, "%s/%s", argv[1], argv[2]);
	FILE *f = fopen(p, "rb");
	if (!f) return 2;
	uint32_t n = (uint32_t)fread(t, 1, CAT_TEXT, f);
	fclose(f);
	t[n] = 0;
	int r = cat_open(t, n, CAT_KEY, &c);
	printf("%d %ld %ld %ld %ld %ld\n", r, (long)c.n, (long)c.nfiles, (long)c.p[0].ver, (long)c.p[0].nfiles, (long)c.p[0].bytes);
	return 0;
}
