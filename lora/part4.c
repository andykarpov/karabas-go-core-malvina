/* Part 4: the girl that dances in the light of two lamps, her reflection, a line of letters with meters that are alive.
 * Windows: 0 the line, 1 the girl, 2 her reflection, 7 the stage. The girl: 214 pictures, each cut into strips 32 wide; they are unpacked into the video memory while she already dances. */
#include "lora.h"
#include "art/part4.h"
#define GX (400 - GIRL_W / 2)
#define GY 12
#define DEEP 38                              /* lines of the reflection */
#define TOP 496                              /* the line's window */
#define TALL (600 - TOP)
void one4(const uint8_t *p, const uint32_t *t, volatile uint32_t *a, int rows);
typedef struct { int16_t x, y, h; uint32_t at; } seg_t;              /* x odd: all of it is the body */
static seg_t seg[SEGS4]; static uint16_t first[GIRLS + 1]; static int nseg, done;       /* done: whole pictures */
#define BANDS 12                             /* the body goes from ice to rose in so many steps; every fourth line is darker, as on the screen it was filmed from */
static uint32_t (*tab)[256], skin;           /* two pixels at once: for each band and line, for each half of a strip; skin: a strip of the body alone */
static uint8_t cloth[GIRL_H];                /* which band a line is of, and whether it is a dark one */
static struct { int piece, k, n, row; const uint8_t *p; const int16_t *q; } job; static uint32_t pool, room;
static uint32_t shade(int k)                 /* the body in a band */
{
	static const uint32_t to[4] = { 0xD8FAFF, 0xFFFFFF, 0xFFE6F6, 0xFFB0DE }; int p = (k >> 1) * 3 * 256 / (BANDS - 1), i = p >> 8; uint32_t c = i > 2 ? to[3] : mix(to[i], to[i + 1], p & 255);
	return k & 1 ? mix(c, 0x281850, 96) : c;
}
static void tables(void)
{
	static const uint8_t a[5] = { 5, 1, 3, 7, 12 };
	for (int k = 0; k < BANDS * 2; k++) for (int s = 0; s < GIRL_W / 16; s++) {
		uint16_t v[16]; int f = (s * 16 - 108) * 256 / 170; if (f < 0) f = 0; if (f > 256) f = 256;
		uint32_t rim = mix(0x20DCFF, 0xFF38B4, f), body = shade(k); uint32_t (*t)[256] = &tab[k * (GIRL_W / 16) + s];
		v[0] = 0; v[1] = argb4(mix(rim, 0x5828E0, 150), a[0]); for (int i = 2; i < 6; i++) v[i] = argb4(rim, i == 5 ? 13 : a[i - 1]);
		for (int i = 6; i < 16; i++) v[i] = argb4(mix(rim, body, (i - 5) * 256 / 10), 15);
		for (int i = 0; i < 256; i++) (*t)[i] = (uint32_t)v[i >> 4] << 16 | v[i & 15];
	}
	for (int y = 0; y < GIRL_H; y++) cloth[y] = (uint8_t)(y * BANDS / GIRL_H * 2 + ((y & 3) == 3));
	skin = whole(64 * GIRL_H); vram_at(skin); for (int y = 0; y < GIRL_H; y++) { uint32_t c = argb4(shade(cloth[y]), 15); for (int x = 0; x < 16; x++) ((volatile uint32_t *)VRAM(skin))[y * 16 + x] = c << 16 | c; }
}
static void unpack(uint32_t until)           /* as many strips as there is time for */
{
	const uint32_t *dir = (const uint32_t *)raw; static int held;
	while (done < GIRLS && (int32_t)(until - SYS_US) > 0) {
		if (!job.p) {
			if (!(job.piece & 7)) first[job.piece >> 3] = (uint16_t)nseg;
			if ((int32_t)(until - SYS_US) < (int32_t)(dir[2 + job.piece * 2] * 5 >> 2) && ++held < 20) return;      /* there must be time for the piece; but never wait for a calm frame for ever */
			held = 0;
			unlz(raw + dir[1 + job.piece * 2], dir[2 + job.piece * 2], big); job.n = *(int16_t *)big; job.q = (const int16_t *)big + 1; job.p = big + 2 + job.n * 6; job.k = 0; continue;
		}
		if (job.k == job.n) { job.p = 0; if (!(++job.piece & 7)) { done++; first[done] = (uint16_t)nseg; } continue; }
		seg_t *s = &seg[nseg];
		if (!job.row) {
			s->x = job.q[0]; s->y = job.q[1]; s->h = job.q[2];
			if (!(s->x & 1)) { uint32_t z = (uint32_t)s->h * 64; if (room < z) { room = 1 << 18; pool = whole(room); } s->at = pool; pool += z; room -= z; }
		}
		if (!(s->x & 1)) {
			int h = s->h - job.row; if (h > 16) h = 16;
			vram_at(s->at); volatile uint32_t *to = (volatile uint32_t *)VRAM(s->at + (uint32_t)job.row * 64); const uint8_t *k = cloth + s->y + job.row; job.row += h;
			while (h) { int n = 1; while (n < h && k[n] == *k) n++; one4(job.p, tab[*k * (GIRL_W / 16) + (s->x >> 4)], to, n); job.p += n * 16; to += n * 16; k += n; h -= n; }
			 if (job.row < s->h) continue;
		}
		job.row = 0; job.q += 3; job.k++; nseg++;
	}
}
static uint32_t page[2]; static int on[2] = { -1, -1 };
static void girl(int b, int n)
{
	if (n < 0) return;
	if (on[b] >= 0) {                       /* what the old one had and the new one will not cover; the strips go from left to right, in a strip from above down */
		const seg_t *q = seg + first[n], *e2 = seg + first[n + 1];
		for (const seg_t *s = seg + first[on[b]], *e = seg + first[on[b] + 1]; s < e; s++) {
			int x = s->x >> 1, y = s->y, end = y + s->h; while (q < e2 && (q->x >> 1 < x || (q->x >> 1 == x && q->y + q->h <= y))) q++;
			for (const seg_t *u = q; y < end; u++) {
				int to = u < e2 && u->x >> 1 == x && u->y < end ? u->y : end; if (to > y) fill(page[b] + (uint32_t)y * (GIRL_W * 2) + (uint32_t)x * 4, GIRL_W * 2, 32, to - y, 0);
				if (to == end) break;
				y = u->y + u->h;
			}
		}
	}
	on[b] = n;
	for (const seg_t *s = seg + first[n], *e = seg + first[n + 1]; s < e; s++) {
		uint32_t to = page[b] + (uint32_t)s->y * (GIRL_W * 2) + (uint32_t)(s->x & ~1) * 2;
		if (s->x & 1) blt(BLT_COPY, skin + (uint32_t)s->y * 64, 64, to, GIRL_W * 2, 32, s->h); else blt(BLT_COPY, s->at, 64, to, GIRL_W * 2, 32, s->h);
	}
}
/* what she dances: a picture for each frame. A round of 58 frames is two beats of the tune */
enum { ROUND4, FREEZE, SLOW, UP, STAY, DOWN };
static const uint8_t dance[][3] = { { 0, ROUND4, 7 }, { 1, ROUND4, 1 }, { 2, ROUND4, 8 }, { 1, ROUND4, 1 }, { 2, ROUND4, 4 }, { 0, FREEZE, 4 }, { 1, SLOW, 1 }, { 2, ROUND4, 7 }, { 1, ROUND4, 2 }, { 2, ROUND4, 5 }, { 3, UP, 1 }, { 3, STAY, 1 }, { 3, DOWN, 1 }, { 0, ROUND4, 6 }, { 1, ROUND4, 1 }, { 0, ROUND4, 6 }, { 1, ROUND4, 1 }, { 2, ROUND4, 4 } };
static int step, round_, tick; static uint32_t began4;
static int pose(void)
{
	static const uint8_t from[4] = { 0, 58, 116, 174 }, still_[8] = { 27, 58 + 8, 58 + 43, 6, 22, 116 + 44, 58 + 20, 40 };
	const uint8_t *d = dance[step]; int c = d[0], m = d[1], len = m == SLOW ? 116 : 58, r;
	if (!tick) { uint32_t late = (SYS_US - began4) % 960000u; if (late > 14000 && late < 300000) tick = 1; }                       /* she keeps to the beat */
	int t = tick;
	switch (m) {
	case FREEZE: { int k = t * 4 / 58, u = t - (k * 58 + 3) / 4, g = u > 7 ? 7 : u; r = still_[(round_ & 1) * 4 + k] + g * (15 - g) / 12; break; }          /* a pose on each half of a beat, and it dies away */
	case SLOW: r = 58 + t / 2; break;
	case UP: r = 174 + t * 39 / 57; break;
	case STAY: r = 213; break;
	case DOWN: r = 213 - t * 39 / 57; break;
	default: r = from[c] + t;
	}
	if (++tick >= len) {
		tick = 0;
		if (++round_ >= d[2]) { round_ = 0; int n = step + 1 == (int)(sizeof dance / sizeof dance[0]) ? 0 : step + 1, need = dance[n][1] == FREEZE ? 174 : from[dance[n][0]] + (dance[n][0] == 3 ? 40 : 58); if (done >= need) step = n; else if (d[0] == 1) { step = 0; round_ = 5; } }      /* not unpacked yet: the first dance once more */
	}
	return r;
}
static inline uint32_t both4(uint32_t a, uint32_t b) { uint32_t s = a + b, c = ((a & b) | ((a | b) & ~s)) & 0x808080; return c ? (s - (c << 1)) | ((c << 1) - (c >> 7)) : s; }      /* more than white is white */
static uint32_t scale(uint32_t c, int f)    /* f 0..256 */
{
	uint16_t k = (uint16_t)f, lo = (uint16_t)c, r = (uint16_t)((uint16_t)(c >> 16) * k), g = (uint16_t)((uint16_t)(lo >> 8) * k), b = (uint16_t)((uint16_t)(lo & 255) * k);
	return (uint32_t)(r >> 8) << 16 | (g & 0xFF00) | b >> 8;
}
static void light(int t)                     /* two rays from each lamp go over the stage */
{
	static uint32_t pal[256]; static const uint32_t col[2][4] = { { 0x147CB0, 0x10A878, 0x3058C8, 0x147CB0 }, { 0xC02878, 0xB85010, 0x7830C0, 0xC02878 } };
	static const uint8_t bell[24] = { 255, 251, 240, 222, 199, 173, 145, 119, 94, 72, 54, 39, 27, 18, 12, 8, 5, 3, 2, 1, 1, 0, 0, 0 };
	static const uint32_t dusk[3] = { 0x07030F, 0x140828, 0x26104A }; uint32_t v[3][2][RAYS4], *z = pal;
	for (int l = 0; l < 2; l++) {
		int k = t / 700 % 3, f = t % 700; f = f < 444 ? 0 : f - 444; uint32_t c = mix(col[l][k], col[l][k + 1], f), c2 = mix(c, l ? 0x401080 : 0x104080, 120);
		if (t < 128) { c = scale(c, t * 2); c2 = scale(c2, t * 2); }
		int p = 128 + wave(t * 5 / 2 + l * 512, 66) + wave(t * 3 / 2, 16), q = 128 + wave(t * 7 / 4 + 300 + l * 400, 78); if (l) p = 256 - p;
		for (int i = 0; i < RAYS4; i++) {
			int a = i * 32 - p, b = i * 32 - q; if (a < 0) a = -a; if (b < 0) b = -b; a >>= 2; b >>= 2; uint32_t w = 0; if (a < 24) w = scale(c, bell[a]); if (b < 24) w = both4(w, scale(c2, bell[b] >> 1));
			v[2][l][i] = w; v[1][l][i] = (w >> 1 & 0x7F7F7F) - (w >> 4 & 0x0F0F0F); v[0][l][i] = w >> 3 & 0x1F1F1F;
		}
	}
	for (int s = 0; s < 3; s++) {
		uint32_t *a = v[s][0], *b = v[s][1]; for (int i = 0; i < RAYS4; i++) a[i] = both4(a[i], dusk[s]);
		for (int i = 0; i < RAYS4; i++) { uint32_t c = a[i]; for (int j = 0; j < RAYS4; j++) *z++ = both4(c, b[j]); }
	}
	if (!t) for (int i = 0; i < 8; i++) pal[243 + i] = mix(0x180830, 0xC060FF, i * 24 + 20);
	pal256(pal);
}
static int hop(int x, int i)                 /* one letter of some jumps, softly, while it goes by: how high */
{
	if (i % 9 != 4) return 0;
	int d = x - 400; if (d < 0) d = -d;
	return d < 190 ? wave(256 - d * 256 / 190, 32) : 0;
}
static line_t l4; static ring_t r4; static font_t f4; static int level[5]; static uint32_t base4;
static void letters4(void)                   /* the line lies in the strip that is on the screen; what moves in it is drawn anew before the beam comes there */
{
	static const uint16_t ear[5] = { 1 << 0 | 1 << 2, 1 << 9, 1 << 1 | 1 << 5, 1 << 3 | 1 << 6, 1 << 8 | 1 << 4 };
	for (int i = 0; i < 5; i++) { int m = 0; for (int c = 0; c < 16; c++) if (ear[i] >> c & 1 && song_level[c] > m) m = song_level[c]; m = (m << 3) + (m << 1); if (m > 736) m = 736; level[i] += (m - level[i]) >> (m > level[i] ? 1 : 3); }
	for (int x = l4.x, i = l4.first; x < 800; ) {
		const gl_t *g = &f4.g[l4.text[i]]; uint32_t at = base4 + (uint32_t)((x + g->dx) * 2);
		if (l4.text[i] == METER4) {
			if (x > -50) {
				at += 40 * (uint32_t)r4.stride + 6; fill(at, r4.stride, 54, 48, 0);
				for (int k = 0; k < 5; k++) {
					int h = 4 + (level[(k + i) % 5] >> 4), g3 = h > 28 ? 28 : h, y = h > 40 ? 40 : h; uint32_t to = at + (uint32_t)k * 22 + 48u * (uint32_t)r4.stride;
					fill(to - (uint32_t)(g3 * r4.stride), r4.stride, 9, g3, WORD4(0xF2D8)); if (y > 28) fill(to - (uint32_t)(y * r4.stride), r4.stride, 9, y - 28, WORD4(0xFFE3)); if (h > 40) fill(to - (uint32_t)(h * r4.stride), r4.stride, 9, h - 40, WORD4(0xFF52));
				}
			}
		} else if (g->w && x + g->dx > 0) {
			int c = x + (g->adv >> 1), h = hop(c, i), was = hop(c + 5, i);
			if (h || was) { fill(at, r4.stride, g->w, TALL, 0); blt(BLT_COPY, g->at[0] + (uint32_t)(TALL - 68 - 2) * (uint32_t)g->w * 2, g->w * 2, at + (uint32_t)((TALL - 68 - 2 - h) * r4.stride), r4.stride, g->w, 68); }
		}
		x += g->adv; if (++i == l4.len) i = 0;
	}
}
void part4(void)
{
	nseg = done = 0; memset(&job, 0, sizeof job); room = 0; on[0] = on[1] = -1; step = round_ = tick = 0;
	tab = (void *)(big + 16384); uint32_t stage = whole(480000), refl[2]; for (int i = 0; i < 2; i++) { page[i] = whole(GIRL_W * 2 * GIRL_H); refl[i] = whole(GIRL_W * 2 * DEEP); fill(page[i], GIRL_W * 2, GIRL_W, GIRL_H, 0); fill(refl[i], GIRL_W * 2, GIRL_W, DEEP, 0); }
	if (!res_vram("stage4", stage) || !cfont(&f4, "abc4", abc4_h)) return;
	light(0); win(7, 0, 0, 800, 600, stage, 800, WIN_EN | WIN_CLUT8 | WIN_ALPHA(255));
	if (!song(4)) return;
	began4 = SYS_US; if (!res_ram("dance4", raw, RAW)) return;
	tables(); line_new(&l4, &f4, text4, TEXT4_LEN); ring_new(&r4, &f4, text4, TEXT4_LEN, 0); int seen = 0; fresh();
	for (int t = 0; ; t++) {
		int b = t & 1, now = -1;
		if (seen) { now = pose(); seen++; } else if (done >= 58 && (SYS_US - began4) % 960000u < 17000) { seen = 1; now = pose(); }
		girl(b, now);
		for (int y = 0; y < DEEP; y++) blt(BLT_COPY, page[b] + (uint32_t)(GIRL_H - 9 - y - (y >> 1)) * (GIRL_W * 2) + (uint32_t)(4 + wave(t * 7 + y * 60, 1 + (y >> 4))) * 2, GIRL_W * 2, refl[b] + (uint32_t)y * (GIRL_W * 2) + 8, GIRL_W * 2, GIRL_W - 8, 1);
		line_go(&l4, 5); base4 = ring_go(&r4, 5); unpack(frame_us() + 12700); show(); light(t);
		int a = seen > 16 ? 255 : seen * 16; if (a > 255) a = 255;
		win(0, 0, TOP, 800, TALL, base4, r4.stride, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255));
		win(1, GX, GY, GIRL_W, GIRL_H, page[b], GIRL_W * 2, a ? WIN_EN | WIN_ARGB4444 | WIN_ALPHA(a) : 0); win(2, GX, GY + GIRL_H, GIRL_W, DEEP, refl[b], GIRL_W * 2, a ? WIN_EN | WIN_ARGB4444 | WIN_ALPHA(a * 90 / 255) : 0);
		letters4(); if (keys()) return;
	}
}
