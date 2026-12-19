/* Part 3: the whole screen moves by its palette alone. Not a pixel is written here: gen.c made the two pictures while
 * part 2 was on. The plasma: 16 colours of its own on each line, the window sails over a larger picture. The tunnel:
 * a map of depth x angle, 256 new colours in each blanking, the far end under a half-transparent shade. */
#include "demo.h"
#include "part3.h"
#include "art/song.h"

#define CLUT(a) (WIN_EN | WIN_CLUT8 | WIN_ALPHA(a))
#ifdef TEST
#define PLASMA_T 8
#define TUNNEL_T 8
#define FADE 2
#else
#define PLASMA_T PLASMA_FRAMES
#define TUNNEL_T TUNNEL_FRAMES
#define FADE 40
#endif

static const uint32_t *lines[2][600];
static const uint32_t **lp;
static uint16_t ph[128];                 /* a shift 0..127 -> the place of its 16 colours in a tint */
static const uint8_t *w1, *w2, *w3;
static uint8_t wav1[256 + 600], wav2[256 + 600], tint[256 + 600];
static int yy; static uint8_t turn;

static void p_step(void)                 /* a line of the next frame: where its colours are */
{
	int y = yy++;
	uint8_t p = (uint8_t)(w1[y] + w2[y] + turn) & 127;
	*lp++ = (const uint32_t *)((const uint8_t *)hue_tab + ((uint32_t)w3[y] << 10) + ph[p]);
}
static void p_aim(int t)
{
	yy = 0; turn = (uint8_t)(t * 2);
	w1 = wav1 + (t & 255); w2 = wav2 + (-(t * 3) & 255); w3 = tint + (t / 2 & 255);
}
static int dim(int t, int all)           /* 0..255: in, then out */
{
	int a = t < FADE ? t : all - 1 - t < FADE ? all - 1 - t : FADE;
	return a * 255 / FADE;
}
void part_plasma(void)
{
	for (int i = 0; i < 128; i++) ph[i] = (uint16_t)((i & 7) * 128 + (i >> 3) * 4);
	for (int i = 0; i < 856; i++) { wav1[i] = sm[i & 255] >> 1; wav2[i] = sm[(i * 2) & 255] >> 2; tint[i] = sm[(i + 64) & 255] >> 2; }
	lp = lines[0]; p_aim(0);
	for (int i = 0; i < 600; i++) p_step();
	while (LINE_NOW != 602) ;
	for (int i = 0; i < VID_NWIN - 1; i++) VID_WIN[i].ctrl = 0;
	win(7, 0, 0, 800, 600, plasma_at, PW, 1);
	VID_WIN[7].ctrl = CLUT(0);
	music_part(SONG_PLASMA);
	for (int t = 0; t < PLASMA_T; t++) {
		lp = lines[~t & 1]; p_aim(t + 1);
		lost += beam16(lines[t & 1], p_step);
		int ox = 80 + wave[(t / 2 + 64) & 255] * 2, oy = 60 + wave[(t / 3) & 255] * 3 / 2;
		VID_WIN[7].base = plasma_at + (uint32_t)line_t[oy] + (uint32_t)(ox & ~1);
		VID_WIN[7].ctrl = CLUT(dim(t + 1, PLASMA_T));
		music();
		if (keys()) break;
#ifdef TEST
		if (LINE_NOW < 598 || LINE_NOW > 624) lost++;
		if (t == 5) shot(50);
#endif
	}
	VID_WIN[7].ctrl = 0;
}

static uint32_t pal[256];
static void t_pal(int d, int a)          /* the map's 16 x 16 cells look at the texture: depth d, turn a */
{
	uint32_t *p = pal;
	for (int i = 0; i < 16; i++) {
		const uint32_t *r = tex[(i * 8 + d) & 127];
		for (int k = 0, x = a & 127; k < 16; k++, x = (x + 8) & 127) *p++ = r[x];
	}
}
void part_tunnel(void)
{
	int d = 0;
	uint32_t was = 0;
	t_pal(0, 0);
	for (int t = 0; t < TUNNEL_T; t++) {
		while (LINE_NOW < 600) ;
		while (LINE_NOW != 600) ;
		uint32_t f = SYS_FRAME;
		if (t && f - was != 1) lost++;           /* the frame's work took longer than the frame */
		was = f;
		pal256(pal);
		/* a slit opens, and closes at the end; the tunnel's end sways */
		int h = dim(t, TUNNEL_T) * 76 >> 6, y0 = 300 - h;
		if (h > 300) h = 300;
		if (y0 < 0) y0 = 0;
		int ox = (80 + wave[(t + 64) & 255] * 2) & ~1, oy = 60 + wave[(t * 3 / 4) & 255] * 3 / 2;
		int sx = PW / 2 - ox - SHW / 2, sy = PH / 2 - oy - SHH / 2, top = sy < y0 ? y0 : sy, end = sy + SHH > 300 + h ? 300 + h : sy + SHH;
		win(7, 0, y0, 800, h * 2, tunnel_at + (uint32_t)line_t[oy + y0] + (uint32_t)ox, PW, h > 0);
		win(6, sx, top, SHW, end - top, shade_at + (uint32_t)line_s[top - sy], SHW * 2, 0);
		VID_WIN[6].ctrl = h > 0 && end > top ? WIN_EN | 2 << 1 | WIN_ALPHA(255) : 0;
		if (LINE_NOW < 600 || LINE_NOW > 625) lost++;
		if (t) music(); else music_part(SONG_TUNNEL);
		d += 2 + (sm[t / 2 & 255] >> 6);
		t_pal(d, wave[(t / 2) & 255] * 3 + t / 2);
#ifndef TEST
		bobs_step();                             /* (at most ~100 lines, and the tunnel needs no more than the blanking) */
#endif
		if (keys()) break;
#ifdef TEST
		if (t == 5) { shot(60); while (LINE_NOW >= 600) ; }
#endif
	}
	VID_WIN[7].ctrl = VID_WIN[6].ctrl = 0;
}
