/* libmv clipping check (Ф6.4): every drawing call made on a big surface B and, shifted, on a small one S
 * that sees only the window (OX, OY, S.w, S.h) of B; the clipped results must equal B's pixels there.
 * Allowed: a clipped gradient differs by at most one RGB565 step (its 4x4 dither starts where the blit
 * starts), a glyph cut at an odd column loses that column too (A4 source, 2 pixels a byte). */
#include <stdio.h>
#include <string.h>
#include "mv.h"

#define OX 53
#define OY 41
static mv_surf_t B, S, R, SRC, A4;
static uint16_t pb[120 * 90], ps[120 * 90];

/* returns 1 = failed: tol = the channel steps allowed; col0 = differences allowed in column 0 only */
static int compare(const char *what, int tol, int col0)
{
	mv_blit_wait();
	mv_copy(&R, 0, 0, &B, OX, OY, S.w, S.h);
	mv_blit_wait();
	int bad = 0, maxd = 0, outside = 0;
	for (int y = 0; y < S.h; y++) {
		mv_vram_read(pb, R.base + (uint32_t)y * R.stride, 2u * S.w);
		mv_vram_read(ps, S.base + (uint32_t)y * S.stride, 2u * S.w);
		for (int x = 0; x < S.w; x++) if (pb[x] != ps[x]) {
			bad++;
			if (x) outside++;
			int d[3] = { (pb[x] >> 11) - (ps[x] >> 11), (pb[x] >> 5 & 63) - (ps[x] >> 5 & 63), (pb[x] & 31) - (ps[x] & 31) };
			for (int k = 0; k < 3; k++) { if (d[k] < 0) d[k] = -d[k]; if (d[k] > maxd) maxd = d[k]; }
		}
	}
	printf("%-10s %s", what, bad ? "differs" : "ok");
	if (bad) printf(" (%d px, at most %d steps of a channel)", bad, maxd);
	int failed = col0 ? outside != 0 : maxd > tol;
	printf("%s\n", failed ? " FAIL" : "");
	return failed;
}

static void both_clear(void) { mv_fill(&B, 0, 0, B.w, B.h, 0xFF000000); mv_fill(&S, 0, 0, S.w, S.h, 0xFF000000); }

int main(void)
{
	mv_surf_alloc(&B, 300, 200); mv_surf_alloc(&S, 100, 80); mv_surf_alloc(&R, 100, 80);
	mv_surf_alloc(&SRC, 64, 64);
	/* ARGB4444 source for blend: the same allocator, 16-bit pixels */
	mv_surf_alloc(&A4, 64, 64);
	static uint16_t px[64 * 64];
	for (int i = 0; i < 64 * 64; i++) px[i] = (uint16_t)(i * 2654435761u >> 16);
	mv_upload(&SRC, 0, 0, 64, 64, px);
	for (int i = 0; i < 64 * 64; i++) px[i] = (uint16_t)((i & 15) << 12 | (i * 40503u & 0x0FFF));
	mv_upload(&A4, 0, 0, 64, 64, px);

	int fails = 0;
	/* rectangles crossing every edge of S */
	static const int rect[][4] = { { 30, 20, 60, 50 }, { 130, 100, 50, 40 }, { 40, 90, 200, 10 }, { 100, 30, 10, 200 }, { 0, 0, 300, 200 } };
	both_clear();
	for (int i = 0; i < 5; i++) {
		uint32_t c = 0xFF000000u | (uint32_t)(i * 0x3355AA + 0x112233);
		mv_fill(&B, rect[i][0], rect[i][1], rect[i][2], rect[i][3], i == 4 ? 0x80FFFFFF : c);
		mv_fill(&S, rect[i][0] - OX, rect[i][1] - OY, rect[i][2], rect[i][3], i == 4 ? 0x80FFFFFF : c);
	}
	fails += compare("fill", 0, 0);
	both_clear();
	for (int i = 0; i < 4; i++) {
		mv_copy(&B, rect[i][0], rect[i][1], &SRC, 0, 0, 64, 64);
		mv_copy(&S, rect[i][0] - OX, rect[i][1] - OY, &SRC, 0, 0, 64, 64);
		mv_copy_key(&B, rect[i][0] + 7, rect[i][1] + 3, &SRC, 5, 5, 50, 50, px[0]);
		mv_copy_key(&S, rect[i][0] + 7 - OX, rect[i][1] + 3 - OY, &SRC, 5, 5, 50, 50, px[0]);
		mv_blend(&B, rect[i][0] + 2, rect[i][1] + 9, &A4, 0, 0, 64, 64);
		mv_blend(&S, rect[i][0] + 2 - OX, rect[i][1] + 9 - OY, &A4, 0, 0, 64, 64);
	}
	fails += compare("copy", 0, 0);
	/* a source rectangle off its own surface = the explicit part of it (B: by hand, S: clipped) */
	both_clear();
	mv_copy(&B, OX + 15, OY + 13, &SRC, 0, 0, 35, 37);
	mv_copy(&S, 10, 10, &SRC, -5, -3, 40, 40);
	mv_copy(&B, OX + 70, OY + 50, &SRC, 40, 50, 24, 14);
	mv_copy(&S, 70, 50, &SRC, 40, 50, 40, 40);
	fails += compare("copy src", 0, 0);
	both_clear();
	mv_gradv(&B, 20, 10, 200, 150, 0xFF102030, 0xFFE0C0A0);
	mv_gradv(&S, 20 - OX, 10 - OY, 200, 150, 0xFF102030, 0xFFE0C0A0);
	fails += compare("gradv", 1, 0);           /* the dither starts where the blit starts */
	both_clear();
	static const char *txt = "Clip Тест 123";
	for (int i = 0; i < 6; i++) {
		int x = 30 + i * 9, y = 30 + i * 17;              /* even and odd cuts at the left edge */
		mv_text(&B, &mv_font_ui, x, y, txt, 0xFFFFFFFF);
		mv_text(&S, &mv_font_ui, x - OX, y - OY, txt, 0xFFFFFFFF);
	}
	fails += compare("text", 0, 1);            /* odd cut: the left column */
	printf("CLIPTEST %s\n", fails ? "FAIL" : "OK");
	return 0;
}
