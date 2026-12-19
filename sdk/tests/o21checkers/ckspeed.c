/* О21.5 ckspeed: the checkers engine on the 68000, in a task of its own: the moves of a position, then the computer's moves by a budget of
 * nodes (the same moves as on the PC: CKMOVE lines compared by run.sh), their time and the task's stack. Built for the
 * PC too (the CKMOVE lines only). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "ckcore.h"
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
	{ CK_RU, "W:Wa1,c1,e1,g1,b2,d2,f2,h2,a3,c3,e3,g3:Bb8,d8,f8,h8,a7,c7,e7,g7,b6,d6,f6,h6" },
	{ CK_RU, "W:Wa1,c1,e1,b2,d2,h2,c3,e3,d4,f4:Bb8,d8,h8,a7,c7,g7,b6,d6,f6,h6" },
	{ CK_RU, "W:WKc3,h2,a3:BKb8,a7,c7,h6" },
	{ CK_INT, "W:W31-50:B1-20" },
	{ CK_INT, "W:W25,27,28,30,32,33,34,35,37,38:B12,13,14,16,18,19,21,23,24,26" },
	{ CK_INT, "W:WK31,44,45,40:BK17,4,9,15,K2" },
	{ CK_EN, "B:W21-32:B1-12" },
	{ CK_EN, "W:W18,22,25,27,30,K6:B1,3,12,13,20,K29" },
};
#define TTBITS 12
static struct ck_game g;
static struct ck_tt tt[1 << TTBITS];

static int32_t run(void *arg)
{
	static const uint32_t B[3] = { 400, 2000, 8000 };
	(void)arg;
	uint32_t t = now();
	ck_start(&g, CK_INT);
	say("cost: the tables %lu us\n", (unsigned long)(now() - t));
	ck_fen(&g, CK_INT, POS[4].fen);
	t = now();
	static struct ck_move l[CK_MOVES];
	int n = 0;
	for (int i = 0; i < 100; i++) n = ck_legal(&g, l, 0);
	say("cost: the moves of a position (%d of them), 100 times: %lu us\n", n, (unsigned long)(now() - t));
	for (int b = 0; b < 3; b++) {
		uint32_t sum = 0, all = 0, worst = 0;
		for (int i = 0; i < (int)(sizeof POS / sizeof *POS); i++) {
			ck_fen(&g, POS[i].rules, POS[i].fen);
			memset(tt, 0, sizeof tt);
			struct ck_ask a = { B[b], 0, 0, tt, TTBITS, 1, 0 };
			struct ck_answer r;
			char s[CK_TEXT] = "-";
			t = now();
			if (ck_think(&g, &a, &r)) ck_text(&g, &r.m, 1, s, sizeof s);
			t = now() - t;
			sum += t / 1000;
			all += r.nodes;
			if (t / 1000 > worst) worst = t / 1000;
			say("CKMOVE %lu %d %s depth %d score %d nodes %lu\n", (unsigned long)B[b], i, s, r.depth, r.score, (unsigned long)r.nodes);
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
	struct mv_spawn sp = { sizeof sp, run, 0, 49152, -1, { 0, 0, 0 }, "checkers" };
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
	say("CKSPEED END %ld\n", (long)code);
	return 0;
}
#else
int main(void) { return run(0); }
#endif
