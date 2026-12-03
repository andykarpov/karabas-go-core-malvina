/* Ф1 I/O test ROM: timer IRQ, keyboard / mouse, disk (BLK), blitter COPY / COPY_KEY / BLEND /
 * FILL-alpha / GLYPH (checked against the HW.md integer formulas), then a 640x480 frame with CLUT8 and
 * ARGB4444 windows for the --final-shot. Needs tests/iotest.script and a disk image (tests/run_f1.sh makes it).
 * Prints "IOTEST OK" or the failures; stops the emulator with EOT. */
#include "../hw.h"
#include "../lib.h"

static volatile uint32_t timer_irqs, blk_irqs, input_irqs, vbls, snd_irqs;
static int fails;

void irq_dispatch(int level)
{
	uint16_t st = SYS_IRQ_STAT;
	if (level == 6 && (st & IRQ_TIMER)) { SYS_IRQ_STAT = IRQ_TIMER; timer_irqs++; }
	if (level == 6 && (st & IRQ_SND)) { SYS_IRQ_STAT = IRQ_SND; snd_irqs++; }
	if (level == 3 && (st & IRQ_BLK)) { SYS_IRQ_STAT = IRQ_BLK; blk_irqs++; }
	if (level == 2 && (st & IRQ_INPUT)) { SYS_IRQ_STAT = IRQ_INPUT; input_irqs++; }
	if (level == 4 && (st & IRQ_VBL)) { SYS_IRQ_STAT = IRQ_VBL; vbls++; }
}

void exc_handler(uint32_t pc) { dbg_puts("exception "); dbg_hex(pc); SYS_DEBUG = 4; for (;;) ; }

static void check(const char *what, uint32_t got, uint32_t want)
{
	if (got == want) return;
	fails++;
	dbg_puts("FAIL "); dbg_puts(what); dbg_puts(": got "); dbg_hex(got); dbg_puts(" want "); dbg_hex(want); dbg_puts("\n");
}

static void wait_frames(uint32_t n) { uint32_t f = SYS_FRAME + n; while (SYS_FRAME < f) ; }

/* ---------------------------------------------------------------- video memory helpers */

static volatile uint16_t *vp(uint32_t addr)
{
	VID_VRAM_BANK = (uint16_t)(addr >> 22);
	return (volatile uint16_t *)(VWIN + (addr & 0x3FFFFF));
}
static uint16_t vget(uint32_t a) { return *vp(a); }
static void vset(uint32_t a, uint16_t v) { *vp(a) = v; }

static int a256(int a) { return a + (a >> 7); }
static int mix(int s, int d, int a) { int k = a256(a); return (s * k + d * (256 - k)) >> 8; }
static uint16_t mix565(int sr, int sg, int sb, uint16_t d, int a)
{
	int r5 = d >> 11, g6 = (d >> 5) & 63, b5 = d & 31;
	int r = r5 << 3 | r5 >> 2, g = g6 << 2 | g6 >> 4, b = b5 << 3 | b5 >> 2;
	r = mix(sr, r, a); g = mix(sg, g, a); b = mix(sb, b, a);
	return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
}

static void blit(uint16_t cmd) { BLT_CMD = cmd; while (BLT_STATUS & 1) ; }

#define T 0x1000000u   /* test area in the video memory */

static void test_blitter(void)
{
	/* COPY forward overlap: row 0..15 -> shifted right by 3 inside the same row */
	for (int i = 0; i < 16; i++) vset(T + 2u * i, (uint16_t)(0x1000 + i));
	BLT_SRC = T; BLT_DST = T + 6; BLT_SSTRIDE = 64; BLT_DSTRIDE = 64; BLT_W = 16; BLT_H = 1;
	blit(BLT_COPY);
	for (int i = 0; i < 16; i++) check("copy overlap", vget(T + 6 + 2u * i), (uint32_t)(0x1000 + i));

	/* COPY_KEY: key pixels keep the destination */
	for (int i = 0; i < 8; i++) { vset(T + 0x100 + 2u * i, i & 1 ? 0xF81F : (uint16_t)i); vset(T + 0x200 + 2u * i, 0x5555); }
	BLT_SRC = T + 0x100; BLT_DST = T + 0x200; BLT_W = 8; BLT_KEY = 0xF81F;
	blit(BLT_COPY_KEY);
	for (int i = 0; i < 8; i++) check("copy_key", vget(T + 0x200 + 2u * i), i & 1 ? 0x5555 : (uint32_t)i);

	/* BLEND ARGB4444 over RGB565 */
	static const uint16_t src[4] = { 0x0F00, 0x80F0, 0xF00F, 0x7ABC };
	for (int i = 0; i < 4; i++) { vset(T + 0x300 + 2u * i, src[i]); vset(T + 0x400 + 2u * i, 0x7BEF); }
	BLT_SRC = T + 0x300; BLT_DST = T + 0x400; BLT_W = 4;
	blit(BLT_BLEND);
	for (int i = 0; i < 4; i++) {
		uint16_t p = src[i];
		int al = (p >> 12) * 17;
		uint16_t want = al ? mix565(((p >> 8) & 15) * 17, ((p >> 4) & 15) * 17, (p & 15) * 17, 0x7BEF, al) : 0x7BEF;
		check("blend", vget(T + 0x400 + 2u * i), want);
	}

	/* FILL with alpha 0x80 */
	vset(T + 0x500, 0x001F);
	BLT_DST = T + 0x500; BLT_W = 1; BLT_COLOR = 0x80FF0000;
	blit(BLT_FILL);
	check("fill alpha", vget(T + 0x500), mix565(255, 0, 0, 0x001F, 0x80));

	/* GLYPH: A4 nibbles F, 8, 0, 3 with COLOR alpha 255 */
	vset(T + 0x600, 0xF803);
	vset(T + 0x700, 0x0000); vset(T + 0x702, 0x0000); vset(T + 0x704, 0x1234); vset(T + 0x706, 0x0000);
	BLT_SRC = T + 0x600; BLT_SSTRIDE = 2; BLT_DST = T + 0x700; BLT_W = 4; BLT_COLOR = 0xFFFFFFFF;
	blit(BLT_GLYPH);
	check("glyph 15", vget(T + 0x700), 0xFFFF);
	check("glyph 8", vget(T + 0x702), mix565(255, 255, 255, 0, (8 * 17 * 256) >> 8));
	check("glyph 0", vget(T + 0x704), 0x1234);
	check("glyph 3", vget(T + 0x706), mix565(255, 255, 255, 0, (3 * 17 * 256) >> 8));

	/* GRADV ends: first line = COLOR, last line = COLOR2 (before dither: dither adds < 1 step) */
	BLT_DST = T + 0x800; BLT_DSTRIDE = 2; BLT_W = 1; BLT_H = 5; BLT_COLOR = 0xFF000000; BLT_COLOR2 = 0xFFF8FCF8;
	blit(BLT_GRADV);
	check("gradv top", vget(T + 0x800), 0x0000);
	check("gradv bottom", vget(T + 0x808), 0xFFFF);
	BLT_DSTRIDE = 64; BLT_H = 1;
}

static void test_blk(void)
{
	static uint8_t buf[1024], wbuf[512];
	uint32_t sectors = BLK_SECTORS;
	check("blk present", BLK_STATUS & 4, 4);
	check("blk sectors", sectors, 64);
	uint32_t n0 = blk_irqs;
	BLK_LBA = 3; BLK_ADDR = (uint32_t)buf; BLK_COUNT = 2; BLK_CMD = 1;
	check("blk busy", BLK_STATUS & 1, 1);
	while (BLK_STATUS & 1) ;
	check("blk read irq", blk_irqs - n0, 1);
	int bad = 0;
	for (int j = 0; j < 1024; j++) if (buf[j] != (uint8_t)((3 + j / 512) * 7 + j % 512)) bad++;
	check("blk read data", (uint32_t)bad, 0);
	for (int j = 0; j < 512; j++) wbuf[j] = (uint8_t)(0xA5 ^ j);
	BLK_LBA = 10; BLK_ADDR = (uint32_t)wbuf; BLK_COUNT = 1; BLK_CMD = 2;
	while (BLK_STATUS & 1) ;
	BLK_LBA = 10; BLK_ADDR = (uint32_t)buf; BLK_COUNT = 1; BLK_CMD = 1;
	while (BLK_STATUS & 1) ;
	bad = 0;
	for (int j = 0; j < 512; j++) if (buf[j] != (uint8_t)(0xA5 ^ j)) bad++;
	check("blk write+read", (uint32_t)bad, 0);
	BLK_LBA = 63; BLK_COUNT = 2; BLK_CMD = 1;    /* past the end */
	while (BLK_STATUS & 1) ;
	check("blk range error", BLK_STATUS & 2, 2);
}

#ifndef TIMER_MS
#define TIMER_MS 100        /* the window of the timer test (10 in iotest_soc: RTL simulation time) */
#endif
static void test_timer(void)
{
	SYS_TIMER = 1000;
	uint32_t n0 = timer_irqs, t0 = SYS_US;
	while (SYS_US - t0 < TIMER_MS * 1000u) ;
	uint32_t n = timer_irqs - n0;
	SYS_TIMER = 0;
	if (n < TIMER_MS - 1 || n > TIMER_MS + 1) check("timer irqs at 1 ms", n, TIMER_MS);
}

/* SND: FIFO fill / overflow / flush, the threshold IRQ once, underruns; MIDI drains at 320 us a byte;
 * RTC: register B = 02 (BCD, 24 h) and BCD seconds */
static void wait_us(uint32_t us) { uint32_t t = SYS_US; while (SYS_US - t < us) ; }
static void test_snd(void)
{
	SND_CTRL = SND_FLUSH;
	check("snd empty", SND_LEVEL, 0);
	for (int i = 0; i < 10; i++) SND_DATA = 0x10000u * i + i;
	check("snd level 10", SND_LEVEL, 10);
	for (int i = 0; i < 1100; i++) SND_DATA = 0;
	check("snd full", SND_LEVEL, 1024);
	SND_CTRL = SND_FLUSH;
	check("snd flushed", SND_LEVEL, 0);
	uint16_t u0 = SND_UNDERRUN;
	SND_THRESH = 512;
	for (int i = 0; i < 600; i++) SND_DATA = 0x01000100u;
	uint32_t n0 = snd_irqs;
	SND_CTRL = SND_PLAY;
	wait_us(4000);                          /* 192 frames out: below 512 after ~89 */
	check("snd irq once", snd_irqs - n0, 1);
	uint16_t l = SND_LEVEL;
	if (l < 400 || l > 420) check("snd level after 4 ms", l, 408);
	wait_us(10000);                         /* empty after 12.5 ms: underruns */
	check("snd drained", SND_LEVEL, 0);
	uint16_t du = SND_UNDERRUN - u0;
	if (du < 40 || du > 120) check("snd underruns", du, 72);
	check("snd irq still once", snd_irqs - n0, 1);
	SND_CTRL = 0; SND_THRESH = 0;
	for (int i = 0; i < 3; i++) MIDI_DATA = 0x90 + i;
	uint16_t m = MIDI_STATUS & 31;
	if (m < 2 || m > 3) check("midi queued", m, 3);
	wait_us(1100);
	check("midi sent", MIDI_STATUS & 31, 0);
	check("rtc register b", RTC_REG(0x0B) & 0xFF, 0x02);
	uint16_t sec = RTC_REG(0) & 0xFF;
	if ((sec & 15) > 9 || sec > 0x59) check("rtc seconds bcd", sec, 0);
}

static void test_input(void)
{
	wait_frames(3);                         /* script: keys + mouse at frame 1 */
	check("input irq", input_irqs > 0, 1);
	check("kbd count", KBD_COUNT, 2);
	check("kbd down", KBD_DATA, 0x0004);
	check("kbd up", KBD_DATA, 0x8004);
	check("kbd empty", KBD_DATA, 0);
	check("mouse x", MOUSE_X, 5);
	check("mouse y", MOUSE_Y, 0xFFFD);
	check("mouse btn", MOUSE_BTN, 1);
	check("mouse wheel", MOUSE_WHEEL, 0xFFFF);
}

/* 640x480: RGB565 backdrop, CLUT8 window, translucent ARGB4444 window with a shadow on top */
static void frame_640(void)
{
	VID_MODE = 1;
	VID_BACKCOL = 0x103050;
	for (int i = 0; i < 256; i++) VID_PALETTE[i] = (uint32_t)(i << 16 | (255 - i) << 8 | (i * 3 & 255));
	/* CLUT8 200x100 at 0x1100000: diagonal ramp */
	/* (row addresses by addition: no software multiply per pixel, the RTL simulation runs this too) */
	uint32_t row = 0x1100000u;
	for (int y = 0; y < 100; y++, row += 200)
		for (int x = 0; x < 200; x += 2)
			vset(row + (uint32_t)x, (uint16_t)(((x + y) & 255) << 8 | ((x + 1 + y) & 255)));
	/* ARGB4444 160x80 at 0x1200000: alpha ramp left to right, white */
	row = 0x1200000u;
	for (int y = 0; y < 80; y++, row += 320)
		for (int x = 0, a = 0, c = 0; x < 160; x++) {       /* a = x / 10 */
			vset(row + 2u * (uint32_t)x, (uint16_t)(a << 12 | 0x0FFF));
			if (++c == 10) { c = 0; a++; }
		}
	volatile hw_win_t *w = VID_WIN;
	for (int i = 0; i < VID_NWIN; i++) w[i].ctrl = 0;
	w[0].x = 150; w[0].y = 120; w[0].w = 160; w[0].h = 80; w[0].base = 0x1200000; w[0].stride = 320;
	w[0].ctrl = WIN_EN | WIN_ARGB4444 | WIN_SHADOW | WIN_ALPHA(255);
	w[1].x = 60; w[1].y = 60; w[1].w = 200; w[1].h = 100; w[1].base = 0x1100000; w[1].stride = 200;
	w[1].ctrl = WIN_EN | WIN_CLUT8 | WIN_SHADOW | WIN_ALPHA(255);
	w[2].x = 0; w[2].y = 300; w[2].w = 640; w[2].h = 180; w[2].base = 0x1000000 + 0x8000; w[2].stride = 1280;
	BLT_DST = 0x1008000; BLT_DSTRIDE = 1280; BLT_W = 640; BLT_H = 180; BLT_COLOR = 0xFF203040; BLT_COLOR2 = 0xFFC0A060;
	blit(BLT_GRADV);
	w[2].ctrl = WIN_EN | WIN_RGB565 | WIN_ALPHA(255);
}

int main(void)
{
	SYS_IRQ_MASK = IRQ_TIMER | IRQ_BLK | IRQ_INPUT | IRQ_VBL | IRQ_SND;
	__asm__ volatile("move.w #0x2000,%%sr" ::: "cc");
	test_timer();
	test_input();
	test_blk();
	test_snd();
	test_blitter();
	frame_640();
	wait_frames(2);
	uint16_t l = VID_LINE;
	if ((l & 0x7FFF) >= 525) check("line < 525", l & 0x7FFF, 0);
	dbg_puts(fails ? "IOTEST FAIL\n" : "IOTEST OK\n");
	SYS_DEBUG = 4;                          /* tests/run_f1.sh: --final-shot of this frame */
	return 0;
}
