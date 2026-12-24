/* Shick, part 3 (Shock Megademo: "WE ARE THE CHAMPIONS OF THE WORLD"): the letters E S I lean from side to side, a line of dots
 * runs under them and takes its colours from the height. There the line has one shape, a band that turns; here (the user's
 * wish) the shape changes with the music: the band, a ring behind the logo, a band that rocks, letters that hop, and in the
 * quiet bars the balls fly together into a globe. Stars fly, the sky drifts, the floor mirrors, the balls glow with the drums.
 *
 * The leaning logo is ready pictures: the period is 77 frames, the lean is a sine, so 39 of them are enough and each is exact
 * (tools/mkart3.py: the logo four times, a quarter of a pixel apart; a picture is made of its lines by the blitter).
 * Each frame, in the buffer that is not on the screen: the ground comes back where the stars and the balls of two frames ago
 * were; then the stars; the reflections; the balls, small to big, for small is far. The blitter does it while the processor
 * counts the balls of the next frame: pump() gives it the next of the queue whenever it is free.
 * A column of dots is a straight line in every shape (col_t), so to go from one shape to another is to mix two columns;
 * the shapes are tables, places are 1/32 of a pixel. */
#include <stdio.h>
#include "mega.h"
#include "part1.h"
#include "part3.h"

#define TURN 77                              /* frames: 1.28 s, as there */
#define LEANS 39
#define LEFT 132                             /* the lean's room on both sides */
#define FW 760                               /* a picture of the logo */
#define FRAME ((uint32_t)FW * 2 * LH)
#define LOGO_Y 7
#define HUES 64
#define GLOWS 32                             /* the colours of a glowing ball, LEVELS strengths */
#define LEVELS 5
#define SETS (HUES + LEVELS * GLOWS)
#define SMALL 9                              /* the smallest ball */
#define CELL 28                              /* between the dots, across */
#define RUN 9                                /* pixels a frame, a whole number, or it judders; there it is 8.77 (3.125 letters of 6 columns a second) */
#define BALL ((uint32_t)BOX * BOX * 2)
#define PALE ((uint32_t)FLAT * BOX * 2)
#define LINE_PX ((uint32_t)(CHARS * 6 + 30) * CELL)     /* 5 letters of nothing first: it comes in from the right */
#define MOST 330
#define STARS 130
#define GLOBES 110
#define STEP_US 120000u
enum { WAVE, RING, TWIST, LIGHTS, GLOBE };
#ifdef FROM                                  /* (the core's model is slow: one lean, 8 colours; from the bar FROM) */
#define SPARSE 8
#define LEANED 1
#else
#define SPARSE 1
#define LEANED LEANS
#endif
#define S(a) (sin1k[(a) & 1023])
static inline int32_t M(int16_t a, int16_t b)     /* one muls.w: from wider numbers the compiler makes a call of a 32-bit one */
{
	int32_t r = a;
	__asm__("muls.w %1,%0" : "+d"(r) : "dmi"(b) : "cc");
	return r;
}

static inline int16_t up2(int32_t v) { return (int16_t)((v << 2) >> 16); }     /* >> 14 */
static uint32_t ground, page[2], lean, ball, pale, glint, glow;
uint32_t row_at[600];                        /* (dots.S) */
static uint8_t hue_at[600], flat[SIZES];
static uint16_t phase[TURN];
typedef struct blit { uint32_t src, dst; struct blit *next; uint32_t size; } blit_t;     /* a ball or a reflection: drawn, two frames later wiped */
static blit_t balls[4][MOST], pales[4][MOST]; static blit_t wipes[4][MOST * 2]; static int ball_n[4], pale_n[4], wipe_n[4], set_of[2] = { 0, 1 }, coming = 2, spare = 3;
/* What dots.S works with: the offsets are in it */
struct work {
	int16_t x, y, dy, s, ds; uint16_t bits;      /* 0: a column: the top dot, the steps, which dots there are */
	const int16_t (*loose)[2];                   /* 12: seven shifts */
	uint32_t page; blit_t *ball, *pale;          /* 16: where the lists grow */
	const uint32_t (*tint)[2];                   /* 28: by the height: the ball's pictures, the reflection's */
	const blit_t *q, *end; uint32_t delta;       /* 32: what the blitter gets: wiped, up to the end; or drawn, along next; from the page to the ground */
	int16_t draw;                                /* 44 */
} work;
struct size { int16_t half, xmax, ymax, foot; uint32_t ball, pale; blit_t *head; uint32_t nn, nf; int16_t fmax, n; } sizes[SIZES];     /* 32 bytes */
void dots(void);                             /* dots.S: the column in work; the queue goes on whenever the blitter is free */
void pump_more(void); void put_slow(int x, int y, int s); void pale_slow(int x, int fy, int cy, struct size *z);
static inline void go(const blit_t *q)
{
	__asm__ volatile("movem.l (%0),%%d0-%%d3\n\tmove.l #0x00380640,%%d2\n\tmovem.l %%d0-%%d3,0xE20004\n\tmove.w #4,0xE20000" : : "a"(q) : "d0", "d1", "d2", "d3", "memory");
}
_Static_assert(BOX * 2 == 0x38, "the stride in go()");
static inline void go_back(const blit_t *q, uint32_t delta)      /* the ground over it */
{
	__asm__ volatile("movem.l (%0),%%d0-%%d3\n\tmove.l %%d1,%%d0\n\tadd.l %1,%%d0\n\tmove.l #0x06400640,%%d2\n\tmovem.l %%d0-%%d3,0xE20004\n\tmove.w #2,0xE20000"
		: : "a"(q), "g"(delta) : "d0", "d1", "d2", "d3", "memory");
}
static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
static uint32_t seed = 1992;
static int32_t sine(uint32_t a)             /* 65536 a turn */
{
	int32_t p = S(a >> 6), q = S((a >> 6) + 1);
	return p + ((q - p) * (int32_t)(a & 63) >> 6);
}
static int rnd(int n) { seed = seed * 1664525u + 1013904223u; return (int)((seed >> 16) * (uint32_t)n >> 16); }

/* ---------------------------------------------------------------- made once */
static uint32_t metal(int y)                 /* y 0..LTALL */
{
	static const uint32_t c[6] = { 0xF4FBFF, 0x7FB4E8, 0x1C3F86, 0xE8F4FF, 0x5A8AC8, 0x5A8AC8 };
	int p = y < 0 ? 0 : y * 1024 / LTALL;
	return p >= 1024 ? c[4] : mix(c[p >> 8], c[(p >> 8) + 1], p & 255);
}
static void make_logo(void)
{
	uint32_t from = whole((uint32_t)LW * 2 * LH * 4);
	blt_wait();
	BLT_COLOR = 0xFF000000; BLT_DST = from; BLT_DSTRIDE = LW * 2; BLT_W = LW; BLT_H = LH * 4; BLT_CMD = BLT_FILL; blt_wait();
	static uint16_t c[4][64];
	for (int y = 0; y < LH; y++) {
		uint32_t m = metal(y - LTOP);
		for (int l = y ? 48 : 1; l < 64; l++) {  /* the glow and the edges are the same on each line */
			int f = (l & 15) * 17;
			uint32_t v = l < 16 ? 0x3F7AF0 : l < 32 ? mix(0x24488F, 0x0A1430, f) : l < 48 ? mix(0x0A1430, 0xFFFFFF, f) : mix(0xFFFFFF, m, f);
			for (int d = 0; d < 4; d++) c[d][l] = argb4(v, 0);
			if (l >= 48) for (int d = 0; d < 4; d++) {       /* the metal's shades are dithered */
				int e = bayer[y & 3][d], q = 0;
				for (int s = 16; s >= 0; s -= 8) { int n = ((int)(v >> s & 255) * 15 + e * 16 + 8) >> 8; q = q << 4 | (n > 15 ? 15 : n); }
				c[d][l] = (uint16_t)q;
			}
			int a = l < 16 ? l : l < 32 ? 9 + ((l & 15) * 6 + 7) / 15 : 15;
			for (int d = 0; d < 4; d++) c[d][l] |= (uint16_t)(a << 12);
		}
		for (int k = 0; k < 4; k++) {
			const uint8_t *s = p3_logo + p3_row[k][y];
			uint32_t at = from + (uint32_t)(k * LH + y) * (LW * 2);
			vram_at(at);
			volatile uint16_t *d = (volatile uint16_t *)VRAM(at);
			for (int x = 0; x < LW; s += 2) {
				int n = s[0], l = s[1];
				x += n;
				if (!l) { d += n; continue; }        /* (the blitter has cleared it) */
				for (; n && ((uint32_t)d & 6); n--, d++) *d = c[(uint32_t)d >> 1 & 3][l];
				uint32_t p = (uint32_t)c[0][l] << 16 | c[1][l], q = (uint32_t)c[2][l] << 16 | c[3][l];
				for (; n > 3; n -= 4, d += 4) { *(volatile uint32_t *)d = p; *(volatile uint32_t *)(d + 2) = q; }
				for (; n; n--, d++) *d = c[(uint32_t)d >> 1 & 3][l];
			}
		}
	}
	blt_wait();
	BLT_COLOR = 0xFF000000; BLT_DSTRIDE = FW * 2; BLT_W = FW; BLT_H = LH;
	for (int i = 0; i < LEANED; i++) { BLT_DST = lean + FRAME * (uint32_t)i; BLT_CMD = BLT_FILL; blt_wait(); }
	BLT_SSTRIDE = LW * 2; BLT_W = LW; BLT_H = 1;
	for (int i = 0; i < LEANED; i++) {
		int f = i < 20 ? i : i + 19, s = (int)SIN(((uint32_t)(4 * f + 1) * 1024 / TURN + 2) >> 2);     /* sin(f + 1/4): 0..19 rise, 39..57 fall */
		uint32_t to = lean + FRAME * (uint32_t)i;
		for (int y = 0; y < LH; y++, to += FW * 2) {
			int q = (464 - (y - LTOP) * 412 / LTALL) * s >> 14;          /* quarters: 116 pixels at the top, 13 at the foot */
			q += LEFT * 4;
			while (BLT_STATUS & 1) ;
			BLT_SRC = from + (uint32_t)((q & 3) * LH + y) * (LW * 2); BLT_DST = to + (uint32_t)(q >> 2) * 2; BLT_CMD = BLT_COPY;
		}
	}
	blt_wait();
}
static uint32_t picture(int f)               /* f 0..76: the sine is the same on its way back */
{
	int i = f < 20 ? f : f < 39 ? 38 - f : f < 58 ? f - 19 : 115 - f - 19;
	return lean + FRAME * (uint32_t)(i % LEANED);
}
static void sprite(uint32_t at, const uint8_t *q, int n, int h, const uint16_t *m)
{
	vram_at(at);
	volatile uint16_t *d = (volatile uint16_t *)VRAM(at);
	for (; h; h--, d += BOX - n, q += (BOX - n) * 2)
		for (int i = n; i; i--) {
			uint16_t v = *(const uint16_t *)q; q += 2;       /* the alpha, the material */
			if (v < 256) { *d++ = 0; continue; }
			*d++ = (uint16_t)((v & 0xFF00) << 4) | *(const uint16_t *)((const char *)m + (uint8_t)(v << 1));
		}
}
static int ball_set, ball_size;              /* what is made next */
static void make_ball(void)                  /* one size of one colour: ~0.5 ms */
{
	static const uint32_t c[8] = { 0xFFFFFF, 0xFFE21A, 0x3AFFA0, 0x35D0FF, 0x6A7CFF, 0xD85AFF, 0xFF5A90, 0xFFFFFF };
	static uint16_t m[MATS];
	int h = ball_set, s = ball_size;
	if (!s) {
		int k = h < HUES ? h : (h - HUES) % GLOWS * 2, p = k * 7 * 4;     /* 256 a colour */
		uint32_t own = mix(c[p >> 8], c[(p >> 8) + 1], p & 255);
		if (h >= HUES) own = mix(own, 0xFFFFFF, ((h - HUES) / GLOWS + 1) * 30);
		for (int i = 0; i < MATS; i++) m[i] = (uint16_t)(argb4(mix(mix(0, own, p3_mat[i][0] + 1), 0xFFFFFF, p3_mat[i][1] + (p3_mat[i][1] >> 7)), 0) & 0xFFF);
	}
	sprite(ball + (uint32_t)(h * SIZES + s) * BALL, p3_ball[s][0], SMALL + 2 + s, SMALL + 2 + s, m);
	if (h < HUES && !(h & 1)) sprite(pale + (uint32_t)((h >> 1) * SIZES + s) * PALE, p3_pale[s][0], SMALL + 2 + s, flat[s], m);
	if (++ball_size == SIZES) { ball_size = 0; ball_set += SPARSE; }
}
static void make_balls(void)
{
	blt_wait();
	BLT_COLOR = 0xFF000000; BLT_DST = pale; BLT_DSTRIDE = BOX * 2; BLT_W = BOX; BLT_H = 0;
	for (int s = 0; s < SIZES; s++) { int n = SMALL + 2 + s; flat[s] = (uint8_t)((n * 154 + 128) >> 8); if (flat[s] < 5) flat[s] = 5; }
	for (ball_set = ball_size = 0; ball_set < HUES; ) make_ball();      /* the glowing ones: while only the logo is there */
	for (int y = 0; y < 600; y++) hue_at[y] = (uint8_t)((uint32_t)(y + 154 * 4 - 180) * HUES / 154 % HUES / SPARSE * SPARSE);     /* white at the top of the wave */
	for (int i = 0; i < TURN; i++) phase[i] = (uint16_t)(i * 1024 / TURN);
	vram_at(glint);
	volatile uint16_t *d = (volatile uint16_t *)VRAM(glint);
	for (int i = 0; i < 8 * 512; i++) { *d++ = (uint16_t)((p1_glint[i] & 0xF0) << 8 | 0xFFF); *d++ = (uint16_t)(p1_glint[i] << 12 | 0xFFF); }
	vram_at(glow); d = (volatile uint16_t *)VRAM(glow);      /* the light over the horizon: its strength is the window's alpha */
	for (int y = 0; y < 40; y++)
		for (int x = 0; x < 800; x++) {
			int a = y == 20 ? 200 : 96 - (y < 20 ? 20 - y : y - 20) * 5;
			a = a < 0 ? 0 : (a + bayer[y & 3][x & 3]) >> 4;
			*d++ = (uint16_t)(a << 12 | 0xDEF);
		}
}

/* ---------------------------------------------------------------- the queue: strips of the sky, then what is wiped */
static uint32_t top_c[STRIPS], foot_c[STRIPS], lo, hi;
static struct { uint32_t to; uint16_t i; } paints[4]; static int paint_i, paint_n;
static int stage, page_now, counted;         /* the stars of this frame are counted */ static const blit_t *heads[SIZES];
#define DONE 99
static void stars_on(int b);
void pump_more(void)                         /* a list has ended: the sky, two lists wiped, the stars, the reflections, the balls from small to big */
{
	int s = set_of[page_now];
	if (stage == DONE) return;
	if (paint_i < paint_n) {
		int i = paints[paint_i].i;
		if (!paint_i) { BLT_DSTRIDE = 1600; BLT_W = 800; BLT_H = STRIP; }
		BLT_DST = paints[paint_i++].to + row_at[i * STRIP]; BLT_COLOR = top_c[i]; BLT_COLOR2 = foot_c[i]; BLT_CMD = BLT_GRADV;
		return;
	}
	if (stage == 0 && wipe_n[s] >= 0) { work.q = wipes[s]; work.end = work.q + wipe_n[s]; stage = 1; }      /* the columns, whole */
	else if (stage == 0) { work.q = balls[s]; work.end = work.q + ball_n[s]; }
	else if (stage == 1) { work.q = pales[s]; work.end = work.q + pale_n[s]; }
	else if (stage == 2 && !counted) return;
	else if (stage == 2) { stars_on(page_now); work.draw = 1; work.q = pale_n[coming] ? pales[coming] : 0; }
	else {
		while (stage < 3 + SIZES && !heads[stage - 3]) stage++;
		if (stage == 3 + SIZES) { stage = DONE; return; }
		work.q = heads[stage - 3];
	}
	stage++;
}
static void pump(void)
{
	const blit_t *q = work.q;
	if (work.draw) { if (q) { go(q); work.q = q->next; } else pump_more(); }
	else if (q < work.end) { go_back(q, work.delta); work.q = q + 1; }
	else pump_more();
}
#define PUMP() do { if (!(BLT_STATUS & 1)) pump(); } while (0)
static void drain(void) { while (stage != DONE) PUMP(); blt_wait(); }
/* ---------------------------------------------------------------- the sky: a strip of 12 lines a frame while its colours change */
static int strip, dirty[2] = { -1, -1 };
static uint32_t of_sky(int l, int h)         /* so much of the dark, so much of the light colour */
{
	uint32_t c = 0xFF;
	for (int s = 16; s >= 0; s -= 8) {
		uint16_t v = (uint16_t)(((uint16_t)(lo >> s & 255) * (uint16_t)l + (uint16_t)(hi >> s & 255) * (uint16_t)h) >> 8);
		c = c << 8 | (v > 255 ? 255 : v);
	}
	return c;
}
static void sky_colours(int from, int w)     /* w 0..256 of the way to the next */
{
	static const uint32_t c[4][2] = { { 0x0B1A52, 0x2A3F9A }, { 0x2A0B4E, 0x8A3A9A }, { 0x062A3E, 0x1F8A8E }, { 0x3A0B2E, 0xB0465A } };
	lo = mix(c[from & 3][0], c[(from + 1) & 3][0], w); hi = mix(c[from & 3][1], c[(from + 1) & 3][1], w);
}
static void add_paint(uint32_t to, int i) { paints[paint_n].to = to; paints[paint_n++].i = (uint16_t)i; }
static void sky(int b, int more)
{
	paint_i = paint_n = 0;
	if (dirty[b] >= 0) add_paint(page[b], dirty[b]);     /* what the other buffer got a frame ago */
	dirty[b] = dirty[b ^ 1] = -1;
	if (!more) return;
	const uint16_t *k = p3_sky[strip];
	top_c[strip] = of_sky(k[0], k[1]); foot_c[strip] = of_sky(k[2], k[3]);
	add_paint(ground, strip); add_paint(page[b], strip);
	dirty[b ^ 1] = strip;
	if (++strip == STRIPS) strip = 0;
}

/* ---------------------------------------------------------------- the stars */
static struct { int16_t x, y, z; } star[STARS];
static struct { uint32_t at; uint16_t c[4], ink, big; } seen[2][STARS]; static int seens[2];
uint16_t by_z[1024][2];                      /* 256 * 0.3 / z; the light */
static void make_stars(void)
{
	for (int i = 0; i < 1024; i++) {
		by_z[i][0] = (uint16_t)(78643 / (i + 41));
		int v = (1064 - i) * 2 / 5; v = v > 255 ? 255 : v;
		by_z[i][1] = (uint16_t)((v >> 3) << 11 | (v >> 2) << 5 | v >> 3);
	}
	for (int i = 0; i < STARS; i++) { star[i].x = (int16_t)(rnd(1800) - 900); star[i].y = (int16_t)(rnd(1240) - 620); star[i].z = (int16_t)rnd(16384); }
}
static void stars_off(int b)
{
	vram_at(page[b]);
	for (int i = seens[b]; i--; ) {
		volatile uint16_t *d = (volatile uint16_t *)seen[b][i].at;
		d[0] = seen[b][i].c[0];
		if (seen[b][i].big) { d[1] = seen[b][i].c[1]; d[800] = seen[b][i].c[2]; d[801] = seen[b][i].c[3]; }
	}
}
void star_new(int16_t *s) { s[2] += 16384; s[0] = (int16_t)(rnd(1800) - 900); s[1] = (int16_t)(rnd(1240) - 620); }
int stars_fly(void *seen, void *star, uint32_t base, int n);         /* dots.S: counted while the old balls are wiped */
static void stars_on(int b)
{
	__typeof__(&seen[0][0]) q = seen[b], end = q + seens[b];
	vram_at(page[b]);
	for (; q < end; q++) {
		volatile uint16_t *d = (volatile uint16_t *)q->at; uint16_t c = q->ink;
		q->c[0] = d[0]; d[0] = c;
		if (q->big) { q->c[1] = d[1]; q->c[2] = d[800]; q->c[3] = d[801]; d[1] = c; d[800] = c; d[801] = c; }
	}
}

/* ---------------------------------------------------------------- the balls: gathered by size, drawn small to big */
#define PX 32
static uint32_t tint[LEVELS + 1][600][2];    /* by the glow */
static int clip(blit_t *q, uint32_t src, int x, int y, int w, int h)
{
	if (y < 0) { src += (uint32_t)(-y * BOX * 2); h += y; y = 0; }
	if (y + h > 600) h = 600 - y;
	if (x < 0) { src += (uint32_t)(-x * 2); w += x; x = 0; }
	if (x + w > 800) w = 800 - x;
	if (w <= 0 || h <= 0) return 0;
	q->src = src; q->dst = work.page + row_at[y] + (uint32_t)(x * 2); q->size = (uint32_t)w << 16 | (uint32_t)h;
	return 1;
}
void pale_slow(int x, int fy, int cy, struct size *z)    /* a reflection that something cuts */
{
	int over = HOR + 1 - fy, h = (int)(z->nf & 0xFFFF); if (over < 0) over = 0;
	if (fy < 600 && over < h && clip(work.pale, work.tint[cy][1] + z->pale + (uint32_t)(over * BOX * 2), x, fy + over, z->n, h - over)) { work.pale->next = work.pale + 1; work.pale++; }
}
void put_slow(int x, int y, int s)           /* the middle, 1/32; the size, 1/256: a ball at the screen's edge */
{
	s = (s >> 8) - SMALL;
	struct size *z = sizes + (s < 0 ? 0 : s > SIZES - 1 ? SIZES - 1 : s);
	int cy = y >> 5; cy = cy < 0 ? 0 : cy > 599 ? 599 : cy;
	x = (x - z->half) >> 5; y = (y - z->half) >> 5;
	if (!clip(work.ball, work.tint[cy][0] + z->ball, x, y, z->n, z->n)) return;
	work.ball->next = z->head; z->head = work.ball++;
	pale_slow(x, (z->foot - y) >> 1, cy, z);
}
static const int16_t still[7][2];
static void put(int16_t x, int16_t y, int16_t s) { work.x = x; work.y = y; work.s = s; work.bits = 1; work.loose = still; dots(); }

/* ---------------------------------------------------------------- the shapes: where a column of the line is */
typedef struct { int16_t x, y, dy, s, ds; } col_t;       /* the top dot, from dot to dot, the size and how it changes */
static int ph, rock, sway, beat, kick, level;        /* the phases, 1024 a turn; the drum 0..256, the glow 0..LEVELS */
static uint32_t anchor;                      /* where the line was when the balls began to fly to the globe, or back */
static struct { int16_t y, dy, s; } wave_t[1024];
static struct { int16_t dy, s, ds; } rock_t[1024];
static int16_t sway_t[1024];
#define ENDS 680                             /* the ring's line is longer than the screen */
static struct { int16_t x, y, dy, s; } ring_t[800 + 2 * ENDS];
static void make_shapes(void)
{
	for (int a = 0; a < 1024; a++) {
		int dy = 2970 + (int)(M(S(a + 214), 1587) >> 14);     /* the original's: the height and the turn are two sines, 101 degrees apart */
		wave_t[a].y = (int16_t)(292 * PX + (M(S(a - 74), 92) >> 9)); wave_t[a].dy = (int16_t)(dy >> 3);
		wave_t[a].s = (int16_t)(17 * 256 + (int)(M(dy - 1382, 184) >> 8));
		uint32_t f = (uint32_t)(M(S(a), 204) >> 8);          /* 65536 a turn */
		rock_t[a].dy = (int16_t)(M(sine((f + 16384) & 65535), 704) >> 14);
		rock_t[a].ds = (int16_t)(M(sine(f & 65535), 512) >> 14); rock_t[a].s = (int16_t)(5120 - 3 * rock_t[a].ds);
		sway_t[a] = (int16_t)(315 * PX + (M(S(a), 34) >> 9));
	}
	for (int i = 0; i < 800 + 2 * ENDS; i++) {
		uint32_t a = (uint32_t)((i - ENDS - 400) * 36) & 65535; int k = (int)sine((a + 16384) & 65535), dy = 2778 + (int)(M(k, 1702) >> 14);
		ring_t[i].x = (int16_t)(400 * PX + (M(sine(a), 352) >> 9)); ring_t[i].dy = (int16_t)(dy >> 3);
		ring_t[i].y = (int16_t)(250 * PX + (M(k, 130) >> 9) - (3 * dy >> 3)); ring_t[i].s = (int16_t)(4224 + (int)(M(k, 1920) >> 14));
	}
	for (int k = 0; k <= LEVELS; k++)
		for (int i = 0; i < 600; i++) {
			int h = hue_at[i];
			tint[k][i][0] = ball + (uint32_t)(k && SPARSE == 1 ? HUES + (k - 1) * GLOWS + (h >> 1) : h) * (SIZES * BALL); tint[k][i][1] = pale + (uint32_t)(h >> 1) * (SIZES * PALE);
		}
	for (int i = 0; i < SIZES; i++) {
		struct size *z = sizes + i; int n = i + SMALL + 2;
		z->n = (int16_t)n; z->half = (int16_t)(n * (PX / 2) - PX / 2); z->xmax = (int16_t)(800 - n); z->ymax = (int16_t)(600 - n); z->fmax = (int16_t)(600 - flat[i]);
		z->foot = (int16_t)(2 * (HOR + 6) + HOR - (n >> 1) - 2 * (flat[i] >> 1)); z->ball = (uint32_t)i * BALL; z->pale = (uint32_t)i * PALE;
		z->nn = (uint32_t)n << 16 | (uint32_t)n; z->nf = (uint32_t)n << 16 | flat[i];
	}
}
static void shape(int form, int p, col_t *c)     /* p: along the line, 0..800 is the screen */
{
	int a;
	c->x = (int16_t)((p < 1000 ? p : 1000) * PX); c->ds = 0;      /* (farther right it is off the screen and over 16 bits) */
	switch (form) {
	case WAVE:
		a = (ph + (int)(M(p, 111) >> 8)) & 1023;
		c->y = wave_t[a].y; c->dy = wave_t[a].dy; c->s = wave_t[a].s;
		break;
	case RING:
		a = p + ENDS;
		c->x = ring_t[a].x; c->y = ring_t[a].y; c->dy = ring_t[a].dy; c->s = ring_t[a].s;
		break;
	case TWIST:
		a = (rock + (int)(M(p, 238) >> 8)) & 1023;
		c->dy = rock_t[a].dy; c->s = rock_t[a].s; c->ds = rock_t[a].ds;
		c->y = (int16_t)(sway_t[(sway + (int)(M(p, 328) >> 8)) & 1023] - 3 * c->dy);
		break;
	default:                                 /* LIGHTS: calm letters on a long wave, the light runs over them (line()) */
		c->y = (int16_t)(sway_t[(sway + (int)(M(p, 200) >> 8)) & 1023] - (315 - 268) * PX);
		c->dy = 18 * PX + PX / 2; c->s = 23 * 256;
	}
}
static struct { uint16_t a; int16_t x, y, yz, s; } globe_t[GLOBES];     /* 4096 a turn; the rest at the radius of 112 */
static int16_t sin4k[4096 + 1024];
static int spin, swell;
static void make_globe(void)
{
	for (int i = 0; i < 4096 + 1024; i++) sin4k[i] = (int16_t)sine((uint32_t)i * 16 & 65535);
	for (int i = 0; i < GLOBES; i++) {
		int y = 16384 - (2 * i + 1) * 16384 / GLOBES;
		uint32_t q = 268435456u - (uint32_t)(y * y), r = 0;
		for (uint32_t k = 16384; k; k >>= 1) if ((r + k) * (r + k) <= q) r += k;
		if (r > 16384) r = 16384;
		globe_t[i].a = (uint16_t)((uint32_t)i * 25031u >> 4 & 4095);       /* the golden angle */
		globe_t[i].x = (int16_t)(r * (140 * PX) >> 14); globe_t[i].y = (int16_t)(M(y, 3145) >> 14);     /* 112 px * cos .5 */
		globe_t[i].yz = (int16_t)(r * 1718 >> 14);           /* 112 px * sin .5 */
		globe_t[i].s = (int16_t)(18 * 256 + (M(y, 982) >> 14));
	}
}
static inline __attribute__((always_inline)) void on_globe(int i, int16_t *x, int16_t *y, int16_t *s)
{
	const int16_t *q = sin4k + ((globe_t[i].a + spin) & 4095);
	int16_t z = up2(M(q[0], globe_t[i].yz)), X = up2(M(q[1024], globe_t[i].x)), Y = globe_t[i].y - z;
	if (swell) { X += (int16_t)(M(X, swell) >> 8); Y += (int16_t)(M(Y, swell) >> 8); }
	*x = 400 * PX + X; *y = 318 * PX + Y; *s = globe_t[i].s + z + (z >> 5);
}
static int16_t loose[64 + 7][2];
static blit_t *wiped;                        /* 0: the balls are wiped one by one */
static struct { uint8_t dots, n, run[4][2]; } runs_of[128];      /* of a column's bits: the first dot of each run, by the order of the list, and its length - 1 */
static void make_runs(void)
{
	for (int v = 0; v < 128; v++)
		for (int i = 0, was = 0; i < 7; i++) {
			int on = v >> i & 1, r = runs_of[v].n;
			if (on && was) runs_of[v].run[r - 1][1]++;
			else if (on) { runs_of[v].run[r][0] = runs_of[v].dots; runs_of[v].run[r][1] = 0; runs_of[v].n++; }
			runs_of[v].dots = (uint8_t)(runs_of[v].dots + on); was = on;
		}
}
static blit_t *one_by_one(blit_t *w, const blit_t *q, const blit_t *end) { for (; q < end; q++, w++) { w->dst = q->dst; w->size = q->size; } return w; }
static void wipe_column(uint8_t bits, int16_t dy, const blit_t *q, const blit_t *p)     /* q, p: what dots() has added */
{
	blit_t *w = wiped; const uint8_t *r = runs_of[bits].run[0];
	int bytes = runs_of[bits].dots * (int)sizeof *q, pales_ = (char *)work.pale - (char *)p;
	if ((char *)work.ball - (char *)q != bytes) { w = one_by_one(w, q, work.ball); wiped = one_by_one(w, p, work.pale); return; }
	if (pales_ && pales_ != bytes) { w = one_by_one(w, p, work.pale); pales_ = 0; }
	uint32_t size = q->size + 1, low = (q->size & 0xFFFF0000u) | (uint32_t)(flat[(uint16_t)q->size - SMALL - 2] + 2);      /* (the first reflection may be cut by the screen) */
	for (int i = runs_of[bits].n; i; i--, r += 2) {      /* dots with none missing between them: one rectangle */
		uint16_t far = (uint16_t)(M(r[1], dy) >> 5);
		w->dst = q[r[0]].dst; w->size = size + far; w++;
		if (pales_) { w->dst = p[r[0] + r[1]].dst; w->size = low + (far >> 1); w++; }
	}
	wiped = w;
}
static __attribute__((noinline)) void line(uint32_t sx, int form, int next, int m)     /* m 0..256 of the way from one shape to the other */
{
	int globe = form == GLOBE ? 256 - m : next == GLOBE ? m : 0, shown = form == GLOBE ? next : form, lights = form == LIGHTS ? 256 - m : next == LIGHTS ? m : 0, ring = form == RING || (m && next == RING), k = 0;
	int burst = m > 0 && m < 256;            /* on the way the balls lose their order */
	wiped = globe || shown == TWIST || (m && next == TWIST) ? 0 : wipes[spare];
	if (burst) {
		int b = (int)(M(S(m * 2), globe ? 90 * PX : 26 * PX) >> 14); unsigned p = 0, q = 0;
		for (int i = 0; i < 64 + 7; i++, p += 277, q += 375) { loose[i][0] = (int16_t)(M(S(p), b) >> 14); loose[i][1] = (int16_t)(M(S(q), b) >> 14); PUMP(); }
	}
	if (globe < 256) {
		static const uint8_t lit[16] = { 5, 5, 4, 3, 2, 1, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5 };
		int32_t from = (int32_t)(globe ? anchor : sx) + (ring ? -510 : -20); if (from < 0) from = 0;
		int c0 = (int)((uint32_t)from / CELL), ch = c0 / 6 - 5, in = c0 % 6, p = (int)((int32_t)((uint32_t)c0 * CELL) - (int32_t)sx), last = ring ? 1310 : 820;
		if (globe) last += 340 - (int)(sx - anchor);     /* the same balls all the way, though the line runs: those that come in meanwhile too */
		for (; p < last; p += CELL, c0++) {
			uint8_t bits = in < 5 && ch >= 0 && ch < CHARS ? p3_font[p3_text[ch]][in] : 0;
			if (bits) {
				col_t c, d;
				PUMP();
				if (lights) {
					int l = lit[(beat - ch * 128) >> 6 & 15] * lights >> 8;
					work.tint = tint[l > level ? l : level];
				}
				shape(shown, p, &c);
				if (m && !globe) {
					shape(next, p, &d);
					PUMP();
					c.x += (int16_t)(M(d.x - c.x, m) >> 8); c.y += (int16_t)(M(d.y - c.y, m) >> 8);
					c.dy += (int16_t)(M(d.dy - c.dy, m) >> 8); c.s += (int16_t)(M(d.s - c.s, m) >> 8); c.ds += (int16_t)(M(d.ds - c.ds, m) >> 8);
				}
				int h = (ch * 6 + in) * 7;
				if (work.ball > balls[spare] + MOST - 8) break;
				if (!globe) {
					work.x = c.x; work.y = c.y; work.dy = c.dy; work.s = c.s; work.ds = c.ds; work.bits = bits; work.loose = still;
					if (burst) {             /* a column that is wiped whole moves whole */
						if (wiped) { work.x += loose[c0 & 63][0]; work.y += loose[c0 & 63][1]; } else work.loose = loose + (h & 63);
					}
					const blit_t *q = work.ball, *z = work.pale;
					dots();
					if (wiped) wipe_column(bits, c.dy, q, z);
				} else for (; bits; bits >>= 1, h++, c.y += c.dy, c.s += c.ds) {
					if (!(bits & 1)) continue;
					int16_t x = c.x, y = c.y, s = c.s, gx, gy, gs; if (k == GLOBES) break;
					on_globe(k++, &gx, &gy, &gs);
					x += (int16_t)(M(gx - x, globe) >> 8); y += (int16_t)(M(gy - y, globe) >> 8); s += (int16_t)(M(gs - s, globe) >> 8);
					if (burst) { x += loose[h & 63][0]; y += loose[h & 63][1]; }
					put(x, y, s);
				}
			}
			if (++in == 6) { in = 0; ch++; }
		}
	}
	if (globe) {                             /* it needs more balls than the letters have: they fly in from outside */
		int g = 256 - globe; unsigned a = (unsigned)k * 391;
		for (; k < GLOBES; k++, a += 391) {
			int16_t x, y, s;
			on_globe(k, &x, &y, &s);
			if (g) { int16_t v = S(a); if (v < 0) v = -v; x += (int16_t)(M(up2(M(S(a + 256), 600)), g) >> 3); y -= (int16_t)(M(up2(M(v, 520)) + 60, g) >> 3); }
			put(x, y, s);
		}
	}
}

void part3(void)
{
	static const uint8_t push[24] = { 60, 130, 195, 240, 255, 250, 235, 215, 192, 168, 145, 124, 105, 88, 73, 60, 48, 38, 29, 21, 14, 9, 5, 2 };
	static const uint8_t glows[24] = { 1, 3, 4, 5, 5, 5, 5, 4, 4, 4, 3, 3, 3, 3, 2, 2, 2, 2, 1, 1, 1, 1, 1, 0 };
	uint32_t from = SYS_US;
	loader(3);
	for (int y = 0; y < 600; y++) row_at[y] = (uint32_t)y * 1600;
	ground = whole(1600 * 640); page[0] = whole(1600 * 640); page[1] = whole(1600 * 640);     /* (a column is wiped a little past the end) */
	ball = whole(BALL * SETS * SIZES); pale = whole(PALE * (HUES / 2) * SIZES); glint = whole(8 * 2048); glow = whole(1600 * 40);
	lean = mv_vram_alloc(FRAME * LEANS);
	if (!lean) { printf("megademo: no video memory for the logo\n"); leave(); }
	make_logo(); make_balls(); make_shapes(); make_runs(); make_globe(); make_stars();
	sky_colours(0, 0);
	strip = 0; dirty[0] = dirty[1] = -1; seens[0] = seens[1] = 0; for (int i = 0; i < 4; i++) ball_n[i] = pale_n[i] = wipe_n[i] = 0; set_of[0] = 0; set_of[1] = 1; coming = 2; spare = 3; stage = 0;
	work.q = work.end = 0; work.draw = 0; for (int s = 0; s < SIZES; s++) sizes[s].head = 0;
	for (int i = 0; i <= STRIPS; i++) { blt_wait(); sky(i & 1, i < STRIPS); while (paint_i < paint_n) PUMP(); }
	for (int i = 0; i < STRIPS; i++) { blt_wait(); paint_i = 0; paint_n = 1; paints[0].to = page[0]; paints[0].i = (uint16_t)i; pump(); blt_wait(); paint_i = 0; paints[0].to = page[1]; pump(); }
	blt_wait(); strip = 0; dirty[0] = dirty[1] = -1;
#ifdef STAT
	printf("part 3 made in %lu us\n", (unsigned long)(SYS_US - from));
#endif
#ifdef FROM
	uint32_t sx = 382500;                    /* the most balls the ring can have; half a bar on the shape changes */
	int t = 460, step = FROM * 16 + 6;
#else
	while (SYS_US - from < 2500000) if (keys()) break;
	uint32_t sx = 0;
	int t = 0, step = 0;
#endif
	int dots_n = 0, f = t % TURN, b = 0, frac = 0, v = 256, skies = 0, since_k = 99, since_s = 99;
	uint32_t part = 0, last, at; uint16_t rock_ = 0, sway_ = 0, spin_ = 0;
	song_start(song3, 1);
	at = SYS_US;
	while (VID_LINE & 0x8000) ;
	while (!(VID_LINE & 0x8000)) ;
	last = SYS_US;
	for (;; t++) {
		uint32_t u0 = last;
		b ^= 1;
		/* where the music is */
		while (last - at >= STEP_US) {
			at += STEP_US;
			if (++step == BARS3 * 16) step = 0;
			if ((step & 127) == 64) skies++;             /* with the shape: the bars 4, 12, 20... */
			if (p3_hits[step >> 4][0] >> (step & 15) & 1) since_k = 0;
			if (p3_hits[step >> 4][1] >> (step & 15) & 1) since_s = 0;
		}
		frac = (int)((last - at) * 35 >> 14); if (frac > 255) frac = 255;
		int bar = step >> 4, form = p3_form[bar], next = p3_form[bar == BARS3 - 1 ? 0 : bar + 1], in = (step & 15) << 8 | frac, m = 0;
		if (next != form) {
			m = form == GLOBE ? in >> 4 : (in - 2048) >> 3;      /* the globe takes a bar to come apart, the rest half a bar */
			m = m < 0 ? 0 : m > 256 ? 256 : m;
			m = (int)((uint32_t)(m * m) * (uint32_t)(768 - 2 * m) >> 16);
		}
		if (form == GLOBE ? !m : !m || next != GLOBE) anchor = sx;
		v = form == GLOBE ? (m > 128 ? 2 * m - 256 : 0) : next == GLOBE ? 256 - m : 256;      /* the line stands while there is the globe */
		kick = since_k < 24 ? push[since_k] : 0; level = since_k < 24 ? glows[since_k++] : 0;
		if (since_s < 24) { int l = glows[since_s++] * 3 >> 2; if (l > level) level = l; }
		if (level > (ball_set - HUES) / GLOWS) level = (ball_set - HUES) / GLOWS;
		ph = phase[f]; rock = rock_ >> 6; sway = sway_ >> 6; spin = spin_ >> 4; swell = kick * 18 >> 8; beat = (step & 7) << 7 | frac >> 1;
		rock_ += 283; sway_ += 213; spin_ += 277;
		/* the picture */
		int run = t >= 442;                      /* the line comes 7.2 s after the logo */
		int bars = (bar + 4) & 7;                /* the new colours come in four bars */
		blt_wait(); stars_off(b);
		if (bars < 5 && skies) { int w = bars < 4 ? bars << 6 | in >> 6 : 256; sky_colours(skies - 1, w); sky(b, 1); } else sky(b, 0);
		page_now = b; stage = 0; work.q = work.end = 0; work.draw = 0; work.delta = ground - page[b];
		for (int s = 0; s < SIZES; s++) { heads[s] = sizes[s].head; sizes[s].head = 0; }
		counted = 0; seens[b] = stars_fly(seen[b], star, VRAM(page[b]), STARS); counted = 1;
		work.page = page[b ^ 1]; work.ball = balls[spare]; work.pale = pales[spare]; work.tint = tint[level];     /* the next frame's */
		if (run) line(sx, form, next, m);
		wipe_n[spare] = run && wiped ? (int)(wiped - wipes[spare]) : -1;
		if (work.pale > pales[spare]) work.pale[-1].next = 0;
		ball_n[spare] = dots_n = (int)(work.ball - balls[spare]); pale_n[spare] = (int)(work.pale - pales[spare]);
		drain();
		if (SPARSE == 1) while (ball_set < SETS && SYS_US - last < 9000) make_ball();
		int old = set_of[b]; set_of[b] = coming; coming = spare; spare = old;
		if (run) { part += (uint32_t)(RUN * v); sx += part >> 8; part &= 255; if (sx >= LINE_PX) sx = 0; }
		blt_wait();
#if defined STAT
		static uint32_t top[10]; static int topn[10]; u0 = SYS_US - u0; { int q = form + (m ? 5 : 0); if (u0 > top[q]) { top[q] = u0; topn[q] = dots_n; } }
		if (t % STAT == STAT - 1) {
			printf("stat: %d bar %d: %lu us, dots %d; late %lu; steady / on the way:", t, bar, (unsigned long)u0, dots_n, (unsigned long)lost);
			for (int i = 0; i < 10; i++) printf("%s%lu/%d", i == 5 ? " | " : " ", (unsigned long)top[i], topn[i]);
			printf("\n");
		}
#ifdef FROM
		if (t == 466) printf("EMU SHOTS 2 build/c\n");
#endif
#endif
		(void)u0;
		while (VID_LINE & 0x8000) ;              /* (the work ended before the blanking did) */
		while (!(VID_LINE & 0x8000)) ;
		uint32_t now = SYS_US;
		if (now - last > 25000) lost++;
		if (now - last > 25000) printf("late: bar %d, shape %d > %d, %d of 256\n", bar, form, next, m);     /* (on the board: into the PC's log) */
		last = now;
		win(7, 0, 0, 800, 600, page[b], 1600, WIN_EN | WIN_RGB565 | WIN_ALPHA(255));
		int drop = t < 48 ? (48 - t) * (48 - t) / 11 : 0;
		win(0, 400 - LEFT - LW / 2, LOGO_Y - drop, FW, LH, picture(f), FW * 2, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255));
		win(1, 0, HOR - 20, 800, 40, glow, 1600, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(110 + (kick * 145 >> 8)));
		/* a flash runs along the logo's upper edge, another one back along the foot, twice a bar */
		int s = (int)SIN(((uint32_t)(4 * f + 1) * 1024 / TURN + 2) >> 2), g = in & 2047, k = (int)SIN(g >> 2) * 8 >> 14;
		if (k > 7) k = 7;
		for (int i = 0; i < 2; i++) {
			int y = i ? LTALL : 0, w = i ? 330 : 453, x = i ? w - (g * w >> 11) : g * w >> 11;
			VID_SPR[i].base = glint + (uint32_t)k * 2048;
			VID_SPR[i].x = (int16_t)(400 - w / 2 + x - 16 + ((i ? 13 : 116) * s >> 14));
			VID_SPR[i].y = (int16_t)(LOGO_Y + LTOP + y - 16);
			VID_SPR[i].ctrl = !drop;
		}
		if (++f == TURN) f = 0;
		if (keys()) break;
	}
}
