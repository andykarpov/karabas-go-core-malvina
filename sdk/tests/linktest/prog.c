/* О0 linktest: a program (gcc half) that reaches the library only through import symbols */
#include <stdio.h>
#include <string.h>
#include "demo.h"

long v_side(void);                     /* prog_v.c, built by vbcc */
long v_times3(long x);                 /* a vbcc callback */
static long g_times2(long x) { return x * 2; }

static int bad;
static void check(const char *what, long got, long want)
{
	printf("%-30s %8ld %8ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}

int main(void)
{
	char buf[8] = "";
	check("gcc: demo_add", demo_add(40, 2), 42);
	check("gcc: demo_name (pointer)", strcmp(demo_name(), "demo"), 0);
	check("gcc: callback gcc", demo_apply(g_times2, 10), 21);
	check("gcc: callback vbcc", demo_apply(v_times3, 10), 31);
	check("gcc: data demo_table[3]", demo_table[3], '3');
	check("gcc: data + offset", *(demo_table + 11), 'B');
	check("gcc: demo_copy (pointer)", demo_copy(buf, "xyz", 4) == buf && !strcmp(buf, "xyz"), 1);
	check("gcc: long long result", (long)(demo_mul64(100000, 300000) / 1000000), 30000);
	check("vbcc: all", v_side(), 1);
	printf("LINKTEST END %d WRONG\n", bad);
	return 0;
}
