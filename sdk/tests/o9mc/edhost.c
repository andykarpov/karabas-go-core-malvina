/* О9.6 o9sc: the editors' core (apps/common/edcore.c) on the host. Random keys against a model (the text as one
 * string, the cursor an offset): after each the text (ed_save) and the cursor the model's; then all undone: the first
 * text, all redone: the last. Memory failing at the n-th allocation of a key: the text and the cursor as before it.
 * The moves by words, columns with tabs, the selection, the clipboard, F5 / F6 / F8, the search, CRLF kept. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "edcore.h"
#include "keys.h"

static int checks, bad;
static void eq(const char *what, long got, long want)
{
	checks++;
	if (got != want) { bad++; printf("WRONG %s: %ld, want %ld\n", what, got, want); }
}
static void eqs(const char *what, const char *got, const char *want)
{
	checks++;
	if (strcmp(got, want)) { bad++; printf("WRONG %s: \"%s\", want \"%s\"\n", what, got, want); }
}
/* the allocations, failing when told */
int fail_at = -1, allocs, fail_on;          /* fail_on: all from fail_at on fail (memory staying short) */
static int failing(void) { if (fail_at < 0) return 0; int n = allocs++; return fail_on ? n >= fail_at : n == fail_at; }
void *t_malloc(size_t n) { return failing() ? 0 : malloc(n); }
void *t_realloc(void *p, size_t n) { return failing() ? 0 : realloc(p, n); }
void *t_calloc(size_t a, size_t b) { return failing() ? 0 : calloc(a, b); }

static char out[1 << 16];
static const char *text(const struct ed *e) { int32_t n = ed_save(e, out); out[n] = 0; return out; }
static int32_t off2(const struct ed *e, int32_t y, int32_t x) { int32_t o = 0; for (int32_t i = 0; i < y; i++) o += e->l[i].n + 1; return o + x; }
static int32_t offset(const struct ed *e) { int32_t o = 0; for (int32_t i = 0; i < e->y; i++) o += e->l[i].n + 1; return o + e->x; }

/* the model: ASCII text, the cursor */
static char M[1 << 16];
static int32_t mn, mc;
static void m_ins(const char *t, int32_t n) { memmove(M + mc + n, M + mc, (size_t)(mn - mc)); memcpy(M + mc, t, (size_t)n); mn += n; mc += n; M[mn] = 0; }
static void m_del(int32_t a, int32_t b) { memmove(M + a, M + b, (size_t)(mn - b)); mn -= b - a; M[mn] = 0; if (mc > a) mc = mc >= b ? mc - (b - a) : a; }
static int32_t m_bol(void) { int32_t i = mc; while (i > 0 && M[i - 1] != '\n') i--; return i; }

/* the model's selection: an anchor ma (-1 none); F3's mark; a kept block ma..mb */
static int32_t ma = -1, mb;
static int mark, kept;
static char MC[1 << 16];
static int32_t nmc;
static int m_sel(int32_t *a, int32_t *b)
{
	if (ma < 0) return 0;
	int32_t o = kept ? mb : mc;
	*a = ma < o ? ma : o; *b = ma < o ? o : ma;
	return *a < *b;
}
static void m_put(int32_t at, const char *t, int32_t n) { int32_t c = mc; mc = at; m_ins(t, n); mc = c >= at ? c + n : c; }
static void m_cut(int32_t a, int32_t b) { m_del(a, b); mc = a; ma = -1; mark = kept = 0; }
static void m_typed(const char *t, int32_t n, int unused)
{
	int32_t a, b;
	(void)unused;
	if (kept) { kept = 0; ma = -1; }
	if (m_sel(&a, &b)) m_del(a, b), mc = a;
	m_ins(t, n);
	ma = -1; mark = kept = 0;
}
static void m_move(int32_t c, uint32_t sh)
{
	if (sh) { if (ma < 0 || kept) ma = mc; kept = 0; }
	else if (!mark && !kept) ma = -1;
	mc = c;
}
/* struct ed_undo starts with its next */
static int32_t count_undo(const struct ed *e) { int32_t n = 0; for (const struct ed_undo *u = e->u; u; u = *(struct ed_undo *const *)u) n++; return n; }
static int agree(const struct ed *e, int i, uint32_t r)
{
	for (int32_t y = 0; y < e->nl; y++)
		if (e->l[y].n < 0 || e->l[y].n >= e->l[y].cap || e->l[y].s[e->l[y].n]) { printf("WRONG at key %d (%u): line %d broken\n", i, r, y); return 0; }
	if (e->y < 0 || e->y >= e->nl || e->x < 0 || e->x > e->l[e->y].n) { printf("WRONG at key %d (%u): the cursor out\n", i, r); return 0; }
	if (strcmp(text(e), M) || offset(e) != mc) { printf("WRONG at key %d (%u): \"%s\" @%d, want \"%s\" @%d\n", i, r, out, offset(e), M, mc); return 0; }
	int32_t y1, x1, y2, x2, a, b;
	int hs = ed_sel(e, &y1, &x1, &y2, &x2), hm = m_sel(&a, &b);
	if (hs != hm || (hs && (off2(e, y1, x1) != a || off2(e, y2, x2) != b))) { printf("WRONG at key %d (%u): the selection %d %d..%d, want %d %d..%d\n", i, r, hs, hs ? off2(e, y1, x1) : 0, hs ? off2(e, y2, x2) : 0, hm, a, b); return 0; }
	return 1;
}

static uint32_t rnd = 7;
static uint32_t rn(uint32_t n) { rnd = rnd * 1103515245u + 12345u; return (rnd >> 8) % n; }

int main(void)
{
	static struct ed E;
	eq("init", ed_init(&E), 0);
	eqs("empty", text(&E), "");

	/* 1. random keys against the model: moves with and without Shift, characters, Enter, Tab, BS, Del, Ctrl+A / C /
	 * X / V, F3 (mark, kept, none), F5, F6, F8, Ctrl+Z at once redone; the text, the cursor, the selection each key */
	const char *start = "int main(void)\n{\n\treturn 0;\n}\n";
	ed_load(&E, start, (int32_t)strlen(start));
	strcpy(M, start); mn = (int32_t)strlen(M); mc = 0;
	E.undo_max = 1 << 30;                       /* all kept: undone to the start */
	static char last[1 << 16];
	int ok = 1;
	for (int i = 0; i < 20000 && ok; i++) {
		uint32_t r = rn(1000), sh = rn(4) == 0 ? K_SHIFT : 0;
		int32_t s1, s2, has = m_sel(&s1, &s2);
		if (r < 300) {                              /* a character */
			uint32_t k = "abc xyz_(){};"[rn(13)];
			char c = (char)k;
			ed_key(&E, k, 20);
			m_typed(&c, 1, 0);
		} else if (r < 340) {                       /* Enter: the indent from before the cursor, then the selection gone */
			int32_t b0 = m_bol(), n = 0;
			char t[64];
			t[n++] = '\n';
			for (int32_t j = b0; j < mc && (M[j] == ' ' || M[j] == '\t') && n < 64; j++) t[n++] = M[j];
			ed_key(&E, K_ENTER, 20);
			m_typed(t, n, 0);
		} else if (r < 360) { ed_key(&E, K_TAB, 20); m_typed("\t", 1, 0); }
		else if (r < 490) {                         /* BS / Del */
			int bs = r < 440;
			ed_key(&E, bs ? K_BS : K_DEL, 20);
			if (kept) { ma = -1; kept = 0; mark = 0; has = 0; }
			if (has) m_cut(s1, s2);
			else if (bs && mc) m_cut(mc - 1, mc);
			else if (!bs && mc < mn) m_cut(mc, mc + 1);   /* nothing to delete: nothing changes */
		}
		else if (r < 580) { ed_key(&E, K_LEFT | sh, 20); m_move(mc ? mc - 1 : 0, sh); }
		else if (r < 680) { ed_key(&E, K_RIGHT | sh, 20); m_move(mc < mn ? mc + 1 : mn, sh); }
		else if (r < 720) { ed_key(&E, K_HOME | sh, 20); m_move(m_bol(), sh); }
		else if (r < 760) { int32_t c = mc; while (c < mn && M[c] != '\n') c++; ed_key(&E, K_END | sh, 20); m_move(c, sh); }
		else if (r < 780) { ed_key(&E, K_CTRL | 'a', 20); ma = 0; mc = mn; mark = kept = 0; }
		else if (r < 800) { ed_key(&E, K_CTRL | 'c', 20); if (has) { memcpy(MC, M + s1, (size_t)(s2 - s1)); nmc = s2 - s1; } }
		else if (r < 815) { ed_key(&E, K_CTRL | 'x', 20); if (has) { memcpy(MC, M + s1, (size_t)(s2 - s1)); nmc = s2 - s1; m_cut(s1, s2); } }
		else if (r < 835) { ed_key(&E, K_CTRL | 'v', 20); if (nmc) m_typed(MC, nmc, 0); }
		else if (r < 880) {                         /* F3 */
			ed_key(&E, K_F3, 20);
			if (kept) { kept = 0; ma = -1; }
			else if (mark) { mark = 0; mb = mc; kept = 1; if (ma == mb) { kept = 0; ma = -1; } }
			else { mark = 1; kept = 0; ma = mc; }
		} else if (r < 940) {                       /* F5 / F6 */
			int mv = r >= 910;
			ed_key(&E, mv ? K_F6 : K_F5, 20);
			if (has && (mc < s1 || mc > s2)) {
				int32_t c = mc, n = s2 - s1;
				static char t[1 << 16];
				memcpy(t, M + s1, (size_t)n);
				m_put(c, t, n);
				if (mv) { int32_t d = c < s1 ? n : 0; m_del(s1 + d, s2 + d); if (c > s2) c -= n; }
				ma = c; mb = c + n; kept = 1; mark = 0; mc = c;
			}
		} else if (r < 960) { ed_key(&E, K_F8, 20); if (has) m_cut(s1, s2); }
		else {                                      /* Ctrl+Z, Ctrl+Y: the text as it was; the cursor from the editor */
			strcpy(last, M);
			int u = ed_key(&E, K_CTRL | 'z', 20);
			ed_key(&E, K_CTRL | 'y', 20);
			(void)u;
			ma = -1; mark = kept = 0;
			mc = offset(&E);
		}
		if (!agree(&E, i, r)) ok = 0;
	}
	eq("20000 random keys: the text, the cursor, the selection as the model's", ok, 1);
	strcpy(last, M);
	int n = 0;
	while (ed_undo(&E)) n++;
	eqs("all undone: the first text", text(&E), start);
	eq("  the undo list counted (empty)", E.nu, (long)count_undo(&E));
	while (ed_redo(&E)) n--;
	eqs("all redone: the last", text(&E), last);
	eq("  as many groups", n, 0);
	eq("  the undo list counted", E.nu, (long)count_undo(&E));

	/* 2. memory failing at each allocation of a key's: the editor as before (text, cursor, selection) */
	struct { const char *what; uint32_t k; int sel; int32_t y, x; } ks[] = {
		{ "a character", 'x', 0, 1, 2 }, { "a character over a selection", 'x', 1, 1, 2 }, { "Enter", K_ENTER, 0, 1, 2 },
		{ "Enter over a selection", K_ENTER, 1, 1, 2 }, { "BS (lines joined)", K_BS, 0, 1, 0 }, { "Del", K_DEL, 0, 1, 2 },
		{ "Ctrl+V of lines", K_CTRL | 'v', 0, 1, 2 }, { "Ctrl+V over a selection", K_CTRL | 'v', 1, 1, 2 },
		{ "Ctrl+X", K_CTRL | 'x', 1, 1, 2 }, { "F8", K_F8, 1, 1, 2 },
		{ "F5 after", K_F5, 2, 2, 2 }, { "F6 after", K_F6, 2, 2, 2 }, { "F5 before", K_F5, 2, 0, 0 }, { "F6 before", K_F6, 2, 0, 0 },
	};
	int fails = 0, same = 1;
	for (unsigned w = 0; w < sizeof ks / sizeof *ks; w++)
		for (int at = 0; at < 16; at++) {
			ed_load(&E, "ab\n\tcd\nef", 9);
			free(E.clip); E.clip = strdup("P\nQ\nR"); E.nclip = 5;
			if (ks[w].sel == 1) { E.ay = 0; E.ax = 1; }                         /* "b\n\tc" with the cursor at (1, 2) */
			if (ks[w].sel == 2) { E.ay = 1; E.ax = 0; E.by = 1; E.bx = 3; E.kept = 1; }   /* "\tcd" kept */
			E.y = ks[w].y; E.x = ks[w].x;
			strcpy(last, text(&E));
			struct ed was = E;
			allocs = 0; fail_at = at;
			ed_key(&E, ks[w].k, 20);
			fail_at = -1;
			if (E.oom) {
				fails++;
				if (strcmp(text(&E), last) || E.y != was.y || E.x != was.x || E.ay != was.ay || E.ax != was.ax || E.kept != was.kept || E.nu != 0 || E.u) {
					same = 0; printf("WRONG no memory at %d in %s: \"%s\" @%d,%d sel %d,%d\n", at, ks[w].what, out, E.y, E.x, E.ay, E.ax);
				}
			} else if (allocs > at) { same = 0; printf("WRONG %s: allocation %d failed unseen\n", ks[w].what, at); }
		}
	eq("no memory at each allocation of 14 keys: the editor as before", same, 1);
	/* the memory staying short from an allocation on: F5 / F6 never lose the block (inserted first, a delete
	 * undone needs no memory) */
	int kept_text = 1;
	for (unsigned w = 10; w < 14; w++)
		for (int at = 0; at < 16; at++) {
			ed_load(&E, "ab\n\tcd\nef", 9);
			E.ay = 0; E.ax = 1; E.by = 1; E.bx = 2; E.kept = 1;   /* "b\n\tc": lines joined, made again */
			E.y = ks[w].y; E.x = ks[w].x;
			allocs = 0; fail_at = at; fail_on = 1;
			ed_key(&E, ks[w].k, 20);
			fail_at = -1; fail_on = 0;
			if (E.oom && strcmp(text(&E), "ab\n\tcd\nef")) { kept_text = 0; printf("WRONG short memory from %d in %s: \"%s\"\n", at, ks[w].what, out); }
		}
	eq("  memory short from each allocation on: F5 / F6 keep the text", kept_text, 1);
	eq("  failures met", fails > 40, 1);
	/* undo / redo with no memory: the lists true (what is undone is redoable) */
	int good = 1;
	for (int at = 0; at < 8; at++) {
		ed_load(&E, "ab\ncd", 5);
		E.y = 1; E.x = 0;
		ed_key(&E, K_BS, 20);                       /* "abcd" */
		E.ay = 0; E.ax = 1; E.y = 0; E.x = 3;
		ed_key(&E, K_ENTER, 20);                    /* "a\nd": a delete and an insert in a group */
		strcpy(last, text(&E));
		allocs = 0; fail_at = at;
		ed_undo(&E);
		fail_at = -1;
		while (ed_undo(&E)) ;
		if (strcmp(text(&E), "ab\ncd")) { good = 0; printf("WRONG undo failing at %d, then all: \"%s\"\n", at, out); }
		while (ed_redo(&E)) ;
		if (strcmp(text(&E), last)) { good = 0; printf("WRONG then all redone: \"%s\"\n", out); }
	}
	eq("undo with no memory half way: undo again finishes, redo all gives the text", good, 1);

	/* the undo list's most: whole groups dropped (a group: a space and a word), the rest undoes to a text typed
	 * before, ending at a word */
	ed_load(&E, "", 0);
	E.undo_max = 40;
	const char *words = "one two three four five six seven eight nine ten eleven twelve";
	for (const char *c = words; *c; c++) ed_key(&E, (uint32_t)(uint8_t)*c, 20);
	eq("  the list kept short", E.nu <= 40 && E.nu == count_undo(&E), 1);
	while (ed_undo(&E)) ;
	text(&E);
	eq("  all undone: a start of the words, at a word's end", !strncmp(words, out, strlen(out)) && strlen(out) > 0 && words[strlen(out)] == ' ' && out[strlen(out) - 1] != ' ', 1);

	/* 3. columns, moves, the selection, the clipboard, blocks, the search, CRLF */
	{ const char *t = "a\tb\nЖук жил\r\nend"; ed_load(&E, t, (int32_t)strlen(t)); }
	eq("CRLF seen", E.crlf, 1);
	eq("ed_col: after a tab", ed_col(&E, 0, 2), 8);
	eq("ed_x_at: in the tab: before it", ed_x_at(&E, 0, 5), 1);
	eq("ed_col: Cyrillic by characters", ed_col(&E, 1, 6), 3);
	E.y = 0; E.x = 2; E.want = 8;
	ed_key(&E, K_DOWN, 20);
	eq("Down keeps the column (8: the end of a 7-character line)", E.x, (long)strlen("Жук жил"));
	ed_key(&E, K_HOME, 20);
	ed_key(&E, K_RIGHT | K_CTRL, 20);
	eq("Ctrl+Right: the next word", E.x, (long)strlen("Жук "));
	ed_key(&E, K_LEFT | K_CTRL, 20);
	eq("Ctrl+Left: back", E.x, 0);
	ed_key(&E, K_RIGHT | K_SHIFT, 20); ed_key(&E, K_RIGHT | K_SHIFT, 20); ed_key(&E, K_RIGHT | K_SHIFT, 20);
	eq("Shift+Right x3: Жук selected", ed_selected(&E, 1, 0) && ed_selected(&E, 1, 4) && !ed_selected(&E, 1, 6), 1);
	ed_key(&E, K_CTRL | 'c', 20);
	eq("  Ctrl+C", E.nclip == 6 && !memcmp(E.clip, "Жук", 6), 1);
	ed_key(&E, K_END | K_CTRL, 20);
	ed_key(&E, K_CTRL | 'v', 20);
	eqs("  Ctrl+End, Ctrl+V; saved with CRLF", text(&E), "a\tb\r\nЖук жил\r\nendЖук");
	ed_key(&E, 'Q', 20);
	eqs("  typed over nothing", text(&E), "a\tb\r\nЖук жил\r\nendЖукQ");
	ed_key(&E, K_CTRL | 'a', 20);
	ed_key(&E, 'z', 20);
	eqs("Ctrl+A, z: all replaced", text(&E), "z");
	ed_key(&E, K_CTRL | 'z', 20);
	eqs("  Ctrl+Z: back", text(&E), "a\tb\r\nЖук жил\r\nendЖукQ");

	ed_load(&E, "one two three", 13);
	E.x = 4; ed_key(&E, K_F3, 20);
	E.x = 7; ed_key(&E, K_RIGHT, 20);       /* the mark: the moves select (two + the space) */
	eq("F3: the moves select", ed_selected(&E, 0, 4) && ed_selected(&E, 0, 7) && !ed_selected(&E, 0, 8), 1);
	ed_key(&E, K_F3, 20);
	ed_key(&E, K_END, 20);
	eq("  F3 again: the block kept as the cursor goes", ed_selected(&E, 0, 4), 1);
	ed_key(&E, K_F3, 20);
	eq("  a third time: none", ed_selected(&E, 0, 4), 0);
	ed_load(&E, "one two three", 13);
	E.x = 4; ed_key(&E, K_F3, 20);          /* "two " marked, kept */
	for (int i = 0; i < 4; i++) ed_key(&E, K_RIGHT, 20);
	ed_key(&E, K_F3, 20);
	ed_key(&E, K_END, 20);
	eq("F3 move F3: the block kept as the cursor goes", ed_selected(&E, 0, 4) && ed_selected(&E, 0, 7) && !ed_selected(&E, 0, 8) && E.x == 13, 1);
	ed_key(&E, K_F5, 20);
	eqs("  F5: copied to the cursor", text(&E), "one two threetwo ");
	eq("  the copy kept, the cursor at its start", E.kept && E.x == 13 && ed_selected(&E, 0, 13) && !ed_selected(&E, 0, 4), 1);
	ed_key(&E, K_HOME, 20);
	ed_key(&E, K_F6, 20);
	eqs("  Home, F6: moved there", text(&E), "two one two three");
	ed_key(&E, K_CTRL | 'z', 20);
	eqs("  Ctrl+Z: the move undone at once", text(&E), "one two threetwo ");
	ed_load(&E, "one two three", 13);
	E.x = 4; ed_key(&E, K_F3, 20);
	for (int i = 0; i < 4; i++) ed_key(&E, K_RIGHT, 20);
	ed_key(&E, K_F3, 20);
	ed_key(&E, K_END, 20);
	ed_key(&E, K_F6, 20);
	eqs("  F6 to after it", text(&E), "one threetwo ");
	ed_key(&E, 'x', 20);
	eqs("  typed: not over the kept block", text(&E), "one threextwo ");
	ed_load(&E, "one two three", 13);
	E.ay = 0; E.ax = 0; E.y = 0; E.x = 4;   /* "one " selected by Shift: the cursor at its end */
	ed_key(&E, K_F5, 20);
	eqs("F5 with the cursor at the selection's end: nothing (inside)", text(&E), "one two three");

	ed_load(&E, "ab\ncd\nef", 8);
	E.ay = 0; E.ax = 0; E.y = 0; E.x = 2;   /* "ab" */
	ed_key(&E, K_F8, 20);
	eqs("F8: the selection deleted", text(&E), "\ncd\nef");
	ed_key(&E, K_CTRL | 'z', 20);
	eqs("  undone", text(&E), "ab\ncd\nef");
	eqs("BS at a line's start: joined", (E.y = 1, E.x = 0, ed_key(&E, K_BS, 20), text(&E)), "abcd\nef");
	ed_key(&E, K_END, 20); ed_key(&E, K_DEL, 20);
	eqs("Del at a line's end: joined", text(&E), "abcdef");
	{ const char *t = "Жук"; ed_load(&E, t, (int32_t)strlen(t)); }
	ed_key(&E, K_END, 20); ed_key(&E, K_BS, 20); ed_key(&E, K_HOME, 20); ed_key(&E, K_DEL, 20);
	eqs("BS, Del: by characters", text(&E), "у");
	ed_key(&E, 0x416, 20); ed_key(&E, 0x1F600, 20);
	eqs("typed: Ж and a 4-byte character", text(&E), "Ж\xF0\x9F\x98\x80у");
	{ const char *t = "Жук"; ed_load(&E, t, (int32_t)strlen(t)); }
	ed_key(&E, K_INS, 20); ed_key(&E, 'M', 20); ed_key(&E, 0x451, 20); ed_key(&E, K_END, 20); ed_key(&E, '!', 20);
	eqs("Ins: replace (by characters; at the end: added)", text(&E), "Mёк!");
	ed_key(&E, K_CTRL | 'z', 20);
	eqs("  an undo: the \"!\" out (after a move: a new group)", text(&E), "Mёк");
	ed_key(&E, K_CTRL | 'z', 20);
	eqs("  another: the word as before", text(&E), "Жук");
	ed_key(&E, K_INS, 20); ed_key(&E, K_HOME, 20); ed_key(&E, 'a', 20);
	eqs("  Ins again: insert", text(&E), "aЖук");

	{ const char *t = "Мама мыла раму.\nМАМА!"; ed_load(&E, t, (int32_t)strlen(t)); }
	eq("find (case folded, Cyrillic)", ed_find(&E, "мама", 1) && E.y == 0 && E.x == (int32_t)strlen("Мама") && E.ax == 0, 1);
	eq("  again: the next (the second line)", ed_find(&E, "мама", 1) && E.y == 1 && E.ax == 0, 1);
	eq("  again: round to the first", ed_find(&E, "мама", 1) && E.y == 0, 1);
	eq("  exact case: МАМА only", ed_find(&E, "МАМА", 0) && E.y == 1, 1);
	eq("  none", ed_find(&E, "папа", 1), 0);
	ed_goto(&E, 2);
	eq("goto 2", E.y == 1 && E.x == 0, 1);
	ed_load(&E, "", 0);
	for (int i = 0; i < 50; i++) ed_key(&E, K_ENTER, 20);
	E.y = 40; ed_view(&E, 10, 20);
	eq("ed_view: the cursor in the view", E.top == 21, 1);
	E.y = 3; ed_view(&E, 10, 20);
	eq("  up", E.top, 3);
	ed_key(&E, K_PGDN, 20);
	eq("PgDn: 19 lines", E.y, 22);

	ed_free(&E);
	printf("o9ed: %d checks, %d wrong\n", checks, bad);
	return bad != 0;
}
