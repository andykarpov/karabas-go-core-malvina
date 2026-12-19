/* Part 3's pictures and tables, made in the lines part 2 leaves free: gen_job is one step of ~400 clocks, it moves
 * itself on. Nothing here waits. The same file built on the PC (tests/genhost.c) gives the same bytes: TG68K in
 * Verilator is too slow to make them. */
#include "demo.h"
#include "part3.h"

extern const uint16_t tun_d[], tun_a[];
uint32_t plasma_at, tunnel_at, shade_at;
uint32_t hue_tab[64][8][32];             /* a tint, an eighth of a colour step, 16 colours twice */
uint32_t tex[128][128];                  /* depth, angle */
uint8_t sm[256];
int8_t wave[256];
int32_t line_t[PH], line_s[SHH];
int gen_ready;
void (*gen_job)(void);

static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
static uint32_t by16[4][4];              /* bayer, in 1 / 65536 of a cell */
static uint16_t sqx[PW], sqy[PH];
static uint8_t fx[PW], fy[PH], rings[1400], dark[256];
static uint16_t gx, gy, gk;
static volatile uint16_t *gp;
static uint32_t v_d, v_a;                /* the map at the pixel: cells << 16 */
static int32_t s_d, s_a;

static unsigned root(uint32_t v) { uint32_t r = 0; for (uint32_t b = 1u << 15; b; b >>= 1) if ((r | b) * (r | b) <= v) r |= b; return r; }

static void g_row(void), g_plasma(void), g_tunnel(void), g_tun_put(void), g_tun_d(void), g_tun_a(void), g_shade(void), g_sh_put(void), g_hue(void), g_tex(void);
static void g_end(void) {}

void tables(void)                        /* the smooth waves every part uses */
{
	for (int i = 0; i < 256; i++) { int t = i < 128 ? i * 2 : 511 - i * 2; sm[i] = (uint8_t)(t * t / 255 * (765 - 2 * t) / 255); }
	for (int i = 0; i < 256; i++) wave[i] = (int8_t)((sm[i] - 127) * 40 / 128);
}
static uint32_t whole(uint32_t n)        /* not over the edge of the CPU's 4 MB window */
{
	uint32_t a = mv_vram_alloc(n);
	return (a ^ (a + n - 1)) >> 22 ? mv_vram_alloc(n) : a;
}
void gen_start(void)
{
	plasma_at = whole((uint32_t)PW * PH); tunnel_at = whole((uint32_t)PW * PH); shade_at = whole((uint32_t)SHW * SHH * 2);
	for (int x = 0; x < PW; x++) { int32_t d = x - 330; sqx[x] = (uint16_t)((d * d) >> 4); fx[x] = (uint8_t)((sm[(x * 3 / 8) & 255] * 3) >> 2); }
	for (int y = 0; y < PH; y++) { int32_t d = y - 270; sqy[y] = (uint16_t)((d * d) >> 4); fy[y] = (uint8_t)((sm[(y / 2 + 60) & 255] * 3) >> 2); }
	for (int i = 0; i < 16; i++) by16[i >> 2][i & 3] = (uint32_t)bayer[i >> 2][i & 3] << 12;
	for (int i = 0; i < 1400; i++) { unsigned r = root((uint32_t)i * 512); rings[i] = (uint8_t)(r / 2 + sm[(r * 3 / 4) & 255] / 2); }
	for (int i = 0; i < 256; i++) {          /* black at the far end, nothing at 256 pixels from the centre */
		int r = i ? 4800 / i : 4800, a = (256 - r) * 255 / 205;
		dark[i] = (uint8_t)(a < 0 ? 0 : a > 240 ? 240 : a);
	}
	for (int y = 0; y < PH; y++) line_t[y] = (int32_t)y * PW;
	for (int y = 0; y < SHH; y++) line_s[y] = (int32_t)y * SHW * 2;
	gen_ready = 0; gx = gy = gk = 0; gen_job = g_row;
}
#ifdef TEST
#define CUT(next) if (gy == 1 && gx >= 200) { gx = gy = gk = 0; gen_job = next; return; }  /* a taste of each: are its steps short enough? */
#define GCUT(n) 4
#else
#define CUT(next)
#define GCUT(n) (n)
#endif

static uint8_t rf; static uint16_t rq; static const uint8_t *rb;
static void g_row(void)
{
	uint32_t a = plasma_at + (uint32_t)gy * PW;
	vram_at(a); gp = (volatile uint16_t *)VRAM(a);
	rf = fy[gy]; rq = sqy[gy]; rb = bayer[gy & 3];
	gx = 0; gen_job = g_plasma;
}
static void g_plasma(void)               /* two pixels: the sum of the waves, dithered to 16 */
{
	uint16_t x = gx;
	const uint8_t *b = rb + (x & 2);
	uint8_t p = (uint8_t)(fx[x] + rf + rings[(uint16_t)(sqx[x] + rq) >> 5] + b[0]);
	uint8_t q = (uint8_t)(fx[x + 1] + rf + rings[(uint16_t)(sqx[x + 1] + rq) >> 5] + b[1]);
	*gp++ = (uint16_t)(((p & 0xF0) << 4 | q >> 4) + 0x0101);
	gx = x + 2;
	CUT(g_tun_d)
	if (gx == PW) { gen_job = g_row; if (++gy == PH) { gx = gy = gk = 0; gen_job = g_tun_d; } }
}

/* the tunnel and its shade: a quarter, 8 pixels from two points of the map, each pixel put in four places */
static void between(const uint16_t *g, uint32_t *v, int32_t *s)
{
	uint16_t f = gy & 7, e = (uint16_t)(8 - f);
	uint32_t l = (uint32_t)g[0] * e + (uint32_t)g[61] * f, r = (uint32_t)g[1] * e + (uint32_t)g[62] * f;
	*v = l << 5; *s = (int32_t)(r - l) * 4;
}
static const uint16_t *cellp;            /* the map's point left of the pixel */
static void g_tun_d(void)
{
	if (!gx) cellp = tun_d + (gy >> 3) * 61;
	between(cellp, &v_d, &s_d); gen_job = g_tun_a;
}
static void g_rows(void);
static void g_tun_a(void)
{
	between(cellp + (tun_a - tun_d), &v_a, &s_a); cellp++;
	gen_job = gk ? g_shade : g_tunnel;
	if (gx) return;
	gen_job = g_rows;
}
static volatile uint8_t *p_dn, *p_up;    /* the rows below and above the centre: their middles */
static const uint32_t *db, *dc;          /* the dither of the row: for the depth, for the angle */
static const uint8_t *dk;                /* and for the shade */
static void g_rows(void)                 /* a row begins: where it is */
{
	uint32_t a = gk ? shade_at : tunnel_at;
	vram_at(a);
	db = by16[gy & 3]; dc = by16[(gy + 1) & 3]; dk = bayer[(gy + 1) & 3];
	p_dn = (volatile uint8_t *)VRAM(a) + (gk ? line_s[SHH / 2 + gy] + SHW : line_t[PH / 2 + gy] + PW / 2);
	p_up = (volatile uint8_t *)VRAM(a) + (gk ? line_s[SHH / 2 - 1 - gy] + SHW : line_t[PH / 2 - 1 - gy] + PW / 2);
	gen_job = gk ? g_shade : g_tunnel;
}
static uint16_t two;                     /* the two pixels made by one step, put by the next */
#define AT(v, b) ((uint16_t)(((v) + (b)) >> 16))         /* the cell, dithered */
static void g_tunnel(void)
{
	uint16_t k = gx & 2, i, j;
	uint32_t d = v_d, a = v_a;
	i = (uint16_t)(AT(d, db[k]) << 4) | (AT(a, dc[k ^ 2]) & 15);
	d += (uint32_t)s_d; a += (uint32_t)s_a;
	j = (uint16_t)(AT(d, db[k + 1]) << 4) | (AT(a, dc[(k ^ 2) + 1]) & 15);
	v_d = d + (uint32_t)s_d; v_a = a + (uint32_t)s_a;
	two = (uint16_t)(i << 8 | (uint8_t)j);
	gen_job = g_tun_put;
}
static void g_tun_put(void)
{
	uint16_t x = gx, w = two, n = (w & 0xF0F0) | ((0x1010 - (w & 0x0F0F)) & 0x0F0F);    /* n: the angle the other way, 16 - a */
	*(volatile uint16_t *)(p_dn + x) = w;
	*(volatile uint16_t *)(p_up + x) = n;
	*(volatile uint16_t *)(p_dn - x - 2) = (uint16_t)(n << 8 | n >> 8);
	*(volatile uint16_t *)(p_up - x - 2) = (uint16_t)(w << 8 | w >> 8);
	gx = x + 2; gen_job = g_tunnel;
	CUT((gk = 1, g_tun_d))
	if (gx & 7) return;
	gen_job = g_tun_d;
	if (gx == PW / 2) { gx = 0; if (++gy == PH / 2) { gy = 0; gk = 1; } }
}
static uint32_t w_sh, m_sh;
static const uint16_t sh1[16] = { 0, 0x1000, 0x2000, 0x3000, 0x4000, 0x5000, 0x6000, 0x7000, 0x8000, 0x9000, 0xA000, 0xB000, 0xC000, 0xD000, 0xE000, 0xF000 };
static void g_shade(void)
{
	uint16_t k = gx & 2, i, j;
	uint32_t d = v_d;
	i = (uint16_t)(dark[(uint8_t)AT(d, db[k])] + dk[k ^ 2]) >> 4;
	d += (uint32_t)s_d;
	j = (uint16_t)(dark[(uint8_t)AT(d, db[k + 1])] + dk[(k ^ 2) + 1]) >> 4;
	v_d = d + (uint32_t)s_d;
	i = sh1[i]; j = sh1[j];
	w_sh = (uint32_t)i << 16 | j; m_sh = (uint32_t)j << 16 | i;
	gen_job = g_sh_put;
}
static void g_sh_put(void)
{
	uint16_t x = (uint16_t)(gx * 2);
	uint32_t w = w_sh, m = m_sh;
	*(volatile uint32_t *)(p_dn + x) = w;
	*(volatile uint32_t *)(p_up + x) = w;
	*(volatile uint32_t *)(p_dn - x - 4) = m;
	*(volatile uint32_t *)(p_up - x - 4) = m;
	gx += 2; gen_job = g_shade;
	CUT(g_hue)
	if (gx & 7) return;
	gen_job = g_tun_d;
	if (gx == SHW / 2) { gx = 0; if (++gy == SHH / 2) { gy = gk = 0; gen_job = g_hue; } }
}
static uint16_t c_r, c_g, c_b;           /* a colour made by one step, put by the next */
static void g_hue_put(void), g_tex_put(void);
static void g_hue(void)                  /* tint gy, colour gx of 128 */
{
	uint8_t h = (uint8_t)(gy * 4), p = (uint8_t)(gx * 2);
	uint16_t a = sm[(uint8_t)(p + h)], b = sm[(uint8_t)(p + 96 - h)], c = sm[(uint8_t)(p * 2 + h)];
	c_r = a;
	c_g = (uint16_t)(b * (uint16_t)(256 - (a >> 1))) >> 8;
	c_b = 40 + ((uint16_t)((uint16_t)(c + sm[(uint8_t)(p + 170)]) * 27) >> 6);
	gen_job = g_hue_put;
}
static void g_hue_put(void)
{
	uint32_t *t = &hue_tab[gy][gx & 7][gx >> 3];
	t[0] = t[16] = (uint32_t)c_r << 16 | (uint16_t)(c_g << 8 | c_b);
	gen_job = g_hue;
	if (++gx == 128) { gx = 0; if (++gy == GCUT(64)) { gy = 0; gen_job = g_tex; } }
}
static void g_tex(void)                  /* gy the depth, gx the angle: a spiral, rings, a light */
{
	uint8_t d = (uint8_t)(gy * 2), a = (uint8_t)(gx * 2);
	uint16_t s = sm[(uint8_t)(d + a)], r = sm[(uint8_t)(d * 2)], l = sm[(uint8_t)(a * 2 - d)];
	uint16_t hi = s > 200 ? (s - 200) * 3 : 0;
	c_r = ((uint16_t)(s * r) >> 8) + hi; c_g = ((uint16_t)(l * r) >> 9) + hi; c_b = 50 + (s * 3 >> 2) + hi;
	gen_job = g_tex_put;
}
static void g_tex_put(void)
{
	uint16_t r = c_r > 255 ? 255 : c_r, e = c_g > 255 ? 255 : c_g, b = c_b > 255 ? 255 : c_b;
	tex[gy][gx] = (uint32_t)r << 16 | (uint16_t)(e << 8 | b);
	gen_job = g_tex;
	if (++gx == 128) { gx = 0; if (++gy == GCUT(128)) { gen_ready = 1; gen_job = g_end; } }
}
