/* Malvina Commander (О9.3): the screen as cells (scr.h). The flush walks the cells changed since the last one,
 * row by row; a run of them is sent after one CUP (a gap of up to 3 unchanged cells of the same pen is sent over
 * instead of a CUP), the pen as one SGR "0;1;3x;4x" when it changes. The last column: the terminal's deferred wrap
 * leaves its cursor unknown, the next run gets a CUP. */
#include <string.h>
#include "scr.h"

static void emit(struct scr *s, const char *p, int n)
{
	if (s->n + n > (int)sizeof s->buf) { if (s->n) s->out(s->ctx, s->buf, s->n); s->sent += (uint32_t)s->n; s->n = 0; }
	if (n > (int)sizeof s->buf) { s->out(s->ctx, p, n); s->sent += (uint32_t)n; return; }
	memcpy(s->buf + s->n, p, (size_t)n);
	s->n += n;
}
static int num(char *b, int x)
{
	char t[8];
	int k = 0, n = 0;
	do { t[k++] = (char)('0' + x % 10); x /= 10; } while (x);
	while (k) b[n++] = t[--k];
	return n;
}

void sc_invalidate(struct scr *s) { s->valid = 0; s->tx = s->ty = -1; s->tcur = -1; s->pen.fg = 255; }
void sc_init(struct scr *s, int cols, int rows, void (*out)(void *, const char *, int), void *ctx)
{
	memset(s, 0, sizeof *s);
	s->out = out; s->ctx = ctx;
	sc_resize(s, cols, rows);
}
void sc_resize(struct scr *s, int cols, int rows)
{
	s->cols = cols < 1 ? 1 : cols > SC_MAXC ? SC_MAXC : cols;
	s->rows = rows < 1 ? 1 : rows > SC_MAXR ? SC_MAXR : rows;
	sc_clear(s, SC_DEF, SC_DEF);
	s->cx = s->cy = 0;
	sc_invalidate(s);
}
void sc_fill(struct scr *s, int x, int y, int w, int h, uint16_t ch, int fg, int bg)
{
	struct sc_cell c = { ch, (uint8_t)fg, (uint8_t)bg, 0, 0 };
	for (int r = y < 0 ? 0 : y; r < y + h && r < s->rows; r++)
		for (int i = x < 0 ? 0 : x; i < x + w && i < s->cols; i++) s->cell[r][i] = c;
}
void sc_clear(struct scr *s, int fg, int bg) { sc_fill(s, 0, 0, s->cols, s->rows, 0x20, fg, bg); }

static uint32_t next(const char **p)    /* a UTF-8 character; broken: U+FFFD; beyond the BMP: U+FFFD */
{
	const uint8_t *u = (const uint8_t *)*p;
	uint32_t c = *u++, need = 0;
	if (c < 0x80) { *p = (const char *)u; return c; }
	if (c >= 0xC2 && c <= 0xDF) { c &= 0x1F; need = 1; }
	else if (c >= 0xE0 && c <= 0xEF) { c &= 0x0F; need = 2; }
	else if (c >= 0xF0 && c <= 0xF4) { c &= 0x07; need = 3; }
	else { *p = (const char *)u; return 0xFFFD; }
	while (need--) {
		if ((*u & 0xC0) != 0x80) { *p = (const char *)u; return 0xFFFD; }
		c = c << 6 | (*u++ & 0x3F);
	}
	*p = (const char *)u;
	return c > 0xFFFF ? 0xFFFD : c;
}
int sc_width(const char *t) { int n = 0; while (*t) { next(&t); n++; } return n; }
int sc_put(struct scr *s, int x, int y, const char *t, int max, int fg, int bg, int attr)
{
	int n = 0;
	if (y < 0 || y >= s->rows) return 0;
	while (*t && (max < 0 || n < max)) {
		uint32_t c = next(&t);
		if (c < 0x20) c = '?';
		if (x + n >= 0 && x + n < s->cols) s->cell[y][x + n] = (struct sc_cell){ (uint16_t)c, (uint8_t)fg, (uint8_t)bg, (uint8_t)attr, 0 };
		n++;
	}
	return n;
}
void sc_cursor(struct scr *s, int x, int y, int on) { s->cx = x; s->cy = y; s->cur_on = on; }

static int same(const struct sc_cell *a, const struct sc_cell *b) { return a->ch == b->ch && a->fg == b->fg && a->bg == b->bg && a->attr == b->attr; }
static int same_pen(const struct sc_cell *a, const struct sc_cell *b) { return a->fg == b->fg && a->bg == b->bg && a->attr == b->attr; }
static void cup(struct scr *s, int x, int y)
{
	char b[16];
	int n = 0;
	b[n++] = 033; b[n++] = '[';
	if (y || x) { n += num(b + n, y + 1); if (x) { b[n++] = ';'; n += num(b + n, x + 1); } }
	b[n++] = 'H';
	emit(s, b, n);
	s->tx = x; s->ty = y;
}
static void sgr(struct scr *s, const struct sc_cell *c)
{
	if (s->pen.fg != 255 && same_pen(&s->pen, c)) return;
	char b[24];
	int n = 0;
	b[n++] = 033; b[n++] = '['; b[n++] = '0';
	if (c->attr & SC_BOLD) { b[n++] = ';'; b[n++] = '1'; }
	if (c->fg != SC_DEF) { b[n++] = ';'; n += num(b + n, c->fg < 8 ? 30 + c->fg : 90 + c->fg - 8); }
	if (c->bg != SC_DEF) { b[n++] = ';'; n += num(b + n, c->bg < 8 ? 40 + c->bg : 100 + c->bg - 8); }
	b[n++] = 'm';
	emit(s, b, n);
	s->pen = *c;
}
static void ch(struct scr *s, uint32_t u)
{
	char b[3];
	int n = 0;
	if (u < 0x80) b[n++] = (char)u;
	else if (u < 0x800) { b[n++] = (char)(0xC0 | u >> 6); b[n++] = (char)(0x80 | (u & 63)); }
	else { b[n++] = (char)(0xE0 | u >> 12); b[n++] = (char)(0x80 | (u >> 6 & 63)); b[n++] = (char)(0x80 | (u & 63)); }
	emit(s, b, n);
}

void sc_flush(struct scr *s)
{
	if (s->tcur != 0 && (!s->valid || s->tcur == -1)) { emit(s, "\033[?25l", 6); s->tcur = 0; }   /* hidden while drawn */
	else if (s->tcur == 1) { emit(s, "\033[?25l", 6); s->tcur = 0; }
	for (int y = 0; y < s->rows; y++) {
		int x = 0;
		while (x < s->cols) {
			if (s->valid && same(&s->cell[y][x], &s->was[y][x])) { x++; continue; }
			if (s->tx != x || s->ty != y) {
				int gap = s->ty == y && s->tx >= 0 && s->tx < x ? x - s->tx : 99;
				if (gap <= 3) {                 /* over a few unchanged cells of the same pen: cheaper than a CUP */
					int ok = 1;
					for (int i = s->tx; i < x; i++) if (!same_pen(&s->cell[y][i], &s->pen)) ok = 0;
					if (ok) for (int i = s->tx; i < x; i++) ch(s, s->cell[y][i].ch);
					else cup(s, x, y);
				} else cup(s, x, y);
				s->tx = x; s->ty = y;
			}
			sgr(s, &s->cell[y][x]);
			ch(s, s->cell[y][x].ch);
			s->was[y][x] = s->cell[y][x];
			x++;
			s->tx = x;
			if (x >= s->cols) s->tx = s->ty = -1;   /* the deferred wrap: not known */
		}
	}
	s->valid = 1;
	if (s->cur_on) {
		if (s->tx != s->cx || s->ty != s->cy) cup(s, s->cx, s->cy);
		emit(s, "\033[?25h", 6);
		s->tcur = 1;
	}
	if (s->n) { s->out(s->ctx, s->buf, s->n); s->sent += (uint32_t)s->n; s->n = 0; }
}
