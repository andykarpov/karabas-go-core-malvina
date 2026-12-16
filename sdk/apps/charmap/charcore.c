/* Malvina OS: «Таблица символов» (Б1.6) - the core: the font files, a font's characters, the groups, UTF-8, the
 * Unicode names (cnames.h: tools/mkcharnames.py), «Перейти», the grid's moves, the settings. No OS calls. */
#include <stdio.h>
#include <string.h>
#include "charcore.h"
#include "cnames.h"

/* ---------------------------------------------------------------- the font files */
static const char *const STYLE_SUFFIX[4] = { "", "Bold", "Italic", "BoldItalic" };

int cc_face_parse(const char *file, struct cc_face *f)
{
	size_t n = strlen(file);
	if (n < 7 || n >= sizeof f->file || strcmp(file + n - 4, ".mvf")) return 0;
	const char *dash = 0;
	for (const char *p = file; p < file + n - 4; p++) if (*p == '-') dash = p;
	if (!dash || dash == file) return 0;
	int px = 0;
	for (const char *p = dash + 1; p < file + n - 4; p++) {
		if (*p < '0' || *p > '9' || px > 99) return 0;
		px = px * 10 + (*p - '0');
	}
	if (px < 6 || px > 99) return 0;
	const char *fe = dash;                  /* the family's end: before -Bold / -Italic / -BoldItalic */
	int style = 0;
	for (int s = 1; s < 4; s++) {
		size_t l = strlen(STYLE_SUFFIX[s]);
		if ((size_t)(dash - file) > l + 1 && dash[-(int)l - 1] == '-' && !strncmp(dash - l, STYLE_SUFFIX[s], l)) { fe = dash - l - 1; style = s; }
	}
	if (fe == file) return 0;
	for (const char *p = file; p < fe; p++) if (*p == '-') return 0;   /* "-Bold-16.mvf" */
	int k = 0;                              /* "MalvinaSans" -> "Malvina Sans" */
	for (const char *p = file; p < fe && k < (int)sizeof f->family - 2; p++) {
		if (p > file && *p >= 'A' && *p <= 'Z' && p[-1] >= 'a' && p[-1] <= 'z') f->family[k++] = ' ';
		f->family[k++] = *p;
	}
	f->family[k] = 0;
	if (!strncmp(f->family, "Liberation ", 11)) {   /* О15.10: an old disk's fonts (before f1bbb41) are the same glyphs */
		char t[sizeof f->family];
		snprintf(t, sizeof t, "Malvina %s", f->family + 11);
		memcpy(f->family, t, sizeof t);
	}
	memcpy(f->file, file, n + 1);
	f->bytes = 0;
	f->style = (uint8_t)style;
	f->px = (uint8_t)px;
	return 1;
}
static int face_cmp(const struct cc_face *a, const struct cc_face *b)
{
	int c = strcmp(a->family, b->family);
	if (c) return c;
	if (a->style != b->style) return a->style - b->style;
	return a->px - b->px;
}
void cc_faces_add(struct cc_faces *s, const char *file, uint32_t bytes)
{
	struct cc_face f;
	if (s->n >= CC_FACES || !cc_face_parse(file, &f)) return;
	f.bytes = bytes;
	int k = s->n;
	while (k > 0 && face_cmp(&s->f[k - 1], &f) > 0) { s->f[k] = s->f[k - 1]; k--; }
	if (k > 0 && !face_cmp(&s->f[k - 1], &f)) {   /* the same face twice: kept once */
		for (; k < s->n; k++) s->f[k] = s->f[k + 1];
		return;
	}
	s->f[k] = f;
	s->n++;
}
void cc_faces_drop(struct cc_faces *s, int k)
{
	if (k < 0 || k >= s->n) return;
	for (; k + 1 < s->n; k++) s->f[k] = s->f[k + 1];
	s->n--;
}
int cc_families(const struct cc_faces *s, const char **out, int max)
{
	int n = 0;
	for (int k = 0; k < s->n && n < max; k++)
		if (!n || strcmp(out[n - 1], s->f[k].family)) out[n++] = s->f[k].family;
	return n;
}
int cc_styles(const struct cc_faces *s, const char *fam, int *out)
{
	int n = 0;
	for (int k = 0; k < s->n; k++)
		if (!strcmp(s->f[k].family, fam) && (!n || out[n - 1] != s->f[k].style)) out[n++] = s->f[k].style;
	return n;
}
int cc_sizes(const struct cc_faces *s, const char *fam, int style, int *out, int max)
{
	int n = 0;
	for (int k = 0; k < s->n && n < max; k++)
		if (!strcmp(s->f[k].family, fam) && s->f[k].style == style) out[n++] = s->f[k].px;
	return n;
}
int cc_find(const struct cc_faces *s, const char *fam, int style, int px)
{
	if (!s->n) return -1;
	const char *f = s->f[0].family;
	for (int k = 0; k < s->n; k++) if (!strcmp(s->f[k].family, fam)) { f = s->f[k].family; break; }
	int st[4], ns = cc_styles(s, f, st), use = st[0];
	for (int k = 0; k < ns; k++) if (st[k] == style) use = style;
	int best = -1, bd = 1000;
	for (int k = 0; k < s->n; k++) {
		if (strcmp(s->f[k].family, f) || s->f[k].style != use) continue;
		int d = s->f[k].px > px ? s->f[k].px - px : px - s->f[k].px;
		if (d < bd) { bd = d; best = k; }     /* the same distance: the smaller */
	}
	return best;
}
int cc_loupe(const struct cc_faces *s, int face, int *scale)
{
	if (face < 0 || face >= s->n) return -1;
	int best = face;
	for (int k = 0; k < s->n; k++)
		if (!strcmp(s->f[k].family, s->f[face].family) && s->f[k].style == s->f[face].style && s->f[k].px > s->f[best].px) best = k;
	*scale = s->f[best].px > 16 ? 3 : 4;    /* the glyph in a 32 / 24 px square, 96 px shown */
	return best;
}

/* ---------------------------------------------------------------- a font file's glyph table (tools/mkmvf.py) */
static uint32_t be16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
int cc_mvf_need(const uint8_t *head, uint32_t fsize)   /* the header against the file's size: a cut one refused */
{
	if (fsize < 64 || memcmp(head, "MVF1", 4)) return -1;
	uint32_t n = be16(head + 18), aw = be16(head + 20), ah = be16(head + 22), ab = be32(head + 24), need = 64 + 20 * n;
	if (!n || n > CC_MAX || !aw || !ah || ab != ah * ((aw + 1) / 2) || need + ab > fsize) return -1;
	return (int)need;
}
int cc_mvf(const uint8_t *b, uint32_t len, uint32_t *cps, int max)   /* the table: ascending codes, glyphs in the atlas */
{
	if (len < 64 || memcmp(b, "MVF1", 4)) return -1;
	uint32_t n = be16(b + 18), aw = be16(b + 20), ah = be16(b + 22);
	if (!n || (int)n > max || 64 + 20 * n > len) return -1;
	for (uint32_t k = 0; k < n; k++) {
		const uint8_t *g = b + 64 + 20 * k;
		cps[k] = be32(g);
		if (cps[k] > 0x10FFFF || (k && cps[k] <= cps[k - 1])) return -1;
		if (be16(g + 14) + be16(g + 10) > aw || be16(g + 16) + be16(g + 12) > ah) return -1;   /* ax + w, ay + h */
	}
	return (int)n;
}

/* ---------------------------------------------------------------- groups */
int cc_group_of(uint32_t cp)
{
	if (cp >= 0x20 && cp < 0x7F) return CC_G_LATIN;
	if (cp >= 0xA0 && cp < 0x100) return CC_G_LATIN1;
	if (cp >= 0x100 && cp < 0x180) return CC_G_LATINA;
	if (cp >= 0x400 && cp < 0x530) return CC_G_CYR;
	if (cp >= 0x2190 && cp < 0x2300) return CC_G_MATH;
	if (cp >= 0x2500 && cp < 0x25A0) return CC_G_BOX;
	return CC_G_SIGNS;                      /* the rest: punctuation, currency, №, ™, π, ʸ, ₂, U+FFFD */
}
int cc_group(const uint32_t *cps, int n, int g, uint16_t *idx)
{
	int m = 0;
	for (int k = 0; k < n; k++) if (g == CC_G_ALL || cc_group_of(cps[k]) == g) idx[m++] = (uint16_t)k;
	return m;
}

/* ---------------------------------------------------------------- UTF-8, codes, names */
int cc_utf8(uint32_t c, char *b)
{
	if (c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) c = 0xFFFD;
	if (c < 0x80) { b[0] = (char)c; return 1; }
	if (c < 0x800) { b[0] = (char)(0xC0 | c >> 6); b[1] = (char)(0x80 | (c & 63)); return 2; }
	if (c < 0x10000) { b[0] = (char)(0xE0 | c >> 12); b[1] = (char)(0x80 | (c >> 6 & 63)); b[2] = (char)(0x80 | (c & 63)); return 3; }
	b[0] = (char)(0xF0 | c >> 18); b[1] = (char)(0x80 | (c >> 12 & 63)); b[2] = (char)(0x80 | (c >> 6 & 63)); b[3] = (char)(0x80 | (c & 63));
	return 4;
}
uint32_t cc_utf8_next(const char **pp)
{
	const uint8_t *p = (const uint8_t *)*pp;
	uint32_t c = p[0], need = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : 9;
	if (need == 9) { *pp += 1; return 0xFFFD; }
	c = need ? c & (0x3F >> need) : c;
	for (uint32_t k = 1; k <= need; k++) {
		if ((p[k] & 0xC0) != 0x80) { *pp += 1; return 0xFFFD; }
		c = c << 6 | (p[k] & 63);
	}
	static const uint32_t least[4] = { 0, 0x80, 0x800, 0x10000 };
	if (c < least[need] || c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) { *pp += 1; return 0xFFFD; }
	*pp += need + 1;
	return c;
}
int cc_chars(const char *s)
{
	int n = 0;
	while (*s) { cc_utf8_next(&s); n++; }
	return n;
}
int cc_hex(uint32_t cp, char *b, int size)
{
	char u[4];
	int n = cc_utf8(cp, u), k = 0;
	for (int i = 0; i < n && k + 3 < size; i++) k += snprintf(b + k, (size_t)(size - k), i ? " %02X" : "%02X", (unsigned)(uint8_t)u[i]);
	if (size > 0) b[k < size ? k : size - 1] = 0;
	return k;
}
int cc_name(uint32_t cp, char *b, int size)
{
	int lo = 0, hi = CN_N - 1;
	if (size > 0) b[0] = 0;
	while (lo <= hi) {
		int m = (lo + hi) / 2;
		if (CN_CP[m] < cp) lo = m + 1;
		else if (CN_CP[m] > cp) hi = m - 1;
		else {
			int k = 0;
			for (int i = CN_OFF[m]; i < CN_OFF[m + 1]; i++) {
				const char *w = CN_WORDS + CN_WOFF[CN_SEQ[i]];
				int l = (int)strlen(w);
				if (k + (k ? 1 : 0) + l >= size) break;
				if (k) b[k++] = ' ';
				memcpy(b + k, w, (size_t)l);
				k += l;
			}
			if (size > 0) b[k] = 0;
			return k;
		}
	}
	return 0;
}
static int find(const uint32_t *cps, int n, uint32_t cp)
{
	int lo = 0, hi = n - 1;
	while (lo <= hi) {
		int m = (lo + hi) / 2;
		if (cps[m] < cp) lo = m + 1;
		else if (cps[m] > cp) hi = m - 1;
		else return m;
	}
	return -1;
}
static int hexval(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static int number(const char *s, const char *e, int base, uint32_t *v)   /* 1..6 digits */
{
	if (e <= s || e - s > 7) return 0;
	*v = 0;
	for (; s < e; s++) {
		int d = base == 16 ? hexval(*s) : *s >= '0' && *s <= '9' ? *s - '0' : -1;
		if (d < 0) return 0;
		*v = *v * (uint32_t)base + (uint32_t)d;
	}
	return 1;
}
int cc_goto(const char *s, const uint32_t *cps, int n)
{
	while (*s == ' ') s++;
	const char *e = s + strlen(s);
	while (e > s && e[-1] == ' ') e--;
	if (e == s) return -1;
	uint32_t v;
	if (e - s > 2 && (s[0] == 'U' || s[0] == 'u') && s[1] == '+') return number(s + 2, e, 16, &v) ? find(cps, n, v) : -1;
	if (e - s > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) return number(s + 2, e, 16, &v) ? find(cps, n, v) : -1;
	if (e - s > 3 && s[0] == '&' && s[1] == '#' && e[-1] == ';') {
		if (s[2] == 'x' || s[2] == 'X') return number(s + 3, e - 1, 16, &v) ? find(cps, n, v) : -1;
		return number(s + 2, e - 1, 10, &v) ? find(cps, n, v) : -1;
	}
	const char *p = s;
	uint32_t c = cc_utf8_next(&p);
	int one = p == e;                       /* one character */
	if (number(s, e, 16, &v)) {             /* a code ("2192"); "a", "F": the letter when no such code */
		int k = find(cps, n, v);
		if (k >= 0 || !one) return k;
	}
	return one ? find(cps, n, c) : -1;
}
int cc_append(char *line, int size, uint32_t cp)
{
	char u[4];
	int n = cc_utf8(cp, u), l = (int)strlen(line);
	if (l + n >= size) return 0;
	memcpy(line + l, u, (size_t)n);
	line[l + n] = 0;
	return 1;
}

/* ---------------------------------------------------------------- the grid */
int cc_move(int sel, int n, int cols, int rows, int key)
{
	if (n <= 0) return 0;
	if (cols < 1) cols = 1;
	if (rows < 1) rows = 1;
	switch (key) {
	case CC_LEFT: sel--; break;
	case CC_RIGHT: sel++; break;
	case CC_UP: if (sel >= cols) sel -= cols; break;
	case CC_DOWN: if (sel + cols < n) sel += cols; else if (sel / cols < (n - 1) / cols) sel = n - 1; break;   /* the last row is short */
	case CC_PGUP: { int c0 = sel % cols; sel -= cols * rows; if (sel < 0) sel = c0; break; }   /* the column kept */
	case CC_PGDN: {
		int c0 = sel % cols;
		sel += cols * rows;
		if (sel >= n) { sel = (n - 1) / cols * cols + c0; if (sel >= n) sel = n - 1; }
		break;
	}
	case CC_HOME: sel = 0; break;
	case CC_END: sel = n - 1; break;
	}
	if (sel < 0) sel = 0;
	if (sel >= n) sel = n - 1;
	return sel;
}
int cc_maxtop(int n, int cols, int rows)
{
	if (cols < 1) cols = 1;
	int all = (n + cols - 1) / cols;
	return all > rows ? all - rows : 0;
}
int cc_top(int sel, int top, int n, int cols, int rows)
{
	if (cols < 1) cols = 1;
	if (rows < 1) rows = 1;
	int r = sel / cols, mt = cc_maxtop(n, cols, rows);
	if (r < top) top = r;
	if (r >= top + rows) top = r - rows + 1;
	if (top > mt) top = mt;
	if (top < 0) top = 0;
	return top;
}

/* ---------------------------------------------------------------- the settings */
void cc_cfg_default(struct cc_cfg *c)
{
	memset(c, 0, sizeof *c);
	strcpy(c->family, "Malvina Sans");
	c->px = 16;
	c->group = CC_G_ALL;
	c->cp = 'A';
}
void cc_cfg_read(struct cc_cfg *c, const char *t)
{
	while (*t) {
		const char *e = strchr(t, '\n');
		int l = e ? (int)(e - t) : (int)strlen(t);
		char ln[300];
		if (l < (int)sizeof ln) {
			memcpy(ln, t, (size_t)l);
			ln[l] = 0;
			int v;
			unsigned u;
			if (!strncmp(ln, "font = ", 7) && l - 7 < (int)sizeof c->family && l > 7) strcpy(c->family, ln + 7);
			else if (sscanf(ln, "style = %d", &v) == 1 && v >= 0 && v <= 3) c->style = v;
			else if (sscanf(ln, "size = %d", &v) == 1 && v >= 6 && v <= 99) c->px = v;
			else if (sscanf(ln, "group = %d", &v) == 1 && v >= 0 && v < CC_GROUPS) c->group = v;
			else if (sscanf(ln, "char = %x", &u) == 1 && u <= 0x10FFFF) c->cp = u;
			else if (!strncmp(ln, "line = ", 7) && l - 7 < (int)sizeof c->line) strcpy(c->line, ln + 7);   /* as it is: spaces kept */
		}
		t += l + (e ? 1 : 0);
	}
}
int cc_cfg_write(const struct cc_cfg *c, char *b, int size)
{
	return snprintf(b, (size_t)size, "# The character map's settings (it writes them at its end)\nfont = %s\nstyle = %d\nsize = %d\n"
	                "group = %d\nchar = %04lX\nline = %s\n", c->family, c->style, c->px, c->group, (unsigned long)c->cp, c->line);
}
