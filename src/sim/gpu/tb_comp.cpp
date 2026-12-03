// mv_comp against the emulator's compositor (src/emu/gpu.c video_render), line by line.
//   tb_comp [scenes] [seed] [gap%] [heavy]   random scenes: windows (all formats, alpha, shadows, off-screen),
//                                     sprites, palette, both modes; memory with random wait gaps
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include "Vmv_comp.h"
#include "verilated.h"
extern "C" {
#include "malvina.h"
}

machine_t *M;
extern "C" double machine_now_us(void) { return 0; }
extern "C" void machine_update_irq(void) {}
extern "C" void machine_poll_events(void) {}

static Vmv_comp *t;
static uint64_t clocks;
static uint32_t rng = 1;
static uint32_t rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static int gap_pct = 10;
static uint32_t mrng = 12345;
static uint32_t mrnd() { mrng ^= mrng << 13; mrng ^= mrng >> 17; mrng ^= mrng << 5; return mrng; }

// memory model: one request at a time, ack after 0..3 clocks, data after 6, random gaps
static int m_state, m_wait, m_left;
static uint32_t m_addr;

static void tick()
{
	// inputs for this edge
	t->mem_ack = 0;
	t->mem_rvalid = 0;
	if (m_state == 0 && t->mem_req) { m_state = 1; m_wait = mrnd() % 4; }
	if (m_state == 1) {
		if (m_wait-- == 0) { t->mem_ack = 1; m_addr = t->mem_addr; m_left = t->mem_len; m_state = 2; m_wait = 6; }
	} else if (m_state == 2) {
		if (m_wait > 0) m_wait--;
		else if ((int)(mrnd() % 100) >= gap_pct) {
			uint32_t a = m_addr & (VRAM_SIZE - 2);
			t->mem_rdata = (uint16_t)(M->vram[a] << 8 | M->vram[a + 1]);
			t->mem_rvalid = 1;
			m_addr += 2;
			if (--m_left == 0) m_state = 0;
		}
	}
	t->clk = 0; t->eval();
	t->clk = 1; t->eval();
	clocks++;
}

static void wr(uint32_t byte_off, uint16_t v)
{
	t->reg_we = 1; t->reg_a = byte_off >> 1; t->reg_d = v;
	tick();
	t->reg_we = 0;
}

static int heavy;
static void scene(int n)
{
	memset(M->win, 0, sizeof M->win);
	memset(M->spr, 0, sizeof M->spr);
	M->mode = rnd() % 3 == 0;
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
		int bpp = fmt == 1 ? 1 : 2;
		w->stride = (uint16_t)(w->w * bpp + (rnd() % 4) * 2);
		w->base = (rnd() % (VRAM_SIZE - 0x200000)) & ~1u;
		if (fmt == 1 && rnd() % 2) w->base |= 1;         // CLUT8 rows may start at odd bytes
	}
	for (int i = 0; i < 4; i++) {
		spr_t *s = &M->spr[i];
		s->ctrl = rnd() % 2;
		s->x = (int16_t)((int)(rnd() % 860) - 40);
		s->y = (int16_t)((int)(rnd() % 660) - 40);
		s->base = (rnd() % (VRAM_SIZE - 4096)) & ~1u;
	}
	// to the RTL
	wr(0x00, M->mode);
	wr(0x04, (uint16_t)(M->backcol >> 16)); wr(0x06, (uint16_t)M->backcol);
	for (int i = 0; i < 256; i++) { wr(0x400 + 4 * i, (uint16_t)(M->palette[i] >> 16)); wr(0x402 + 4 * i, (uint16_t)M->palette[i]); }
	for (int i = 0; i < N_WIN; i++) {
		win_t *w = &M->win[i];
		uint32_t b = 0x1000 + 0x20 * i;
		wr(b + 0, w->ctrl); wr(b + 2, (uint16_t)w->x); wr(b + 4, (uint16_t)w->y); wr(b + 6, w->w); wr(b + 8, w->h);
		wr(b + 0xC, (uint16_t)(w->base >> 16)); wr(b + 0xE, (uint16_t)w->base); wr(b + 0x10, w->stride);
	}
	for (int i = 0; i < 4; i++) {
		spr_t *s = &M->spr[i];
		uint32_t b = 0x1200 + 0x10 * i;
		wr(b + 0, s->ctrl); wr(b + 2, (uint16_t)s->x); wr(b + 4, (uint16_t)s->y);
		wr(b + 8, (uint16_t)(s->base >> 16)); wr(b + 0xA, (uint16_t)s->base);
	}
	if (heavy) {   // worst line: N_WIN - 2 narrow translucent shadowed stripes, full-screen translucent ARGB, full-screen 565, 4 sprites
		int Wd = M->mode ? 640 : 800, Hd = M->mode ? 480 : 600;
		for (int i = 0; i < N_WIN; i++) M->win[i].ctrl = 0;
		for (int i = 0; i < N_WIN - 2; i++) {
			win_t *w = &M->win[i];
			w->ctrl = (uint16_t)(1 | 1 << 1 | 8 | 200 << 8);    /* CLUT8 alpha 200, shadow */
			w->x = (int16_t)(20 + i * (Wd / (N_WIN - 2))); w->y = 0; w->w = 9; w->h = (uint16_t)Hd;
			w->stride = 16; w->base = 0x100000u + 0x10000u * i + 1;
		}
		win_t *a = &M->win[N_WIN - 2], *b = &M->win[N_WIN - 1];
		a->ctrl = (uint16_t)(1 | 2 << 1 | 8 | 255 << 8); a->x = 0; a->y = 0; a->w = (uint16_t)Wd; a->h = (uint16_t)Hd;
		a->stride = (uint16_t)(2 * Wd); a->base = 0x400000;
		b->ctrl = (uint16_t)(1 | 255 << 8); b->x = 0; b->y = 0; b->w = (uint16_t)Wd; b->h = (uint16_t)Hd;
		b->stride = (uint16_t)(2 * Wd); b->base = 0x800001u & ~1u;
		for (int i = 0; i < 4; i++) { spr_t *q = &M->spr[i]; q->ctrl = 1; q->x = (int16_t)(100 + 150 * i); q->y = (int16_t)(n * 7 % (Hd - 40)); }
		for (int i = 0; i < N_WIN; i++) {
			win_t *w = &M->win[i];
			uint32_t bb = 0x1000 + 0x20 * i;
			wr(bb + 0, w->ctrl); wr(bb + 2, (uint16_t)w->x); wr(bb + 4, (uint16_t)w->y); wr(bb + 6, w->w); wr(bb + 8, w->h);
			wr(bb + 0xC, (uint16_t)(w->base >> 16)); wr(bb + 0xE, (uint16_t)w->base); wr(bb + 0x10, w->stride);
		}
		for (int i = 0; i < 4; i++) {
			spr_t *q = &M->spr[i];
			uint32_t bb = 0x1200 + 0x10 * i;
			wr(bb + 0, q->ctrl); wr(bb + 2, (uint16_t)q->x); wr(bb + 4, (uint16_t)q->y);
		}
	}
	t->latch = 1; tick(); t->latch = 0;
	while (t->latch_busy) tick();
	video_latch();
}

int main(int argc, char **argv)
{
	int scenes = argc > 1 ? atoi(argv[1]) : 20;
	rng = argc > 2 ? (uint32_t)atoi(argv[2]) : 1;
	gap_pct = argc > 3 ? atoi(argv[3]) : 10;
	heavy = argc > 4 && !strcmp(argv[4], "heavy");
	M = (machine_t *)calloc(1, sizeof *M);
	for (uint32_t i = 0; i < VRAM_SIZE; i += 4) { uint32_t r = rnd(); memcpy(M->vram + i, &r, 4); }
	t = new Vmv_comp;
	t->rst = 1; tick(); tick(); t->rst = 0; tick();
	static uint8_t rgb[1024 * 768 * 3];
	long bad = 0, lines = 0;
	uint64_t worst = 0, total = 0;
	for (int n = 0; n < scenes; n++) {
		scene(n);
		int W, H;
		video_render(rgb, &W, &H);
		int step = scenes > 5 ? 3 : 1;                       // every third line on long runs
		// lines pipelined like the display does: the next line starts when the classify side is free
		int ys[1024], nl = 0;
		for (int y = n % step; y < H; y += step) ys[nl++] = y;
		int issued = 0, finished = 0;
		uint64_t c0 = clocks, last = clocks;
		while (finished < nl) {
			if (issued < nl && !t->line_busy && issued - finished < 2) {
				t->line_y = (uint16_t)ys[issued++]; t->line_start = 1; tick(); t->line_start = 0;
			} else tick();
			if (clocks - last > 100000) { printf("hang at scene %d line %d\n", n, ys[finished]); return 1; }
			if (!t->line_done) continue;
			int y = ys[finished++];
			uint64_t c = clocks - last;
			last = clocks;
			total += c; lines++;
			if (c > worst && finished > 1) worst = c;
			t->obank = y & 1;
			for (int x = 0; x < W; x++) {
				t->ox = (uint16_t)x;
				t->oclk = 0; t->eval(); t->oclk = 1; t->eval();   // output read clock only
				uint32_t got = t->orgb;
				const uint8_t *e = rgb + 3 * (y * W + x);
				uint32_t want = (uint32_t)(e[0] << 16 | e[1] << 8 | e[2]);
				if (got != want && bad++ < 10)
					printf("scene %d (%s) y %d x %d: rtl %06X emu %06X\n", n, M->mode ? "640" : "800", y, x, got, want);
			}
		}
		(void)c0;
	}
	printf("%s: %d scenes, %ld lines, %ld bad pixels; clocks between lines avg %.0f, worst %llu (gaps %d%%%s)\n",
	       bad ? "FAIL" : "OK", scenes, lines, bad, (double)total / lines, (unsigned long long)worst, gap_pct, heavy ? ", heavy" : "");
	delete t;
	return bad ? 1 : 0;
}
