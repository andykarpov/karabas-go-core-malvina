/* О2 o2proc: the libc state of a process (os/libc), built by gcc and by vbcc from this source.
 * argv[1] = the case, argv[2] = a tag:
 *   line T    "T1 ", 30 ms, "T2\n" on stdout: two at once must give two whole lines (their own buffers)
 *   nonl T    "T: no newline" left in stdout's buffer, atexit writes "[atexit T]" to stderr (unbuffered),
 *             then exit flushes stdout: code 7
 *   thread T  a thread mallocs 1000 bytes (from a chunk of the heap) and 6000 (a block of the OS of its
 *             own) and ends; both stay (the process owns them): a new 20000 bytes do not overlap them,
 *             their bytes are kept; realloc keeps the bytes; code 0 = ok
 *   texit T   a thread calls exit(57): the whole process ends with 57 (main would return 1)
 *   neg T     main returns -1: exit() gives the code as POSIX, -1 & 0xFF = 255 (not a crash)
 *   errno T   the first touch of stderr keeps errno: code 0
 *   heap T    200 random malloc / calloc / realloc / free, every byte checked (the 68000's sizes): 0 */
#ifdef __VBCC__
#include "vbcc_pre.h"                    /* what gcc predefines and picolibc headers need */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "exec.h"

static const char *tag;
static mv_tid_t me;                       /* the first task of this process (main) */
static void bye(void)                     /* unbuffered: before the flush */
{
	if (mv_task_self() != me) fprintf(stderr, "\n[atexit %s run by a foreign task]\n", tag);
	else fprintf(stderr, "\n[atexit %s]\n", tag);
}

#define N 64
static unsigned char *hp[N];
static unsigned long hl[N];
static unsigned char ht[N];
static unsigned long seed = 4321;
static unsigned long rnd(void) { seed = seed * 1103515245ul + 12345ul; return (seed >> 8) & 0xFFFFFF; }
static int hok(int i, unsigned long n)
{
	unsigned long k;
	for (k = 0; k < n; k++) if (hp[i][k] != (unsigned char)(ht[i] + k * 13)) return 0;
	return 1;
}
static void hfill(int i) { unsigned long k; for (k = 0; k < hl[i]; k++) hp[i][k] = (unsigned char)(ht[i] + k * 13); }
static int heap(void)
{
	int step, i;
	for (step = 0; step < 200; step++) {
		unsigned long n = (rnd() % 8 == 0) ? rnd() % 6000 : rnd() % 200;
		unsigned char *q;
		i = (int)(rnd() % N);
		if (!hp[i]) {
			hp[i] = (rnd() & 1) ? malloc(n) : calloc(1, n);
			if (!hp[i] || ((unsigned long)hp[i] & 3)) return 10;
			hl[i] = n; ht[i] = (unsigned char)rnd(); hfill(i);
		} else if (rnd() % 3 == 0) {
			if (!hok(i, hl[i])) return 11;
			q = realloc(hp[i], n);
			if (!q) return 12;
			hp[i] = q;
			if (!hok(i, hl[i] < n ? hl[i] : n)) return 13;
			hl[i] = n; hfill(i);
		} else {
			if (!hok(i, hl[i])) return 14;
			free(hp[i]); hp[i] = 0;
		}
	}
	for (i = 0; i < N; i++) if (hp[i]) { if (!hok(i, hl[i])) return 15; free(hp[i]); }
	return 0;
}

static unsigned char *volatile block[2];
static const int bsize[2] = { 1000, 6000 };
static int32_t grab(void *arg)
{
	int i, k;
	(void)arg;
	for (k = 0; k < 2; k++) {
		unsigned char *p = malloc(bsize[k]);
		if (!p) return 1;
		for (i = 0; i < bsize[k]; i++) p[i] = (unsigned char)(i * 7 + k);
		block[k] = p;
	}
	return 0;
}
static int kept(unsigned char *p, int n, int k)
{
	int i;
	for (i = 0; i < n; i++) if (p[i] != (unsigned char)(i * 7 + k)) return 0;
	return 1;
}
static int32_t quit(void *arg) { (void)arg; exit(57); return 0; }

static mv_tid_t thread(int32_t (*fn)(void *))
{
	struct mv_spawn sp;
	memset(&sp, 0, sizeof sp);
	sp.size = sizeof sp;
	sp.entry = fn;
	sp.name = "sio thread";
	return mv_task_spawn(&sp);
}

int main(int argc, char **argv)
{
	int i;
	if (argc < 3) return 1;
	tag = argv[2];
	me = mv_task_self();
	if (!strcmp(argv[1], "errno")) {
		errno = 5;
		fputs("", stderr);                 /* makes the three FILEs of the process */
		return errno == 5 ? 0 : 1;
	}
	if (!strcmp(argv[1], "heap")) return heap();
	if (!strcmp(argv[1], "line")) {
		printf("%s1 ", tag);
		mv_sleep_us(30000);
		printf("%s2\n", tag);
		return 0;
	}
	if (!strcmp(argv[1], "nonl")) {
		atexit(bye);
		printf("%s: no newline", tag);
		mv_sleep_us(30000);
		return 7;
	}
	if (!strcmp(argv[1], "thread")) {
		unsigned char *q, *r;
		mv_tid_t t = thread(grab);
		if (t < 0 || mv_task_wait(t, 0, 1000000) < 0 || !block[0] || !block[1]) return 2;
		q = malloc(20000);                 /* memory freed with the thread would come back here */
		if (!q) return 3;
		memset(q, 0x55, 20000);
		for (i = 0; i < 2; i++) {
			if (q + 20000 > block[i] && q < block[i] + bsize[i]) return 4;
			if (!kept(block[i], bsize[i], i)) return 5;
		}
		r = realloc(block[0], 3000);       /* a small block moves into a bigger one */
		if (!r || !kept(r, 1000, 0)) return 6;
		block[1] = realloc(block[1], 12000);   /* an own block of the OS grows */
		if (!block[1] || !kept(block[1], 6000, 1)) return 7;
		free(r);
		free(block[1]);
		free(q);
		return 0;
	}
	if (!strcmp(argv[1], "neg")) return -1;
	if (!strcmp(argv[1], "texit")) {
		thread(quit);
		mv_sleep_us(500000);
		return 1;
	}
	return 1;
}
