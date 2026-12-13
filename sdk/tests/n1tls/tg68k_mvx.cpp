// Н1.0: a .mvx program on the Verilog netlist of TG68K (Verilator): the bus of src/sim/cpu/tb_cpu_v.cpp (data
// at once, every memory word WAIT clocks; WAIT=2 = the SRAM of the board), 4 MB of memory, SYS.US = clocks / MHZ,
// SYS.DEBUG = stdout, the byte 4 (EOT) ends the run. Not a machine: no interrupts, no other devices.
// Usage: tg68k_mvx prog.mvx [WAIT [MHZ]]   -> the program's output, then "CLOCKS n"
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include "VTG68KdotC_Kernel.h"
#include "verilated.h"

static uint16_t mem[1 << 21];

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

int main(int argc, char **argv)
{
	FILE *f = fopen(argv[1], "rb");
	if (!f) { perror(argv[1]); return 1; }
	static uint8_t img[4 << 20];
	size_t n = fread(img, 1, sizeof img, f);
	fclose(f);
	if (n < 32 || be32(img) != 0x4D565831) { fprintf(stderr, "not a .mvx\n"); return 1; }
	uint32_t load = be32(img + 4), entry = be32(img + 8), size = be32(img + 12);
	for (uint32_t i = 0; i < size; i++) {
		uint32_t a = load + i;
		uint16_t &w = mem[a >> 1];
		w = (a & 1) ? (uint16_t)((w & 0xFF00) | img[32 + i]) : (uint16_t)((w & 0x00FF) | img[32 + i] << 8);
	}
	mem[0] = 0x003F; mem[1] = 0xFFF0; mem[2] = (uint16_t)(entry >> 16); mem[3] = (uint16_t)entry;
	setvbuf(stdout, NULL, _IONBF, 0);
	int W = argc > 2 ? atoi(argv[2]) : 2;
	double mhz = argc > 3 ? atof(argv[3]) : 25.0;
	VTG68KdotC_Kernel *t = new VTG68KdotC_Kernel;
	t->IPL = 7; t->IPL_autovector = 1; t->berr = 0; t->CPU = 0;
	uint64_t clocks = 0;
	uint32_t us_latch = 0;
	int cnt = 0;
	for (;;) {
		t->nReset = clocks >= 10;
		t->clk = 0; t->eval();
		uint32_t a = t->addr_out & 0xFFFFFF;
		uint16_t d = 0;
		if (a < (4u << 20)) d = mem[a >> 1];
		else if ((a & ~3u) == 0xE00010) {
			if (!(a & 2)) { us_latch = (uint32_t)(clocks / mhz); d = (uint16_t)(us_latch >> 16); }
			else d = (uint16_t)us_latch;
		}
		t->data_in = d;
		int ce = t->busstate == 1 || t->skipFetch || cnt == W - 1;
		t->clkena_in = ce;
		t->eval();
		if (ce && t->busstate == 3 && t->nReset) {
			if (a < (4u << 20)) {
				uint16_t &m = mem[a >> 1];
				if (!t->nUDS) m = (uint16_t)((m & 0x00FF) | (t->data_write & 0xFF00));
				if (!t->nLDS) m = (uint16_t)((m & 0xFF00) | (t->data_write & 0x00FF));
			} else if (a == 0xE00018) {
				int c = t->data_write & 0xFF;
				if (c == 4) break;
				putchar(c);
			}
		}
		if (!t->nReset) cnt = 0;
		else if (t->busstate != 1 && !t->skipFetch) cnt = cnt == W - 1 ? 0 : cnt + 1;
		t->clk = 1; t->eval();
		if (++clocks > 4000000000ull) { printf("timeout\n"); return 1; }
	}
	printf("CLOCKS %llu\n", (unsigned long long)clocks);
	return 0;
}
