/* О0 abitest: does code built by gcc (the SDK on the PC) and by vbcc (the compiler on the machine)
 * call each other right? Each line: what gcc sees, what it should be, ok / DIFF. The DIFF lines are
 * the rules of docs/OS-PLAN.md 3.3 (the ABI of the OS tables), not failures of the test. */
#include <stdio.h>
#include <stdarg.h>

struct two { long a, b; };
struct big { long a, b, c; };
char *tbl[4];
void *v_retp(void *p);
char *v_pick(int i);
long v_add3(long a, long b, long c);
short v_sh(short a, char b);
struct two v_mk(long a);
struct big v_mkb(long a);
long long v_add64(long long a, long long b);
long v_layout(void);
unsigned char v_uc(unsigned char a, signed char b);
long v_calls(void);
long v_heavy(long *p);
long heavy_regs_ok(long *p);                         /* abi_regs.S: v_heavy with d2-d7 / a2-a6 checked */

struct cl { char c; long l; short s; };
static char letter = 'A';
char *g_getp(void) { return &letter; }
long g_vsum(int n, ...) { va_list ap; long s = 0; va_start(ap, n); while (n--) s += va_arg(ap, long); va_end(ap); return s; }
long g_mix(char a, short b, long c, long long d) { return a + b * 2 + c * 3 + (long)d * 4 - 29; }
static long times10(long x) { return x * 10; }
long (*g_fn)(long) = times10;

/* the same code as v_heavy, built by gcc: the result to compare with */
static long g_heavy(long *p)
{
	long a = p[0], b = p[1], c = p[2], d = p[3], e = p[4], f = p[5], g = p[6], h = p[7];
	long *q = p + 1, *r = p + 2, *s = p + 3, *t = p + 4, *u = p + 5;
	long k;
	for (k = 0; k < 3; k++) { a += b ^ h; b += c ^ g; c += d ^ f; d += e ^ a; e += f; f += g; g += h; h += a;
		*q += *r; *r += *s; *s += *t; *t += *u; }
	return a + b + c + d + e + f + g + h + *q + *r + *s + *t + *u;
}

static int bad, known;
static void check(const char *what, long got, long want)
{
	printf("%-28s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "DIFF");
	if (got != want) bad++;
}
/* a difference the OS ABI rules exist for (docs/OS-PLAN.md 3.3): expected, not counted */
static void known_diff(const char *what, long got, long want, const char *rule)
{
	printf("%-28s %10ld %10ld  %s\n", what, got, want, got == want ? "ok (was a known DIFF?)" : rule);
	if (got == want) bad++; else known++;
}

int main(void)
{
	static char buf[8] = "xyz";
	static long h1[8] = { 1, 2, 3, 4, 5, 6, 7, 8 }, h2[8] = { 1, 2, 3, 4, 5, 6, 7, 8 }, h3[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
	tbl[2] = buf + 2;
	printf("%-28s %10s %10s\n", "gcc calls vbcc", "got", "want");
	check("pointer result (retp)", (long)((char *)v_retp(buf) - buf), 1);
	known_diff("pointer result (pick)", (long)(v_pick(2) - buf), 2, "known DIFF: rule 1, 3");
	check("3 longs", v_add3(1, 2, 3), 14);
	check("short, char args", v_sh(-300, 5), -305);
	check("unsigned / signed char", v_uc(250, -3), 247);
	struct two t = v_mk(7);
	check("struct 8 bytes result", t.a * 100 + t.b, 708);
	struct big b = v_mkb(4);
	known_diff("struct 12 bytes result", b.a * 100 + b.b * 10 + b.c, 456, "known DIFF: rule 2");
	check("long long", (long)(v_add64(0x100000000LL + 5, 0x2FFFFFFFFLL) >> 32), 4);
	check("long long low", (long)v_add64(0x100000000LL + 5, 0x2FFFFFFFFLL), 4);
	check("struct layout", v_layout(), sizeof(struct cl) * 100 + (long)__builtin_offsetof(struct cl, l) * 10 + (long)__builtin_offsetof(struct cl, s));
	printf("%-28s\n", "vbcc calls gcc");
	check("pointer, varargs, mix, fnptr", v_calls(), 650651);
	printf("%-28s\n", "registers");
	check("many live values", v_heavy(h1), g_heavy(h3));
	check("d2-d7/a2-a6 kept", heavy_regs_ok(h2), 1);
	printf("ABITEST END %d DIFF (%d known)\n", bad, known);
	return 0;
}
