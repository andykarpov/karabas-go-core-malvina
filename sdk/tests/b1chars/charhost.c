/* Б1.6 b1chars: charcore.c on the PC (ASan, UBSan): the font files' names, the system fonts' glyph tables (every
 * character named and in a group; broken files refused), UTF-8, the codes, «Перейти», the grid's moves, charmap.cfg.
 *   charhost <sdk/fonts> */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "charcore.h"

static int bad, n_ok;
static void check(const char *what, long got, long want)
{
	if (got == want) { printf("%-70s ok\n", what); n_ok++; }
	else { printf("%-70s %ld, wanted %ld  WRONG\n", what, got, want); bad++; }
}
static void check_s(const char *what, const char *got, const char *want)
{
	if (!strcmp(got, want)) { printf("%-70s ok\n", what); n_ok++; }
	else { printf("%-70s \"%s\", wanted \"%s\"  WRONG\n", what, got, want); bad++; }
}
static uint8_t *load(const char *path, uint32_t *n)
{
	FILE *f = fopen(path, "rb");
	if (!f) return 0;
	fseek(f, 0, SEEK_END);
	long l = ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *b = malloc((size_t)l);
	if (b && fread(b, 1, (size_t)l, f) != (size_t)l) { free(b); b = 0; }
	fclose(f);
	*n = (uint32_t)l;
	return b;
}
static uint32_t cps[CC_MAX];
static int ncp;
static int idx_of(uint32_t cp) { for (int k = 0; k < ncp; k++) if (cps[k] == cp) return k; return -2; }

static void faces(const char *dir)
{
	struct cc_face f;
	check("a face: LiberationSans-Bold-16.mvf", cc_face_parse("LiberationSans-Bold-16.mvf", &f), 1);
	check_s("  its family spaced", f.family, "Liberation Sans");
	check("  bold, 16 px", f.style * 100 + f.px, 116);
	check("a face: LiberationSans-BoldItalic-12.mvf: bold italic", cc_face_parse("LiberationSans-BoldItalic-12.mvf", &f) && f.style == 3 && f.px == 12, 1);
	check("a face: LiberationMono-13.mvf: regular", cc_face_parse("LiberationMono-13.mvf", &f) && f.style == 0 && f.px == 13, 1);
	check_s("  Liberation Mono", f.family, "Liberation Mono");
	check("a face: Foo-Italic-9.mvf", cc_face_parse("Foo-Italic-9.mvf", &f) && f.style == 2 && f.px == 9 && !strcmp(f.family, "Foo"), 1);
	check("a face: Bold-16.mvf: the family Bold", cc_face_parse("Bold-16.mvf", &f) && f.style == 0 && !strcmp(f.family, "Bold"), 1);
	const char *no[] = { "x.mvf", "Foo-.mvf", "Foo-1a.mvf", "-16.mvf", "Foo-16.txt", "Foo-5.mvf", "Foo-100.mvf", "Foo16.mvf",
	                     "-Bold-16.mvf", "AVeryLongFamilyNameThatDoesNotFit-16.mvf", "" };
	int nn = 0;
	for (int k = 0; k < (int)(sizeof no / sizeof *no); k++) nn += cc_face_parse(no[k], &f);
	check("not faces: 11 bad names", nn, 0);

	struct cc_faces s = { .n = 0 };
	DIR *d = opendir(dir);
	struct dirent *de;
	while (d && (de = readdir(d))) cc_faces_add(&s, de->d_name, 0);
	if (d) closedir(d);
	cc_faces_add(&s, "LiberationMono-13.mvf", 0);      /* twice: kept once */
	check("the system fonts: 31 faces", s.n, 31);
	struct cc_faces s2 = s;
	cc_faces_drop(&s2, 0);
	check("drop the first: 30, the next first", s2.n == 30 && !strcmp(s2.f[0].file, s.f[1].file), 1);
	cc_faces_drop(&s2, 29);
	check("drop the last: 29", s2.n == 29 && !strcmp(s2.f[28].file, s.f[29].file), 1);
	cc_faces_drop(&s2, 29);
	cc_faces_drop(&s2, -1);
	check("drop past: none", s2.n, 29);
	struct cc_faces s3 = { .n = 0 };
	cc_faces_add(&s3, "Foo-16.mvf", 12345);
	cc_faces_add(&s3, "Bad.mvf", 1);
	check("a face keeps its file's size", s3.n == 1 && s3.f[0].bytes == 12345, 1);
	int sorted = 1;
	for (int k = 1; k < s.n; k++) {
		int c = strcmp(s.f[k - 1].family, s.f[k].family);
		if (c > 0 || (!c && (s.f[k - 1].style > s.f[k].style || (s.f[k - 1].style == s.f[k].style && s.f[k - 1].px >= s.f[k].px)))) sorted = 0;
	}
	check("  by family, style, size", sorted, 1);
	const char *fam[8];
	int nf = cc_families(&s, fam, 8);
	check("  2 families", nf, 2);
	check_s("  the first Liberation Mono", nf > 0 ? fam[0] : "", "Liberation Mono");
	check_s("  the second Liberation Sans", nf > 1 ? fam[1] : "", "Liberation Sans");
	int st[4], sz[16];
	check("  Sans: 3 styles (regular, bold, italic)", cc_styles(&s, "Liberation Sans", st) * 1000 + st[0] * 100 + st[1] * 10 + st[2], 3012);
	check("  Mono: 2 styles", cc_styles(&s, "Liberation Mono", st) * 100 + st[0] * 10 + st[1], 201);
	int nz = cc_sizes(&s, "Liberation Sans", 0, sz, 16);
	check("  Sans regular: 9 sizes, 10 .. 24", nz * 10000 + sz[0] * 100 + sz[nz - 1], 91024);
	check("  sizes cut to max", cc_sizes(&s, "Liberation Sans", 0, sz, 4), 4);
	check("  Mono bold: 13, 16", cc_sizes(&s, "Liberation Mono", 1, sz, 16) * 10000 + sz[0] * 100 + sz[1], 21316);
	int k = cc_find(&s, "Liberation Mono", 2, 24);
	check("find Mono italic 24: Mono regular 16 (no italic, the nearest)", k >= 0 && s.f[k].style == 0 && s.f[k].px == 16 && !strcmp(s.f[k].family, "Liberation Mono"), 1);
	k = cc_find(&s, "Liberation Sans", 1, 15);
	check("find Sans bold 15: 14 (the same distance: the smaller)", k >= 0 && s.f[k].style == 1 && s.f[k].px == 14, 1);
	k = cc_find(&s, "Nope", 0, 16);
	check("find an unknown family: the first family's", k >= 0 && !strcmp(s.f[k].family, "Liberation Mono") && s.f[k].px == 16, 1);
	check("find in no faces: -1", cc_find(&(struct cc_faces){ .n = 0 }, "Liberation Sans", 0, 16), -1);
	int sc = 0;
	k = cc_loupe(&s, cc_find(&s, "Liberation Sans", 2, 13), &sc);
	check("the loupe of Sans italic 13: italic 24, x3", k >= 0 && s.f[k].style == 2 && s.f[k].px == 24 && sc == 3, 1);
	k = cc_loupe(&s, cc_find(&s, "Liberation Mono", 0, 13), &sc);
	check("the loupe of Mono 13: Mono 16, x4", k >= 0 && s.f[k].px == 16 && sc == 4, 1);
	check("the loupe of no face: -1", cc_loupe(&s, -1, &sc), -1);

	/* every system font: its characters named, each in a group, the groups adding up */
	int all_ok = 1, names_ok = 1, groups_ok = 1;
	char p[512], nm[200];
	for (int i = 0; i < s.n; i++) {
		snprintf(p, sizeof p, "%s/%s", dir, s.f[i].file);
		uint32_t len;
		uint8_t *b = load(p, &len);
		int need = b ? cc_mvf_need(b, len) : -1;
		int n = need > 0 ? cc_mvf(b, (uint32_t)need, cps, CC_MAX) : -1;
		if (n < 500) { all_ok = 0; printf("  %s: %d characters\n", s.f[i].file, n); }
		static uint16_t idx[CC_MAX];
		int sum = 0;
		for (int g = CC_G_LATIN; g < CC_GROUPS; g++) sum += cc_group(cps, n, g, idx);
		if (n > 0 && (sum != n || cc_group(cps, n, CC_G_ALL, idx) != n)) groups_ok = 0;
		for (int j = 0; j < n; j++) if (cc_name(cps[j], nm, sizeof nm) <= 0) { names_ok = 0; printf("  U+%04lX no name\n", (unsigned long)cps[j]); }
		free(b);
	}
	check("all 31 fonts: 500+ characters each", all_ok, 1);
	check("  each character named", names_ok, 1);
	check("  the groups add up to all", groups_ok, 1);
}

static void files(const char *dir)
{
	char p[512];
	snprintf(p, sizeof p, "%s/LiberationSans-16.mvf", dir);
	uint32_t len;
	uint8_t *b = load(p, &len);
	if (!b) { check("LiberationSans-16.mvf read", 0, 1); return; }
	int need = cc_mvf_need(b, len);
	check("Sans 16: header + 506 x 20", need, 64 + 506 * 20);
	ncp = cc_mvf(b, (uint32_t)need, cps, CC_MAX);
	check("  506 characters", ncp, 506);
	check("  the first U+0020", cps[0], 0x20);
	check("  the last U+2593 (no U+FFFD in Liberation)", cps[ncp - 1], 0x2593);
	check("need: the whole file: fine", cc_mvf_need(b, len), need);
	check("need: a file cut in the atlas (BadFont-13): refused", cc_mvf_need(b, len - 1), -1);
	check("need: a file shorter than its table: refused", cc_mvf_need(b, (uint32_t)need - 1), -1);
	check("need: shorter than a header: refused", cc_mvf_need(b, 63), -1);
	check("parse: cut table: refused", cc_mvf(b, (uint32_t)need - 1, cps, CC_MAX), -1);
	check("parse: more than max: refused", cc_mvf(b, (uint32_t)need, cps, 505), -1);
	uint8_t *g = malloc((size_t)need);
	memcpy(g, b, (size_t)need);
	g[0] = 'X';
	check("need: a bad magic: refused", cc_mvf_need(g, len), -1);
	check("parse: a bad magic: refused", cc_mvf(g, (uint32_t)need, cps, CC_MAX), -1);
	memcpy(g, b, (size_t)need);
	g[18] = g[19] = 0;
	check("need: no glyphs: refused", cc_mvf_need(g, len), -1);
	memcpy(g, b, (size_t)need);
	g[18] = 0x10; g[19] = 0x01;             /* 4097 glyphs */
	check("need: too many glyphs: refused", cc_mvf_need(g, 1u << 20), -1);
	memcpy(g, b, (size_t)need);
	memcpy(g + 64 + 20 * 5, b + 64 + 20 * 4, 4);    /* two equal codes */
	check("parse: codes not ascending: refused", cc_mvf(g, (uint32_t)need, cps, CC_MAX), -1);
	memcpy(g, b, (size_t)need);
	g[64 + 20 * 40 + 14] = 0x07; g[64 + 20 * 40 + 15] = 0xD0;      /* glyph 40's ax: 2000 (BadFont-14) */
	check("parse: a glyph right of the atlas: refused", cc_mvf(g, (uint32_t)need, cps, CC_MAX), -1);
	memcpy(g, b, (size_t)need);
	g[64 + 20 * 40 + 16] = 0x7F;                                    /* its ay far down */
	check("parse: a glyph under the atlas: refused", cc_mvf(g, (uint32_t)need, cps, CC_MAX), -1);
	memcpy(g, b, (size_t)need);
	g[64 + 20 * 40 + 10] = 0x7F;                                    /* its width */
	check("parse: a glyph too wide: refused", cc_mvf(g, (uint32_t)need, cps, CC_MAX), -1);
	memcpy(g, b, (size_t)need);
	g[64 + 20 * 40 + 12] = 0x7F;                                    /* its height */
	check("parse: a glyph too tall: refused", cc_mvf(g, (uint32_t)need, cps, CC_MAX), -1);
	memcpy(g, b, (size_t)need);
	g[27] ^= 2;                                                     /* abytes not the atlas' */
	check("need: the atlas' size not aw x ah: refused", cc_mvf_need(g, len), -1);
	memcpy(g, b, (size_t)need);
	g[20] = g[21] = 0;                                              /* no atlas width */
	check("need: aw 0: refused", cc_mvf_need(g, len), -1);
	memcpy(g, b, (size_t)need);
	memcpy(g + 64 + 20 * 50, b + 64 + 20 * 51, 20);                 /* two glyphs swapped (BadFont-16) */
	memcpy(g + 64 + 20 * 51, b + 64 + 20 * 50, 20);
	check("parse: two glyphs swapped: refused", cc_mvf(g, (uint32_t)need, cps, CC_MAX), -1);
	memcpy(g, b, (size_t)need);
	g[64 + 20 * 505] = 0x7F;                /* the last code past U+10FFFF */
	check("parse: a code past U+10FFFF: refused", cc_mvf(g, (uint32_t)need, cps, CC_MAX), -1);
	free(g);
	ncp = cc_mvf(b, (uint32_t)need, cps, CC_MAX);
	free(b);
	static uint16_t idx[CC_MAX];
	check("group Cyrillic: 98", cc_group(cps, ncp, CC_G_CYR, idx), 98);
	check("  the first U+0400", cps[idx[0]], 0x400);
	check("group Latin: 95", cc_group(cps, ncp, CC_G_LATIN, idx), 95);
	check("group Latin-1: 96", cc_group(cps, ncp, CC_G_LATIN1, idx), 96);
	check("group Latin Extended-A: 128", cc_group(cps, ncp, CC_G_LATINA, idx), 128);
	check("group box drawing: 48", cc_group(cps, ncp, CC_G_BOX, idx), 48);
	check("group arrows, math: 12", cc_group(cps, ncp, CC_G_MATH, idx), 12);
	check("group signs: 29 (π, ʸ, ₂ with them)", cc_group(cps, ncp, CC_G_SIGNS, idx), 29);
	check("  of: U+FFFD signs", cc_group_of(0xFFFD), CC_G_SIGNS);
	check("  of: U+221A math", cc_group_of(0x221A), CC_G_MATH);
	check("  of: U+7F signs (not Latin)", cc_group_of(0x7F), CC_G_SIGNS);
	check("  of: U+259F box", cc_group_of(0x259F), CC_G_BOX);
	check("  of: U+25A0 signs", cc_group_of(0x25A0), CC_G_SIGNS);
	check("  of: U+017F Latin A", cc_group_of(0x17F), CC_G_LATINA);
	check("  of: U+0180 signs", cc_group_of(0x180), CC_G_SIGNS);
	check("  of: U+009F signs", cc_group_of(0x9F), CC_G_SIGNS);
	check("  of: U+00A0 Latin-1", cc_group_of(0xA0), CC_G_LATIN1);
	check("  of: U+04FF Cyrillic, U+03FF signs", cc_group_of(0x4FF) * 10 + cc_group_of(0x3FF), CC_G_CYR * 10 + CC_G_SIGNS);
	check("  of: U+2190 math, U+218F signs", cc_group_of(0x2190) * 10 + cc_group_of(0x218F), CC_G_MATH * 10 + CC_G_SIGNS);
	check("  of: U+2500 box, U+24FF signs, U+22FF math", cc_group_of(0x2500) * 100 + cc_group_of(0x24FF) * 10 + cc_group_of(0x22FF),
	      CC_G_BOX * 100 + CC_G_SIGNS * 10 + CC_G_MATH);
	check("  of: U+001F signs, U+0020 Latin", cc_group_of(0x1F) * 10 + cc_group_of(0x20), CC_G_SIGNS * 10 + CC_G_LATIN);
}

static void text(void)
{
	char b[300];
	const uint32_t cp[] = { 0x41, 0x416, 0x2192, 0x1F600 };
	const char *want[] = { "A", "\xD0\x96", "\xE2\x86\x92", "\xF0\x9F\x98\x80" };
	for (int k = 0; k < 4; k++) {
		int n = cc_utf8(cp[k], b);
		b[n] = 0;
		snprintf(b + 10, 60, "utf8 U+%04lX: %d bytes", (unsigned long)cp[k], k + 1);
		check(b + 10, n == k + 1 && !memcmp(b, want[k], (size_t)n), 1);
		const char *p = want[k];
		check("  back", cc_utf8_next(&p) == cp[k] && p == want[k] + k + 1, 1);
	}
	check("utf8 U+D800: U+FFFD", cc_utf8(0xD800, b) == 3 && !memcmp(b, "\xEF\xBF\xBD", 3), 1);
	check("utf8 past U+10FFFF: U+FFFD", cc_utf8(0x110000, b) == 3 && !memcmp(b, "\xEF\xBF\xBD", 3), 1);
	const char *bads[] = { "\xC0\x80", "\xE0\x80\x80", "\xD0", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\x80", "\xFF" };
	int fine = 1;
	for (int k = 0; k < 7; k++) { const char *p = bads[k]; if (cc_utf8_next(&p) != 0xFFFD || p != bads[k] + 1) fine = 0; }
	check("bad UTF-8 (overlong, cut, surrogate, past, lone): U+FFFD, a byte on", fine, 1);
	check("chars of «Жёлтый »: 7", cc_chars("Жёлтый "), 7);
	check("chars of \"\": 0", cc_chars(""), 0);
	check("chars of a bad byte between: 3", cc_chars("a\xFF" "b"), 3);
	cc_hex(0x416, b, sizeof b);
	check_s("hex of Ж", b, "D0 96");
	cc_hex(0x256C, b, sizeof b);
	check_s("hex of ╬", b, "E2 95 AC");
	cc_hex('A', b, sizeof b);
	check_s("hex of A", b, "41");
	cc_hex(0x416, b, 4);
	check_s("hex cut to 4 bytes: a whole byte", b, "D0");
	check("name of Ж", cc_name(0x416, b, sizeof b), 27);
	check_s("  CYRILLIC CAPITAL LETTER ZHE", b, "CYRILLIC CAPITAL LETTER ZHE");
	cc_name(0x20, b, sizeof b);
	check_s("name of U+0020", b, "SPACE");
	cc_name(0x256C, b, sizeof b);
	check_s("name of ╬", b, "BOX DRAWINGS DOUBLE VERTICAL AND HORIZONTAL");
	cc_name(0x2593, b, sizeof b);
	check_s("name of ▓", b, "DARK SHADE");
	cc_name(0x2D, b, sizeof b);
	check_s("name of -", b, "HYPHEN-MINUS");
	check("name cut by words: 9 bytes", cc_name(0x416, b, 9), 8);
	check_s("  CYRILLIC", b, "CYRILLIC");
	check("name of U+1234: none", cc_name(0x1234, b, sizeof b) * 10 + (b[0] == 0), 1);
	check("name of the last: U+2593 found", cc_name(0x2593, b, sizeof b) > 0, 1);
	check("name of U+FFFD: none (no font has it)", cc_name(0xFFFD, b, sizeof b), 0);
	check("name of the first: U+0020 found", cc_name(0x20, b, sizeof b) > 0, 1);

	check("goto 2192", cc_goto("2192", cps, ncp), idx_of(0x2192));
	check("goto U+2192", cc_goto("U+2192", cps, ncp), idx_of(0x2192));
	check("goto u+2192", cc_goto("u+2192", cps, ncp), idx_of(0x2192));
	check("goto 0x2192", cc_goto("0x2192", cps, ncp), idx_of(0x2192));
	check("goto &#8594;", cc_goto("&#8594;", cps, ncp), idx_of(0x2192));
	check("goto &#x2192;", cc_goto("&#x2192;", cps, ncp), idx_of(0x2192));
	check("goto →", cc_goto("→", cps, ncp), idx_of(0x2192));
	check("goto \" 416 \"", cc_goto(" 416 ", cps, ncp), idx_of(0x416));
	check("goto Ж", cc_goto("Ж", cps, ncp), idx_of(0x416));
	check("goto a: no U+000A, the letter", cc_goto("a", cps, ncp), idx_of('a'));
	check("goto 41: A", cc_goto("41", cps, ncp), idx_of('A'));
	check("goto 7: no U+0007, the digit", cc_goto("7", cps, ncp), idx_of('7'));
	check("goto \" \": nothing", cc_goto(" ", cps, ncp), -1);
	check("goto zz: none", cc_goto("zz", cps, ncp), -1);
	check("goto \"\": none", cc_goto("", cps, ncp), -1);
	check("goto U+: none", cc_goto("U+", cps, ncp), -1);
	check("goto U+zz: none", cc_goto("U+zz", cps, ncp), -1);
	check("goto 12345678: none", cc_goto("12345678", cps, ncp), -1);
	check("goto ЖЖ: none", cc_goto("ЖЖ", cps, ncp), -1);
	check("goto 1F600: not in the font", cc_goto("1F600", cps, ncp), -1);
	check("goto &#;: none", cc_goto("&#;", cps, ncp), -1);
	check("goto &#12a;: none", cc_goto("&#12a;", cps, ncp), -1);
	char line[8] = "ab";
	check("append Ж to ab (room 8)", cc_append(line, sizeof line, 0x416), 1);
	check_s("  abЖ", line, "abЖ");
	check("append → (7 bytes and the 0: 8)", cc_append(line, sizeof line, 0x2192), 1);
	check_s("  abЖ→", line, "abЖ→");
	check("append x (the 9th byte): no room", cc_append(line, sizeof line, 'x'), 0);
	check_s("  kept", line, "abЖ→");
	char l2[8] = "abcde";
	check("append Ж (2 more: 7 and the 0): fits", cc_append(l2, sizeof l2, 0x416), 1);
	strcpy(l2, "abcdef");
	check("append Ж (2 more: 8 and the 0): no room", cc_append(l2, sizeof l2, 0x416), 0);
}

static void grid(void)
{
	/* 98 characters, 16 columns, 9 rows on the screen */
	check("right at the last: stays", cc_move(97, 98, 16, 9, CC_RIGHT), 97);
	check("right", cc_move(3, 98, 16, 9, CC_RIGHT), 4);
	check("left at the first: stays", cc_move(0, 98, 16, 9, CC_LEFT), 0);
	check("left over a row's start: the row above's last", cc_move(16, 98, 16, 9, CC_LEFT), 15);
	check("up in the first row: stays", cc_move(5, 98, 16, 9, CC_UP), 5);
	check("up", cc_move(21, 98, 16, 9, CC_UP), 5);
	check("down", cc_move(5, 98, 16, 9, CC_DOWN), 21);
	check("down to a short last row: its last", cc_move(90, 98, 16, 9, CC_DOWN), 97);
	check("down in the last row: stays", cc_move(97, 98, 16, 9, CC_DOWN), 97);
	check("down in the last row's first: stays", cc_move(96, 98, 16, 9, CC_DOWN), 96);
	check("page down past the end: the last row, the column kept (or the last)", cc_move(3, 98, 16, 9, CC_PGDN), 97);
	check("page down past the end: the column kept", cc_move(1, 98, 16, 2, CC_PGDN) * 1000 + cc_move(17, 98, 16, 5, CC_PGDN), 33 * 1000 + 97);
	check("page down in the last row: the column kept", cc_move(81, 98, 16, 9, CC_PGDN), 97);
	check("page down past the end from column 0: the last row's first", cc_move(16, 98, 16, 9, CC_PGDN), 96);
	check("page down: rows x columns on", cc_move(1, 98, 16, 2, CC_PGDN), 33);
	check("page up before the start: the column kept", cc_move(20, 98, 16, 9, CC_PGUP), 4);
	check("page up: rows x columns back", cc_move(90, 98, 16, 2, CC_PGUP), 58);
	check("home", cc_move(50, 98, 16, 9, CC_HOME), 0);
	check("end", cc_move(5, 98, 16, 9, CC_END), 97);
	check("no characters: 0", cc_move(5, 0, 16, 9, CC_END), 0);
	check("no columns: as 1", cc_move(5, 98, 0, 9, CC_DOWN), 6);
	check("maxtop: 7 rows, 3 shown: 4", cc_maxtop(98, 16, 3), 4);
	check("maxtop: all shown: 0", cc_maxtop(98, 16, 9), 0);
	check("maxtop: none: 0", cc_maxtop(0, 16, 9), 0);
	check("maxtop: 96 = 6 rows exactly, 3 shown: 3", cc_maxtop(96, 16, 3), 3);
	check("top: the last row shown", cc_top(97, 0, 98, 16, 3), 4);
	check("top: back to the first", cc_top(0, 4, 98, 16, 3), 0);
	check("top: kept when shown", cc_top(40, 1, 98, 16, 3), 1);
	check("top: the row under the screen: its bottom", cc_top(64, 1, 98, 16, 3), 2);
	check("top: past the last (the window grew): back", cc_top(97, 6, 98, 16, 3), 4);
	check("top: no rows: as 1", cc_top(40, 0, 98, 16, 0), 2);
}

static void cfg(void)
{
	struct cc_cfg c, d;
	cc_cfg_default(&c);
	check_s("default font", c.family, "Liberation Sans");
	check("default 16 px, all, A", c.px * 1000 + c.group * 100 + (c.cp == 'A'), 16001);
	strcpy(c.family, "Liberation Mono");
	c.style = 1; c.px = 13; c.group = CC_G_BOX; c.cp = 0x256C;
	strcpy(c.line, "╔══╗ ");
	char b[600];
	int n = cc_cfg_write(&c, b, sizeof b);
	check("written", n > 0 && n < (int)sizeof b, 1);
	cc_cfg_default(&d);
	cc_cfg_read(&d, b);
	check_s("read: the font", d.family, "Liberation Mono");
	check("read: bold, 13, box, U+256C", d.style * 1000000 + d.px * 10000 + d.group * 1000 + (d.cp == 0x256C), 1137001);
	check_s("read: the line with its space", d.line, "╔══╗ ");
	c.line[0] = 0;
	cc_cfg_write(&c, b, sizeof b);
	strcpy(d.line, "x");
	cc_cfg_read(&d, b);
	check_s("an empty line read empty", d.line, "");
	cc_cfg_default(&d);
	cc_cfg_read(&d, "style = 7\ngroup = 9\nsize = 2\nchar = 110000\nfont = \nline = ab");
	check("bad values: the defaults kept", d.style * 1000 + d.group * 100 + d.px + (d.cp == 'A') * 10000, 10016);
	check_s("  the family kept", d.family, "Liberation Sans");
	check_s("  the last line without a newline: read", d.line, "ab");
	static char longl[700];
	memset(longl, 'x', sizeof longl - 1);
	memcpy(longl, "line = ", 7);
	cc_cfg_default(&d);
	cc_cfg_read(&d, longl);
	check("a line too long: not read", d.line[0], 0);
	cc_cfg_read(&d, "# style = 2\nstyle=2\n\n\ngroup = 3");
	check("comments skipped, no spaces read, empty lines", d.style * 10 + d.group, 23);
}

int main(int argc, char **argv)
{
	if (argc < 2) return 2;
	faces(argv[1]);
	files(argv[1]);
	text();
	grid();
	cfg();
	printf("charhost: %d checks ok, %d wrong\n", n_ok, bad);
	return bad ? 1 : 0;
}
