/* О0 swtest: two user-mode tasks switched by the TIMER interrupt (the core of the preemptive kernel).
 * Each task checks its registers, USP and the S bit in a loop; the interrupt saves / restores the
 * whole context (d0-d7, a0-a6, USP, PC, SR). Then the idle of the kernel: stop #$2000 woken by TIMER.
 * run_soc.sh sw runs it on TG68K. */
#include <stdio.h>
#include <stdint.h>

unsigned long sw_run(unsigned long switches);
unsigned long stop_run(unsigned long n);
extern volatile uint32_t stop_irqs, stop_bad;
extern volatile uint32_t task_rec[4], sw_count, sw_user_sr_bad, sw_frame_s;

int main(void)
{
	unsigned long n = sw_run(200);
	printf("switches %lu\n", n);
	for (int t = 0; t < 2; t++)
		printf("task %d: loops %s, register / stack errors %lu\n", t,
		       task_rec[t * 2] > 100 ? "> 100" : "FEW", (unsigned long)task_rec[t * 2 + 1]);
	printf("S bit seen in user mode %lu, interrupted in supervisor %lu\n",
	       (unsigned long)sw_user_sr_bad, (unsigned long)sw_frame_s);
	int ok = n == 200 && task_rec[0] > 100 && task_rec[2] > 100 && !task_rec[1] && !task_rec[3] && !sw_user_sr_bad && !sw_frame_s;
	/* the idle task of the kernel: stop #$2000 in supervisor, woken by TIMER */
	uint32_t t0 = *(volatile uint32_t *)0xE00010;
	unsigned long w = stop_run(50);
	uint32_t us = *(volatile uint32_t *)0xE00010 - t0;
	printf("stop: wake-ups %lu, interrupts %lu, without interrupt %lu, %s\n", w, (unsigned long)stop_irqs,
	       (unsigned long)stop_bad, us >= 50 * 200 - 400 && us < 50 * 200 + 2000 ? "time ok" : "time WRONG");
	ok = ok && w == 50 && stop_irqs == 50 && !stop_bad && us >= 50 * 200 - 400 && us < 50 * 200 + 2000;
	printf("SWTEST %s\n", ok ? "OK" : "FAILED");
	return 0;
}
