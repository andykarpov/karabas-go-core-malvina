/* О46 o46videotex: apps/videotex/vdcore.c on the PC: bytes in, the places' looks as text against what they must be.
 * A look: the character (a mosaic: m and its six blocks, top left first), then what is not usual: f<colour> b<colour>
 * s(eparate) ^ (upper half) v (lower) ! (blinks) ? (hidden). What the codes mean was checked by eye on the pages of the live
 * services too (2026-12-23; not kept here: they are not ours). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vdcore.h"

static struct vd V;
static int bad, places;
static void put(void *c, int x, int y, uint32_t l) { (void)c; (void)x; (void)y; (void)l; places++; }
static const char *looks(int x, int y, int n)
{
	static char b[2000];
	int k = 0;
	for (; n--; x++) {
		uint32_t l = V.look[y][x], c = VD_CH(l);
		if (l & VD_MOSAIC) { k += sprintf(b + k, "m"); for (int i = 0; i < 6; i++) b[k++] = (c >> (i == 5 ? 6 : i) & 1) ? '1' : '0'; }
		else k += sprintf(b + k, "%c", c == 0x7F ? '@' : (int)c);
		if (VD_FG(l) != 7) k += sprintf(b + k, "f%d", (int)VD_FG(l));
		if (VD_BG(l)) k += sprintf(b + k, "b%d", (int)VD_BG(l));
		if (l & VD_SEP) b[k++] = 's';
		if (l & VD_TOP) b[k++] = '^';
		if (l & VD_BOTTOM) b[k++] = 'v';
		if (l & VD_FLASH) b[k++] = '!';
		if (l & VD_CONCEAL) b[k++] = '?';
		b[k++] = '|';
	}
	b[k] = 0;
	return b;
}
static void ok(const char *what, int good, const char *got, const char *want)
{
	printf("%-66s %s\n", what, good ? "ok" : "WRONG");
	if (!good) { printf("  got  %s\n  want %s\n", got, want); bad++; }
}
static void is(const char *what, int x, int y, int n, const char *want) { const char *g = looks(x, y, n); ok(what, !strcmp(g, want), g, want); }
static void num(const char *what, int got, int want) { char a[16], b[16]; sprintf(a, "%d", got); sprintf(b, "%d", want); ok(what, got == want, a, b); }
static void feed(const char *s, int n) { vd_feed(&V, (const uint8_t *)s, (uint32_t)n); vd_show(&V, put, 0); }
#define F(s) feed(s, (int)sizeof s - 1)
#define NEW "\x0c"

int main(void)
{
	vd_init(&V);
	F("");
	num("the start: every place drawn", places, 960);
	F("Hi" "\x0d\x0a" "x");
	is("text, a new line", 0, 0, 3, "H|i| |");
	is("the next line", 0, 1, 2, "x| |");
	places = 0;
	F("\x1e" "Hi");
	num("the same again: nothing drawn", places, 0);
	F("\x1e\x09" "o");
	num("another character: one place", places, 1);
	F(NEW "\x08" "z");
	is("left of the first place: the last one", 39, 23, 1, "z|");
	num("after the last place: the first", V.x + 40 * V.y, 0);
	F("\x0b\x0d" "F\x0a" "T");
	is("up from the top: the foot", 0, 23, 1, "F|");
	is("down from the foot: the top, no scrolling", 1, 0, 1, "T|");
	F(NEW "\x14"); num("the cursor off", V.cursor, 0);
	F("\x11"); num("the cursor on", V.cursor, 1);

	F(NEW "\x1b\x41" "a" "\x1b\x46" "b");
	is("a colour: from the next place", 0, 0, 4, " |af1| f1|bf6|");
	F("\x0d\x0a" "c");
	is("a new row: white on black again", 0, 1, 2, "c| |");
	F(NEW "\x1b\x44\x1b\x5d\x1b\x43" "a" "\x1b\x5c" "b");
	is("a new ground: the colour as it is, at once; black at once", 0, 0, 6, " | f4b4| f4b4|af3b4| f3|bf3|");
	F(NEW "\x1b\x48" "a" "\x1b\x49" "b");
	is("blinking: from the next; steady: at once", 0, 0, 4, " |a!| |b|");
	F(NEW "\x1b\x58" "a" "\x1b\x42" "b");
	is("hidden: at once, up to the next colour", 0, 0, 4, " ?|a?| ?|bf2|");

	F(NEW "\x1b\x51" "\x21\x22\x24\x28\x30\x60\x7f" "A" "\x1b\x42" "!");
	is("mosaics: each block; capitals through; a letter's colour ends them", 1, 0, 10,
		"m100000f1|m010000f1|m001000f1|m000100f1|m000010f1|m000001f1|m111111f1|Af1| f1|!f2|");
	F(NEW "\x1b\x57\x1b\x5a" "5" "\x1b\x59" "5");
	is("separate blocks, joined again", 2, 0, 3, "m101010s| |m101010|");
	F(NEW "\x1b\x57" "5" "\x1b\x51" "5" "\x1b\x5e\x1b\x52" "j" "\x1b\x5f\x1b\x53");
	is("held: the last mosaic in the attributes' places", 1, 0, 8, "m101010| |m101010f1|m101010f1|m101010f1|m010101f2|m010101f2| f2|");
	F(NEW "\x1b\x57\x1b\x5e\x1b\x5a" "5" "\x1b\x59\x1b\x41\x1b\x51\x1b\x52");
	is("held: with its separate look; after letters nothing to hold", 3, 0, 5, "m101010s|m101010s|m101010s| f1| f1|");

	F(NEW "ab" "\x0d\x0a" "cdef" "\x1e\x0a\x0a" "third" "\x1e" "\x1b\x4d" "X" "\x1b\x4c" "Y");
	is("double height: from the next place", 0, 0, 4, " |X^| |Y|");
	is("the row under it: the lower halves, its own not seen", 0, 1, 4, " |Xv| | |");
	is("the third row as usual", 0, 2, 5, "t|h|i|r|d|");
	F("\x1e" "ab");
	is("double height gone: the row under it back", 0, 1, 4, "c|d|e|f|");
	F(NEW "\x1b\x44\x1b\x5d\x1b\x4d" "X" "\x0d\x0a" "\x1b\x4d" "Q");
	is("the ground goes down, too; a lower row starts no other", 0, 1, 5, " | f4b4| f4b4|Xf4b4v| f4b4v|");
	is("under the pair: nothing", 0, 2, 3, " | | |");
	places = 0;
	F("\x1e\x09\x09\x09" "Z");
	num("a double-height character changed: both halves", places, 2);

	F(NEW "\x81" "a" "\xc1" "\x00\x05\x07" "b");
	is("8 bits: an attribute, a character; NUL, ENQ, BEL nothing", 0, 0, 4, " |af1|Af1|bf1|");
	F(NEW "\x1b\x21" "a" "\xff\xfd\x03" "b" "\xff\xf1" "c");
	is("another ESC, telnet's IAC: nothing", 0, 0, 3, "a|b|c|");
	F(NEW "\x1b"); F("\x41" "a");
	is("ESC and its letter apart", 0, 0, 2, " |af1|");
	F(NEW "\x1b\x0d" "a");
	is("ESC and a control: the control", 0, 0, 2, "a| |");

	static char t[4000];
	F(NEW "\x23\x5f\x5c \x1b\x57" "5" "\x1b\x47" "x" "\x0d\x0a\x0a" "\x1b\x4d" "Big" "\x0d\x0a\x0a" "end  ");
	int n = vd_text(&V, t, sizeof t);
	ok("the text: the signs in UTF-8, no mosaics, no lower halves", !strcmp(t, "£#½    x\n\n Big\n\nend") && n == (int)strlen(t), t, "£#½    x\\n\\n Big\\n\\nend");

	uint8_t a[320], b[320];
	int s = 0;
	vd_glyph('/' | 7 << 8, 12, a);          /* a diagonal: rounded */
	for (int i = 0; i < 240; i++) s += a[i] != 0;
	num("/: 5 dots of 2 x 2 and 8 more of the rounding", s, 28);
	vd_glyph('A', 12, a); vd_glyph('A' | VD_TOP, 12, b);
	num("the upper half: each line twice", !memcmp(a + 3 * 12, b + 6 * 12, 12) && !memcmp(a + 3 * 12, b + 7 * 12, 12), 1);
	vd_glyph('A' | VD_BOTTOM, 12, b);
	num("the lower half", !memcmp(a + 13 * 12, b + 6 * 12, 12), 1);
	vd_glyph(0x21 | VD_MOSAIC, 16, a);
	num("a block 8 x 6 of the wide place", a[7] == 15 && a[8] == 0 && a[5 * 16] == 15 && a[6 * 16] == 0, 1);
	vd_glyph(0x60 | VD_MOSAIC, 12, a);
	num("the sixth block: the right one at the foot", a[14 * 12 + 6] == 15 && a[19 * 12 + 11] == 15 && !a[13 * 12 + 6] && !a[14 * 12 + 5], 1);
	vd_glyph(0x7F | VD_MOSAIC | VD_SEP, 12, a);
	num("separate: 2 dots free at the left and the foot", !a[1] && a[2] && a[3 * 12 + 2] && !a[4 * 12 + 2], 1);

	uint32_t r = 1;                         /* anything: no memory touched outside (ASan, UBSan); the looks as from the start */
	static uint8_t junk[2048];
	static struct vd W;
	int same = 1;
	for (int k = 0; k < 400; k++) {
		for (unsigned i = 0; i < sizeof junk; i++) { r = r * 1103515245u + 12345; junk[i] = (uint8_t)(r >> 16) & (r >> 28 & 3 ? 0x5F : 0xFF); }
		vd_feed(&V, junk, sizeof junk);
		vd_show(&V, put, 0);
		vd_glyph(V.look[k % 24][k % 40], k & 1 ? 12 : 16, a);
		W = V;
		memset(W.look, 0xFF, sizeof W.look); memset(W.low, 0, sizeof W.low); memset(W.dbl, 0, sizeof W.dbl);
		W.dirty = 0xFFFFFF;
		vd_show(&W, put, 0);
		if (memcmp(W.look, V.look, sizeof W.look)) same = 0;
		vd_text(&V, t, sizeof t);
	}
	num("anything: what is drawn by changes = the whole drawn at once", same, 1);
	printf("%d WRONG\n", bad);
	return bad != 0;
}
