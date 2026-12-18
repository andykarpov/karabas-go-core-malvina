/* О21.9 ttspeed: the engine of noughts and crosses on the 68000, in a task of its own: a position set up, then the computer's moves by a budget of
 * nodes (the same moves as on the PC: TTMOVE lines compared by run.sh), their time and the task's stack. Built for the
 * PC too (the TTMOVE lines only). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "ttcore.h"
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
	{ TT_PLAIN, "b2" },
	{ TT_PLAIN, "a3,b2" },
	{ TT_VANISH, "b2" },
	{ TT_VANISH, "a3,b2,c1,a1,c3,b3" },
	{ TT_NINE, "e5" },
	{ TT_NINE, "a4,a2,c4,h1,d2,b4,d1,c1,i2,i4,g2,c6,i8,h4,d3,a7" },
	{ TT_NINE, "a4,a2,c4,h1,d2,b4,d1,c1,i2,i4,g2,c6,i8,h4,d3,a7,a3,a9,a8,a5,b5,d6,b7,g4,a1,c2,h2,e4,a6,b8" },
};
#define TTBITS 12
static struct tt_game g;
static struct tt_tt tt[1 << TTBITS];

static int32_t run(void *arg)
{
	static const struct tt_level L[3] = TT_LEVELS;
	(void)arg;
	for (int b = 0; b < 3; b++) {
		uint32_t sum = 0, all = 0, worst = 0;
		for (int i = 0; i < (int)(sizeof POS / sizeof *POS); i++) {
			if (!tt_fen(&g, POS[i].rules, POS[i].fen)) say("TTMOVE wrong position %d\n", i);
			struct tt_ask a = { L[b].nodes, L[b].depth[g.rules], L[b].noise[g.rules], tt, TTBITS, 1, 0 };
			struct tt_answer r;
			char s[TT_TEXT] = "-";
			uint32_t t = now();
			if (tt_think(&g, &a, &r)) tt_text(g.rules, r.m, s);
			t = now() - t;
			sum += t / 1000;
			all += r.nodes;
			if (t / 1000 > worst) worst = t / 1000;
			say("TTMOVE %d %d %s depth %d score %d nodes %lu\n", b, i, s, r.depth, r.score, (unsigned long)r.nodes);
		}
		if (sum) say("cost: level %d: %lu nodes in %lu ms = %lu nodes / s, the longest move %lu ms\n", b,
			(unsigned long)all, (unsigned long)sum, (unsigned long)(all * 1000 / sum), (unsigned long)worst);
	}
	return 0;
}
#ifdef __MALVINA_OS
int32_t k_init_task(void *arg)
{
	(void)arg;
	struct mv_spawn sp = { sizeof sp, run, 0, 49152, -1, { 0, 0, 0 }, "tictac" };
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
	say("TTSPEED END %ld\n", (long)code);
	return 0;
}
#else
int main(void) { return run(0); }
#endif
