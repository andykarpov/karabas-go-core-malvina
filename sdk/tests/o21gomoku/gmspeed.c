/* О21.7 gmspeed: the gomoku engine on the 68000, in a task of its own: a position set up, then the computer's moves by a budget of
 * nodes (the same moves as on the PC: GMMOVE lines compared by run.sh), their time and the task's stack. Built for the
 * PC too (the GMMOVE lines only). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "gmcore.h"
#ifdef __MALVINA_OS
#include "exec.h"
void __mv_kdebug(const char *s);
static uint32_t now(void) { return (uint32_t)mv_time_us(); }
#else
static void __mv_kdebug(const char *s) { fputs(s, stdout); }
static uint32_t now(void) { return 0; }
#endif

static void say(const char *f, ...)
{
	char b[200];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static const struct { int rules; const char *fen; } POS[] = {
	{ GM_FREE, "h8" },
	{ GM_FREE, "h8,i9,i7,g9" },
	{ GM_FREE, "h8,i9,i7,g9,h9,h10,j8,f8,i11,e7,d6,i8,h6,k9,h7,h5,g5,f4" },
	{ GM_EXACT, "h8,g9,h10,h9,i9,j8,g7,j10,f6,e5,j9,k9,l8,l10" },
	{ GM_RENJU, "h8,h9,i8,g7,j9,k10,j10,f9,g6,e5,f6,l7" },
	{ GM_RENJU, "h8,i9,g7,f6,h9,h7,g8,i8,g9,g10,i10,f8,f9" },
};
#define TTBITS 12
static struct gm_game g;
static struct gm_tt tt[1 << TTBITS];

static int32_t run(void *arg)
{
	static const uint32_t B[3] = { 400, 1500, 8000 };
	(void)arg;
	uint32_t t = now();
	gm_fen(&g, POS[2].rules, POS[2].fen);
	gm_eval(&g);
	say("cost: a position set up, the shapes looked for the first time: %lu us\n", (unsigned long)(now() - t));
	t = now();
	gm_eval(&g);
	say("cost: the same again: %lu us\n", (unsigned long)(now() - t));
	gm_fen(&g, POS[4].rules, POS[4].fen);
	t = now();
	int n = 0;
	for (int q = 17; q < 256; q++) n += gm_legal(&g, q);
	say("cost: renju, the points black may take (%d of them): %lu us\n", n, (unsigned long)(now() - t));
	for (int b = 0; b < 3; b++) {
		uint32_t sum = 0, all = 0, worst = 0;
		for (int i = 0; i < (int)(sizeof POS / sizeof *POS); i++) {
			gm_fen(&g, POS[i].rules, POS[i].fen);
			memset(tt, 0, sizeof tt);
			struct gm_ask a = { B[b], 0, 0, b == 2 ? 8 : 0, tt, TTBITS, 1, 0 };
			struct gm_answer r;
			char s[GM_TEXT] = "-";
			t = now();
			if (gm_think(&g, &a, &r)) gm_text(r.m, s);
			t = now() - t;
			sum += t / 1000;
			all += r.nodes;
			if (t / 1000 > worst) worst = t / 1000;
			say("GMMOVE %lu %d %s depth %d score %d nodes %lu\n", (unsigned long)B[b], i, s, r.depth, r.score, (unsigned long)r.nodes);
		}
		if (sum) say("cost: budget %lu: %lu nodes in %lu ms = %lu nodes / s, the longest move %lu ms\n", (unsigned long)B[b],
			(unsigned long)all, (unsigned long)sum, (unsigned long)(all * 1000 / sum), (unsigned long)worst);
	}
	return 0;
}
#ifdef __MALVINA_OS
int32_t k_init_task(void *arg)
{
	(void)arg;
	struct mv_spawn sp = { sizeof sp, run, 0, 49152, -1, { 0, 0, 0 }, "gomoku" };
	struct mv_task_info ti = { sizeof ti };
	int32_t code = -1;
	mv_tid_t t = mv_task_spawn(&sp);
	uint32_t used = 0;
	while (mv_task_info(t, &ti) >= 0 && ti.state != MV_TASK_DONE) {
		if (ti.stack_used > used) used = ti.stack_used;
		mv_sleep_us(200000);
	}
	say("cost: the stack %lu of %lu\n", (unsigned long)used, (unsigned long)sp.stack_size);
	mv_task_wait(t, &code, 1000000);
	say("GMSPEED END %ld\n", (long)code);
	return 0;
}
#else
int main(void) { return run(0); }
#endif
