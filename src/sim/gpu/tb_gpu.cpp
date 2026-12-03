// Ф2.2: mv_comp + mv_blit + CPU window on mv_sdram with an SDRAM model that checks the command timing
// (tRCD tRP tRAS tRC tWR tRFC, refresh interval, open rows) against the emulator's C model (gpu.c).
//   [TB_MHZ=85.7] tb_gpu [scenes] [seed] [heavy]   (TB_MHZ: the memory clock -> the line period in clocks)
// Phase A, per scene: lines as fast as they go (compositor alone) -> pixel compare.
// Phase B, per scene: 300 consecutive lines paced as the display (LINE_CLK clocks each), the blitter runs random ops in the low
//   2 MB and the CPU window random reads / writes in 2..4 MB, all at once -> lines, memory and CPU reads compared;
//   prints line time, the lag behind the display, blitter Mpx/s and CPU latency under contention.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include "Vmv_gpu_tb.h"
#include "Vmv_gpu_tb___024root.h"
#include "verilated.h"
extern "C" {
#include "malvina.h"
void blit_reg_write(uint32_t off, uint16_t v);
}

machine_t *M;
extern "C" double machine_now_us(void) { return 0; }
extern "C" void machine_update_irq(void) {}
extern "C" void machine_poll_events(void) {}

static Vmv_gpu_tb *t;
static uint64_t clk_n;
static uint32_t rng = 1;
static uint32_t rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static long errors;
#define ERR(...) do { if (errors++ < 20) { printf("ERROR: " __VA_ARGS__); printf("\n"); } } while (0)

// ------------------------------------------------------------------ SDRAM model
enum { CL = 2, T_RCD = 2, T_RP = 2, T_RAS = 5, T_RC = 7, T_WR = 2, T_RFC = 7, REF_MAX = 1600 };
static uint8_t *sd;                       // 32 MB, big-endian words like VRAM
static int64_t open_row[4] = { -1, -1, -1, -1 };
static int64_t t_act[4] = { -100, -100, -100, -100 }, t_pre[4], t_wr[4], t_ref = -100, last_ref = 0;
static int pend_v[8];
static uint16_t pend_d[8];
static long n_ref;

static void sd_edge(int64_t c)            // the command visible now is latched at edge c
{
	int cmd = (t->sd_ras_n << 2) | (t->sd_cas_n << 1) | t->sd_we_n;
	if (t->sd_cs_n) cmd = 7;
	int b = t->sd_ba;
	if (cmd != 7 && c - t_ref < T_RFC) ERR("command %d %lld clocks after REFRESH", cmd, (long long)(c - t_ref));
	switch (cmd) {
	case 3: // ACT
		if (open_row[b] >= 0) ERR("ACT to open bank %d", b);
		if (c - t_pre[b] < T_RP) ERR("tRP bank %d: %lld", b, (long long)(c - t_pre[b]));
		if (c - t_act[b] < T_RC) ERR("tRC bank %d: %lld", b, (long long)(c - t_act[b]));
		open_row[b] = t->sd_a; t_act[b] = c;
		break;
	case 5: case 4: { // READ / WRITE
		if (open_row[b] < 0) { ERR("%s to closed bank %d", cmd == 5 ? "READ" : "WRITE", b); break; }
		if (c - t_act[b] < T_RCD) ERR("tRCD bank %d: %lld", b, (long long)(c - t_act[b]));
		if (t->sd_a & 0x400) ERR("auto precharge not expected");
		uint32_t a = ((uint32_t)b << 23 | (uint32_t)open_row[b] << 10 | (uint32_t)(t->sd_a & 511) << 1);
		if (cmd == 5) {
			if (t->sd_dq_oe) ERR("READ with dq_oe");
			int k = (int)((c + CL) & 7);
			pend_v[k] = 1; pend_d[k] = (uint16_t)(sd[a] << 8 | sd[a + 1]);
		} else {
			if (!t->sd_dq_oe) ERR("WRITE without dq_oe");
			if (!(t->sd_dqm & 2)) sd[a] = (uint8_t)(t->sd_dq_o >> 8);
			if (!(t->sd_dqm & 1)) sd[a + 1] = (uint8_t)t->sd_dq_o;
			t_wr[b] = c;
		}
		break;
	}
	case 2: // PRE
		for (int k = 0; k < 4; k++) {
			if (!(t->sd_a & 0x400) && k != b) continue;
			if (open_row[k] >= 0) {
				if (c - t_act[k] < T_RAS) ERR("tRAS bank %d: %lld", k, (long long)(c - t_act[k]));
				if (c - t_wr[k] <= T_WR) ERR("tWR bank %d: %lld", k, (long long)(c - t_wr[k]));
			}
			open_row[k] = -1; t_pre[k] = c;
		}
		break;
	case 1: // REF
		for (int k = 0; k < 4; k++) {
			if (open_row[k] >= 0) ERR("REFRESH with bank %d open", k);
			if (c - t_pre[k] < T_RP) ERR("tRP before REFRESH");
		}
		if (n_ref > 2 && c - last_ref > REF_MAX) ERR("refresh gap %lld", (long long)(c - last_ref));
		t_ref = last_ref = c; n_ref++;
		break;
	default: break;
	}
}

// ------------------------------------------------------------------ CPU window traffic (2..4 MB)
static int cpu_on;
static int cpu_state;                     // 0 idle, 1 waiting for ack
static int cpu_gap;
static uint16_t cpu_want;
static int cpu_rd;
static uint64_t cpu_t0, cpu_lat_max, cpu_lat_sum, cpu_n;

static void cpu_comb()
{
	if (!cpu_on) { if (!cpu_state) t->p1_req = 0; return; }   // an access in flight keeps its request
	if (cpu_state == 0 && cpu_gap-- <= 0) {
		uint32_t a = (2u << 20) + ((rnd() % (2u << 20)) & ~1u);
		cpu_rd = rnd() % 2;
		t->p1_addr = a; t->p1_we = !cpu_rd; t->p1_be = cpu_rd ? 3 : 1 + rnd() % 3;
		t->p1_wdata = (uint16_t)rnd();
		if (!cpu_rd) {                    // the reference: the emulator's VRAM
			if (t->p1_be & 2) M->vram[a] = (uint8_t)(t->p1_wdata >> 8);
			if (t->p1_be & 1) M->vram[a + 1] = (uint8_t)t->p1_wdata;
		} else cpu_want = (uint16_t)(M->vram[a] << 8 | M->vram[a + 1]);
		t->p1_req = 1; cpu_state = 1; cpu_t0 = clk_n;
	}
}

static void cpu_after_edge()
{
	if (cpu_state == 1 && t->p1_ack) {
		if (cpu_rd && t->p1_rdata != cpu_want) ERR("CPU read %06X: %04X want %04X", t->p1_addr, t->p1_rdata, cpu_want);
		uint64_t l = clk_n - cpu_t0;
		cpu_lat_sum += l; cpu_n++;
		if (l > cpu_lat_max) cpu_lat_max = l;
		t->p1_req = 0; cpu_state = 0;
		cpu_gap = 8 + rnd() % 40;         // the CPU: ~25 MHz, a window access every few of its clocks
	}
}

// ------------------------------------------------------------------ clock
static int line_done_n;
static uint64_t line_done_clk;
static void tick()
{
	cpu_comb();
	int k = (int)((clk_n + 1) & 7);       // data for the clock after this edge
	t->sd_dq_i = pend_v[k] ? pend_d[k] : 0xDEAD;
	pend_v[k] = 0;
	t->clk = 0; t->eval();
	sd_edge((int64_t)clk_n + 1);
	t->clk = 1; t->eval();
	clk_n++;
	if (t->line_done) { line_done_n++; line_done_clk = clk_n; }   // pulses inside other helpers' ticks count too
	cpu_after_edge();
}

static void creg(uint32_t off, uint16_t v) { t->c_reg_we = 1; t->c_reg_a = off >> 1; t->c_reg_d = v; tick(); t->c_reg_we = 0; }
static void breg(int idx, uint16_t v) { t->b_reg_we = 1; t->b_reg_a = idx; t->b_reg_d = v; tick(); t->b_reg_we = 0; }

// ------------------------------------------------------------------ scenes (window sources in 16..31 MB)
static int heavy;
static void scene(int n)
{
	memset(M->win, 0, sizeof M->win);
	memset(M->spr, 0, sizeof M->spr);
	M->mode = 0;                          // 800x600: the line budget that counts
	M->backcol = rnd() & 0xFFFFFF;
	for (int i = 0; i < 256; i++) M->palette[i] = rnd() & 0xFFFFFF;
	int nw = 1 + rnd() % N_WIN;
	for (int i = 0; i < N_WIN; i++) {
		win_t *w = &M->win[i];
		if ((int)(rnd() % N_WIN) >= nw) continue;
		int fmt = rnd() % 3;
		int alpha = rnd() % 4 == 0 ? (int)(rnd() % 256) : 255;
		w->ctrl = (uint16_t)(1 | fmt << 1 | (rnd() % 2 ? 8 : 0) | alpha << 8);
		w->w = (uint16_t)(1 + rnd() % (n % 5 == 0 ? 12 : 500));
		w->h = (uint16_t)(1 + rnd() % (n % 5 == 0 ? 12 : 400));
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
	creg(0x00, M->mode);
	creg(0x04, (uint16_t)(M->backcol >> 16)); creg(0x06, (uint16_t)M->backcol);
	for (int i = 0; i < 256; i++) { creg(0x400 + 4 * i, (uint16_t)(M->palette[i] >> 16)); creg(0x402 + 4 * i, (uint16_t)M->palette[i]); }
	for (int i = 0; i < N_WIN; i++) {
		win_t *w = &M->win[i];
		uint32_t b = 0x1000 + 0x20 * i;
		creg(b + 0, w->ctrl); creg(b + 2, (uint16_t)w->x); creg(b + 4, (uint16_t)w->y); creg(b + 6, w->w); creg(b + 8, w->h);
		creg(b + 0xC, (uint16_t)(w->base >> 16)); creg(b + 0xE, (uint16_t)w->base); creg(b + 0x10, w->stride);
	}
	for (int i = 0; i < 4; i++) {
		spr_t *s = &M->spr[i];
		uint32_t b = 0x1200 + 0x10 * i;
		creg(b + 0, s->ctrl); creg(b + 2, (uint16_t)s->x); creg(b + 4, (uint16_t)s->y);
		creg(b + 8, (uint16_t)(s->base >> 16)); creg(b + 0xA, (uint16_t)s->base);
	}
	t->latch = 1; tick(); t->latch = 0;
	{ uint64_t c0 = clk_n; while (t->latch_busy) { tick(); if (clk_n - c0 > 100000) { printf("latch hang\n"); exit(1); } } }
	video_latch();
}

// ------------------------------------------------------------------ blitter ops (low 2 MB)
static int blit_on, blit_active;
static uint64_t blit_t0, blit_px[7], blit_clk[7];
static int blit_op;
static uint32_t blit_W, blit_H;

static void blit_start()
{
	int op = 1 + rnd() % 6;
	uint16_t W = (uint16_t)(1 + rnd() % 400), H = (uint16_t)(1 + rnd() % 60);
	uint16_t sstr = (uint16_t)((op == 5 ? (W + 1) / 2 : 2 * W) + 2 * (rnd() % 8));
	uint16_t dstr = (uint16_t)(2 * W + 2 * (rnd() % 8));
	uint32_t src = (rnd() % (900u << 10)) & ~1u, dst = (1u << 20) + ((rnd() % (900u << 10)) & ~1u);
	if (op == 5 && rnd() % 2) src |= 1;
	uint32_t col = rnd() | (rnd() % 2 ? 0xFF000000u : 0), col2 = rnd();
	uint16_t key = (uint16_t)(M->vram[src] << 8 | M->vram[src + 1]);
	M->b_src = src; M->b_dst = dst; M->b_sstride = sstr; M->b_dstride = dstr; M->b_w = W; M->b_h = H;
	M->b_color = col; M->b_color2 = col2; M->b_key = key;
	blit_reg_write(0x00, (uint16_t)op);
	breg(2, (uint16_t)(src >> 16)); breg(3, (uint16_t)src); breg(4, (uint16_t)(dst >> 16)); breg(5, (uint16_t)dst);
	breg(6, sstr); breg(7, dstr); breg(8, W); breg(9, H);
	breg(10, (uint16_t)(col >> 16)); breg(11, (uint16_t)col); breg(12, (uint16_t)(col2 >> 16)); breg(13, (uint16_t)col2); breg(14, key);
	t->b_reg_we = 1; t->b_reg_a = 0; t->b_reg_d = (uint16_t)op; tick(); t->b_reg_we = 0;
	blit_active = 1; blit_t0 = clk_n; blit_op = op; blit_W = W; blit_H = H;
}

static void blit_poll()
{
	if (blit_active && !t->b_busy && clk_n > blit_t0 + 2) {
		blit_active = 0;
		blit_px[blit_op] += (uint64_t)blit_W * blit_H; blit_clk[blit_op] += clk_n - blit_t0;
		if (memcmp(sd, M->vram, 2u << 20)) {
			uint32_t i = 0; while (sd[i] == M->vram[i]) i++;
			ERR("blit op %d W %u H %u: memory differs at %X", blit_op, blit_W, blit_H, i);
			memcpy(sd, M->vram, 2u << 20);
		}
	}
	if (blit_on && !blit_active) blit_start();
}

// ------------------------------------------------------------------ lines
static uint8_t rgb[1024 * 768 * 3];
static long bad_px;

static void check_line(int y, int W)
{
	t->obank = y & 1;
	for (int x = 0; x < W; x++) {
		t->ox = (uint16_t)x;
		t->oclk = 0; t->eval();           // the read port has its own clock (pixel clock on the board)
		t->oclk = 1; t->eval();
		uint32_t got = t->orgb;
		const uint8_t *e = rgb + 3 * (y * W + x);
		uint32_t want = (uint32_t)(e[0] << 16 | e[1] << 8 | e[2]);
		if (got != want && bad_px == 0) {
			printf("backcol %06X\n", M->backcol);
			for (int i = 0; i < N_WIN; i++) { win_t *w = &M->win[i]; if (w->ctrl & 1) printf("win %d ctrl %04X x %d y %d w %d h %d stride %d base %X\n", i, w->ctrl, w->x, w->y, w->w, w->h, w->stride, w->base); }
		}
		if (got != want && bad_px++ < 8) printf("line %d x %d: rtl %06X emu %06X\n", y, x, got, want);
	}
}

int main(int argc, char **argv)
{
	int scenes = argc > 1 ? atoi(argv[1]) : 4;
	rng = argc > 2 ? (uint32_t)atoi(argv[2]) : 1;
	heavy = argc > 3 && !strcmp(argv[3], "heavy");
	int LINE_CLK = 2640;                  // 800x600@60 at 100 MHz (TB_MHZ=85.7: 2263)
	if (getenv("TB_MHZ")) LINE_CLK = (int)(26.4 * atof(getenv("TB_MHZ")));
	M = (machine_t *)calloc(1, sizeof *M);
	M->quiet = 1;
	sd = (uint8_t *)malloc(VRAM_SIZE);
	for (uint32_t i = 0; i < VRAM_SIZE; i += 4) { uint32_t r = rnd(); memcpy(M->vram + i, &r, 4); }
	memcpy(sd, M->vram, VRAM_SIZE);
	t = new Vmv_gpu_tb;
	t->rst = 1; tick(); tick(); t->rst = 0;
	while (!t->ready) { tick(); if (clk_n > 100000) { printf("no ready\n"); return 1; } }
	fprintf(stderr, "ready at %llu\n", (unsigned long long)clk_n);
	uint64_t a_worst = 0, a_sum = 0, a_n = 0, b_worst = 0, lag_max = 0;
	long lines_late = 0;
	for (int n = 0; n < scenes; n++) {
		scene(n);
		fprintf(stderr, "scene %d at %llu\n", n, (unsigned long long)clk_n);
		int W, H;
		video_render(rgb, &W, &H);
		for (int phase = 0; phase < 2; phase++) {
			blit_on = cpu_on = phase == 1;
			// phase B: 300 consecutive lines (the line buffer banks alternate by line parity)
			int issued = 0, done = 0, ny = 0;
			int ys[700];
			int y0 = phase == 0 ? 0 : (int)(rnd() % (unsigned)(H - 300)), y1 = phase == 0 ? H : y0 + 300;
			for (int y = y0; y < y1; y++) ys[ny++] = y;
			uint64_t last = clk_n, t0 = clk_n, next = clk_n;
			uint64_t starts[700];
			while (done < ny) {
				blit_poll();
				int can = issued < ny && !t->line_busy && issued - done < 2 && (phase == 0 || clk_n >= next);
				if (can) {
					if (phase == 1) {
						uint64_t lag = clk_n - next;
						if (lag > lag_max) lag_max = lag;
						next += LINE_CLK;
					}
					starts[issued] = clk_n;
					t->line_y = (uint16_t)ys[issued++]; t->line_start = 1; tick(); t->line_start = 0;
				} else tick();
				if (clk_n - last > 200000) {
					auto *r = t->rootp;
					printf("hang scene %d phase %d: issued %d done %d line_busy %d blit busy %d op %d W %u H %u cpu %d | sdram st %d cur %d b0 %d n0 %d b2 %d n2 %d p0_req %d p2_req %d\n",
					       n, phase, issued, done, t->line_busy, t->b_busy, blit_op, blit_W, blit_H, cpu_state,
					       r->mv_gpu_tb__DOT__sdram__DOT__st, r->mv_gpu_tb__DOT__sdram__DOT__cur, r->mv_gpu_tb__DOT__sdram__DOT__b0,
					       r->mv_gpu_tb__DOT__sdram__DOT__n0, r->mv_gpu_tb__DOT__sdram__DOT__b2, r->mv_gpu_tb__DOT__sdram__DOT__n2,
					       r->mv_gpu_tb__DOT__c_req, r->mv_gpu_tb__DOT__b_req);
					printf("  wt %d ras_t %d st_next %d comp fe %d\n", r->mv_gpu_tb__DOT__sdram__DOT__wt, r->mv_gpu_tb__DOT__sdram__DOT__ras_t,
					       r->mv_gpu_tb__DOT__sdram__DOT__st_next, r->mv_gpu_tb__DOT__comp__DOT__fe);
					return 1;
				}
				if (!line_done_n) continue;
				line_done_n--;
				uint64_t c = line_done_clk - last; last = line_done_clk;
				if (phase == 0) { if (done) { a_sum += c; a_n++; if (c > a_worst) a_worst = c; } }
				else {
					uint64_t d = line_done_clk - starts[done];
					if (d > b_worst) b_worst = d;
					if (d > 2 * (uint64_t)LINE_CLK) lines_late++;
				}
				check_line(ys[done++], W);
			}
			(void)t0;
		}
		blit_on = cpu_on = 0;
		{ uint64_t c0 = clk_n; while (blit_active || cpu_state) { tick(); blit_poll(); if (clk_n - c0 > 2000000) { printf("drain hang blit %d cpu %d\n", blit_active, cpu_state); exit(1); } } }
	}
	// the CPU area at the end
	if (memcmp(sd + (2u << 20), M->vram + (2u << 20), 2u << 20)) ERR("CPU window area differs");
	printf("%s: %d scenes%s, %ld bad pixels, %ld timing / data errors, %ld refreshes\n",
	       bad_px || errors ? "FAIL" : "OK", scenes, heavy ? " (heavy)" : "", bad_px, errors, n_ref);
	printf("  compositor alone: clocks between lines avg %.0f, worst %llu (budget %d)\n",
	       a_n ? (double)a_sum / a_n : 0, (unsigned long long)a_worst, LINE_CLK);
	printf("  with blitter + CPU: line start -> done worst %llu, start lag behind the display worst %llu, lines over 2 periods %ld\n",
	       (unsigned long long)b_worst, (unsigned long long)lag_max, lines_late);
	printf("  blitter Mpx/s at 100 MHz under the display:");
	static const char *nm[7] = { "-", "FILL", "COPY", "KEY", "BLEND", "GLYPH", "GRADV" };
	for (int k = 1; k < 7; k++) if (blit_clk[k]) printf(" %s %.1f", nm[k], 100.0 * blit_px[k] / blit_clk[k]);
	printf("\n  CPU window: %llu accesses, latency avg %.0f, worst %llu clocks of 100 MHz\n",
	       (unsigned long long)cpu_n, cpu_n ? (double)cpu_lat_sum / cpu_n : 0, (unsigned long long)cpu_lat_max);
	return bad_px || errors ? 1 : 0;
}
