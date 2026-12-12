// Н1.1: mv_net (docs/HW.md NET) on Verilator: the UART in a loop and against a byte sender of the bench (bit timing,
// FIFOs, RX_LOST, CTS, IRQ, CTRL, a glitch on the line), the SPI against a mode 0 slave (8 / 16 bits, DIV, the wait,
// the FT bus taken by the MCU). Prints "ok N checks" or the failed ones (exit 1).
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <vector>
#include "Vmv_net.h"
#include "verilated.h"

static Vmv_net *t;
static uint64_t clk;
static int checks, fails;
static bool loop = true;          // uart_rx = uart_tx
static int ext_line = 1;          // the bench's sender (loop off)
static std::vector<int> tx_edges; // clocks of the start bits on uart_tx (a receiver of the bench at cur_div)
static int cur_div = 217, rx_st, rx_c;
static int irqs;
// SPI slave (mode 0): takes MOSI on the rising SCK edge, puts the next MISO bit after the falling edge
static uint32_t slave_out, slave_in;
static int slave_bits, last_sck, sck_rises;
static uint64_t first_rise, last_rise;

static void check(bool c, const char *what, long a = 0, long b = 0)
{
	checks++;
	if (!c) { fails++; printf("FAIL %s (%ld, %ld)\n", what, a, b); }
}

static void tick()
{
	t->uart_rx = loop ? t->uart_tx : ext_line;
	// slave: MISO = the top bit of what it shifts out
	t->spi_miso = (slave_out >> 31) & 1;
	t->clk = 0; t->eval();
	t->clk = 1; t->eval();
	clk++;
	if (t->irq) irqs++;
	if (rx_st == 0) { if (!t->uart_tx) { tx_edges.push_back((int)clk); rx_st = 1; rx_c = cur_div * 19 / 2; } }
	else if (--rx_c <= 0) rx_st = 0;                 // the middle of the stop bit: look for the next start
	if (!t->spi_cs_n) {
		if (!last_sck && t->spi_sck) {
			slave_in = slave_in << 1 | t->spi_mosi; slave_bits++; sck_rises++;
			if (!first_rise) first_rise = clk;
			last_rise = clk;
		}
		if (last_sck && !t->spi_sck) slave_out <<= 1;
	}
	last_sck = t->spi_sck;
	t->reg_we = 0; t->reg_rd = 0;
}

static void run(int n) { while (n-- > 0) tick(); }
static void wr(int a, int d) { t->reg_a = a; t->reg_d = d; t->reg_we = 1; tick(); }
// a read as mv_soc does it: reg_q of the first clock, the pop at the end of the second
static int rd(int a, bool pop = true) { t->reg_a = a; t->eval(); int q = t->reg_q; tick(); t->reg_a = a; t->reg_rd = pop; tick(); return q; }

// the bench's sender: one 8N1 byte at div clocks a bit
static void send_byte(int b, int div)
{
	ext_line = 0; run(div);
	for (int i = 0; i < 8; i++) { ext_line = (b >> i) & 1; run(div); }
	ext_line = 1; run(div);
}

int main(int argc, char **argv)
{
	Verilated::commandArgs(argc, argv);
	t = new Vmv_net;
	t->rst = 1; t->ft_busy = 0; run(4); t->rst = 0; run(4);

	// reset values
	check(rd(4) == 217, "DIV after reset", rd(4, false));
	check(rd(10) == 0x0300, "SPI_CTRL after reset", rd(10, false));
	check(rd(1) == 0, "RX empty reads 0");
	check(t->uart_cts == 0, "CTS 0 when empty");

	// UART loop at 27 (921600): 5 bytes, start bits 10 x DIV apart, RX gets them in order
	wr(4, 27); cur_div = 27;
	const int msg[5] = { 0x41, 0x00, 0xFF, 0x5A, 0x80 };
	tx_edges.clear();
	for (int b : msg) wr(0, b);
	check(rd(3, false) == 5, "TX_COUNT after 5 writes", rd(3, false));
	run(27 * 10 * 5 + 100);
	check(rd(3, false) == 0, "TX_COUNT 0 when all gone", rd(3, false));
	check(tx_edges.size() == 5, "5 start bits", (long)tx_edges.size());
	for (size_t i = 1; i < tx_edges.size(); i++) check(tx_edges[i] - tx_edges[i - 1] == 270, "a byte = 10 x DIV clocks", tx_edges[i] - tx_edges[i - 1]);
	check(rd(2, false) == 5, "RX_COUNT 5", rd(2, false));
	for (int b : msg) { int q = rd(1); check(q == (0x8000 | b), "RX byte", q, 0x8000 | b); }
	check(rd(2, false) == 0 && rd(1) == 0, "RX empty again");

	// 115200 (DIV 217): one byte
	wr(4, 217); cur_div = 217; tx_edges.clear();
	wr(0, 0xC3); run(217 * 11);
	check(rd(1) == 0x80C3, "RX byte at 217", rd(1, false));
	wr(4, 3); check(rd(4) == 8, "DIV below 8 -> 8", rd(4, false));

	// TX FIFO: 300 writes at once at the slowest speed: 256 kept (with the one going out); a clear keeps that one,
	// it arrives (the receiver at the same speed)
	wr(4, 65535); cur_div = 65535; tx_edges.clear();
	for (int i = 0; i < 300; i++) wr(0, i & 0xFF);
	check(rd(3, false) == 256, "TX_COUNT 256 at most", rd(3, false));
	wr(5, 2);
	check(rd(3, false) == 1, "TX clear keeps the byte going out", rd(3, false));
	run(65535 * 11);
	check(rd(3, false) == 0 && rd(2, false) == 1, "it alone arrives", rd(2, false));
	check(rd(1) == 0x8000, "and it is the first", rd(1, false));
	// 200 bytes at DIV 8 back to back, read back to back
	wr(4, 8); cur_div = 8; tx_edges.clear();
	for (int i = 0; i < 200; i++) wr(0, (i * 7) & 0xFF);
	run(80 * 202);
	check(tx_edges.size() == 200, "200 bytes sent", (long)tx_edges.size());
	check(rd(2, false) == 200, "200 bytes looped", rd(2, false));
	{ bool good = true; for (int i = 0; i < 200; i++) good &= rd(1) == (0x8000 | ((i * 7) & 0xFF)); check(good, "the 200 in order"); }

	// CTRL: clear RX
	for (int i = 0; i < 10; i++) wr(0, 0x30 + i);
	run(80 * 11);
	check(rd(2, false) == 10, "10 more in RX", rd(2, false));
	wr(5, 1);
	check(rd(2, false) == 0, "RX clear", rd(2, false));

	// RX from the bench's sender: 2100 bytes, no reads: 2048 kept, 52 lost, CTS above 1792; IRQ with RX_THRESH 3
	loop = false; ext_line = 1; run(20);
	wr(7, 3); irqs = 0;
	int cts_at = -1;
	for (int i = 0; i < 2100; i++) {
		send_byte(i & 0xFF, 8);
		if (cts_at < 0 && t->uart_cts) cts_at = i + 1;
	}
	run(20);
	check(rd(2, false) == 2048, "RX_COUNT 2048", rd(2, false));
	check(rd(6, false) == 52, "RX_LOST 52", rd(6, false));
	check(cts_at == 1793, "CTS from 1793 bytes", cts_at);
	check(irqs == 2046, "IRQ on every byte from the 3rd (not on lost ones)", irqs);
	{ int bad = -1, got = 0; for (int i = 0; i < 2048; i++) { int q = rd(1); if (bad < 0 && q != (0x8000 | (i & 0xFF))) { bad = i; got = q; } } check(bad < 0, "the 2048 in order (first wrong, got)", bad, got); }
	check(t->uart_cts == 0, "CTS 0 again");
	wr(7, 0); irqs = 0;
	send_byte(0x11, 8); run(10);
	check(irqs == 0, "RX_THRESH 0: no IRQ", irqs);
	rd(1);

	// a byte arriving while the program polls RX (reads back to back): one read gets it, none gets a wrong one
	{
		int got = 0, wrong = 0;
		for (int c = 0; c < 8 * 10 + 40; c += 2) {
			int bit = c / 8;
			ext_line = bit == 0 ? 0 : bit <= 8 ? (0x5A >> (bit - 1)) & 1 : 1;
			int q = rd(1);
			if (q == 0x805A) got++; else if (q) wrong++;
		}
		ext_line = 1;
		check(got == 1 && wrong == 0, "polled byte: once, never wrong", got, wrong);
	}

	// a glitch (low for less than half a bit) is no byte
	ext_line = 0; run(3); ext_line = 1; run(200);
	check(rd(2, false) == 0, "glitch: no byte", rd(2, false));
	// a 0 stop bit still gives the byte
	ext_line = 0; run(8); for (int i = 0; i < 8; i++) { ext_line = (0x96 >> i) & 1; run(8); } ext_line = 0; run(8); ext_line = 1; run(30);
	check(rd(1) == 0x8096, "framing error: the byte kept", rd(1, false));
	loop = true;

	// SPI: CS, 8 bits at DIV 0 (SCK = clk / 2), 16 bits at DIV 3 (clk / 8), the wait
	wr(10, 0x0001); tick();
	check(t->spi_cs_n == 0, "CS active");
	slave_out = 0xA5u << 24; slave_in = 0; slave_bits = 0; sck_rises = 0; first_rise = 0;
	wr(10, 0x0001);
	wr(8, 0x3C);
	check(t->spi_wait, "spi_wait during a transfer");
	int n = 0; while (t->spi_wait && n < 1000) { tick(); n++; }
	check(slave_bits == 8 && (slave_in & 0xFF) == 0x3C, "slave got 3C", (long)(slave_in & 0xFF), slave_bits);
	check(rd(8) == 0xA5, "SPI_DATA = A5", rd(8, false));
	check(last_rise - first_rise == 14, "DIV 0: SCK = clk / 2", (long)(last_rise - first_rise));
	check(n <= 20, "8 bits at DIV 0 within 20 clocks", n);
	check(t->spi_sck == 0, "SCK low after");
	wr(10, 0x0301);
	slave_out = 0xBEEFu << 16; slave_in = 0; slave_bits = 0; first_rise = 0;
	wr(9, 0x1234);
	n = 0; while (t->spi_wait && n < 1000) { tick(); n++; }
	check(slave_bits == 16 && (slave_in & 0xFFFF) == 0x1234, "slave got 1234", (long)(slave_in & 0xFFFF), slave_bits);
	check(rd(9) == 0xBEEF, "SPI_DATA16 = BEEF", rd(9, false));
	check(last_rise - first_rise == 15 * 8, "DIV 3: SCK = clk / 8", (long)(last_rise - first_rise));
	check((rd(10) & 0x8000) == 0, "not busy");
	// FT bus taken by the MCU: the transfer waits
	t->ft_busy = 1; slave_bits = 0;
	wr(8, 0x77); run(200);
	check(slave_bits == 0 && t->spi_wait && (rd(10, false) & 0x8000), "waits while ft_busy", slave_bits);
	t->ft_busy = 0;
	n = 0; while (t->spi_wait && n < 1000) { tick(); n++; }
	check(slave_bits == 8 && (slave_in & 0xFF) == 0x77, "then goes", (long)(slave_in & 0xFF));
	wr(10, 0x0300); tick();
	check(t->spi_cs_n == 1, "CS off");

	if (fails) { printf("mv_net: %d of %d checks failed\n", fails, checks); return 1; }
	printf("mv_net: ok %d checks\n", checks);
	return 0;
}
