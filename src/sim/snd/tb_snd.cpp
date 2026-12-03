// mv_snd vs the emulator's model (src/emu/snd.c: snd_push / snd_ctrl / snd_frame): random register
// writes (frames, THRESH, VOL, CTRL play / flush), every 48 kHz frame out compared (L, R, threshold
// IRQ, LEVEL, UNDERRUN); MIDI bytes decoded from midi_tx (8N1, 800 clocks a bit) = the bytes written.
// No push in the 3 clocks before a tick: the RTL takes a frame only 2 clocks after it was written.
// usage: tb_snd [frames] [seed]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "Vmv_snd.h"
#include "verilated.h"
#include "malvina.h"      // snd.c is built as C++ here

// the emulator pieces snd.c links against (not used by the model functions)
static machine_t mach;
machine_t *M = &mach;
double machine_now_us(void) { return 0; }
void machine_update_irq(void) {}

static Vmv_snd *t;
static uint64_t clocks;
static uint32_t rs = 1;
static uint32_t rnd() { rs = rs * 1103515245u + 12345u; return rs >> 8; }
static int fails;
static void fail(const char *what, long got, long want)
{
	if (++fails <= 10) printf("FAIL %s at clock %llu: got %ld want %ld\n", what, (unsigned long long)clocks, got, want);
}

// MIDI receiver on midi_tx
static std::vector<int> midi_sent, midi_got;
static int mrx_state = 0, mrx_cnt = 0, mrx_bits = 0, mrx_val = 0;
static void midi_rx(int tx)
{
	if (mrx_state == 0) { if (!tx) { mrx_state = 1; mrx_cnt = 400; mrx_bits = 0; mrx_val = 0; } return; }
	if (--mrx_cnt) return;
	mrx_cnt = 800;
	if (mrx_state == 1) { if (tx) fail("midi start bit", tx, 0); mrx_state = 2; return; }
	if (mrx_bits < 8) { mrx_val |= tx << mrx_bits; mrx_bits++; return; }
	if (!tx) fail("midi stop bit", tx, 1);
	midi_got.push_back(mrx_val);
	mrx_state = 0;
}

static void tick()
{
	t->clk = 0; t->eval();
	t->clk = 1; t->eval();
	clocks++;
	midi_rx(t->midi_tx);
}

static void wr(int a, int d) { t->reg_we = 1; t->reg_a = a; t->reg_d = d; tick(); t->reg_we = 0; }

int main(int argc, char **argv)
{
	int frames = argc > 1 ? atoi(argv[1]) : 3000;
	rs = argc > 2 ? (uint32_t)atoi(argv[2]) : 1;
	Verilated::commandArgs(argc, argv);
	t = new Vmv_snd;
	snd_t m;
	snd_model_reset(&m);
	t->rst = 1; tick(); tick(); t->rst = 0;
	int acc = 0;                 // the RTL's 48 kHz accumulator, in step (reset to 0 with rst)
	int out_frames = 0, irqs_rtl = 0, irqs_model = 0, takes = 0;
	int pend_check = -1;         // clocks until the outputs of the last tick are there
	uint32_t want = 0;
	int burst = 0;
	while (out_frames < frames) {
		bool tick_now = acc >= 24952;
		int to_tick = tick_now ? 0 : (24952 - acc + 47) / 48;   // clocks until the next tick
		// the CPU side: in bursts, so the FIFO fills and empties
		if (burst <= 0 && rnd() % 2000 == 0) burst = (int)(rnd() % 600);
		bool did = false;
		if (!tick_now && to_tick > 3) {
			unsigned r = rnd() % 1000;
			if (burst > 0 && r < 300) {
				uint32_t f = rnd() << 8 ^ rnd();
				m.hi = (uint16_t)(f >> 16);
				wr(0, f >> 16); acc += 48;
				snd_push(&m, f);
				wr(1, f & 0xFFFF);
				burst--; did = true;
			} else if (r < 302) { int v = rnd() % 900; m.thresh = (uint16_t)v; wr(3, v); did = true; }
			else if (r < 303) { int v = rnd() & 255; m.vol = (uint8_t)v; wr(5, v); did = true; }
			else if (r < 304) { int v = (rnd() % 8 == 0 ? 2 : 0) | (rnd() % 10 ? 1 : 0); snd_ctrl(&m, (uint16_t)v); wr(4, v); did = true; }
			else if (r == 305 && midi_sent.size() < 400) {
				int b = rnd() & 255;
				t->reg_a = 9; t->eval();
				if (t->reg_q < 16) midi_sent.push_back(b);
				wr(8, b); did = true;
			}
		}
		if (!did) tick();
		// the clock just run: was it the tick?
		if (tick_now) {
			int irq;
			want = snd_frame(&m, &irq);
			irqs_model += irq;
			if (m.play) takes++;
			pend_check = 3;
		}
		acc = acc >= 24952 ? acc + 48 - 25000 : acc + 48;
		if (did && tick_now) fail("bench: a write in a tick clock", 0, 0);
		irqs_rtl += t->irq;
		if (pend_check >= 0 && --pend_check < 0) {
			uint16_t l = (uint16_t)t->out_l, r = (uint16_t)t->out_r;
			if (l != (want >> 16)) fail("left", l, want >> 16);
			if (r != (want & 0xFFFF)) fail("right", r, want & 0xFFFF);
			t->reg_a = 2; t->eval();
			if (t->reg_q != m.count) fail("level", t->reg_q, m.count);
			t->reg_a = 6; t->eval();
			if (t->reg_q != m.underrun) fail("underrun", t->reg_q, m.underrun);
			out_frames++;
		}
	}
	for (int i = 0; i < 200000; i++) tick();       // MIDI drains
	if (irqs_rtl != irqs_model) fail("threshold irqs", irqs_rtl, irqs_model);
	if (midi_got != midi_sent) fail("midi bytes", (long)midi_got.size(), (long)midi_sent.size());
	printf("%s: %d frames (%d while playing, %d underruns, %d threshold irqs), %zu MIDI bytes, %llu clocks\n",
	       fails ? "FAIL" : "OK", out_frames, takes, m.underrun, irqs_model, midi_got.size(), (unsigned long long)clocks);
	delete t;
	return fails ? 1 : 0;
}
