/* Malvina OS: Notepad's view of the text (Б1.2, notecore.h). */
#include <stdlib.h>
#include <string.h>
#include "notecore.h"
#include "keys.h"

static int cont(char c) { return ((uint8_t)c & 0xC0) == 0x80; }
static int32_t nxt(const struct ed_line *l, int32_t x) { if (x < l->n) x++; while (x < l->n && cont(l->s[x])) x++; return x; }
static int32_t prv(const struct ed_line *l, int32_t x) { if (x > 0) x--; while (x > 0 && cont(l->s[x])) x--; return x; }
static int32_t step(const struct ed_line *l, int32_t i, int32_t c) { return l->s[i] == '\t' ? (c / ED_TAB + 1) * ED_TAB : c + 1; }

int32_t nc_next(const struct ed *e, int32_t y, int32_t s, int32_t cols)
{
	const struct ed_line *l = &e->l[y];
	if (cols < 1) cols = 1;
	int32_t c = 0, i = s;
	while (i < l->n) {
		int32_t nc = step(l, i, c);
		if (nc > cols && i > s) break;          /* the character at i does not fit (one at least a row) */
		c = nc;
		i = nxt(l, i);
	}
	if (i >= l->n) return l->n;
	if (l->s[i] == ' ') {                   /* spaces past the edge hang: the row ends after them */
		while (i < l->n && l->s[i] == ' ') i++;
		return i < l->n ? i : l->n;
	}
	for (int32_t q = i; q > s; q--)         /* the last space before: the row ends after it */
		if (l->s[q - 1] == ' ') return q;
	return i;                               /* a word longer than the row: cut */
}
int32_t nc_rows(const struct ed *e, int32_t y, int32_t cols)
{
	int32_t n = 1;
	for (int32_t s = nc_next(e, y, 0, cols); s < e->l[y].n; s = nc_next(e, y, s, cols)) n++;
	return n;
}
int32_t nc_row(const struct ed *e, int32_t y, int32_t x, int32_t cols, int32_t *start)
{
	int32_t r = 0, s = 0, n;
	while ((n = nc_next(e, y, s, cols)) < e->l[y].n && n <= x) { s = n; r++; }
	if (start) *start = s;
	return r;
}
int32_t nc_start(const struct ed *e, int32_t y, int32_t r, int32_t cols)
{
	int32_t s = 0, n;
	while (r-- > 0 && (n = nc_next(e, y, s, cols)) < e->l[y].n) s = n;
	return s;
}
int32_t nc_col(const struct ed *e, int32_t y, int32_t s, int32_t x)
{
	const struct ed_line *l = &e->l[y];
	int32_t c = 0;
	for (int32_t i = s; i < x && i < l->n; i = nxt(l, i)) c = step(l, i, c);
	return c;
}
int32_t nc_x_at(const struct ed *e, int32_t y, int32_t r, int32_t col, int32_t cols)
{
	const struct ed_line *l = &e->l[y];
	int32_t s = nc_start(e, y, r, cols), end = nc_next(e, y, s, cols), c = 0, i = s;
	int last = end >= l->n;
	while (i < end) {
		int32_t nc = step(l, i, c);
		if (nc > col) break;
		c = nc;
		i = nxt(l, i);
	}
	if (!last && i >= end && end > s) i = prv(l, end);   /* not past the row: before its last character */
	return i;
}

/* ---------------------------------------------------------------- moves */
static void moved(struct ed *e, int sel, int32_t oy, int32_t ox)
{
	if (sel) { if (e->ay < 0 || e->kept) { e->ay = oy; e->ax = ox; } e->kept = 0; }
	else if (!e->mark && !e->kept) e->ay = -1;
	e->typing = 0;
}
/* the cursor d rows down (up: d < 0) at column want; 1 moved */
static void rows_by(const struct ed *e, const struct nview *v, int32_t *y, int32_t *r, int32_t d)
{
	while (d < 0) {
		if (*r > 0) (*r)--;
		else if (*y > 0) { (*y)--; *r = nc_rows(e, *y, v->cols) - 1; }
		else break;
		d++;
	}
	while (d > 0) {
		if (*r < nc_rows(e, *y, v->cols) - 1) (*r)++;
		else if (*y < e->nl - 1) { (*y)++; *r = 0; }
		else break;
		d--;
	}
}
int nc_key(struct ed *e, struct nview *v, uint32_t k, int32_t h)
{
	uint32_t m = k & K_MODS, b = k & ~K_MODS;
	if (m & ~(K_SHIFT | K_CTRL)) return 0;
	int sel = (m & K_SHIFT) != 0, ctrl = (m & K_CTRL) != 0;
	if (ctrl && b != K_UP && b != K_DOWN) return 0;   /* Ctrl+Home / End, words: edcore's */
	int32_t oy = e->y, ox = e->x, s, r = nc_row(e, e->y, e->x, v->cols, &s);
	switch (b) {
	case K_UP: case K_DOWN: case K_PGUP: case K_PGDN: {
		if (ctrl) {                             /* Ctrl+Up / Down: the view by a row, the cursor stays */
			nc_scroll(e, v, b == K_UP ? -1 : 1);
			return 1;
		}
		int32_t pg = h > 1 ? h - 1 : 1, d = b == K_UP ? -1 : b == K_DOWN ? 1 : b == K_PGUP ? -pg : pg;
		if (v->want < 0) v->want = nc_col(e, e->y, s, e->x);
		int32_t y = e->y;
		if (b == K_PGUP || b == K_PGDN) nc_scroll(e, v, d);
		if (d < 0 && y == 0 && r == 0) { e->x = 0; v->want = 0; }   /* the first row: to its start */
		else if (d > 0 && y == e->nl - 1 && r == nc_rows(e, y, v->cols) - 1) { e->x = e->l[y].n; v->want = -1; }   /* the last: its end */
		else {
			rows_by(e, v, &y, &r, d);
			e->y = y;
			e->x = nc_x_at(e, y, r, v->want, v->cols);
		}
		moved(e, sel, oy, ox);
		e->want = ed_col(e, e->y, e->x);
		return 1;
	}
	case K_HOME: case K_END: {
		int32_t end = nc_next(e, e->y, s, v->cols);
		e->x = b == K_HOME ? s : end >= e->l[e->y].n ? e->l[e->y].n : nc_x_at(e, e->y, r, NC_NOWRAP, v->cols);
		v->want = -1;
		moved(e, sel, oy, ox);
		e->want = ed_col(e, e->y, e->x);
		return 1;
	}
	}
	return 0;
}
static int before(int32_t y1, int32_t r1, int32_t y2, int32_t r2) { return y1 < y2 || (y1 == y2 && r1 < r2); }
void nc_show(const struct ed *e, struct nview *v, int32_t h, int32_t vcols)
{
	if (h < 1) h = 1;
	if (v->tl >= e->nl) { v->tl = e->nl - 1; v->tr = 0; }
	int32_t rt = nc_rows(e, v->tl, v->cols);
	if (v->tr >= rt) v->tr = rt - 1;
	int32_t s, r = nc_row(e, e->y, e->x, v->cols, &s);
	if (before(e->y, r, v->tl, v->tr)) { v->tl = e->y; v->tr = r; }
	else {
		int32_t y = e->y, q = r;               /* the top that shows the cursor on the last row */
		rows_by(e, v, &y, &q, -(h - 1));
		if (before(v->tl, v->tr, y, q)) { v->tl = y; v->tr = q; }
	}
	if (v->cols < NC_NOWRAP) { v->left = 0; return; }
	if (vcols < 1) vcols = 1;
	int32_t c = nc_col(e, e->y, 0, e->x);
	if (c < v->left) v->left = c;
	if (c >= v->left + vcols) v->left = c - vcols + 1;
}
void nc_scroll(const struct ed *e, struct nview *v, int32_t d)
{
	rows_by(e, v, &v->tl, &v->tr, d);
}
void nc_hit(const struct ed *e, const struct nview *v, int32_t row, int32_t col, int32_t *y, int32_t *x)
{
	int32_t last_y = e->nl - 1, last_r = nc_rows(e, last_y, v->cols) - 1, cy = v->tl, cr = v->tr, k = 0;
	for (; k < row && before(cy, cr, last_y, last_r); k++) rows_by(e, v, &cy, &cr, 1);
	if (k < row) { *y = last_y; *x = e->l[last_y].n; return; }   /* below the text: its end */
	*y = cy;
	*x = nc_x_at(e, cy, cr, col < 0 ? 0 : col + (v->cols < NC_NOWRAP ? 0 : v->left), v->cols);
}

/* ---------------------------------------------------------------- the search's count, replace */
/* the first bytes a match can start with (w's first character, its other case when folding): a line scanned by
 * bytes, ed_match only there (a continuation byte is never one of them) */
struct firsts { uint8_t b[3]; int n; };
static void put1(struct firsts *f, uint32_t c)
{
	uint8_t x = (uint8_t)(c < 0x80 ? c : c < 0x800 ? 0xC0 | c >> 6 : 0xE0 | c >> 12);
	for (int k = 0; k < f->n; k++) if (f->b[k] == x) return;
	if (f->n < 3) f->b[f->n++] = x;
}
static struct firsts firsts_of(const char *w, int fold)
{
	struct firsts f = { { 0 }, 0 };
	uint32_t c = (uint8_t)w[0];
	f.b[f.n++] = (uint8_t)w[0];
	if (!fold) return f;
	if (c >= 0xC0 && cont(w[1])) c = c < 0xE0 ? (c & 0x1F) << 6 | ((uint8_t)w[1] & 0x3F)
	                                 : cont(w[2]) ? (c & 0x0F) << 12 | ((uint8_t)w[1] & 0x3F) << 6 | ((uint8_t)w[2] & 0x3F) : c;
	if (c >= 'a' && c <= 'z') put1(&f, c - 32);
	else if (c >= 'A' && c <= 'Z') put1(&f, c + 32);
	else if (c >= 0x430 && c <= 0x44F) put1(&f, c - 0x20);
	else if (c >= 0x410 && c <= 0x42F) put1(&f, c + 0x20);
	else if (c >= 0x450 && c <= 0x45F) put1(&f, c - 0x50);
	else if (c >= 0x400 && c <= 0x40F) put1(&f, c + 0x50);
	return f;
}
static int32_t scan(const struct ed_line *l, int32_t x, const struct firsts *f)   /* the next byte that may start one */
{
	for (; x < l->n; x++) {
		uint8_t b = (uint8_t)l->s[x];
		if (b == f->b[0] || (f->n > 1 && (b == f->b[1] || (f->n > 2 && b == f->b[2])))) return x;
	}
	return l->n;
}
int32_t nc_next_match(const struct ed *e, int32_t y, int32_t x, const char *w, int fold, int32_t *end)
{
	struct firsts f = firsts_of(w, fold);
	const struct ed_line *l = &e->l[y];
	for (x = scan(l, x, &f); x < l->n; x = scan(l, x + 1, &f))
		if (ed_match(e, y, x, w, fold, end) && *end > x) return x;
	return -1;
}
int32_t nc_count(const struct ed *e, const char *w, int fold, int32_t *at)
{
	int32_t n = 0, y1 = -1, x1 = 0, y2, x2, end;
	if (at) *at = 0;
	if (!w[0]) return 0;
	if (!ed_sel(e, &y1, &x1, &y2, &x2)) y1 = -1;
	struct firsts f = firsts_of(w, fold);
	for (int32_t y = 0; y < e->nl; y++) {
		const struct ed_line *l = &e->l[y];
		for (int32_t x = scan(l, 0, &f); x < l->n; ) {
			if (ed_match(e, y, x, w, fold, &end) && end > x) {
				n++;
				if (at && y == y1 && x == x1 && y2 == y && x2 == end) *at = n;
				x = scan(l, end, &f);           /* matches do not overlap */
			} else x = scan(l, x + 1, &f);
		}
	}
	return n;
}
int nc_replace(struct ed *e, const char *w, const char *r, int fold)
{
	int32_t y1, x1, y2, x2, end;
	if (!w[0]) return 0;
	if (ed_sel(e, &y1, &x1, &y2, &x2) && y1 == y2 && ed_match(e, y1, x1, w, fold, &end) && end == x2)
		if (ed_insert(e, r, (int32_t)strlen(r))) return -1;
	return ed_find(e, w, fold);
}
int32_t nc_replace_all(struct ed *e, const char *w, const char *r, int fold)
{
	int32_t wn = (int32_t)strlen(w), rn = (int32_t)strlen(r), n = 0, end, size = 0;
	if (!wn) return 0;
	struct firsts f = firsts_of(w, fold);
	for (int pass = 0; pass < 2; pass++) {  /* 1: the bytes; 2: the text */
		char *t = 0;
		if (pass) { if (!n) return 0; if (!(t = malloc((size_t)size + 1))) return -1; }
		int32_t k = 0, cy = e->y, cx = e->x, ny = cy, nx = cx;
		n = 0;
		for (int32_t y = 0; y < e->nl; y++) {
			const struct ed_line *l = &e->l[y];
			for (int32_t x = 0; x < l->n; ) {
				int32_t q = scan(l, x, &f);
				if (q > x) { if (t) memcpy(t + k, l->s + x, (size_t)(q - x)); k += q - x; x = q; continue; }
				if (ed_match(e, y, x, w, fold, &end) && end > x) {
					if (t) memcpy(t + k, r, (size_t)rn);
					k += rn; n++;
					if (y == cy && end <= cx) nx += rn - (end - x);   /* the cursor's place in the new text */
					x = end;
				} else {
					if (t) t[k] = l->s[x];
					k++; x++;
				}
			}
			if (y < e->nl - 1) { if (t) t[k] = '\n'; k++; }
		}
		if (!pass) { size = k; continue; }
		e->ay = 0; e->ax = 0; e->y = e->nl - 1; e->x = e->l[e->y].n; e->mark = 0; e->kept = 0;   /* all, replaced: one step */
		int bad = ed_insert(e, t, k);
		free(t);
		if (bad) return -1;
		e->y = ny < e->nl ? ny : e->nl - 1;
		e->x = nx < 0 ? 0 : nx > e->l[e->y].n ? e->l[e->y].n : nx;
		while (e->x > 0 && cont(e->l[e->y].s[e->x])) e->x--;
		e->want = ed_col(e, e->y, e->x);
		return n;
	}
	return n;
}
