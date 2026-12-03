// Ф2.1: the Ф0 loop benchmark (bench.S) on the Verilog netlist of TG68K (Verilator), the bus of tb_cpu.vhd:
// clkena when busstate = 01 (no bus cycle), skipFetch, or after WAIT clocks; data_in from the address at once.
// Usage: tb_cpu_v bench.hex WAIT   -> the MARK lines, same format as the GHDL run
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include "VTG68KdotC_Kernel.h"
#include "verilated.h"

static uint16_t mem[65536];

int main(int argc, char **argv)
{
	FILE *f = fopen(argv[1], "r");
	unsigned v, n = 0;
	while (fscanf(f, "%x", &v) == 1) mem[n++] = (uint16_t)v;
	fclose(f);
	int W = atoi(argv[2]);
	VTG68KdotC_Kernel *t = new VTG68KdotC_Kernel;
	t->IPL = 7; t->IPL_autovector = 1; t->berr = 0; t->CPU = 0;
	long clocks = 0;
	int cnt = 0;
	for (;;) {
		t->nReset = clocks >= 10;
		t->clk = 0; t->eval();
		uint32_t a = t->addr_out;
		t->data_in = mem[(a >> 1) & 0xFFFF];
		int ce = t->busstate == 1 || t->skipFetch || cnt == W - 1;
		t->clkena_in = ce;
		t->eval();
		// the edge: memory write, counters (values before the edge, as the VHDL process sees them)
		if (ce && t->busstate == 3 && t->nReset) {
			if (((a >> 16) & 0xFF) == 0xFF) {
				if ((a & 3) == 2) {
					printf("MARK %d %d at clock %ld\n", (a >> 2) & 1, t->data_write, clocks);
					if (a & 4) break;
				}
			} else {
				uint16_t &m = mem[(a >> 1) & 0xFFFF];
				if (!t->nUDS) m = (uint16_t)((m & 0x00FF) | (t->data_write & 0xFF00));
				if (!t->nLDS) m = (uint16_t)((m & 0xFF00) | (t->data_write & 0x00FF));
			}
		}
		if (!t->nReset) cnt = 0;
		else if (t->busstate != 1 && !t->skipFetch) cnt = cnt == W - 1 ? 0 : cnt + 1;
		t->clk = 1; t->eval();
		if (++clocks > 2000000) { printf("timeout\n"); return 1; }
	}
	return 0;
}
