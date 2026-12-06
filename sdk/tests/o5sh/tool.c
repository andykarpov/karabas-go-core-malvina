/* О5.5 o5sh: small programs for the shell's tests, one file, the name it is run by (argv[0]) picks:
 *   cat [FILE...]   files or stdin to stdout          wc        "lines words bytes" of stdin
 *   spin            waits for Ctrl+C, then ends 130    stubborn  never ends by Ctrl+C
 *   code N          ends with N                        env1 NAME its value, "-" if none
 *   yes N           N lines "y"                        showargs ...  each argument as <arg> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"

static void wr(const char *s) { mv_write(1, s, (uint32_t)strlen(s)); }
static int copy(int32_t f)
{
	char b[256];
	int32_t r;
	while ((r = mv_read(f, b, sizeof b)) > 0) mv_write(1, b, (uint32_t)r);
	return r < 0;
}

int main(int argc, char **argv)
{
	const char *n = argv[0];
	for (const char *p = argv[0]; *p; p++) if (*p == '/') n = p + 1;
	char name[16];
	size_t k = 0;
	while (n[k] && n[k] != '.' && k < sizeof name - 1) { name[k] = n[k]; k++; }
	name[k] = 0;
	char b[64];
	if (!strcmp(name, "cat")) {
		if (argc < 2) return copy(0);
		for (int i = 1; i < argc; i++) {
			int32_t f = mv_open(argv[i], MV_O_RDONLY, 0);
			if (f < 0) { mv_write(2, "cat: no file\n", 13); return 1; }
			copy(f);
			mv_close(f);
		}
		return 0;
	}
	if (!strcmp(name, "wc")) {
		long l = 0, w = 0, c = 0;
		int in = 0;
		int32_t r;
		while ((r = mv_read(0, b, sizeof b)) > 0)
			for (int32_t i = 0; i < r; i++) {
				c++;
				if (b[i] == '\n') l++;
				int sp = b[i] == ' ' || b[i] == '\n' || b[i] == '\t';
				if (!sp && !in) w++;
				in = !sp;
			}
		snprintf(b, sizeof b, "%ld %ld %ld\n", l, w, c);
		wr(b);
		return 0;
	}
	if (!strcmp(name, "spin")) { wr("spinning\n"); mv_wait(MV_SIG_BREAK, MV_FOREVER); return 130; }
	if (!strcmp(name, "stubborn")) { wr("stubborn\n"); for (;;) mv_wait(MV_SIG_BREAK, MV_FOREVER); }
	if (!strcmp(name, "code")) return argc > 1 ? atoi(argv[1]) : 0;
	if (!strcmp(name, "env1")) { const char *v = argc > 1 ? mv_getenv(argv[1]) : 0; wr(v ? v : "-"); wr("\n"); return 0; }
	if (!strcmp(name, "yes")) { long m = argc > 1 ? atol(argv[1]) : 1; while (m-- > 0) wr("y\n"); return 0; }
	if (!strcmp(name, "showargs")) { for (int i = 1; i < argc; i++) { wr("<"); wr(argv[i]); wr(">"); } wr("\n"); return 0; }
	wr("tool: who am I?\n");
	return 99;
}
