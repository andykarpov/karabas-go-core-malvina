/* Б1.7 b1shot: shotcore.c on the PC (ASan): wm's keys' requests, the date, the file's name, BMP, the area and its
 * handles, the reduced picture, the settings. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "shotcore.h"

static int bad, n;
static void check(const char *what, long got, long want)
{
	n++;
	if (got != want) { bad++; printf("%-64s %10ld %10ld  WRONG\n", what, got, want); }
	else printf("%-64s %10ld %10ld  ok\n", what, got, want);
}
static int rect_is(struct sc_rect r, long x, long y, long w, long h) { return r.x == x && r.y == y && r.w == w && r.h == h; }

int main(void)
{
	struct sc_req q;
	check("arg screen", sc_parse_arg("screen", &q) && q.what == SC_SCREEN && !q.has_rect, 1);
	check("arg area", sc_parse_arg("area", &q) && q.what == SC_AREA, 1);
	check("arg window (no rect: picked)", sc_parse_arg("window", &q) && q.what == SC_WINDOW && !q.has_rect, 1);
	check("arg window 269 93 262 414", sc_parse_arg("window 269 93 262 414", &q) && q.has_rect && rect_is(q.r, 269, 93, 262, 414), 1);
	check("arg window -5 -10 100 50 (off the screen's edge)", sc_parse_arg("window -5 -10 100 50", &q) && rect_is(q.r, -5, -10, 100, 50), 1);
	check("arg window with 3 numbers: no", sc_parse_arg("window 1 2 3", &q), 0);
	check("arg window with a zero width: no", sc_parse_arg("window 1 2 0 3", &q), 0);
	check("arg window with junk: no", sc_parse_arg("window 1 2 3 4x", &q), 0);
	check("arg a path (Files): no", sc_parse_arg("/disk/a.png", &q), 0);
	check("arg NULL: no", sc_parse_arg(0, &q), 0);
	check("arg screen2: no", sc_parse_arg("screen2", &q), 0);

	int32_t t[6];
	sc_civil(0, t);
	check("civil 0: 1970-01-01 00:00:00", t[0] * 10000 + t[1] * 100 + t[2] == 19700101 && !t[3] && !t[4] && !t[5], 1);
	sc_civil(1797012104, t);                /* 2026-12-11 18:01:44 */
	check("civil: 2026-12-11", t[0] * 10000 + t[1] * 100 + t[2], 20261211);
	check("civil: 18:01:44", t[3] * 10000 + t[4] * 100 + t[5], 180144);
	sc_civil(951782400, t);                 /* 2000-02-29 */
	check("civil: 2000-02-29 (a leap day)", t[0] * 10000 + t[1] * 100 + t[2], 20000229);
	sc_civil(951868800, t);
	check("civil: 2000-03-01", t[0] * 10000 + t[1] * 100 + t[2], 20000301);
	sc_civil(1735689599, t);
	check("civil: 2024-12-31 23:59:59", (t[0] * 10000 + t[1] * 100 + t[2]) == 20241231 && t[3] * 10000 + t[4] * 100 + t[5] == 235959, 1);
	sc_civil(-1, t);
	check("civil -1: 1969-12-31 23:59:59", (t[0] * 10000 + t[1] * 100 + t[2]) == 19691231 && t[5] == 59, 1);

	char nm[80];
	int32_t d[6] = { 2026, 12, 11, 15, 20, 4 };
	check("name", sc_name(nm, sizeof nm, "Снимок", d, 1, SC_PNG) > 0 && !strcmp(nm, "Снимок 2026-12-11 15-20-04.png"), 1);
	check("name (2), bmp", sc_name(nm, sizeof nm, "Shot", d, 2, SC_BMP) > 0 && !strcmp(nm, "Shot 2026-12-11 15-20-04 (2).bmp"), 1);
	check("name too long: < 0", sc_name(nm, 20, "Снимок", d, 1, SC_PNG) < 0, 1);
	check("name: its length", sc_name(nm, sizeof nm, "S", d, 1, SC_PNG), (long)strlen("S 2026-12-11 15-20-04.png"));

	uint8_t h[54];
	sc_bmp_head(h, 3, 2);
	check("bmp: BM", h[0] == 'B' && h[1] == 'M', 1);
	check("bmp: size 54 + 2 rows of 12", h[2] | h[3] << 8, 54 + 24);
	check("bmp size()", sc_bmp_size(3, 2), 78);
	check("bmp size 221 x 161", sc_bmp_size(221, 161), 54 + 161 * 664);
	check("bmp: offset 54, header 40", h[10] == 54 && h[14] == 40, 1);
	check("bmp: w 3, h 2 (bottom up)", h[18] == 3 && h[22] == 2 && h[25] == 0, 1);
	check("bmp: 1 plane, 24 bits", h[26] == 1 && h[28] == 24, 1);
	check("bmp: the pixels' bytes", h[34] | h[35] << 8, 24);
	check("bmp: 2835 dpm", h[38] | h[39] << 8, 2835);
	uint16_t px[3] = { 0xF800, 0x07E0, 0x001F };
	uint8_t row[16];
	memset(row, 0xAA, sizeof row);
	check("bmp row: 12 bytes (9 + pad)", sc_bmp_row(px, 3, row), 12);
	check("bmp row: red as B G R", row[0] == 0 && row[1] == 0 && row[2] == 255, 1);
	check("bmp row: green", row[3] == 0 && row[4] == 255 && row[5] == 0, 1);
	check("bmp row: blue", row[6] == 255 && row[7] == 0 && row[8] == 0, 1);
	check("bmp row: the pad zero", row[9] == 0 && row[10] == 0 && row[11] == 0, 1);
	uint16_t g1 = (uint16_t)(0x10 << 11 | 0x21 << 5 | 0x01);
	sc_bmp_row(&g1, 1, row);
	check("bmp row: 5 / 6 bits repeated (as the screen)", row[2] == (0x10 << 3 | 0x10 >> 2) && row[1] == (0x21 << 2 | 0x21 >> 4) && row[0] == (1 << 3 | 1 >> 2), 1);

	struct sc_rect r = sc_norm(500, 350, 300, 200, 800, 600);
	check("norm: corners either way", rect_is(r, 300, 200, 201, 151), 1);
	r = sc_norm(-20, -5, 10, 10, 800, 600);
	check("norm: inside the screen", rect_is(r, 0, 0, 11, 11), 1);
	r = sc_norm(790, 590, 900, 700, 800, 600);
	check("norm: the far edges", rect_is(r, 790, 590, 10, 10), 1);
	r = (struct sc_rect){ 850, 0, 10, 10 };
	check("clip: off the screen: 0, empty", sc_clip(&r, 800, 600) == 0 && r.w == 0, 1);
	r = (struct sc_rect){ 795, 595, 10, 10 };
	check("clip: cut", sc_clip(&r, 800, 600) && rect_is(r, 795, 595, 5, 5), 1);

	struct sc_rect a = { 300, 200, 201, 151 };
	check("hit: NW corner", sc_hit(&a, 300, 200), SC_H_NW);
	check("hit: NW 3 off", sc_hit(&a, 297, 203), SC_H_NW);
	check("hit: 4 off: none", sc_hit(&a, 296, 200), SC_H_NONE);
	check("hit: N middle", sc_hit(&a, 400, 200), SC_H_N);
	check("hit: NE", sc_hit(&a, 500, 200), SC_H_NE);
	check("hit: E", sc_hit(&a, 500, 275), SC_H_E);
	check("hit: SE", sc_hit(&a, 500, 350), SC_H_SE);
	check("hit: S", sc_hit(&a, 400, 350), SC_H_S);
	check("hit: SW", sc_hit(&a, 300, 350), SC_H_SW);
	check("hit: W", sc_hit(&a, 300, 275), SC_H_W);
	check("hit: inside", sc_hit(&a, 400, 280), SC_H_IN);
	check("hit: the middle inside (no handle there)", sc_hit(&a, 400, 275), SC_H_IN);
	check("hit: outside", sc_hit(&a, 600, 280), SC_H_NONE);
	struct sc_rect z = { 0, 0, 0, 0 };
	check("hit: no area", sc_hit(&z, 0, 0), SC_H_NONE);
	r = sc_drag(&a, SC_H_SE, 20, 10, 800, 600);
	check("drag SE +20 +10", rect_is(r, 300, 200, 221, 161), 1);
	r = sc_drag(&a, SC_H_NW, -10, 5, 800, 600);
	check("drag NW -10 +5", rect_is(r, 290, 205, 211, 146), 1);
	r = sc_drag(&a, SC_H_N, 7, 5, 800, 600);
	check("drag N: only the top", rect_is(r, 300, 205, 201, 146), 1);
	r = sc_drag(&a, SC_H_E, -250, 0, 800, 600);
	check("drag E past W: turned over", rect_is(r, 250, 200, 51, 151), 1);
	r = sc_drag(&a, SC_H_W, 3, 99, 800, 600);
	check("drag W: only the left", rect_is(r, 303, 200, 198, 151), 1);
	r = sc_drag(&a, SC_H_S, 0, 400, 800, 600);
	check("drag S past the screen: cut", rect_is(r, 300, 200, 201, 400), 1);
	r = sc_drag(&a, SC_H_IN, -50, -20, 800, 600);
	check("drag inside: moved", rect_is(r, 250, 180, 201, 151), 1);
	r = sc_drag(&a, SC_H_IN, -400, -400, 800, 600);
	check("drag inside: kept on the screen (top left)", rect_is(r, 0, 0, 201, 151), 1);
	r = sc_drag(&a, SC_H_IN, 900, 900, 800, 600);
	check("drag inside: kept on the screen (bottom right)", rect_is(r, 599, 449, 201, 151), 1);
	r = sc_drag(&a, SC_H_NE, 5, -5, 800, 600);
	check("drag NE", rect_is(r, 300, 195, 206, 156), 1);
	r = sc_drag(&a, SC_H_SW, -5, 5, 800, 600);
	check("drag SW", rect_is(r, 295, 200, 206, 156), 1);

	int32_t ow, oh;
	sc_fit(800, 600, 538, 300, &ow, &oh);
	check("fit 800 x 600 into 538 x 300: 400 x 300", ow * 1000 + oh, 400300);
	sc_fit(262, 414, 538, 300, &ow, &oh);
	check("fit a tall one: 189 x 300", ow * 1000 + oh, 189300);
	sc_fit(1000, 100, 538, 300, &ow, &oh);
	check("fit a wide one: 538 x 53", ow * 1000 + oh, 538053);
	sc_fit(221, 161, 538, 300, &ow, &oh);
	check("fit a small one: not enlarged", ow * 1000 + oh, 221161);
	sc_fit(2000, 1, 538, 300, &ow, &oh);
	check("fit: at least 1", ow * 1000 + oh, 538001);

	uint16_t r0[4] = { 0xF800, 0x0000, 0x07E0, 0x07E0 }, r1[4] = { 0xF800, 0x0000, 0x001F, 0x001F }, out[2];
	const uint16_t *rows[2] = { r0, r1 };
	uint16_t x0[600];
	sc_shrink_cols(4, 2, x0);
	check("cols 4 -> 2: 0 2 4", x0[0] * 100 + x0[1] * 10 + x0[2], 24);
	sc_shrink_row(rows, 2, x0, out, 2);
	check("shrink: red + black x2: half red", out[0], (16 << 11));
	check("shrink: green + blue: their means", out[1], (32 << 5) | 16);
	const uint16_t *one[1] = { r0 };
	uint16_t o5[4];
	sc_shrink_cols(4, 4, x0);
	sc_shrink_row(one, 1, x0, o5, 4);
	check("shrink 1:1: the same", o5[0] == r0[0] && o5[2] == r0[2], 1);
	uint16_t w3[3] = { 0x0001, 0x0002, 0x0002 }, o3[2];
	const uint16_t *wr[1] = { w3 };
	sc_shrink_cols(3, 2, x0);
	sc_shrink_row(wr, 1, x0, o3, 2);
	check("shrink 3 -> 2: boxes [0,1) [1,3)", o3[0] * 100 + o3[1], 1 * 100 + 2);
	uint16_t up[2] = { 0x1234, 0x4321 }, o4[4];
	const uint16_t *ur[1] = { up };
	sc_shrink_cols(2, 4, x0);
	sc_shrink_row(ur, 1, x0, o4, 4);
	check("shrink 2 -> 4 (each taken)", o4[0] == 0x1234 && o4[1] == 0x1234 && o4[2] == 0x4321 && o4[3] == 0x4321, 1);

	static uint16_t src[8][800], got[600];
	uint32_t seed = 12345;
	for (int k = 0; k < 8; k++) for (int i = 0; i < 800; i++) { seed = seed * 1103515245u + 12345u; src[k][i] = (uint16_t)(seed >> 8); }
	const uint16_t *sr[8] = { src[0], src[1], src[2], src[3], src[4], src[5], src[6], src[7] };
	static const int32_t sizes[][2] = { { 800, 400 }, { 800, 538 }, { 262, 189 }, { 800, 13 }, { 800, 1 }, { 221, 221 }, { 700, 99 } };
	long wrong = 0;
	for (unsigned z = 0; z < sizeof sizes / sizeof sizes[0]; z++)
		for (int nr = 1; nr <= 8; nr++) {
			int32_t sw = sizes[z][0], dw = sizes[z][1];
			sc_shrink_cols(sw, dw, x0);
			sc_shrink_row(sr, nr, x0, got, dw);
			for (int32_t x = 0; x < dw; x++) {   /* the plain division */
				int32_t a = x * sw / dw, b = (x + 1) * sw / dw;
				if (b <= a) b = a + 1;
				uint32_t r = 0, g = 0, bl = 0, n = 0;
				for (int k = 0; k < nr; k++) for (int32_t i = a; i < b; i++) { r += src[k][i] >> 11; g += src[k][i] >> 5 & 63; bl += src[k][i] & 31; n++; }
				uint16_t w = (uint16_t)((r + n / 2) / n << 11 | (g + n / 2) / n << 5 | (bl + n / 2) / n);
				wrong += got[x] != w;
			}
		}
	check("shrink: as the plain division (7 sizes x 1..8 rows, noise)", wrong, 0);

	struct sc_cfg c;
	sc_cfg_default(&c);
	check("cfg default: the screen, no delay, no pointer, PNG", c.what == SC_SCREEN && !c.delay && !c.pointer && c.format == SC_PNG, 1);
	check("cfg default folder", !strcmp(c.folder, "/disk/Documents/Screenshots"), 1);
	sc_cfg_read(&c, "# x\nwhat = 2\ndelay = 3\npointer = 1\nformat = 1\nfolder = /disk/Мои\n");
	check("cfg read", c.what == 2 && c.delay == 3 && c.pointer == 1 && c.format == 1 && !strcmp(c.folder, "/disk/Мои"), 1);
	sc_cfg_read(&c, "what = 7\ndelay = 5\nformat = 2\nfolder = relative\n");
	check("cfg read: wrong values kept as they were", c.what == 2 && c.delay == 3 && c.format == 1 && !strcmp(c.folder, "/disk/Мои"), 1);
	sc_cfg_read(&c, "delay=4\r\nwhat=0\r\n");
	check("cfg read: no spaces, CR LF", c.delay == 4 && c.what == 0, 1);
	sc_cfg_read(&c, "folder = /disk/crlf\r\nwhat=1\r\n");
	check("cfg read: CR LF: the folder without CR", !strcmp(c.folder, "/disk/crlf") && c.what == 1, 1);
	sc_cfg_read(&c, "# what = 2\n#format=0\n");
	check("cfg read: comments not read", c.what == 1 && c.format == 1, 1);
	sc_cfg_read(&c, "what = 0\n");
		sc_cfg_read(&c, "folder = /disk/a b\n");
	check("cfg read: a folder with a space", !strcmp(c.folder, "/disk/a b"), 1);
	char b[400];
	int l = sc_cfg_write(&c, b, sizeof b);
	struct sc_cfg c2;
	sc_cfg_default(&c2);
	sc_cfg_read(&c2, b);
	check("cfg written, read back: the same", l > 0 && c2.what == c.what && c2.delay == c.delay && c2.pointer == c.pointer && c2.format == c.format && !strcmp(c2.folder, c.folder), 1);
	check("cfg write: too small: 0", sc_cfg_write(&c, b, 20), 0);
	check("delays: 0 1 3 5 10", sc_delays[0] == 0 && sc_delays[1] == 1 && sc_delays[2] == 3 && sc_delays[3] == 5 && sc_delays[4] == 10, 1);
	check("ext", !strcmp(sc_ext(SC_PNG), "png") && !strcmp(sc_ext(SC_BMP), "bmp"), 1);

	printf("shothost: %d checks ok, %d wrong\n", n - bad, bad);
	return bad != 0;
}
