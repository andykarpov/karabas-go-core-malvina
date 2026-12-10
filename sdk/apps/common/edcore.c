/* Malvina OS: the core of the text editors (О9.6, edcore.h). Two changes underlie all: insert a text (it may hold
 * "\n") at a place, delete a range; each is recorded for undo with its group (a key's changes, a run of typing). A
 * change takes its memory first: no memory, nothing changed (e->oom set). */
#include <stdlib.h>
#include <string.h>
#include "edcore.h"
#include "keys.h"

struct ed_undo {
	struct ed_undo *next;
	uint8_t ins;                    /* 1: t was inserted at (y, x); 0: t was deleted from (y, x) */
	int32_t y, x, n, gid;
	int32_t cy, cx;                 /* the cursor before */
	char t[];
};

/* ---------------------------------------------------------------- lines */
static int grow(struct ed_line *l, int32_t need)
{
	if (need + 1 <= l->cap) return 0;
	int32_t c = l->cap ? l->cap : 16;
	while (c < need + 1) c *= 2;
	char *s = realloc(l->s, (size_t)c);
	if (!s) return -1;
	l->s = s; l->cap = c;
	return 0;
}
static int lines_room(struct ed *e, int32_t more)
{
	if (e->nl + more <= e->cap) return 0;
	int32_t c = e->cap ? e->cap : 64;
	while (c < e->nl + more) c *= 2;
	struct ed_line *l = realloc(e->l, sizeof *l * (size_t)c);
	if (!l) return -1;
	e->l = l; e->cap = c;
	return 0;
}
static void drop_list(struct ed_undo *u) { while (u) { struct ed_undo *n = u->next; free(u); u = n; } }
int ed_init(struct ed *e)
{
	memset(e, 0, sizeof *e);
	e->ay = -1;
	e->saved = -1;
	e->undo_max = ED_UNDO_MAX;
	if (lines_room(e, 1)) return -1;
	e->l[0] = (struct ed_line){ 0, 0, 0 };
	if (grow(&e->l[0], 0)) { free(e->l); e->l = 0; return -1; }
	e->l[0].s[0] = 0;
	e->nl = 1;
	return 0;
}
void ed_free(struct ed *e)
{
	for (int32_t i = 0; i < e->nl; i++) free(e->l[i].s);
	free(e->l); drop_list(e->u); drop_list(e->r); free(e->clip);
	memset(e, 0, sizeof *e);
}
int ed_load(struct ed *e, const char *t, int32_t n)
{
	struct ed f;
	if (ed_init(&f)) return -1;
	int32_t k = 0;
	for (int32_t i = 0; i < n; i++) if (t[i] == '\n') { k++; if (i && t[i - 1] == '\r') f.crlf = 1; }
	if (lines_room(&f, k + 1)) { ed_free(&f); return -1; }
	free(f.l[0].s);
	f.nl = 0;
	for (int32_t a = 0; ; ) {
		int32_t b = a;
		while (b < n && t[b] != '\n') b++;
		int32_t len = b - a;
		if (b < n && len && t[b - 1] == '\r') len--;
		struct ed_line *l = &f.l[f.nl++];
		*l = (struct ed_line){ 0, 0, 0 };
		if (grow(l, len)) { ed_free(&f); return -1; }
		memcpy(l->s, t + a, (size_t)len);
		l->s[len] = 0; l->n = len;
		if (b >= n) break;
		a = b + 1;
	}
	f.clip = e->clip; f.nclip = e->nclip;   /* the clipboard stays */
	e->clip = 0;
	ed_free(e);
	*e = f;
	return 0;
}
int32_t ed_size(const struct ed *e)
{
	int32_t n = 0;
	for (int32_t i = 0; i < e->nl; i++) n += e->l[i].n + (i < e->nl - 1 ? 1 + e->crlf : 0);
	return n;
}
int32_t ed_save(const struct ed *e, char *o)
{
	int32_t n = 0;
	for (int32_t i = 0; i < e->nl; i++) {
		memcpy(o + n, e->l[i].s, (size_t)e->l[i].n);
		n += e->l[i].n;
		if (i < e->nl - 1) { if (e->crlf) o[n++] = '\r'; o[n++] = '\n'; }
	}
	return n;
}

/* ---------------------------------------------------------------- columns, characters */
static int cont(char c) { return ((uint8_t)c & 0xC0) == 0x80; }
static int32_t next_x(const struct ed *e, int32_t y, int32_t x) { const struct ed_line *l = &e->l[y]; if (x < l->n) x++; while (x < l->n && cont(l->s[x])) x++; return x; }
static int32_t prev_x(const struct ed *e, int32_t y, int32_t x) { const struct ed_line *l = &e->l[y]; if (x > 0) x--; while (x > 0 && cont(l->s[x])) x--; return x; }
int32_t ed_col(const struct ed *e, int32_t y, int32_t x)
{
	const struct ed_line *l = &e->l[y];
	int32_t c = 0;
	for (int32_t i = 0; i < x && i < l->n; i++) {
		if (l->s[i] == '\t') c = (c / ED_TAB + 1) * ED_TAB;
		else if (!cont(l->s[i])) c++;
	}
	return c;
}
int32_t ed_x_at(const struct ed *e, int32_t y, int32_t col)
{
	const struct ed_line *l = &e->l[y];
	int32_t c = 0, i = 0;
	while (i < l->n) {
		int32_t nc = l->s[i] == '\t' ? (c / ED_TAB + 1) * ED_TAB : c + 1;
		if (nc > col) break;
		c = nc;
		i = next_x(e, y, i);
	}
	return i;
}
static int before(int32_t y1, int32_t x1, int32_t y2, int32_t x2) { return y1 < y2 || (y1 == y2 && x1 < x2); }
int ed_sel(const struct ed *e, int32_t *y1, int32_t *x1, int32_t *y2, int32_t *x2)
{
	if (e->ay < 0) return 0;
	if (e->kept) {
		if (before(e->ay, e->ax, e->by, e->bx)) { *y1 = e->ay; *x1 = e->ax; *y2 = e->by; *x2 = e->bx; }
		else { *y1 = e->by; *x1 = e->bx; *y2 = e->ay; *x2 = e->ax; }
		return before(*y1, *x1, *y2, *x2);
	}
	if (e->ay == e->y && e->ax == e->x) return 0;
	if (before(e->ay, e->ax, e->y, e->x)) { *y1 = e->ay; *x1 = e->ax; *y2 = e->y; *x2 = e->x; }
	else { *y1 = e->y; *x1 = e->x; *y2 = e->ay; *x2 = e->ax; }
	return 1;
}
int ed_selected(const struct ed *e, int32_t y, int32_t x)
{
	int32_t y1, x1, y2, x2;
	return ed_sel(e, &y1, &x1, &y2, &x2) && !before(y, x, y1, x1) && before(y, x, y2, x2);
}
static int32_t off_of(const struct ed *e, int32_t y, int32_t x) { int32_t o = 0; for (int32_t i = 0; i < y; i++) o += e->l[i].n + 1; return o + x; }
static void pos_of(const struct ed *e, int32_t o, int32_t *y, int32_t *x)
{
	int32_t i = 0;
	while (i < e->nl - 1 && o > e->l[i].n) { o -= e->l[i].n + 1; i++; }
	*y = i; *x = o > e->l[i].n ? e->l[i].n : o;
}
static char *text_of(const struct ed *e, int32_t y1, int32_t x1, int32_t y2, int32_t x2, int32_t *n)
{
	int32_t len = off_of(e, y2, x2) - off_of(e, y1, x1);
	char *t = malloc((size_t)len + 1);
	if (!t) return 0;
	int32_t k = 0;
	for (int32_t y = y1; y <= y2; y++) {
		int32_t a = y == y1 ? x1 : 0, b = y == y2 ? x2 : e->l[y].n;
		memcpy(t + k, e->l[y].s + a, (size_t)(b - a));
		k += b - a;
		if (y < y2) t[k++] = '\n';
	}
	t[k] = 0;
	*n = k;
	return t;
}

/* ---------------------------------------------------------------- the two changes */
static int raw_insert(struct ed *e, int32_t y, int32_t x, const char *t, int32_t n, int32_t *ey, int32_t *ex)
{
	int32_t k = 0;
	for (int32_t i = 0; i < n; i++) if (t[i] == '\n') k++;
	struct ed_line *l = &e->l[y];
	if (!k) {
		if (grow(l, l->n + n)) return -1;
		memmove(l->s + x + n, l->s + x, (size_t)(l->n - x + 1));
		memcpy(l->s + x, t, (size_t)n);
		l->n += n;
		*ey = y; *ex = x + n;
		return 0;
	}
	if (lines_room(e, k)) return -1;
	l = &e->l[y];
	struct ed_line *nw = calloc((size_t)k, sizeof *nw);     /* the new lines, all made before any change */
	if (!nw) return -1;
	const char *seg = t;
	int32_t tail = l->n - x, first = (int32_t)(memchr(t, '\n', (size_t)n) ? (const char *)memchr(t, '\n', (size_t)n) - t : n);
	int bad = grow(l, x + first);
	seg = t + first + 1;
	for (int32_t j = 0; j < k && !bad; j++) {
		const char *end = memchr(seg, '\n', (size_t)(t + n - seg));
		int32_t len = end ? (int32_t)(end - seg) : (int32_t)(t + n - seg);
		if (grow(&nw[j], len + (j == k - 1 ? tail : 0))) bad = 1;
		else { memcpy(nw[j].s, seg, (size_t)len); nw[j].n = len; nw[j].s[len] = 0; }
		seg += len + 1;
	}
	if (bad) { for (int32_t j = 0; j < k; j++) free(nw[j].s); free(nw); return -1; }
	struct ed_line *last = &nw[k - 1];               /* the tail after the last new line */
	int32_t lastlen = last->n;
	memcpy(last->s + last->n, l->s + x, (size_t)tail);
	last->n += tail;
	last->s[last->n] = 0;
	memcpy(l->s + x, t, (size_t)first);
	l->n = x + first;
	l->s[l->n] = 0;
	memmove(&e->l[y + 1 + k], &e->l[y + 1], sizeof *e->l * (size_t)(e->nl - y - 1));
	memcpy(&e->l[y + 1], nw, sizeof *nw * (size_t)k);
	e->nl += k;
	free(nw);
	*ey = y + k; *ex = lastlen;
	return 0;
}
static int raw_delete(struct ed *e, int32_t y1, int32_t x1, int32_t y2, int32_t x2)
{
	struct ed_line *a = &e->l[y1], *b = &e->l[y2];
	if (y1 == y2) {
		memmove(a->s + x1, a->s + x2, (size_t)(a->n - x2 + 1));
		a->n -= x2 - x1;
		return 0;
	}
	if (grow(a, x1 + b->n - x2)) return -1;
	b = &e->l[y2];
	memcpy(a->s + x1, b->s + x2, (size_t)(b->n - x2 + 1));
	a->n = x1 + b->n - x2;
	for (int32_t i = y1 + 1; i <= y2; i++) free(e->l[i].s);
	memmove(&e->l[y1 + 1], &e->l[y2 + 1], sizeof *e->l * (size_t)(e->nl - y2 - 1));
	e->nl -= y2 - y1;
	return 0;
}
static struct ed_undo *rec(int ins, int32_t y, int32_t x, const char *t, int32_t n, int32_t gid, int32_t cy, int32_t cx)
{
	struct ed_undo *u = malloc(sizeof *u + (size_t)n + 1);
	if (!u) return 0;
	u->next = 0; u->ins = (uint8_t)ins; u->y = y; u->x = x; u->n = n; u->gid = gid; u->cy = cy; u->cx = cx;
	memcpy(u->t, t, (size_t)n);
	u->t[n] = 0;
	return u;
}
static void push(struct ed *e, struct ed_undo *u)
{
	u->next = e->u; e->u = u;
	if (++e->nu > e->undo_max) {            /* the oldest groups go, whole */
		struct ed_undo *p = e->u;
		int32_t i = 1, keep = e->undo_max - e->undo_max / 8;
		while (p->next && (i < keep || p->next->gid == p->gid)) { p = p->next; i++; }
		int32_t d = p->next ? p->next->gid : -1;   /* the newest group dropped: undo all now stops after it */
		if (d >= 0 && e->saved == d) e->saved = -1;
		else if (d >= 0 && (e->saved == -1 || e->saved < d)) e->saved = -2;
		drop_list(p->next); p->next = 0;
		e->nu = i;
	}
}
static void unselect(struct ed *e) { e->ay = -1; e->mark = 0; e->kept = 0; }
/* a change done and recorded; the cursor after it, nothing selected */
static int ins_at(struct ed *e, int32_t y, int32_t x, const char *t, int32_t n)
{
	if (!n) return 0;
	struct ed_undo *u = rec(1, y, x, t, n, e->gid, e->y, e->x);
	int32_t ey, ex;
	if (!u || raw_insert(e, y, x, t, n, &ey, &ex)) { free(u); e->oom = 1; return -1; }
	push(e, u);
	e->y = ey; e->x = ex; e->changed = 1;
	unselect(e);
	return 0;
}
static int del_range(struct ed *e, int32_t y1, int32_t x1, int32_t y2, int32_t x2)
{
	if (!before(y1, x1, y2, x2)) return 0;
	int32_t n;
	char *t = text_of(e, y1, x1, y2, x2, &n);
	struct ed_undo *u = t ? rec(0, y1, x1, t, n, e->gid, e->y, e->x) : 0;
	free(t);
	if (!u || raw_delete(e, y1, x1, y2, x2)) { free(u); e->oom = 1; return -1; }
	push(e, u);
	e->y = y1; e->x = x1; e->changed = 1;
	unselect(e);
	return 0;
}
static int del_sel(struct ed *e)
{
	int32_t y1, x1, y2, x2;
	if (!ed_sel(e, &y1, &x1, &y2, &x2)) return 0;
	return del_range(e, y1, x1, y2, x2) ? -1 : 1;
}
/* one recorded change applied (back: its opposite); its end in *ey, *ex */
static int apply(struct ed *e, const struct ed_undo *u, int back, int32_t *ey, int32_t *ex)
{
	if (back ? !u->ins : u->ins) return raw_insert(e, u->y, u->x, u->t, u->n, ey, ex);
	pos_of(e, off_of(e, u->y, u->x) + u->n, ey, ex);
	if (raw_delete(e, u->y, u->x, *ey, *ex)) return -1;
	*ey = u->y; *ex = u->x;
	return 0;
}
static void settle(struct ed *e)
{
	if (e->y >= e->nl) e->y = e->nl - 1;
	if (e->x > e->l[e->y].n) e->x = e->l[e->y].n;
	while (e->x > 0 && ((uint8_t)e->l[e->y].s[e->x] & 0xC0) == 0x80) e->x--;
	e->want = ed_col(e, e->y, e->x);
}
static int replay(struct ed *e, struct ed_undo **from, struct ed_undo **to, int undo)
{
	if (!*from) return 0;
	int32_t g = (*from)->gid;
	while (*from && (*from)->gid == g) {
		struct ed_undo *u = *from;
		int32_t ey, ex;
		if (apply(e, u, undo, &ey, &ex)) { e->oom = 1; break; }   /* no memory: the group half done, the lists true */
		*from = u->next;
		u->next = *to; *to = u;
		e->nu += undo ? -1 : 1;
		if (undo) { e->y = u->cy; e->x = u->cx; } else { e->y = ey; e->x = ex; }
	}
	unselect(e);
	e->changed = (e->u ? e->u->gid : -1) != e->saved; e->typing = 0;   /* back to the saved text: not changed */
	settle(e);
	e->gid++;
	return 1;
}
void ed_saved(struct ed *e)
{
	e->changed = 0;
	e->typing = 0; e->gid++;                /* the next change a group of its own (typing goes on: not the saved one) */
	e->saved = e->u ? e->u->gid : -1;
}
int ed_undo(struct ed *e) { e->oom = 0; return replay(e, &e->u, &e->r, 1); }
int ed_redo(struct ed *e) { e->oom = 0; return replay(e, &e->r, &e->u, 0); }

/* a key's (an insert's) changes as one step: no memory half way, those done are undone and the editor as before */
struct before { struct ed_undo *u; int32_t y, x, want, ay, ax, by, bx; int mark, kept, changed, typing; };
static struct before step_begin(struct ed *e)
{
	e->oom = 0;
	return (struct before){ e->u, e->y, e->x, e->want, e->ay, e->ax, e->by, e->bx, e->mark, e->kept, e->changed, e->typing };
}
static void step_end(struct ed *e, const struct before *b)
{
	if (!e->oom) { if (e->u != b->u) { drop_list(e->r); e->r = 0; } return; }
	while (e->u != b->u) {
		struct ed_undo *u = e->u;
		int32_t ey, ex;
		if (apply(e, u, 1, &ey, &ex)) { settle(e); return; }   /* not even that: the rest stays undoable */
		e->u = u->next; e->nu--;
		free(u);
	}
	e->y = b->y; e->x = b->x; e->want = b->want; e->ay = b->ay; e->ax = b->ax; e->by = b->by; e->bx = b->bx;
	e->mark = b->mark; e->kept = b->kept; e->changed = b->changed; e->typing = b->typing;
}
static int insert1(struct ed *e, const char *t, int32_t n)
{
	if (e->kept) unselect(e);               /* a kept block is not typed over */
	if (del_sel(e) < 0) return -1;
	int r = ins_at(e, e->y, e->x, t, n);
	e->want = ed_col(e, e->y, e->x);
	return r;
}
int ed_insert(struct ed *e, const char *t, int32_t n)
{
	struct before b = step_begin(e);
	e->gid++;
	insert1(e, t, n);
	step_end(e, &b);
	return e->oom ? -1 : 0;
}

/* ---------------------------------------------------------------- search */
static uint32_t cp(const char *s, int32_t *i, int32_t n)        /* a character, folded for comparing */
{
	uint32_t c = (uint8_t)s[*i];
	(*i)++;
	if (c >= 0xC0 && *i < n && cont(s[*i])) {
		if (c < 0xE0) c = (c & 0x1F) << 6 | ((uint8_t)s[(*i)++] & 0x3F);
		else if (*i + 1 < n && cont(s[*i + 1])) { c = (c & 0x0F) << 12 | ((uint8_t)s[*i] & 0x3F) << 6 | ((uint8_t)s[*i + 1] & 0x3F); *i += 2; }
	}
	return c;
}
static uint32_t fold(uint32_t c)
{
	if (c >= 'A' && c <= 'Z') return c + 32;
	if (c >= 0x410 && c <= 0x42F) return c + 0x20;
	if (c >= 0x400 && c <= 0x40F) return c + 0x50;
	return c;
}
static int match(const char *s, int32_t n, int32_t at, const char *w, int32_t wn, int f, int32_t *end)
{
	int32_t i = at, j = 0;
	while (j < wn) {
		if (i >= n) return 0;
		uint32_t a = cp(s, &i, n), b = cp(w, &j, wn);
		if (f ? fold(a) != fold(b) : a != b) return 0;
	}
	*end = i;
	return 1;
}
int ed_find(struct ed *e, const char *w, int f)
{
	int32_t wn = (int32_t)strlen(w), end;
	if (!wn) return 0;
	for (int32_t k = 0; k <= e->nl; k++) {
		int32_t y = (e->y + k) % e->nl;
		const struct ed_line *l = &e->l[y];
		int32_t from = k == 0 ? e->x : 0;
		if (k == e->nl && y == e->y) from = 0;  /* round: the cursor's line from its start */
		for (int32_t x = from; x < l->n; x = next_x(e, y, x))
			if (match(l->s, l->n, x, w, wn, f, &end)) {
				e->ay = y; e->ax = x; e->y = y; e->x = end; e->mark = 0; e->kept = 0;
				e->want = ed_col(e, y, end);
				return 1;
			}
	}
	return 0;
}

/* ---------------------------------------------------------------- moves */
static int word(char c) { return (uint8_t)c >= 0x80 || (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; }
static void moved(struct ed *e, int sel, int32_t oy, int32_t ox, int keep_want)
{
	if (sel) { if (e->ay < 0 || e->kept) { e->ay = oy; e->ax = ox; } e->kept = 0; }
	else if (!e->mark && !e->kept) e->ay = -1;
	if (!keep_want) e->want = ed_col(e, e->y, e->x);
	e->typing = 0;
}
void ed_goto(struct ed *e, int32_t line)
{
	e->y = line < 1 ? 0 : line > e->nl ? e->nl - 1 : line - 1;
	e->x = 0; e->ay = -1; e->mark = 0; e->kept = 0; e->want = 0;
}
void ed_view(struct ed *e, int32_t w, int32_t h)
{
	if (h < 1) h = 1;
	if (w < 1) w = 1;
	if (e->y < e->top) e->top = e->y;
	if (e->y >= e->top + h) e->top = e->y - h + 1;
	int32_t c = ed_col(e, e->y, e->x);
	if (c < e->left) e->left = c;
	if (c >= e->left + w) e->left = c - w + 1;
}
static int block(struct ed *e, int move)        /* F5 / F6: the selection to the cursor */
{
	int32_t y1, x1, y2, x2, n;
	if (!ed_sel(e, &y1, &x1, &y2, &x2)) return 1;
	int32_t c = off_of(e, e->y, e->x), s1 = off_of(e, y1, x1), s2 = off_of(e, y2, x2);
	if (c >= s1 && c <= s2) return 1;       /* inside: nothing */
	char *t = text_of(e, y1, x1, y2, x2, &n);
	if (!t) { e->oom = 1; return 1; }
	int32_t y, x, ey, ex;
	pos_of(e, c, &y, &x);                   /* inserted first: no memory never loses the block */
	if (ins_at(e, y, x, t, n)) { free(t); return 1; }
	if (move) {
		int32_t d = c < s1 ? n : 0;
		pos_of(e, s1 + d, &y, &x); pos_of(e, s2 + d, &ey, &ex);
		if (del_range(e, y, x, ey, ex)) { free(t); return 1; }
		if (c > s2) c -= n;
	}
	pos_of(e, c, &y, &x);                   /* the block kept where it went, the cursor at its start */
	pos_of(e, c + n, &ey, &ex);
	e->ay = y; e->ax = x; e->by = ey; e->bx = ex; e->kept = 1; e->y = y; e->x = x;
	e->want = ed_col(e, e->y, e->x);
	free(t);
	return 1;
}
static int key1(struct ed *e, uint32_t k, int32_t h)
{
	uint32_t m = k & K_MODS, b = k & ~K_MODS;
	int sel = (m & K_SHIFT) != 0, ctrl = (m & K_CTRL) != 0;
	int32_t oy = e->y, ox = e->x;
	e->oom = 0;
	if (b < K_KEY && !(m & (K_CTRL | K_ALT))) {     /* a character */
		if (b < 0x20 && b != '\t') return 0;
		char u[4];
		int n = b < 0x80 ? (u[0] = (char)b, 1) : b < 0x800 ? (u[0] = (char)(0xC0 | b >> 6), u[1] = (char)(0x80 | (b & 63)), 2)
		        : b < 0x10000 ? (u[0] = (char)(0xE0 | b >> 12), u[1] = (char)(0x80 | (b >> 6 & 63)), u[2] = (char)(0x80 | (b & 63)), 3)
		        : (u[0] = (char)(0xF0 | b >> 18), u[1] = (char)(0x80 | (b >> 12 & 63)), u[2] = (char)(0x80 | (b >> 6 & 63)), u[3] = (char)(0x80 | (b & 63)), 4);
		int32_t a1, b1, a2, b2;
		if (!e->typing || ed_sel(e, &a1, &b1, &a2, &b2) || b == ' ') e->gid++;   /* a word a group */
		if (e->over && !e->kept && !ed_sel(e, &a1, &b1, &a2, &b2) && e->x < e->l[e->y].n)   /* replace: the next one out */
			if (del_range(e, e->y, e->x, e->y, next_x(e, e->y, e->x))) return 1;
		insert1(e, u, n);
		e->typing = 1;
		return 1;
	}
	if (b == K_INS && !m) { e->over = !e->over; e->typing = 0; return 1; }
	if (b == K_TAB && !m) { e->gid++; insert1(e, "\t", 1); e->typing = 0; return 1; }
	e->typing = 0;
	if (m == K_CTRL) switch (b) {
	case 'a': e->ay = 0; e->ax = 0; e->y = e->nl - 1; e->x = e->l[e->y].n; e->mark = 0; e->kept = 0; e->want = ed_col(e, e->y, e->x); return 1;
	case 'c': case 'x': {
		int32_t y1, x1, y2, x2, n;
		if (!ed_sel(e, &y1, &x1, &y2, &x2)) return 1;
		char *t = text_of(e, y1, x1, y2, x2, &n);
		if (!t) { e->oom = 1; return 1; }
		free(e->clip); e->clip = t; e->nclip = n;
		if (b == 'x') { e->gid++; del_sel(e); e->want = ed_col(e, e->y, e->x); }
		return 1;
	}
	case 'v': if (e->clip) { e->gid++; insert1(e, e->clip, e->nclip); } return 1;
	}
	if (!m && b == K_F3) {                  /* the mark on; again: the block kept; a third time: none */
		if (e->kept) { e->kept = 0; e->ay = -1; }
		else if (e->mark) { e->mark = 0; e->by = e->y; e->bx = e->x; e->kept = 1; if (e->ay == e->by && e->ax == e->bx) { e->kept = 0; e->ay = -1; } }
		else { e->mark = 1; e->kept = 0; e->ay = e->y; e->ax = e->x; }
		return 1;
	}
	if (!m && (b == K_F5 || b == K_F6)) { e->gid++; return block(e, b == K_F6); }
	if (!m && b == K_F8) { e->gid++; del_sel(e); e->want = ed_col(e, e->y, e->x); return 1; }
	if (!m && b == K_ENTER) {
		e->gid++;
		char t[64];
		int32_t n = 0;
		t[n++] = '\n';
		const struct ed_line *l = &e->l[e->y];       /* the indent kept */
		for (int32_t i = 0; i < l->n && i < e->x && (l->s[i] == ' ' || l->s[i] == '\t') && n < (int32_t)sizeof t; i++) t[n++] = l->s[i];
		insert1(e, t, n);
		return 1;
	}
	if (!m && (b == K_BS || b == K_DEL)) {
		e->gid++;
		if (e->kept) { e->kept = 0; e->ay = -1; }   /* a kept block: BS / Del are the cursor's */
		else if (del_sel(e)) { e->want = ed_col(e, e->y, e->x); return 1; }
		if (b == K_BS) {
			if (e->x) del_range(e, e->y, prev_x(e, e->y, e->x), e->y, e->x);
			else if (e->y) del_range(e, e->y - 1, e->l[e->y - 1].n, e->y, 0);
		} else {
			if (e->x < e->l[e->y].n) del_range(e, e->y, e->x, e->y, next_x(e, e->y, e->x));
			else if (e->y < e->nl - 1) del_range(e, e->y, e->x, e->y + 1, 0);
		}
		e->want = ed_col(e, e->y, e->x);
		return 1;
	}
	if (m & ~(K_SHIFT | K_CTRL)) return 0;
	int keep = 0;
	switch (b) {
	case K_LEFT:
		if (ctrl) {                             /* the word's start before */
			if (!e->x) { if (e->y) { e->y--; e->x = e->l[e->y].n; } break; }
			const struct ed_line *l = &e->l[e->y];
			int32_t x = e->x;
			while (x > 0 && !word(l->s[prev_x(e, e->y, x)])) x = prev_x(e, e->y, x);
			while (x > 0 && word(l->s[prev_x(e, e->y, x)])) x = prev_x(e, e->y, x);
			e->x = x;
		} else if (e->x) e->x = prev_x(e, e->y, e->x);
		else if (e->y) { e->y--; e->x = e->l[e->y].n; }
		break;
	case K_RIGHT:
		if (ctrl) {                             /* the next word's start */
			const struct ed_line *l = &e->l[e->y];
			if (e->x >= l->n) { if (e->y < e->nl - 1) { e->y++; e->x = 0; } break; }
			while (e->x < l->n && word(l->s[e->x])) e->x = next_x(e, e->y, e->x);
			while (e->x < l->n && !word(l->s[e->x])) e->x = next_x(e, e->y, e->x);
		} else if (e->x < e->l[e->y].n) e->x = next_x(e, e->y, e->x);
		else if (e->y < e->nl - 1) { e->y++; e->x = 0; }
		break;
	case K_UP: case K_DOWN: case K_PGUP: case K_PGDN: {
		int32_t d = b == K_UP ? -1 : b == K_DOWN ? 1 : b == K_PGUP ? -(h > 1 ? h - 1 : 1) : (h > 1 ? h - 1 : 1);
		int32_t y = e->y + d;
		if (y < 0) y = 0;
		if (y >= e->nl) y = e->nl - 1;
		if (b == K_PGUP || b == K_PGDN) { e->top += y - e->y; if (e->top < 0) e->top = 0; }
		e->y = y;
		e->x = ed_x_at(e, y, e->want);
		keep = 1;
		break;
	}
	case K_HOME: if (ctrl) e->y = 0; e->x = 0; break;
	case K_END: if (ctrl) e->y = e->nl - 1; e->x = e->l[e->y].n; break;
	default: return 0;
	}
	moved(e, sel, oy, ox, keep);
	return 1;
}
int ed_key(struct ed *e, uint32_t k, int32_t h)
{
	if (k == (K_CTRL | 'z')) { ed_undo(e); return 1; }
	if (k == (K_CTRL | 'y')) { ed_redo(e); return 1; }
	struct before b = step_begin(e);
	int r = key1(e, k, h);
	step_end(e, &b);
	return r;
}

/* ---------------------------------------------------------------- Б1.2: Notepad's search */
int ed_match(const struct ed *e, int32_t y, int32_t x, const char *w, int f, int32_t *end)
{
	int32_t wn = (int32_t)strlen(w);
	return wn && y >= 0 && y < e->nl && x >= 0 && x <= e->l[y].n && match(e->l[y].s, e->l[y].n, x, w, wn, f, end);
}
int ed_find_back(struct ed *e, const char *w, int f)
{
	int32_t wn = (int32_t)strlen(w), end, sy = e->y, sx = e->x, y1, x1, y2, x2;
	if (!wn) return 0;
	if (ed_sel(e, &y1, &x1, &y2, &x2)) { sy = y1; sx = x1; }
	for (int32_t k = 0; k <= e->nl; k++) {
		int32_t y = ((sy - k) % e->nl + e->nl) % e->nl, best = -1, bend = 0;
		const struct ed_line *l = &e->l[y];
		for (int32_t x = 0; x < l->n; x = next_x(e, y, x)) {
			if (k == 0 && x >= sx) break;           /* the start's line: before it */
			if (k == e->nl && x < sx) continue;     /* round: the start's line after it */
			if (match(l->s, l->n, x, w, wn, f, &end)) { best = x; bend = end; }
		}
		if (best >= 0) {
			e->ay = y; e->ax = best; e->y = y; e->x = bend; e->mark = 0; e->kept = 0;
			e->want = ed_col(e, y, bend);
			return 1;
		}
	}
	return 0;
}
