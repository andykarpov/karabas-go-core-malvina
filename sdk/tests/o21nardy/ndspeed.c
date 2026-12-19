/* О21.8 ndspeed: the nardy computer on the 68000, in a task of its own: turns at the normal and the strong level (the
 * same as on the PC: NDMOVE lines compared by run.sh), their time and the task's stack; what the window asks of the
 * rules (the dice thrown, which pieces may go). Built for the PC too (the NDMOVE lines only). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "ndcore.h"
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
static const struct { const char *fen; int a, b; } POS[] = {
	{ "w/24*12,22*1,19*1,13*1/24*12,22*1,20*1,8*1", 6, 5 },
	{ "w/24*10,21*1,19*1,13*1,9*1,8*1/24*12,19*1,11*1,6*1", 5, 2 },
	{ "w/24*7,23*1,22*1,20*2,19*1,16*1,13*1,8*1/24*7,23*1,22*1,21*1,18*1,17*2,13*1,9*1", 3, 3 },
	{ "w/24*5,23*1,22*2,14*4,11*1,6*2/24*4,22*1,21*1,20*2,19*1,16*1,15*2,13*1,9*1,6*1", 2, 2 },
	{ "w/24*4,22*1,17*1,15*1,13*1,10*1,9*1,7*1,6*2,5*2/24*2,23*2,20*3,15*1,14*1,13*1,11*1,9*1,8*1,7*1,6*1", 1, 1 },
	{ "w/22*2,16*1,15*1,13*2,11*1,9*3,8*1,7*2,2*2/16*4,15*3,13*2,9*1,8*1,7*1,6*2,5*1", 6, 4 },
	{ "w/17*1,9*1,8*1,7*1,6*1,5*3,4*1,3*2,2*2,1*2/24*6,23*1,3*4,2*3,1*1", 4, 4 },
	{ "w/4*9,3*1,2*3,1*1/9*1,8*1,6*1,5*3,4*2,3*1,2*3,1*3", 5, 3 },
};
static struct nd_game g;
static uint32_t mem[ND_MEM / 4];

static int32_t run(void *arg)
{
	static const struct { uint32_t budget; int noise; } L[3] = ND_LEVELS;
	(void)arg;
	uint32_t roll = 0, look = 0, t;
	for (int i = 0; i < (int)(sizeof POS / sizeof *POS); i++) {
		if (!nd_fen(&g, POS[i].fen)) return 1;
		t = now();
		nd_roll(&g, POS[i].a, POS[i].b);
		if (now() - t > roll) roll = now() - t;
		t = now();
		int n = 0;
		for (int q = 1; q < 25; q++) for (int d = 1; d < 7; d++) n += nd_can(&g, q, d) >= 0;
		if (now() - t > look) look = now() - t;
		say("NDMOVE steps %d: %d\n", i, n);
	}
	say("cost: the dice thrown: %lu us at most; all the pieces that may go: %lu us\n", (unsigned long)roll, (unsigned long)look);
	for (int lv = 1; lv < 3; lv++) {
		uint32_t sum = 0, all = 0, worst = 0;
		for (int i = 0; i < (int)(sizeof POS / sizeof *POS); i++) {
			struct nd_ask q = { L[lv].budget, L[lv].noise, 1, 0, mem };
			struct nd_answer r;
			char s[ND_TEXT] = "-";
			nd_fen(&g, POS[i].fen);
			nd_roll(&g, POS[i].a, POS[i].b);
			t = now();
			if (nd_think(&g, &q, &r)) nd_text(&r.t, s);
			t = (now() - t) / 1000;
			sum += t;
			all += r.looked;
			if (t > worst) worst = t;
			say("NDMOVE %d %d %s score %ld ways %d looked %lu\n", lv, i, s, (long)r.score, r.ways, (unsigned long)r.looked);
		}
		if (sum) say("cost: level %d: %lu positions in %lu ms = %lu a second, the longest turn %lu ms\n", lv, (unsigned long)all, (unsigned long)sum,
			(unsigned long)(all * 1000 / sum), (unsigned long)worst);
	}
	return 0;
}
#ifdef __MALVINA_OS
int32_t k_init_task(void *arg)
{
	(void)arg;
	struct mv_spawn sp = { sizeof sp, run, 0, 49152, -1, { 0, 0, 0 }, "nardy" };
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
	say("NDSPEED END %ld\n", (long)code);
	return 0;
}
#else
int main(void) { return run(0); }
#endif
