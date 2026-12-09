/* О9.6 o9sc: the viewer's core (apps/mc/vw.c) on the host. The rows against a model of its own (the whole text in
 * memory, split by lines, then by the width): Down to the end and Up back, random moves, End, the line numbers;
 * hex; the encodings; what is drawn; the search (folded, CP1251, across the cache, in a 3 MB file read in pieces);
 * a read failing; a line longer than VW_LMAX. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vw.h"
#include "keys.h"

static int checks, bad;
static void eq(const char *what, long long got, long long want)
{
	checks++;
	if (got != want) { bad++; printf("WRONG %s: %lld, want %lld\n", what, got, want); }
}

/* the files: in memory, or made up (3 MB: "line NNNNNNN of the big file\n") */
static const uint8_t *mem;
static uint64_t memn, fail_from = ~0ull;
static int32_t rd_mem(void *c, uint64_t off, void *b, uint32_t n)
{
	(void)c;
	if (off >= fail_from) return -5;
	if (off + n > memn) n = (uint32_t)(memn - off);
	memcpy(b, mem + off, n);
	return (int32_t)n;
}
#define BIGLINE 29
static int32_t rd_big(void *c, uint64_t off, void *b, uint32_t n)
{
	(void)c;
	char t[64];
	for (uint32_t i = 0; i < n; i++) {
		uint64_t o = off + i, l = o / BIGLINE;
		snprintf(t, sizeof t, "line %07llu of the big file\n", (unsigned long long)l);
		((char *)b)[i] = t[o % BIGLINE];
	}
	return (int32_t)n;
}

/* the model: the rows' offsets and lines */
static uint64_t R[200000];
static int64_t RL[200000];
static int nr;
static uint32_t dec(const uint8_t *s, uint64_t n, uint64_t i, int *len)
{
	uint8_t b = s[i];
	*len = 1;
	if (b < 0x80) return b;
	int more = b >= 0xF0 && b < 0xF8 ? 3 : b >= 0xE0 && b < 0xF0 ? 2 : b >= 0xC2 && b < 0xE0 ? 1 : 0;
	if (!more) return 0xFFFD;
	for (int k = 1; k <= more; k++) if (i + (uint64_t)k >= n || (s[i + (uint64_t)k] & 0xC0) != 0x80) return 0xFFFD;
	*len = more + 1;
	return 0x41;                            /* one column, whatever */
}
static void model(const uint8_t *s, uint64_t n, int w, int wrap)
{
	nr = 0;
	int64_t line = 1;
	for (uint64_t a = 0; a < n; ) {           /* a line: [a, e), its "\n" at e */
		uint64_t e = a;
		while (e < n && s[e] != '\n') e++;
		uint64_t r = a;
		int col = 0;
		R[nr] = r; RL[nr++] = line;
		for (uint64_t i = a; i < e; ) {
			if (s[i] == '\r' && i + 1 == e && e < n) { i++; continue; }
			int len, cw = s[i] == '\t' ? (col / 8 + 1) * 8 - col : 1;
			dec(s, n, i, &len);
			if (wrap && col + cw > w && col > 0) { R[nr] = i; RL[nr++] = line; col = 0; continue; }
			col += cw;
			i += (uint64_t)len;
		}
		a = e + 1;
		line++;
	}
}
static void rnd_text(uint8_t *b, uint64_t n, uint32_t seed)
{
	static const char *parts[] = { "word ", "Слово ", "\t", "x", "\r\n", "\n", "\n", "abcdefghij", "ЖЖЖ", "\xFF", "\t\tz" };
	uint64_t k = 0;
	while (k < n) {
		seed = seed * 1103515245u + 12345u;
		const char *p = parts[(seed >> 8) % 11];
		size_t l = strlen(p);
		if (k + l > n) break;
		memcpy(b + k, p, l);
		k += l;
	}
	while (k < n) b[k++] = 'y';
}

static struct vw V;
static int walk_all(const char *what, int wrap)
{
	int ok = 1, h = V.h;
	int last = nr > h ? nr - h : 0;
	if (V.wrap != wrap) vw_key(&V, K_F2);
	vw_key(&V, K_HOME);
	for (int i = 0; ; i++) {
		if (V.top != R[i] || V.line != RL[i]) { printf("WRONG %s: down, row %d: %llu line %lld, want %llu line %lld\n", what, i, (unsigned long long)V.top, (long long)V.line, (unsigned long long)R[i], (long long)RL[i]); ok = 0; break; }
		uint64_t t = V.top;
		vw_key(&V, K_DOWN);
		if (V.top == t) { if (i != last) { printf("WRONG %s: stopped at row %d, want %d\n", what, i, last); ok = 0; } break; }
	}
	for (int i = last; ok; i--) {
		if (V.top != R[i] || V.line != RL[i]) { printf("WRONG %s: up, row %d: %llu, want %llu\n", what, i, (unsigned long long)V.top, (unsigned long long)R[i]); ok = 0; break; }
		if (!i) break;
		vw_key(&V, K_UP);
	}
	/* random moves against the model's index */
	uint32_t sd = 5;
	int at = 0;
	vw_key(&V, K_HOME);
	for (int j = 0; j < 3000 && ok; j++) {
		sd = sd * 1103515245u + 12345u;
		int r = (int)((sd >> 8) % 20);
		if (r < 7) { vw_key(&V, K_DOWN); at = at < last ? at + 1 : at; }
		else if (r < 13) { vw_key(&V, K_UP); at = at ? at - 1 : 0; }
		else if (r < 16) { vw_key(&V, K_PGDN); at = at + h - 1 < last ? at + h - 1 : last; }
		else if (r < 19) { vw_key(&V, K_PGUP); at = at - (h - 1) > 0 ? at - (h - 1) : 0; }
		else if (sd & 0x10000) { vw_key(&V, K_END); at = last; }
		else { vw_key(&V, K_HOME); at = 0; }
		if (V.top != R[at] || V.line != RL[at]) { printf("WRONG %s: move %d (%d): %llu line %lld, want %llu line %lld\n", what, j, r, (unsigned long long)V.top, (long long)V.line, (unsigned long long)R[at], (long long)RL[at]); ok = 0; }
	}
	return ok;
}

static struct scr S;
static void nout(void *c, const char *s, int n) { (void)c; (void)s; (void)n; }
static int row_is(int y, const char *want)       /* the cells of a row as UTF-8, its blanks at the end cut */
{
	static char b[1024];
	int k = 0;
	for (int x = 0; x < S.cols; x++) {
		uint32_t c = S.cell[y][x].ch;
		if (c < 0x80) b[k++] = (char)c;
		else if (c < 0x800) { b[k++] = (char)(0xC0 | c >> 6); b[k++] = (char)(0x80 | (c & 63)); }
		else { b[k++] = (char)(0xE0 | c >> 12); b[k++] = (char)(0x80 | (c >> 6 & 63)); b[k++] = (char)(0x80 | (c & 63)); }
	}
	while (k && b[k - 1] == ' ') k--;
	b[k] = 0;
	if (strcmp(b, want)) { printf("    row %d: \"%s\"\n    want   \"%s\"\n", y, b, want); return 0; }
	return 1;
}

int main(void)
{
	static uint8_t T[60000];
	rnd_text(T, sizeof T, 11);
	mem = T; memn = sizeof T;
	for (int wrap = 1; wrap >= 0; wrap--) {
		vw_open(&V, memn, rd_mem, 0, 40, 10);
		model(T, memn, 40, wrap);
		eq(wrap ? "60 KB, wrapped at 40: down, up, 3000 moves as the model's" : "  cut (F2): the same", walk_all("text", wrap), 1);
	}
	model(T, memn, 40, 0);
	eq("  lines counted", V.lines, RL[nr - 1]);
	vw_open(&V, memn, rd_mem, 0, 40, 10);
	vw_key(&V, K_END);
	vw_key(&V, K_F2);
	{ long long k = 1; for (uint64_t i = 0; i < V.top; i++) k += T[i] == '\n'; eq("F2 at the end: the top at a line's start, its line", V.line, k); }
	eq("  at a line's start", V.top == 0 || T[V.top - 1] == '\n', 1);

	/* a text ending without "\n", a short one: no scrolling past */
	const char *t2 = "one\ntwo\nthree";
	mem = (const uint8_t *)t2; memn = strlen(t2);
	vw_open(&V, memn, rd_mem, 0, 40, 10);
	vw_key(&V, K_DOWN);
	eq("3 lines on 10 rows: Down does nothing", (long long)V.top, 0);
	eq("  3 lines", V.lines, 3);
	eq("  the bottom: the end", (long long)vw_bottom(&V), (long long)memn);

	/* hex */
	mem = T; memn = 1000;
	vw_open(&V, memn, rd_mem, 0, 80, 10);
	vw_key(&V, K_DOWN); vw_key(&V, K_DOWN); vw_key(&V, K_F4);
	eq("F4: hex, the top at 16", (long long)(V.top % 16), 0);
	vw_key(&V, K_END);
	eq("  End: the last 10 rows of 16", (long long)V.top, (long long)((1000 + 15) / 16 - 10) * 16);
	vw_key(&V, K_UP);
	eq("  Up: 16 back", (long long)V.top, (long long)((1000 + 15) / 16 - 11) * 16);
	sc_init(&S, 80, 12, nout, 0);
	mem = (const uint8_t *)"AB\x01\xC0\xC1 ok\n"; memn = 9;
	vw_open(&V, memn, rd_mem, 0, 80, 10);
	vw_key(&V, K_F4);
	vw_draw(&S, &V, 1, 7, 0, 15, 4, 8);
	eq("  a hex row", row_is(1, "00000000  41 42 01 C0 C1 20 6F 6B  0A                       AB... ok."), 1);
	vw_key(&V, K_F8);
	vw_draw(&S, &V, 1, 7, 0, 15, 4, 8);
	eq("  F8: CP1251 in its text", row_is(1, "00000000  41 42 01 C0 C1 20 6F 6B  0A                       AB.АБ ok."), 1);

	/* drawn: tabs, a control, the encodings, the bold heading, the found highlighted, cut and Right */
	const char *t3 = "# Title\n\tx\x01y\nПривет мир\n";
	mem = (const uint8_t *)t3; memn = strlen(t3);
	vw_open(&V, memn, rd_mem, 0, 80, 10);
	vw_draw(&S, &V, 1, 7, 0, 15, 4, 8);
	eq("drawn: the heading bold", row_is(1, "# Title") && S.cell[1][0].attr == SC_BOLD && S.cell[2][0].attr == 0, 1);
	eq("  a tab, a control as a grey dot", row_is(2, "        x.y") && S.cell[2][9].fg == 8, 1);
	eq("  UTF-8", row_is(3, "Привет мир"), 1);
	eq("find: folded", vw_find(&V, "МИР", 1), 1);
	vw_draw(&S, &V, 1, 7, 0, 15, 4, 8);
	eq("  its line at the top, highlighted", row_is(1, "Привет мир") && V.line == 3 && S.cell[1][7].bg == 4 && S.cell[1][9].bg == 4 && S.cell[1][6].bg == 0 && S.cell[1][10].bg == 0, 1);
	eq("  exact: not", vw_find(&V, "МИР", 0), 0);
	static const uint8_t cp[] = { 'a', ' ', 0xCF, 0xF0, 0xE8, 0xE2, 0xE5, 0xF2, '\n' };   /* "a Привет" in CP1251 */
	mem = cp; memn = sizeof cp;
	vw_open(&V, memn, rd_mem, 0, 80, 10);
	vw_key(&V, K_F8);
	vw_draw(&S, &V, 1, 7, 0, 15, 4, 8);
	eq("CP1251", row_is(1, "a Привет"), 1);
	eq("  found by UTF-8", vw_find(&V, "привет", 1) && V.hit == 2 && V.hitn == 6, 1);
	vw_key(&V, K_F8);
	vw_draw(&S, &V, 1, 7, 0, 15, 4, 8);
	eq("CP866", row_is(1, "a ╧ЁштхЄ"), 1);

	/* the search across the cache's halves; Shift+F7's next; the line numbers after */
	static uint8_t U[20000];
	memset(U, 'q', sizeof U);
	for (int i = 0; i < 20000; i += 50) U[i] = '\n';
	memcpy(U + VW_CACHE / 2 - 3, "needle", 6);
	memcpy(U + VW_CACHE * 2 - 2, "needle", 6);
	mem = U; memn = sizeof U;
	vw_open(&V, memn, rd_mem, 0, 80, 10);
	eq("find across the cache: the first", vw_find(&V, "needle", 0) && V.hit == VW_CACHE / 2 - 3, 1);
	eq("  its line", V.line, (VW_CACHE / 2 - 3 - 1) / 50 + 2);
	eq("  the next", vw_find(&V, "needle", 0) && V.hit == VW_CACHE * 2 - 2, 1);
	eq("  its line", V.line, (VW_CACHE * 2 - 2 - 1) / 50 + 2);
	eq("  no more", vw_find(&V, "needle", 0), 0);
	vw_goto_line(&V, VW_CACHE / 50 + 1);    /* the top just after a piece's border: Up and Down there, no reads again */
	vw_key(&V, K_UP); vw_key(&V, K_UP); vw_key(&V, K_DOWN);   /* the cache settled over the border */
	uint32_t rc = V.reads;
	for (int i = 0; i < 10; i++) { vw_key(&V, K_UP); vw_key(&V, K_DOWN); }
	eq("  Up / Down over a piece's border: no more reads", V.reads - rc, 0);

	/* 3 MB in pieces: the start reads one piece, a page another at most; End, its line not known */
	uint64_t big = 3ull * 1024 * 1024 / BIGLINE * BIGLINE;
	vw_open(&V, big, rd_big, 0, 80, 23);
	eq("3 MB: lines not counted", V.lines, -1);
	vw_draw(&S, &V, 1, 7, 0, 15, 4, 8);
	uint32_t r0 = V.reads;
	vw_key(&V, K_PGDN);
	vw_draw(&S, &V, 1, 7, 0, 15, 4, 8);
	eq("  a page: 1 read at most", V.reads - r0 <= 1, 1);
	eq("  its line", V.line, 23);
	vw_key(&V, K_END);
	eq("  End: the last 23 lines", (long long)V.top, (long long)(big - 23 * BIGLINE));
	eq("  its line not known", V.line, -1);
	vw_key(&V, K_HOME);
	eq("find in 3 MB", vw_find(&V, "line 0100000 ", 0) && V.top == 100000ull * BIGLINE, 1);
	eq("  its line (counted on)", V.line, 100001);

	/* a read failing: the text ends there */
	mem = T; memn = sizeof T; fail_from = 20000;
	vw_open(&V, memn, rd_mem, 0, 40, 10);
	uint32_t rf = V.reads;
	vw_key(&V, K_END);
	eq("a read failing: End tries a few pieces", V.reads - rf <= 12, 1);
	eq("a read failing: the end before its piece", V.err && V.size < 20000 + VW_CACHE && vw_bottom(&V) == V.size, 1);
	fail_from = ~0ull;

	/* a line longer than VW_LMAX, cut: rows of VW_LMAX bytes, Down and Up end */
	static uint8_t L[VW_LMAX * 3 + 10];
	memset(L, 'z', sizeof L);
	L[sizeof L - 1] = '\n';
	mem = L; memn = sizeof L;
	vw_open(&V, memn, rd_mem, 0, 40, 2);
	vw_key(&V, K_F2);
	vw_key(&V, K_DOWN);
	eq("a long line cut: Down by VW_LMAX", (long long)V.top, VW_LMAX);
	vw_key(&V, K_DOWN); vw_key(&V, K_DOWN); vw_key(&V, K_DOWN);
	eq("  to the end", (long long)vw_bottom(&V), (long long)memn);
	for (int i = 0; i < 10; i++) vw_key(&V, K_UP);
	eq("  Up: back to 0", (long long)V.top, 0);
	vw_key(&V, K_RIGHT); vw_key(&V, K_RIGHT);
	eq("  Right: 16 columns", V.left, 16);
	vw_goto_line(&V, 1);

	printf("o9vw: %d checks, %d wrong\n", checks, bad);
	return bad != 0;
}
