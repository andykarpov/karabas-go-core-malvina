/* О0 linktest: the vbcc half of the program: the same header, the same import symbols */
#include "demo.h"
long v_times3(long x) { return x * 3; }
static const char *v_pm1 = demo_table - 1;
static long v_strcmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a - *b; }
long v_side(void)
{
	char buf[4];
	long ok = 1;
	if (demo_add(1, 2) != 3) ok = 0;
	if (v_strcmp(demo_name(), "demo") != 0) ok = 0;            /* a pointer from the library: d0 */
	if (demo_apply(v_times3, 2) != 7) ok = 0;
	if (demo_table[15] != 'F') ok = 0;
	if (demo_copy(buf, "ab", 3) != buf || buf[1] != 'b') ok = 0;
	if (v_pm1[1] != '0' || demo_big[4095] != 'c' || demo_far(1) != 301) ok = 0;
	return ok;
}
