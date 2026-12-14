// mv_snd vs the emulator's model (src/emu/snd.c: snd_push / snd_ctrl / snd_frame / snd_voice_write / snd_vgo /
// snd_vstat_clear): random register writes (frames, THRESH, VOL, CTRL play / flush; the 4 voices: rings anywhere in
// the 4 MB, U8 / S16, mono / stereo, rates, volumes, pause, VGO, AVAIL adds, LOW, VSTAT), the SRAM port answering
// after random delays; every 48 kHz frame out compared (L, R, IRQs, LEVEL, UNDERRUN, each voice's POS / AVAIL /
// PLAYED, VSTAT), the frame made before the next tick (busy); a ring of -32767, -32768 across the end of the 4 MB
// first (the interpolation's 17 bits, the wrap). MIDI bytes decoded from midi_tx (8N1, 800 clocks a bit) = the bytes
// written. Voice writes in any clock (the model's voice steps in the clock the RTL's does: step_on / step_v); the FIFO's
// registers not in the 3 clocks before a tick (the RTL takes a frame only 2 clocks after it was written) nor while busy.
// The ESP32's I2S (Н2.1): a source of 44.1 kHz +- up to 300 ppm (BCK 32 bits a frame, data 0..3 clocks after its falling edge, Philips:
// the MSB one bit after LRCK; pauses, some of them long enough for ESP bit 15 to fall); the model takes each frame in
// the clock the RTL does (esp_new) and the bench's own frame then (so a wrong bit is a wrong output); ESP.0 written at
// random, ESP read back every frame.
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

// the SRAM port: an answer after a random delay (the CPU's accesses, a BLK word); one clock of mem_ack
static std::vector<uint8_t> mem(4u << 20);
static bool inflight;
static int cd;
static uint32_t lat;
static int maxwait;
static int delay() { int r = (int)(rnd() % 100); return r < 70 ? (int)(rnd() % 4) : r < 97 ? (int)(rnd() % 12) : (int)(rnd() % 40); }
// the ESP32: its frames, the bit clock
static snd_t m;
static std::vector<uint32_t> esp_frames;     // L << 16 | R
static size_t esp_taken;
static double esp_half, esp_ph;              // clocks a half BCK, the phase
static int esp_bck, esp_lr, esp_dat, esp_pause, esp_nlr, esp_ndat, esp_skew;
static long esp_t = -1;                      // bit time
static bool esp_run;
static int esp_long_pauses;
static uint32_t ers = 7;                     // the source's own random numbers (the register stream stays as it was)
static uint32_t ernd() { ers = ers * 1103515245u + 12345u; return ers >> 8; }
static int esp_bit(long t)                   // the data line in bit time t: the stream one bit late
{
	if (t <= 0) return 0;
	t--;
	size_t n = (size_t)(t / 32);
	int k = (int)(t % 32);
	while (esp_frames.size() <= n) {
		static const int16_t edge[] = { 32767, -32768, 0, -1, 1, 16384, -16384 };
		int16_t l = ernd() % 6 == 0 ? edge[ernd() % 7] : (int16_t)ernd(), r = ernd() % 6 == 0 ? edge[ernd() % 7] : (int16_t)ernd();
		esp_frames.push_back((uint32_t)(uint16_t)l << 16 | (uint16_t)r);
	}
	uint32_t f = esp_frames[n];
	return k < 16 ? (int)(f >> (31 - k) & 1) : (int)(f >> (15 - (k - 16)) & 1);
}
static void esp_step()                       // one clock of the source
{
	if (!esp_run) return;
	if (esp_skew > 0 && --esp_skew == 0) { esp_lr = esp_nlr; esp_dat = esp_ndat; }   // the pins change after the edge
	if (esp_pause > 0) { esp_pause--; return; }
	esp_ph += 1.0;
	if (esp_ph < esp_half) return;
	esp_ph -= esp_half;
	esp_bck ^= 1;
	if (!esp_bck) {                          // falling edge: the next bit
		esp_t++;
		esp_nlr = (esp_t % 32) >= 16;
		esp_ndat = esp_bit(esp_t);
		esp_skew = (int)(ernd() % 4);       // 0..3 clocks after the falling edge (half a bit: ~8.9)
		if (!esp_skew) { esp_lr = esp_nlr; esp_dat = esp_ndat; }
		if (ernd() % 30000 == 0) esp_pause = (int)(ernd() % 3000);
		if (esp_t == 3000 || ernd() % 400000 == 0) { esp_pause = 40000; esp_long_pauses++; }   // one early: ESP bit 15
	}
}

static void tick()
{
	esp_step();
	t->i2s_bck = esp_bck; t->i2s_lrck = esp_lr; t->i2s_dat = esp_dat;
	t->eval();
	bool enew = t->esp_new;
	bool ack = inflight && cd == 0;
	t->mem_ack = ack;
	t->mem_q = (uint16_t)(mem[2 * lat] << 8 | mem[2 * lat + 1]);
	t->clk = 0; t->eval();
	t->clk = 1; t->eval();
	clocks++;
	if (enew) {
		uint32_t f = esp_taken < esp_frames.size() ? esp_frames[esp_taken] : 0;
		esp_taken++;
		snd_esp_frame(&m, (int16_t)(f >> 16), (int16_t)f);
	} else snd_esp_clocks(&m, 1);
	midi_rx(t->midi_tx);
	if (ack) inflight = false;
	else if (inflight) cd--;
	else if (t->mem_req) { inflight = true; lat = t->mem_addr; cd = delay(); }
}

static void wr(int a, int d) { t->reg_we = 1; t->reg_a = a; t->reg_d = d; tick(); t->reg_we = 0; }
static uint16_t rd(int a) { t->reg_a = a; t->eval(); return t->reg_q; }

// queued voice writes: one a clock, the model with it
struct vw { int v, k; uint16_t d; };   // v 4: VGO, 5: VSTAT clear, 6: ESP
static std::vector<vw> q;
static void voice_setup(int v, uint32_t addr, uint16_t len, uint16_t pos, uint16_t step, uint16_t vl, uint16_t vr, uint16_t ctrl, uint16_t low, uint16_t avail)
{
	q.push_back({ v, 8, 0 });
	q.push_back({ v, 0, (uint16_t)(addr >> 16) }); q.push_back({ v, 1, (uint16_t)addr });
	q.push_back({ v, 2, len }); q.push_back({ v, 3, pos }); q.push_back({ v, 5, step });
	q.push_back({ v, 6, vl }); q.push_back({ v, 7, vr }); q.push_back({ v, 9, low });
	q.push_back({ v, 8, ctrl }); q.push_back({ v, 4, avail });
}
static void random_voice_op()
{
	int v = rnd() % 8 == 0 ? 2 + (int)(rnd() % 2) : (int)(rnd() % SND_VOICES), r = (int)(rnd() % 100);   // 2, 3: none
	if (r < 25) {                       // a new ring
		static const uint16_t steps[] = { 0, 0x7590, 0x2AAB, 0x4000, 0xFFFF, 0x0100, 0x8000 };
		uint16_t len = (uint16_t)(rnd() % 8 == 0 ? 1 + rnd() % 4 : 1 + rnd() % 3000);
		uint32_t addr = rnd() % 16 == 0 ? 0x3FFFF0u + (rnd() % 8) * 2 : (rnd() % 0x200000u) * 2;
		uint16_t vol[] = { 256, 0, 1, 128, 200, 60, 300 };
		uint16_t ctrl = (uint16_t)(1 | (rnd() & 6) | (rnd() % 4 == 0 ? 8 : 0));
		voice_setup(v, addr, len, (uint16_t)(rnd() % len), steps[rnd() % 7], vol[rnd() % 7], vol[rnd() % 7], ctrl,
		            (uint16_t)(rnd() % 3 ? rnd() % (len + 1) : 0), (uint16_t)(rnd() % (len + 1)));
	} else if (r < 55) q.push_back({ v, 4, (uint16_t)(rnd() % 400) });            // AVAIL +
	else if (r < 62) q.push_back({ v, 8, (uint16_t)(rnd() & 15) });              // CTRL: off / on / pause
	else if (r < 70) q.push_back({ 4, 0, (uint16_t)(rnd() & 15) });              // VGO
	else if (r < 78) q.push_back({ 5, 0, (uint16_t)(rnd() & 15) });              // VSTAT clear
	else if (r < 85) q.push_back({ v, 6 + (int)(rnd() % 2), (uint16_t)(rnd() % 300) });   // a volume
	else if (r < 90) q.push_back({ v, 5, (uint16_t)rnd() });                     // STEP
	else if (r < 95) q.push_back({ v, 9, (uint16_t)(rnd() % 500) });             // LOW
	else q.push_back({ v, 3, (uint16_t)(rnd() % 3000) });                        // POS (taken only while off)
}

int main(int argc, char **argv)
{
	int frames = argc > 1 ? atoi(argv[1]) : 3000;
	rs = argc > 2 ? (uint32_t)atoi(argv[2]) : 1;
	Verilated::commandArgs(argc, argv);
	t = new Vmv_snd;
	snd_model_reset(&m);
	for (auto &b : mem) b = (uint8_t)rnd();
	mem[0x3FFFFE] = 0x80; mem[0x3FFFFF] = 0x01; mem[0] = 0x80; mem[1] = 0x00;   // -32767 at the end, -32768 at 0
	m.mem = mem.data(); m.mem_size = (uint32_t)mem.size();
	voice_setup(0, 0x3FFFFE, 2, 0, 0xFFFF, 256, 256, 1, 0, 60000);              // S16 mono, the pair again and again
	voice_setup(1, 0x3FFFFE, 2, 1, 0xC000, 256, 256, 1, 0, 60000);
	int edge_frames = 300;              // before the random voice ops
	t->rst = 1; tick(); tick(); t->rst = 0;
	snd_model_reset(&m);
	m.mem = mem.data(); m.mem_size = (uint32_t)mem.size();
	ers = rs ^ 0x5EED;
	esp_half = 25e6 / (44100.0 * 64.0) * (1.0 + (double)((int)(ernd() % 601) - 300) * 1e-6);
	esp_run = true;
	if (rd(7) != snd_esp_read(&m)) fail("esp after reset", rd(7), snd_esp_read(&m));   // off, no frames
	snd_esp_write(&m, 1); wr(7, 1);
	int acc = 48;                // the RTL's 48 kHz accumulator, in step (reset to 0 with rst; + the ESP write)
	int out_frames = 0, irqs_rtl = 0, irqs_model = 0, takes = 0, voice_writes = 0, busy_ticks = 0;
	int voice_frames = 0, resampled = 0, clipped = 0, ticks_written = 0, step_written = 0, busy_run = 0, busy_max = 0;
	uint32_t want = 0;
	int esp_mixed = 0, esp_quiet_frames = 0;
	int burst = 0;
	bool making = false;                // the model's frame begun at a tick, not ended yet
	while (out_frames < frames) {
		bool tick_now = acc >= 24952;
		int to_tick = tick_now ? 0 : (24952 - acc + 47) / 48;   // clocks until the next tick
		// the RTL before this clock: a voice stepping in it?
		t->eval();
		bool st = t->step_on;
		int sv = t->step_v;
		if (tick_now && t->busy) { busy_ticks++; fail("busy at a tick: the frame not made in time", 1, 0); }
		if (tick_now) {                 // the FIFO's part of the frame (the voices' writes do not touch it)
			int irq;
			snd_frame_begin(&m, &irq);
			irqs_model += irq;
			if (m.play) takes++;
			making = true;
		}
		// the voice of this clock steps by the values before it; a write in the same clock after it, a VSTAT clear before
		auto step_here = [&]() {
			if (!st) return;
			const snd_voice_t &x = m.v[sv];
			if ((x.ctrl & SV_ON) && !(m.psnap >> sv & 1) && x.avail && x.len) {
				voice_frames++;
				if (x.step && x.step != 0xFFFF) resampled++;
			}
			int irq = 0;
			snd_frame_voice(&m, sv, &irq);
			irqs_model += irq;
		};
		// the CPU side: in bursts, so the FIFO fills and empties
		if (burst <= 0 && rnd() % 2000 == 0) burst = (int)(rnd() % 600);
		bool did = false;
		if (st && out_frames > edge_frames && rnd() % 8 == 0) q.insert(q.begin(), vw{ sv, 4, (uint16_t)(rnd() % 50) });   // AVAIL + in its step
		if (st && sv < SND_VOICES - 1 && out_frames > edge_frames && rnd() % 16 == 0) q.insert(q.begin(), vw{ 4, 0, 15 });   // VGO between two steps
		if ((t->busy || tick_now) && ernd() % 48 == 0) q.push_back(vw{ 6, 0, (uint16_t)(ernd() % 3 ? 1 : 0) });   // ESP: any clock
		unsigned r = rnd() % 1000;
		if (!q.empty() && (r < 300 || (t->busy && r < 600))) {   // a voice write: any clock, also while a frame is made
			vw w = q.front(); q.erase(q.begin());
			if (w.v == 5) { snd_vstat_clear(&m, w.d); step_here(); wr(0x10, w.d); }
			else {
				step_here();
				if (w.v == 4) { snd_vgo(&m, w.d); wr(0x11, w.d); }
				else if (w.v == 6) { snd_esp_write(&m, w.d); wr(7, w.d); }
				else {                  // voices 2, 3: no such voice (RTL: no write taken)
					if (w.v < SND_VOICES) snd_voice_write(&m, w.v, 2 * w.k, w.d);
					wr(0x80 + 16 * w.v + w.k, w.d);
				}
			}
			if (tick_now) ticks_written++;
			if (st) step_written++;
			voice_writes++; did = true;
		} else if (!tick_now && to_tick > 3 && !t->busy) {     // the FIFO's registers: away from the frames
			if (burst > 0 && r < 600) {
				uint32_t f = rnd() << 8 ^ rnd();
				m.hi = (uint16_t)(f >> 16);
				wr(0, f >> 16); acc += 48;
				snd_push(&m, f);
				wr(1, f & 0xFFFF);
				burst--; did = true;
			} else if (q.empty() && out_frames > edge_frames && r >= 900 && r < 903) { random_voice_op(); }
			else if (r >= 600 && r < 602) { int v = rnd() % 900; m.thresh = (uint16_t)v; wr(3, v); did = true; }
			else if (r == 603) { int v = rnd() & 255; m.vol = (uint8_t)v; wr(5, v); did = true; }
			else if (r == 606 && ernd() % 4 == 0) { int v = ernd() % 3 ? 1 : 0; snd_esp_write(&m, (uint16_t)v); wr(7, v); did = true; }
			else if (r == 604) { int v = (rnd() % 8 == 0 ? 2 : 0) | (rnd() % 10 ? 1 : 0); snd_ctrl(&m, (uint16_t)v); wr(4, v); did = true; }
			else if (r == 605 && midi_sent.size() < 400) {
				int b = rnd() & 255;
				t->reg_a = 9; t->eval();
				if (t->reg_q < 16) midi_sent.push_back(b);
				wr(8, b); did = true;
			}
		}
		if (!did) { step_here(); tick(); }
		acc = acc >= 24952 ? acc + 48 - 25000 : acc + 48;
		irqs_rtl += t->irq;
		if (t->busy) { busy_run++; if (busy_run > busy_max) busy_max = busy_run; } else busy_run = 0;
		if (making && !t->busy && !tick_now) {   // the RTL's frame made: the model's ends
			making = false;
			want = snd_frame_end(&m);
			if (want == 0x7FFF7FFFu || want == 0x80008000u) clipped++;
			uint16_t l = (uint16_t)t->out_l, r = (uint16_t)t->out_r;
			if (l != (want >> 16)) fail("left", l, want >> 16);
			if (r != (want & 0xFFFF)) fail("right", r, want & 0xFFFF);
			t->reg_a = 2; t->eval();
			if (t->reg_q != m.count) fail("level", t->reg_q, m.count);
			t->reg_a = 6; t->eval();
			if (t->reg_q != m.underrun) fail("underrun", t->reg_q, m.underrun);
			if (rd(7) != snd_esp_read(&m)) fail("esp", rd(7), snd_esp_read(&m));
			if (m.eq_on) esp_mixed++;
			if (!(snd_esp_read(&m) & 0x8000)) esp_quiet_frames++;
			for (int v = SND_VOICES; v < 4; v++)
				for (int k = 0; k < 16; k++) if (rd(0x80 + 16 * v + k)) fail("no such voice: a register read not 0", 16 * v + k, 0);
			for (int v = 0; v < SND_VOICES; v++) {
				if (rd(0x80 + 16 * v + 3) != m.v[v].pos) fail("voice pos", rd(0x80 + 16 * v + 3), m.v[v].pos);
				if (rd(0x80 + 16 * v + 4) != m.v[v].avail) fail("voice avail", rd(0x80 + 16 * v + 4), m.v[v].avail);
				for (int k : { 0, 1, 2, 5, 9, 10, 11 }) if (rd(0x80 + 16 * v + k)) fail("voice: a write-only register read not 0", k, 0);
				if (rd(0x80 + 16 * v + 8) != m.v[v].ctrl) fail("voice ctrl", rd(0x80 + 16 * v + 8), m.v[v].ctrl);
				if (rd(0x80 + 16 * v + 6) != m.v[v].voll) fail("voice voll", rd(0x80 + 16 * v + 6), m.v[v].voll);
			}
			if (rd(0x10) != snd_vstat(&m)) fail("vstat", rd(0x10), snd_vstat(&m));
			out_frames++;
		}
	}
	for (int i = 0; i < 200000; i++) tick();       // MIDI drains
	if (irqs_rtl != irqs_model) fail("threshold irqs", irqs_rtl, irqs_model);
	if (midi_got != midi_sent) fail("midi bytes", (long)midi_got.size(), (long)midi_sent.size());
	long sent = esp_t / 32;                  // frames whose right channel ended by the last bit time
	if ((long)esp_taken < sent - 1 || (long)esp_taken > sent) fail("esp frames taken", (long)esp_taken, sent);
	if (frames >= 3000 && (!esp_mixed || esp_long_pauses && !esp_quiet_frames)) fail("esp: not exercised", esp_mixed, esp_quiet_frames);
	printf("%s: %d frames (%d while playing, %d underruns, %d irqs), voices: %d frames (%d resampled), %d frames clipped, %d voice writes (%d in a tick clock, %d in a step clock), a frame made in %d clocks at most (of 520), %zu MIDI bytes, ESP: %zu frames taken, %d mixed, %d quiet, %d long pauses, %llu clocks\n",
	       fails ? "FAIL" : "OK", out_frames, takes, m.underrun, irqs_model, voice_frames, resampled, clipped, voice_writes, ticks_written, step_written, busy_max, midi_got.size(), esp_taken, esp_mixed, esp_quiet_frames, esp_long_pauses, (unsigned long long)clocks);
	delete t;
	return fails ? 1 : 0;
}
