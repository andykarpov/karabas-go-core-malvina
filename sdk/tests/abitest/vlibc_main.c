/* О0 vlibctest: gcc calls the vbcc half (vlibc.c), which uses picolibc */
#include <stdio.h>
#include <string.h>

long v_vsum(int n, ...);
long v_vmix(const char *fmt, ...);
long v_div(long a, long b);
unsigned long v_udiv(unsigned long a, unsigned long b);
double v_dadd(double a, double b);
int v_print(char *buf, unsigned long size);

static int bad;
static void check(const char *what, long got, long want)
{
	printf("%-30s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}

int main(void)
{
	char buf[64];
	check("varargs long", v_vsum(4, 1L, 20L, 300L, 4000L), 4321);
	check("varargs int, ll, double, str", v_vmix("iLds", 5, 0x700000000LL, 2.5, "abc"), 5 + 7 + 25 + 3);
	check("_divs / _mods", v_div(-17, 5), -3002);
	check("_divu", (long)v_udiv(4000000000UL, 3), 1333333333);
	check("double helpers", (long)(v_dadd(1.5, 2.25) * 100), 600);
	int n = v_print(buf, sizeof buf);
	printf("vbcc snprintf: \"%s\"\n", buf);
	check("snprintf ll / double / str", strcmp(buf, "1234567890123 3.250 str x -42") == 0 && n == 29, 1);
	printf("VLIBCTEST END %d WRONG\n", bad);
	return 0;
}
