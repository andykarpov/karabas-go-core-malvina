/* Shick, part 2 (Shock Megademo: "MAY A LITTLE CHALLENGE..."): bars over the whole screen run up, a disc with a lightning and
 * the frame of a box show other bars, as if they were of glass; in the box a line of text jumps.
 *
 * The picture is one window of 16 colours and never changes: beam16() gives all 16 anew for each line. A record of 16 is
 * the bar behind, the bar in the glass and white, mixed (p2_glass); both bars run together, so a record belongs to a line of
 * the bars, and to move them is to begin RUN records further on. The rest of each line sends the music. On a snare the
 * glass flashes: the same records, whiter. */
#include <stdio.h>
#include "mega.h"
#include "part2.h"

#define RUN 4                                /* the original: 2 lines fifty times a second; its disc is 133 lines high, ours 342: 4.3 */
#define WAIT 398                             /* the first letter comes 3.36 s after the music, as there */
#define SHIFT 190                            /* how far the bars in the glass are from those behind */
#define FLASH 4
#define LINE_W (LINE_PX + IN_W + 8)

static uint32_t rec[FLASH][BARS][16];
static const uint32_t *lines[FLASH][BARS + 600];

static void records(int f)
{
	for (int y = 0; y < BARS; y++) {
		uint32_t a = p2_bar[y], b = mix(p2_bar[(y + SHIFT) % BARS], 0xFFFFFF, f * 62);
		for (int i = 0; i < 16; i++) {
			const uint8_t *g = p2_glass[i];
			uint32_t c = 0;
			for (int s = 16; s >= 0; s -= 8) {
				uint16_t v = (uint16_t)(((uint16_t)(a >> s & 255) * g[0] + (uint16_t)(b >> s & 255) * g[1]) >> 8) + g[2];
				c = c << 8 | (v > 255 ? 255 : v);
			}
			rec[f][y][i] = c;
		}
	}
	for (int y = 0; y < BARS + 600; y++) lines[f][y] = rec[f][y % BARS];
}
static void write_line(uint32_t at, uint32_t stride, const letter2_t *t, const uint16_t (*ink)[16])
{
	for (; t->x != 0xFFFF; t++) glyph(at + (uint32_t)(t->x + 4) * 2, stride, p2_glyph + p2_gofs[t->g], p2_gw[t->g], GH2, ink);
}
static void step(void) { song_poll(); }
static uint16_t ink[GH2][16];
void loader(int part)                        /* the original's loader says a word: here it stays while the part is made */
{
	for (int y = 0; y < GH2; y++)
		for (int l = 1; l < 16; l++) ink[y][l] = l < 8 ? argb4(0, l * 15 / 7) : argb4(mix(0, mix(0xFFFFFF, 0x8FE4FF, y < 8 ? 0 : y > 28 ? 256 : (y - 8) * 13), (l - 8) * 256 / 7), 15);
	int n = 0, i = 0;
	for (const say_t *s = p2_say; s->part; s++) n += s->part == part;
	for (const say_t *s = p2_say; s->part; s++) {
		if (s->part != part) continue;
		uint32_t at = whole(2048 * GH2);
		blt_wait();
		BLT_COLOR = 0xFF000000; BLT_DST = at; BLT_DSTRIDE = 2048; BLT_W = 1024; BLT_H = GH2; BLT_CMD = BLT_FILL; blt_wait();
		write_line(at, 2048, s->t, ink);
		win(i, (800 - s->w) / 2, 300 - n * 18 + i * 36, s->w + 8, GH2, at, 2048, WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255));
		i++;
	}
}

void part2(void)
{
	/* how far down the line is: a soft wave of 0.8 s, two beats (the original jumps harder, twice a second; the user's wish) */
	static const uint8_t hop[48] = { 0, 0, 0, 1, 1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 19, 20, 20, 20, 20, 20, 19, 19, 18, 17, 16, 15, 14, 13, 11, 10, 9, 7, 6, 5, 4, 3, 2, 1, 1, 0, 0 };
	uint32_t from = SYS_US;
	loader(2);
	uint32_t pic = whole(800 * 600), text = whole((uint32_t)LINE_W * 2 * GH2);
	BLT_COLOR = 0xFF000000; BLT_DST = text; BLT_DSTRIDE = 2048; BLT_W = 1024; BLT_H = (uint16_t)((uint32_t)LINE_W * GH2 / 1024 + 1); BLT_CMD = BLT_FILL; blt_wait();
#ifdef FROM                                  /* (the core's model is slow: no flashes, no line) */
	records(0); for (int f = 1; f < FLASH; f++) for (int y = 0; y < BARS + 600; y++) lines[f][y] = lines[0][y];
#else
	for (int f = 0; f < FLASH; f++) records(f);
#endif
	for (int y = 0; y < 600; y++) {
		static uint8_t l[800];
		const uint8_t *s = p2_pic + p2_row[y];
		uint32_t at = pic + (uint32_t)y * 800;
		for (int x = 0; x < 800; s += 2) for (int n = s[0]; n; n--) l[x++] = s[1];
		vram_at(at);
		volatile uint32_t *d = (volatile uint32_t *)VRAM(at);
		for (int x = 0; x < 800; x += 4) *d++ = (uint32_t)l[x] << 24 | (uint32_t)l[x + 1] << 16 | (uint32_t)l[x + 2] << 8 | l[x + 3];
	}
	/* the line goes round: what is seen at its end is empty, as at its beginning */
#ifndef FROM
	write_line(text, LINE_W * 2, p2_line, ink);
	while (SYS_US - from < 2500000) if (keys()) break;
#else
	(void)from; write_line(text, LINE_W * 2, p2_say[0].t, ink);
#endif

	uint16_t irq = mv_irq_disable();         /* the beam is the clock from here on */
	while ((VID_LINE & 0x3FF) != 601) ;
	win(0, 0, 0, 0, 0, pic, 0, 0);
	song_start(song2, 0);
	int phase = 0, flash = 0;
#ifdef FROM
	int sx = 420;
#else
	int sx = -WAIT;
#endif
	uint32_t step_at = SYS_US; int st = 0;
	for (int t = 0;; t++) {
		/* the blanking: the next frame */
		win(7, 0, 0, 800, 600, pic, 800, WIN_EN | WIN_CLUT8 | WIN_ALPHA(255));
		int x0 = sx < 0 ? IN_W : sx < IN_W ? IN_W - sx : 0;     /* it comes in from the right */
		win(1, IN_X + x0, IN_Y + 8 + hop[t % 48], IN_W - x0, GH2, text + (uint32_t)(sx < IN_W ? 0 : sx - IN_W) * 2, LINE_W * 2, x0 < IN_W ? WIN_EN | WIN_ARGB4444 | WIN_ALPHA(255) : 0);
		if (flash && (t & 1)) flash--;
		while ((int32_t)(SYS_US - step_at) >= 0) { step_at += 100000; if ((st++ & 7) == 4) flash = FLASH - 1; }
		if ((phase += RUN) >= BARS) phase -= BARS;
		if ((sx += 2) >= LINE_PX) sx = 0;        /* its last letter has just left the box */
		if (keys()) break;
		if ((VID_LINE & 0x3FF) > 625 || (VID_LINE & 0x3FF) < 600) lost++;
#ifdef STAT
		if (t == 12) printf("EMU SHOTS 2 build/c\n");
		if (t % STAT == STAT - 1) printf("stat: %d: lines lost %lu\n", t, (unsigned long)lost);
		while ((VID_LINE & 0x3FF) < 600) ;
#endif
		lost += beam16(lines[flash] + phase, step);
		while ((VID_LINE & 0x3FF) < 600) step();
	}
	while ((VID_LINE & 0x3FF) < 600) ;
	song_stop();                             /* its last message was sent from here: the timer must not find half of it */
	mv_irq_restore(irq);
}
