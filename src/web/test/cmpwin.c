/* О73: fast_render against video_render. In malvina-emu-win's place of win.c: every frame of a real run; with
 * CMP_FUZZ=n: n made-up frames before it (windows, shadows, alpha, formats, sprites, palette writes inside the frame). */
#include <stdlib.h>
#include <string.h>
#include "malvina.h"
#include "win.h"
#include "../render.h"
static uint32_t fast[800 * 600];
static uint8_t ref[1024 * 768 * 3];
static int frames, bad;
static uint32_t rs = 12345;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static int in(int a, int b) { return a + (int)(rnd() % (uint32_t)(b - a + 1)); }
static void cmp(const uint8_t *rgb, int w, int h, const char *what, int n)
{
	int fw, fh;
	fast_render(fast, &fw, &fh);
	if (fw != w || fh != h) { bad++; return; }
	for (int i = 0; i < w * h; i++) {
		uint32_t want = 0xFF000000u | (uint32_t)rgb[3 * i + 2] << 16 | (uint32_t)rgb[3 * i + 1] << 8 | rgb[3 * i];
		if (fast[i] == want) continue;
		if (bad++ < 5) printf("%s %d: (%d,%d) got %08X want %08X WRONG\n", what, n, i % w, i / w, fast[i], want);
		return;
	}
}
static void fuzz(int n)
{
	machine_t *was = malloc(sizeof *M);
	memcpy(was, M, sizeof *M);
	for (uint32_t i = 0; i < VRAM_SIZE; i += 4) { uint32_t v = rnd(); memcpy(M->vram + i, &v, 4); }
	for (int k = 0; k < n; k++) {
		M->mode_live = (uint16_t)(rnd() & 1);
		int V = M->mode_live ? 480 : 600, H = M->mode_live ? 640 : 800;
		M->line = rnd() & 1 ? V : V + 20;
		M->backcol_live = rnd() & 0xFFFFFF;
		for (int i = 0; i < 256; i++) { M->palette[i] = rnd() & 0xFFFFFF; M->pal[0].base[i] = rnd() & 0xFFFFFF; M->pal[1].base[i] = rnd() & 0xFFFFFF; }
		for (int i = 0; i < N_WIN; i++) {
			win_t *w = &M->win_live[i];
			int al = rnd() % 3 ? 255 : in(0, 255);
			w->ctrl = (uint16_t)(al << 8 | (rnd() % 4 != 0) | (rnd() % 3) << 1 | (rnd() & 1) << 3);
			w->x = (int16_t)in(-60, H + 10); w->y = (int16_t)in(-60, V + 10);
			w->w = (uint16_t)(rnd() % 12 ? in(1, 500) : in(0, 8)); w->h = (uint16_t)(rnd() % 12 ? in(1, 400) : in(0, 8));
			w->base = rnd() % 5 ? rnd() % VRAM_SIZE : VRAM_SIZE - 3000; w->stride = (uint16_t)(rnd() % 4 ? in(0, 1100) * 2 : in(0, 3000));
		}
		for (int i = 0; i < N_SPR; i++) {
			spr_t *s = &M->spr_live[i];
			s->ctrl = (uint16_t)(rnd() & 1); s->base = rnd() % VRAM_SIZE;
			s->x = (int16_t)(rnd() & 1 ? in(100, 140) : in(-40, H + 5)); s->y = (int16_t)(rnd() & 1 ? in(100, 140) : in(-40, V + 5));
		}
		for (int f = 0; f < 2; f++) {
			M->pal[f].n = rnd() & 1 ? in(0, 3000) : 0;
			int row = 0, x = 0;
			for (int i = 0; i < M->pal[f].n; i++) {
				x += in(0, 300);
				if (x >= H) { x = rnd() % 4 ? in(0, 50) : 0; row += in(0, 2); }
				M->pal[f].ev[i].row = (int16_t)row; M->pal[f].ev[i].x = (int16_t)x;
				M->pal[f].ev[i].i = (uint8_t)rnd(); M->pal[f].ev[i].v = rnd() & 0xFFFFFF;
			}
		}
		int w, h;
		video_render(ref, &w, &h);
		cmp(ref, w, h, "made-up", k);
	}
	memcpy(M, was, sizeof *M);
	free(was);
	printf("fuzz: %d frames, %d WRONG\n", n, bad);
}
int win_open(int s) { (void)s; if (getenv("CMP_FUZZ")) fuzz(atoi(getenv("CMP_FUZZ"))); return 0; }
int win_frame(const uint8_t *rgb, int w, int h, double us) { (void)us; frames++; cmp(rgb, w, h, "frame", frames); return 1; }
void win_ended(void) { }
void win_close(void) { printf("render: %d frames of a run, %d WRONG\n", frames, bad); if (bad) exit(1); }
