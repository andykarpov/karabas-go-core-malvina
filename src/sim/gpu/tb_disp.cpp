// Ф2.3: mv_gpu (the GPU of the board) with its three related clocks of the PLL (VCO 600 MHz: clk_cpu
// /24, clk 100 MHz /6, clk_pix /15), an SDRAM model with timing checks (as tb_gpu) and a CPU driver on
// the clk_cpu side ports (request held until ack, as mv_soc).
//   tb_disp [scenes] [seed] [heavy]
// Per scene: the CPU writes the registers through the bridge (VIDEO, palette, windows, sprites), writes
// and reads some VRAM words through the window, starts a blit and waits for blit_done; the display runs
// whole frames; the frame after the latch is captured from rgb / de and compared with the emulator
// (gpu.c video_render), VRAM with the emulator's. Also: one vbl per frame at line 600, LINE reads,
// hs / vs / de counts of 800 x 600 @ 60, late_lines == 0.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include "Vmv_gpu.h"
#include "Vmv_gpu___024root.h"
#include "verilated.h"
extern "C" {
#include "malvina.h"
void blit_reg_write(uint32_t off, uint16_t v);
}

machine_t *M;
extern "C" double machine_now_us(void) { return 0; }
extern "C" void machine_update_irq(void) {}
extern "C" void machine_poll_events(void) {}

static Vmv_gpu *t;
static uint32_t rng = 1;
static uint32_t rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static long errors;
#define ERR(...) do { if (errors++ < 20) { printf("ERROR: " __VA_ARGS__); printf("\n"); } } while (0)

// ------------------------------------------------------------------ SDRAM model (as tb_gpu.cpp)
enum { CL = 2, T_RCD = 2, T_RP = 2, T_RAS = 5, T_RC = 7, T_WR = 2, T_RFC = 7, REF_MAX = 1600 };
static uint8_t *sd;
static int64_t open_row[4] = { -1, -1, -1, -1 };
static int64_t t_act[4] = { -100, -100, -100, -100 }, t_pre[4], t_wr[4], t_ref = -100, last_ref = 0;
static int pend_v[8];
static uint16_t pend_d[8];
static long n_ref;

static void sd_edge(int64_t c)
{
	int cmd = (t->sd_ras_n << 2) | (t->sd_cas_n << 1) | t->sd_we_n;
	if (t->sd_cs_n) cmd = 7;
	int b = t->sd_ba;
	if (cmd != 7 && c - t_ref < T_RFC) ERR("command %d %lld clocks after REFRESH", cmd, (long long)(c - t_ref));
	switch (cmd) {
	case 3:
		if (open_row[b] >= 0) ERR("ACT to open bank %d", b);
		if (c - t_pre[b] < T_RP) ERR("tRP bank %d", b);
		if (c - t_act[b] < T_RC) ERR("tRC bank %d", b);
		open_row[b] = t->sd_a; t_act[b] = c;
		break;
	case 5: case 4: {
		if (open_row[b] < 0) { ERR("RW to closed bank %d", b); break; }
		if (c - t_act[b] < T_RCD) ERR("tRCD bank %d", b);
		uint32_t a = ((uint32_t)b << 23 | (uint32_t)open_row[b] << 10 | (uint32_t)(t->sd_a & 511) << 1);
		if (cmd == 5) {
			int k = (int)((c + CL) & 7);
			pend_v[k] = 1; pend_d[k] = (uint16_t)(sd[a] << 8 | sd[a + 1]);
		} else {
			if (!(t->sd_dqm & 2)) sd[a] = (uint8_t)(t->sd_dq_o >> 8);
			if (!(t->sd_dqm & 1)) sd[a + 1] = (uint8_t)t->sd_dq_o;
			t_wr[b] = c;
		}
		break;
	}
	case 2:
		for (int k = 0; k < 4; k++) {
			if (!(t->sd_a & 0x400) && k != b) continue;
			if (open_row[k] >= 0) {
				if (c - t_act[k] < T_RAS) ERR("tRAS bank %d", k);
				if (c - t_wr[k] <= T_WR) ERR("tWR bank %d", k);
			}
			open_row[k] = -1; t_pre[k] = c;
		}
		break;
	case 1:
		for (int k = 0; k < 4; k++) if (open_row[k] >= 0) ERR("REFRESH with bank %d open", k);
		if (n_ref > 2 && c - last_ref > REF_MAX) ERR("refresh gap %lld", (long long)(c - last_ref));
		t_ref = last_ref = c; n_ref++;
		break;
	default: break;
	}
}

// ------------------------------------------------------------------ clocks: steps of 3 VCO ticks (5 ns)
// clk every 2 steps, clk_pix every 5, clk_cpu every 8 (rising edges at step % n == 0)
static uint64_t step_n, mem_n, pix_n, cpu_n;

// display capture
static uint8_t frame[600][800][3];
static int px, py, cap_on, cap_done;
static int prev_vs, prev_hs, prev_de, hs_count, de_px_line, lines_de, vs_pulses, de_lines_frame;
static uint64_t vs_rise_pix, frame_pix;
static int vbl_count;
static uint64_t vbl_pix_last;

static void on_pix_edge()                // after a clk_pix edge: the outputs of this clock
{
	if (t->vs && !prev_vs) {             // start of vsync
		if (vs_rise_pix && pix_n - vs_rise_pix != 1056 * 628) ERR("frame %llu pixel clocks", (unsigned long long)(pix_n - vs_rise_pix));
		vs_rise_pix = pix_n;
		vs_pulses++;
		if (cap_on && py != 600) ERR("captured %d lines", py);
		if (cap_on) { cap_on = 0; cap_done = 1; }
	}
	if (t->de) {
		if (cap_on && py < 600 && px < 800) { frame[py][px][0] = (uint8_t)(t->rgb >> 16); frame[py][px][1] = (uint8_t)(t->rgb >> 8); frame[py][px][2] = (uint8_t)t->rgb; }
		px++;
	}
	if (!t->de && prev_de) {
		if (px != 800 && vs_pulses) ERR("de line %d pixels", px);   // (the first line comes out of reset)
		px = 0; py++;
	}
	prev_vs = t->vs; prev_hs = t->hs; prev_de = t->de;
}

static void step()
{
	bool m = step_n % 2 == 0, p = step_n % 5 == 0, c = step_n % 8 == 0;
	if (m) {
		int k = (int)((mem_n + 1) & 7);
		t->sd_dq_i = pend_v[k] ? pend_d[k] : 0xDEAD;
		pend_v[k] = 0;
	}
	t->clk = 0; t->clk_pix = 0; t->clk_cpu = 0; t->eval();
	if (m) sd_edge((int64_t)mem_n + 1);
	t->clk = m; t->clk_pix = p; t->clk_cpu = c; t->eval();
	if (m) mem_n++;
	if (p) { pix_n++; on_pix_edge(); }
	if (c) {
		cpu_n++;
		if (t->vbl) { vbl_count++; vbl_pix_last = pix_n; }
	}
	step_n++;
}

// one CPU clock (clk_cpu edge) and the steps up to it
static void cpu_clock() { do step(); while (step_n % 8 != 1); }

// ------------------------------------------------------------------ CPU side: requests held until ack
static uint16_t gio(int we, uint32_t off, uint16_t v)
{
	static int ncall; ncall++;
	if (getenv("TRACE2")) printf("gio %d: we %d off %X v %04X at cpu %llu\n", ncall, we, off, v, (unsigned long long)cpu_n);
	t->gio_req = 1; t->gio_we = we; t->gio_addr = off; t->gio_wdata = v;
	uint64_t c0 = cpu_n;
	do { cpu_clock(); if (getenv("TRACE") && cpu_n - c0 < 6) { auto *r = t->rootp; printf("cpu %llu: gr_t %d gr_seen %d ga_t %d ga_seen %d pend %d req %d rst %d\n", (unsigned long long)cpu_n, r->mv_gpu__DOT__gr_t, r->mv_gpu__DOT__gr_seen, r->mv_gpu__DOT__ga_t, r->mv_gpu__DOT__ga_seen, r->mv_gpu__DOT__gr_pend, t->gio_req, t->rst_cpu); }
		if (cpu_n - c0 > 1000) { auto *r = t->rootp; ERR("gio hang: gr_t %d gr_seen %d ga_t %d ga_seen %d pend %d", r->mv_gpu__DOT__gr_t, r->mv_gpu__DOT__gr_seen, r->mv_gpu__DOT__ga_t, r->mv_gpu__DOT__ga_seen, r->mv_gpu__DOT__gr_pend); exit(1); } } while (!t->gio_ack);
	t->gio_req = 0;
	cpu_clock();
	return t->gio_rdata;
}
static uint16_t vram(int we, uint32_t a, uint16_t v, int be)
{
	t->vram_req = 1; t->vram_we = we; t->vram_addr = a; t->vram_wdata = v; t->vram_be = be;
	uint64_t c0 = cpu_n;
	do { cpu_clock(); if (cpu_n - c0 > 10000) { ERR("vram hang"); exit(1); } } while (!t->vram_ack);
	t->vram_req = 0;
	uint16_t r = t->vram_rdata;
	cpu_clock();
	return r;
}
static void vreg(uint32_t off, uint16_t v) { gio(1, off, v); }
static void breg(uint32_t off, uint16_t v) { gio(1, 0x10000 | off, v); }

// ------------------------------------------------------------------ scene (windows in 16..31 MB)
static int heavy;
static void scene(int n)
{
	memset(M->win, 0, sizeof M->win);
	memset(M->spr, 0, sizeof M->spr);
	M->mode = 0;
	M->backcol = rnd() & 0xFFFFFF;
	for (int i = 0; i < 256; i++) M->palette[i] = rnd() & 0xFFFFFF;
	int nw = 1 + rnd() % N_WIN;
	for (int i = 0; i < N_WIN; i++) {
		win_t *w = &M->win[i];
		if ((int)(rnd() % N_WIN) >= nw) continue;
		int fmt = rnd() % 3;
		int alpha = rnd() % 4 == 0 ? (int)(rnd() % 256) : 255;
		w->ctrl = (uint16_t)(1 | fmt << 1 | (rnd() % 2 ? 8 : 0) | alpha << 8);
		w->w = (uint16_t)(1 + rnd() % (n % 5 == 4 ? 12 : 500));
		w->h = (uint16_t)(1 + rnd() % (n % 5 == 4 ? 12 : 400));
		w->x = (int16_t)((int)(rnd() % 1000) - 150);
		w->y = (int16_t)((int)(rnd() % 800) - 120);
		w->stride = (uint16_t)(w->w * (fmt == 1 ? 1 : 2) + (rnd() % 4) * 2);
		w->base = (16u << 20) + ((rnd() % (14u << 20)) & ~1u);
		if (fmt == 1 && rnd() % 2) w->base |= 1;
	}
	if (heavy) {
		for (int i = 0; i < N_WIN; i++) M->win[i].ctrl = 0;
		for (int i = 0; i < N_WIN - 2; i++) {
			win_t *w = &M->win[i];
			w->ctrl = (uint16_t)(1 | 1 << 1 | 8 | 200 << 8);
			w->x = (int16_t)(20 + i * (800 / (N_WIN - 2))); w->y = 0; w->w = 9; w->h = 600; w->stride = 16; w->base = (16u << 20) + 0x10000u * i + 1;
		}
		win_t *a = &M->win[N_WIN - 2], *b = &M->win[N_WIN - 1];
		a->ctrl = (uint16_t)(1 | 2 << 1 | 8 | 255 << 8); a->x = 0; a->y = 0; a->w = 800; a->h = 600; a->stride = 1600; a->base = 20u << 20;
		b->ctrl = (uint16_t)(1 | 255 << 8); b->x = 0; b->y = 0; b->w = 800; b->h = 600; b->stride = 1600; b->base = 24u << 20;
	}
	for (int i = 0; i < 4; i++) {
		spr_t *s = &M->spr[i];
		s->ctrl = heavy ? 1 : rnd() % 2;
		s->x = (int16_t)((int)(rnd() % 860) - 40);
		s->y = (int16_t)((int)(rnd() % 660) - 40);
		s->base = (30u << 20) + ((rnd() % 0x100000) & ~1u);
	}
	vreg(0x00, M->mode);
	vreg(0x04, (uint16_t)(M->backcol >> 16)); vreg(0x06, (uint16_t)M->backcol);
	for (int i = 0; i < 256; i++) { vreg(0x400 + 4 * i, (uint16_t)(M->palette[i] >> 16)); vreg(0x402 + 4 * i, (uint16_t)M->palette[i]); }
	for (int i = 0; i < N_WIN; i++) {
		win_t *w = &M->win[i];
		uint32_t b = 0x1000 + 0x20 * i;
		vreg(b + 0, w->ctrl); vreg(b + 2, (uint16_t)w->x); vreg(b + 4, (uint16_t)w->y); vreg(b + 6, w->w); vreg(b + 8, w->h);
		vreg(b + 0xC, (uint16_t)(w->base >> 16)); vreg(b + 0xE, (uint16_t)w->base); vreg(b + 0x10, w->stride);
	}
	for (int i = 0; i < 4; i++) {
		spr_t *s = &M->spr[i];
		uint32_t b = 0x1200 + 0x10 * i;
		vreg(b + 0, s->ctrl); vreg(b + 2, (uint16_t)s->x); vreg(b + 4, (uint16_t)s->y);
		vreg(b + 8, (uint16_t)(s->base >> 16)); vreg(b + 0xA, (uint16_t)s->base);
	}
	// read back: MODE, BACKCOL; write-only registers read 0
	if (gio(0, 0x00, 0) != M->mode) ERR("MODE read");
	if (gio(0, 0x04, 0) != (M->backcol >> 16) || gio(0, 0x06, 0) != (uint16_t)M->backcol) ERR("BACKCOL read");
	if (gio(0, 0x1000, 0) != 0 || gio(0, 0x400, 0) != 0) ERR("write-only register read not 0");
}

// VRAM through the window (low 2 MB) + one blit (2..4 MB)
static void cpu_traffic()
{
	for (int i = 0; i < 64; i++) {
		uint32_t a = (rnd() % (2u << 20)) & ~1u;
		int be = 1 + rnd() % 3;
		uint16_t v = (uint16_t)rnd();
		vram(1, a, v, be);
		if (be & 2) M->vram[a] = (uint8_t)(v >> 8);
		if (be & 1) M->vram[a + 1] = (uint8_t)v;
		uint32_t r = (rnd() % (2u << 20)) & ~1u;
		uint16_t want = (uint16_t)(M->vram[r] << 8 | M->vram[r + 1]);
		uint16_t got = vram(0, r, 0, 3);
		if (got != want) ERR("VRAM read %06X: %04X want %04X", r, got, want);
	}
	int op = 1 + rnd() % 6;
	uint16_t W = (uint16_t)(1 + rnd() % 300), H = (uint16_t)(1 + rnd() % 40);
	uint16_t sstr = (uint16_t)((op == 5 ? (W + 1) / 2 : 2 * W) + 2 * (rnd() % 8));
	uint16_t dstr = (uint16_t)(2 * W + 2 * (rnd() % 8));
	uint32_t src = (2u << 20) + ((rnd() % (900u << 10)) & ~1u), dst = (3u << 20) + ((rnd() % (900u << 10)) & ~1u);
	uint32_t col = rnd(), col2 = rnd();
	uint16_t key = (uint16_t)(M->vram[src] << 8 | M->vram[src + 1]);
	M->b_src = src; M->b_dst = dst; M->b_sstride = sstr; M->b_dstride = dstr; M->b_w = W; M->b_h = H;
	M->b_color = col; M->b_color2 = col2; M->b_key = key;
	blit_reg_write(0x00, (uint16_t)op);
	breg(0x04, (uint16_t)(src >> 16)); breg(0x06, (uint16_t)src); breg(0x08, (uint16_t)(dst >> 16)); breg(0x0A, (uint16_t)dst);
	breg(0x0C, sstr); breg(0x0E, dstr); breg(0x10, W); breg(0x12, H);
	breg(0x14, (uint16_t)(col >> 16)); breg(0x16, (uint16_t)col); breg(0x18, (uint16_t)(col2 >> 16)); breg(0x1A, (uint16_t)col2); breg(0x1C, key);
	int done = 0;
	t->gio_req = 1; t->gio_we = 1; t->gio_addr = 0x10000; t->gio_wdata = op;
	do { cpu_clock(); done |= t->blit_done; } while (!t->gio_ack);
	t->gio_req = 0;
	cpu_clock(); done |= t->blit_done;
	if (!(gio(0, 0x10002, 0) & 1) && !done) { /* already finished: fine */ }
	uint64_t c0 = cpu_n;
	while (!done) { cpu_clock(); done |= t->blit_done; if (cpu_n - c0 > 2000000) { ERR("blit_done never came"); break; } }
	if (gio(0, 0x10002, 0) & 1) ERR("STATUS busy after blit_done");
}

static void run_to_frame_end()            // until a captured frame is complete
{
	cap_done = 0;
	uint64_t s0 = step_n;
	while (!cap_done) { step(); if (step_n - s0 > 40000000ull) { ERR("no frame"); exit(1); } }
}

// Д0: a palette write in the middle of a frame. A full screen CLUT8 window of colour 1; palette[1] is
// changed k CPU clocks after LINE = 300 is read: where the beam is then, the first pixel of the new colour.
static int pal_test(int windows)
{
	memset(M->win, 0, sizeof M->win);
	for (int i = 0; i < 4; i++) vreg(0x1200 + 0x10 * i, 0);
	for (int i = 0; i < N_WIN; i++) vreg(0x1000 + 0x20 * i, 0);
	memset(sd + (16u << 20), 1, 800 * 600);
	uint32_t b = 0x1000 + 0x20 * (N_WIN - 1);
	vreg(b + 2, 0); vreg(b + 4, 0); vreg(b + 6, 800); vreg(b + 8, 600);
	vreg(b + 0xC, 0x0100); vreg(b + 0xE, 0); vreg(b + 0x10, 800); vreg(b, 1 | 1 << 1 | 255 << 8);
	for (int i = 0; i < windows; i++) {      // small windows with shadows on every line: a busier line
		b = 0x1000 + 0x20 * i;
		vreg(b + 2, (uint16_t)(400 + 50 * i)); vreg(b + 4, 0); vreg(b + 6, 9); vreg(b + 8, 600);
		vreg(b + 0xC, 0x0100); vreg(b + 0xE, 0); vreg(b + 0x10, 800); vreg(b, 1 | 1 << 1 | 8 | 200 << 8);
	}
	vreg(0x404, 0); vreg(0x406, 0x00FF);
	int vb = vbl_count;
	while (vbl_count < vb + 2) step();
	uint64_t wmin = ~0ull, wmax = 0, wsum = 0; int wn = 0;
	for (int n = 0; n < 14; n++) {
		uint16_t was = n & 1 ? 0xFF00 : 0x00FF, now = (uint16_t)~was;
		int vs0 = vs_pulses;
		while (vs_pulses == vs0) step();
		py = 0; px = 0; cap_on = 1; cap_done = 0;
		while (!t->de) step();
		uint64_t de0 = pix_n;                // the beam's position: pixel clocks from the first pixel
		while ((gio(0, 0x02, 0) & 0x3FF) != 300) ;
		for (int k = 0; k < n * 50; k++) cpu_clock();
		uint64_t c0 = cpu_n;
		vreg(0x406, now);
		uint64_t w = cpu_n - c0, beam = pix_n - de0;
		for (int k = 0; k < 40; k++) { uint64_t c1 = cpu_n; vreg(0x410, 0); uint64_t v = cpu_n - c1; if (v < wmin) wmin = v; if (v > wmax) wmax = v; wsum += v; wn++; }
		while (!cap_done) step();
		int fx = -1, fy = -1, mixed = 0;
		for (int y = 0; y < 600; y++) {
			int x = 0;
			bool nw = (uint16_t)(frame[y][x][1] << 8 | frame[y][x][2]) == now;
			if (fy < 0) for (; x < (windows ? 400 : 800); x++) if ((uint16_t)(frame[y][x][1] << 8 | frame[y][x][2]) == now) { fx = x; fy = y; break; }
			if (fy >= 0 && y > fy && !nw) mixed++;
		}
		printf("pal: write of %d clocks ends at line %d + %4d px -> first new pixel: line %d x %d (%+d lines)%s\n", (int)w,
		       (int)(beam / 1056), (int)(beam % 1056), fy, fx, fy - (int)(beam / 1056), mixed ? " MIXED" : "");
	}
	printf("pal: %d windows, register write min %d max %d mean %.2f CPU clocks, late lines %d\n", windows + 1, (int)wmin, (int)wmax, (double)wsum / wn, t->late_lines);
	// VRAM window writes with the display running
	uint64_t c0 = cpu_n; int n = 4000;
	for (int i = 0; i < n; i++) vram(1, (uint32_t)i * 2, (uint16_t)i, 3);
	printf("vram: %d sequential word writes, mean %.2f CPU clocks\n", n, (double)(cpu_n - c0) / n);
	return errors ? 1 : 0;
}

int main(int argc, char **argv)
{
	int scenes = argc > 1 ? atoi(argv[1]) : 2;
	rng = argc > 2 ? (uint32_t)atoi(argv[2]) : 1;
	heavy = argc > 3 && !strcmp(argv[3], "heavy");
	M = (machine_t *)calloc(1, sizeof *M);
	M->quiet = 1;
	sd = (uint8_t *)malloc(VRAM_SIZE);
	for (uint32_t i = 0; i < VRAM_SIZE; i += 4) { uint32_t r = rnd(); memcpy(M->vram + i, &r, 4); }
	memcpy(sd, M->vram, VRAM_SIZE);
	t = new Vmv_gpu;
	t->rst = 1; t->rst_pix = 1; t->rst_cpu = 1;
	for (int i = 0; i < 100; i++) step();
	t->rst = 0; t->rst_pix = 0; t->rst_cpu = 0;
	px = 0; py = 0; errors = 0;
	while (!t->sd_ready) step();
	if (argc > 3 && !strcmp(argv[3], "pal")) return pal_test(scenes);   // run_disp.sh <more windows> 1 pal
	long bad = 0;
	for (int n = 0; n < scenes; n++) {
		scene(n);
		cpu_traffic();
		// LINE: increasing within a frame, bit 15 from line 600
		uint16_t l0 = gio(0, 0x02, 0);
		if ((l0 & 0x3FF) >= 628 || ((l0 & 0x8000) != 0) != ((l0 & 0x3FF) >= 600)) ERR("LINE %04X", l0);
		// the registers written now are latched at the end of this frame's vblank: skip one frame, capture the next
		int vbl0 = vbl_count;
		while (vbl_count == vbl0) step();     // start of vblank (line 600)
		cap_on = 0;
		int vs0 = vs_pulses;
		while (vs_pulses == vs0) step();      // the vsync of this vblank
		py = 0; px = 0; cap_on = 1;
		run_to_frame_end();
		video_latch();
		static uint8_t rgb[1024 * 768 * 3];
		int W, H;
		video_render(rgb, &W, &H);
		for (int y = 0; y < 600; y++)
			for (int x = 0; x < 800; x++)
				if (memcmp(frame[y][x], rgb + 3 * (y * 800 + x), 3) && bad++ < 8)
					printf("scene %d y %d x %d: rtl %02X%02X%02X emu %02X%02X%02X\n", n, y, x,
					       frame[y][x][0], frame[y][x][1], frame[y][x][2], rgb[3 * (y * 800 + x)], rgb[3 * (y * 800 + x) + 1], rgb[3 * (y * 800 + x) + 2]);
		if (memcmp(sd, M->vram, 4u << 20)) {
			uint32_t i = 0; while (sd[i] == M->vram[i]) i++;
			ERR("VRAM differs at %X", i);
			memcpy(sd, M->vram, 4u << 20);
		}
	}
	if (vbl_count < scenes * 2) ERR("vbl count %d", vbl_count);
	if (t->late_lines) ERR("late lines %d", t->late_lines);
	printf("%s: %d scenes%s, %ld bad pixels, %ld errors, %d frames (vsync), %d vbl, late lines %d, %.1f M clocks of 100 MHz\n",
	       bad || errors ? "FAIL" : "OK", scenes, heavy ? " (heavy)" : "", bad, errors, vs_pulses, vbl_count, t->late_lines, mem_n / 1e6);
	return bad || errors ? 1 : 0;
}
