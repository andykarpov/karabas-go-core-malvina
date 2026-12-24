/* Shick, part 5 (Shock Megademo: "LOADING SOME GREETS"): the sign SHACK in neon on a brick wall, and over it the longest line of
 * the demo, 3674 letters on a wave. The words carry their own orders, as there: the ink, and how far the wave turns from a
 * letter to the next. O and P change the speed of the line, as the line itself says.
 *
 * There a letter took 32 pixels, 3 a frame at 50 Hz: 0.2133 s; here 90 pixels, 7 a frame at 60.3 Hz: 0.2132 s. The wave is the
 * original's: a turn in 128 frames of 50 Hz. A letter keeps the phase it came in with, so nothing jumps where the wave changes.
 *
 * Around it a wet night: rain before the wall, the floor that has the sign in it, sparks that run along the tubes. Windows:
 * 0 the page, 1 the floor (32 ready pictures of the ripples); sprites: the sparks. Each frame, in the page not on the screen:
 * the wall comes back where things were two frames ago, then the rain, then the letters; the blitter does the list of this
 * frame (pump) while the processor writes the next one. */
#include <stdio.h>
#include "mega.h"
#include "part1.h"
#include "part5.h"
#include "res.h"

#define PITCH5 90
#define LETTER 45                            /* the box's left edge from the middle of the letter */
#define MIDDLE 164                           /* of the wave, for the base line */
#define SWING 80
#define WAVE5 424                            /* 65536 a turn: 128 frames of 50 Hz */
#define SPEEDS 32
#define REPEAT 12                            /* frames between two steps of a held key: 10 of 50 Hz */
#define FH (600 - FLOOR5)
#define RIPPLES 32
#define RIPPLE_T 5                           /* frames a picture of the floor stays */
#define RINGS 10
#define RAIN 46
#define MOST5 72
#define STEP5_US 100000u
#define BARS5 112
#ifndef DIAG
#define DIAG 0
#endif
#define S(a) (sin1k[(a) & 1023])
static inline int32_t M(int16_t a, int16_t b)
{
	int32_t r = a;
	__asm__("muls.w %1,%0" : "+d"(r) : "dmi"(b) : "cc");
	return r;
}
static uint32_t wall, page[2], floor_w[RIPPLES], drops[3], sparks, row5[600];

/* ---------------------------------------------------------------- the list for the blitter */
typedef struct { uint32_t src, dst, strides, size, c1, c2; uint16_t cmd, pad; } op_t;
static op_t ops[2][2 * MOST5 + 4], *put_at; static const op_t *do_at, *do_end;
static struct { uint32_t off, size; } was[2][MOST5]; static int was_n[2];
static void pump5(void)
{
	const op_t *q = do_at;
	if (q == do_end) return;
	__asm__ volatile("movem.l (%0),%%d0-%%d5\n\tmovem.l %%d0-%%d5,0xE20004\n\tmove.w 24(%0),0xE20000" : : "a"(q) : "d0", "d1", "d2", "d3", "d4", "d5", "memory");
	do_at = q + 1;
}
#define PUMP() do { if (!(BLT_STATUS & 1)) pump5(); } while (0)
#define WH(w, h) ((uint32_t)(w) << 16 | (uint32_t)(h))
static void show(int b, uint32_t src, int stride, int x, int y, int w, int h)     /* a picture on the page; it is wiped two frames later */
{
	if (x < 0) { src += (uint32_t)(-x * 2); w += x; x = 0; }
	if (x + w > 800) w = 800 - x;
	if (y < 0) { src += (uint32_t)M((int16_t)-y, (int16_t)stride); h += y; y = 0; }
	if (y + h > FLOOR5) h = FLOOR5 - y;
	if (w <= 0 || h <= 0 || was_n[b] == MOST5) return;
	uint32_t off = row5[y] + (uint32_t)(x + x), size = WH(w, h);
	was[b][was_n[b]].off = off; was[b][was_n[b]++].size = size;
	op_t *q = put_at++;
	q->src = src; q->dst = page[b] + off; q->strides = (uint32_t)stride << 16 | 1600; q->size = size; q->cmd = BLT_BLEND;
}

/* ---------------------------------------------------------------- made once */
static uint32_t seed5;
static uint32_t rnd5(uint32_t n) { seed5 ^= seed5 << 13; seed5 ^= seed5 >> 17; seed5 ^= seed5 << 5; return ((seed5 & 0xFFFF) * n) >> 16; }
static void copy5(uint32_t src, uint32_t dst, int ss, int ds, int w, int h, int cmd)
{
	while (BLT_STATUS & 1) ;
	BLT_SRC = src; BLT_DST = dst; BLT_SSTRIDE = (uint16_t)ss; BLT_DSTRIDE = (uint16_t)ds; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h; BLT_CMD = (uint16_t)cmd;
}
static void clear5(uint32_t at, uint32_t n)      /* n bytes, a multiple of 2048 or less than it */
{
	for (; n; ) { uint32_t h = n >> 11; if (h > 2000) h = 2000; blt_wait(); BLT_COLOR = 0xFF000000; BLT_DST = at; BLT_DSTRIDE = 2048; BLT_W = 1024; BLT_H = (uint16_t)(h ? h : 1); BLT_CMD = BLT_FILL; if (!h) break; at += h << 11; n -= h << 11; }
	blt_wait();
}
static const uint8_t bay5[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
/* The wall with the sign, then the floor: of 256 colours, from shick.dat */
static int picture(uint32_t floor)
{
	static uint16_t pal[256] __attribute__((aligned(4))); static uint8_t part[32 * 800] __attribute__((aligned(4)));
	if (res_open("wall5") != 512 + 800 * (FLOOR5 + FROWS5) || !res_read(pal, 512)) return 0;
	for (int y = 0; y < FLOOR5 + FROWS5; ) {
		int n = FLOOR5 + FROWS5 - y; if (n > 32) n = 32;
		if (!res_read(part, (uint32_t)n * 800)) return 0;
		const uint8_t *s = part;
		for (; n--; y++) {
			uint32_t at = y < FLOOR5 ? wall + row5[y] : floor + row5[y - FLOOR5]; vram_at(at);
			volatile uint32_t *d = (volatile uint32_t *)VRAM(at);
			for (int x = 0; x < 100; x++, s += 8, d += 4) {
				d[0] = (uint32_t)pal[s[0]] << 16 | pal[s[1]]; d[1] = (uint32_t)pal[s[2]] << 16 | pal[s[3]];
				d[2] = (uint32_t)pal[s[4]] << 16 | pal[s[5]]; d[3] = (uint32_t)pal[s[6]] << 16 | pal[s[7]];
			}
		}
	}
	return 1;
}
static uint16_t argb4d(uint32_t c, int t)    /* solid; t 0..15: the dither between two of the 16 steps */
{
	return (uint16_t)(0xF000 | (((c >> 16 & 255) * 15 + (uint32_t)t * 16 + 8) >> 8) << 8 | (((c >> 8 & 255) * 15 + (uint32_t)t * 16 + 8) >> 8) << 4 | ((c & 255) * 15 + (uint32_t)t * 16 + 8) >> 8);
}
/* the letters: only the pairs of ink and letter that the words have. An ink is four colours down the letter, a rim, a side */
static const struct { uint32_t c[4], rim, side; } ink5[8] = {
	{ { 0, 0, 0, 0 }, 0, 0 },
	{ { 0xD8E4FF, 0x5C8CFF, 0x2A44E0, 0x8CB0FF }, 0xE8F0FF, 0x141C60 }, { { 0xFFE0D0, 0xFF6450, 0xD01830, 0xFF9070 }, 0xFFF0E8, 0x5A0C14 },
	{ { 0xFFE4FF, 0xFF74E8, 0xC824A8, 0xFFA0F0 }, 0xFFF0FF, 0x540C50 }, { { 0xF0FFD8, 0x74F070, 0x18A848, 0xA0F48C }, 0xF0FFE8, 0x0A4426 },
	{ { 0xEAFFFF, 0x64E4FF, 0x1C86D4, 0x98ECFF }, 0xF0FFFF, 0x0C345C }, { { 0xFFFBD8, 0xFFD23A, 0xFF7A1A, 0xFFE27A }, 0xFFFFFF, 0x5E1E05 },
	{ { 0xFFFFFF, 0xDCE6F6, 0x8C98BC, 0xF0F4FF }, 0xFFFFFF, 0x2C2E50 } };
static uint32_t let[8][CHARS5];
static void letters5(void)
{
	static uint16_t c[112][16], face4[112][4]; int n = 0;
	for (int i = 0; i < 8; i++) for (int k = 0; k < CHARS5; k++) let[i][k] = 0;
	int ink = 4;
	for (const uint8_t *t = p5_text; *t != 255; t++) { if ((*t & 0xF0) == 0x80) ink = *t & 7; else if (*t && *t < 0x80) let[ink][*t - 1] = 1; }
	for (int i = 1; i < 8; i++) {
		for (int y = 0; y < 112; y++) {      /* the face goes from the line of the capitals' tops to the base */
			int f = (y - (BASE5 - 66)) * 768 / 66, s; f = f < 0 ? 0 : f > 767 ? 767 : f; s = f >> 8;
			uint32_t face = mix(ink5[i].c[s], ink5[i].c[s + 1], f & 255), side = ink5[i].side;
			for (int k = 1; k < 4; k++) c[y][k] = argb4(side, k * 4 - 1);
			for (int k = 0; k < 4; k++) face4[y][k] = argb4d(face, bay5[y & 3][k]);
			c[y][0] = 0; c[y][4] = argb4(mix(side, face, 48), 15); c[y][13] = argb4(side, 15); c[y][14] = argb4(mix(side, 0, 80), 15); c[y][15] = argb4(ink5[i].rim, 8);
			for (int k = 5; k < 8; k++) c[y][k] = argb4(mix(side, ink5[i].rim, (k - 4) * 64), 15);
			for (int k = 8; k < 13; k++) c[y][k] = argb4(mix(ink5[i].rim, face, (k - 8) * 64), 15);
		}
		for (int k = 0; k < CHARS5; k++) {
			if (!let[i][k]) continue;
			const box5_t *b = &p5_box[k]; const uint8_t *s = p5_font + b->at; uint32_t at = whole((uint32_t)((b->w * 2 * b->h) + 2047) & ~2047u);
			let[i][k] = at; clear5(at, (uint32_t)((b->w * 2 * b->h) + 2047) & ~2047u); vram_at(at);
			volatile uint16_t *d = (volatile uint16_t *)VRAM(at); n++;
			for (int y = 0; y < b->h; y++) for (int w = b->w; w > 0; ) {
				int r = (*s >> 4) + 1, q = *s++ & 15; w -= r;
				if (!q) d += r;
				else if (q == 12) { const uint16_t *v = face4[b->y + y]; for (; r--; ) *d++ = v[r & 3]; }
				else { uint16_t v = c[b->y + y][q]; while (r--) *d++ = v; }
			}
		}
	}
	if (DIAG) printf("letters: %d pictures\n", n);
}
static void floors(uint32_t still)
{
	uint32_t rings = whole(12 * 64 * 2 * 24);
	vram_at(rings);
	volatile uint16_t *d = (volatile uint16_t *)VRAM(rings);
	for (int k = 0; k < 12; k++) for (int y = 0; y < 24; y++) for (int x = 0; x < 64; x++) {     /* a ring that grows and goes out */
		int u = 2 * x - 63, v = (2 * y - 23) * 5 / 2, q = u * u + v * v, r = 6 + k * 5, w = q - r * r; if (w < 0) w = -w;
		int a = (12 - k) * (r * 5 - w) / (r * 5); *d++ = a > 0 ? argb4(0xD0C8FF, a > 11 ? 11 : a) : 0;
	}
	int16_t at[RINGS][3];
	for (int i = 0; i < RINGS; i++) { at[i][0] = (int16_t)(10 + i * 78 + (int)rnd5(40)); at[i][1] = (int16_t)rnd5(FH - 26); at[i][2] = (int16_t)rnd5(RIPPLES); }
	for (int f = 0; f < RIPPLES; f++) {
		floor_w[f] = whole(1600 * FH);
		for (int y = 0; y < FH; y++) {           /* a line of the floor goes to and fro, more so nearer to the eye */
			int a = 40 + y * 5, dx = (int)((M((int16_t)a, (int16_t)((S(f * 32 + y * 61) >> 1) + (S(f * 64 - y * 97) >> 2) + (S(y * 171 + f * 32) >> 2))) + (1 << 19)) >> 20);
			uint32_t s = still + row5[y], t = floor_w[f] + row5[y];
			copy5(s, t, 1600, 1600, 800, 1, BLT_COPY);
			if (dx > 0) copy5(s, t + (uint32_t)dx * 2, 1600, 1600, 800 - dx, 1, BLT_COPY);
			if (dx < 0) copy5(s + (uint32_t)-dx * 2, t, 1600, 1600, 800 + dx, 1, BLT_COPY);
		}
		for (int i = 0; i < RINGS; i++) { int k = (f - at[i][2]) & (RIPPLES - 1); if (k < 12) copy5(rings + (uint32_t)k * 3072, floor_w[f] + row5[at[i][1]] + (uint32_t)at[i][0] * 2, 128, 1600, 64, 24, BLT_BLEND); }
	}
	blt_wait();
}
#define DW 8
static const uint8_t drop_h[3] = { 14, 20, 28 };
static struct { int32_t x, y; int16_t vx, vy; uint8_t k; } rain5[RAIN];
static void small5(void)
{
	static const uint32_t c[3] = { 0x8090D0, 0xA8B8F0, 0xD8E4FF };
	for (int k = 0; k < 3; k++) {
		int h = drop_h[k]; drops[k] = whole(DW * 2 * 32); vram_at(drops[k]); volatile uint16_t *d = (volatile uint16_t *)VRAM(drops[k]);
		for (int y = 0; y < h; y++) for (int x = 0; x < DW; x++) {     /* it falls to the left a little; its head is the brightest */
			int m = (h - 1 - y) * 64 + 32 - x * 256, a; if (m < 0) m = -m;
			a = (256 - m) * (y + 2) * (7 + k * 2) / (h * 256); *d++ = a > 0 ? argb4(c[k], a > 15 ? 15 : a) : 0;
		}
	}
	for (int i = 0; i < RAIN; i++) { int k = i % 5 < 2 ? 0 : i % 5 < 4 ? 1 : 2; rain5[i].k = (uint8_t)k; rain5[i].x = (int32_t)rnd5(900) << 8; rain5[i].y = (int32_t)rnd5(FLOOR5) << 8; rain5[i].vy = (int16_t)(2700 + k * 900 + (int)rnd5(500)); rain5[i].vx = (int16_t)(rain5[i].vy >> 2); }
	sparks = whole(8 * 2048); vram_at(sparks); volatile uint16_t *d = (volatile uint16_t *)VRAM(sparks);
	for (int k = 0; k < 8; k++) for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
		int q = (2 * x - 31) * (2 * x - 31) + (2 * y - 31) * (2 * y - 31), a = q > 700 ? 0 : (700 - q) * (700 - q) / 37000; if (a > 13) a = 13;
		*d++ = argb4(0xFFFFFF, a * k / 7);
	}
}

/* ---------------------------------------------------------------- the next frame's list */
static struct { uint8_t c, ink; uint16_t ph; } seen5[16];     /* the letters on the screen, by their place & 15 */
static uint32_t first5, next5; static int32_t left5; static const uint8_t *word5; static int ink_now, wave_now; static uint16_t ph_in, ph_now;
static void words5(int speed)
{
	left5 -= speed;                          /* where the middle of the letter first5 is */
	ph_now = (uint16_t)(ph_now + WAVE5);
	while (left5 < -PITCH5) { left5 += PITCH5; first5++; }
	while (left5 + (int32_t)(next5 - first5) * PITCH5 < 800 + PITCH5) {
		uint8_t c;
		for (;;) {
			c = *word5++;
			if (c == 255) word5 = p5_text;
			else if (c >= 0x90) wave_now = c & 15;
			else if (c >= 0x80) ink_now = c & 15;
			else break;
		}
		ph_in = (uint16_t)(ph_in - ((uint32_t)wave_now << 11));
		seen5[next5 & 15].c = c; seen5[next5 & 15].ink = (uint8_t)ink_now; seen5[next5++ & 15].ph = ph_in;
	}
}
static void next_frame(int b)
{
	uint32_t pg = page[b];
	for (int i = 0; i < was_n[b]; i++) { op_t *q = put_at++; uint32_t f = was[b][i].off; q->src = wall + f; q->dst = pg + f; q->strides = 1600u << 16 | 1600; q->size = was[b][i].size; q->cmd = BLT_COPY; if (!(i & 3)) PUMP(); }
	was_n[b] = 0;
	for (int i = 0; i < RAIN; i++) {
		int k = rain5[i].k;
		rain5[i].x -= rain5[i].vx; rain5[i].y += rain5[i].vy;
		if (rain5[i].y > (int32_t)FLOOR5 << 8) { rain5[i].y = -(int32_t)(drop_h[k] + rnd5(40)) << 8; rain5[i].x = (int32_t)rnd5(930) << 8; }
		show(b, drops[k], DW * 2, (int)(rain5[i].x >> 8), (int)(rain5[i].y >> 8), DW, drop_h[k]); PUMP();
	}
	int x = (int)left5 - LETTER;
	for (uint32_t n = first5; n != next5; n++, x += PITCH5) {
		int c = seen5[n & 15].c; if (!c) continue;
		const box5_t *q = &p5_box[c - 1];
		show(b, let[seen5[n & 15].ink][c - 1], q->w * 2, x + q->x, MIDDLE - BASE5 + q->y + (int)((M(S((uint16_t)(ph_now + seen5[n & 15].ph) >> 6), SWING) + 8192) >> 14), q->w, q->h); PUMP();
	}
}

static void say5(void)                       /* no picture, no part: the loader's words stay for a while */
{
	for (uint32_t t = SYS_US; SYS_US - t < 3000000; ) if (keys()) break;
}
void part5(void)
{
	uint32_t from = SYS_US;
	loader(5);
	for (int y = 0; y < 600; y++) row5[y] = (uint32_t)y * 1600;
	seed5 = 90125; wall = whole(1600 * 600); page[0] = whole(1600 * 600); page[1] = whole(1600 * 600);
	uint32_t still = whole(1600 * FROWS5), t0 = SYS_US;
	if (!picture(still)) { say5(); return; }
	uint32_t t1 = SYS_US; letters5(); uint32_t t2 = SYS_US; floors(still); small5(); uint32_t t3 = SYS_US;
	if (DIAG) printf("made: wall %lu letters %lu the rest %lu\n", (unsigned long)(t1 - t0), (unsigned long)(t2 - t1), (unsigned long)(t3 - t2));
	for (int k = 0; k < 2; k++) copy5(wall, page[k], 1600, 1600, 800, FLOOR5, BLT_COPY);
	blt_wait();
	while (SYS_US - from < 2500000) if (keys()) break;
	was_n[0] = was_n[1] = 0; do_at = do_end = put_at = ops[0];
	first5 = next5 = 0; left5 = 800 + PITCH5; word5 = p5_text; ink_now = 4; wave_now = 4; ph_in = ph_now = 0;
	int t = 0, step = 0, b = 0, cur = 0, late = 0, bar_was = 0, pics = 0, speed = 3, wait = 0; uint32_t most = 0, busy = 0, idle = 0;
	VID_WIN[0].ctrl = 0; VID_WIN[1].ctrl = 0;    /* the loader's word */
	song_start(song5, 1);
	uint32_t at = SYS_US, last;
	while (VID_LINE & 0x8000) ;
	while (!(VID_LINE & 0x8000)) ;
	last = SYS_US;
	for (;; t++) {
		while (last - at >= STEP5_US) { at += STEP5_US; if (++step == BARS5 * 16) step = 0; }
		if ((step >> 4) != bar_was) {
			if (late || DIAG) printf("bar %d: %lu us, counting %lu, then waiting %lu, pictures %d, late %d\n", bar_was, (unsigned long)most, (unsigned long)busy, (unsigned long)idle, pics, late);
			bar_was = step >> 4; most = 0; late = 0;
		}
		put_at = ops[cur ^ 1];
		if (t >= 40) words5((speed * 7 + 1) / 3);
		next_frame(b);
		uint32_t mid = SYS_US;
		while (do_at != do_end) PUMP();
		blt_wait();
		{ uint32_t now = SYS_US; if (now - last > most) { most = now - last; busy = mid - last; idle = now - mid; pics = was_n[b]; } }
		while (VID_LINE & 0x8000) ;
		while (!(VID_LINE & 0x8000)) ;
		uint32_t now = SYS_US;
		if (now - last > 25000) { lost++; late++; }
		last = now;
		/* the sign comes on as such tubes do: twice it does not hold */
		static const int16_t on[][2] = { { 0, 0 }, { 10, 0 }, { 20, 110 }, { 30, 36 }, { 42, 160 }, { 54, 90 }, { 90, 255 } };
		int a = 255; for (int i = 0; i < 6; i++) if (t >= on[i][0] && t < on[i + 1][0]) a = on[i][1] + (on[i + 1][1] - on[i][1]) * (t - on[i][0]) / (on[i + 1][0] - on[i][0]);
		win(0, 0, 0, 800, FLOOR5, page[b ^ 1], 1600, (uint16_t)(WIN_EN | WIN_RGB565 | WIN_ALPHA(a)));
		win(1, 0, FLOOR5, 800, FH, floor_w[t / RIPPLE_T % RIPPLES], 1600, (uint16_t)(WIN_EN | WIN_RGB565 | WIN_ALPHA(a)));
		for (int i = 0; i < 4; i++) {
			const spot5_t *w = &p5_way[(uint32_t)(t + i * (WAY5 / 4)) % WAY5];
			VID_SPR[i].base = sparks + (uint32_t)w->l * 2048; VID_SPR[i].x = (int16_t)(w->x - 16); VID_SPR[i].y = (int16_t)(w->y - 16); VID_SPR[i].ctrl = t > 90 && w->l;
		}
		do_at = ops[cur ^ 1]; do_end = put_at; cur ^= 1; b ^= 1;
		if (keys()) break;
		if (!key_op) wait = 0;               /* O slower, P faster: 0 to 31 of the original's pixels a frame */
		else if (--wait <= 0) { wait = REPEAT; speed += key_op; if (speed < 0) speed = 0; if (speed >= SPEEDS) speed = SPEEDS - 1; }
	}
	do_at = do_end; blt_wait();
}
