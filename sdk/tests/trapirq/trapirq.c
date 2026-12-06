/* trapirq: TRAP #0 from user mode against the TIMER interrupt at every phase (ts.S); run_soc.sh trapirq
 * runs it on TG68K (the emulator too). Board: a panic of the OS with a user stub's PC at SR 2600 (О5.8). */
#include <stdio.h>
#include <stdint.h>
unsigned long ts_run(unsigned long irqs);
extern volatile uint32_t ts_traps, ts_irqs, ts_super_irqs, ts_bad, ts_bad_pc, ts_loops, ts_regbad;
extern volatile uint16_t ts_bad_sr, ts_bad_kind;
int main(void)
{
	unsigned long n = ts_run(N);
	printf("interrupts %lu (from supervisor %lu), traps %lu, loops %lu\n", n, (unsigned long)ts_super_irqs,
	       (unsigned long)ts_traps, (unsigned long)ts_loops);
	printf("bad frames %lu, registers bad %lu\n", (unsigned long)ts_bad, (unsigned long)ts_regbad);
	if (ts_bad) printf("first bad: %s frame, SR %04x, PC %08lx\n", ts_bad_kind == 1 ? "trap" : "interrupt",
	                   ts_bad_sr, (unsigned long)ts_bad_pc);
	printf("TRAPIRQ %s\n", !ts_bad && !ts_regbad && ts_traps > n ? "OK" : "FAILED");
	return 0;
}
