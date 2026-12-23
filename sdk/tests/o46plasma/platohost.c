/* О46 o46plasma: apps/plasma/platocore.c on the PC: bytes in, the calls as text against what they must be. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "platocore.h"

static struct plato P;
static char out[8192];
static int n, bad;
static void add(const char *f, ...)
{
	va_list ap;
	if (n > (int)sizeof out - 512) n = 0;   /* the junk's trace is not read */
	va_start(ap, f);
	n += vsnprintf(out + n, sizeof out - (size_t)n, f, ap);
	va_end(ap);
}
static void o_send(void *c, const uint8_t *b, uint32_t k) { (void)c; add(">"); while (k--) add("%02x", *b++); add(" "); }
static void o_clear(void *c) { (void)c; add("clear "); }
static void o_block(void *c, int a, int b, int d, int e) { (void)c; add("block%d(%d,%d,%d,%d) ", P.mode, a, b, d, e); }
static void o_dot(void *c, int a, int b) { (void)c; add("dot%d(%d,%d) ", P.mode, a, b); }
static void o_line(void *c, int a, int b, int d, int e) { (void)c; add("line%d(%d,%d,%d,%d) ", P.mode, a, b, d, e); }
static void o_text(void *c, int x, int y, const uint8_t *s, int k)
{
	(void)c;
	add("text%d%s%s%s", P.mode, P.bold ? "b" : "", P.rotate ? "r" : "", P.reverse ? "v" : "");
	add("(%d,%d,M%d,%.*s) ", x, y, P.mem, k, (const char *)s);
}
static void o_colour(void *c, int b, uint32_t v) { (void)c; add("%s%06x ", b ? "bg" : "fg", (unsigned)v); }
static void o_paint(void *c, int x, int y) { (void)c; add("paint(%d,%d) ", x, y); }
static void o_glyph(void *c, int k, const uint8_t *r) { (void)c; add("glyph%d:", k); for (int i = 0; i < 16; i++) add("%02x", r[i]); add(" "); }
static void o_beep(void *c) { (void)c; add("beep "); }
static void o_mode(void *c) { (void)c; add("[%s%s] ", P.tty ? "tty" : "plato", P.touch ? " touch" : ""); }
static const struct plato_ops O = { o_send, o_clear, o_block, o_dot, o_line, o_text, o_colour, o_paint, o_glyph, o_beep, o_mode };

static void is(const char *what, const char *want)
{
	int ok = !strcmp(out, want);
	printf("%-60s %s\n", what, ok ? "ok" : "WRONG");
	if (!ok) { printf("  got  %s\n  want %s\n", out, want); bad++; }
	n = 0;
	out[0] = 0;
}
static void feed(const char *s, int k) { for (int i = 0; i < k;) i += (int)plato_feed(&P, (const uint8_t *)s + i, (uint32_t)(k - i)); }
#define F(s) feed(s, (int)sizeof s - 1)
#define PAGE "\x1b\x03\x1b\x02"             /* the state of a new page */
#define AT(hy, ly, hx, lx) "\x1b\x32" hy ly hx lx
static void start(void) { F(PAGE); n = 0; out[0] = 0; }

int main(void)
{
	plato_init(&P, &O, 0);
	is("the start: the TTY mode", "clear [tty] ");
	F("Hi\r\n!");
	is("TTY: the text by characters", "text3(0,496,M0,H) text3(8,496,M0,i) text3(0,480,M0,!) ");
	plato_key(&P, PK_NEXT);
	plato_key(&P, PK_HELP);
	plato_char(&P, 'a');
	is("TTY: NEXT is CR, no other PLATO key, a character as it is", ">0d >61 ");
	F("\x1b\x02");
	is("ESC STX: the PLATO mode", "clear [plato] ");
	F("\x1b\x02");
	is("ESC STX in it: nothing", "");
	F("ab" "\x0d" "c");
	is("text in runs, CR to the margin and a line down", "text3(0,0,M0,ab) text3(0,496,M0,c) ");
	start();
	F(AT("\x2f", "\x70", "\x21", "\x42") "\x1b\x5a" "x" "\x0d" "y");
	is("a place (y 496, x 34), the margin there", "text3(34,496,M0,x) text3(34,480,M0,y) ");
	F(AT("\x2a", "\x64", "\x23", "\x41") "p" "\x1b\x32" "\x42" "q");
	is("a place by its low x alone: the rest as before", "text3(97,324,M0,p) text3(98,324,M0,q) ");
	start();
	F("\x1b\x12" "\x1d" "\x20\x61\x20\x42" "\x63\x44" "\x45");
	is("lines: joined; short coordinates", "line1(2,1,4,3) line1(4,3,5,3) ");
	F("\x1d\x46\x47");
	is("GS again: a new line, not joined to the old one", "line1(6,3,7,3) ");
	F("\x1b\x13" "\x1c" "\x48" "\x49");
	is("dots, in the erase mode", "dot2(8,3) dot2(9,3) ");
	F("\x1b\x14" "\x19" "\x21\x60\x20\x40" "\x22\x60\x21\x40" "\x1f" "z");
	is("a block; the text after it 15 under its first corner", "block3(0,32,32,64) text3(0,17,M0,z) ");
	start();
	F("a\x1b\x40" "2\x1b\x41" "b\x1b\x43" "C\x1b\x45" "!");
	is("superscript, subscript, the memories M1, M3", "text3(0,0,M0,a) text3(8,5,M0,2) text3(16,0,M0,b) text3(24,0,M1,C) text3(32,0,M3,!) ");
	start();
	F("\x1b\x4f" "AB" "\x1b\x4e" "c");
	is("double size: 16 a character", "text3b(0,0,M0,A) text3b(16,0,M0,B) text3(32,0,M0,c) ");
	start();
	F("\x1b\x4b" "AB" "\x1b\x4a\x1b\x4d" "cd");
	is("turned: up the screen; backwards", "text3r(0,0,M0,A) text3r(0,8,M0,B) text3v(0,16,M0,c) text3v(504,16,M0,d) ");
	start();
	F(AT("\x20", "\x60", "\x2f", "\x58") "ab");
	is("the right edge: from the left again", "text3(504,0,M0,a) text3(0,0,M0,b) ");
	F("\x1b\x61\x43\x40\x40\x60" "\x1b\x62\x7f\x7f\x40\x40" "\x1b\x63@@");
	is("colours of 24 bits, paint", "fg800003 bg000fff paint(8,0) ");
	start();
	F("\x1b\x57\x60\x40\x43" "\x1b\x50" "A@@" "B@@" "@@@" "@@@" "@@@" "@@@" "@@@" "@@H");
	is("a loaded character: columns, bit 0 the foot", "glyph2:01000000000000000000000000004080 ");
	F("A@@" "@@@" "@@@" "@@@" "@@@" "@@@" "@@@" "@@@");
	is("the next one: the next address", "glyph3:00000000000000000000000000000080 ");
	F("\x1f");
	F("\x1b\x59p\x41@" "\x1b\x59q\x41@" "\x1b\x59r\x41@" "\x1b\x59s\x41@" "\x1b\x59R\x41@" "\x1b\x59\x60\x41@");
	is("the questions: type 12, subtype 1, no file, touch, flow, fine touch", ">1b4c62 >1b4162 >1b4062 >1b4063 >1b5363 >1b4162 ");
	F("\x1b\x59\x6a\x40@" "\x1b\x59\x7b\x41@" "\x1b\x59\x7a\x41@");
	is("an echo; a beep; the backout key", ">1b6a62 beep >1b7f6f ");
	plato_touch(&P, 100, 200);
	is("a touch not asked for: nothing", "");
	F("\x1b\x51\x60\x50@");
	is("the touch panel on", "[plato touch] ");
	plato_touch(&P, 100, 200);
	is("a touch: the fine place, its square", ">1b1f44434846 >1b7664 ");
	F("\x1b\x51\x40\x50@");
	is("the touch panel off", "[plato] ");
	plato_key(&P, PK_NEXT);
	plato_key(&P, PK_NEXT | PK_SHIFT);
	plato_key(&P, PK_SUPER | PK_SHIFT);
	plato_key(&P, PK_ACCESS);
	is("keys; the second ones with ESC", ">0d >1e >1b17 >1b1d ");
	for (const char *s = "aZ5 <)?\""; *s; s++) plato_char(&P, *s);
	is("characters", ">61 >5a >35 >20 >3c >29 >3f >22 ");
	for (const char *s = "@#\\{"; *s; s++) plato_char(&P, *s);
	is("characters by ACCESS and a key", ">1b1d >35 >1b1d >24 >1b1d >2f >1b1d >5b ");
	F("\xff\xff" "a");
	is("a doubled FF: one", "text3(0,0,M0,\x7f" "a) ");
	static uint8_t junk[4096];
	uint32_t r = 1;
	for (int k = 0; k < 300; k++) {         /* anything: no memory touched outside (ASan, UBSan) */
		for (unsigned i = 0; i < sizeof junk; i++) { r = r * 1103515245u + 12345; junk[i] = (uint8_t)(r >> 16) & (r >> 28 ? 0x7f : 0x1b); }
		feed((const char *)junk, sizeof junk);
		n = 0;
	}
	printf("%d WRONG\n", bad);
	return bad != 0;
}
