/* Shick, part 1 (Shock Megademo: Kaz, Ziutek, Mat of E.S.I., 1992). A line of text complains that nothing happens; then the
 * logo comes and swings, then the music with the water and the line's reflection; then both lines jump, and the
 * reflection answers. All goes by the line's position: 3 pixels a frame, a cell of the original is 29 pixels.
 *
 * Nothing of the logo or of the lines is drawn while they move: they are windows on ready pictures. Only one layer is seen
 * under a translucent one, so the logo, the line and the water never cover each other. The water is drawn each frame,
 * line by line. The pictures (64 of the waves in the letters) are made in the time the first line leaves. */
#include <stdio.h>
#include "mega.h"
#include "part1.h"

#define V 3
#define SEA 452                              /* the water's first line */
#define SEA_H (600 - SEA)
#define TEXT_Y (SEA - GH)
#define SKY_W 848
#define WY 92                                /* the lines of the waves, the columns of the big letters */
#define WH 48
#define WX 496
#define WW 572
#define PHASES 64
#define SEAS 8
#define TAIL 816                             /* the beginning again after the end of a line that goes round */
#define INTRO_W (800 + AT_MUSIC + TAIL)
#define LOOP_W (LOOP_PX + TAIL)
#define LOW_W (800 + TAIL)
#define ROW (PAN_W * 2)

static uint32_t sky, intro, loop, low, low0, logo, wave, refl, sea[SEAS], water[2], glint;
static uint16_t ink[2][GH][16];
static uint16_t dusk[LOGO_H][4], ice[LOGO_H][4], deep[LOGO_H][4], band[104][4][4];
static uint16_t plain[64];                   /* the logo's levels that need no fill */
static uint8_t map[WH][WW], line[PAN_W];
static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

/* ---------------------------------------------------------------- colours */
static uint32_t mix(uint32_t a, uint32_t b, int f)       /* f 0..256 */
{
	uint32_t r = 0;
	for (int s = 16; s >= 0; s -= 8) r |= (uint32_t)(((int)(a >> s & 255) * (256 - f) + (int)(b >> s & 255) * f) >> 8) << s;
	return r;
}
static uint32_t ramp(const uint32_t *c, int n, int i, int of)        /* i of 0..of on the way through n colours */
{
	if (i < 0) i = 0;
	if (i >= of) return c[n - 1];
	int p = i * (n - 1) * 256 / of;
	return mix(c[p >> 8], c[(p >> 8) + 1], p & 255);
}
static uint16_t to4(uint32_t c, int a, int d)            /* ARGB4444, d the dither 0..15 */
{
	int r = (int)(c >> 16 & 255) * 15 + d * 16 + 8, g = (int)(c >> 8 & 255) * 15 + d * 16 + 8, b = (int)(c & 255) * 15 + d * 16 + 8;
	return (uint16_t)(a << 12 | (r >> 8) << 8 | (g >> 8) << 4 | b >> 8);
}
static uint16_t mix4(uint16_t a, uint16_t b, int f)      /* f 0..15, opaque */
{
	int g = 15 - f;
	int r = (a >> 8 & 15) * g + (b >> 8 & 15) * f + 7, q = (a >> 4 & 15) * g + (b >> 4 & 15) * f + 7, u = (a & 15) * g + (b & 15) * f + 7;
	return (uint16_t)(0xF000 | (r * 273 >> 12) << 8 | (q * 273 >> 12) << 4 | u * 273 >> 12);    /* / 15 */
}
#define NAVY 0xF206
static uint16_t shade(int l, uint16_t fill)              /* a level of the logo (tools/mkart1.py) */
{
	int f = l & 15;
	switch (l >> 4) {
	case 0: return l ? (uint16_t)(f << 12 | 0xFFF) : 0;
	case 1: return mix4(0xFFFF, NAVY, f);
	case 2: return f == 15 ? fill : mix4(NAVY, fill, f);
	default: return (uint16_t)(f << 12 | 0x102);
	}
}
static void colours(void)
{
	static const uint32_t gold[3] = { 0xFFFBD0, 0xFFD21A, 0xFF8A00 }, aqua[3] = { 0x1A8AE8, 0x35E0FF, 0xD8FFFF };
	static const uint32_t set[5] = { 0xFFF9B0, 0xFFE05A, 0xFF9A2E, 0xFF5A5A, 0xFF2E88 }, cold[3] = { 0xFFFFFF, 0x9FF0FF, 0x3FB4FF }, blue[2] = { 0x2A62F0, 0x1A2AA8 };
	for (int y = 0; y < GH; y++)
		for (int l = 1; l < 16; l++)
			for (int k = 0; k < 2; k++) {
				uint32_t dark = k ? 0x02203A : 0x140400, c = k ? ramp(aqua, 3, y - 6, 34) : ramp(gold, 3, y - 6, 32);
				ink[k][y][l] = l < 8 ? to4(dark, l * 15 / 7, 0) : to4(mix(dark, c, (l - 8) * 256 / 7), 15, 7);
			}
	for (int y = 0; y < LOGO_H; y++)
		for (int x = 0; x < 4; x++) {
			int d = bayer[y & 3][x];
			deep[y][x] = to4(ramp(blue, 2, y - 134, 34), 15, d);     /* below the waves */
			dusk[y][x] = to4(ramp(set, 5, y - 24, 120), 15, d);
			ice[y][x] = to4(y < 100 ? ramp(cold, 3, y - 8, 28) : ramp(cold, 3, y - 146, 50), 15, d);
		}
	for (int l = 0; l < 64; l++) plain[l] = shade(l, 0);
	for (int i = 0; i < 104; i++) {          /* a quarter of a pixel each: the white edge, cyan, the deep */
		int q = i - 4;
		uint32_t c = q < 0 ? mix(0xFF7A48, 0xFFFFFF, i * 64) : q < 36 ? 0xFFFFFF : q < 40 ? mix(0xFFFFFF, 0x35E0FF, (q - 36) * 64) :
			q < 76 ? 0x35E0FF : q < 80 ? mix(0x35E0FF, 0x2A62F0, (q - 76) * 64) : 0x2A62F0;
		for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) band[i][y][x] = to4(c, 15, bayer[y][x]);
	}
}

/* ---------------------------------------------------------------- the pictures, piece by piece: each step 1-2 ms */
static void unpack(int y)
{
	const uint8_t *s = p1_logo + p1_row[y];
	for (int x = 0; x < PAN_W; s += 2) for (int n = s[0]; n; n--) line[x++] = s[1];
}
static uint16_t still(int x, int y, int l)   /* a pixel of the logo that does not change */
{
	if ((l >> 4) != 2) return plain[l];
	if (x >= WX && x < WX + WW) return shade(l, y >= 170 ? ice[y][x & 3] : y >= WY + WH ? deep[y][x & 3] : dusk[y][x & 3]);
	int cold = x < 700 ? (y < 40 && x < 214) || (y >= 140 && x > 200) : (y < 40 && x < 1346) || (y >= 140 && x > 1410);
	return shade(l, cold ? ice[y][x & 3] : dusk[y][x & 3]);
}
static void letter(uint32_t strip, uint32_t stride, int x, int g, int k)
{
	const uint8_t *s = p1_glyph + p1_gofs[g];
	int w = p1_gw[g];
	vram_at(strip);
	for (int y = 0; y < GH; y++) {
		volatile uint16_t *d = (volatile uint16_t *)VRAM(strip + (uint32_t)y * stride + (uint32_t)x * 2);
		const uint16_t *c = ink[k][y];
		for (int i = 0; i < w; i += 2, s++, d += 2) {
			if (!*s) continue;
			int a = *s >> 4, b = *s & 15;            /* an outline does not go over the letter before */
			if (a && (a > 7 || !d[0])) d[0] = c[a];
			if (b && (b > 7 || !d[1])) d[1] = c[b];
		}
	}
}
static int stage, count;
static void next(void) { stage++; count = 0; }
static int job(void)                         /* 0: all is ready */
{
	switch (stage) {
	case 0: case 1: {                        /* the lines that go round, and the lower one's first screen */
		const letter_t *t = (stage ? p1_low : p1_loop) + count / 3;
		if (t->x == 0xFFFF) { next(); return 1; }
		int k = count++ % 3;
		if (k && t->x >= TAIL - 60) return 1;    /* the beginning is there again after the end */
		if (k < 2) letter(stage ? low : loop, LOOP_W * 2, t->x + 4 + (k ? LOOP_PX : 0), t->g, stage);
		else if (stage) letter(low0, LOW_W * 2, t->x + 4 + 800, t->g, 1);
		return 1; }
	case 2: {                                /* the logo, read, then by 100 pixels; its reflection, paler, from every other one */
		static const uint8_t p60[16] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 6, 6, 7, 7, 8, 9 }, p80[16] = { 0, 0, 1, 2, 3, 4, 4, 5, 6, 7, 8, 8, 9, 10, 11, 12 };
		int y = count / 17, x0 = (count % 17 - 1) * (PAN_W / 16);
		if (y == LOGO_H) { next(); return 1; }
		if (x0 < 0) {
			unpack(y);
			if (y >= WY && y < WY + WH) for (int x = 0; x < WW; x++) map[y - WY][x] = line[WX + x];
			count++;
			return 1;
		}
		uint32_t at = logo + (uint32_t)y * ROW, to = refl + (uint32_t)(y >> 1) * ROW;
		volatile uint16_t *d = (volatile uint16_t *)VRAM(at + (uint32_t)x0 * 2);
		vram_at(at);
		for (int x = x0; x < x0 + PAN_W / 16; x++) *d++ = still(x, y, line[x]);
		if (!(y & 1)) {
			vram_at(to); d = (volatile uint16_t *)VRAM(to + (uint32_t)x0 * 2);
			for (int x = x0; x < x0 + PAN_W / 16; x++) {
				uint16_t c = line[x] >= 48 ? 0 : still(x, y, line[x]);
				*d++ = (uint16_t)(p60[c >> 12] << 12 | p60[c >> 8 & 15] << 8 | p80[c >> 4 & 15] << 4 | (c & 15));
			}
		}
		count++;
		return 1; }
	case 3: {                                /* the waves' lines of each phase: what stands still first */
		if (count == PHASES) { next(); return 1; }
		blt_wait();
		BLT_SRC = logo + WY * ROW; BLT_DST = wave + (uint32_t)count++ * WH * ROW; BLT_SSTRIDE = BLT_DSTRIDE = ROW; BLT_W = PAN_W; BLT_H = WH; BLT_CMD = BLT_COPY;
		return 1; }
	case 4: {
		static int16_t top[WW];
		int n = count >> 1, p = n / WH, r = n % WH, y = WY + r, x0 = count & 1 ? WW / 2 : 0;
		if (p == PHASES) {
#ifdef STAT
			printf("all made\n");
#endif
			next(); return 0;
		}
		blt_wait();
		if (!r && !x0) for (int x = 0, u = p * (65536 / PHASES); x < WW; x++, u += 683) top[x] = (int16_t)(4 * 104 - 4 + ((sin1k[u >> 6 & 1023] >> 4) * 10 >> 8));
		uint32_t at = wave + (uint32_t)n * ROW + (uint32_t)(WX + x0) * 2;
		volatile uint16_t *d = (volatile uint16_t *)VRAM(at);
		vram_at(at);
		for (int x = x0; x < x0 + WW / 2; x++, d++) {
			int l = map[r][x];
			if ((l >> 4) != 2) continue;
			int i = y * 4 - top[x];
			uint16_t c = i < 0 ? dusk[y][x & 3] : band[i > 103 ? 103 : i][y & 3][x & 3];
			*d = l == 47 ? c : shade(l, c);
		}
		count++;
		return 1; }
	}
	return 0;
}

/* ---------------------------------------------------------------- the sky: its stars twinkle in place */
#define STARS 230
static struct { uint32_t at; uint16_t under[3]; uint8_t big, turn; } star[STARS];
static uint32_t seed = 1992;
static int rnd(int n) { seed = seed * 1664525u + 1013904223u; return (int)((seed >> 16) * (uint32_t)n >> 16); }
static uint16_t lit(uint16_t c, int f)       /* RGB565 towards white, f 0..16 */
{
	int r = c >> 11, g = c >> 5 & 63, b = c & 31;
	return (uint16_t)((r + ((31 - r) * f >> 4)) << 11 | (g + ((63 - g) * f >> 4)) << 5 | (b + ((31 - b) * f >> 4)));
}
static void twinkle(int i)
{
	int f = 11 + (int)(SIN(star[i].turn * 4) * 5 >> 14);
	uint32_t a = star[i].at;
	star[i].turn = (uint8_t)(star[i].turn + 23 + (i & 15));
	vram_at(a);
	volatile uint16_t *d = (volatile uint16_t *)VRAM(a);
	d[0] = lit(star[i].under[0], star[i].big ? f : f >> 1);
	if (!star[i].big) return;
	d[-1] = d[1] = lit(star[i].under[0], f * 3 >> 3);
	d[-SKY_W] = lit(star[i].under[1], f * 3 >> 3); d[SKY_W] = lit(star[i].under[2], f * 3 >> 3);
}
static void gradient(uint32_t at, int w, int y0, int y1, uint32_t a, uint32_t b)
{
	blt_wait();
	BLT_DST = at + (uint32_t)(y0 * w * 2); BLT_DSTRIDE = (uint16_t)(w * 2); BLT_W = (uint16_t)w; BLT_H = (uint16_t)(y1 - y0);
	BLT_COLOR = 0xFF000000 | a; BLT_COLOR2 = 0xFF000000 | b; BLT_CMD = BLT_GRADV;
	blt_wait();
}
static void clear(uint32_t at, int w)        /* a line of text: nothing */
{
	blt_wait();
	BLT_DST = at; BLT_DSTRIDE = 2048; BLT_W = 1024; BLT_H = (uint16_t)((uint32_t)w * GH / 1024 + 1); BLT_COLOR = 0xFF000000; BLT_CMD = BLT_FILL;
	blt_wait();
}
static void prepare(void)
{
	colours();
	loop = whole((uint32_t)LOOP_W * 2 * GH + 4096); sky = whole((uint32_t)SKY_W * 2 * 600);
	low = whole((uint32_t)LOOP_W * 2 * GH + 4096); low0 = whole((uint32_t)LOW_W * 2 * GH + 4096);
	logo = whole((uint32_t)ROW * LOGO_H); intro = whole((uint32_t)INTRO_W * 2 * GH + 4096);
	refl = whole((uint32_t)ROW * LOGO_H / 2); wave = mv_vram_alloc((uint32_t)ROW * WH * PHASES + 4096);
	wave = (wave + 4095) & ~4095u;
	for (int i = 0; i < 2; i++) water[i] = mv_vram_alloc(1600 * SEA_H);
	for (int i = 0; i < SEAS; i++) sea[i] = whole(1600 * SEA_H);
	glint = whole(8 * 2048);
	clear(loop, LOOP_W); clear(low, LOOP_W); clear(low0, LOW_W); clear(intro, INTRO_W);
	gradient(sky, SKY_W, 0, 200, 0x070318, 0x1A0B45); gradient(sky, SKY_W, 200, 420, 0x1A0B45, 0x43157A); gradient(sky, SKY_W, 420, 600, 0x43157A, 0x0A0626);
	for (int i = 0; i < STARS; i++) {
		uint32_t a = sky + (uint32_t)((3 + rnd(420)) * SKY_W * 2 + (2 + rnd(SKY_W - 4)) * 2);
		vram_at(a);
		volatile uint16_t *d = (volatile uint16_t *)VRAM(a);
		star[i].at = a; star[i].under[0] = d[0]; star[i].under[1] = d[-SKY_W]; star[i].under[2] = d[SKY_W];
		star[i].big = i % 3 == 0; star[i].turn = (uint8_t)rnd(256);
	}
	for (int i = 0; i < STARS; i++) twinkle(i);
	for (int k = 0; k < SEAS; k++) {         /* the water: deeper is darker; flashes on the waves */
		static struct { int16_t x, y, w, p; } f[90];
		gradient(sea[k], 800, 0, 50, 0x26389A, 0x152070); gradient(sea[k], 800, 50, SEA_H, 0x152070, 0x060A2C);
		if (!k) for (int i = 0; i < 90; i++) { int y = rnd(SEA_H - 6); f[i].y = (int16_t)(4 + y); f[i].w = (int16_t)(6 + y / 6 + rnd(16)); f[i].x = (int16_t)rnd(800 - f[i].w); f[i].p = (int16_t)rnd(1024); }
		for (int i = 0; i < 90; i++) {
			int a = (int)((SIN(f[i].p + k * 128) + 16384) >> 8) - 40, in = (int)(SIN(f[i].p + k * 128) * 3 >> 14);
			if (a <= 0) continue;
			blt_wait();
			BLT_DST = sea[k] + (uint32_t)(f[i].y * 1600 + (f[i].x + 3 + in) * 2); BLT_DSTRIDE = 1600; BLT_W = (uint16_t)(f[i].w - 6 + (f[i].w < 9 ? 3 : 0)); BLT_H = 1;
			BLT_COLOR = (uint32_t)a << 24 | 0x7AC8FF; BLT_CMD = BLT_FILL;
		}
		gradient(sea[k], 800, 0, 1, 0xBFF4FF, 0xBFF4FF); gradient(sea[k], 800, 1, 2, 0x6AB8F0, 0x6AB8F0);
	}
	vram_at(glint);
	volatile uint16_t *d = (volatile uint16_t *)VRAM(glint);
	for (int i = 0; i < 8 * 512; i++) { *d++ = (uint16_t)((p1_glint[i] & 0xF0) << 8 | 0xFFF); *d++ = (uint16_t)(p1_glint[i] << 12 | 0xFFF); }
#ifndef FROM
	for (const letter_t *t = p1_intro; t->x != 0xFFFF; t++) letter(intro, INTRO_W * 2, t->x + 4 + 800, t->g, 0);
#endif
}

/* ---------------------------------------------------------------- the water, line by line into the buffer not on the screen */
static void row(uint32_t from, uint32_t to)
{
	while (BLT_STATUS & 1) ;
	BLT_SRC = from; BLT_DST = to; BLT_CMD = BLT_BLEND;
}
static void draw_water(uint32_t to, int t, int pan, int ly, uint32_t text, uint32_t stride, int ty)
{
	blt_wait();
	BLT_SRC = sea[t / 7 % SEAS]; BLT_DST = to; BLT_SSTRIDE = BLT_DSTRIDE = 1600; BLT_W = 800; BLT_H = SEA_H; BLT_CMD = BLT_COPY;
	blt_wait();
	BLT_H = 1;
	for (int r = 2; r < SEA_H; r++) {        /* the logo: its lines two by two, upside down */
		int y = SEA - 2 * r - ly;
		if (y >= LOGO_H) continue;
		if (y < 0) break;
		int dx = (int)(SIN(r * 53 - t * 15) * (2 + (r >> 5)) >> 14);
		row(refl + (uint32_t)(y >> 1) * ROW + (uint32_t)((pan + dx) * 2), to + (uint32_t)r * 1600);
	}
	for (int r = 0; r < 36; r++) {           /* the line: 48 lines become 36 */
		int at = ty + r;
		if (at < 2 || at >= SEA_H) continue;
		int dx = (int)(SIN(at * 53 - t * 15) * (2 + (at >> 5)) >> 14);
		row(text + (uint32_t)(GH - 1 - r * 4 / 3) * stride + (uint32_t)(dx * 2), to + (uint32_t)at * 1600);
	}
}

void part1(void)
{
	static const int16_t spot[8][2] = { { 520, 60 }, { 742, 44 }, { 640, 26 }, { 1040, 40 }, { 100, 46 }, { 338, 40 }, { 1236, 62 }, { 1560, 40 } };
	prepare();
#ifdef FROM                                  /* (the timing on the core's model: from here, the pictures not made) */
	stage = MADE;
	int sx = FROM,
#else
	int sx = 0,
#endif
	    round = 0, t = 0, logo_t = -1, sea_t = -1, fly_t = -1, b = 0;
	uint32_t f = SYS_US;
	for (;; t++) {
		/* where all is */
		uint32_t text, low_text = 0; int stride, low_stride = LOW_W * 2;
		if (!round && sx >= 800 + AT_MUSIC) { round = 1; sx -= 800 + AT_MUSIC; }
		if (round && sx >= LOOP_PX) { sx -= LOOP_PX; round = 2; }
		if (!round) {
			text = intro; stride = INTRO_W * 2;
			if (logo_t < 0 && sx >= AT_LOGO) logo_t = 0;
			if (sea_t < 0 && sx >= AT_MUSIC) {
				sea_t = 0; song_start(song1);
#ifdef STAT
				printf("song at frame %lu\n", (unsigned long)SYS_FRAME);
#endif
			}
			low_text = low0 + (uint32_t)((sx >= AT_MUSIC ? sx - AT_MUSIC : 0) * 2);
		} else {
			text = loop; stride = LOOP_W * 2; low_text = low + (uint32_t)(sx * 2); low_stride = LOOP_W * 2;
			if (fly_t < 0 && sx >= AT_FLY - 800) fly_t = 0;
		}
		int jump = 0;                            /* both lines hit the water every 0.64 s */
		if (fly_t >= 0) { jump = (int)(SIN(fly_t * 53 / 4 & 511)); fly_t++; }
		int pan = 400, ly = -LOGO_H;
		if (logo_t >= 0) {                       /* 2.56 s across, 2.05 s up and down */
			int in = logo_t < 64 ? 64 - logo_t : 0;
			pan = 400 + (int)(SIN(logo_t * 849 / 128) * 384 >> 14);
			ly = 62 + (int)(SIN(logo_t * 1061 / 128 + 512) * 54 >> 14) - in * in / 13;
			logo_t++;
		}
		int sea_y = 600;
		if (sea_t >= 0) { int in = sea_t < 60 ? 60 - sea_t : 0; sea_y = SEA + SEA_H * in * in / 3600; sea_t++; }
#ifdef STAT
		static uint32_t sum, top, late[3], n; uint32_t u0 = SYS_US;
#endif
		if (sea_t >= 0) draw_water(water[b], t, pan, ly, low_text, (uint32_t)low_stride, 4 + (jump * 45 >> 14));
		for (int i = 0; i < 6; i++) twinkle((t * 6 + i) % STARS);
#ifdef STAT
		blt_wait(); u0 = SYS_US - u0; if (sea_t >= 0) { sum += u0; n++; if (u0 > top) top = u0; }
#endif
		while (VID_LINE & 0x8000) ;
		while ((VID_LINE & 0x3FF) < 400) {
#ifdef STAT
			static uint32_t most[8]; int st = stage; uint32_t j0 = SYS_US;
			if (!job()) break;
			if ((j0 = SYS_US - j0) > most[st]) { most[st] = j0; printf("step %d: %lu us\n", st, (unsigned long)j0); }
#else
			if (!job()) break;
#endif
		}   /* a step may take 200 lines */
		blt_wait();
		/* the blanking: the registers of the next frame */
		while (VID_LINE & 0x8000) ;              /* (the work ended before the blanking did) */
		while (!(VID_LINE & 0x8000)) ;
		uint32_t now = SYS_US;
		if (t && now - f > 17500) lost++;        /* a frame is 16579 us */
#ifdef STAT
		if (t && now - f > 17500) late[sea_t >= 0 ? 2 : stage < 5]++;
		if (t % STAT == STAT - 1) printf("stat: %d (stage %d): water %lu us, at most %lu; late: idle %lu, making %lu, water %lu\n", t, stage, (unsigned long)(n ? sum / n : 0), (unsigned long)top, (unsigned long)late[0], (unsigned long)late[1], (unsigned long)late[2]);
#endif
		f = now;
		int a = t < 40 ? t * 255 / 40 : 255;
		win(7, 0, 0, 800, 600, sky + (uint32_t)((24 + (pan - 400) / 16) * 2), SKY_W * 2, (uint16_t)(WIN_EN | WIN_RGB565 | WIN_ALPHA(a)));
		win(3, 0, TEXT_Y - (jump * 76 >> 14), 800, GH, text + (uint32_t)sx * 2, stride, t < 40 ? 0 : WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255));
		if (logo_t >= 0) {
			uint16_t on = WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255); uint32_t x = (uint32_t)pan * 2;
			win(0, 0, ly, 800, WY, logo + x, ROW, on);
			win(1, 0, ly + WY, 800, WH, wave + (uint32_t)(t & (PHASES - 1)) * WH * ROW + x, ROW, on);
			win(2, 0, ly + WY + WH, 800, LOGO_H - WY - WH, logo + (WY + WH) * ROW + x, ROW, on);
			for (int i = 0; i < 4; i++) {        /* a glint lives 40 frames, then waits */
				int q = (logo_t + i * 37) % 148, n = ((logo_t + i * 37) / 148 * 3 + i * 5) & 7, s = q < 20 ? q * 8 / 20 : (39 - q) * 8 / 20;
				VID_SPR[i].x = (int16_t)(spot[n][0] - pan - 16); VID_SPR[i].y = (int16_t)(ly + spot[n][1] - 16);
				VID_SPR[i].base = glint + (uint32_t)(s < 0 ? 0 : s) * 2048; VID_SPR[i].ctrl = q < 40;
			}
		}
		if (sea_t >= 0) { win(4, 0, sea_y, 800, 600 - sea_y ? 600 - sea_y : 1, water[b], 1600, sea_y < 600 ? WIN_EN | WIN_RGB565 | WIN_ALPHA(255) : 0); b ^= 1; }
		if (t >= 40) sx += V;
		if (keys()) return;
	}
}
