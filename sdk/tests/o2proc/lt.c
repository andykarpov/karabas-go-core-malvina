/* О2 o2proc: the full table of c from a program, built by gcc (lt) and by vbcc (ltv) from this source.
 * Corners of libc through their slots: struct results in d0:d1 (div / ldiv), callbacks (qsort,
 * bsearch, tsearch), data slots (ctype, unctrl, FE_DFL_ENV), the static part (getopt, lgamma's
 * signgam, lldiv), the time zone of the system (TZ of the process), the environment of the process,
 * the clock calls of os/libc, FILEs in memory, regex, wide strings, setjmp / longjmp.
 * Run with TZ=MSK-3 and LT=hello in its environment. The code: the number of failed checks (stderr
 * names them). */
#ifdef __VBCC__
#include "vbcc_pre.h"
#endif
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <errno.h>
#include <setjmp.h>
#include <search.h>
#include <regex.h>
#include <wchar.h>
#include <fenv.h>
#include <unctrl.h>
#include <getopt.h>
#include <malloc.h>
#include <inttypes.h>
#include <unistd.h>
#include "exec.h"

static int bad;
static void ok(const char *what, int good)
{
	if (!good) { fprintf(stderr, "lt FAIL %s\n", what); bad++; }
}

static int cmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
static int scmp(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }
static jmp_buf jb;
static void jump(int v) { longjmp(jb, v); }

int main(int argc, char **argv)
{
	(void)argc; (void)argv;
	/* struct results of 8 bytes: d0:d1 */
	div_t d = div(17, 5);
	ok("div", d.quot == 3 && d.rem == 2);
	ldiv_t ld = ldiv(-17L, 5L);
	ok("ldiv", ld.quot == -3 && ld.rem == -2);
	lldiv_t lld = lldiv(100000000000LL, 7LL);               /* the static part */
	ok("lldiv", lld.quot == 14285714285LL && lld.rem == 5);
	/* callbacks */
	int v[6] = { 5, 3, 9, 1, 7, 2 };
	qsort(v, 6, sizeof v[0], cmp);
	ok("qsort", v[0] == 1 && v[1] == 2 && v[5] == 9);
	int key = 7;
	int *hit = bsearch(&key, v, 6, sizeof v[0], cmp);
	ok("bsearch", hit && hit - v == 4);
	void *root = 0;
	static char words[3][6] = { "pear", "fig", "plum" };
	for (int i = 0; i < 3; i++) tsearch(words[i], &root, scmp);
	ok("tsearch / tfind", tfind("fig", &root, scmp) != 0 && tfind("kiwi", &root, scmp) == 0);
	/* data slots: ctype, unctrl, FE_DFL_ENV */
	ok("ctype", isalpha('a') && !isalpha('5') && isdigit('5') && isspace(' ') && toupper('q') == 'Q');
	ok("unctrl", !strcmp(unctrl(1), "^A"));
	ok("fesetenv(FE_DFL_ENV)", fesetenv(FE_DFL_ENV) == 0);
	/* numbers */
	int n = 0;
	double x = 0;
	char w[8] = "";
	ok("sscanf", sscanf("12 3.5 abc", "%d %lf %7s", &n, &x, w) == 3 && n == 12 && x == 3.5 && !strcmp(w, "abc"));
	ok("strtod", strtod("2.5e3", 0) == 2500.0);
	char b[64];
	snprintf(b, sizeof b, "%.3f %lld %s", 3.14159, 123456789012LL, "z");
	ok("snprintf", !strcmp(b, "3.142 123456789012 z"));
	ok("sqrt / pow / floor", fabs(sqrt(2.0) - 1.41421356) < 1e-6 && pow(2.0, 10.0) == 1024.0 && floor(-1.5) == -2.0);
	ok("lgamma + signgam", fabs(lgamma(5.0) - log(24.0)) < 1e-9 && signgam == 1);
	lgamma(-0.5);
	ok("signgam -1", signgam == -1);
	/* float and the tests of a double / float (vbcc: _ieeecmpl, _ieeetstd, _ieeetstl) */
	volatile float f4 = 4.0f, fz = 0.0f, fh = 0.5f;
	volatile double dz = 0.0, dh = 0.5;
	ok("sqrtf / strtof", sqrtf(f4) == 2.0f && strtof("1.5", 0) == 1.5f && f4 > fh && !(f4 < fh));
	ok("if (double) / if (float)", !dz && dh && !fz && fh);
	/* 64-bit arithmetic (vbcc: __mulint64, __divuint64 ... through libgcc) */
	volatile unsigned long long ua = 0x0123456789ABCDEFULL, ub = 0x12345ULL;
	volatile long long sa = -0x0123456789ABCDEFLL, sb = 0x12345LL;
	ok("u64 / % << >> *", ua / ub == 0x100005b0020ULL && ua % ub == 0x654fULL && (ua << 5) == 0x2468acf13579bde0ULL &&
	   (ua >> 3) == 0x2468acf13579bdULL && ua * ub == 0x6666666666652e6bULL);
	ok("s64 / % >>", sa / sb == -1099517591584LL && sa % sb == -25935LL && (unsigned long long)(sa >> 4) == 0xffedcba987654321ULL);
	/* getopt: the static part, the program's own optind */
	char *av[] = { "lt", "-a", "-b", "val", "rest", 0 };
	int fa = 0, c;
	char *fb = 0;
	optind = 1;
	while ((c = getopt(5, av, "ab:")) != -1) {
		if (c == 'a') fa = 1;
		else if (c == 'b') fb = optarg;
	}
	ok("getopt", fa && fb && !strcmp(fb, "val") && optind == 4);
	/* time: the zone of the system from TZ of the process */
	time_t t = 365 * 86400;
	strftime(b, sizeof b, "%Y-%m-%d %H", gmtime(&t));
	ok("gmtime / strftime", !strcmp(b, "1971-01-01 00"));
	struct tm *lt = localtime(&t);
	ok("localtime in TZ=MSK-3", lt && lt->tm_hour == 3);
	struct tm tm = { 0 };
	tm.tm_year = 71; tm.tm_mday = 1; tm.tm_hour = 3;
	ok("mktime in TZ=MSK-3", mktime(&tm) == t);
	/* the environment of the process */
	ok("getenv", getenv("LT") && !strcmp(getenv("LT"), "hello") && !getenv("NOPE"));
	ok("getpid = the process", getpid() == (pid_t)mv_task_self());
	/* the clock calls */
	time_t now = time(0);
	ok("time = the RTC", now == (time_t)mv_clock() || now + 1 == (time_t)mv_clock());
	uint64_t t0 = mv_time_us();
	struct timespec ts = { 0, 30000000 };
	ok("nanosleep 30 ms", nanosleep(&ts, 0) == 0 && mv_time_us() - t0 >= 30000);
	volatile unsigned long spin = 0;
	for (unsigned long i = 0; i < 20000; i++) spin += i;
	ok("clock", clock() > 0);
	ok("ffs", ffs(0) == 0 && ffs(8) == 4);
	/* the heap */
	char *m = malloc(10);
	ok("malloc_usable_size", m && malloc_usable_size(m) >= 10);
	free(m);
	char *s = strdup("a,b,c"), *save = 0;
	ok("strdup / strtok_r", s && !strcmp(strtok_r(s, ",", &save), "a") && !strcmp(strtok_r(0, ",", &save), "b"));
	free(s);
	/* errno through the table */
	errno = 0;
	strtol("99999999999", 0, 10);
	ok("errno ERANGE", errno == ERANGE && strlen(strerror(ENOENT)) > 0);
	/* FILEs in memory */
	char mem[32] = "";
	FILE *f = fmemopen(mem, sizeof mem, "w+");
	ok("fmemopen", f != 0);
	if (f) {
		fprintf(f, "line %d\n", 42);
		rewind(f);
		char got[16] = "";
		ok("fprintf / fgets", fgets(got, sizeof got, f) && !strcmp(got, "line 42\n"));
		fclose(f);
	}
	/* regex, wide strings */
	regex_t re;
	ok("regcomp / regexec", regcomp(&re, "^a.c$", REG_NOSUB) == 0 && regexec(&re, "abc", 0, 0, 0) == 0 && regexec(&re, "abd", 0, 0, 0) != 0);
	regfree(&re);
	wchar_t ws[8];
	ok("mbstowcs / wcslen", mbstowcs(ws, "hello", 8) == 5 && wcslen(ws) == 5);
	/* setjmp / longjmp through the library */
	volatile int back = 0;
	int r = setjmp(jb);
	if (!r) { back = 1; jump(7); }
	ok("setjmp / longjmp", r == 7 && back == 1);
	printf("lt: %d failed\n", bad);
	return bad;
}
