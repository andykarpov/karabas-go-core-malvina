/* О4.1 o4gfx: the gfx library under preemption and death (docs/OS-PLAN.md О4.1).
 * A fixed drawing (every blitter operation and the CPU ones) gives a surface whose hash is known from a
 * run alone. Then: several tasks draw at the same time, each into its own surface (the blitter is one,
 * its registers are written one by one); a task that draws and frees surfaces is killed at many points
 * while another draws; each time the other's hash is the same, the blitter's lock is free and the video
 * memory comes back. Plus clipping, the formats, the CPU's drawing read back. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "gfx.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
static int bad;
static void say(const char *f, ...)
{
	char b[200];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-56s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}

#define W 160
#define H 120
static mv_surface_t *spr4, *mask4;     /* sources shared by the drawers: made once, read only */

static uint32_t hash(mv_surface_t *s)
{
	static uint16_t row[W];             /* only the main task hashes */
	uint32_t h = 2166136261u;
	for (int y = 0; y < H; y++) {
		mv_rect_t r = { 0, (int16_t)y, W, 1 };
		mv_get(s, &r, row, sizeof row);
		for (int x = 0; x < W; x++) h = (h ^ row[x]) * 16777619u;
	}
	return h;
}

/* the fixed drawing: seed changes colours and places */
static void draw(mv_surface_t *s, uint32_t seed)
{
	uint32_t c = seed * 0x9E3779B1u;
	mv_rect_t all = { 0, 0, W, H };
	mv_clip(s, 0);
	mv_fill(s, &all, 0xFF000000u | (c & 0xFFFFFF));
	mv_gradient(s, &(mv_rect_t){ 5, (int16_t)(-10 + (int)(seed % 7)), 70, 90 }, 0xFF102030u ^ c, 0xFFF0E0D0u);
	mv_fill(s, &(mv_rect_t){ 30, 20, 60, 40 }, 0x80FFFFFFu);                    /* blended */
	mv_copy(s, 90, 10, s, &(mv_rect_t){ 0, 0, 50, 50 });
	mv_copy(s, 100, 15, s, &(mv_rect_t){ 90, 10, 50, 50 });                       /* overlapping */
	mv_copy_key(s, (int32_t)(seed % 13), 70, s, &(mv_rect_t){ 20, 20, 60, 40 }, 0xFFFF);
	mv_blend(s, 120, 80, spr4, 0);                                               /* partly outside */
	mv_mask(s, 3, 3, mask4, 0, 0xFF00FF80u ^ (c & 0x00FF00));
	mv_clip(s, &(mv_rect_t){ 10, 10, 100, 80 });
	mv_fill(s, &(mv_rect_t){ -20, 50, 300, 10 }, 0xFF336699u);                    /* clipped */
	mv_mask(s, 9, 40, mask4, &(mv_rect_t){ 1, 0, 20, 20 }, 0xFFFFFF00u);           /* odd A4 column, clipped */
	mv_clip(s, 0);
	mv_mask(s, 60, 60, mask4, &(mv_rect_t){ 1, 1, 21, 20 }, 0xFF00FFFFu);           /* from an odd A4 column */
	mv_line(s, 0, 0, W - 1, H - 1, 0xFFFF0000u);
	mv_line(s, W - 1, 0, (int32_t)(seed % W), H + 30, 0xFF00FF00u);
	mv_frame(s, &(mv_rect_t){ 2, 2, W - 4, H - 4 }, 0xFF0000FFu);
	mv_plot(s, 7, 7, 0xFFFFFFFFu);
	static const uint16_t px[4] = { 0xF800, 0x07E0, 0x001F, 0xFFFF };
	mv_put(s, 150, 110, px, 2, 2, 4, MV_FMT_RGB565);
	mv_sync();
}

static volatile uint32_t low_n;
static int32_t low_counter(void *arg) { (void)arg; for (;;) low_n++; return 0; }
static uint32_t ref[3];
static volatile uint32_t got[3];
static mv_surface_t *own[3];

static int32_t drawer(void *arg)       /* draws its seed many times, keeps the last hash's surface */
{
	int i = (int)(uint32_t)arg;
	for (int k = 0; k < 25; k++) draw(own[i], (uint32_t)i + 1);
	return 0;
}

/* many small operations: writing the registers is most of the time, so a switch in the middle is common */
static void tiny(mv_surface_t *s, uint32_t seed)
{
	uint32_t x = seed;
	for (int k = 0; k < 1500; k++) {
		x = x * 1103515245u + 12345u;
		int16_t px = (int16_t)(x >> 8 & 127), py = (int16_t)(x >> 16 & 63);
		if (k & 1) mv_fill(s, &(mv_rect_t){ px, py, 3, 2 }, 0xFF000000u | x >> 8);
		else mv_copy(s, py, px & 63, s, &(mv_rect_t){ px, py, 4, 3 });
	}
	mv_sync();
}
static uint32_t tref[3];
static int32_t tiny_drawer(void *arg)
{
	int i = (int)(uint32_t)arg;
	mv_fill(own[i], 0, 0xFF000000u);
	tiny(own[i], (uint32_t)i * 77 + 5);
	return 0;
}

static volatile uint32_t victim_steps;
static int32_t victim(void *arg)       /* draws and frees until killed */
{
	(void)arg;
	for (;;) {
		mv_surface_t *a = mv_surface_new(W, H, MV_FMT_RGB565, MV_SURF_CLEAR);
		mv_surface_t *b = mv_surface_new(300, 200, MV_FMT_RGB565, 0);
		if (a) draw(a, 7);
		if (b) mv_fill(b, 0, 0xFF808080u);
		if (b && a) mv_copy(b, 3, 3, a, 0);
		mv_surface_free(a);             /* right after an operation on it */
		victim_steps++;
		if (b && (victim_steps & 1)) mv_surface_free(b);    /* else left to the kernel at the end */
	}
	return 0;
}

static uint32_t sram_free(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m.sram_free; }
static uint32_t vram_free(void) { struct mv_mem_info m = { sizeof m }; mv_mem_info(&m); return m.vram_free; }

int32_t k_init_task(void *arg)
{
	(void)arg;
	/* the shared sources: an ARGB4444 sprite and an A4 mask, drawn by the CPU */
	spr4 = mv_surface_new(64, 64, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	mask4 = mv_surface_new(40, 40, MV_FMT_A4, MV_SURF_CLEAR);
	check("sources: ARGB4444 and A4 surfaces", spr4 && mask4, 1);
	for (int i = 0; i < 64; i++) mv_line(spr4, 0, i, 63, 63 - i, (uint32_t)(i * 4) << 24 | 0x00FF8040u);
	for (int i = 0; i < 40; i += 3) mv_frame(mask4, &(mv_rect_t){ (int16_t)(i / 2), (int16_t)(i / 2), (int16_t)(40 - i), (int16_t)(40 - i) }, (uint32_t)(i * 6) << 24);
	uint32_t s0 = sram_free(), v0 = vram_free();

	/* the formats, read back */
	mv_surface_t *t = mv_surface_new(W, H, MV_FMT_RGB565, MV_SURF_CLEAR);
	struct mv_surface_info in = { sizeof in };
	check("info: RGB565 160 x 120, stride 320", mv_surface_info(t, &in) == 0 && in.w == W && in.h == H && in.stride == 320 && in.format == MV_FMT_RGB565, 1);
	uint16_t p2[2];
	mv_plot(t, 1, 1, 0xFFFF8000u);
	mv_fill(t, &(mv_rect_t){ 2, 1, 1, 1 }, 0xFF0080FFu);
	check("plot (CPU) and fill (blitter) read back", (mv_get(t, &(mv_rect_t){ 1, 1, 2, 1 }, p2, 4), p2[0] == 0xFC00 && p2[1] == 0x041F), 1);
	check("get outside the surface: MV_EINVAL", mv_get(t, &(mv_rect_t){ 159, 0, 2, 1 }, p2, 4), MV_EINVAL);
	mv_clip(t, &(mv_rect_t){ 10, 10, 5, 5 });
	mv_fill(t, 0, 0xFFFFFFFFu);
	mv_clip(t, 0);
	check("the clip holds a fill", (mv_get(t, &(mv_rect_t){ 9, 10, 2, 1 }, p2, 4), p2[0] == 0 && p2[1] == 0xFFFF), 1);
	check("  its right edge too", (mv_get(t, &(mv_rect_t){ 14, 10, 2, 1 }, p2, 4), p2[0] == 0xFFFF && p2[1] == 0), 1);
	check("  its bottom edge", (mv_get(t, &(mv_rect_t){ 10, 14, 1, 2 }, p2, 2), p2[0] == 0xFFFF && p2[1] == 0), 1);
	{                                       /* Б2.3: a frame (four blitter fills on RGB565): its four sides, nothing inside */
		uint16_t fr[8 * 20];
		mv_fill(t, &(mv_rect_t){ 40, 40, 20, 8 }, 0xFF000000u);
		mv_frame(t, &(mv_rect_t){ 40, 40, 20, 8 }, 0xFF0080FFu);
		mv_get(t, &(mv_rect_t){ 40, 40, 20, 8 }, fr, 40);
		int good = 1;
		for (int y = 0; y < 8; y++)
			for (int x = 0; x < 20; x++) good &= fr[y * 20 + x] == ((x == 0 || x == 19 || y == 0 || y == 7) ? 0x041F : 0);
		check("a frame: its four sides, nothing inside", good, 1);
		mv_frame(t, &(mv_rect_t){ 40, 40, 20, 8 }, 0x400080FFu);   /* alpha: opaque all the same (as a line) */
		check("  a frame's alpha not blended (RGB565: as the lines)", (mv_get(t, &(mv_rect_t){ 40, 40, 1, 1 }, p2, 2), p2[0] == 0x041F), 1);
		mv_fill(t, &(mv_rect_t){ 40, 40, 1, 1 }, 0xFF000000u);
		mv_frame(t, &(mv_rect_t){ 40, 40, 20, 8 }, 0x400080FFu);
		check("  (on black)", (mv_get(t, &(mv_rect_t){ 40, 40, 1, 1 }, p2, 2), p2[0] == 0x041F), 1);
		mv_frame(t, &(mv_rect_t){ 70, 40, 1, 1 }, 0xFF0080FFu);   /* 1 x 1: one pixel */
		check("  a frame of 1 x 1: one pixel", (mv_get(t, &(mv_rect_t){ 70, 40, 2, 1 }, p2, 4), p2[0] == 0x041F && p2[1] == 0), 1);
	}
	check("an A4 surface: stride", mv_surface_info(mask4, &in) == 0 && in.stride == 24, 1);
	{
		mv_surface_t *m = mv_surface_new(4, 1, MV_FMT_A4, MV_SURF_CLEAR);
		static const uint8_t col[2] = { 0xF0, 0xF0 };   /* alpha 15, 0, 15, 0 */
		mv_put(m, 0, 0, col, 4, 1, 2, MV_FMT_A4);
		mv_fill(t, &(mv_rect_t){ 30, 30, 2, 1 }, 0xFF000000u);
		mv_mask(t, 30, 30, m, &(mv_rect_t){ 1, 0, 2, 1 }, 0xFFFFFFFFu);
		check("a mask from an odd A4 column: that column skipped, the next in its place",
		      (mv_get(t, &(mv_rect_t){ 30, 30, 2, 1 }, p2, 4), p2[0] == 0 && p2[1] == 0xFFFF), 1);
		mv_surface_free(m);
	}
	check("a surface of 2048 pixels: none", mv_surface_new(2048, 1, MV_FMT_RGB565, 0) == 0, 1);
	mv_surface_free(t);

	/* alone: the reference hashes */
	for (int i = 0; i < 3; i++) {
		own[i] = mv_surface_new(W, H, MV_FMT_RGB565, 0);
		draw(own[i], (uint32_t)i + 1);
		ref[i] = hash(own[i]);
	}
	check("the three drawings differ", ref[0] != ref[1] && ref[1] != ref[2], 1);
	draw(own[0], 1);
	check("a drawing again: the same hash", hash(own[0]), ref[0]);

	/* at the same time: three tasks, the blitter one */
	mv_tid_t d[3];
	for (int i = 0; i < 3; i++) {
		struct mv_spawn sp = { sizeof sp, drawer, (void *)(uint32_t)i, 0, MV_PRI_NORMAL, { 0, 0, 0 }, "drawer" };
		d[i] = mv_task_spawn(&sp);
	}
	for (int i = 0; i < 3; i++) mv_task_wait(d[i], 0, MV_FOREVER);
	int same = 0;
	for (int i = 0; i < 3; i++) same += hash(own[i]) == ref[i];
	check("three tasks drawing at once: each drawing as alone", same, 3);
	for (int i = 0; i < 3; i++) { mv_fill(own[i], 0, 0xFF000000u); tiny(own[i], (uint32_t)i * 77 + 5); tref[i] = hash(own[i]); }
	for (int i = 0; i < 3; i++) {
		struct mv_spawn sp = { sizeof sp, tiny_drawer, (void *)(uint32_t)i, 0, MV_PRI_NORMAL, { 0, 0, 0 }, "tiny" };
		d[i] = mv_task_spawn(&sp);
	}
	for (int i = 0; i < 3; i++) mv_task_wait(d[i], 0, MV_FOREVER);
	same = 0;
	for (int i = 0; i < 3; i++) same += hash(own[i]) == tref[i];
	check("three tasks, 1500 small operations each: as alone", same, 3);

	/* killed while drawing, many points: the other one's drawing, the lock, the memory */
	int fine = 0, n = 0;
	for (uint32_t k = 0; k < 40; k++) {
		struct mv_spawn sv = { sizeof sv, victim, 0, 0, MV_PRI_NORMAL, { 1, 0, 0 }, "victim" };
		struct mv_spawn sd = { sizeof sd, drawer, (void *)1, 0, MV_PRI_NORMAL, { 0, 0, 0 }, "drawer" };
		mv_tid_t v = mv_task_spawn(&sv), w = mv_task_spawn(&sd);
		mv_sleep_us(300 + k * 1997);
		mv_task_kill(v);
		mv_task_wait(v, 0, MV_FOREVER);
		mv_task_wait(w, 0, MV_FOREVER);
		mv_sync();
		int lock = mv_sem_try(K_PUB->blit_sem) == 0;
		if (lock) mv_sem_release(K_PUB->blit_sem);
		fine += hash(own[1]) == ref[1] && lock;
		n++;
	}
	say("  victim steps in all: %lu\n", (unsigned long)victim_steps);
	check("a drawing task killed 40 times: the other's drawing, the lock free", fine, n);
	check("  it drew between the kills (more than 20 steps)", victim_steps > 20, 1);
	{                                       /* Б2.3 (correction 77): a long blit waited for asleep, woken by BLIT: a task
	                                         * below this one counts while it waits (a yield gives nothing to a lower one) */
		mv_surface_t *big = mv_surface_new(640, 480, MV_FMT_RGB565, 0);
		struct mv_spawn sp = { sizeof sp, low_counter, 0, 0, MV_PRI_NORMAL - 1, { 0, 0, 0 }, "low" };
		mv_tid_t lc = mv_task_spawn(&sp);
		uint32_t n0 = low_n;                    /* its rate: this task asleep 2 ms */
		mv_sleep_us(2000);
		uint32_t rate = low_n - n0;
		uint32_t i0 = K_PUB->blit_irqs;
		uint64_t t0 = mv_time_us();
		mv_fill(big, 0, 0xFF123456u);
		n0 = low_n;
		mv_sync();
		uint32_t dn = low_n - n0;
		uint64_t dt = mv_time_us() - t0;
		mv_task_kill(lc);
		say("cost: a 640 x 480 fill waited for: %lu us; a lower task counted %lu (%lu in 2 ms asleep); %lu BLIT interrupts\n",
		    (unsigned long)dt, (unsigned long)dn, (unsigned long)rate, (unsigned long)(K_PUB->blit_irqs - i0));
		check("a long fill: mv_sync woken by the BLIT interrupt (one: no stale end of an earlier blit)", K_PUB->blit_irqs - i0 == 1 && !(BLT_STATUS & 1), 1);
		check("  asleep while it ran (a lower task counted at least a ms' worth)", rate > 0 && dn >= rate / 2, 1);
		check("  woken at its end, not by the 20 ms guard", dt < 15000, 1);
		check("  nobody left waiting, the interrupt off again", !K_PUB->blit_wait[0] && !K_PUB->blit_wait[1] && !(SYS_IRQ_MASK & IRQ_BLIT), 1);
		mv_surface_free(big);
	}
	for (int i = 0; i < 3; i++) mv_surface_free(own[i]);
	mv_sync();
	check("video memory back", vram_free(), v0);
	check("memory back", sram_free() >= s0, 1);

	/* cost */
	mv_surface_t *c = mv_surface_new(W, H, MV_FMT_RGB565, 0);
	uint64_t t0 = mv_time_us();
	for (int i = 0; i < 100; i++) mv_fill(c, &(mv_rect_t){ 0, 0, 8, 8 }, 0xFF000000u);
	mv_sync();
	say("cost: a small fill (8 x 8) %lu us\n", (unsigned long)((mv_time_us() - t0) / 100));
	mv_surface_free(c);

	say("O4GFX END %d WRONG\n", bad);
	return bad;
}
