/* Part 5: filled 3D. The CPU turns the points and walks the edges, the blitter fills every line of every face. The
 * window is ARGB4444: the compositor puts glass and shadow over the floor. The floor is the palette again: a picture of
 * x and depth phases, made line by line while the bobs flew; 224 colours in each blanking move it. */
#include <stdio.h>
#include "demo.h"
#include "part3.h"
#include "solid.h"
#include "finale.h"
#include "art/song.h"

#define STRIDE 1600
#define F 600                            /* the eye to the screen; the thing is as far: scale 1 at its middle */
#define HY 235                           /* the horizon */
#define DOWN 215                         /* the floor under the eye */
#define XP 16                            /* phases across and into the floor: 224 colours, then the sky's 32 */
#define ZP 14
#define SKY (XP * ZP)
#define PERIOD 200                       /* a light and a dark square */
#ifdef TEST
#ifndef TOR_T
#define TOR_T 12
#define LOGO_T 12
#define FLOOR_N 4
#endif
#define FADE 2
#else
#define TOR_T TORUS_FRAMES
#define LOGO_T LOGO_FRAMES
#define FADE 30
#endif
#ifndef FLOOR_N
#define FLOOR_N 600
#endif

extern const int16_t bob_sin[1024];
void spans(int32_t xl, int32_t dl, int32_t xr, int32_t dr, uint32_t row, int n);
#define SIN(a) (bob_sin[(a) & 1023])
#define COS(a) (bob_sin[((a) + 256) & 1023])
#define MUL(a, b) ((int32_t)(int16_t)(a) * (int16_t)(b))
static inline int16_t div16(int32_t a, int16_t b) { __asm__("divs.w %1,%0" : "+d"(a) : "dmi"(b) : "cc"); return (int16_t)a; }

/* ---------------------------------------------------------------- the floor */
static uint32_t floor_at;
static int floor_y;
static const uint8_t b8[8][8] = { {0,32,8,40,2,34,10,42},{48,16,56,24,50,18,58,26},{12,44,4,36,14,46,6,38},{60,28,52,20,62,30,54,22},
	{3,35,11,43,1,33,9,41},{51,19,59,27,49,17,57,25},{15,47,7,39,13,45,5,37},{63,31,55,23,61,29,53,21} };
void floor_line(void)                    /* one line of the picture: ~60 lines of the screen's time */
{
	if (!floor_at) floor_at = whole(800 * 600);
	if (floor_y >= FLOOR_N) return;
	int y = floor_y++;
	uint32_t at = floor_at + (uint32_t)y * 800;
	const uint8_t *d = b8[y & 7];
	vram_at(at);
	volatile uint16_t *p = (volatile uint16_t *)VRAM(at);
	if (y <= HY + 2) {                       /* the sky: 31 steps to the horizon, a few stars */
		uint32_t v = (uint32_t)y * (30 * 64) / (HY + 2);
		uint16_t c[8];
		for (int x = 0; x < 8; x++) c[x] = (uint16_t)(SKY + ((v + d[x]) >> 6));
		uint16_t q[4] = { (uint16_t)(c[0] << 8 | c[1]), (uint16_t)(c[2] << 8 | c[3]), (uint16_t)(c[4] << 8 | c[5]), (uint16_t)(c[6] << 8 | c[7]) };
		for (int x = 0; x < 400; x++) *p++ = q[x & 3];
		static uint16_t seed = 0x3517;
		seed = (uint16_t)(seed * 25173u + 13849u);
		if (y < 200 && (seed & 0x300)) *(volatile uint8_t *)VRAM(at + (seed >> 2) % 800) = 255;
		return;
	}
	uint32_t z = (uint32_t)F * DOWN * 16 / (uint32_t)(y - HY);               /* 12.4 */
	uint32_t zp = z * ZP * 4 / PERIOD;                                        /* phases x 64 */
	uint32_t s = (z * ((XP * 65536u) / PERIOD >> 4)) / F;                     /* phases a pixel, 16.16 */
	uint32_t a = (8u * XP << 16) - s * 400;
	uint8_t row[8], fog[8];
	int far = (int)(z >> 4) - 900;                                            /* dissolves into the horizon */
	for (int x = 0; x < 8; x++) { row[x] = (uint8_t)((zp + b8[(y + 3) & 7][x ^ 5]) / 64 % ZP * XP); fog[x] = far > 0 && far / 28 > b8[(y + 5) & 7][x ^ 2]; }
	uint32_t dx[8];
	for (int x = 0; x < 8; x++) dx[x] = (uint32_t)d[x] << 10;
	for (int x = 0; x < 800; x += 2) {
		int k = x & 6;
		uint8_t i = fog[k] ? SKY + 30 : (uint8_t)(row[k] + (((a + dx[k]) >> 16) & 15));
		a += s;
		uint8_t j = fog[k + 1] ? SKY + 30 : (uint8_t)(row[k + 1] + (((a + dx[k + 1]) >> 16) & 15));
		a += s;
		*p++ = (uint16_t)(i << 8 | j);
	}
}
static uint32_t pal[256], ramp[65];
static int8_t sq[256];                   /* a soft square wave, -8..8 */
static int dark = 255;
static uint32_t rgb(int r, int g, int b) { return (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b; }
static void floor_pal(int t)             /* the next frame's 224 colours */
{
	uint32_t *p = pal;
	int8_t wx[XP];
	int sx = SIN(t * 2) >> 8;
	for (int i = 0; i < XP; i++) wx[i] = sq[(i * (256 / XP) + sx) & 255];
	for (int k = 0; k < ZP; k++) {
		int m = sq[((k * 256 * 2 / ZP + 1) / 2 + t * 4) & 255] >> 1;
		static uint32_t line[17];                /* the colours of this depth by wx */
		int v = 32 - m * 8;
		for (int i = 0; i <= 16; i++, v += m) line[i] = ramp[v];
		for (int i = 0; i < XP; i++) *p++ = line[wx[i] + 8];
	}
}
static void tables5(void)
{
	for (int i = 0; i < 256; i++) { int v = SIN(i * 4) >> 9; sq[i] = (int8_t)(v > 8 ? 8 : v < -8 ? -8 : v); }
	for (int i = 0; i <= 64; i++) ramp[i] = rgb(22 + i * 130 / 64, 14 + i * 150 / 64, 52 + i * 170 / 64);
	for (int i = 0; i < 31; i++) pal[SKY + i] = rgb(4 + i * i * 150 / 900, 4 + i * i * 70 / 900, 24 + i * 130 / 30);
	pal[255] = rgb(230, 230, 255);
}

/* ---------------------------------------------------------------- the pictures: three, shown as they get ready */
typedef struct { int16_t x0, y0, x1, y1; } box_t;
static uint32_t buf[3];
static box_t used[3][2], *box;           /* what is drawn in each: the thing, its shadow */
static volatile int front, ready;
static int back;
static uint32_t base, seen, start;       /* frames */
volatile int now_t;
volatile uint32_t vbl_us;
void (*volatile each_frame)(void);
int torus_at;
static int skipped;
static volatile int pictures;

static void blt_wait(void) { while (BLT_STATUS & 1) ; }
static volatile int logo_t = -1;         /* the logo's time; -1: the torus */
static void logo_show(int t);
/* the blanking's interrupt, the only one of the demo: the palette and the window, whatever is being drawn */
static void vbl(void)
{
	uint32_t f = SYS_FRAME, us1 = SYS_US;
	if (seen && f - seen != 1) skipped += (int)(f - seen - 1);
	seen = f; now_t = (int)(f - start);
	pal256(pal);
	if (ready >= 0) { VID_WIN[1].base = buf[ready] + (uint32_t)torus_at; front = ready; ready = -1; pictures++; }
	if (each_frame) each_frame();
	else if (logo_t >= 0) logo_show(logo_t++);
	else VID_WIN[1].ctrl = WIN_EN | 2 << 1 | WIN_ALPHA(dark);
	if (LINE_NOW < 600) skipped++;           /* too late for this one */
	floor_pal(now_t + 1);
	music();
	vbl_us += SYS_US - us1;
}
#ifdef TEST                              /* where the time goes */
static unsigned long us[8], us0;
#define MARK(n) (us[n] = (SYS_US - us0) * 25, us0 = SYS_US)
#else
#define MARK(n)
#endif
static void begin(void)                  /* a picture that is neither shown nor waiting; what was in it is wiped */
{
	uint16_t sr = mv_irq_disable();
	for (back = 0; back == front || back == ready; back++) ;
	mv_irq_restore(sr);
	base = buf[back];
	box = used[back];
	for (int i = 0; i < 2; i++) {
		box_t *b = &box[i];
		if (b->x1 > b->x0 && b->y1 > b->y0) {
			blt_wait();
			BLT_COLOR = 0xFF000000; BLT_DST = base + (uint32_t)MUL(b->y0, STRIDE) + (uint32_t)b->x0 * 2; BLT_DSTRIDE = STRIDE;
			BLT_W = (uint16_t)(b->x1 - b->x0); BLT_H = (uint16_t)(b->y1 - b->y0); BLT_CMD = BLT_FILL;
		}
		b->x0 = 800; b->y0 = 600; b->x1 = b->y1 = 0;
	}
}
static void end(void)                    /* ready; the one before may still wait for its frame */
{
	blt_wait();
	while (ready >= 0) ;
	ready = back;
}

/* ---------------------------------------------------------------- points and faces */
typedef struct { int16_t x, y; } pt_t;
static int16_t rec[601];                 /* 2^16 / n; from 16 on 2^18 / n */
static void grow(box_t *b, pt_t *p)
{
	if (p->x < 0) p->x = 0; else if (p->x > 800) p->x = 800;
	if (p->y < 0) p->y = 0; else if (p->y > 600) p->y = 600;
	if (p->x < b->x0) b->x0 = p->x;
	if (p->x > b->x1) b->x1 = p->x;
	if (p->y < b->y0) b->y0 = p->y;
	if (p->y > b->y1) b->y1 = p->y;
}
static int16_t lift = 0, away = 0;       /* where the thing is */
static void project(int16_t x, int16_t y, int16_t z, pt_t *p, pt_t *sh)     /* y up, from the thing's middle */
{
	int16_t d = (int16_t)(F + away + z);
	p->x = (int16_t)(400 + div16(MUL(x, F), d)); p->y = (int16_t)(HY - div16(MUL(y + lift, F), d));
	grow(&box[0], p);
	if (!sh) return;
	int16_t h = (int16_t)(y + lift + DOWN);          /* the light comes from the left, above, a little from the front */
	d = (int16_t)(d + (h >> 2));
	sh->x = (int16_t)(400 + div16(MUL(x + (h >> 2), F), d)); sh->y = (int16_t)(HY + div16((int32_t)DOWN * F, d));
	grow(&box[1], sh);
}
static int32_t slope(int dx, int dy)
{
	return dy < 2 ? (int32_t)dx << 16 : dy < 16 ? MUL(dx, rec[dy]) : MUL(dx, rec[dy]) >> 2;
}
static int32_t side(const pt_t *a, const pt_t *b, const pt_t *c, const pt_t *d)      /* > 0: clockwise on the screen */
{
	return MUL(c->x - a->x, d->y - b->y) - MUL(c->y - a->y, d->x - b->x);
}
static void poly(const pt_t *const *p, int np, uint32_t colour)         /* clockwise, convex; two points may be one */
{
	int t = 0, l, r, y;
	for (int i = 1; i < np; i++) if (p[i]->y < p[t]->y) t = i;
	l = r = t; y = p[t]->y;
	int32_t xl = 0, xr = 0, dl = 0, dr = 0;
	int yl = y, yr = y, left = np;
	uint32_t row = base + (uint32_t)MUL(y, STRIDE);
	blt_wait();
	BLT_COLOR = colour; BLT_H = 1;
	for (;;) {
		while (yl <= y) {                        /* the next edge on the left (against the clock) */
			if (!left--) return;
			int n = l ? l - 1 : np - 1; const pt_t *a = p[l], *b = p[n];
			if (b->y < a->y) return;
			xl = ((int32_t)a->x << 16) + 0x8000; dl = slope(b->x - a->x, b->y - a->y); yl = b->y; l = n;
		}
		while (yr <= y) {
			if (!left--) return;
			int n = r + 1 == np ? 0 : r + 1; const pt_t *a = p[r], *b = p[n];
			if (b->y < a->y) return;
			xr = ((int32_t)a->x << 16) + 0x8000; dr = slope(b->x - a->x, b->y - a->y); yr = b->y; r = n;
		}
		int n = (yl < yr ? yl : yr) - y;
		spans(xl, dl, xr, dr, row, n);
		xl += dl * n; xr += dr * n; row += (uint32_t)MUL(n, STRIDE); y += n;
	}
}
#define quad(p, c) poly(p, 4, c)
static uint32_t argb(int a, int r, int g, int b)         /* 4 bits each -> the FILL colour that writes this word */
{
	unsigned w = (unsigned)(a << 12 | r << 8 | g << 4 | b);
	return 0xFF000000u | (w >> 11) << 19 | (w >> 5 & 63) << 10 | (w & 31) << 3;
}
static uint32_t shadow;
static void cast(const pt_t **s)
{
	int32_t a = side(s[0], s[1], s[2], s[3]);
	if (a < 0) { const pt_t *x = s[1]; s[1] = s[3]; s[3] = x; }
	if (a) quad(s, shadow);
}
#define SHADE 32
static uint32_t skin[4][SHADE + 1];      /* dark .. the colour .. a highlight */
static uint32_t por_c[32], side_c[2][SHADE + 1];         /* the logo's: the portrait, the letters' walls */
static void skins(void)
{
	static const uint8_t c[4][4] = { { 12, 255, 70, 150 }, { 12, 240, 235, 255 }, { 15, 70, 170, 255 }, { 15, 255, 150, 50 } };
	for (int k = 0; k < 4; k++)
		for (int i = 0; i <= SHADE; i++) {
			int q[3];
			for (int j = 0; j < 3; j++) {
				int v = c[k][j + 1];
				v = i < 25 ? v * (5 + i) / 29 : v + (255 - v) * (i - 24) / 8;
				q[j] = (v + 8) / 17;
			}
			skin[k][i] = argb(c[k][0], q[0], q[1], q[2]);
		}
	shadow = argb(7, 0, 0, 1);
	static const uint8_t sd[2][3] = { { 100, 140, 235 }, { 95, 80, 215 } }, ed[3][3] = { { 2, 3, 7 }, { 8, 7, 10 }, { 8, 8, 11 } };
	for (int k = 0; k < 2; k++) for (int i = 0; i <= SHADE; i++) {
		int l = 10 + i; if (l > 36) l = 36;
		side_c[k][i] = argb(15, sd[k][0] * l / 36 / 17, sd[k][1] * l / 36 / 17, sd[k][2] * l / 36 / 17);
	}
	for (int i = 0; i < 28; i++) por_c[i] = argb(15, por_rgb[i * 3], por_rgb[i * 3 + 1], por_rgb[i * 3 + 2]);
	for (int i = 0; i < 3; i++) por_c[28 + i] = argb(15, ed[i][0], ed[i][1], ed[i][2]);
	for (int i = 2; i <= 600; i++) rec[i] = (int16_t)(((i < 16 ? 65536 : 262144) + i / 2) / i > 32767 ? 32767 : ((i < 16 ? 65536 : 262144) + i / 2) / i);
}
static int16_t m[3][3];                  /* columns: where x, y, z of the thing go; 1.14 */
static void turn(int a, int b, int c)    /* about z, then x, then y */
{
	int16_t sa = SIN(a), ca = COS(a), sb = SIN(b), cb = COS(b), sc = SIN(c), cc = COS(c);
	int16_t v[3][3] = { { ca, (int16_t)(MUL(sa, cb) >> 14), (int16_t)(MUL(sa, sb) >> 14) },
	                    { (int16_t)-sa, (int16_t)(MUL(ca, cb) >> 14), (int16_t)(MUL(ca, sb) >> 14) }, { 0, (int16_t)-sb, cb } };
	for (int i = 0; i < 3; i++) {
		m[i][0] = (int16_t)((MUL(v[i][0], cc) + MUL(v[i][2], sc)) >> 14);
		m[i][1] = v[i][1];
		m[i][2] = (int16_t)((MUL(v[i][2], cc) - MUL(v[i][0], sc)) >> 14);
	}
}
static const int16_t light[3] = { -7400, 10200, -10400 };       /* to the light, 1.14 */
static int lit(int32_t d)                /* 1.14 -> a step of the skin */
{
	int s = 7 + (int)(d >> 9) * 2 / 3;
	if (d > 14300) s += (int)(d - 14300) >> 8;
	return s < 0 ? 0 : s > SHADE ? SHADE : s;
}

/* ---------------------------------------------------------------- the torus: NU around, NV through */
#define NU 16
#define NV 10
#define BIG 128
#define SMALL 56
static pt_t tp[NU][NV], ts[NU][NV];
static int16_t tz[NU][NV];
static int no_shadow;
static int16_t rim[NV][2], rimn[NV][2];  /* a section: out, up; its faces' normals */
__attribute__((unused)) static void torus(int t)
{
	static uint8_t next[NU * NV], head[64];
	int16_t wv[NV][3], wl;
	turn(t * 3, t * 4 + 120, t * 2);
	wl = (int16_t)((MUL(m[2][0], light[0]) + MUL(m[2][1], light[1]) + MUL(m[2][2], light[2])) >> 14);
	for (int j = 0; j < NV; j++) for (int q = 0; q < 3; q++) wv[j][q] = (int16_t)(MUL(m[2][q], rim[j][1]) >> 14);
	int16_t ul[NU];
	for (int i = 0; i < NU; i++) {
		int16_t u[3], c = COS(i * (1024 / NU)), s = SIN(i * (1024 / NU));
		for (int q = 0; q < 3; q++) u[q] = (int16_t)((MUL(m[0][q], c) + MUL(m[1][q], s)) >> 14);
		int16_t c2 = COS(i * (1024 / NU) + 512 / NU), s2 = SIN(i * (1024 / NU) + 512 / NU);
		int32_t l = 0;
		for (int q = 0; q < 3; q++) l += MUL((MUL(m[0][q], c2) + MUL(m[1][q], s2)) >> 14, light[q]);
		ul[i] = (int16_t)(l >> 14);
		for (int j = 0; j < NV; j++) {
			int16_t o = rim[j][0], z = (int16_t)((MUL(u[2], o) >> 14) + wv[j][2]);
			tz[i][j] = z;
			project((int16_t)((MUL(u[0], o) >> 14) + wv[j][0]), (int16_t)((MUL(u[1], o) >> 14) + wv[j][1]), z, &tp[i][j], no_shadow ? 0 : &ts[i][j]);
		}
	}
	MARK(2);
	for (int i = 0; i < 64; i++) head[i] = 255;
	for (int i = 0; i < NU; i++) {
		int i2 = i + 1 == NU ? 0 : i + 1;
		for (int j = 0; j < NV; j++) {
			int j2 = j + 1 == NV ? 0 : j + 1;
			const pt_t *p[4] = { &tp[i][j], &tp[i2][j], &tp[i2][j2], &tp[i][j2] };
			/* the half the light sees throws the shadow; faces twice as long do for it */
			if (!(j & 1) && !no_shadow && MUL(ul[i], COS(j2 * 1024 / NV)) + MUL(wl, SIN(j2 * 1024 / NV)) > 0) {
				int j3 = j2 + 1 == NV ? 0 : j2 + 1;
				const pt_t *s[4] = { &ts[i][j], &ts[i2][j], &ts[i2][j3], &ts[i][j3] };
				cast(s);
			}
			if (side(p[0], p[1], p[2], p[3]) <= 0) continue;
			int b = (tz[i][j] + tz[i2][j2] + 400) >> 4 & 63;         /* -400..400 -> 0..50 */
			next[i * NV + j] = head[b]; head[b] = (uint8_t)(i * NV + j);
		}
	}
	MARK(3);
	for (int b = 63; b >= 0; b--)
		for (uint8_t k = head[b]; k != 255; k = next[k]) {
			int i = k / NV, j = k % NV, i2 = i + 1 == NU ? 0 : i + 1, j2 = j + 1 == NV ? 0 : j + 1;
			const pt_t *p[4] = { &tp[i][j], &tp[i2][j], &tp[i2][j2], &tp[i][j2] };
			quad(p, skin[(i >> 1 ^ j >> 1) & 1][lit((MUL(ul[i], rimn[j][0]) + MUL(wl, rimn[j][1])) >> 14)]);
		}
}

/* ---------------------------------------------------------------- the logo: Malvina OS's boot screen
 * Its LN turns are drawn beforehand, in the time the last bobs leave: the word from faces and walls, the portrait from
 * three flat layers with an edge. Then three windows show them: the word, the portrait, the shadow; not a pixel moves. */
#if defined TEST && !defined LN
#define LN 2
#elif !defined LN
#define LN 40
#endif
#define WORD_A 68                        /* the swing, 1024 a circle */
#define POR_A 115
#define WORD_UP -84
#define POR_UP 93
#define DEEP 13
static shot_t shots[3][LN];              /* the word, the shadow, the portrait */
static uint32_t mem, mem_end;
static int l_i, l_stage, l_k, l_n, l_w;  /* where the work is: the turn, the stage, .. */
static pt_t lp[2][L3_PTS], ls[2][L3_PTS];
static int16_t ss, cc;                   /* the turn's sine, cosine */
static uint8_t order[128];
static int16_t tab[3][256];

static int words, go;                    /* the portraits come first, the words when there is room for them */
void logo_mem(uint32_t at, uint32_t n) { if (!mem) { mem = at; mem_end = at + n; } go = 1; }
static uint32_t room(uint32_t n)
{
	n = (n + 63) & ~63u;
	if (mem_end - mem < n) return mv_vram_alloc(n);
	mem += n;
	return mem - n;
}
#define BAND 20
static int keep(shot_t *r, const box_t *b, int y)        /* lines of the working picture -> their own place; then wiped */
{
	uint32_t from = base + (uint32_t)MUL(b->y0 + y, STRIDE) + (uint32_t)b->x0 * 2;
	if (!y) {
		r->x = b->x0; r->y = b->y0; r->w = (int16_t)(b->x1 - b->x0); r->h = (int16_t)(b->y1 - b->y0);
		r->at = room((uint32_t)MUL(r->w * 2, r->h));
		if (!r->at) { r->w = 0; lost += 1000; }
	}
	int n = b->y1 - b->y0 - y, w = b->x1 - b->x0;
	if (n > BAND) n = BAND;
	blt_wait();
	BLT_W = (uint16_t)w; BLT_H = (uint16_t)n;
	if (r->w) {
		BLT_SRC = from; BLT_SSTRIDE = STRIDE; BLT_DST = r->at + (uint32_t)MUL(y, w * 2); BLT_DSTRIDE = (uint16_t)(w * 2);
		BLT_CMD = BLT_COPY; blt_wait();
	}
	BLT_COLOR = 0xFF000000; BLT_DST = from; BLT_DSTRIDE = STRIDE; BLT_CMD = BLT_FILL;
	return y + n < b->y1 - b->y0 ? y + n : 0;        /* 0: all of it */
}
static box_t lbox[2];
static const box_t nobox = { 800, 600, 0, 0 };
void logo_first(void)             /* a turn from its beginning, on a clean picture */
{
	if (!buf[0]) buf[0] = mv_vram_alloc(STRIDE * 600);
	skins();
	blt_wait();
	BLT_COLOR = 0xFF000000; BLT_DST = buf[0]; BLT_DSTRIDE = STRIDE; BLT_W = 800; BLT_H = 600; BLT_CMD = BLT_FILL;
	lbox[0] = lbox[1] = nobox;
	l_stage = words ? 1 : 8; l_k = 0;
}
static const uint8_t *por_line;
static inline void hline(uint32_t row, int x0, int x1, uint32_t c)
{
	blt_wait();
	BLT_COLOR = c; BLT_DST = row + (uint32_t)x0 * 2; BLT_W = (uint16_t)(x1 - x0); BLT_CMD = BLT_FILL;
}
int logo_step(void)                      /* a small piece of the work, at most ~25 lines of the screen; 0: all is done */
{
	const pt_t *p[12];
	if (l_i >= LN) {
		if (words || !go) return 0;
		words = 1; l_i = 0; l_stage = 1;
	}
	base = buf[0]; box = lbox;
	switch (l_stage) {
	case 0:
		logo_first();
		return 1;
	case 1: {                                        /* the turn */
		int a = ((2 * l_i - (LN - 1)) * WORD_A) / (LN - 1);
		ss = SIN(a); cc = COS(a);
		lbox[0] = lbox[1] = nobox; l_k = 0; l_stage = 2;
		return 1; }
	case 2:                                          /* the points */
		lift = WORD_UP; away = 0;
		for (int n = 6; n && l_k < l3_pts; n--, l_k++) {
			int16_t x = l3_pt[l_k].x, y = l3_pt[l_k].y, x1 = (int16_t)(MUL(x, cc) >> 14), z1 = (int16_t)(MUL(x, ss) >> 14);
			int16_t ex = (int16_t)(MUL(DEEP, ss) >> 14), ez = (int16_t)(MUL(DEEP, cc) >> 14);
			project((int16_t)(x1 - ex), y, (int16_t)(-z1 - ez), &lp[0][l_k], &ls[0][l_k]);
			project((int16_t)(x1 + ex), y, (int16_t)(-z1 + ez), &lp[1][l_k], &ls[1][l_k]);
		}
		if (l_k == l3_pts) { l_k = 0; l_stage = 3; }
		return 1;
	case 3: {                                        /* the shadow: the portrait's outline, both faces of the word */
		if (!l_k) {
			static const int16_t o[8][2] = { {-105,-55}, {-95,30}, {-50,110}, {45,108}, {88,55}, {105,-45}, {98,-112}, {-92,-112} };
			static pt_t t[8], u;
			box_t b = lbox[0];
			int16_t c = COS(((2 * l_i - (LN - 1)) * POR_A) / (LN - 1)), s = SIN(((2 * l_i - (LN - 1)) * POR_A) / (LN - 1));
			lift = POR_UP;
			for (int i = 0; i < 8; i++) project((int16_t)(MUL(o[i][0], c) >> 14), o[i][1], (int16_t)-(MUL(o[i][0], s) >> 14), &u, &t[i]);
			lbox[0] = b;
			int32_t a = side(&t[0], &t[2], &t[4], &t[6]);
			for (int i = 0; i < 8; i++) p[a > 0 ? i : 7 - i] = &t[i];
			if (a) poly(p, 8, shadow);
		}
		int i = l_k >> 1, k = l_k & 1, n = l3_piece[i + 1] - l3_piece[i];
		const int16_t *q = &l3_corner[l3_piece[i]];
		for (int j = 0; j < n; j++) p[j] = &ls[k][q[j]];
		int32_t a = side(p[0], p[1], p[n / 2], p[n / 2 + 1]);
		if (a < 0) for (int j = 0; j < n; j++) p[j] = &ls[k][q[n - 1 - j]];
		if (a) poly(p, n, shadow);
		if (++l_k == 2 * l3_letter[8].p1) { l_k = 0; l_stage = 4; }
		return 1; }
	case 4: {                                        /* a letter's walls seen, the far ones first; the far letters first */
		const letter_t *c = &l3_letter[l_n = ss > 0 ? l_k : 8 - l_k];
		int no = 0;
		for (int w = c->w0; w < c->w1; w++) {
			const wall_t *a = &l3_wall[w];
			if (side(&lp[0][a->a], &lp[1][a->a], &lp[1][a->b], &lp[0][a->b]) <= 0) continue;
			/* z = -x * sine */
			int x = l3_pt[a->a].x + l3_pt[a->b].x, i = no++;
			if (ss > 0) x = -x;
			for (; i; i--) {
				const wall_t *o = &l3_wall[c->w0 + order[i - 1]];
				int y = l3_pt[o->a].x + l3_pt[o->b].x;
				if (ss > 0) y = -y;
				if (y <= x) break;
				order[i] = order[i - 1];
			}
			order[i] = (uint8_t)(w - c->w0);
		}
		l_w = no; l_stage = 5;
		return 1; }
	case 5: {
		const letter_t *c = &l3_letter[l_n];
		for (int n = 2; n && l_w > 0; n--) {
			l_w--;                                   /* (l_w counts down, the order goes up) */
			const wall_t *a = &l3_wall[c->w0 + order[l_w]];
			p[0] = &lp[0][a->a]; p[1] = &lp[1][a->a]; p[2] = &lp[1][a->b]; p[3] = &lp[0][a->b];
			int32_t d = (MUL(MUL(a->nx, cc) >> 14, light[0]) + MUL(a->ny, light[1]) - MUL(MUL(a->nx, ss) >> 14, light[2])) >> 14;
			quad(p, side_c[c->c][lit(d)]);
		}
		if (l_w <= 0) { l_w = c->p0; l_stage = 6; }
		return 1; }
	case 6: {                                        /* its face */
		const letter_t *c = &l3_letter[l_n];
		for (int m1 = 2; m1 && l_w < c->p1; m1--, l_w++) {
			int n = l3_piece[l_w + 1] - l3_piece[l_w];
			for (int j = 0; j < n; j++) p[j] = &lp[0][l3_corner[l3_piece[l_w] + j]];
			poly(p, n, c->c ? argb(15, 6, 9, 14) : argb(15, 14, 14, 15));
		}
		if (l_w == c->p1) { l_stage = 4; if (++l_k == 9) { l_k = l_w = 0; l_stage = 7; } }
		return 1; }
	case 7: {
		int k = l_w;                             /* the word, then the shadow */
		l_k = keep(&shots[k][l_i], &lbox[k], l_k);
		if (!l_k && l_w++) { l_stage = 1; l_i++; }
		return 1; }
	case 8: {                                        /* the portrait's turn: where each column of each layer goes */
		int a = ((2 * l_i - (LN - 1)) * POR_A) / (LN - 1);
		static const int8_t z[3] = { 0, -18, -34 };
		ss = SIN(a); cc = COS(a);
		int lo = 800, hi = 0;
		for (int k = 0; k < 3; k++)
			for (int x = 0; x <= por_w; x++) {
				int v = (int)(((400L << 14) + MUL(x - por_w / 2, cc) + MUL(z[k], ss) + 8192) >> 14);
				tab[k][x] = (int16_t)v;
				if (v < lo) lo = v;
				if (v > hi) hi = v;
			}
		lbox[0].x0 = (int16_t)(lo - 14); lbox[0].x1 = (int16_t)(hi + 14);
		lbox[0].y0 = (int16_t)(HY - POR_UP - por_h / 2); lbox[0].y1 = (int16_t)(lbox[0].y0 + por_h);
		l_k = 0; l_stage = 9;
		return 1; }
	case 9: {                                        /* a line of it */
		uint32_t row = base + (uint32_t)MUL(lbox[0].y0 + l_k, STRIDE);
		int d = (int)(MUL(12, ss) >> 14);
		blt_wait();
		BLT_H = 1;
		for (int k = 0; k < 3; k++) {
			const int16_t *x = tab[k];
			por_line = &por_run[por_row[k * por_h + l_k]];
			while (*por_line != 255) {
				int n = por_line[1], at = x[*por_line];
				const uint8_t *q = por_line + 2;
				if (d) { int e = x[q[n * 2 - 2]]; hline(row, d < 0 ? at + d : at, d < 0 ? e : e + d, por_c[28 + k]); }
				for (; n; n--, q += 2) {
					int e = x[q[0]];
					if (e > at) { hline(row, at, e, por_c[q[1]]); at = e; }
				}
				por_line = q;
			}
		}
		if (++l_k == por_h) { l_k = 0; l_stage = 10; }
		return 1; }
	case 10:
		l_k = keep(&shots[2][l_i], &lbox[0], l_k);
		if (!l_k) { l_stage = 8; l_i++; }
		return 1;
	}
	return 0;
}
static int logo_len;
void show_shot(int n, const shot_t *r, int dx, int dy, int a)
{
	volatile hw_win_t *w = &VID_WIN[n];
	if (!a || !r->w) { w->ctrl = 0; return; }
	w->x = (int16_t)(r->x + dx); w->y = (int16_t)(r->y + dy); w->w = (uint16_t)r->w; w->h = (uint16_t)r->h;
	w->base = r->at; w->stride = (uint16_t)(r->w * 2); w->ctrl = WIN_EN | 2 << 1 | WIN_ALPHA(a);
}
const shot_t *portrait(int t)            /* the one that swings so at this moment */
{
	return &shots[2][((LN - 1) * (16384L + SIN(t * 4)) + 16384) >> 15];
}
void torus_small(int t)
{
	no_shadow = 1; away = 260; lift = 0; torus_at = (HY - 140) * STRIDE + 260 * 2;
	begin(); torus(t); end();
}
static void logo_show(int t)             /* in the blanking */
{
	int in = t < 60 ? 60 - t : 0, a = logo_len - 1 - t < FADE ? (logo_len - 1 - t) * 255 / FADE : 255;
	int w = (int)(((LN - 1) * (16384L + SIN(t * 4)) + 16384) >> 15), p = (int)(((LN - 1) * (16384L + SIN(t * 4 - 90)) + 16384) >> 15);
	int dy = SIN(t * 7) >> 12, over;
	shot_t f = shots[2][p], s = shots[1][w];
	show_shot(1, &shots[0][w], in * in / 4, dy, a);
	/* under an empty pixel of a window the compositor takes the next one as it is, black: no window may lie on another */
	over = f.y + f.h + 4 - (shots[0][w].y + dy);
	if (over > 0) f.h = (int16_t)(f.h - over);
	over = shots[0][w].y + shots[0][w].h + dy - s.y;
	if (over > 0) { s.y = (int16_t)(s.y + over); s.h = (int16_t)(s.h - over); s.at += (uint32_t)MUL(over, s.w * 2); }
	show_shot(2, &f, 0, -(in * in / 12) + (SIN(t * 7 + 300) >> 12), a);
	show_shot(3, &s, in * in / 4, 0, in ? 0 : t < 60 + 32 ? (t - 60) * a / 32 : a);
}

__attribute__((unused)) static int act(void (*draw)(int), int len)
{
	int t0 = now_t, t;
	while ((t = now_t - t0) < len) {
		int a = t < FADE ? t : len - 1 - t < FADE ? len - 1 - t : FADE;
		dark = a * 255 / FADE;
		away = (int16_t)((FADE - a) * (500 / FADE));     /* comes from afar, goes there */
		lift = (int16_t)(10 + (SIN(t * 8) >> 10));
		MARK(0); begin(); MARK(1); draw(t); end(); MARK(4);
		if (keys()) return 1;
#ifdef TEST
		if (pictures == 4) shot(90);
#endif
	}
	return 0;
}
void part_solid(void)
{
	while (floor_y < FLOOR_N) floor_line();
	tables5(); skins();
	for (int j = 0; j < NV; j++) {
		int a = j * 1024 / NV, b = a + 512 / NV;
		rim[j][0] = (int16_t)(BIG + (MUL(COS(a), SMALL) >> 14)); rim[j][1] = (int16_t)(MUL(SIN(a), SMALL) >> 14);
		rimn[j][0] = COS(b); rimn[j][1] = SIN(b);
	}
	blt_wait();
	BLT_COLOR = 0xFF000000; BLT_DSTRIDE = STRIDE; BLT_W = 800; BLT_H = 600;
	for (int i = 0; i < 3; i++) {
		if (!buf[i]) buf[i] = mv_vram_alloc(STRIDE * 600);
		if (!buf[i]) { VID_BACKCOL = 0xFF0000; lost += 100000; leave(); }
		BLT_DST = buf[i]; BLT_CMD = BLT_FILL; blt_wait();
		for (int k = 0; k < 2; k++) used[i][k] = (box_t){ 0, 0, 0, 0 };
	}
	front = 0; ready = -1; dark = 0;
	floor_pal(0);
	while (LINE_NOW != 602) ;
	start = SYS_FRAME; seen = 0; now_t = 0;
	pal256(pal);
	win(7, 0, 0, 800, 600, floor_at, 800, 1);
	win(1, 0, 0, 800, 600, buf[0], STRIDE, 0);
	mv_irq_set(MV_IRQ_VBL, vbl);
	mv_irq_restore(0x2000);
#if !defined TEST || PART == 7
	music_part(SONG_TORUS);
	act(torus, TOR_T);
#endif
#ifdef TEST
	printf("3d: torus, %d pictures in %d frames; clocks of the last: wipe %lu, points %lu, shadow %lu, faces %lu\n", pictures, now_t, us[1], us[2], us[3], us[4]);
#endif
	pictures = 0; int t0 = now_t, later = 0; (void)t0;
#if !defined TEST || PART == 8
	dark = 0; go = 1;
	VID_WIN[1].ctrl = 0;
	if (l_stage) logo_first();               /* the torus used the working picture: the turn begun starts again */
	later = now_t;
#ifdef TEST                              /* the steps' longest, by stage: lines of the screen */
	static unsigned long most[11], sum[11];
	for (;;) {
		int st = l_i >= LN ? 1 : l_stage, on;
		uint32_t t1 = SYS_US;
		on = logo_step();
		blt_wait();
		t1 = SYS_US - t1; sum[st] += t1;
		if (t1 > most[st]) most[st] = t1;
		if (!on) break;
	}
	for (int i = 0; i < 11; i++) printf("3d: logo stage %d: at most %lu lines, all %lu\n", i, most[i] * 10 / 264, sum[i] * 10 / 264);
#else
	while (logo_step()) if (keys()) goto out;
#endif
	later = now_t - later; (void)later;
	blt_wait();
	win(1, 0, 0, 0, 0, 0, 0, 0); win(2, 0, 0, 0, 0, 0, 0, 0); win(3, 0, 0, 0, 0, 0, 0, 0);
	music_part(SONG_LOGO);
	logo_len = LOGO_T; logo_t = 0;
	while (logo_t < LOGO_T) {
		if (!greet_step()) finale_ready();
		if (keys()) break;
#ifdef TEST
		if (logo_t == LOGO_T - 2) { shot(91); while (logo_t < LOGO_T) ; }
#endif
	}
#ifndef TEST
out:
#endif
#endif
#if !defined TEST || PART == 9
	logo_t = -1; dark = 0;
	finale();
#endif
	mv_irq_disable(); mv_irq_set(MV_IRQ_VBL, 0);
#ifdef TEST
	printf("3d: logo, %d frames, %d of them waited for, %d blankings missed\n", now_t - t0, later, skipped);
#endif
	blt_wait();
	lost += (uint32_t)skipped;
	for (int i = 0; i < VID_NWIN; i++) VID_WIN[i].ctrl = 0;
}
