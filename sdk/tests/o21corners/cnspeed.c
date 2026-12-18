/* О21.6 cnspeed: the corners engine on the 68000, in a task of its own: the moves of a position, then the computer's moves by a budget of
 * nodes (the same moves as on the PC: CNMOVE lines compared by run.sh), their time and the task's stack. Built for the
 * PC too (the CNMOVE lines only). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "cncore.h"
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
	{ CN_9, "Wa1,b1,c1,a2,b2,c2,a3,b3,c3:Bf6,g6,h6,f7,g7,h7,f8,g8,h8" },
	{ CN_9, "Wa3,b3,c3,c4,d4,d2,e3,b5,e5:Bf6,d6,f5,g4,e7,c6,h3,d8,f3:12" },
	{ CN_9, "Wf6,g6,h7,e6,f5,e7,g5,d6,h5:Bc3,b3,a2,d3,c4,d2,b4,e2,a4:30" },
	{ CN_12, "Wa1,b1,c1,d1,a2,b2,c2,d2,a3,b3,c3,d3:Be6,f6,g6,h6,e7,f7,g7,h7,e8,f8,g8,h8" },
	{ CN_12, "Wa3,b3,c3,d3,c4,d4,e4,d2,e3,b5,e5,b1:Bf6,d6,f5,g4,e7,c6,h3,d8,f3,g7,e6,h7:12" },
	{ CN_SLANT, "Wa1,b1,c1,a2,b2,c2,a3,b3,c3:Bf6,g6,h6,f7,g7,h7,f8,g8,h8" },
	{ CN_SLANT, "Wa3,b3,c3,c4,d4,d2,e3,b5,e5:Bf6,d6,f5,g4,e7,c6,h3,d8,f3:12" },
	{ CN_SLANT, "Wf6,g6,h7,e6,f5,e7,g5,d6,h5:Bc3,b3,a2,d3,c4,d2,b4,e2,a4:30" },
};
#define TTBITS 12
static struct cn_game g;
static struct cn_tt tt[1 << TTBITS];

static int32_t run(void *arg)
{
	static const uint32_t B[3] = { 400, 2000, 8000 };
	(void)arg;
	uint32_t t = now();
	cn_start(&g, CN_9);
	say("cost: the tables %lu us\n", (unsigned long)(now() - t));
	cn_fen(&g, POS[4].rules, POS[4].fen);
	t = now();
	static struct cn_move l[CN_MOVES];
	int n = 0;
	for (int i = 0; i < 100; i++) n = cn_legal(&g, l);
	say("cost: the moves of a position (%d of them), 100 times: %lu us\n", n, (unsigned long)(now() - t));
	for (int b = 0; b < 3; b++) {
		uint32_t sum = 0, all = 0, worst = 0;
		for (int i = 0; i < (int)(sizeof POS / sizeof *POS); i++) {
			cn_fen(&g, POS[i].rules, POS[i].fen);
			memset(tt, 0, sizeof tt);
			struct cn_ask a = { B[b], 0, 0, tt, TTBITS, 1, 0 };
			struct cn_answer r;
			char s[CN_TEXT] = "-";
			t = now();
			if (cn_think(&g, &a, &r)) cn_text(r.m, s);
			t = now() - t;
			sum += t / 1000;
			all += r.nodes;
			if (t / 1000 > worst) worst = t / 1000;
			say("CNMOVE %lu %d %s depth %d score %d nodes %lu\n", (unsigned long)B[b], i, s, r.depth, r.score, (unsigned long)r.nodes);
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
	struct mv_spawn sp = { sizeof sp, run, 0, 49152, -1, { 0, 0, 0 }, "corners" };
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
	say("CNSPEED END %ld\n", (long)code);
	return 0;
}
#else
int main(void) { return run(0); }
#endif
