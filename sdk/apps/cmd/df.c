/* df: the volumes - where, file system, size, used, free, use in per cent, label. Sizes: K, M, G (1024). */
#include <string.h>
#include "cmd.h"
#include "dos.h"

static void size(uint64_t b)
{
	static const char u[] = "KMGT";
	uint64_t k = (b + 1023) / 1024;
	int i = 0;
	while (k >= 10240 && i < 3) { k = (k + 512) / 1024; i++; }
	if (k >= 1024 && i < 3) {               /* 1.0 to 9.9 of the next unit */
		uint64_t t = (k * 10 + 512) / 1024;
		outf(" %5lu.%lu%c", (unsigned long)(t / 10), (unsigned long)(t % 10), u[i + 1]);
	} else outf(" %7lu%c", (unsigned long)k, u[i]);
}

int main(int argc, char **argv)
{
	cmd_name = "df";
	(void)argv;
	if (argc > 1) cmd_usage("df");
	uint32_t ids[16];
	int32_t n = mv_volumes(ids, 16);
	if (n > 16) n = 16;
	outs("VOLUME FS         SIZE     USED     FREE USE%  LABEL\n");
	for (int32_t i = 0; i < n; i++) {
		struct mv_volume v;
		memset(&v, 0, sizeof v);
		v.size = sizeof v;
		mv_err_t r = mv_volume_info(ids[i], &v);
		if (r < 0 || !v.total_bytes) {
			outf("%-6s %-6s        -        -        -    -  %s\n", v.mount[0] ? v.mount : "?", "-", r < 0 ? cmd_strerror((int)-r) : "no medium");
			continue;
		}
		uint64_t used = v.total_bytes - v.free_bytes;
		outf("%-6s %-6s", v.mount, v.fs[0] ? v.fs : "-");   /* /ram before its first use: no file system yet */
		size(v.total_bytes);
		size(used);
		size(v.free_bytes);
		outf(" %3lu%%  %s\n", (unsigned long)((used * 100 + v.total_bytes - 1) / v.total_bytes), v.label);
	}
	out_flush();
	return 0;
}
