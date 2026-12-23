/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О53: riptext.h. As RIPterm 1.54 does it (docs/PLAN.md О53): the colours are the picture's 16, only the places of letters are
 * painted, a blinking letter is a bright one, the same window again leaves the cursor where it is. */
#include <string.h>
#include "bbscore.h"
#include "riptext.h"
#include "ripcell.h"

enum { S_GROUND, S_ESC, S_CSI, S_STR, S_STR_ESC, S_MUSIC, S_ONE };
static const uint8_t CW[5] = { 8, 7, 8, 7, 16 }, CH[5] = { 8, 8, 14, 14, 14 };
static const uint8_t EGA[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };       /* ANSI's order -> the picture's */
#define CELL(g, f, b) (0x80000000u | (uint32_t)(g) | (uint32_t)(f) << 10 | (uint32_t)(b) << 14)
#define COLS(t) ((t)->x1 - (t)->x0 + 1)
#define ROWS(t) ((t)->y1 - (t)->y0 + 1)

/* ---------------------------------------------------------------- the picture */
static void glyph(uint8_t *d, int font, uint32_t c)
{
	static const union { uint8_t b[4]; uint32_t v; } M[16] = {
#define B4(n) { { n & 8 ? 255 : 0, n & 4 ? 255 : 0, n & 2 ? 255 : 0, n & 1 ? 255 : 0 } }
		B4(0), B4(1), B4(2), B4(3), B4(4), B4(5), B4(6), B4(7), B4(8), B4(9), B4(10), B4(11), B4(12), B4(13), B4(14), B4(15) };
	const uint8_t f = c >> 10 & 15, g = c >> 14 & 15, *s = font < 2 ? CELL8[c & 1023] : bb_font[c & 1023] + 1;
	const uint32_t f4 = f * 0x01010101u, g4 = g * 0x01010101u, x4 = f4 ^ g4;
	for (int h = CH[font]; h; h--, d += RIP_W) {
		int v = *s++;
		if (font == 4) for (int i = 0; i < 16; i++) d[i] = v << (i >> 1) & 128 ? f : g;
		else if (font & 1) for (int i = 0; i < 7; i++) d[i] = v << i & 128 ? f : g;
		else { uint32_t *q = (uint32_t *)(void *)d; q[0] = g4 ^ (x4 & M[v >> 4].v); q[1] = g4 ^ (x4 & M[v & 15].v); }
	}
}
void ript_flush(struct ript *t)
{
	const int w = CW[t->font], h = CH[t->font], n = COLS(t), m = ROWS(t), X = t->x0 * w, Y = t->y0 * h;
	int a = n, z = -1, top = m, end = -1;
	if (!t->on || !t->fresh) return;
	uint8_t *p = t->r->pic + Y * RIP_W + X;
	if (t->up && t->up < m) for (int y = 0; y < (m - t->up) * h; y++) memcpy(p + y * RIP_W, p + (y + t->up * h) * RIP_W, (size_t)(n * w));
	if (t->up) { a = top = 0; z = n - 1; end = m - 1; }
	for (int y = 0; y < m; y++) {
		uint32_t *c = t->cell[t->row[y]];
		for (int x = 0; x < n; x++) {
			if (!c[x]) continue;
			glyph(p + y * h * RIP_W + x * w, t->font, c[x]);
			c[x] = 0;
			if (x < a) a = x;
			if (x > z) z = x;
			if (y < top) top = y;
			end = y;
		}
	}
	t->up = t->fresh = 0;
	if (z >= a) rip_touch(t->r, X + a * w, Y + top * h, X + z * w + w - 1, Y + end * h + h - 1);
}
static void blank(struct ript *t, int y, int a, int z)  /* the places a .. z - 1 of the line y */
{
	if (z > COLS(t)) z = COLS(t);
	for (uint32_t *c = t->cell[t->row[y]]; a < z; a++) c[a] = CELL(0, 7, t->bg);
	t->fresh = 1;
}
static void pen(struct ript *t) { t->fg = 7; t->bg = t->bold = t->blink = t->inv = 0; }
static void clear(struct ript *t) { for (int y = 0; y < ROWS(t); y++) blank(t, y, 0, COLS(t)); t->up = t->x = t->y = 0; }
static void anew(struct ript *t) { pen(t); t->fg = 15; if (t->on) clear(t); }  /* RIPterm: white on black after it */
static void move(struct ript *t, int a, int z, int n)   /* the lines a .. z up by n (> 0) or down */
{
	const int m = z - a + 1, k = n < 0 ? -n : n;
	if (m < 1 || !n) return;
	if (k < m) {
		if (n > 0 && !a && z == ROWS(t) - 1) {          /* all of them: the picture later */
			for (int i = 0; i < k; i++) {
				uint8_t r = t->row[0];
				memmove(t->row, t->row + 1, (size_t)z);
				t->row[z] = r;
				blank(t, z, 0, COLS(t));
			}
			if ((t->up += k) > m) t->up = m;
			return;
		}
		ript_flush(t);
		const int h = CH[t->font], w = CW[t->font], l = (m - k) * h, X = t->x0 * w;
		uint8_t *p = t->r->pic + (t->y0 + a) * h * RIP_W + X;
		for (int i = 0; i < l; i++) {
			int y = n > 0 ? i : l - 1 - i;
			memcpy(p + (n > 0 ? y : y + k * h) * RIP_W, p + (n > 0 ? y + k * h : y) * RIP_W, (size_t)(COLS(t) * w));
		}
		rip_touch(t->r, X, (t->y0 + a) * h, X + COLS(t) * w - 1, (t->y0 + z + 1) * h - 1);
		if (n > 0) a = z - k + 1; else z = a + k - 1;
	}
	for (; a <= z; a++) blank(t, a, 0, COLS(t));
}
static void slide(struct ript *t, int n)                /* the line from the cursor on: n places to the right, or left */
{
	const int h = CH[t->font], w = CW[t->font], m = COLS(t) - t->x;
	int k = n < 0 ? -n : n;
	if (m < 1) return;
	if (k > m) k = m;
	ript_flush(t);
	for (int y = 0; y < h; y++) {
		uint8_t *p = t->r->pic + ((t->y0 + t->y) * h + y) * RIP_W + (t->x0 + t->x) * w;
		memmove(n > 0 ? p + k * w : p, n > 0 ? p : p + k * w, (size_t)((m - k) * w));
	}
	rip_touch(t->r, (t->x0 + t->x) * w, (t->y0 + t->y) * h, (t->x1 + 1) * w - 1, (t->y0 + t->y + 1) * h - 1);
	if (n > 0) blank(t, t->y, t->x, t->x + k); else blank(t, t->y, COLS(t) - k, COLS(t));
}

/* ---------------------------------------------------------------- the window */
static void place(struct ript *t, int font, int x0, int y0, int x1, int y1)
{
	ript_flush(t);
	t->on = 1;
	t->font = font;
	t->x0 = x0; t->y0 = y0; t->x1 = x1; t->y1 = y1;
	t->x = t->y = t->sx = t->sy = t->st = t->up = 0;
	t->sb = ROWS(t) - 1;
	for (int i = 0; i < RIPT_H; i++) t->row[i] = (uint8_t)i;
}
void ript_init(struct ript *t, struct rip *r, int cp)
{
	memset(t, 0, sizeof *t);
	t->r = r;
	t->cp = cp;
	t->wrap = t->cursor = 1;
	pen(t);
	place(t, 0, 0, 0, 79, 42);
}
void ript_off(struct ript *t) { ript_flush(t); t->on = 0; }
void ript_window(struct ript *t, int on, int font, int wrap, int x0, int y0, int x1, int y1)
{
	if (!on) { ript_off(t); return; }
	t->wrap = wrap;
	place(t, font, x0, y0, x1, y1);
}
static void to(struct ript *t, int x, int y)
{
	t->x = x < 0 ? 0 : x >= COLS(t) ? COLS(t) - 1 : x;
	t->y = y < 0 ? 0 : y >= ROWS(t) ? ROWS(t) - 1 : y;
}
int ript_command(struct ript *t, const char *s, int n)
{
	int v[4];
	for (int i = 0; i < 4; i++) v[i] = rip_num(s, n, 1 + 2 * i, 2);
	switch (n ? *s : 0) {
	case '*':
		memset(t->cell, 0, sizeof t->cell);             /* the screen is empty: nothing of before */
		t->up = t->fresh = 0;
		place(t, 0, 0, 0, 79, 42);
		pen(t);
		t->fg = 15;
		t->wrap = t->cursor = 1;
		return 1;
	case 'w': {
		int f = rip_num(s, n, 10, 1), cols, rows;
		if (!(v[0] | v[1] | v[2] | v[3])) { ript_off(t); return 1; }
		if (f > 4) f = 0;
		cols = RIP_W / CW[f];
		rows = f < 2 ? RIPT_H : 25;
		if (v[0] >= cols || v[1] >= rows) return 1;
		if (v[2] >= cols || v[2] < v[0]) v[2] = cols - 1;
		if (v[3] >= rows || v[3] < v[1]) v[3] = rows - 1;
		t->wrap = rip_num(s, n, 9, 1) != 0;
		if (!t->on || f != t->font || v[0] != t->x0 || v[1] != t->y0 || v[2] != t->x1 || v[3] != t->y1) place(t, f, v[0], v[1], v[2], v[3]);
		return 1;
	}
	case 'e': if (t->on) anew(t); return 1;
	case 'g': if (t->on) to(t, v[0], v[1]); return 1;
	case 'H': if (t->on) t->x = t->y = 0; return 1;
	case '>': if (t->on) blank(t, t->y, t->x, COLS(t)); return 1;
	}
	return 0;
}
int ript_cursor(const struct ript *t, int *x, int *y, int *w, int *h)
{
	if (!t->on || !t->cursor) return 0;
	*w = CW[t->font];
	*h = CH[t->font];
	*x = (t->x0 + (t->x < COLS(t) ? t->x : COLS(t) - 1)) * *w;
	*y = (t->y0 + t->y) * *h;
	return 1;
}

/* ---------------------------------------------------------------- the characters */
static void lf(struct ript *t)
{
	if (t->y == t->sb) move(t, t->st, t->sb, 1);
	else if (t->y < ROWS(t) - 1) t->y++;
}
static void put(struct ript *t, int g)
{
	int f = t->fg, b = t->bg;
	if (t->inv) { f = 0; b = 7; }
	if (t->bold || t->blink) f |= 8;
	if (t->x >= COLS(t)) {
		if (t->wrap) { t->x = 0; lf(t); } else t->x = COLS(t) - 1;
	}
	t->cell[t->row[t->y]][t->x++] = CELL(g, f, b);
	t->fresh = 1;
}
static void uni(struct ript *t, uint32_t c) { int g = bb_glyph(c); put(t, g < 0 ? bb_glyph(0xFFFD) : g); }
static int p(const struct ript *t, int i, int def) { return i < t->np && t->par[i] > 0 ? t->par[i] : def; }
static void sgr(struct ript *t)
{
	int n = t->np ? t->np : 1;
	for (int i = 0; i < n; i++) {
		int a = p(t, i, 0);
		if (a == 0) pen(t);
		else if (a == 1) t->bold = 1;
		else if (a == 5 || a == 6) t->blink = 1;
		else if (a == 7) t->inv = 1;
		else if (a == 2 || a == 22) t->bold = 0;
		else if (a == 25) t->blink = 0;
		else if (a == 27) t->inv = 0;
		else if (a >= 30 && a <= 37) t->fg = EGA[a - 30];
		else if (a == 39) t->fg = 7;
		else if (a >= 40 && a <= 47) t->bg = EGA[a - 40];
		else if (a == 49) t->bg = 0;
		else if (a >= 90 && a <= 97) t->fg = EGA[a - 90] | 8;
		else if (a >= 100 && a <= 107) t->bg = EGA[a - 100] | 8;
		else if (a == 38 || a == 48) {          /* of 256: only the PC's own */
			if (p(t, i + 1, 0) == 2) { i += 4; continue; }
			int c = p(t, i + 2, 0);
			i += 2;
			if (c > 15) continue;
			c = EGA[c & 7] | (c & 8);
			if (a == 38) t->fg = (uint8_t)c; else t->bg = (uint8_t)c;
		}
	}
}
static void answer(struct ript *t, int y, int x)        /* ESC[y;xR, both below 100; y 0: ESC[0n */
{
	uint8_t b[12] = { 27, '[' };
	uint32_t k = 2;
	if (!y) { b[k++] = '0'; b[k++] = 'n'; }
	else {
		if (y > 9) b[k++] = (uint8_t)('0' + y / 10);
		b[k++] = (uint8_t)('0' + y % 10);
		b[k++] = ';';
		if (x > 9) b[k++] = (uint8_t)('0' + x / 10);
		b[k++] = (uint8_t)('0' + x % 10);
		b[k++] = 'R';
	}
	if (t->send) t->send(t->ctx, b, k);
}
static void csi(struct ript *t, uint8_t f)
{
	const int n = p(t, 0, 1), k = p(t, 0, 0), in = t->y >= t->st && t->y <= t->sb, W = COLS(t), H = ROWS(t);
	t->state = S_GROUND;
	if (t->inter) return;
	if (t->priv) {
		if (t->priv == '?' && (f == 'h' || f == 'l')) for (int i = 0; i < t->np; i++) {
			if (t->par[i] == 7) t->wrap = f == 'h';
			if (t->par[i] == 25) t->cursor = f == 'h';
		}
		return;
	}
	switch (f) {
	case 'A': to(t, t->x, in && t->y - n < t->st ? t->st : t->y - n); break;
	case 'B': to(t, t->x, in && t->y + n > t->sb ? t->sb : t->y + n); break;
	case 'C': to(t, t->x + n, t->y); break;
	case 'D': to(t, t->x - n, t->y); break;
	case 'E': to(t, 0, t->y + n); break;
	case 'F': to(t, 0, t->y - n); break;
	case 'G': to(t, n - 1, t->y); break;
	case 'd': to(t, t->x, n - 1); break;
	case 'H': case 'f': to(t, p(t, 1, 1) - 1, n - 1); break;
	case 'J':
		if (k == 2) clear(t);
		else if (k == 1) { for (int y = 0; y < t->y; y++) blank(t, y, 0, W); blank(t, t->y, 0, t->x + 1); }
		else if (k == 0) { blank(t, t->y, t->x, W); for (int y = t->y + 1; y < H; y++) blank(t, y, 0, W); }
		break;
	case 'K':
		if (k == 0) blank(t, t->y, t->x, W);
		else if (k == 1) blank(t, t->y, 0, t->x + 1);
		else if (k == 2) blank(t, t->y, 0, W);
		break;
	case 'L': if (in) move(t, t->y, t->sb, -n); break;
	case 'M': if (in) move(t, t->y, t->sb, n); break;
	case 'S': move(t, t->st, t->sb, n); break;
	case 'T': move(t, t->st, t->sb, -n); break;
	case '@': slide(t, n); break;
	case 'P': slide(t, -n); break;
	case 'X': blank(t, t->y, t->x, t->x + (n > W ? W : n)); break;
	case 'r': {
		int z = p(t, 1, H);
		if (z > H) z = H;
		if (n < z) { t->st = n - 1; t->sb = z - 1; t->x = t->y = 0; }
		break;
	}
	case 's': t->sx = t->x; t->sy = t->y; break;
	case 'u': to(t, t->sx, t->sy); break;
	case 'm': sgr(t); break;
	case 'n':
		if (k == 5) answer(t, 0, 0);
		else if (k == 6) answer(t, t->y + 1, t->x < W ? t->x + 1 : W);
		else if (k == 255) answer(t, H, W);
		break;
	case '|': case 'N': t->state = S_MUSIC; t->len = 0; break;
	}
}
static int ctl(struct ript *t, uint8_t c)
{
	switch (c) {
	case 0: case 7: return 1;
	case 8: if (t->x > 0) t->x--; return 1;
	case 9: if (t->x < COLS(t)) to(t, (t->x | 7) + 1, t->y); return 1;
	case 10: case 11: lf(t); return 1;
	case 12: anew(t); return 1;
	case 13: t->x = 0; return 1;
	case 27: t->state = S_ESC; return 1;
	}
	return 0;
}
static void byte(struct ript *t, uint8_t c)
{
	switch (t->state) {
	case S_ESC:
		t->state = S_GROUND;
		switch (c) {
		case '[': t->state = S_CSI; t->np = 0; t->priv = t->inter = 0; memset(t->par, 0, sizeof t->par); return;
		case ']': case 'P': case '_': case '^': case 'X': t->state = S_STR; t->len = 0; return;
		case '(': case ')': case '*': case '+': case '#': t->state = S_ONE; return;
		case '7': t->sx = t->x; t->sy = t->y; return;
		case '8': to(t, t->sx, t->sy); return;
		case 'D': lf(t); return;
		case 'E': t->x = 0; lf(t); return;
		case 'M': if (t->y == t->st) move(t, t->st, t->sb, -1); else if (t->y > 0) t->y--; return;
		}
		ctl(t, c);
		return;
	case S_CSI:
		if (c >= '0' && c <= '9') {
			if (!t->np) t->np = 1;
			if (t->par[t->np - 1] < 10000) t->par[t->np - 1] = t->par[t->np - 1] * 10 + c - '0';
		} else if (c == ';' || c == ':') {
			if (!t->np) t->np = 1;
			if (t->np < 16) t->np++;
		} else if (c >= '<' && c <= '?') t->priv = c;
		else if (c >= 0x20 && c <= 0x2F) t->inter = c;
		else if (c >= 0x40 && c <= 0x7E) csi(t, c);
		else if (c == 27 || c >= 0x7F) { t->state = S_GROUND; ctl(t, c); }
		else ctl(t, c);
		return;
	case S_STR: case S_STR_ESC:
		if (c == 7 || (t->state == S_STR_ESC && c == '\\') || ++t->len > 4096) t->state = S_GROUND;
		else t->state = c == 27 ? S_STR_ESC : S_STR;
		return;
	case S_MUSIC:
		if (c == 14 || ++t->len > 512) t->state = S_GROUND;
		else if (c == 27) t->state = S_ESC;
		return;
	case S_ONE: t->state = S_GROUND; return;
	}
	if (t->cp == BB_UTF8) {
		if (t->need) {
			if ((c & 0xC0) == 0x80) {
				t->u = t->u << 6 | (c & 0x3F);
				if (!--t->need) uni(t, t->u);
				return;
			}
			t->need = 0;
			uni(t, 0xFFFD);
		}
		if (c >= 0x80) {
			if (c >= 0xC2 && c <= 0xDF) { t->u = c & 0x1F; t->need = 1; }
			else if (c >= 0xE0 && c <= 0xEF) { t->u = c & 0x0F; t->need = 2; }
			else if (c >= 0xF0 && c <= 0xF4) { t->u = c & 7; t->need = 3; }
			else uni(t, 0xFFFD);
			return;
		}
	}
	if (ctl(t, c)) return;
	put(t, bb_byte(t->cp == BB_UTF8 ? BB_CP437 : t->cp, c));
}
void ript_feed(struct ript *t, const uint8_t *b, uint32_t n) { if (t->on) while (n--) byte(t, *b++); }
