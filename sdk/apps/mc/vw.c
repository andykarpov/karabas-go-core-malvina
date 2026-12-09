/* Malvina Commander (О9.6): the viewer of F3 (vw.h). A row: walk() from its offset to the next row's, the same walk
 * draws it; up: the line's start (back to "\n", VW_LMAX at most), its rows forward to the one before. */
#include <string.h>
#include "vw.h"
#include "keys.h"

static const uint16_t CP1251[128] = {
	0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021,
	0x20AC, 0x2030, 0x0409, 0x2039, 0x040A, 0x040C, 0x040B, 0x040F,
	0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
	0xFFFD, 0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F,
	0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6, 0x00A7,
	0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
	0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7,
	0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457,
	0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417,
	0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E, 0x041F,
	0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427,
	0x0428, 0x0429, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E, 0x042F,
	0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437,
	0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F,
	0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447,
	0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x044F
};
static const uint16_t CP866[128] = {
	0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417,
	0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E, 0x041F,
	0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427,
	0x0428, 0x0429, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E, 0x042F,
	0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437,
	0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F,
	0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556,
	0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
	0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F,
	0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
	0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B,
	0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
	0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447,
	0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x044F,
	0x0401, 0x0451, 0x0404, 0x0454, 0x0407, 0x0457, 0x040E, 0x045E,
	0x00B0, 0x2219, 0x00B7, 0x221A, 0x2116, 0x00A4, 0x25A0, 0x00A0
};

static int byte(struct vw *v, uint64_t o)
{
	if (o >= v->size) return -1;
	if (o < v->coff || o >= v->coff + v->cn) {
		uint64_t c = o - o % (VW_CACHE / 2);
		uint32_t n = v->size - c < VW_CACHE ? (uint32_t)(v->size - c) : VW_CACHE;
		v->reads++;
		int32_t r = v->read(v->ctx, c, v->cache, n);
		if (r <= 0) { v->err = 1; v->coff = 0; v->cn = 0; v->size = c; return -1; }   /* the text ends before the piece */
		v->coff = c; v->cn = (uint32_t)r;
		if (o >= c + (uint32_t)r) { v->err = 1; v->size = c + (uint32_t)r; return -1; }
	}
	return v->cache[o - v->coff];
}
/* a character at o: its code (BMP; else U+FFFD), its bytes (0: the end) */
static int decode(struct vw *v, uint64_t o, uint32_t *cp)
{
	int b = byte(v, o);
	if (b < 0) return 0;
	if (b < 0x80) { *cp = (uint32_t)b; return 1; }
	if (v->enc == VW_CP1251) { *cp = CP1251[b - 128]; return 1; }
	if (v->enc == VW_CP866) { *cp = CP866[b - 128]; return 1; }
	int more = b >= 0xF0 && b < 0xF8 ? 3 : b >= 0xE0 ? 2 : b >= 0xC2 && b < 0xE0 ? 1 : 0;
	if (b >= 0xF8) more = 0;
	if (!more) { *cp = 0xFFFD; return 1; }
	uint32_t c = (uint32_t)b & (0x3Fu >> more);
	for (int i = 1; i <= more; i++) {
		int x = byte(v, o + (uint64_t)i);
		if (x < 0 || (x & 0xC0) != 0x80) { *cp = 0xFFFD; return 1; }
		c = c << 6 | ((uint32_t)x & 0x3F);
	}
	*cp = c > 0xFFFF ? 0xFFFD : c;
	return more + 1;
}
const char *vw_enc_name(int enc) { return enc == VW_CP1251 ? "CP1251" : enc == VW_CP866 ? "CP866" : "UTF-8"; }

/* ---------------------------------------------------------------- rows */
static void cell(struct scr *s, int x, int y, uint32_t c, int fg, int bg, int attr)
{
	if (x < 0 || x >= s->cols || y < 0 || y >= s->rows) return;
	struct sc_cell *k = &s->cell[y][x];
	k->ch = (uint16_t)c; k->fg = (uint8_t)fg; k->bg = (uint8_t)bg; k->attr = (uint8_t)attr; k->pad = 0;
}
struct pen { struct scr *s; int y, fg, bg, hfg, hbg, cfg, attr; };
static int hit_at(const struct vw *v, uint64_t o) { return v->hitn && o >= v->hit && o < v->hit + v->hitn; }
/* a text row from o: the next row's offset; drawn when p */
static uint64_t walk(struct vw *v, uint64_t o, const struct pen *p)
{
	if (v->hex) {
		uint64_t e = o + 16 < v->size ? o + 16 : v->size;
		if (p) {
			static const char hx[] = "0123456789ABCDEF";
			for (int i = 0; i < 8; i++) cell(p->s, i, p->y, (uint32_t)hx[(o >> (28 - 4 * i)) & 15], p->cfg, p->bg, 0);
			for (uint64_t a = o; a < e; a++) {
				int b = byte(v, a), i = (int)(a - o), x = 10 + i * 3 + (i >= 8);
				int fg = p->fg, bg = p->bg;
				if (b < 0) break;
				if (hit_at(v, a)) { fg = p->hfg; bg = p->hbg; }
				cell(p->s, x, p->y, (uint32_t)hx[b >> 4], fg, bg, 0);
				cell(p->s, x + 1, p->y, (uint32_t)hx[b & 15], fg, bg, 0);
				uint32_t c = (uint32_t)b;
				if (b >= 0x80) c = v->enc == VW_CP1251 ? CP1251[b - 128] : v->enc == VW_CP866 ? CP866[b - 128] : '.';
				if (c < 0x20 || c == 0x7F || c == 0xFFFD) c = '.';
				cell(p->s, 60 + i, p->y, c, fg, bg, 0);
			}
		}
		return e;
	}
	int32_t col = 0;
	uint64_t a = o;
	for (;;) {
		uint32_t c;
		int n = decode(v, a, &c);
		if (!n) return a;
		if (c == '\n') return a + 1;
		if (c == '\r' && byte(v, a + 1) == '\n') { a++; continue; }
		int32_t w = c == '\t' ? (col / 8 + 1) * 8 - col : 1;
		if (v->wrap && col + w > v->w && col > 0) return a;
		if (p) {
			int fg = p->fg, bg = p->bg;
			uint32_t ch = c;
			if (c == '\t') ch = ' ';
			else if (c < 0x20 || c == 0x7F) { ch = '.'; fg = p->cfg; }
			if (hit_at(v, a)) { fg = p->hfg; bg = p->hbg; }
			for (int32_t k = 0; k < w; k++) {
				int32_t x = col + k - (v->wrap ? 0 : v->left);
				if (x >= 0 && x < v->w) cell(p->s, (int)x, p->y, ch, fg, bg, p->attr);
			}
		}
		col += w;
		a += (uint64_t)n;
		if (!v->wrap && a - o >= VW_LMAX) return a;
	}
}
static uint64_t next_row(struct vw *v, uint64_t o) { return walk(v, o, 0); }
static int line_start_at(struct vw *v, uint64_t o) { return o == 0 || byte(v, o - 1) == '\n'; }
static uint64_t line_start(struct vw *v, uint64_t o)    /* the start of the line holding o */
{
	uint64_t lo = o > VW_LMAX ? o - VW_LMAX : 0;
	for (uint64_t a = o; a > lo; a--) if (byte(v, a - 1) == '\n') return a;
	if (lo && v->enc == VW_UTF8) while (lo < o && (byte(v, lo) & 0xC0) == 0x80) lo++;
	return lo;
}
static uint64_t prev_row(struct vw *v, uint64_t t)
{
	if (t == 0) return 0;
	if (v->hex) return t >= 16 ? t - 16 : 0;
	uint64_t r = line_start(v, line_start_at(v, t) ? t - 1 : t);
	for (;;) {
		uint64_t n = next_row(v, r);
		if (n >= t || n <= r) return r;
		r = n;
	}
}
static int64_t count_nl(struct vw *v, uint64_t a, uint64_t b)
{
	int64_t k = 0;
	for (; a < b; a++) { int c = byte(v, a); if (c < 0) break; if (c == '\n') k++; }
	return k;
}
static void recount(struct vw *v)       /* top's line again (counted from the start: a small file only) */
{
	v->line = v->nl >= 0 ? count_nl(v, 0, v->top) + 1 : v->top == 0 ? 1 : -1;
}
uint64_t vw_bottom(struct vw *v)
{
	uint64_t o = v->top;
	for (int i = 0; i < v->h && o < v->size; i++) o = next_row(v, o);
	return o;
}

/* ---------------------------------------------------------------- moves */
static int down(struct vw *v, int k)
{
	uint64_t b = vw_bottom(v);
	int done = 0;
	for (; k > 0 && b < v->size; k--, done++) {
		uint64_t n = next_row(v, v->top);
		if (v->line > 0 && !v->hex && n > v->top && byte(v, n - 1) == '\n') v->line++;
		v->top = n;
		b = next_row(v, b);
	}
	return done;
}
static void up(struct vw *v, int k)
{
	for (; k > 0 && v->top > 0; k--) {
		if (v->line > 1 && !v->hex && byte(v, v->top - 1) == '\n') v->line--;
		v->top = prev_row(v, v->top);
	}
}
static void realign(struct vw *v)       /* a new mode: top at a row's start of it */
{
	if (v->hex) v->top &= ~(uint64_t)15;
	else v->top = line_start(v, v->top);
	recount(v);
}
void vw_open(struct vw *v, uint64_t size, int32_t (*read)(void *, uint64_t, void *, uint32_t), void *ctx, int w, int h)
{
	memset(v, 0, sizeof *v);
	v->read = read; v->ctx = ctx; v->size = size;
	v->wrap = 1; v->w = w; v->h = h; v->line = 1;
	v->nl = v->lines = -1;
	if (size <= VW_COUNT_MAX) {
		v->nl = count_nl(v, 0, v->size);
		v->lines = v->size == 0 ? 0 : v->nl + (byte(v, v->size - 1) != '\n');
	}
}
void vw_size(struct vw *v, int w, int h) { v->w = w; v->h = h; if (!v->hex) v->top = line_start(v, v->top); recount(v); }
void vw_goto_line(struct vw *v, int64_t line)
{
	uint64_t a = 0;
	for (int64_t l = 1; l < line && a < v->size; a++) { int c = byte(v, a); if (c < 0) break; if (c == '\n') l++; }
	v->top = a > v->size ? v->size : a;
	if (v->hex) v->top &= ~(uint64_t)15;
	recount(v);
}
int vw_key(struct vw *v, uint32_t k)
{
	switch (k) {
	case K_DOWN: down(v, 1); return 1;
	case K_UP: up(v, 1); return 1;
	case K_PGDN: case ' ': down(v, v->h > 1 ? v->h - 1 : 1); return 1;
	case K_PGUP: up(v, v->h > 1 ? v->h - 1 : 1); return 1;
	case K_HOME: case K_CTRL | K_HOME: v->top = 0; v->line = 1; v->left = 0; return 1;
	case K_END: case K_CTRL | K_END: {
		while (v->size && byte(v, v->size - 1) < 0) ;      /* a read failing: the end before it */
		uint64_t t = v->hex ? (v->size + 15) & ~(uint64_t)15 : v->size;
		for (int i = 0; i < v->h && t > 0; i++) t = prev_row(v, t);
		v->top = t;
		v->line = v->nl >= 0 ? v->nl - count_nl(v, t, v->size) + 1 : -1;
		return 1;
	}
	case K_LEFT: if (!v->wrap && !v->hex) { v->left = v->left > 8 ? v->left - 8 : 0; } return 1;
	case K_RIGHT: if (!v->wrap && !v->hex) v->left += 8; return 1;
	case K_F2: v->wrap = !v->wrap; v->left = 0; realign(v); return 1;
	case K_F4: v->hex = !v->hex; realign(v); return 1;
	case K_F8: v->enc = (v->enc + 1) % VW_ENCS; realign(v); return 1;
	}
	return 0;
}

/* ---------------------------------------------------------------- the search */
static uint32_t fold(uint32_t c)
{
	if (c >= 'A' && c <= 'Z') return c + 32;
	if (c >= 0x410 && c <= 0x42F) return c + 0x20;
	if (c >= 0x400 && c <= 0x40F) return c + 0x50;
	return c;
}
int vw_find(struct vw *v, const char *s, int f)
{
	uint32_t q[128];
	int nq = 0;
	for (const uint8_t *u = (const uint8_t *)s; *u && nq < 128; ) {   /* the text: UTF-8 */
		uint32_t c = *u++;
		if (c >= 0xC0) {
			int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
			c &= 0x3Fu >> more;
			while (more-- && (*u & 0xC0) == 0x80) c = c << 6 | (*u++ & 0x3F);
		}
		q[nq++] = f ? fold(c) : c;
	}
	if (!nq) return 0;
	uint64_t a = v->hitn && v->hit >= v->top && v->hit < vw_bottom(v) ? v->hit + 1 : v->top;   /* the next, if the found is shown */
	while (a < v->size) {
		uint64_t b = a;
		int i = 0;
		for (; i < nq; i++) {
			uint32_t c;
			int n = decode(v, b, &c);
			if (!n || (f ? fold(c) : c) != q[i]) break;
			b += (uint64_t)n;
		}
		if (i == nq) {
			uint64_t t0 = v->top;
			v->hit = a; v->hitn = b - a;
			if (v->hex) v->top = a & ~(uint64_t)15;
			else {
				uint64_t r = line_start(v, a);
				for (;;) { uint64_t n = next_row(v, r); if (n > a || n <= r) break; r = n; }
				v->top = r;
			}
			if (v->line > 0) v->line += v->top >= t0 ? count_nl(v, t0, v->top) : -count_nl(v, v->top, t0);
			return 1;
		}
		uint32_t c;
		int n = decode(v, a, &c);
		a += n ? (uint64_t)n : 1;
	}
	v->hitn = 0;
	return 0;
}

void vw_draw(struct scr *s, struct vw *v, int y0, int fg, int bg, int hfg, int hbg, int cfg)
{
	uint64_t o = v->top;
	for (int i = 0; i < v->h; i++) {
		sc_fill(s, 0, y0 + i, v->w, 1, ' ', fg, bg);
		if (o >= v->size) continue;
		int bold = !v->hex && line_start_at(v, o) && byte(v, o) == '#';
		struct pen p = { s, y0 + i, fg, bg, hfg, hbg, cfg, bold ? SC_BOLD : 0 };
		o = walk(v, o, &p);
	}
}
