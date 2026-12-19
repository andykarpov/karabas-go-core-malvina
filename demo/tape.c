/* Part 1: a Spectrum screen loads "from tape". One pulse of the tape = a whole number of screen lines; the border's
 * colour and the sound are the same level: what you see is what you hear. The pulses, the samples and the picture's
 * bytes are all done line by line (tape_run.S); nothing here waits for anything but the beam. */
#include <stdio.h>
#include "demo.h"

#define X0 144
#define Y0 108
#define ZX(c) (2 + (c))                  /* palette: 1 the border, 2..17 the Spectrum's 16 colours */
#ifndef SKIP
#define SKIP 0                           /* test builds: bytes there already */
#endif
typedef struct {                         /* tape_run.S knows the places */
	uint32_t paper, flip;            /* the cell being drawn: 4 pixels of paper, paper ^ ink */
	uint32_t border, sample;
	uint32_t at;                     /* CPU address in VRAM */
	const uint8_t *bits;
	uint16_t left, acc, last;        /* steps of the cell; samples' remainder; LINE */
	uint32_t lost;
} __attribute__((packed, aligned(2))) tape_t;
void tape_run(tape_t *t, int lines);
uint32_t tape_mask[16][2];               /* 4 bits -> 8 doubled pixels */
static tape_t t;
static uint32_t scr, back;               /* VRAM: the screen 512 x 384 CLUT8, a line for the border */
static uint32_t zxrgb[16];

static void level(int v) { t.sample = (uint32_t)(uint16_t)v << 16 | (uint16_t)v; }
static void start(void)                  /* the line known, a little sound ahead */
{
	while (LINE_NOW != 0) ;
	SND_CTRL = SND_FLUSH;
	for (int i = 0; i < 128; i++) SND_DATA = 0;
	SND_CTRL = SND_PLAY;
	t.last = VID_LINE;
}
#ifdef TEST
#define SHOT(k) { shot(k); t.last = VID_LINE; }          /* its printf takes lines: not counted */
#else
#define SHOT(k) {}                       /* a statement of its own: "if (..) SHOT(3)" must not take what follows */
#endif

/* ---- the picture: a byte = 8 x 2 pixels, an attribute = the cell again in its colours */
static uint32_t four(int c) { uint32_t v = (uint32_t)ZX(c); v |= v << 8; return v | v << 16; }
static uint32_t quad[16];
static void cell(uint32_t at, const uint8_t *bits, int paper, int ink, int rows)
{
	t.at = VRAM(at); t.bits = bits;
	t.paper = quad[paper]; t.flip = quad[paper] ^ quad[ink];
	t.left = (uint16_t)(rows * 4);
}
/* byte n of the 6912: in two halves, each fits between two pulses */
static uint32_t rows[192 + 24];          /* n / 32 -> the address of its first pixel */
static uint32_t in_at;
static const uint8_t *in_bits;
static inline void byte_where(unsigned n)
{
	in_at = rows[n >> 5] + (n & 31) * 16;
	if (n < 6144) in_bits = art_zx + n;
	else { unsigned c = n - 6144; in_bits = art_zx + (c & 255) + ((c >> 8) << 11); }
}
static inline void byte_go(unsigned n)
{
	t.at = in_at; t.bits = in_bits;
	if (n < 6144) { t.paper = quad[7]; t.flip = quad[7] ^ quad[0]; t.left = 4; return; }
	unsigned a = art_zx[n];
	const uint32_t *q = a & 64 ? quad + 8 : quad;
	uint32_t p = q[a >> 3 & 7];
	t.paper = p; t.flip = p ^ q[a & 7]; t.left = 32;
}

/* ---- the tape */
static int up;
static void pulse(int lines, uint32_t c0, uint32_t c1)
{
	up = !up;
	t.border = up ? c0 : c1;
	t.sample = up ? 0x05DC05DCu : 0xFA24FA24u;       /* +-1500: quiet, the music is the loud one */
	tape_run(&t, lines);
}
static void pilot(int pulses)            /* 24 lines = 634 us: the Spectrum's 2168 T = 619 us */
{
	while (pulses--) pulse(24, zxrgb[2], zxrgb[5]);
	pulse(7, zxrgb[2], zxrgb[5]); pulse(8, zxrgb[2], zxrgb[5]);
}
#define BIT1 6                           /* lines; three times the Spectrum's speed: 14 s, not 43 */
static void tape_bytes(const uint8_t *d, unsigned n, unsigned end, int draw)   /* bytes n..end-1; a step for the whole run: no calls at a byte's edge */
{
	unsigned b = 0x80, v = d[n];
	for (;;) {
		int k = v & b ? BIT1 : BIT1 / 2;
		pulse(k, zxrgb[1], zxrgb[6]);
		if (draw) { if (b == 0x80) byte_where(n); else if (b == 0x40) byte_go(n); }
		pulse(k, zxrgb[1], zxrgb[6]);
		if (!(b >>= 1)) { b = 0x80; if (++n == end) return; v = d[n]; }
	}
}
static void quiet(int lines, uint32_t c) { level(0); t.border = c; tape_run(&t, lines); }
static void frames(int n) { while (n--) quiet(V_LINES, t.border); }

static void say(int cx, int cy, const char *s)
{
	for (; *s; s++, cx++)
		for (int r = 0; r < 8; r++) {
			cell(scr + (uint32_t)(cy * 8 + r) * 1024 + (uint32_t)cx * 16, art_font8 + *s * 8 + r, 7, 0, 1);
			tape_run(&t, 4);
		}
}

/* ---- the crash: the screen falls apart in six strips, noise on the border and in the sound */
static void fall(void)
{
	static const uint8_t lag[6] = { 30, 24, 18, 12, 6, 0 };
	int y[6], v[6];
	uint32_t r = 0x1234567;
	for (int i = 0; i < 6; i++) { y[i] = (Y0 + i * 64) * 16; v[i] = 0; }
	for (int f = 0; f < 75; f++) {
		int vol = f < 60 ? (60 - f) * 33 : 0;
		if (f == 34) SHOT(3)
		for (int g = 0; g < V_LINES / 4; g++) {
			r = r << 1 ^ (r & 0x80000000u ? 0x04C11DB7u : 0);
			level(r & 1 ? vol : -vol);
			t.border = f < 50 ? zxrgb[r >> 3 & 7] : 0;
			tape_run(&t, 4);
			int s = (LINE_NOW - 600) >> 2;          /* the registers: in the blanking, a strip every 4 lines */
			if (s < 0 || s > 5) continue;
			if (f > lag[s]) { v[s] += 14; y[s] += v[s]; }
			VID_WIN[s].x = (int16_t)(f < 50 ? X0 - 8 + (int)(r >> 8 & 15) : X0);
			VID_WIN[s].y = (int16_t)(y[s] >> 4);
			if (y[s] >= 600 * 16) VID_WIN[s].ctrl = 0;
		}
	}
}

void part_tape(void)
{
	for (int c = 0; c < 16; c++) {
		uint32_t v = c & 8 ? 0xFF : 0xD0;
		zxrgb[c] = (c & 2 ? v << 16 : 0) | (c & 4 ? v << 8 : 0) | (c & 1 ? v : 0);
		VID_PALETTE[ZX(c)] = zxrgb[c];
		quad[c] = four(c);
	}
	for (int n = 0; n < 16; n++)
		for (int b = 0; b < 4; b++) if (n & 8 >> b) tape_mask[n][b >> 1] |= b & 1 ? 0x0000FFFFu : 0xFFFF0000u;
	scr = mv_vram_alloc(512 * 384);
	back = mv_vram_alloc(800);
	vram_at(scr);
	for (unsigned k = 0; k < 192; k++) rows[k] = VRAM(scr + ((k & 0xC0) | (k >> 3 & 7) | (k << 3 & 0x38)) * 1024);
	for (unsigned k = 0; k < 24; k++) rows[192 + k] = VRAM(scr + k * 8192);
	for (int i = 0; i < 200; i++) *(volatile uint32_t *)VRAM(back + (uint32_t)i * 4) = 0x01010101;
	for (uint32_t i = 0; i < 512 * 384; i += 4) *(volatile uint32_t *)VRAM(scr + i) = quad[7];
	VID_PALETTE[1] = t.border = zxrgb[7];
	while (LINE_NOW != 602) ;
	win(6, X0, Y0, 512, 384, scr, 512, 1);
	win(7, 0, 0, 800, 600, back, 0, 1);      /* the border: one line of pixels, stride 0 */
	for (unsigned n = 0; n + 1 <= SKIP; n++) { byte_where(n); byte_go(n); t.last = VID_LINE; tape_run(&t, t.left); }
	start();
	t.lost = 0;
	if (!SKIP) {
		frames(40);
		pilot(1400);                     /* the header */
		tape_bytes(art_font8 + 'A' * 8, 0, 19, 0);
		quiet(V_LINES / 2, zxrgb[7]);
		say(0, 1, "Bytes: MALVINA");
		frames(30);
		pilot(1100);
	}
#ifdef TEST
	tape_bytes(art_zx, SKIP, SKIP + 24, 1); SHOT(1)
	tape_bytes(art_zx, SKIP + 24, 6500, 1); SHOT(4)
	tape_bytes(art_zx, 6500, 6912, 1);
	printf("tape: lines lost in the data %lu\n", (unsigned long)t.lost); t.last = VID_LINE;
#else
	tape_bytes(art_zx, 0, 6912, 1);
#endif
	tape_run(&t, 33);                        /* (the last cell) */
	quiet(V_LINES, zxrgb[7]);
	say(0, 23, "R Tape loading error, 0:1       ");
	frames(SKIP ? 2 : 90);
	SHOT(2)
	frames(1);
	while (LINE_NOW != 602) tape_run(&t, 1);
	for (int i = 0; i < 6; i++) win(i, X0, Y0 + i * 64, 512, 64, scr + (uint32_t)i * 32768, 512, 1);
	win(6, 0, 0, 0, 0, 0, 0, 0);
	t.last = VID_LINE;
	fall();
	quiet(V_LINES / 2, 0);
	SND_CTRL = SND_FLUSH;
	lost += t.lost;
#ifdef TEST
	printf("tape: lines lost %lu\n", (unsigned long)t.lost);
#endif
}
