/* О5.3 o5term: apps/term/vt.c on the host - bytes in, the screen's text, cells and cursor checked. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vt.h"

static int bad, checks;
static struct vt V;
static char reply_s[64], title_s[100];
static void on_reply(void *c, const char *s, int n) { (void)c; memcpy(reply_s, s, (size_t)n); reply_s[n] = 0; }
static void on_title(void *c, const char *s) { (void)c; snprintf(title_s, sizeof title_s, "%s", s); }

static void fresh(int cols, int rows)
{
	static void *mem;
	if (!mem) mem = malloc(vt_size());
	V.reply = on_reply; V.title = on_title; V.ctx = 0;
	vt_init(&V, mem, cols, rows);
}
static void w(const char *s) { vt_write(&V, (const uint8_t *)s, (uint32_t)strlen(s)); }

/* row r (back lines up) as UTF-8, trailing blanks cut */
static const char *row(int r, int back)
{
	static char b[VT_MAXC * 3 + 1];
	const struct vt_cell *c = vt_line(&V, r, back);
	int n = 0, end = 0;
	for (int i = 0; i < V.cols; i++) {
		uint32_t u = c[i].ch;
		if (u < 0x80) b[n++] = (char)u;
		else if (u < 0x800) { b[n++] = (char)(0xC0 | u >> 6); b[n++] = (char)(0x80 | (u & 63)); }
		else { b[n++] = (char)(0xE0 | u >> 12); b[n++] = (char)(0x80 | (u >> 6 & 63)); b[n++] = (char)(0x80 | (u & 63)); }
		if (u != 0x20) end = n;
	}
	b[end] = 0;
	return b;
}
static void eq(const char *what, long got, long want)
{
	checks++;
	if (got != want) { printf("vthost: %-50s %ld, want %ld  WRONG\n", what, got, want); bad++; }
}
static void eqs(const char *what, const char *got, const char *want)
{
	checks++;
	if (strcmp(got, want)) { printf("vthost: %-50s \"%s\", want \"%s\"  WRONG\n", what, got, want); bad++; }
}
static const struct vt_cell *cell(int x, int y) { return vt_line(&V, y, 0) + x; }

int main(void)
{
	fresh(80, 25);
	w("hello\r\nworld");
	eqs("two lines: 0", row(0, 0), "hello");
	eqs("  1", row(1, 0), "world");
	eq("  the cursor", V.cy * 100 + V.cx, 105);
	w("\r\nab\bc\b\b\bd");
	eqs("BS, at column 0 it stays", row(2, 0), "dc");
	w("\r\na\tb\tc");
	eqs("tabs every 8", row(3, 0), "a       b       c");

	fresh(80, 25);
	for (int i = 0; i < 85; i++) w("a");
	eq("autowrap: 80 + 5", (long)strlen(row(0, 0)) * 100 + (long)strlen(row(1, 0)), 8005);
	fresh(80, 25);
	for (int i = 0; i < 80; i++) w("b");
	eq("80 then: the wrap is deferred", V.cy * 100 + V.cx + V.wrap * 1000, 1079);
	w("\r\nx");
	eqs("  CR LF after 80: no empty line", row(1, 0), "x");
	fresh(80, 25);
	w("\033[?7l");
	for (int i = 0; i < 85; i++) w("c");
	eq("no autowrap: the last column taken again", (long)strlen(row(0, 0)) * 10 + (long)strlen(row(1, 0)), 800);

	fresh(20, 5);
	for (int i = 1; i <= 7; i++) {
		char b[16];
		if (i == 6) { memset(V.dirty, 0, sizeof V.dirty); V.scrolled = 0; }   /* as after a paint */
		snprintf(b, sizeof b, "%sline %d", i > 1 ? "\r\n" : "", i);
		w(b);
	}
	eqs("scroll: the screen's top", row(0, 0), "line 3");
	eqs("  its bottom", row(4, 0), "line 7");
	eq("  2 lines of history, 2 scrolls since the paint", V.hist * 10 + V.scrolled, 22);
	eq("  total", (long)V.total, 2);
	eqs("  the history, one up", row(0, 1), "line 2");
	eqs("  two up", row(0, 2), "line 1");
	eqs("  more than there is: the oldest", row(0, 9), "line 1");
	eq("  dirty: the two new rows only", V.dirty[0] * 10000 + V.dirty[1] * 1000 + V.dirty[2] * 100 + V.dirty[3] * 10 + V.dirty[4], 11);

	fresh(20, 5);
	w("1\r\n2\r\n3\r\n4\r\n5\033[2;4r\033[4;1H\n");
	eqs("region 2-4, LF at 4: row 1 kept", row(0, 0), "1");
	eqs("  2 <- 3", row(1, 0), "3");
	eqs("  3 <- 4", row(2, 0), "4");
	eqs("  4 blank", row(3, 0), "");
	eqs("  5 kept", row(4, 0), "5");
	eq("  no history", V.hist, 0);
	w("\033[2;1H\033M");
	eqs("RI at the region's top: down", row(2, 0), "3");
	eqs("  its top blank", row(1, 0), "");
	w("\033[r\033[5;1H");
	eq("CSI r: the whole screen again", V.st * 10 + V.sb, 4);

	fresh(20, 5);
	w("\033[3;5HX\033[1;1HY\033[10;30HZ");
	eqs("CUP 3;5", row(2, 0), "    X");
	eqs("CUP 1;1", row(0, 0), "Y");
	eq("  clamped", V.cy * 100 + V.cx, 419);
	w("\033[2;3H\033[2A\033[1B\033[3C\033[1D");
	eq("A B C D", V.cy * 100 + V.cx, 104);
	w("\033[7G\033[3d");
	eq("G d", V.cy * 100 + V.cx, 206);
	w("\033[3;3H\033[0A\033[0C");
	eq("a parameter 0: the default 1", V.cy * 100 + V.cx, 103);

	fresh(20, 3);
	w("abcdef\r\nghijkl\r\nmnopqr\033[2;3H\033[K");
	eqs("EL 0", row(1, 0), "gh");
	w("\033[1;3H\033[1K");
	eqs("EL 1", row(0, 0), "   def");
	w("\033[3;3H\033[2K");
	eqs("EL 2", row(2, 0), "");
	w("\033[1;1Habcdef\r\nghijkl\r\nmnopqr\033[2;3H\033[J");
	eqs("ED 0: the row's rest", row(1, 0), "gh");
	eqs("  the rows below", row(2, 0), "");
	eqs("  above kept", row(0, 0), "abcdef");
	w("\033[2J");
	eqs("ED 2", row(0, 0), "");
	w("\033[44m\033[K\033[0m");
	eq("erase: the pen's background", cell(10, 1)->bg * 100 + cell(10, 1)->fg, 4 * 100 + VT_DEF);

	fresh(10, 3);
	w("abcdefghij\033[1;3H\033[2@");
	eqs("ICH 2", row(0, 0), "ab  cdefgh");
	w("\033[3P");
	eqs("DCH 3", row(0, 0), "abdefgh");
	w("\033[1;1H\033[2X");
	eqs("ECH 2", row(0, 0), "  defgh");
	w("\033[2;1H1\r\n2\033[2;1H\033[L");
	eqs("IL", row(1, 0), "");
	eqs("  moved down", row(2, 0), "1");
	w("\033[M");
	eqs("DL", row(1, 0), "1");
	eq("  IL / DL: column 0", V.cx, 0);

	fresh(20, 3);
	w("\033[1;31mR\033[0mn\033[7mI\033[27;4mU\033[0m\033[92;104mB\033[39;49mD");
	eq("SGR 1;31", cell(0, 0)->fg * 100 + cell(0, 0)->attr, 100 + VT_BOLD);
	eq("SGR 0", cell(1, 0)->fg * 1000 + cell(1, 0)->bg * 10 + cell(1, 0)->attr, VT_DEF * 1000 + VT_DEF * 10);
	eq("SGR 7", cell(2, 0)->attr, VT_INV);
	eq("SGR 27;4", cell(3, 0)->attr, VT_UNDER);
	eq("SGR 92;104", cell(4, 0)->fg * 100 + cell(4, 0)->bg, 10 * 100 + 12);
	eq("SGR 39;49", cell(5, 0)->fg * 100 + cell(5, 0)->bg, VT_DEF * 100 + VT_DEF);
	w("\033[38;5;196mX\033[48;2;0;0;238mY\033[38;5;3mZ\033[38;5;244mG");
	eq("38;5;196: the nearest, bright red", cell(6, 0)->fg, 9);
	eq("48;2;0;0;238: blue", cell(7, 0)->bg, 4);
	eq("38;5;3: one of the 16", cell(8, 0)->fg, 3);
	eq("38;5;244: a grey", cell(9, 0)->fg, 8);
	w("\033[mE");
	eq("CSI m: all reset", cell(10, 0)->fg * 1000 + cell(10, 0)->bg * 10 + cell(10, 0)->attr, VT_DEF * 1000 + VT_DEF * 10);

	fresh(20, 3);
	w("привет");
	eqs("UTF-8", row(0, 0), "привет");
	eq("  six cells", V.cx, 6);
	const char *s = "\xe2\x94\x80ж";
	for (const char *q = s; *q; q++) vt_write(&V, (const uint8_t *)q, 1);
	eqs("  byte by byte", row(0, 0), "привет─ж");
	w("\r\n\xd0x\xff\xf0\x9f\x98\x80y");
	eqs("broken: U+FFFD; beyond the BMP: U+FFFD", row(1, 0), "\xef\xbf\xbdx\xef\xbf\xbd\xef\xbf\xbdy");
	w("\r\n\xd0\033[1mq");
	eq("ESC inside a character: U+FFFD, the ESC acts", cell(0, 2)->ch * 10 + cell(1, 2)->attr, 0xFFFD * 10 + VT_BOLD);

	fresh(20, 3);
	w("ab\r\nc\033[2;5H\033[6n\033[2;2H");
	eqs("DSR 6", reply_s, "\033[2;5R");
	w("\033[5n");
	eqs("DSR 5", reply_s, "\033[0n");
	w("\033[c");
	eqs("DA", reply_s, "\033[?1;2c");
	w("\033]0;Заголовок\007x");
	eqs("OSC 0 ... BEL: the title", title_s, "Заголовок");
	w("\033]2;Два\033\\y");
	eqs("OSC 2 ... ST", title_s, "Два");
	eqs("  then text again", row(1, 0), "cxy");
	w("\033[?25l");
	eq("?25l", V.cursor_on, 0);
	w("\033[?25h");
	eq("?25h", V.cursor_on, 1);
	w("\033(0\033)Bz");
	eqs("ESC ( X: skipped", row(1, 0), "cxyz");

	fresh(20, 3);
	w("\033[2;5H\033[1;33m\0337\033[0m\033[3;1Hq\0338r");
	eq("ESC 7 / 8: the place", V.cy * 100 + V.cx, 105);
	eq("  and the pen", cell(4, 1)->fg * 10 + cell(4, 1)->attr, 3 * 10 + VT_BOLD);
	w("\033[1;1H\033[s\033[3;3H\033[u");
	eq("CSI s / u", V.cy * 100 + V.cx, 0);
	w("\033[3;1H\033Dx");
	eq("ESC D at the bottom: a scroll", V.hist, 1);
	w("\033Ey");
	eqs("ESC E: next line, column 0", row(2, 0), "y");

	fresh(20, 5);
	w("1\r\n2\r\n3\r\n4\r\n5");
	vt_resize(&V, 20, 3);
	eqs("5 rows -> 3: the cursor's row kept", row(2, 0), "5");
	eq("  two to the history", V.hist * 10 + (long)V.total, 22);
	vt_resize(&V, 20, 5);
	eqs("-> 5: back from the history", row(0, 0), "1");
	eq("  the cursor; total back", V.cy * 10 + (long)V.total, 40);
	vt_resize(&V, 20, 7);
	eqs("-> 7: blank rows below", row(5, 0), "");
	vt_resize(&V, 8, 7);
	eq("narrower: the cursor in it", V.cx < 8, 1);
	w("\033c");
	eq("ESC c: all reset", V.cx + V.cy + (int)strlen(row(0, 0)), 0);

	fresh(20, 3);
	for (int i = 0; i < 700; i++) w("\r\nx");
	eq("the history holds 500", V.hist, VT_HIST);
	eq("  total counts on", (long)V.total, 700 - 2);
	w("\033[1;1H\0331\033[99999999;99999999H");
	eq("huge numbers: clamped", V.cy * 100 + V.cx, 219);

	/* О9.1: the alternate screen (? 1049 / 1047 / 47) */
	fresh(20, 4);
	w("\033[33ma\r\nb\r\nc\r\nd\r\ne");    /* one line to the history; "b" .. "e" on the screen, yellow */
	w("\033[2;3H");
	eq("alt: the main screen's history before", V.hist, 1);
	w("\033[?1049h");
	eq("? 1049 h: the screen blank", (int)strlen(row(0, 0)) + (int)strlen(row(3, 0)), 0);
	eq("  all rows dirty", V.dirty[0] + V.dirty[3], 2);
	w("\033[1;1H\033[0m1\r\n2\r\n3\r\n4\r\n5\r\n6");   /* scrolled there */
	eq("  scrolled there: no history", V.hist * 10 + (long)V.total, 11);
	eqs("  its rows", row(0, 0), "3");
	w("\033[?1049l");
	eqs("? 1049 l: the main screen back", row(0, 0), "b");
	eqs("  its last row", row(3, 0), "e");
	eq("  the cursor back (row 2, column 3)", V.cy * 100 + V.cx, 102);
	eq("  the pen back (yellow)", V.pen.fg, 3);
	eqs("  the history as it was", row(0, 1), "a");
	w("\033[?1049l");
	eqs("a second l: nothing", row(0, 0), "b");
	w("\033[?47h");
	eq("? 47 h: on, blank", V.alt * 10 + (int)strlen(row(0, 0)), 10);
	w("\033[?47hX\033[?1047l");
	eqs("? 47 h twice, ? 1047 l: back once", row(0, 0), "b");
	w("\033[?1049h");
	vt_resize(&V, 20, 6);
	eq("resized while on: no history moved", V.hist, 1);
	w("\033[?1049l");
	eqs("  back: the main rows", row(3, 0), "e");
	eqs("  the new rows blank", row(5, 0), "");
	w("\033[?1049hZ\033c");
	eq("ESC c on it: the main screen, then all reset", V.alt * 10 + (int)strlen(row(0, 0)), 0);

	printf("vthost: %d checks, %d wrong\n", checks, bad);
	return bad != 0;
}
