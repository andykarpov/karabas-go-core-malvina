/* О5.5 o5sh: the line editor (apps/sh/edit.c) on the PC, its output drawn by the terminal's own model
 * (apps/term/vt.c): what the screen row shows and where the cursor is after each step. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "edit.h"
#include "vt.h"

static int bad, n_ok;
static struct vt V;
static struct ed E;

static int fffd;                         /* writes after which the cursor's row showed U+FFFD */
static void out(void *ctx, const char *s, size_t n)
{
	(void)ctx;
	vt_write(&V, (const uint8_t *)s, (uint32_t)n);
	const struct vt_cell *c = vt_line(&V, V.cy, 0);
	for (int i = 0; i < V.cols; i++) if (c[i].ch == 0xFFFD) { fffd++; break; }
}

static const char *row(int r)                   /* a screen row as UTF-8, no trailing blanks */
{
	static char b[512];
	const struct vt_cell *c = vt_line(&V, r, 0);
	int n = 0, end = 0;
	for (int i = 0; i < V.cols; i++) {
		unsigned u = c[i].ch;
		if (u < 0x80) b[n++] = (char)u;
		else if (u < 0x800) { b[n++] = (char)(0xC0 | u >> 6); b[n++] = (char)(0x80 | (u & 63)); }
		else { b[n++] = (char)(0xE0 | u >> 12); b[n++] = (char)(0x80 | (u >> 6 & 63)); b[n++] = (char)(0x80 | (u & 63)); }
		if (u != ' ') end = n;
	}
	b[end] = 0;
	return b;
}
static void eqs(const char *what, const char *got, const char *want)
{
	if (!strcmp(got, want)) { n_ok++; return; }
	printf("WRONG %s\n   got  '%s'\n   want '%s'\n", what, got, want);
	bad++;
}
static void eqi(const char *what, long got, long want)
{
	if (got == want) { n_ok++; return; }
	printf("WRONG %s: got %ld want %ld\n", what, got, want);
	bad++;
}
static int keys(const char *s) { int r = ED_NONE; for (; *s; s++) r = ed_key(&E, (unsigned char)*s); return r; }
/* the row of the cursor and its column */
static void screen(const char *what, const char *want, int cx)
{
	char w[300];
	snprintf(w, sizeof w, "%s @%d", want, cx);
	char g[600];
	snprintf(g, sizeof g, "%s @%d", row(V.cy), V.cx);
	eqs(what, g, w);
}
static void fresh(int cols)
{
	static void *mem;
	if (!mem) mem = malloc(vt_size());
	vt_init(&V, mem, cols, 6);
	ed_free(&E);
	ed_init(&E, cols);
	E.out = out;
}

static const char *const NAMES[] = { "cat", "cal", "cd", "copy/", "cp", 0 };
static int complete(void *ctx, const char *w, size_t n, int cmd, char **c, int max)
{
	(void)ctx;
	int k = 0;
	if (!cmd) { if (!strncmp("notes.txt", w, n)) c[k++] = (char *)"notes.txt"; return k; }
	for (int i = 0; NAMES[i] && k < max; i++) if (!strncmp(NAMES[i], w, n)) c[k++] = (char *)NAMES[i];
	return k;
}

int main(void)
{
	fresh(80);
	ed_start(&E, "/disk> ");
	screen("the prompt", "/disk>", 7);
	keys("ls -l");
	screen("typed", "/disk> ls -l", 12);
	keys("\033[D\033[D\033[DX");
	screen("three left, a letter", "/disk> lsX -l", 10);
	keys("\033[H");
	screen("Home", "/disk> lsX -l", 7);
	keys("\033[F");
	screen("End", "/disk> lsX -l", 13);
	keys("\001");
	screen("Ctrl+A", "/disk> lsX -l", 7);
	keys("\005");
	screen("Ctrl+E", "/disk> lsX -l", 13);
	keys("\033[1~");
	screen("ESC [1~", "/disk> lsX -l", 7);
	keys("\033[4~");
	screen("ESC [4~", "/disk> lsX -l", 13);
	keys("\033OH");
	screen("ESC O H", "/disk> lsX -l", 7);
	keys("\033[C\033[C\033[3~");
	screen("Del", "/disk> ls -l", 9);
	keys("\004");
	screen("Ctrl+D in a line: Del", "/disk> ls-l", 9);
	keys("\005\177");
	screen("Backspace", "/disk> ls-", 10);
	keys("\002\002\013");
	screen("Ctrl+B twice, Ctrl+K", "/disk> l", 8);
	keys("s foo bar\027");
	screen("Ctrl+W", "/disk> ls foo", 14);
	keys("  \027");
	screen("Ctrl+W over blanks", "/disk> ls", 10);
	keys("\002\002\025");
	screen("Ctrl+U", "/disk> s", 7);
	keys("\033[5~\033[1;5C\033[2~");
	screen("PgUp, Ctrl+Right, Ins: nothing", "/disk> s", 7);
	eqi("Enter", keys("\005\r"), ED_DONE);
	eqs("  the line", E.line, "s ");
	eqi("  the cursor on the next row", V.cy * 100 + V.cx, 100);

	/* UTF-8 */
	ed_start(&E, "> ");
	keys("привет");
	screen("UTF-8", "> привет", 8);
	eqi("  never a half character on the screen", fffd, 0);
	keys("\177");
	screen("Backspace: a whole character", "> приве", 7);
	keys("\033[D\033[DЁ");
	screen("left by characters", "> приЁве", 6);
	eqs("  the bytes", E.line, "приЁве");
	keys("\r");

	/* a coloured prompt: its escapes take no column */
	ed_start(&E, "\033[1;34m/disk>\033[0m ");
	keys("ab");
	screen("a coloured prompt", "/disk> ab", 9);
	keys("\033[D");
	screen("  left", "/disk> ab", 8);
	keys("\r");

	/* history */
	ed_history_add(&E, "one");
	ed_history_add(&E, "two");
	ed_history_add(&E, "two");
	ed_history_add(&E, "");
	eqi("history: repeats and empty lines not kept", E.nhist, 2);
	ed_start(&E, "$ ");
	keys("draft");
	keys("\033[A");
	screen("Up", "$ two", 5);
	keys("\033[A");
	screen("Up again", "$ one", 5);
	keys("\033[A");
	screen("Up at the oldest", "$ one", 5);
	keys("\016");
	screen("Ctrl+N", "$ two", 5);
	keys("\033[B");
	screen("Down: the draft back", "$ draft", 7);
	keys("\020x");
	screen("Ctrl+P, edit", "$ twox", 6);
	keys("\r");
	eqs("  the line", E.line, "twox");
	eqs("  history unchanged", E.hist[1], "two");

	/* Ctrl+C, Ctrl+D */
	ed_start(&E, "$ ");
	keys("abc");
	eqi("Ctrl+C", keys("\003"), ED_INT);
	eqs("  ^C on its row", row(V.cy - 1), "$ abc^C");
	eqi("  the line empty", E.len, 0);
	ed_start(&E, "$ ");
	eqi("Ctrl+D on an empty line: the end", keys("\004"), ED_EOF);

	/* sideways */
	fresh(20);
	ed_start(&E, "$ ");
	keys("abcdefghijklmnopqrstuvwxyz0123");
	screen("a long line: its end shown", "$ nopqrstuvwxyz0123", 19);
	eqi("  one row: no wrap", V.cy, 0);
	keys("\001");
	screen("Home: its start", "$ abcdefghijklmnopq", 2);
	keys("\005");
	keys("\177\177\177\177\177\177\177\177\177\177");
	screen("deleted from the end: more shown", "$ defghijklmnopqrst", 19);
	ed_resize(&E, 20);
	screen("redrawn the same", "$ defghijklmnopqrst", 19);
	keys("\r");

	/* Tab */
	fresh(40);
	ed_start(&E, "$ ");
	E.complete = complete;
	keys("ca\t");
	screen("Tab: no common part more", "$ ca", 4);
	keys("\t");
	eqs("  Tab again: the names", row(1), "cat  cal");
	screen("  the line again", "$ ca", 4);
	keys("t\t");
	screen("Tab: one name, a blank after", "$ cat", 6);
	keys("no\t");
	screen("an argument: files", "$ cat notes.txt", 16);
	keys("; co\t");
	screen("after ;: a command, a directory: no blank", "$ cat notes.txt ; copy/", 23);
	keys("\025c\t\t");
	eqs("  five names in columns of 7", row(V.cy - 1), "cat    cal    cd     copy/  cp");
	keys("\r");

	/* limits */
	fresh(80);
	ed_start(&E, "");
	for (int i = 0; i < ED_LINE + 50; i++) ed_key(&E, 'a');
	eqi("the line stops at ED_LINE", E.len, ED_LINE);
	keys("\r");
	ed_free(&E);

	printf("ed: %d checks ok, %d WRONG\n", n_ok, bad);
	return bad ? 1 : 0;
}
