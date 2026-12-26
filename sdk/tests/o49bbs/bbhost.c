/* О49 o49bbs: apps/bbs/bbscore.c on the PC: bytes in, the screen as text and what is answered against what they must be.
 * What the codes mean was checked by eye on the streams of twelve live BBSes too (2026-12-23; not kept here: they are not ours). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bbscore.h"

#define RT_A 256        /* rt_font: an Atari's */
static uint32_t ring[BB_LINES * BB_W];
static struct bb B;
static char sent[400];
static int bad;
static void got(void *c, const uint8_t *b, uint32_t n)
{
	(void)c;
	while (n--) sprintf(sent + strlen(sent), "%02x", *b++);
}
static void fresh(int cp) { bb_init(&B, ring, cp); B.send = got; sent[0] = 0; }
static void ok(const char *what, const char *g, const char *want)
{
	int good = !strcmp(g, want);
	printf("%-70s %s\n", what, good ? "ok" : "WRONG");
	if (!good) { printf("  got  %s\n  want %s\n", g, want); bad++; }
}
static void in(const char *s, int n) { bb_feed(&B, (const uint8_t *)s, (uint32_t)n); }
#define IN(s) in(s, (int)sizeof(s) - 1)
static void num(const char *what, int g, int want) { char a[16], b[16]; sprintf(a, "%d", g); sprintf(b, "%d", want); ok(what, a, b); }
static void at(const char *what, int x, int y) { char a[24], b[24]; sprintf(a, "%d,%d", B.x, B.y); sprintf(b, "%d,%d", x, y); ok(what, a, b); }
static void text(const char *what, const char *want) { static char b[BB_H * (BB_W * 3 + 1) + 8]; bb_text(&B, 0, b, sizeof b); ok(what, b, want); }
static void look(const char *what, int x, int y, const char *want)      /* colours: letters, ground, ! blinking */
{
	uint32_t c = bb_line(&B, y, 0)[x];
	char a[24];
	sprintf(a, "%d on %d%s", (int)BB_FG(c), (int)BB_BG(c), c & BB_BLINK ? " !" : "");
	ok(what, a, want);
}
static void key(const char *what, uint32_t c, const char *want)
{
	uint8_t b[8];
	char a[20] = "";
	int n = bb_key(&B, c, b);
	for (int i = 0; i < n; i++) sprintf(a + 2 * i, "%02x", b[i]);
	ok(what, a, want);
}

/* О52: ZMODEM's start, what follows it */
static char took[200];
static int ntake, waits;
static uint32_t take(void *c, const uint8_t *b, uint32_t n)
{
	(void)c;
	uint32_t k = 0;
	for (; k < n && ntake; k++, ntake--) sprintf(took + strlen(took), "%02x", b[k]);
	return k;
}
static void found(void *c, int w) { (void)c; waits = w; took[0] = 0; ntake = 6; B.take = take; }
static void zm(int cp) { fresh(cp); B.found = found; waits = -1; took[0] = 0; }

int main(void)
{
	char s[200];
	fresh(BB_CP437);
	IN("Hello\r\nWorld");
	text("text, a line's end", "Hello\nWorld\n");
	at("the cursor after it", 5, 1);
	fresh(BB_CP437);
	memset(s, 'a', 80);
	in(s, 80);
	at("the 80th character: the next line at once", 0, 1);
	IN("\033[?7l");
	in(s, 80);
	IN("b");
	at("? 7 l: it stays at the edge", 79, 1);
	fresh(BB_CP437);
	IN("\033[5;10Hx\033[2A\033[3Cy\033[Dz\033[20B\033[99C");
	at("moves stop at the edges", 79, 22);
	num("x, y, z in their places", BB_GLYPH(bb_line(&B, 4, 0)[9]) == 'x' - 32 && BB_GLYPH(bb_line(&B, 2, 0)[13]) == 'z' - 32, 1);
	IN("\033[s\033[H\033[u");
	at("s, u: the place kept", 79, 22);

	fresh(BB_CP437);
	IN("\033[1;33;44mA\033[0;5mB\033[7mC\033[0;91;102mD\033[mE\033[1;30mF\033[31;7mG\033[0;38;5;9;48;5;21mH\033[0;38;2;170;85;0mI\033[0;32m\033[1;255;80;80tJ\033[0;8mK");
	look("bold is bright, on blue", 0, 0, "11 on 4");
	look("blinking", 1, 0, "7 on 0 !");
	look("the other way round", 2, 0, "0 on 7 !");
	look("90 .., 100 ..", 3, 0, "9 on 10");
	look("m alone: the usual", 4, 0, "7 on 0");
	look("bright black", 5, 0, "8 on 0");
	look("bold red the other way: the ground is dark", 6, 0, "0 on 1");
	look("256 colours to the nearest", 7, 0, "9 on 4");
	look("24 bits: brown", 8, 0, "3 on 0");
	look("PabloDraw's 24 bits", 9, 0, "9 on 0");
	look("hidden", 10, 0, "0 on 0");
	IN("\033[0;42m\033[K");
	look("cleared: the ground's colour", 40, 0, "7 on 2");
	IN("\033[?33h\033[0;5;41m\033[Hi");
	look("? 33 h: a bright ground, no blinking", 0, 0, "7 on 9");

	fresh(BB_CP437);
	IN("one\r\ntwo\033[2Jthree");
	text("ESC[2J: clears and goes home", "three\n");
	IN("\014four");
	text("^L too", "four\n");
	IN("\r\nabcdef\033[4D\033[2Pxy\033[2@\033[D\033[K");
	text("P, @, K", "four\nabx\n");
	IN("\033[2J1\r\n2\r\n3\r\n4\033[2;1H\033[L\033[4;1H\033[M");
	text("L, M: lines in and out", "1\n\n2\n4\n");
	IN("\033[2J1\r\n2\r\n3\r\n4\033[2;3r\033[3;1H\n");
	text("a region scrolls alone", "1\n3\n\n4\n");
	num("and not into the history", (int)B.total, 0);

	fresh(BB_CP437);
	for (int i = 0; i < 400; i++) { sprintf(s, "%s%d", i ? "\r\n" : "", i); in(s, (int)strlen(s)); }
	num("the history: full", B.hist, BB_HIST);
	num("lines gone up", (int)B.total, 375);
	num("the first row: line 375", BB_GLYPH(bb_line(&B, 0, 0)[0]) == '3' - 32 && BB_GLYPH(bb_line(&B, 0, 0)[2]) == '5' - 32, 1);
	bb_text(&B, 300, s, 20);
	ok("the oldest line kept", strtok(s, "\n"), "75");

	fresh(BB_CP437);
	IN("\001\x80\xDB\xFF\xFF|\x7F");
	text("CP437: signs below 32, letters, blocks, a hard space, 7F", "☺Ç█ |⌂\n");
	bb_cp(&B, BB_CP866);
	text("then CP866: what is on the screen read anew", "☺А█ |⌂\n");
	num("telnet's 255 255 is one 255; alone it begins a command", B.x, 6);
	key("typed in CP866: Ю", 0x42E, "9e");
	key("not there: ю of another alphabet", 0x3C9, "");
	bb_cp(&B, BB_KOI8);
	key("KOI8-R: Ъ is 255, sent twice", 0x42A, "ffff");
	key("KOI8-R: a letter", 'q', "71");
	fresh(BB_UTF8);
	IN("Щ─\xE2\x94x\xC0y\xF0\x9F\x98\x80");
	text("UTF-8, broken UTF-8, not in the font", "Щ─�x�y�\n");
	key("UTF-8 typed", 0x429, "d0a9");

	fresh(BB_CP437);
	IN("a\033_SyncTERM:Q;JXL\033\\b\033]4;0;?\007c\033P$qm\033\\d\033[0;40 De\033[|CDEFG\016f\033[!\ra\033[1Cg");
	text("strings, fonts, music, ESC[! for other terminals: skipped", "abgdef\n");
	IN("\033[2J\033_");
	for (int i = 0; i < 50; i++) { memset(s, 'x', 100); in(s, 100); }
	num("a string without its end: the text comes back", B.x > 0, 1);
	fresh(BB_CP437);
	IN("\033[3;7H\033[6n\033[5n\033[255n\033[c");
	ok("the answers: the place, all well, the size, what we are", sent, "1b5b333b3752" "1b5b306e" "1b5b32353b383052" "1b5b3f313b3063");

	fresh(BB_CP437);
	IN("a\xFF\xFD\x18" "b\xFF\xFA\x18\x01\xFF\xF0" "c\xFF\xFD\x1F" "d");
	text("telnet: not on the screen", "abcd\n");
	ok("the terminal's type, the size", sent, "fffb18" "fffa1800414e5349fff0" "fffb1f" "fffa1f00500019fff0");
	sent[0] = 0;
	IN("\xFF\xFB\x01\xFF\xFB\x01\xFF\xFB\x03\xFF\xFD\x00");
	IN("\xFF\xFB\x00\xFF\xFD\x01\xFF\xFB\x56\xFF\xFC\x56\xFF\xFC\x01");
	ok("echo, no go-ahead, 8 bits taken; the rest not; each once", sent, "fffd01" "fffd03" "fffb00" "fffd00" "fffc01" "fffe56" "fffe01");

	zm(BB_CP437);
	IN("Go: rz\r**\030B0");
	at("ZMODEM: its start held back", 2, 0);
	IN("0ABC\rDEM");
	text("... not on the screen; then the text goes on", "M : rz\n");
	ok("... what follows, without telnet", took, "4142430d4445");
	num("files come", waits, 0);
	zm(BB_CP437);
	IN("**\030B01A\xFF\xFF\r\0\r\n" "BCD");
	ok("255, CR NUL (no 8 bits)", took, "41ff0d0d0a42");
	num("a file is waited for", waits, 1);
	text("the rest", "CD\n");
	zm(BB_CP437);
	IN("\xFF\xFB\x00" "**\030B00\r\0AB\xFF\xF1" "CDE");
	ok("8 bits: the NUL is the file's; telnet's commands are not", took, "0d0041424344");
	zm(BB_CP437);
	IN("pass: ***");
	at("stars: at once", 9, 0);
	IN("\030B2 \030B0 *\030B0*x");
	text("not quite it: all of it shown", "pass: ***↑B2 ↑B0 *↑B0*x\n");
	num("... nothing begun", waits, -1);
	sent[0] = 0;
	bb_binary(&B);
	ok("8 bits asked for", sent, "fffd00" "fffb00");
	bb_send(&B, (const uint8_t *)"a\r\n\xFF", 4);
	ok("a file's bytes before the answer: CR NUL, 255 twice", sent + 12, "610d000affff");
	sent[0] = 0;
	IN("\xFF\xFB\x00\xFF\xFD\x00");
	ok("the answers: not answered again", sent, "");
	bb_binary(&B);
	bb_send(&B, (const uint8_t *)"a\r\n\xFF", 4);
	ok("8 bits: not asked again, only 255 twice", sent, "610d0affff");
	IN("\xFF\xFC\x00\xFF\xFE\x00");
	ok("taken back: answered", sent + 10, "fffe00" "fffc00");

	/* О63: PETSCII, ATASCII (retro.h) */
	fresh(BB_PET40);
	IN("hELLO \xC1\xD3\r\x0E");
	text("PETSCII: small and capital letters, the set for all of the screen", "Hello AS\n");
	IN("\x8E");
	text("... the first set: pictures where capitals were", "\xE2\x94\x82" "ELLO " "\xE2\x99\xA0\xE2\x99\xA5\n");
	at("... Return", 0, 1);
	IN("\x93\x1C" "A\x12" "B\x9A" "C\rD\x12\x8D" "E");
	look("PETSCII: red", 0, 0, "2 on 0");
	look("... reversed", 1, 0, "0 on 2");
	look("... light blue, reversed", 2, 0, "0 on 14");
	look("... Return ends it", 0, 1, "14 on 0");
	look("... Shift+Return does not", 0, 2, "0 on 14");
	IN("\x93" "ABCDEF\x9D\x9D\x14\x94-\x13\x1D\x11.");
	text("DEL, INST, the moves, home", "ABC-EF\n .\n");
	memset(s, 'A', 40);
	IN("\x93");
	in(s, 40);
	at("the 40th: the next line", 0, 1);
	IN("\x14");
	at("DEL at the left edge: the line above", 39, 0);
	IN("\x13\x9D\x91\x14");
	at("the corner holds", 0, 0);
	for (int i = 0; i < 25; i++) IN("\r");
	num("at the bottom: into the history", (int)B.total, 1);
	IN("\x93\xFF\x7E\x5C\xA0\x12 \x92\xDD");
	text("pi (twice), the pound, a hard space, a full place, a line", "\xCF\x80\xCF\x80\xC2\xA3 \xE2\x96\x88\xE2\x94\x82\n");
	key("typed: a small letter", 'a', "41");
	key("typed: a capital", 'A', "c1");
	key("typed: a digit", '7', "37");
	key("typed: no such one", '{', "");
	sent[0] = 0;
	bb_binary(&B);
	bb_send(&B, (const uint8_t *)"\r\xFF", 2);
	ok("no telnet: a file's bytes as they are", sent, "0dff");
	fresh(BB_PET80);
	for (int i = 0; i < 80; i++) IN("A");
	at("80 columns", 0, 1);
	fresh(BB_PET40);
	IN("\xFF\xFD\x1F" "A\xFF\xFF");
	text("telnet from the first byte: spoken", "A\xCF\x80\n");
	ok("... the size: 40 x 25", sent, "fffb1f" "fffa1f00280019fff0");
	fresh(BB_PET40);
	IN("\xFF" "A\xFF\xFD");
	num("a 255 first, no command: a picture", B.x, 4);
	ok("... nothing answered", sent, "");
	zm(BB_PET40);
	IN("**\030B00");
	num("no ZMODEM here", waits, -1);

	fresh(BB_ATA40);
	IN("Hi\xC8\xE9\x9B\x1B\x7D\x1B\x1C\x1B\x9Bx");
	text("ATASCII: ESC shows what follows, but not the line's end", "HiHi\n\xE2\x86\xB0\xE2\x86\x91\nx\n");
	look("... the high bit: reversed", 2, 0, "0 on 15");
	IN("}\x1C" "a\x1E\x1E\x1E" "b\x1D" "c\x1F\x1F");
	at("... the moves go round, no scrolling; the 40th: the next line", 2, 1);
	num("... up from the top is row 24", BB_GLYPH(bb_line(&B, 23, 0)[0]) == RT_A + 'a', 1);
	num("... left from the edge is column 40", BB_GLYPH(bb_line(&B, 23, 0)[38]) == RT_A + 'b', 1);
	IN("}1\x9B" "2\x9B" "3\x1C\x9C");
	text("a line taken out", "1\n3\n");
	at("... the cursor at its beginning", 0, 1);
	IN("\x9D" "ab\x7E" "cd\x1E\x1E\xFE\xFF-\xFD");
	text("a line put in; back, a place out, a place in", "1\na-d\n3\n");
	IN("}\x7F.\x1F\x9F\x9B\x7F:\x7F|");
	text("the tabs, one of its own", "        .\n        : |\n");
	for (int i = 0; i < 24; i++) IN("\x9B");
	num("24 rows", (int)B.total, 2);
	key("typed: a", 'a', "61");
	key("typed: { would clear the screen or so", '}', "");
	fresh(BB_ATA80);
	num("80 x 25", B.w * 100 + B.h, 8025);
	fresh(BB_CP437);
	IN("one\r\n");
	bb_cp(&B, BB_PET40);
	IN("A\r");
	text("another machine chosen: from the beginning", "A\n");
	bb_cp(&B, BB_PET80);
	bb_cp(&B, BB_CP437);
	IN("\033[1;80Hx");
	text("... and back", "                                                                               x\n");

	srand(1);
	for (int i = 0; i < 400000; i++) {
		uint8_t c = (uint8_t)rand();
		if (i % 5000 == 0) { bb_init(&B, ring, BB_PET40 + rand() % 4); B.send = 0; }
		bb_feed(&B, &c, 1);
		if (B.x < 0 || B.x >= B.w || B.y < 0 || B.y >= B.h) { bad++; printf("  WRONG at %d\n", i); break; }
		for (int x = 0; i % 100 == 0 && x < B.w; x++) if (BB_GLYPH(bb_line(&B, B.y, 0)[x]) >= 384) { bad++; printf("  WRONG glyph at %d\n", i); i = 400000; }
	}
	num("PETSCII, ATASCII: random bytes: on the screen", bad, bad);
	fresh(BB_CP437);
	for (int i = 0; i < 400000; i++) {
		static const char C[] = "\033\033\033[[[[;;?!0123456789ABCDHJKLMPSTX@rsumnt|\r\n\b\t\014\xFF\xFA\xF0x";
		uint8_t c = rand() % 8 ? (uint8_t)C[(unsigned)rand() % (sizeof C - 1)] : (uint8_t)rand();
		if (i % 5000 == 0) { B.cp = rand() % BB_PET40; sent[0] = 0; B.send = 0; }
		bb_feed(&B, &c, 1);
		if (B.x < 0 || B.x >= BB_W || B.y < 0 || B.y >= BB_H || B.st >= B.sb) { bad++; printf("  WRONG at %d\n", i); break; }
	}
	num("400000 random bytes: the cursor on the screen", bad, bad);
	const char *q = "aЩ─\xE2", *e = q + strlen(q);
	uint32_t c, sum = 0;
	while (bb_utf(&q, e, &c)) sum = sum * 31 + c;
	num("a text for the BBS, cut short: read to its end", q == e && sum != 0, 1);
	return bad != 0;
}
