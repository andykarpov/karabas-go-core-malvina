/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О54 o54nap: apps/bbs/nap.c on this PC and on the 68000 (tests/o54nap/run.sh): pages of our own, what must be on them, the sum of
 * each against pages.txt; both print the same lines. naphost [pages.txt [DIR]]: DIR: each page as a picture to look at. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nap.h"

static struct nap *n;
static uint8_t *pic, *was;
static uint8_t q[8192];
static int k, bad, checks, seven = 1;
static uint32_t ms;
static const char *refs, *dir;

enum { RESET = 0x20, DOMAIN, TEXT, TEXTURE, PSETA, PSETR, POINTA, POINTR, LINEA, LINER, SLINEA, SLINER, ARC, ARCF, SARC, SARCF, RECT, RECTF, SRECT, SRECTF,
	POLY, POLYF, SPOLY, SPOLYF, FIELD, INCPT, INCLN, INCPOLY, SETCOL, WAIT, SELCOL, BLINK };

static void check(const char *what, long got, long want)
{
	checks++;
	if (got == want) return;
	printf("%s: %ld, not %ld  WRONG\n", what, got, want);
	bad++;
}
static void b(int c) { if (k < (int)sizeof q) q[k++] = (uint8_t)c; }
static void op(int c) { b(seven ? c : c | 128); }       /* 7 bits: after SO */
static void d(int v) { b((seven ? 64 : 192) | (v & 63)); }
static void xy(int x, int y)                            /* 1/128 of the unit screen: 5 dots; 4 bytes, after domain() */
{
	x = x * 16 & 4095;
	y = y * 16 & 4095;
	for (int s = 9; s >= 0; s -= 3) d((x >> s & 7) << 3 | (y >> s & 7));
}
static void fine(int x, int y) { for (int s = 9; s >= 0; s -= 3) d((x >> s & 7) << 3 | (y >> s & 7)); }       /* 1/2048 */
static void domain(int w) { op(DOMAIN); d(3 << 2); fine(w, w); }
static void words(const char *s) { if (seven) b(15); while (*s) b(*s++); if (seven) b(14); }
static void esc(int c) { b(27); b(c); }
static void col(int c) { op(SELCOL); d(c << 2); }
static void rgb(int g, int r, int u) { op(SETCOL); d((g >> 2 & 1) << 5 | (r >> 2 & 1) << 4 | (u >> 2 & 1) << 3 | (g >> 1 & 1) << 2 | (r >> 1 & 1) << 1 | (u >> 1 & 1)); d((g & 1) << 5 | (r & 1) << 4 | (u & 1) << 3); }
static void text(int rot, int path, int ics, int irs, int w, int h) { op(TEXT); d(ics << 4 | path << 2 | rot); d(irs); fine(w, h); }
static void at(int x, int y) { op(PSETA); xy(x, y); }
static void shape(int o, const int8_t (*p)[2], int m) { op(o); for (int i = 0; i < m; i++) xy(p[i][0], p[i][1]); }

static int all(void)            /* what is in q, to its end; the pauses pass */
{
	int s = 0;
	for (int go = 0; go < 4000 && (s < k || nap_busy(n)) && !n->leave; go++) { s += (int)nap_feed(n, q + s, (uint32_t)(k - s)); if (n->waiting) nap_tick(n, ms += 100); }
	k = 0;
	return s;
}
static void fresh(void) { n->now = ms; nap_init(n, pic); k = 0; seven = 1; b(14); }
static int dot(int x, int y) { return pic[y * NAP_W + x]; }
static void boxes(const char *what)                     /* what the program relies on: a colour is only where its box says */
{
	int out = 0;
	for (int y = 0; y < NAP_H_; y++) for (int x = 0; x < NAP_W; x++) { int c = pic[y * NAP_W + x]; out += c > 15 || x < n->cx0[c] || x > n->cx1[c] || y < n->cy0[c] || y > n->cy1[c]; }
	check(what, out, 0);
}
static uint32_t sum(void)
{
	uint32_t a = 1, c = 0;
	for (int i = 0; i < NAP_W * NAP_H_; i++) { a += pic[i]; if (a >= 65521) a -= 65521; c += a; if (c >= 65521) c -= 65521; }
	for (int i = 0; i < 16; i++) { a = (a + n->map[i]) % 65521; c = (c + a) % 65521; }
	return c << 16 | a;
}
static void page(const char *name)
{
	char s[60];
	all();
	nap_end(n);
	boxes(name);
	int i = snprintf(s, sizeof s, "%s %08lx\n", name, (unsigned long)sum());
	printf("page %s", s);
	if (refs && !strstr(refs, s)) { printf("page %s: not as in pages.txt  WRONG\n", name); bad++; }
	(void)i;
#ifndef __m68k__
	if (dir) {
		snprintf(s, sizeof s, "%s.ppm", name);
		char p[300];
		snprintf(p, sizeof p, "%s/%s", dir, s);
		FILE *f = fopen(p, "wb");
		if (!f) return;
		fprintf(f, "P6 640 480 255\n");
		for (int j = 0; j < NAP_W * NAP_H_; j++) { uint32_t v = nap_rgb(n, pic[j]); fputc((int)(v >> 16), f); fputc((int)(v >> 8 & 255), f); fputc((int)(v & 255), f); }
		fclose(f);
	}
#endif
}

/* ---------------------------------------------------------------- pages */
static const int8_t STAR[10][2] = { { 20, 60 }, { 6, 10 }, { 20, 0 }, { -16, 10 }, { 6, 14 }, { -14, -10 }, { -14, 10 }, { 6, -14 }, { -16, -10 }, { 20, 0 } };
static void figures(void)
{
	fresh();
	domain(0);
	shape(SPOLYF, STAR, 10);
	col(9); op(SRECTF); xy(50, 60); xy(20, 16);
	op(TEXTURE); d(4);              /* with an outline */
	col(10); op(SRECTF); xy(80, 60); xy(20, 16);
	col(11); op(SARCF); xy(110, 60); xy(10, 16); xy(8, -16);
	op(TEXTURE); d(0);
	col(12); op(SARC); xy(10, 40); xy(16, 0);       /* a circle on its diameter */
	col(13); op(SARCF); xy(40, 40); xy(16, 0);
	col(14); op(SARC); xy(64, 34); xy(8, 10); xy(8, -10);
	col(15); op(SARC); xy(84, 40); xy(6, 8); xy(8, -14); xy(8, 12); xy(8, -6);      /* a curve */
	col(7); op(SARCF); xy(10, 20); xy(8, 0); xy(8, 0);      /* on one line */
	domain(32);                     /* a pel of 10 dots */
	col(12); op(SLINEA); xy(10, 8); xy(40, 24);
	col(13); op(LINER); xy(20, -16);
	col(14); op(POINTA); xy(70, 10); op(POINTR); xy(4, 4);
	col(15); op(SRECT); xy(84, 6); xy(20, 14);
	domain(-32);
	col(9); op(SLINER); xy(110, 6); xy(10, 10);
	check("a rectangle: one colour, its corners", (all(), dot(250, 480 - 4 * 60 / 4 * 5 - 1) == 9 && dot(350, 178) == 9 && dot(249, 178) != 9 && dot(352, 178) != 9), 1);
	page("figures");
	fresh();
	domain(8);
	for (int t = 0; t < 4; t++) { op(TEXTURE); d(t); op(SLINEA); xy(4, 92 - 8 * t); xy(60, 96 - 8 * t); op(SRECT); xy(70 + 12 * t, 80); xy(10, 14); }
	for (int t = 0; t < 8; t++) { op(TEXTURE); d(t << 3); col(8 + t); op(SRECTF); xy(4 + 15 * t, 50); xy(12, 20); }
	op(TEXTURE); d(0); fine(128, 128);
	esc(0x44); b('A'); b(14); op(SRECTF); xy(0, 0); xy(64, 64); esc(0x45);          /* masks of our own */
	esc(0x44); b('B'); b(14); op(SPOLYF); xy(0, 0); xy(127, 0); xy(-127, 127); esc(0x45);
	for (int t = 0; t < 2; t++) { op(TEXTURE); d((4 + t) << 3); col(9 + t); op(SRECTF); xy(4 + 30 * t, 20); xy(26, 24); }
	op(TEXTURE); d(5 << 3); fine(-200, -100); col(12); op(SARCF); xy(70, 32); xy(24, 0);
	op(SELCOL); d(13 << 2); d(8 << 2); op(TEXTURE); d(1 << 3); op(SRECTF); xy(100, 20); xy(20, 24);  /* mode 2: a background */
	page("textures");
}
static void letters(void)
{
	static const uint8_t cell[6][2] = { { 51, 80 }, { 26, 40 }, { 40, 64 }, { 64, 96 }, { 102, 160 }, { 20, 160 } };
	fresh();
	domain(4);
	words("The quick brown fox 0123456789 jumps over the lazy dog: a line longer than the screen.");
	for (int i = 0; i < 6; i++) { text(0, 0, 0, 0, cell[i][0], cell[i][1]); col(9 + i); at(2, 70 - 11 * i); words("Size {~}"); }
	for (int r = 0; r < 4; r++) { text(r, 0, 0, 0, 51, 80); col(7); at(96, 40); words("Turn"); }
	text(0, 0, 0, 0, -51, 80); at(100, 20); words("Mir");
	text(0, 0, 0, 0, 51, -80); at(100, 14); words("ror");
	for (int p = 1; p < 4; p++) { text(0, p, p - 1, 0, 40, 64); at(80, 30); words("PATH"); }
	page("letters");
	fresh();
	domain(4);
	text(0, 0, 3, 0, 80, 120);
	op(FIELD); xy(4, 30); xy(60, 64);
	at(4, 86); words("  Proportional letters, wide WM and thin il.\r\nA new line\r\nand the last of them");
	op(FIELD); xy(70, 30); xy(54, 64);
	text(0, 0, 0, 1, 51, 80); esc(0x55);
	at(70, 86); words("Word wrap: words are whole, not cut-in-two when a line ends. ");
	esc(0x56); esc(0x57);
	op(FIELD); xy(4, 4); xy(50, 20); text(0, 0, 0, 0, 51, 80);
	words("one\r\ntwo\r\nthree\r\nfour\r\nfive");         /* scrolled */
	esc(0x58);
	op(FIELD); xy(70, 4); xy(50, 20); words("one\r\ntwo\r\nthree\r\nfour");
	page("fields");
	fresh();
	domain(6);
	esc(0x59); words("Underlined "); esc(0x5A); esc(0x48); words("Reverse"); esc(0x49); words(" plain\r\n");
	esc(0x4A); words("small "); esc(0x4B); words("medium "); esc(0x4D); words("high "); esc(0x4F); words("double"); esc(0x4C);
	b(28); b(32 + 12); b(32 + 3); words("row 12, column 3");
	b(27); b(0x6F); for (int i = 0x20; i < 0x60; i++) b(i); b(15); b(14);   /* G3: mosaics */
	esc(0x59); b(27); b(0x6F); for (int i = 0x20; i < 0x40; i++) b(i); b(15); esc(0x5A); b(14);
	at(4, 30); b(15); for (int i = 0x21; i < 0x7F; i++) if (i >> 4 != 4) { b(25); b(i); } b(14);   /* the supplementary set */
	at(4, 14); b(15); for (int i = 1; i < 16; i++) { b(25); b(0x40 + i); b(i & 1 ? 'e' : 'C'); b(25); b(0x40 + i); b('q'); } b(14);
	esc(0x43); b('0'); b(14); op(SRECTF); xy(0, 0); xy(50, 50); op(SLINEA); xy(0, 79); xy(80, 0);
	esc(0x43); b('1'); b(14); op(SARCF); xy(4, 40); xy(70, 0); esc(0x45);   /* two characters of our own */
	b(27); b(0x2B); b(0x7B); at(4, 6); b(27); b(0x6F); b('0'); b('1'); b('2'); b(15); b(14);
	text(1, 0, 0, 0, 102, 160); at(120, 4); b(27); b(0x6F); b('0'); b('1'); b(15); b(14);
	page("signs");
}
static void raster(void)
{
	fresh();
	domain(16);                     /* 5 dots */
	op(FIELD); xy(8, 50); xy(24, 30);
	op(INCPT); d(4); for (int i = 0; i < 240; i++) d(i * 7);        /* colours of the map, 4 bits; more than the field holds: it rolls */
	op(FIELD); xy(40, 50); xy(24, 30);
	op(INCPT); d(1); for (int i = 0; i < 40; i++) d(i & 1 ? 0x2A : 0x15);
	col(10); at(80, 50); op(INCLN); xy(4, 4); d(0x15); d(0x3F); d(0x01); d(0x24); d(0x15); d(0x00); d(0x3F);
	col(11); at(100, 50); op(INCPOLY); xy(3, 3); d(0x15); d(0x15); d(0x2A); d(0x2A); d(0x07); d(0x15);
	op(SELCOL); at(8, 20); op(SETCOL); d(0x24); d(0); op(RECTF); xy(20, 20); op(SETCOL); d(0x12); d(0); op(RECTF); xy(20, 20);       /* mode 0 */
	op(SETCOL); d(0x2D); d(0x12); op(RECTF); xy(20, 20); words("mode 0");
	page("raster");
}

/* ---------------------------------------------------------------- what is not a picture */
static void codes(void)
{
	fresh(); all();
	check("the start: white letters", n->map[7], 0x7FFF);
	check("... all colours are new", n->newpal, 0xFFFF);
	n->newpal = 0;
	check("... the cursor is not seen", nap_cursor(n, &(int){ 0 }, &(int){ 0 }, &(int){ 0 }, &(int){ 0 }), 0);
	int x = 0, y = 0, w = 0, h = 0;
	esc(0x5C); all();
	check("a steady cursor", nap_cursor(n, &x, &y, &w, &h), 1);
	check("... at the top left, 16 x 24", x == 0 && y == 0 && w == 16 && h == 24, 1);
	b(7); all();
	check("the bell", n->bell, 1);

	fresh(); b(31); b(14); op(PSETR); op(PSETR); all();
	check("NSR, then a control: it is done", n->last, 0);
	fresh(); b(31); b(64 + 3); b(64 + 5); all();
	check("NSR: row 3, column 5", nap_cursor(n, &x, &y, &w, &h) + x * 1000 + y, 80 * 1000 + 72);

	fresh(); domain(0); col(9); op(SRECTF); xy(10, 10); xy(10, 10); all();
	n->newpal = 0; nap_seen(n);
	rgb(7, 0, 0); op(PSETR); all();
	check("a colour changed: that one only", n->newpal, 1 << 9);
	check("... no dot is drawn", n->dx1 < n->dx0, 1);
	check("... green", (long)nap_rgb(n, 9), 0x00EE00);        /* 1110 of 4 bits */
	check("... its box", n->cx0[9] == 50 && n->cx1[9] >= 100 && n->cx1[9] <= 101, 1);
	n->newpal = 0; rgb(7, 0, 0); op(PSETR); all();
	check("the same again: nothing new", n->newpal, 0);

	/* macros */
	fresh(); domain(0); esc(0x40); b('a'); b(64 + 5); esc(0x45); all();
	check("a macro is kept", n->macro['a' - 32].n, 1);
	esc(0x40); b('b'); b(24 + 1); esc(0x45);
	esc(0x40); b('c'); b('x'); b('y'); esc(0x45);
	esc(0x40); b('a'); b(15); b('Q'); b(14); esc(0x45); all();              /* again, longer: the others move */
	check("... defined again", n->macro['a' - 32].n, 3);
	check("... the others as they were", n->macro['c' - 32].n == 2 && !memcmp(n->pool + n->macro['c' - 32].at, "xy", 2), 1);
	b(27); b(0x2B); b(0x7A); b(29); b('a'); all();
	check("a macro runs", n->last, 'Q');
	esc(0x40); b('r'); b(27); b(0x6F); b('r'); b('r'); esc(0x45); n->last = 0; b(29); b('r'); b(15); b('Z'); all();
	check("a macro of itself: it ends", n->last, 'Z');
	fresh(); esc(0x42); b('t'); words("secret"); esc(0x45); b(27); b(0x2B); b(0x7A); n->last = 0; b(29); b('t'); all();
	check("a macro for the service: not played", n->last, 0);
	fresh(); esc(0x41); b('p'); b(15); b('P'); esc(0x45); all();
	check("a macro drawn while it is defined", n->last == 'P' && n->macro['p' - 32].n == 2, 1);
	fresh(); esc(0x40); b('z'); for (int i = 0; i < 6000; i++) b('m'); all(); for (int i = 0; i < 3; i++) { for (int j = 0; j < 8000; j++) b('m'); all(); } esc(0x45); all();
	check("the memory for macros has an end", n->npool, NAP_POOL);

	/* pauses, blinking */
	fresh(); all(); op(WAIT); d(0); d(5); b(15); b('W'); n->last = 0;
	uint32_t got = nap_feed(n, q, (uint32_t)k);
	check("a pause: what follows waits", n->last == 0 && nap_busy(n) && got < (uint32_t)k, 1);
	nap_tick(n, ms + 400);
	check("... 0.4 s", nap_busy(n), 1);
	nap_tick(n, ms += 500);
	check("... 0.5 s", nap_busy(n), 0);
	k = 0; b(14); op(WAIT); d(0); d(60); b(15);
	nap_feed(n, q, (uint32_t)k);
	nap_skip(n);
	check("a pause skipped", nap_busy(n), 0);
	fresh(); col(9); op(BLINK); d(12 << 2); d(3); d(2); d(0); all();
	uint32_t c9 = nap_rgb(n, 9), c12 = nap_rgb(n, 12);
	n->newpal = 0; nap_tick(n, ms);
	check("blinking: the other colour", nap_rgb(n, 9) == c12 && n->newpal == 1 << 9, 1);
	nap_tick(n, ms += 200);
	check("... for 0.3 s", nap_rgb(n, 9) == c12, 1);
	n->newpal = 0; nap_tick(n, ms += 100);
	check("... its own", nap_rgb(n, 9) == c9 && n->newpal == 1 << 9, 1);
	nap_tick(n, ms += 200);
	check("... for 0.2 s", nap_rgb(n, 9) == c12, 1);
	k = 0; op(BLINK); all(); b(14); op(BLINK); op(RESET); all();
	check("... stopped", n->nbl, 0);
	fresh(); for (int i = 0; i < 40; i++) { col(i & 15); op(BLINK); d((i / 3 & 15) << 2); d(1); d(1); d(0); } all();
	check("no more than 16 blink", n->nbl <= NAP_BLINKS, 1);

	/* the end of NAPLPS */
	fresh(); b(15); b('a'); b(27); b('%'); b('@'); b('b'); b('c');
	check("ESC % @: it stops behind it", all(), 6);
	check("... and says so", n->leave, 1);
	n->leave = 0;

	/* two bytes a character: nothing is drawn */
	fresh(); all(); nap_seen(n); b(27); b('$'); b(0x2B); b('@'); b(27); b(0x6F); b(0x30); b(0x31); b(15); all();
	check("a Japanese set: no dot", n->dx1 < n->dx0, 1);

	/* a letter so many times */
	fresh(); b(15); b('=');  esc(0x46); b(64 + 4); all();
	check("a letter 4 times more", nap_cursor(n, &x, &y, &w, &h) * 0 + x, 80);
	esc(0x47); all(); nap_cursor(n, &x, &y, &w, &h);
	check("... to the line's end", dot(630, 14) == 7 && y == 24, 1);
	check("... no further", dot(630, 38), 0);

	/* colours: more bits than three */
	fresh(); col(9); op(SETCOL); d(0x3F); d(0x38); d(0); all();             /* 11100 of 5 */
	check("a colour of 5 bits", n->map[9], 0x739C);
	op(SETCOL); d(0); d(0x07); op(SELCOL); all();
	check("... of 4 bits", n->map[9], 0x842 * 1);
}
static void eight(void)                                 /* the same page in 8 bits */
{
	for (int m = 1; m >= 0; m--) {
		fresh();
		if (!m) { b(15); seven = 0; }
		domain(0); col(9); op(SRECTF); xy(20, 20); xy(40, 40); col(10); op(SPOLYF); xy(70, 20); xy(20, 0); xy(0, 20); at(20, 70); words("8 bits");
		if (m) esc(0x4F); else b(0x8F);
		words("Big");
		all();
		if (m) memcpy(was, pic, NAP_W * NAP_H_);
	}
	check("8 bits: the same picture", memcmp(was, pic, NAP_W * NAP_H_), 0);
	page("eight");
}
static void noise(int runs)                             /* bytes at random: it ends, stays in its picture, the boxes are right */
{
	uint32_t r = 77;
	for (int i = 0; i < runs; i++) {
		fresh();
		for (int j = 0; j < 700; j++) {
			r = r * 1103515245u + 12345u;
			int v = r >> 16 & 255, how = r >> 24 & 7;
			b(how < 3 ? 64 | (v & 63) : how < 5 ? 32 | (v & 31) : how == 5 ? 14 + (v & 1) : how == 6 ? v : 27);
			if (how == 7) b(64 | (v & 31));
		}
		all();
		nap_end(n);
		char s[40];
		snprintf(s, sizeof s, "noise %d", i);
		boxes(s);
		printf("%s %08lx\n", s, (unsigned long)sum());
	}
}
int main(int argc, char **argv)
{
	n = calloc(1, sizeof *n);
	pic = malloc(NAP_W * NAP_H_);
	was = malloc(NAP_W * NAP_H_);
	if (!n || !pic || !was) { printf("no memory  WRONG\n"); return 1; }
#ifndef __m68k__
	static char t[4000];
	FILE *f = argc > 1 ? fopen(argv[1], "r") : 0;
	if (f) { t[fread(t, 1, sizeof t - 1, f)] = 0; fclose(f); refs = t; }
	if (argc > 2) dir = argv[2];
#else
	(void)argc; (void)argv;
#endif
	codes();
	figures();
	letters();
	raster();
	eight();
	fresh(); op(DOMAIN); d(3 << 2); fine(1000, 1000); at(0, 0); op(ARCF); seven = 1;
	for (int i = 0; i < 400; i++) fine(i & 1 ? 900 + i : -900, i & 2 ? 700 : -700 - i);
	op(PSETR);
	{ int s = 0; uint32_t most = 0; while (s < k) { s += (int)nap_feed(n, q + s, (uint32_t)(k - s)); if (n->work > most) most = n->work; } k = 0; check("a curve by a pel as large as the screen: under a second", most > 200000 && most < 260000, 1); }
	noise(12);
	printf("naphost: %d checks, %d WRONG\n", checks, bad);
	return bad != 0;
}
