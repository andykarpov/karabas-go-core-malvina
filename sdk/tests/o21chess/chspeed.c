/* О21.4 chspeed: the chess engine on the 68000, in a task of its own: perft, then the computer's moves by a budget of
 * nodes (the same moves as on the PC: CHMOVE lines compared by run.sh), their time and the task's stack. Built for the
 * PC too (the CHMOVE lines only). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "chesscore.h"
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
static const char *const POS[] = {
	"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
	"r1bqk1nr/pppp1ppp/2n5/2b1p3/2B1P3/5N2/PPPP1PPP/RNBQK2R w KQkq - 4 4",
	"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
	"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
	"2rr3k/pp3pp1/1nnqbN1p/3pN3/2pP4/2P3Q1/PPB4P/R4RK1 w - - 0 1",
	"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
	"8/7p/5k2/5p2/p1p2P2/Pr1pPK2/1P1R3P/8 b - - 0 1",
	"8/8/8/4k3/8/8/4R3/4K3 w - - 0 1",
};
#define TTBITS 12
static struct ch_game g;
static struct ch_tt tt[1 << TTBITS];

static int32_t run(void *arg)
{
	static const uint32_t B[3] = { 400, 2000, 8000 };
	(void)arg;
	uint32_t t = now();
	ch_init();
	say("cost: the tables %lu us\n", (unsigned long)(now() - t));
	ch_fen(&g, POS[2]);
	t = now();
	uint32_t n = ch_perft(&g, 2);
	say("cost: perft 2 of the busy position: %lu moves, %lu us\n", (unsigned long)n, (unsigned long)(now() - t));
	for (int b = 0; b < 3; b++) {
		uint32_t sum = 0, all = 0, worst = 0;
		for (int i = 0; i < (int)(sizeof POS / sizeof *POS); i++) {
			ch_fen(&g, POS[i]);
			memset(tt, 0, sizeof tt);
			struct ch_ask a = { B[b], 0, 0, 0, tt, TTBITS, 1, 0 };
			struct ch_answer r;
			char s[6] = "-";
			t = now();
			if (ch_think(&g, &a, &r)) ch_text(r.m, s);
			t = now() - t;
			sum += t / 1000;
			all += r.nodes;
			if (t / 1000 > worst) worst = t / 1000;
			say("CHMOVE %lu %d %s depth %d score %d nodes %lu\n", (unsigned long)B[b], i, s, r.depth, r.score, (unsigned long)r.nodes);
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
	struct mv_spawn sp = { sizeof sp, run, 0, 49152, -1, { 0, 0, 0 }, "chess" };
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
	say("CHSPEED END %ld\n", (long)code);
	return 0;
}
#else
int main(void) { return run(0); }
#endif
