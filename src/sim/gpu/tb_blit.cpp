// mv_blit against the emulator's blitter (src/emu/gpu.c blit_run): random ops on the low 2 MB of VRAM,
// the whole area compared after each op.   tb_blit [ops] [seed] [gap%]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include "Vmv_blit.h"
#include "verilated.h"
extern "C" {
#include "malvina.h"
}

machine_t *M;
extern "C" double machine_now_us(void) { return 0; }
extern "C" void machine_update_irq(void) {}
extern "C" void machine_poll_events(void) {}

#define AREA (2u << 20)
static Vmv_blit *t;
static uint8_t *ram;                 // the RTL's memory (big-endian words like VRAM)
static uint64_t clocks;
static uint32_t rng = 1, mrng = 777;
static uint32_t rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static uint32_t mrnd() { mrng ^= mrng << 13; mrng ^= mrng >> 17; mrng ^= mrng << 5; return mrng; }
static int gap_pct = 10;
static int m_state, m_wait, m_left, m_we;
static uint32_t m_addr;

static void tick()
{
	t->mem_ack = 0; t->mem_rvalid = 0; t->mem_wready = 0;
	if (m_state == 0 && t->mem_req) { m_state = 1; m_wait = mrnd() % 4; }
	int wr_now = 0;
	if (m_state == 1) {
		if (m_wait-- == 0) { t->mem_ack = 1; m_addr = t->mem_addr; m_left = t->mem_len; m_we = t->mem_we; m_state = 2; m_wait = m_we ? 1 : 6; }
	} else if (m_state == 2) {
		if (m_wait > 0) m_wait--;
		else if ((int)(mrnd() % 100) >= gap_pct) {
			uint32_t a = m_addr & (VRAM_SIZE - 2);
			if (m_we) { t->mem_wready = 1; wr_now = 1; }
			else { t->mem_rdata = (uint16_t)(ram[a] << 8 | ram[a + 1]); t->mem_rvalid = 1; }
		}
	}
	t->clk = 0; t->eval();
	uint16_t wd = t->mem_wdata; int wm = t->mem_wmask;      // data presented before the edge
	t->clk = 1; t->eval();
	if (m_state == 2 && (t->mem_rvalid || wr_now)) {
		uint32_t a = m_addr & (VRAM_SIZE - 2);
		if (wr_now && !wm) { ram[a] = (uint8_t)(wd >> 8); ram[a + 1] = (uint8_t)wd; }
		m_addr += 2;
		if (--m_left == 0) m_state = 0;
	}
	clocks++;
}

static void wr(int idx, uint16_t v) { t->reg_we = 1; t->reg_a = idx; t->reg_d = v; tick(); t->reg_we = 0; }

int main(int argc, char **argv)
{
	int ops = argc > 1 ? atoi(argv[1]) : 200;
	rng = argc > 2 ? (uint32_t)atoi(argv[2]) : 1;
	gap_pct = argc > 3 ? atoi(argv[3]) : 10;
	M = (machine_t *)calloc(1, sizeof *M);
	M->quiet = 1;
	ram = (uint8_t *)calloc(1, VRAM_SIZE);
	for (uint32_t i = 0; i < AREA; i += 4) { uint32_t r = rnd(); memcpy(M->vram + i, &r, 4); }
	memcpy(ram, M->vram, AREA);
	t = new Vmv_blit;
	t->rst = 1; tick(); tick(); t->rst = 0; tick();
	long bad_ops = 0;
	uint64_t px_tot[7] = { 0 }, clk_tot[7] = { 0 };
	static const char *nm[7] = { "-", "FILL", "COPY", "KEY", "BLEND", "GLYPH", "GRADV" };
	for (int n = 0; n < ops; n++) {
		static const uint16_t edge_w[] = { 255, 256, 257, 511, 512, 513, 768, 1 };
		int op = 1 + rnd() % 6;
		int small = rnd() % 3 == 0;
		uint16_t W = (uint16_t)(small ? rnd() % 8 : 1 + rnd() % 700), H = (uint16_t)(small ? rnd() % 6 : 1 + rnd() % 120);
		if (n < 96) {                       // first: every chunk-edge width for every op (COPY / KEY both directions)
			op = 1 + (n / 8) % 6; W = edge_w[n % 8]; H = (uint16_t)(1 + rnd() % 5);
		}
		uint16_t sstr = (uint16_t)((op == 5 ? (W + 1) / 2 : 2 * W) + 2 * (rnd() % 20));
		uint16_t dstr = (uint16_t)(2 * W + 2 * (rnd() % 20));
		uint32_t src = (rnd() % (AREA - 300000)) & ~1u, dst = (rnd() % (AREA - 300000)) & ~1u;
		if (op == 4 || op == 5) {                                 // no overlap: src in the low half, dst in the high
			src = (rnd() % (AREA / 2 - 300000)) & ~1u;
			dst = (AREA / 2 + rnd() % (AREA / 2 - 300000)) & ~1u;
		}
		if (op == 5 && rnd() % 2) src |= 1;                      // A4 rows may start at odd bytes
		if ((op == 2 || op == 3) && (n < 96 || rnd() % 2)) {                  // overlapping scroll / shift
			dstr = sstr = (uint16_t)(2 * W + 2 * (rnd() % 20));
			int d = (int)(rnd() % 4000) - 2000;
			if (n < 96) d = n >= 48 ? 3 : -3;   // short shifts, backward in the second half
			dst = (uint32_t)((int)src + 2 * d);
		}
		uint32_t col = rnd(), col2 = rnd();
		if (rnd() % 2) col |= 0xFF000000u;
		uint16_t key = (uint16_t)rnd();
		if (op == 3) {                                            // make the key frequent: a value from the source
			uint32_t a = src + 2 * (rnd() % (W ? W : 1));
			key = (uint16_t)(M->vram[a] << 8 | M->vram[a + 1]);
		}
		M->b_src = src; M->b_dst = dst; M->b_sstride = sstr; M->b_dstride = dstr; M->b_w = W; M->b_h = H;
		M->b_color = col; M->b_color2 = col2; M->b_key = key;
		blit_reg_write(0x00, (uint16_t)op);
		wr(2, (uint16_t)(src >> 16)); wr(3, (uint16_t)src); wr(4, (uint16_t)(dst >> 16)); wr(5, (uint16_t)dst);
		wr(6, sstr); wr(7, dstr); wr(8, W); wr(9, H);
		wr(10, (uint16_t)(col >> 16)); wr(11, (uint16_t)col); wr(12, (uint16_t)(col2 >> 16)); wr(13, (uint16_t)col2);
		wr(14, key);
		uint64_t c0 = clocks;
		t->reg_we = 1; t->reg_a = 0; t->reg_d = (uint16_t)op; tick(); t->reg_we = 0;
		int got_done = t->done;
		while (!got_done) {
			tick();
			got_done = t->done;
			if (clocks - c0 > 50000000) { printf("hang op %d (%s)\n", n, nm[op]); return 1; }
		}
		px_tot[op] += (uint64_t)W * H; clk_tot[op] += clocks - c0;
		if (memcmp(ram, M->vram, AREA)) {
			uint32_t i = 0;
			while (ram[i] == M->vram[i]) i++;
			if (bad_ops++ < 8)
				printf("op %d %s W %u H %u src %X dst %X sstr %u dstr %u col %08X: first diff at %X (dst+%d) rtl %02X emu %02X\n",
				       n, nm[op], W, H, src, dst, sstr, dstr, col, i, (int)(i - dst), ram[i], M->vram[i]);
			memcpy(ram, M->vram, AREA);
		}
	}
	printf("%s: %d ops, %ld bad (gaps %d%%); Mpx/s at 100 MHz:", bad_ops ? "FAIL" : "OK", ops, bad_ops, gap_pct);
	for (int k = 1; k < 7; k++)
		if (clk_tot[k]) printf(" %s %.1f", nm[k], 100.0 * px_tot[k] / clk_tot[k]);
	printf("\n");
	return bad_ops ? 1 : 0;
}
