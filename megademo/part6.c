/* Shick, part 6 (Shock Megademo: "DO YOU PLAY CHESS?"): a marble board below, the same above, both run and swing to one law,
 * and between them "the smallest chars in the world" float by. Q, A, O and P fly, as the words say.
 *
 * A plane is 240 lines of 256 colours. The board repeats itself after two tiles, and at the line d from the horizon two tiles are
 * just d + D06 pixels: so a line with any shift aside is a piece of one long ready line. There is one for each of N phases of
 * the way ahead (floor6 in shick.dat has a period of it, the blitter makes it 800 + a period long), once for the even shifts and
 * once for the odd ones, since the blitter counts in words; near the horizon also half a pixel aside. 25 MB.
 * Each frame: 480 copies of one line, for the floor and for the ceiling the same ones.
 *
 * Colours 0..191 are 16 shades of marble in 12 depths of the haze. The haze above is not the haze below: they change while the
 * beam is between the planes, which has colours of its own (192..255). The haze's own colours go slowly round.
 * Windows: 0 the words, 1 and 2 the words in the polished floor and ceiling, 3 the ceiling, 4 between, 5 the floor. */
#include <stdio.h>
#include <string.h>
#include "mega.h"
#include "part1.h"
#include "part6.h"
#include "res.h"

#define BANDY 240
#define BANDH 120
#define FLOORY (BANDY + BANDH)
#define RING 1024                            /* the words' strip goes round; what is in its first 800 is there again after it */
#define RSTRIDE 4096
#define SPEED6 3                             /* there 8 pixels a letter, 1 a frame; here 28.95 */
#define FLOAT6 538                           /* 65536 a turn: 101 frames of 50 Hz */
#define SWING6 32
#define STEP6_US 140000u
#define BARS6 72
#define UNIT6 (65536 / NMAX6)                /* one phase of the way ahead */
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
static inline uint16_t MH(uint16_t a, uint16_t b)       /* a * b / 65536 */
{
	uint32_t r = a;
	__asm__("mulu.w %1,%0\n\tswap %0" : "+d"(r) : "dmi"(b) : "cc");
	return (uint16_t)r;
}
static uint32_t page6[2], ring6, mirror6, band6;

/* ---------------------------------------------------------------- the colours */
static uint32_t base6[192], fogc[2], pal6[2][2][192], mid6[2][64]; static int pal_on, pal_new;     /* [which of two][above, below] */
static const uint32_t haze[8][2] = { { 0x5ABEFF, 0xFF78BE }, { 0x5AE6E0, 0xFF7890 }, { 0x74E8A8, 0xFF9A62 }, { 0x6CD0FF, 0xFFC05A },
	{ 0x7CA0FF, 0xFF8C74 }, { 0xB08CFF, 0xFF6E9C }, { 0xF088E8, 0xB478FF }, { 0x8C9CFF, 0xE874F0 } };
static uint32_t part_of(uint32_t c, int f)   /* f 0..256 */
{
	uint32_t r = 0;
	for (int s = 16; s >= 0; s -= 8) r |= (uint32_t)(M((int16_t)(c >> s & 255), (int16_t)f) >> 8) << s;
	return r;
}
static const uint16_t fogw[12] = { 0, 14, 30, 50, 72, 96, 122, 150, 178, 206, 232, 256 };
static void base(void)
{
	static const uint32_t way[4] = { 0x1B1140, 0x5030A4, 0xC4CDEA, 0xFFFFFF };
	for (int k = 0; k < 16; k++) {
		uint32_t c = k < 6 ? mix(way[0], way[1], k * 256 / 6) : k < 9 ? mix(way[1], way[2], (k - 6) * 256 / 3) : mix(way[2], way[3], (k - 9) * 256 / 6);
		for (int f = 0; f < 12; f++) base6[f * 16 + k] = part_of(c, 256 - fogw[f]);
	}
}
/* a new set of colours is made in 29 small steps, one a frame; then it is the one on the screen */
static int pal_step; static uint32_t haze_t;
static void colours(void)
{
	int n = pal_on ^ 1;
	if (pal_step == 0) {
		uint32_t q = haze_t >> 9; int f = (int)(haze_t >> 1 & 255);
		for (int i = 0; i < 2; i++) fogc[i] = mix(haze[q & 7][i], haze[(q + 1) & 7][i], f);
		haze_t += 6;
	} else if (pal_step <= 24) {
		int i = (pal_step - 1) & 1, f = (pal_step - 1) >> 1; uint32_t add = part_of(fogc[i], fogw[f]), *d = &pal6[n][i][f * 16]; const uint32_t *b = &base6[f * 16];
		for (int k = 0; k < 16; k++) *d++ = *b++ + add;
	} else {                                 /* between the planes: the haze above, a dark sky, a dark ground, the haze below */
		int k = (pal_step - 25) * 16;
		for (int e = k + 16; k < e; k++) {
			static const uint32_t in[3] = { 0x2A2F8A, 0x160A3A, 0x6A1F7A };
			int z = k * 260 / 63, i = z >> 6, f = (z & 63) * 4; if (i > 3) { i = 3; f = 256; }
			mid6[n][k] = mix(i ? in[i - 1] : fogc[0], i < 3 ? in[i] : fogc[1], f);
		}
	}
	if (++pal_step == 29) { pal_step = 0; pal_new = 1; }
}
static void put_colours(const uint32_t *s, int at, int n)            /* n: a multiple of 8 */
{
	volatile uint32_t *d = &VID_PALETTE[at];
	n = (n >> 3) - 1;
	__asm__ volatile("1:\tmovem.l (%0)+,%%d0-%%d6/%%a2\n\tmovem.l %%d0-%%d6/%%a2,(%1)\n\tlea 32(%1),%1\n\tdbra %2,1b" : "+a"(s), "+a"(d), "+d"(n) : : "d0", "d1", "d2", "d3", "d4", "d5", "d6", "a2", "memory");
}
static int beam_has;                         /* whose colours are in: 0 above, 1 below */
static inline void beam(void)                /* by the beam and not by the frame: a late frame has the right colours too */
{
	uint16_t v = VID_LINE;
	if (v & 0x8000) { if (beam_has) { put_colours(pal6[pal_on][0], 0, 192); put_colours(mid6[pal_on], 192, 64); beam_has = 0; } }
	else if (!beam_has && v > BANDY + 1 && v < 600) { put_colours(pal6[pal_on][1], 0, 192); beam_has = 1; }
}

/* ---------------------------------------------------------------- the boards */
typedef struct { uint32_t at[4]; uint16_t period, many, bytes, first; } row6_t;      /* at: even, odd; half a pixel aside: even, odd */
static row6_t row6[ROWS6];
static void copy6(uint32_t src, uint32_t dst, int stride, int w, int h)
{
	blt_wait();
	BLT_SRC = src; BLT_DST = dst; BLT_SSTRIDE = (uint16_t)stride; BLT_DSTRIDE = (uint16_t)stride; BLT_W = (uint16_t)w; BLT_H = (uint16_t)h; BLT_CMD = BLT_COPY;
}
/* A period of each phase, 4 bits a pixel -> colours, from the pixel 0 and from the pixel 1; the haze is between two depths by a 2 x 2 dither */
static void unpack(uint32_t e, uint32_t o, int bytes, const uint8_t *s, int p, int n, int d)
{
	static uint16_t tab[512]; int32_t e_d = 286 << 12;
	for (int k = 0; k < d; k++) e_d -= e_d * 3 >> 6;                     /* e ** (-d / 21) */
	int fog = (int)(e_d >> 12); if (fog > 256) fog = 256;
	int i = 0; while (i < 10 && fogw[i + 1] <= fog) i++;
	int f = (fog - fogw[i]) * 4 / (fogw[i + 1] - fogw[i]); if (f > 4) f = 4;            /* of 4 pixels f have the next depth */
	int a = i + (f > ((d & 1) ? 3 : 0)), b = i + (f > ((d & 1) ? 1 : 2));
	for (int k = 0; k < 256; k++) { tab[k] = (uint16_t)((a * 16 + (k >> 4)) << 8 | (b * 16 + (k & 15))); tab[256 + k] = (uint16_t)((b * 16 + (k & 15)) << 8 | (a * 16 + (k >> 4))); }
	int w = (p + 1) >> 1;
	vram_at(e);                              /* both are in one 4 MB */
	for (; n--; e += (uint32_t)bytes, o += (uint32_t)bytes) {
		unsigned first = *s, last = s[w - 1]; int k = w - 1; uint16_t *t = (uint16_t *)VRAM(e), *u = (uint16_t *)VRAM(o) - 1;
		uint16_t keep = *(volatile uint16_t *)u;             /* the odd ones begin a word before their place: a word there stays */
		__asm__ volatile("moveq #0,%%d0\n\tmoveq #0,%%d2\n1:\tclr.w %%d0\n\tmove.b (%0)+,%%d0\n\tadd.w %%d0,%%d0\n\tmove.w (%4,%%d0.w),(%1)+\n\tmove.w (%5,%%d0.w),%%d1\n\tmove.b %%d1,%%d2\n\tmove.w %%d2,(%2)+\n\tmove.w %%d1,%%d2\n\tdbra %3,1b"
			: "+a"(s), "+a"(t), "+a"(u), "+d"(k) : "a"(tab), "a"(tab + 256) : "d0", "d1", "d2", "cc", "memory");
		*(volatile uint16_t *)((uint16_t *)VRAM(o) - 1) = keep;
		*(volatile uint16_t *)u = tab[(last << 4 & 255) | first >> 4];
	}
}
#define HEAD6 10240                          /* more than the longest piece: 80 phases of 123 bytes */
#define LUMP6 65536u
static uint32_t t_read, t_cpu;
static int boards(void)
{
	static uint8_t buf[HEAD6 + LUMP6] __attribute__((aligned(4))); const uint8_t *s = buf, *end = buf; uint32_t left = FLOOR6_LEN;
	if (res_open("floor6") != (int32_t)FLOOR6_LEN) return 0;
	for (int d = 0; d < ROWS6; d++) {
		row6_t *r = &row6[d]; int p = d + D06, n = p6_many[d], w = (800 + p + 3) >> 1; uint32_t bytes = (uint32_t)w * 2;
		r->period = (uint16_t)p; r->many = (uint16_t)n; r->bytes = (uint16_t)bytes; r->first = (uint16_t)((p - 400 % p) % p);
		for (int half = 0; half < (d < HALF6 ? 2 : 1); half++) {
			uint32_t t0 = SYS_US;
			uint32_t need = (uint32_t)n * (uint32_t)((p + 1) >> 1), rest = (uint32_t)(end - s);
			if (rest < need) {               /* the card is quick only in big lumps */
				uint32_t lump = left < LUMP6 ? left : LUMP6; uint8_t *to = buf + HEAD6 - rest;
				memmove(to, s, rest); if (!res_read(buf + HEAD6, lump)) return 0;
				left -= lump; s = to; end = buf + HEAD6 + lump;
			}
			t_read += SYS_US - t0;
			uint32_t e = whole(2 * bytes * (uint32_t)n), o = e + bytes * (uint32_t)n;
			blt_wait(); r->at[half * 2] = e; r->at[half * 2 + 1] = o; t0 = SYS_US; unpack(e, o, (int)bytes, s, p, n, d); s += need; t_cpu += SYS_US - t0;
			int have = p;                    /* pixels; an odd period goes on in the other one */
			if (p & 1) {
				copy6(o, e + (uint32_t)p + 1, (int)bytes, (p - 1) >> 1, n); copy6(e, o + (uint32_t)p - 1, (int)bytes, (p + 1) >> 1, n);
				have = 2 * p;
			}
			for (int k = have >> 1; k < w; k <<= 1) { int c = w - k < k ? w - k : k; copy6(e, e + (uint32_t)k * 2, (int)bytes, c, n); copy6(o, o + (uint32_t)k * 2, (int)bytes, c, n); }
			if (keys()) return -1;
		}
	}
	blt_wait();
	return 1;
}
static void between(void)
{
	static const uint8_t bay[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
	band6 = whole(800 * BANDH); vram_at(band6);
	for (int y = 0; y < BANDH; y++) {
		volatile uint8_t *d = (volatile uint8_t *)VRAM(band6 + (uint32_t)y * 800);
		uint8_t four[4]; for (int x = 0; x < 4; x++) four[x] = (uint8_t)(192 + (y * 63 * 16 / (BANDH - 1) + bay[y & 3][x]) / 16);
		for (int x = 0; x < 800; x += 4) *(volatile uint32_t *)(d + x) = (uint32_t)four[0] << 24 | (uint32_t)four[1] << 16 | (uint32_t)four[2] << 8 | four[3];
	}
}

/* ---------------------------------------------------------------- the words */
static uint8_t words6[LINE6_LEN] __attribute__((aligned(4))); static const uint8_t *word_at, *word_end; static uint32_t col_at; static uint16_t ink6[TH6][16];
static void inks6(void)
{
	static const uint32_t g[3] = { 0xFFFFFF, 0xFFF07A, 0xFFA03A };
	for (int y = 0; y < TH6; y++) {
		int z = (y - 9) * 512 / 27; z = z < 0 ? 0 : z > 511 ? 511 : z; uint32_t c = mix(g[z >> 8], g[(z >> 8) + 1], z & 255);
		for (int k = 0; k < 16; k++) ink6[y][k] = k <= 6 ? (uint16_t)(k ? argb4(0x0A0326, k * 15 / 6) : 0) : argb4(mix(0x0A0326, c, (k - 6) * 256 / 9), 15);
	}
}
static void column(void)                     /* the next column of the words into the strip, and its reflection */
{
	uint32_t x = col_at++ & (RING - 1), a = ring6 + x * 2, m = mirror6 + x * 2 + (TH6 - 1) * RSTRIDE; int two = x < 800 + 8;
	vram_at(a);
	const uint8_t *s = word_at; const uint16_t *c = ink6[0]; volatile uint16_t *p = (volatile uint16_t *)VRAM(a), *q = (volatile uint16_t *)VRAM(m);
	for (int y = 0; y < TH6; ) {
		int n = (*s >> 4) + 1, k = *s++ & 15; y += n;
		if (two) for (; n--; c += 16, p += RSTRIDE / 2, q -= RSTRIDE / 2) { uint16_t v = c[k]; p[0] = v; p[RING] = v; q[0] = v; q[RING] = v; }
		else for (; n--; c += 16, p += RSTRIDE / 2, q -= RSTRIDE / 2) { uint16_t v = c[k]; p[0] = v; q[0] = v; }
	}
	word_at = s < word_end ? s : words6;
}

/* ---------------------------------------------------------------- a frame */
static uint32_t ahead, aside;                /* 65536 = two tiles */
static void draw(uint32_t pg)
{
	uint16_t f = (uint16_t)ahead, a = (uint16_t)aside;
	const row6_t *r = row6; uint32_t up = pg + (ROWS6 - 1) * 800, dn = pg + ROWS6 * 800;
	blt_wait();
	BLT_W = 400; BLT_H = 1; BLT_SSTRIDE = 0; BLT_DSTRIDE = 0;
	for (int d = 0; d < ROWS6; d++, r++, up -= 800, dn += 800) {
		uint32_t row = (uint32_t)M((int16_t)MH(f, r->many), (int16_t)r->bytes), src; uint16_t x;
		if (d < HALF6) {
			x = (uint16_t)(MH(a, (uint16_t)(r->period * 2)) + r->first * 2); if (x >= r->period * 2) x = (uint16_t)(x - r->period * 2);
			src = r->at[(x & 1) << 1 | (x >> 1 & 1)] + row + (x >> 2 << 1);
		} else {
			x = (uint16_t)(MH(a, r->period) + r->first); if (x >= r->period) x = (uint16_t)(x - r->period);
			src = r->at[x & 1] + row + (x & 0xFFFE);
		}
		while (BLT_STATUS & 1) ;
		BLT_SRC = src; BLT_DST = up; BLT_CMD = BLT_COPY;
		beam();
		while (BLT_STATUS & 1) ;
		BLT_DST = dn; BLT_CMD = BLT_COPY;
	}
}
/* Speeds are 65536ths of two tiles a frame, and 8 bits more. There: 896 frames straight ahead, then 7 cos and 7 sin of 1/64 and of
 * 1/80 a frame of 50 Hz, a turn in 768 and in 384 frames; a held key adds one of these in 15 frames up to 14, and 256 frames after
 * all is still the old way goes on. Ours comes to every new speed softly. */
#define AHEAD1 ((int32_t)(65536 * 256.0 / 64 * 50 / 60.317))
#define ASIDE1 ((int32_t)(65536 * 256.0 / 80 * 50 / 60.317))
static int32_t va, vs, ka, ks; static int by_hand, rest6; static uint32_t turn6; static int straight;
static int32_t hand(int32_t k, int op, int32_t one)
{
	if (op) { k += op * (one / 18); if (k > one * 14) k = one * 14; if (k < -one * 14) k = -one * 14; }
	else if (rest6 > 50) { if (k > one / 6) k -= one / 6; else if (k < -(one / 6)) k += one / 6; else k = 0; }
	return k;
}
static void fly(void)
{
	int32_t wa, ws;
	if (key_op || key_qa) { if (!by_hand) { by_hand = 1; ka = va; ks = vs; } rest6 = 0; }
	if (by_hand) {
		ka = hand(ka, key_qa, AHEAD1); ks = hand(ks, key_op, ASIDE1); wa = ka; ws = ks;
		if (++rest6 > 50 + 309 && !ka && !ks) by_hand = 0;
	} else if (straight) { straight--; wa = (int32_t)UNIT6 * 3 * 256; ws = 0; }
	else {
		wa = (M(S(136 + (turn6 >> 6)), (int16_t)(AHEAD1 * 7 >> 8)) >> 14) * 256; ws = -(M(S(turn6 >> 5), (int16_t)(ASIDE1 * 7 >> 8)) >> 14) * 256;
		turn6 = (turn6 + 71) & 0xFFFF;       /* 923 frames; there 926 */
	}
	if (by_hand) { va = wa; vs = ws; }
	else { int32_t e = wa - va; va = e > 511 || e < -511 ? va + (e >> 5) : wa; e = ws - vs; vs = e > 511 || e < -511 ? vs + (e >> 5) : ws; }
	static uint32_t fa, fs; fa += (uint32_t)va; ahead += (uint32_t)((int32_t)fa >> 8); fa &= 255; fs += (uint32_t)vs; aside += (uint32_t)((int32_t)fs >> 8); fs &= 255;
}

static void say6(void) { for (uint32_t t = SYS_US; SYS_US - t < 3000000; ) if (keys()) break; }
void part6(void)
{
	uint32_t from = SYS_US;
	loader(6);
	page6[0] = whole(800 * 480); page6[1] = whole(800 * 480); ring6 = whole(2 * RSTRIDE * TH6); mirror6 = ring6 + RSTRIDE * TH6;
	between(); inks6(); base();
	if (res_open("line6") != (int32_t)LINE6_LEN || !res_read(words6, LINE6_LEN)) { say6(); return; }
	word_at = words6; word_end = words6 + LINE6_LEN; col_at = 0;
	for (int i = 0; i < 2; i++) { blt_wait(); BLT_COLOR = 0xFF000000; BLT_DST = i ? ring6 : mirror6; BLT_DSTRIDE = RSTRIDE; BLT_W = RSTRIDE / 2; BLT_H = TH6; BLT_CMD = BLT_FILL; }
	blt_wait();
	uint32_t t1 = SYS_US; int ok = boards();
	if (DIAG) printf("made: the words %lu, the boards %lu: reading %lu, unpacking %lu\n", (unsigned long)(t1 - from), (unsigned long)(SYS_US - t1), (unsigned long)t_read, (unsigned long)t_cpu);
	if (ok < 1) { if (!ok) say6(); return; }
	pal_on = 0; pal_step = 0; haze_t = 0; pal_new = 0;
	for (int i = 0; i < 29; i++) colours();
	pal_on = 1; pal_new = 0;
	va = (int32_t)UNIT6 * 3 * 256; vs = 0; ka = ks = 0; by_hand = rest6 = 0; turn6 = 0; straight = 1081; ahead = aside = 0;
	draw(page6[0]); blt_wait();
	while (SYS_US - from < 2500000) if (keys()) break;
	int t = 0, step = 0, b = 0, late = 0, bar_was = 0; uint32_t most = 0, busy = 0;
	while (VID_LINE & 0x8000) ;
	while (!(VID_LINE & 0x8000)) ;
	VID_WIN[0].ctrl = 0; VID_WIN[1].ctrl = 0; beam_has = 1; beam();
	while (VID_LINE & 0x8000) ;
	while (!(VID_LINE & 0x8000)) ;
	song_start(song6, 1);
	uint32_t at = SYS_US, last = at;
	for (;; t++) {
		while (last - at >= STEP6_US) { at += STEP6_US; if (++step == BARS6 * 16) step = 0; }
		if ((step >> 4) != bar_was) {
			if (late || DIAG) printf("bar %d: %lu us, the boards %lu, late %d, ahead %ld aside %ld\n", bar_was, (unsigned long)most, (unsigned long)busy, late, (long)(va * 10 / AHEAD1), (long)(vs * 10 / ASIDE1));
			bar_was = step >> 4; most = 0; late = 0;
		}
		/* what the last frame made is shown now */
		int a = t < 64 ? t * 4 : 255;
		win(3, 0, 0, 800, ROWS6, page6[b], 800, (uint16_t)(WIN_EN | WIN_CLUT8 | WIN_ALPHA(a)));
		win(4, 0, BANDY, 800, BANDH, band6, 800, (uint16_t)(WIN_EN | WIN_CLUT8 | WIN_ALPHA(a)));
		win(5, 0, FLOORY, 800, ROWS6, page6[b] + ROWS6 * 800, 800, (uint16_t)(WIN_EN | WIN_CLUT8 | WIN_ALPHA(a)));
		if (t >= 64) {
			uint32_t off = ((col_at - 800) & (RING - 1)) * 2;                                  /* the columns so far; the newest is at the right */
			int y = 300 - TH6 / 2 + 1 + (int)((M(S((uint32_t)t * FLOAT6 >> 6), SWING6) + 8192) >> 14), lo = BANDY + BANDH - y - TH6, hi = y - BANDY;
			win(0, 0, y, 800, TH6, ring6 + off, RSTRIDE, (uint16_t)(WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255)));
			win(1, 0, FLOORY + lo + 4, 800, TH6, mirror6 + off, RSTRIDE, (uint16_t)(WIN_EN | WIN_ARGB4444 | WIN_ALPHA(150 - lo)));
			win(2, 0, BANDY - hi - TH6 - 4, 800, TH6, mirror6 + off, RSTRIDE, (uint16_t)(WIN_EN | WIN_ARGB4444 | WIN_ALPHA(150 - hi)));
		}
		if (pal_new) { pal_on ^= 1; pal_new = 0; beam_has = 1; }
		beam();
		fly(); b ^= 1;
		draw(page6[b]);
		uint32_t mid = SYS_US;
		if (t >= 40) for (int i = 0; i < SPEED6; i++) { column(); beam(); }
		if (!pal_new) colours();
		blt_wait();
		{ uint32_t now = SYS_US; if (now - last > most) { most = now - last; busy = mid - last; } }
		while (VID_LINE & 0x8000) beam();
		while (!(VID_LINE & 0x8000)) beam();
		uint32_t now = SYS_US;
		if (now - last > 25000) { lost++; late++; }
		last = now;
		if (keys()) break;
	}
	blt_wait();
}
