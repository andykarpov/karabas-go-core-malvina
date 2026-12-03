/* О0: exceptions and user mode on TG68K = the emulator (Musashi 68000)? The OS runs programs in user
 * mode and takes a task down on an exception, so the frames must be known. Each test runs a few
 * instructions (user or supervisor), the exception is caught and printed: vector, frame, USP.
 * run_soc.sh exc compares the TG68K output with the emulator's line by line. */
#include <stdio.h>
#include <stdint.h>
#include "mv/hw.h"

int trial(void (*fn)(void), int user);
void exc_install(void);
extern uint16_t exc_frame[8], exc_vec, irq_sr;
extern uint32_t exc_usp;
extern volatile uint32_t irq_count;

#define T(name, body) static void name(void) { __asm__ volatile(body ::: "d0", "d1", "a0", "a1", "memory", "cc"); }
T(t_trap0,   "trap #0")
T(t_trap1,   "moveq #5,%%d0\n\ttrap #1")
T(t_priv_sr, "move.w #0x2000,%%sr")
T(t_priv_stop, "stop #0x2000")
T(t_priv_usp, "move.l %%usp,%%a0")
T(t_priv_rte, "rte")
T(t_priv_reset, "reset")
T(t_sr_read, "move.w %%sr,%%d0")              /* 68000: allowed in user mode (privileged from 68010) */
T(t_ccr_write, "move.w #0x1f,%%ccr")
T(t_illegal, "illegal")
T(t_linea,   ".short 0xA123")
T(t_linef,   ".short 0xF123")
T(t_div0,    "moveq #0,%%d1\n\tmoveq #7,%%d0\n\tdivu.w %%d1,%%d0")
T(t_divs0,   "moveq #0,%%d1\n\tmoveq #7,%%d0\n\tdivs.w %%d1,%%d0")
T(t_chk,     "moveq #10,%%d0\n\tmoveq #5,%%d1\n\tchk.w %%d1,%%d0")
T(t_trapv,   "move.w #2,%%ccr\n\ttrapv")
T(t_odd_rd,  "lea 0x20001,%%a0\n\tmove.w (%%a0),%%d0")
T(t_odd_wr,  "lea 0x20001,%%a0\n\tmove.l %%d0,(%%a0)")
T(t_odd_jmp, "lea 0x20001,%%a0\n\tjmp (%%a0)")
T(t_trace,   "move.w %%sr,%%d0\n\tor.w #0x8000,%%d0\n\tmove.w %%d0,%%sr\n\tnop\n\tnop")
T(t_nothing, "nop")
/* user mode with interrupts on: the TIMER interrupt comes from user mode and returns there */
static void t_irq(void)
{
	__asm__ volatile("andi.w #0xF8FF,%%sr" ::: "cc");    /* user may change only CCR: privilege violation expected */
}
static void t_irq_wait(void) { uint32_t c = irq_count; while (irq_count == c) ; }

struct test { const char *name; void (*fn)(void); int user; };
static const struct test tests[] = {
	{ "trap0 user", t_trap0, 1 }, { "trap1 super", t_trap1, 0 },
	{ "move sr user", t_priv_sr, 1 }, { "stop user", t_priv_stop, 1 }, { "move usp user", t_priv_usp, 1 },
	{ "rte user", t_priv_rte, 1 }, { "reset user", t_priv_reset, 1 },
	{ "read sr user", t_sr_read, 1 }, { "write ccr user", t_ccr_write, 1 }, { "irq mask user", t_irq, 1 },
	{ "illegal user", t_illegal, 1 }, { "illegal super", t_illegal, 0 },
	{ "line-a user", t_linea, 1 }, { "line-f user", t_linef, 1 },
	{ "divu 0 user", t_div0, 1 }, { "divs 0 super", t_divs0, 0 },
	{ "chk user", t_chk, 1 }, { "trapv user", t_trapv, 1 },
	{ "odd read user", t_odd_rd, 1 }, { "odd write super", t_odd_wr, 0 }, { "odd jmp user", t_odd_jmp, 1 },
	{ "trace super", t_trace, 0 }, { "nothing user", t_nothing, 1 }, { "nothing super", t_nothing, 0 },
};

static uint32_t fn_off(void (*fn)(void), uint32_t pc) { return pc - (uint32_t)fn; }

int main(void)
{
	exc_install();
	for (unsigned i = 0; i < sizeof tests / sizeof tests[0]; i++) {
		const struct test *t = &tests[i];
		for (int k = 0; k < 8; k++) exc_frame[k] = 0;
		int v = trial(t->fn, t->user);
		/* short frame: SR, PC; group 0 (2, 3): access word, address, IR, SR, PC */
		int g0 = v == 2 || v == 3;
		uint16_t sr = g0 ? exc_frame[4] : exc_frame[0];
		uint32_t pc = g0 ? (uint32_t)exc_frame[5] << 16 | exc_frame[6] : (uint32_t)exc_frame[1] << 16 | exc_frame[2];
		printf("%-16s vec %2d  sr %04x  pc fn+%ld", t->name, v, sr, (long)fn_off(t->fn, pc));
		if (g0) printf("  access %04x addr %08lx ir %04x", exc_frame[0], (unsigned long)((uint32_t)exc_frame[1] << 16 | exc_frame[2]), exc_frame[3]);
		printf("\n");
	}
	/* what an odd word / long access does (no address error on TG68K: the OS cannot catch it) */
	volatile uint8_t *m = (volatile uint8_t *)0x20000;
	for (int k = 0; k < 8; k++) m[k] = (uint8_t)(0x11 * (k + 1));
	uint16_t w = *(volatile uint16_t *)0x20001;
	uint32_t l = *(volatile uint32_t *)0x20001;
	printf("odd read         word %04x long %08lx  (memory 11 22 33 44 55 66 77 88)\n", w, (unsigned long)l);
	*(volatile uint16_t *)0x20001 = 0xAABB;
	printf("odd write word   ");
	for (int k = 0; k < 6; k++) printf("%02x ", m[k]);
	for (int k = 0; k < 8; k++) m[k] = (uint8_t)(0x11 * (k + 1));
	*(volatile uint32_t *)0x20001 = 0xAABBCCDD;
	printf(" long ");
	for (int k = 0; k < 8; k++) printf("%02x ", m[k]);
	printf("\n");
	/* an unmapped address: what a read gives (the OS has no bus error to catch it) */
	printf("unmapped read    400000: %04x  500000: %08lx  E0F000: %04x\n", *(volatile uint16_t *)0x400000,
	       (unsigned long)*(volatile uint32_t *)0x500000, *(volatile uint16_t *)0xE0F000);
	/* an interrupt taken in user mode: frame SR has S = 0, RTE goes back to user mode */
	irq_count = 0;
	SYS_IRQ_STAT = 0x3F;
	SYS_IRQ_MASK = 0x10;
	SYS_TIMER = 1000;
	int v = trial(t_irq_wait, 2);
	SYS_TIMER = 0; SYS_IRQ_MASK = 0;
	printf("irq in user      vec %2d  frame sr %04x (S %s)\n", v, irq_sr, irq_sr & 0x2000 ? "1: WRONG" : "0");
	printf("EXCTEST END\n");
	return 0;
}
