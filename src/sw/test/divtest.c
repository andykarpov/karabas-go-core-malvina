/* 68000 multiply / divide helpers (libgcc68k.S) against host-made cases; prints OK / FAIL, then EOT. */
#include "../hw.h"
#include "../lib.h"
#include "divcases.h"

void irq_dispatch(int level) { (void)level; }
void exc_handler(uint32_t pc) { dbg_puts("exception "); dbg_hex(pc); SYS_DEBUG = 4; for (;;) ; }

/* volatile operands keep gcc from folding the operations */
static volatile uint32_t va, vb;

int main(void)
{
	int bad = 0, n = sizeof cases / sizeof *cases;
	for (int i = 0; i < n; i++) {
		va = cases[i][0]; vb = cases[i][1];
		uint32_t a = va, b = vb;
		uint32_t r[5] = { a * b, a / b, a % b, (uint32_t)((int32_t)a / (int32_t)b), (uint32_t)((int32_t)a % (int32_t)b) };
		for (int k = 0; k < 5; k++)
			if (r[k] != cases[i][2 + k]) {
				if (bad++ < 5) { dbg_puts("FAIL case "); dbg_dec((uint32_t)i); dbg_puts(" op "); dbg_dec((uint32_t)k); dbg_puts("\n"); }
			}
	}
	dbg_puts(bad ? "DIVTEST FAIL\n" : "DIVTEST OK ");
	if (!bad) { dbg_dec((uint32_t)n); dbg_puts(" cases\n"); }
	SYS_DEBUG = 4;
	return 0;
}
