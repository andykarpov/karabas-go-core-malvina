/* О5.3 o5term: the program the terminal runs in the test. It prints the session of the approved sketch
 * (docs/sketches/o5_term.py SESSION, the palette row under it) with SGR, leaves the cursor after the last
 * prompt, then answers each line it reads with "> LINE" until the end of its input.
 *   sessprog [flood N]   flood: N lines "line K" first (the cost of a cat) */
#include <string.h>
#include <stdio.h>
#include "exec.h"
#include "dos.h"

struct seg { const char *t; int col, bold; };   /* col -1: the text colour */
#define P { "/disk> ", 4, 1 }
static const struct seg s0[] = { { "Malvina 0.1, Lua 5.4.4. help — справка, Ctrl+D — выход", 8, 0 }, { 0 } };
static const struct seg s1[] = { P, { "ls", -1, 0 }, { 0 } };
static const struct seg s2[] = { { "System/  Fonts/  ", 4, 1 }, { "lua.mvx  AUTORUN.MVX  ", 2, 0 }, { "отчёт.txt  заметки.lua", -1, 0 }, { 0 } };
static const struct seg s3[] = { P, { "ls -l | grep mvx > /ram/list.txt", -1, 0 }, { 0 } };
static const struct seg s4[] = { P, { "cat /ram/list.txt", -1, 0 }, { 0 } };
static const struct seg s5[] = { { "-rw-  163380  2026-12-05 23:48  lua.mvx", -1, 0 }, { 0 } };
static const struct seg s6[] = { { "-rw-  206940  2026-12-05 23:48  AUTORUN.MVX", -1, 0 }, { 0 } };
static const struct seg s7[] = { P, { "x = 6 * 7", -1, 0 }, { 0 } };
static const struct seg s8[] = { P, { "print(x, x / 4, x // 4, #\"привет\")", -1, 0 }, { 0 } };
static const struct seg s9[] = { { "42      10.5    10      12", -1, 0 }, { 0 } };
static const struct seg s10[] = { P, { "for _, v in ipairs({'а', 'б', 'в'}) do io.write(v, ' ') end print()", -1, 0 }, { 0 } };
static const struct seg s11[] = { { "а б в", -1, 0 }, { 0 } };
static const struct seg s12[] = { P, { "cat /ram/nope.txt", -1, 0 }, { 0 } };
static const struct seg s13[] = { { "cat: /ram/nope.txt: нет такого файла", 1, 0 }, { 0 } };
static const struct seg s14[] = { P, { "ps", -1, 0 }, { 0 } };
static const struct seg s15[] = { { "  PID  ПАМЯТЬ  ИМЯ", 8, 1 }, { 0 } };
static const struct seg s16[] = { { "    1    12 KB  fs", -1, 0 }, { 0 } };
static const struct seg s17[] = { { "    2    48 KB  wm", -1, 0 }, { 0 } };
static const struct seg s18[] = { { "  258   164 KB  terminal", -1, 0 }, { 0 } };
static const struct seg s19[] = { { "  261   280 KB  lua", -1, 0 }, { 0 } };
static const struct seg s20[] = { P, { 0 } };
static const struct seg *const rows[] = { s0, s1, s2, s3, s4, s5, s6, s7, s8, s9, s10, s11, s12, s13, s14, s15, s16, s17, s18, s19, s20 };

static void out(const char *s) { mv_write(1, s, strlen(s)); }
static void sgr(int col, int bold, int bg)
{
	char b[24];
	if (col < 0) snprintf(b, sizeof b, "\033[0%sm", bold ? ";1" : "");
	else snprintf(b, sizeof b, "\033[0%s;%dm", bold ? ";1" : "", (bg ? 40 : 30) + (col < 8 ? col : 60 + col - 8));
	out(b);
}

int main(int argc, char **argv)
{
	static char b[300];
	if (argc > 2 && !strcmp(argv[1], "flood")) {
		long n = 0;
		for (const char *p = argv[2]; *p; p++) n = n * 10 + (*p - '0');
		for (long i = 1; i <= n; i++) { int k = snprintf(b, sizeof b, "line %ld\n", i); mv_write(1, b, (uint32_t)k); }
	}
	out("\033[H\033[2J");
	for (unsigned r = 0; r < sizeof rows / sizeof rows[0]; r++) {
		if (r) out("\033[0m\n");
		for (const struct seg *s = rows[r]; s->t; s++) { sgr(s->col, s->bold, 0); out(s->t); }
	}
	out("\033[0m\0337\033[24;1H");          /* the palette row under the session, then back */
	for (int k = 0; k < 16; k++) { sgr(k, 0, 1); out("  "); sgr(-1, 0, 0); out(" "); }
	out("\033[24;50H");
	sgr(8, 0, 0);
	out("<- ANSI 0..15\033[0m\0338");
	int32_t n;
	while ((n = mv_read(0, b + 2, sizeof b - 3)) > 0) {
		b[0] = '>'; b[1] = ' ';
		mv_write(1, b, (uint32_t)n + 2);
	}
	return n < 0 ? 1 : 0;
}
