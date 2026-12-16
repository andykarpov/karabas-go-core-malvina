/* Malvina OS terminal (О5.3): the VT100 / ANSI screen model (apps/term/vt.h). What it knows:
 *   C0      BS HT LF VT FF CR (BEL, SO, SI ignored)
 *   ESC     7 8 (cursor save / restore), D (index), M (reverse index), E (next line), c (reset),
 *           ( ) X (a character set: ignored), = > (keypad: ignored), ] (OSC: 0 / 2 the title)
 *   CSI     A B C D E F G H f d (moves), J K (erase, the pen's background), L M (lines), @ P X (characters),
 *           S T (scroll), r (region), s u (save / restore), m (SGR), n (DSR 5, 6), c (DA),
 *           ? 25 h / l (the cursor), ? 7 h / l (autowrap), ? 1049 / 1047 / 47 h / l (the alternate screen, О9.1:
 *           the main screen, its cursor and pen back as they were; scrolled there: no history)
 *   SGR     0 1 4 7 22 24 27 30-37 39 40-47 49 90-97 100-107; 38 / 48 ; 5 ; n and ; 2 ; r ; g ; b to the
 *           nearest of the 16
 *   UTF-8   a broken sequence is U+FFFD; beyond the BMP: U+FFFD; every character one cell wide
 * Not yet: DEC line drawing (UTF-8 U+2500.. instead), wide characters. */
#include <string.h>
#include "vt.h"

enum { S_GROUND, S_ESC, S_CSI, S_OSC, S_OSC_ESC, S_SKIP1 };

uint32_t vt_size_h(int hist) { return (uint32_t)(hist + 2 * VT_MAXR) * VT_MAXC * sizeof(struct vt_cell); }   /* О15.4 */
uint32_t vt_size(void) { return vt_size_h(VT_HIST); }
static struct vt_cell *saved(struct vt *v, int r) { return v->ring + (uint32_t)(v->nl + r) * VT_MAXC; }
static void alt_on(struct vt *v);
static void alt_off(struct vt *v);

static struct vt_cell *line(struct vt *v, int r) { return v->ring + (uint32_t)((v->top + r) % v->nl) * VT_MAXC; }
const struct vt_cell *vt_line(const struct vt *v, int r, int back)
{
	if (back > v->hist) back = v->hist;
	return v->ring + (uint32_t)((v->top + r - back + v->nl) % v->nl) * VT_MAXC;
}

static void blank(struct vt *v, struct vt_cell *c, int n)   /* erased: the pen's background, nothing else */
{
	struct vt_cell b = { 0x20, VT_DEF, v->pen.bg, 0, 0 };
	for (int i = 0; i < n; i++) c[i] = b;
}
static void dirty(struct vt *v, int a, int b) { for (int r = a; r <= b; r++) if (r >= 0 && r < v->rows) v->dirty[r] = 1; }

static void reset(struct vt *v)
{
	v->pen = (struct vt_cell){ 0x20, VT_DEF, VT_DEF, 0, 0 };
	v->spen = v->pen;
	v->cx = v->cy = v->wrap = 0;
	v->sx = v->sy = 0;
	v->st = 0;
	v->sb = v->rows - 1;
	v->cursor_on = v->autowrap = 1;
	v->state = S_GROUND;
	v->need = 0;
}

void vt_init(struct vt *v, void *mem, int cols, int rows) { vt_init_h(v, mem, cols, rows, VT_HIST); }
void vt_init_h(struct vt *v, void *mem, int cols, int rows, int hist)
{
	void (*reply)(void *, const char *, int) = v->reply;
	void (*title)(void *, const char *) = v->title;
	void *ctx = v->ctx;
	memset(v, 0, sizeof *v);
	v->reply = reply; v->title = title; v->ctx = ctx;
	v->ring = mem;
	v->nl = (hist < 0 ? 0 : hist) + VT_MAXR;
	v->cols = cols < 1 ? 1 : cols > VT_MAXC ? VT_MAXC : cols;
	v->rows = rows < 1 ? 1 : rows > VT_MAXR ? VT_MAXR : rows;
	reset(v);
	for (int i = 0; i < v->nl; i++) blank(v, v->ring + (uint32_t)i * VT_MAXC, VT_MAXC);
	dirty(v, 0, v->rows - 1);
}

/* rows a..b up by n (the region; a = 0 and b = the last row: into the history) */
static void up(struct vt *v, int a, int b, int n)
{
	if (n <= 0) return;
	if (n > b - a + 1) n = b - a + 1;
	if (a == 0 && b == v->rows - 1 && !v->alt) {
		for (int k = 0; k < n; k++) {
			v->top = (v->top + 1) % v->nl;
			if (v->hist < v->nl - VT_MAXR) v->hist++;
			v->total++;
			blank(v, line(v, v->rows - 1), VT_MAXC);
		}
		v->scrolled += n;
		if (v->scrolled > v->rows) v->scrolled = v->rows;
		memmove(v->dirty, v->dirty + n, (size_t)(v->rows - n));   /* the painter copies the rest up */
		memset(v->dirty + v->rows - n, 1, (size_t)n);
		return;
	}
	for (int r = a; r <= b - n; r++) memcpy(line(v, r), line(v, r + n), VT_MAXC * sizeof(struct vt_cell));
	for (int r = b - n + 1; r <= b; r++) blank(v, line(v, r), VT_MAXC);
	dirty(v, a, b);
}
static void down(struct vt *v, int a, int b, int n)   /* rows a..b down by n: never into the history */
{
	if (n <= 0) return;
	if (n > b - a + 1) n = b - a + 1;
	for (int r = b; r >= a + n; r--) memcpy(line(v, r), line(v, r - n), VT_MAXC * sizeof(struct vt_cell));
	for (int r = a; r < a + n; r++) blank(v, line(v, r), VT_MAXC);
	dirty(v, a, b);
}

static void lf(struct vt *v)
{
	if (v->cy == v->sb) up(v, v->st, v->sb, 1);
	else if (v->cy < v->rows - 1) v->cy++;
}

static void put(struct vt *v, uint32_t ch)
{
	if (ch > 0xFFFF) ch = 0xFFFD;
	if (v->wrap && v->autowrap) { v->cx = 0; lf(v); }
	v->wrap = 0;
	struct vt_cell *c = line(v, v->cy) + v->cx;
	*c = v->pen;
	c->ch = (uint16_t)ch;
	v->dirty[v->cy] = 1;
	if (v->cx < v->cols - 1) v->cx++;
	else v->wrap = 1;
}

static void go(struct vt *v, int x, int y)
{
	v->cx = x < 0 ? 0 : x >= v->cols ? v->cols - 1 : x;
	v->cy = y < 0 ? 0 : y >= v->rows ? v->rows - 1 : y;
	v->wrap = 0;
}

static int p(struct vt *v, int i, int def) { return i < v->np && v->par[i] > 0 ? v->par[i] : def; }

static uint8_t nearest(int r, int g, int b)    /* an RGB colour: the nearest of the xterm 16 */
{
	static const uint8_t pal[16][3] = { { 0, 0, 0 }, { 205, 0, 0 }, { 0, 205, 0 }, { 205, 205, 0 }, { 0, 0, 238 }, { 205, 0, 205 },
		{ 0, 205, 205 }, { 229, 229, 229 }, { 127, 127, 127 }, { 255, 0, 0 }, { 0, 255, 0 }, { 255, 255, 0 }, { 92, 92, 255 },
		{ 255, 0, 255 }, { 0, 255, 255 }, { 255, 255, 255 } };
	int best = 0;
	long bd = 1L << 30;
	for (int i = 0; i < 16; i++) {
		long dr = r - pal[i][0], dg = g - pal[i][1], db = b - pal[i][2], d = dr * dr + dg * dg + db * db;
		if (d < bd) { bd = d; best = i; }
	}
	return (uint8_t)best;
}
static uint8_t c256(int n)              /* xterm's 256: 16..231 a cube, 232..255 greys */
{
	if (n < 16) return (uint8_t)n;
	if (n < 232) { n -= 16; static const int lv[6] = { 0, 95, 135, 175, 215, 255 }; return nearest(lv[n / 36], lv[n / 6 % 6], lv[n % 6]); }
	int g = 8 + (n - 232) * 10;
	return nearest(g, g, g);
}

static void sgr(struct vt *v)
{
	if (!v->np) { v->np = 1; v->par[0] = 0; }
	for (int i = 0; i < v->np; i++) {
		int a = v->par[i] < 0 ? 0 : v->par[i];
		if (a == 0) { v->pen.fg = v->pen.bg = VT_DEF; v->pen.attr = 0; }
		else if (a == 1) v->pen.attr |= VT_BOLD;
		else if (a == 4) v->pen.attr |= VT_UNDER;
		else if (a == 7) v->pen.attr |= VT_INV;
		else if (a == 22) v->pen.attr &= (uint8_t)~VT_BOLD;
		else if (a == 24) v->pen.attr &= (uint8_t)~VT_UNDER;
		else if (a == 27) v->pen.attr &= (uint8_t)~VT_INV;
		else if (a >= 30 && a <= 37) v->pen.fg = (uint8_t)(a - 30);
		else if (a == 39) v->pen.fg = VT_DEF;
		else if (a >= 40 && a <= 47) v->pen.bg = (uint8_t)(a - 40);
		else if (a == 49) v->pen.bg = VT_DEF;
		else if (a >= 90 && a <= 97) v->pen.fg = (uint8_t)(a - 90 + 8);
		else if (a >= 100 && a <= 107) v->pen.bg = (uint8_t)(a - 100 + 8);
		else if ((a == 38 || a == 48) && i + 1 < v->np) {
			uint8_t c = 0;
			int ok = 0;
			if (v->par[i + 1] == 5 && i + 2 < v->np) { c = c256(v->par[i + 2] < 0 ? 0 : v->par[i + 2] & 255); i += 2; ok = 1; }
			else if (v->par[i + 1] == 2 && i + 4 < v->np) { c = nearest(v->par[i + 2] & 255, v->par[i + 3] & 255, v->par[i + 4] & 255); i += 4; ok = 1; }
			if (ok) { if (a == 38) v->pen.fg = c; else v->pen.bg = c; }
			else break;
		}
	}
}

static void reply(struct vt *v, const char *s, int n) { if (v->reply) v->reply(v->ctx, s, n); }

static void num(char *b, int *k, int x)
{
	char t[8];
	int n = 0;
	do { t[n++] = (char)('0' + x % 10); x /= 10; } while (x && n < 7);
	while (n) b[(*k)++] = t[--n];
}

static void csi(struct vt *v, uint8_t f)
{
	struct vt_cell *L = line(v, v->cy);
	int n = p(v, 0, 1);
	switch (f) {
	case 'A': go(v, v->cx, v->cy - n < v->st && v->cy >= v->st ? v->st : v->cy - n); break;
	case 'B': go(v, v->cx, v->cy + n > v->sb && v->cy <= v->sb ? v->sb : v->cy + n); break;
	case 'C': go(v, v->cx + n, v->cy); break;
	case 'D': go(v, v->cx - n, v->cy); break;
	case 'E': go(v, 0, v->cy + n); break;
	case 'F': go(v, 0, v->cy - n); break;
	case 'G': go(v, n - 1, v->cy); break;
	case 'd': go(v, v->cx, n - 1); break;
	case 'H': case 'f': go(v, p(v, 1, 1) - 1, p(v, 0, 1) - 1); break;
	case 'J': {
		int k = p(v, 0, 0);
		if (k == 0) { blank(v, L + v->cx, VT_MAXC - v->cx); for (int r = v->cy + 1; r < v->rows; r++) blank(v, line(v, r), VT_MAXC); dirty(v, v->cy, v->rows - 1); }
		else if (k == 1) { blank(v, L, v->cx + 1); for (int r = 0; r < v->cy; r++) blank(v, line(v, r), VT_MAXC); dirty(v, 0, v->cy); }
		else if (k == 2 || k == 3) { for (int r = 0; r < v->rows; r++) blank(v, line(v, r), VT_MAXC); dirty(v, 0, v->rows - 1); }
		break;
	}
	case 'K': {
		int k = p(v, 0, 0);
		if (k == 0) blank(v, L + v->cx, VT_MAXC - v->cx);
		else if (k == 1) blank(v, L, v->cx + 1);
		else if (k == 2) blank(v, L, VT_MAXC);
		v->dirty[v->cy] = 1;
		break;
	}
	case 'L': if (v->cy >= v->st && v->cy <= v->sb) { down(v, v->cy, v->sb, n); v->cx = 0; } break;
	case 'M': if (v->cy >= v->st && v->cy <= v->sb) { up(v, v->cy, v->sb, n); v->cx = 0; } break;
	case '@': {
		if (n > v->cols - v->cx) n = v->cols - v->cx;
		memmove(L + v->cx + n, L + v->cx, (size_t)(v->cols - v->cx - n) * sizeof *L);
		blank(v, L + v->cx, n);
		v->dirty[v->cy] = 1;
		break;
	}
	case 'P': {
		if (n > v->cols - v->cx) n = v->cols - v->cx;
		memmove(L + v->cx, L + v->cx + n, (size_t)(v->cols - v->cx - n) * sizeof *L);
		blank(v, L + v->cols - n, n);
		v->dirty[v->cy] = 1;
		break;
	}
	case 'X': if (n > v->cols - v->cx) n = v->cols - v->cx; blank(v, L + v->cx, n); v->dirty[v->cy] = 1; break;
	case 'S': up(v, v->st, v->sb, n); break;
	case 'T': down(v, v->st, v->sb, n); break;
	case 'r': {
		int a = p(v, 0, 1) - 1, b = p(v, 1, v->rows) - 1;
		if (b >= v->rows) b = v->rows - 1;
		if (a < b) { v->st = a; v->sb = b; go(v, 0, 0); }
		break;
	}
	case 's': v->sx = v->cx; v->sy = v->cy; v->spen = v->pen; break;
	case 'u': go(v, v->sx, v->sy); v->pen = v->spen; break;
	case 'm': sgr(v); break;
	case 'n':
		if (p(v, 0, 0) == 5) reply(v, "\033[0n", 4);
		else if (p(v, 0, 0) == 6) {
			char b[24];
			int k = 0;
			b[k++] = '\033'; b[k++] = '[';
			num(b, &k, v->cy + 1); b[k++] = ';'; num(b, &k, v->cx + 1); b[k++] = 'R';
			reply(v, b, k);
		}
		break;
	case 'c': if (!v->priv) reply(v, "\033[?1;2c", 7); break;
	case 'h': case 'l':
		if (v->priv) for (int i = 0; i < v->np; i++) {
			if (v->par[i] == 25) { v->cursor_on = f == 'h'; v->dirty[v->cy] = 1; }
			if (v->par[i] == 7) v->autowrap = f == 'h';
			if (v->par[i] == 1049 || v->par[i] == 1047 || v->par[i] == 47) { if (f == 'h') alt_on(v); else alt_off(v); }
		}
		break;
	}
}

static void alt_on(struct vt *v)
{
	if (v->alt) return;
	for (int r = 0; r < v->rows; r++) memcpy(saved(v, r), line(v, r), VT_MAXC * sizeof(struct vt_cell));
	v->alt_rows = v->rows; v->acx = v->cx; v->acy = v->cy; v->apen = v->pen;
	v->alt = 1;
	v->pen.bg = VT_DEF;
	for (int r = 0; r < v->rows; r++) blank(v, line(v, r), VT_MAXC);
	v->wrap = 0;
	dirty(v, 0, v->rows - 1);
}
static void alt_off(struct vt *v)
{
	if (!v->alt) return;
	v->alt = 0;
	v->pen.bg = VT_DEF;
	for (int r = 0; r < v->rows; r++)
		if (r < v->alt_rows) memcpy(line(v, r), saved(v, r), VT_MAXC * sizeof(struct vt_cell));
		else blank(v, line(v, r), VT_MAXC);
	v->pen = v->apen;
	v->wrap = 0;
	go(v, v->acx, v->acy);
	dirty(v, 0, v->rows - 1);
}

static void esc(struct vt *v, uint8_t c)
{
	v->state = S_GROUND;
	switch (c) {
	case '[': v->state = S_CSI; v->np = 0; v->priv = 0; memset(v->par, 0xFF, sizeof v->par); break;
	case ']': v->state = S_OSC; v->nosc = 0; break;
	case '(': case ')': case '*': case '+': v->state = S_SKIP1; break;
	case '7': v->sx = v->cx; v->sy = v->cy; v->spen = v->pen; break;
	case '8': go(v, v->sx, v->sy); v->pen = v->spen; break;
	case 'D': lf(v); break;
	case 'E': v->cx = 0; lf(v); break;
	case 'M': if (v->cy == v->st) down(v, v->st, v->sb, 1); else if (v->cy > 0) v->cy--; break;
	case 'c': alt_off(v); for (int r = 0; r < v->rows; r++) { v->pen.bg = VT_DEF; blank(v, line(v, r), VT_MAXC); } reset(v); dirty(v, 0, v->rows - 1); break;
	}
}

static void osc_end(struct vt *v)
{
	v->osc[v->nosc] = 0;
	if ((v->osc[0] == '0' || v->osc[0] == '2') && v->osc[1] == ';' && v->title) v->title(v->ctx, v->osc + 2);
	v->state = S_GROUND;
}

static void byte(struct vt *v, uint8_t c)
{
	switch (v->state) {
	case S_ESC: esc(v, c); return;
	case S_SKIP1: v->state = S_GROUND; return;
	case S_OSC:
		if (c == 7) osc_end(v);
		else if (c == 0x1B) v->state = S_OSC_ESC;
		else if (v->nosc < (int)sizeof v->osc - 1) v->osc[v->nosc++] = (char)c;
		return;
	case S_OSC_ESC: osc_end(v); if (c != '\\') byte(v, c); return;
	case S_CSI:
		if (c >= '0' && c <= '9') {
			if (!v->np) v->np = 1;
			int32_t *a = &v->par[v->np - 1];
			if (*a < 0) *a = 0;
			if (*a < 10000) *a = *a * 10 + (c - '0');
			return;
		}
		if (c == ';' || c == ':') { if (!v->np) v->np = 1; if (v->np < 16) v->np++; return; }
		if (c == '?' || c == '>' || c == '=') { v->priv = c; return; }
		if (c >= 0x40 && c <= 0x7E) { v->state = S_GROUND; csi(v, c); return; }
		if (c < 0x20) break;            /* a control inside a CSI acts, the CSI goes on */
		return;                         /* intermediates: ignored */
	}
	switch (c) {
	case 0x1B: v->state = S_ESC; v->need = 0; return;
	case '\r': v->cx = 0; v->wrap = 0; return;
	case '\n': case 0x0B: case 0x0C: lf(v); v->wrap = 0; return;
	case '\b': if (v->cx > 0) v->cx--; v->wrap = 0; return;
	case '\t': { int x = (v->cx / 8 + 1) * 8; go(v, x >= v->cols ? v->cols - 1 : x, v->cy); return; }
	}
	if (c < 0x20 || c == 0x7F) return;
	put(v, c);
}

void vt_write(struct vt *v, const uint8_t *s, uint32_t n)
{
	for (uint32_t i = 0; i < n; i++) {
		uint8_t c = s[i];
		if (v->state == S_GROUND || v->need) {
			if (v->need) {
				if ((c & 0xC0) == 0x80) {
					v->u = v->u << 6 | (c & 0x3F);
					if (!--v->need) put(v, v->u);
					continue;
				}
				v->need = 0;
				put(v, 0xFFFD);         /* cut short: the byte is looked at again */
			}
			if (c >= 0xC2 && c <= 0xDF) { v->u = c & 0x1F; v->need = 1; continue; }
			if (c >= 0xE0 && c <= 0xEF) { v->u = c & 0x0F; v->need = 2; continue; }
			if (c >= 0xF0 && c <= 0xF4) { v->u = c & 0x07; v->need = 3; continue; }
			if (c >= 0x80) { put(v, 0xFFFD); continue; }
		}
		byte(v, c);
	}
}

/* a new size: the cells stay where they are (no reflow); fewer rows: the top ones go to the history so the
 * cursor stays; more rows: lines come back from the history */
void vt_resize(struct vt *v, int cols, int rows)
{
	cols = cols < 1 ? 1 : cols > VT_MAXC ? VT_MAXC : cols;
	rows = rows < 1 ? 1 : rows > VT_MAXR ? VT_MAXR : rows;
	if (v->alt) {                           /* the alternate screen: no history moved; new rows blank */
		struct vt_cell pen = v->pen;
		v->pen.bg = VT_DEF;
		for (int r = v->rows; r < rows; r++) blank(v, line(v, r), VT_MAXC);
		v->pen = pen;
	} else if (rows < v->rows) {
		int k = v->cy - rows + 1;
		if (k > 0) {
			v->top = (v->top + k) % v->nl;
			v->hist = v->hist + k > v->nl - VT_MAXR ? v->nl - VT_MAXR : v->hist + k;
			v->total += (uint32_t)k;
			v->cy -= k;
		}
	} else if (rows > v->rows) {
		int k = rows - v->rows;
		if (k > v->hist) k = v->hist;
		v->top = (v->top - k + v->nl) % v->nl;
		v->hist -= k;
		v->total -= (uint32_t)k;
		v->cy += k;
		for (int r = rows - (rows - v->rows - k); r < rows; r++) blank(v, line(v, r), VT_MAXC);   /* new rows below */
	}
	v->cols = cols;
	v->rows = rows;
	v->st = 0;
	v->sb = rows - 1;
	go(v, v->cx, v->cy);
	v->scrolled = 0;
	dirty(v, 0, rows - 1);
}
