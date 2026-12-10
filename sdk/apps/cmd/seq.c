/* seq [FIRST [STEP]] LAST: the numbers from FIRST (1) by STEP (1) to LAST, a line each; fractions as written
 * (with the digits after '.' of FIRST and STEP, as GNU), no floating point error: counted in units of the last
 * digit of the three (О9.6а) */
#include <stdlib.h>
#include <string.h>
#include "cmd.h"

#define USAGE "seq [FIRST [STEP]] LAST"

static int num(const char *s, long long *v, int *dec)  /* "-1.25" -> -125, 2 decimals; 0 not a number */
{
	const char *p = s;
	int neg = 0, d = -1, any = 0;
	long long x = 0;
	if (*p == '-' || *p == '+') neg = *p++ == '-';
	for (; *p; p++) {
		if (*p == '.' && d < 0) { d = 0; continue; }
		if (*p < '0' || *p > '9' || x > 100000000000000LL) return 0;
		x = x * 10 + (*p - '0');
		any = 1;
		if (d >= 0) d++;
	}
	if (!any || d > 9) return 0;
	*v = neg ? -x : x;
	*dec = d < 0 ? 0 : d;
	return 1;
}
static long long scale(long long v, int from, int to) { while (from++ < to) v *= 10; return v; }

int main(int argc, char **argv)
{
	cmd_name = "seq";
	int i = 1;                              /* "-1" is a number here, not an option */
	if (i < argc && !strcmp(argv[i], "--")) i++;
	int n = argc - i;
	if (n < 1 || n > 3) cmd_usage(USAGE);
	long long v[3] = { 1, 1, 0 };
	int d[3] = { 0, 0, 0 }, at[3] = { 0, 1, 2 };
	if (n == 1) at[0] = -1, at[1] = -1, at[2] = 0;
	if (n == 2) at[0] = 0, at[1] = -1, at[2] = 1;
	for (int k = 0; k < 3; k++)
		if (at[k] >= 0 && !num(argv[i + at[k]], &v[k], &d[k])) { errs(argv[i + at[k]], "not a number"); cmd_usage(USAGE); }
	int dec = d[0] > d[1] ? d[0] : d[1];
	if (d[2] > dec) dec = d[2];
	for (int k = 0; k < 3; k++) v[k] = scale(v[k], d[k], dec);
	if (!v[1]) { errs(argv[i + at[1]], "a step of zero"); return 1; }
	int pd = d[0] > d[1] ? d[0] : d[1];   /* printed: FIRST's and STEP's digits (the values are exact in them) */
	long long p10 = 1, cut = 1;
	for (int k = 0; k < dec; k++) p10 *= 10;
	for (int k = pd; k < dec; k++) cut *= 10;
	for (long long x = v[0]; v[1] > 0 ? x <= v[2] : x >= v[2]; x += v[1]) {
		if (cmd_break()) cmd_stop();
		long long a = x < 0 ? -x : x;
		if (pd) outf("%s%lld.%0*lld\n", x < 0 ? "-" : "", a / p10, pd, a % p10 / cut);
		else if (dec) outf("%lld\n", x / p10);
		else outf("%lld\n", x);
	}
	out_flush();
	return 0;
}
