/* Malvina OS: mvscript (О10.3, mvscript.h) - the handles, the rows, the menus, the pump of events, the dialogs;
 * О10.4: drawing on a canvas (circles and boxes made of the machine's points and spans here), sound.
 * No OS call: the machine is msb.h's. One task (the script's). О11.2: no static state - all of it in ms_t (S). */
#include <stdlib.h>
#include <string.h>
#include "mvscript.h"
#include "msb.h"

#define MENU_MAX 64
#define COLS_MAX 8
#define PEND 8
#define FLUSH_MS 100                    /* rows added: shown at once, then at most this often until the pump */

struct mitem { char text[64]; uint32_t key, mods; uint8_t level, sep; };
struct col { char *title; int32_t width; uint32_t flags; };
struct obj {
	int32_t gen;                    /* the slot's generation: in its handles */
	uint8_t used, kind;
	uint8_t enabled, visible, dirty;
	int16_t win;                    /* its window's slot (a window: its own) */
	int32_t id;                     /* ui's id; a window: its place in W */
	int32_t min, max;
	char **rows;                    /* a list's, a table's, a drop-down's, tabs' */
	int32_t nrows, caprows;
	uint32_t shown;                 /* when its rows were last given to ui (msb_ms) */
	struct col *cols;               /* a table's */
	int32_t ncols;
	int32_t w0, h0;                 /* О11.3: its size as added */
	uint32_t flags;
};
struct wslot {
	msb_win *b;                     /* NULL: free */
	int16_t slot;
	char title[64];
	struct mitem *menu;
	int32_t nmenu;
	int32_t group;                  /* radio buttons added one after another: one group */
	uint8_t last_radio;
	int32_t page_tabs, page;        /* ms_page: ui's id of the tabs, the page */
	uint32_t order;                 /* when it opened (the newest: the current one) */
	int32_t bw, bh, cw, ch;         /* О11.3: its content as opened, now */
};

struct ms {
	struct obj *O;                  /* MS_OBJS, kept once made: the generations go on */
	struct wslot W[MS_WINDOWS];
	int cur;                        /* the window of the last event / the last opened (its W place); -1 */
	uint32_t opened;
	int named;
	struct ms_event pend[PEND];
	int npend;
	msb *M;                         /* its machine */
};

static ms_h handle(ms_t *S, int s) { return (ms_h)(((uint32_t)S->O[s].gen << MS_SLOT_BITS) | (uint32_t)s); }
static struct obj *get(ms_t *S, ms_h h)
{
	int s = (int)((uint32_t)h & (MS_OBJS - 1));
	if (!S->O || h <= 0 || s == 0 || !S->O[s].used || handle(S, s) != h) return NULL;
	return &S->O[s];
}
static int slot_new(ms_t *S)
{
	if (!S->O && !(S->O = calloc(MS_OBJS, sizeof *S->O))) return MS_ENOMEM;
	for (int s = 1; s < MS_OBJS; s++)
		if (!S->O[s].used) {
			S->O[s].gen = (S->O[s].gen + 1) & 0x7FFFFF;
			if (!S->O[s].gen) S->O[s].gen = 1;
			S->O[s].used = 1;
			return s;
		}
	return MS_EFULL;
}
static void rows_free(struct obj *o)
{
	for (int32_t i = 0; i < o->nrows; i++) free(o->rows[i]);
	free(o->rows);
	o->rows = NULL;
	o->nrows = o->caprows = 0;
}
static void slot_free(ms_t *S, int s)
{
	struct obj *o = &S->O[s];
	rows_free(o);
	for (int32_t i = 0; i < o->ncols; i++) free(o->cols[i].title);
	free(o->cols);
	int32_t gen = o->gen;
	memset(o, 0, sizeof *o);
	o->gen = gen;                   /* its old handles stay wrong */
}
static struct wslot *win_of(ms_t *S, const struct obj *o) { return &S->W[S->O[o->win].id]; }
static int has_rows(int k) { return k == MS_LIST || k == MS_TABLE || k == MS_DROP || k == MS_TABS; }
static int has_value(int k)
{
	return k == MS_CHECK || k == MS_RADIO || has_rows(k) || k == MS_NUMBER || k == MS_PROGRESS || k == MS_SLIDER;
}

static int flush_one(ms_t *S, struct obj *o)
{
	o->dirty = 0;
	o->shown = msb_ms();
	return msb_items(win_of(S, o)->b, o->id, (const char *const *)o->rows, o->nrows);
}
static void flush(ms_t *S)
{
	if (S->O) for (int s = 1; s < MS_OBJS; s++) if (S->O[s].used && S->O[s].dirty) flush_one(S, &S->O[s]);
}
static int row_push(struct obj *o, const char *s, size_t n)
{
	if (o->nrows == o->caprows) {
		int32_t c = o->caprows ? o->caprows * 2 : 16;
		char **r = realloc(o->rows, (size_t)c * sizeof *r);
		if (!r) return MS_ENOMEM;
		o->rows = r;
		o->caprows = c;
	}
	char *t = malloc(n + 1);
	if (!t) return MS_ENOMEM;
	memcpy(t, s, n);
	t[n] = 0;
	o->rows[o->nrows++] = t;
	o->dirty = 1;
	return 0;
}

/* ------------------------------------------------------------------------------------------------ windows */
static int newest(ms_t *S)
{
	int k = -1;
	for (int i = 0; i < MS_WINDOWS; i++) if (S->W[i].b && (k < 0 || S->W[i].order > S->W[k].order)) k = i;
	return k;
}
static int current(ms_t *S)
{
	if (S->cur >= 0 && S->W[S->cur].b) return S->cur;
	return S->cur = newest(S);
}
ms_h ms_window(ms_t *S, const char *title, int32_t w, int32_t h, uint32_t flags)
{
	if (!title || w <= 0 || h <= 0 || w > 2000 || h > 2000 || (flags & ~(uint32_t)(MS_RESIZE | MS_FIXED))) return MS_EARG;
	int k;
	for (k = 0; k < MS_WINDOWS && S->W[k].b; k++) ;
	if (k == MS_WINDOWS) return MS_EFULL;
	int s = slot_new(S);
	if (s < 0) return s;
	msb_win *b = msb_open(S->M, title, w, h, (flags & MS_RESIZE) != 0);
	if (!b) { slot_free(S, s); return MS_EBUSY; }
	memset(&S->W[k], 0, sizeof S->W[k]);
	S->W[k].b = b;
	S->W[k].slot = (int16_t)s;
	S->W[k].order = ++S->opened;
	S->W[k].bw = S->W[k].cw = w;
	S->W[k].bh = S->W[k].ch = h;
	size_t n = strlen(title);
	if (n > sizeof S->W[k].title - 1) { n = sizeof S->W[k].title - 1; while (n && ((uint8_t)title[n] & 0xC0) == 0x80) n--; }
	memcpy(S->W[k].title, title, n);
	S->W[k].title[n] = 0;
	S->O[s].kind = MS_WINDOW;
	S->O[s].win = (int16_t)s;
	S->O[s].id = k;
	S->O[s].enabled = S->O[s].visible = 1;
	S->cur = k;
	if (!S->named) { msb_app_name(title); S->named = 1; }    /* the program is called as its first window */
	return handle(S, s);
}
static void drop_pending(ms_t *S, int s)
{
	int j = 0;
	for (int i = 0; i < S->npend; i++) {
		int ps = (int)((uint32_t)S->pend[i].source & (MS_OBJS - 1));
		if (S->O[ps].win != s || !S->O[ps].used) S->pend[j++] = S->pend[i];
	}
	S->npend = j;
}
static void win_close(ms_t *S, int s)
{
	struct wslot *w = &S->W[S->O[s].id];
	drop_pending(S, s);
	for (int e = 1; e < MS_OBJS; e++) if (e != s && S->O[e].used && S->O[e].win == s) slot_free(S, e);
	msb_close(w->b);
	free(w->menu);
	memset(w, 0, sizeof *w);
	slot_free(S, s);
}
int ms_close(ms_t *S, ms_h h)
{
	struct obj *o = get(S, h);
	if (!o) return MS_EHANDLE;
	if (o->kind != MS_WINDOW) return MS_EKIND;
	win_close(S, (int)(o - S->O));
	return 0;
}

/* ----------------------------------------------------------------------------------------------- elements */
static int set_rows_text(struct obj *o, const char *t)    /* "a|b|c" */
{
	if (!t || !*t) return 0;
	for (const char *p = t;;) {
		const char *e = strchr(p, '|');
		size_t n = e ? (size_t)(e - p) : strlen(p);
		int r = row_push(o, p, n);
		if (r) return r;
		if (!e) return 0;
		p = e + 1;
	}
}
ms_h ms_add(ms_t *S, ms_h win, int kind, const struct ms_item *it)
{
	struct obj *wo = get(S, win);
	if (!wo) return MS_EHANDLE;
	if (wo->kind != MS_WINDOW) return MS_EKIND;
	if (kind < MS_LABEL || kind > MS_CANVAS || kind == 8 || kind == 11 || kind == 12) return MS_EARG;
	if (it->w < 0 || it->h < 0 || (it->flags & ~(uint32_t)MS_EL_FLAGS)) return MS_EARG;
	if ((kind == MS_NUMBER || kind == MS_SLIDER) && it->min > it->max) return MS_EARG;
	if (kind == MS_PROGRESS && it->max <= 0) return MS_EARG;
	int ws = (int)(wo - S->O);
	struct wslot *w = &S->W[wo->id];
	int s = slot_new(S);
	if (s < 0) return s;
	struct obj *o = &S->O[s];
	o->kind = (uint8_t)kind;
	o->win = (int16_t)ws;
	o->min = kind == MS_PROGRESS ? 0 : it->min;
	o->max = it->max;
	o->enabled = !(it->flags & MS_OFF);
	o->visible = !(it->flags & MS_HIDDEN);
	o->w0 = it->w;
	o->h0 = it->h;
	o->flags = it->flags;
	struct msb_item b = { kind, it->flags, it->x, it->y, it->w, it->h, w->page ? w->page : 0, w->page ? w->page_tabs : 0,
	                      0, has_rows(kind) ? NULL : it->text, it->hint, it->value, it->min, it->max };
	if (kind == MS_PROGRESS) { b.value = 0; b.min = 0; }
	if (kind == MS_RADIO) {
		if (!w->last_radio) w->group++;
		b.group = w->group;
	}
	w->last_radio = kind == MS_RADIO;
	int32_t id = msb_add(w->b, &b);
	if (id < 0) { slot_free(S, s); return id; }
	o->id = id;
	if (has_rows(kind)) {
		int r = set_rows_text(o, it->text);
		if (!r && o->nrows) r = flush_one(S, o);
		if (r) { msb_show(w->b, id, 0); slot_free(S, s); return r; }
	}
	return handle(S, s);
}
int ms_page(ms_t *S, ms_h tabs, int32_t page)
{
	struct obj *o = get(S, tabs);
	if (!o) return MS_EHANDLE;
	if (o->kind != MS_TABS) return MS_EKIND;
	if (page < 0 || page > 255) return MS_EARG;
	struct wslot *w = win_of(S, o);
	w->page_tabs = o->id;
	w->page = page;
	return 0;
}
int ms_get(ms_t *S, ms_h h, int prop, int32_t *v)
{
	struct obj *o = get(S, h);
	if (!o) return MS_EHANDLE;
	switch (prop) {
	case MS_P_VALUE:
		if (!has_value(o->kind)) return MS_EKIND;
		if (o->dirty) flush_one(S, o);
		*v = msb_get(win_of(S, o)->b, o->id);
		return 0;
	case MS_P_MIN: case MS_P_MAX:
		if (o->kind != MS_NUMBER && o->kind != MS_SLIDER && o->kind != MS_PROGRESS) return MS_EKIND;
		*v = prop == MS_P_MIN ? o->min : o->max;
		return 0;
	case MS_P_ENABLED: *v = o->enabled; return 0;
	case MS_P_VISIBLE: *v = o->visible; return 0;
	case MS_P_COUNT:
		if (!has_rows(o->kind)) return MS_EKIND;
		*v = o->nrows;
		return 0;
	case MS_P_W: case MS_P_H: {
		const struct wslot *w = win_of(S, o);
		if (o->kind == MS_WINDOW) { *v = prop == MS_P_W ? w->cw : w->ch; return 0; }
		if (prop == MS_P_W) *v = o->w0 + ((o->flags & MS_WIDE) ? w->cw - w->bw : 0);
		else *v = o->h0 + ((o->flags & MS_TALL) ? w->ch - w->bh : 0);
		if (*v < 0) *v = 0;
		return 0;
	}
	}
	return MS_EARG;
}
int ms_set(ms_t *S, ms_h h, int prop, int32_t v)
{
	struct obj *o = get(S, h);
	if (!o) return MS_EHANDLE;
	if (o->kind == MS_WINDOW) return MS_EKIND;
	msb_win *b = win_of(S, o)->b;
	switch (prop) {
	case MS_P_VALUE:
		if (!has_value(o->kind)) return MS_EKIND;
		if (has_rows(o->kind) && (v < -1 || v >= o->nrows || (v < 0 && o->kind != MS_LIST && o->kind != MS_TABLE))) return MS_EARG;
		if ((o->kind == MS_NUMBER || o->kind == MS_SLIDER || o->kind == MS_PROGRESS) && (v < o->min || v > o->max)) return MS_EARG;
		if ((o->kind == MS_CHECK || o->kind == MS_RADIO) && v != 0 && v != 1) return MS_EARG;
		if (o->dirty) flush_one(S, o);
		return msb_set(b, o->id, v);
	case MS_P_ENABLED: o->enabled = v != 0; return msb_enable(b, o->id, v != 0);
	case MS_P_VISIBLE: o->visible = v != 0; return msb_show(b, o->id, v != 0);
	}
	return MS_EKIND;
}
static int copy_out(const char *s, char *buf, int32_t size)
{
	int32_t n = (int32_t)strlen(s);
	if (size > 0) {
		int32_t m = n < size - 1 ? n : size - 1;
		memcpy(buf, s, (size_t)m);
		buf[m] = 0;
	}
	return n;
}
int ms_text(ms_t *S, ms_h h, char *buf, int32_t size)
{
	struct obj *o = get(S, h);
	if (!o) return MS_EHANDLE;
	if (o->kind == MS_WINDOW) return copy_out(S->W[o->id].title, buf, size);
	if (has_rows(o->kind)) {
		if (o->dirty) flush_one(S, o);
		int32_t v = msb_get(win_of(S, o)->b, o->id);
		return copy_out(v >= 0 && v < o->nrows ? o->rows[v] : "", buf, size);
	}
	if (o->kind == MS_CANVAS || o->kind == MS_NUMBER || o->kind == MS_SLIDER || o->kind == MS_PROGRESS) return MS_EKIND;
	return msb_text_get(win_of(S, o)->b, o->id, buf, size);
}
int ms_set_text(ms_t *S, ms_h h, const char *s)
{
	struct obj *o = get(S, h);
	if (!o) return MS_EHANDLE;
	if (!s) return MS_EARG;
	if (o->kind == MS_WINDOW) {
		struct wslot *w = &S->W[o->id];
		size_t n = strlen(s);
		if (n > sizeof w->title - 1) { n = sizeof w->title - 1; while (n && ((uint8_t)s[n] & 0xC0) == 0x80) n--; }
		memcpy(w->title, s, n);
		w->title[n] = 0;
		return msb_title(w->b, w->title);
	}
	if (o->kind != MS_LABEL && o->kind != MS_BUTTON && o->kind != MS_FIELD && o->kind != MS_CHECK && o->kind != MS_RADIO)
		return MS_EKIND;
	return msb_text(win_of(S, o)->b, o->id, s);
}
int ms_row(ms_t *S, ms_h h, int32_t i, const char **s)
{
	struct obj *o = get(S, h);
	if (!o) return MS_EHANDLE;
	if (!has_rows(o->kind)) return MS_EKIND;
	if (i < 0 || i >= o->nrows) return MS_EARG;
	*s = o->rows[i];
	return 0;
}
int ms_add_row(ms_t *S, ms_h h, const char *s)
{
	struct obj *o = get(S, h);
	if (!o) return MS_EHANDLE;
	if (!has_rows(o->kind)) return MS_EKIND;
	if (!s) return MS_EARG;
	int r = row_push(o, s, strlen(s));
	if (r) return r;
	if (msb_ms() - o->shown >= FLUSH_MS) return flush_one(S, o);   /* else at the pump (a file of rows: not each) */
	return 0;
}
int ms_clear(ms_t *S, ms_h h)
{
	struct obj *o = get(S, h);
	if (!o) return MS_EHANDLE;
	if (!has_rows(o->kind)) return MS_EKIND;
	rows_free(o);
	return flush_one(S, o);
}
int ms_column(ms_t *S, ms_h table, const char *title, int32_t width, uint32_t flags)
{
	struct obj *o = get(S, table);
	if (!o) return MS_EHANDLE;
	if (o->kind != MS_TABLE) return MS_EKIND;
	if (!title || width < 0 || (flags & ~(uint32_t)MS_RIGHT)) return MS_EARG;
	if (o->ncols == COLS_MAX) return MS_EFULL;
	if (!o->cols && !(o->cols = calloc(COLS_MAX, sizeof *o->cols))) return MS_ENOMEM;
	char *t = malloc(strlen(title) + 1);
	if (!t) return MS_ENOMEM;
	strcpy(t, title);
	o->cols[o->ncols++] = (struct col){ t, width, flags };
	struct msb_col c[COLS_MAX];
	for (int32_t i = 0; i < o->ncols; i++) c[i] = (struct msb_col){ o->cols[i].title, o->cols[i].width, (o->cols[i].flags & MS_RIGHT) != 0 };
	return msb_columns(win_of(S, o)->b, o->id, c, o->ncols);
}
int ms_focus(ms_t *S, ms_h h)
{
	struct obj *o = get(S, h);
	if (!o) return MS_EHANDLE;
	if (o->kind == MS_WINDOW || o->kind == MS_LABEL || o->kind == MS_PROGRESS) return MS_EKIND;
	if (o->kind == MS_CANVAS) return msb_canvas_focus(win_of(S, o)->b, o->id);   /* О10.4: the keys to it */
	return msb_focus(win_of(S, o)->b, o->id);
}

/* ------------------------------------------------------------------------------------------- drawing (О10.4) */
static struct obj *canvas(ms_t *S, ms_h h, int *r)
{
	struct obj *o = get(S, h);
	*r = !o ? MS_EHANDLE : o->kind != MS_CANVAS ? MS_EKIND : 0;
	return *r ? NULL : o;
}
#define CANVAS_OR_ERR(c) int r_; struct obj *o = canvas(S, c, &r_); if (!o) return r_; msb_win *b = win_of(S, o)->b
int ms_cls(ms_t *S, ms_h c, uint32_t rgb) { CANVAS_OR_ERR(c); return msb_cls(b, o->id, rgb & 0xFFFFFF); }
int ms_pset(ms_t *S, ms_h c, int32_t x, int32_t y, uint32_t rgb) { CANVAS_OR_ERR(c); return msb_plot(b, o->id, x, y, rgb & 0xFFFFFF); }
int ms_line(ms_t *S, ms_h c, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t rgb)
{
	CANVAS_OR_ERR(c);
	return msb_line(b, o->id, x1, y1, x2, y2, rgb & 0xFFFFFF);
}
int ms_box(ms_t *S, ms_h c, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t rgb, int fill)
{
	CANVAS_OR_ERR(c);
	if (w < 0) { x += w + 1; w = -w; }      /* from any corner */
	if (h < 0) { y += h + 1; h = -h; }
	if (!w || !h) return 0;
	rgb &= 0xFFFFFF;
	if (fill || w < 3 || h < 3) return msb_fill(b, o->id, x, y, w, h, rgb);
	int e = msb_fill(b, o->id, x, y, w, 1, rgb);
	if (!e) e = msb_fill(b, o->id, x, y + h - 1, w, 1, rgb);
	if (!e) e = msb_fill(b, o->id, x, y + 1, 1, h - 2, rgb);
	if (!e) e = msb_fill(b, o->id, x + w - 1, y + 1, 1, h - 2, rgb);
	return e;
}
static int32_t isqrt(int32_t v)          /* the largest d with d * d <= v (v >= 0) */
{
	int32_t d = 0;
	for (int32_t bit = 1 << 15; bit; bit >>= 1) if ((d + bit) * (d + bit) <= v) d += bit;
	return d;
}
int ms_circle(ms_t *S, ms_h c, int32_t cx, int32_t cy, int32_t r, uint32_t rgb, int fill)
{
	CANVAS_OR_ERR(c);
	if (r < 0 || r > 4000) return MS_EARG;
	rgb &= 0xFFFFFF;
	if (fill) {                             /* spans: the points with dx*dx + dy*dy <= r*r + r (rounder than <= r*r) */
		for (int32_t dy = -r; dy <= r; dy++) {
			int32_t dx = isqrt(r * r + r - dy * dy);
			int e = msb_fill(b, o->id, cx - dx, cy + dy, 2 * dx + 1, 1, rgb);
			if (e) return e;
		}
		return 0;
	}
	for (int32_t x = r, y = 0, d = 1 - r; x >= y;) {   /* the midpoint rule: 8 points an octant step */
		const int32_t p[8][2] = { { x, y }, { y, x }, { -y, x }, { -x, y }, { -x, -y }, { -y, -x }, { y, -x }, { x, -y } };
		for (int k = 0; k < 8; k++) {
			if (k && p[k][0] == p[k - 1][0] && p[k][1] == p[k - 1][1]) continue;   /* the same point twice: once */
			int e = msb_plot(b, o->id, cx + p[k][0], cy + p[k][1], rgb);
			if (e) return e;
		}
		y++;
		if (d < 0) d += 2 * y + 1;
		else { x--; d += 2 * (y - x) + 1; }
	}
	return 0;
}
int ms_draw_text(ms_t *S, ms_h c, int32_t x, int32_t y, const char *s, uint32_t rgb, int32_t px)
{
	CANVAS_OR_ERR(c);
	if (!s || px < 0 || (px && (px < 10 || px > 24))) return MS_EARG;
	return msb_print(b, o->id, x, y, s, rgb & 0xFFFFFF, px ? px : 13);
}
int ms_image(ms_t *S, ms_h c, int32_t x, int32_t y, const char *path)
{
	CANVAS_OR_ERR(c);
	return path ? msb_image(b, o->id, x, y, path) : MS_EARG;
}
int ms_save_image(ms_t *S, ms_h c, const char *path)
{
	CANVAS_OR_ERR(c);
	return path ? msb_save(b, o->id, path) : MS_EARG;
}

/* ---------------------------------------------------------------------------------------------- sound (О10.4) */
int ms_beep(ms_t *S, int32_t hz, int32_t ms)
{
	if (hz < 20 || hz > 20000 || ms < 0 || ms > 60000) return MS_EARG;
	if (!ms) return 0;
	ms_sync(S);                              /* what was drawn before the tone: seen while it sounds */
	int r = msb_beep(S->M, hz, ms);
	return r == MS_ENOMEM ? r : r < 0 ? MS_EBREAK : 0;
}
int ms_play(ms_t *S, const char *path) { return path ? msb_play(S->M, path) : MS_EARG; }
void ms_play_stop(ms_t *S) { msb_play_stop(S->M); }

/* ------------------------------------------------------------------------------------------------- menus */
static int word_is(const char *p, size_t n, const char *w) { return strlen(w) == n && !strncmp(p, w, n); }
static int lower_eq(const char *p, size_t n, const char *w)
{
	if (strlen(w) != n) return 0;
	for (size_t i = 0; i < n; i++) {
		char c = p[i];
		if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
		if (c != w[i]) return 0;
	}
	return 1;
}
static int shortcut(const char *s, uint32_t *key, uint32_t *mods)    /* "Ctrl+Shift+O": HID key, MV_MOD_* */
{
	*key = *mods = 0;
	for (const char *p = s;;) {
		const char *e = strchr(p, '+');
		size_t n = e ? (size_t)(e - p) : strlen(p);
		if (e) {
			if (lower_eq(p, n, "ctrl")) *mods |= MSB_CTRL;
			else if (lower_eq(p, n, "shift")) *mods |= MSB_SHIFT;
			else if (lower_eq(p, n, "alt")) *mods |= MSB_ALT;
			else return MS_EARG;
			p = e + 1;
			continue;
		}
		char c = n == 1 ? p[0] : 0;
		if (c >= 'a' && c <= 'z') c = (char)(c - 32);
		if (c >= 'A' && c <= 'Z') *key = 4u + (uint32_t)(c - 'A');
		else if (c >= '1' && c <= '9') *key = 30u + (uint32_t)(c - '1');
		else if (c == '0') *key = 39;
		else if ((n == 2 || n == 3) && (p[0] == 'F' || p[0] == 'f') && p[1] >= '1' && p[1] <= '9') {
			int f = p[1] - '0';
			if (n == 3) { if (p[2] < '0' || p[2] > '9') return MS_EARG; f = f * 10 + (p[2] - '0'); }
			if (f > 12) return MS_EARG;
			*key = 57u + (uint32_t)f;
		} else return MS_EARG;
		return 0;
	}
}
int ms_menu(ms_t *S, ms_h win, const char *title, const char *const *items, int n)
{
	struct obj *o = get(S, win);
	if (!o) return MS_EHANDLE;
	if (o->kind != MS_WINDOW) return MS_EKIND;
	if (!title || !*title || n < 1) return MS_EARG;
	struct wslot *w = &S->W[o->id];
	if (w->nmenu + 1 + n > MENU_MAX) return MS_EFULL;
	if (!w->menu && !(w->menu = calloc(MENU_MAX, sizeof *w->menu))) return MS_ENOMEM;
	struct mitem m[MENU_MAX];
	int k = 0;
	m[k] = (struct mitem){ { 0 }, 0, 0, 0, 0 };
	strncpy(m[k].text, title, sizeof m[k].text - 1);
	k++;
	for (int i = 0; i < n; i++) {
		const char *t = items[i];
		if (!t || !*t) return MS_EARG;
		m[k] = (struct mitem){ { 0 }, 0, 0, 1, 0 };
		if (word_is(t, strlen(t), "-")) { m[k].sep = 1; k++; continue; }
		const char *bar = strchr(t, '|');
		size_t len = bar ? (size_t)(bar - t) : strlen(t);
		if (!len) return MS_EARG;
		if (bar && shortcut(bar + 1, &m[k].key, &m[k].mods)) return MS_EARG;
		if (len > sizeof m[k].text - 1) { len = sizeof m[k].text - 1; while (len && ((uint8_t)t[len] & 0xC0) == 0x80) len--; }
		memcpy(m[k].text, t, len);
		k++;
	}
	memcpy(w->menu + w->nmenu, m, (size_t)k * sizeof m[0]);
	w->nmenu += k;
	struct msb_menu b[MENU_MAX];
	for (int i = 0; i < w->nmenu; i++)
		b[i] = (struct msb_menu){ w->menu[i].text, (uint32_t)i + 1, w->menu[i].level, w->menu[i].sep, w->menu[i].key, w->menu[i].mods };
	return msb_menu(w->b, b, w->nmenu);
}

/* -------------------------------------------------------------------------------------------------- events */
static int win_by(ms_t *S, msb_win *b)           /* its slot, -1 */
{
	for (int k = 0; k < MS_WINDOWS; k++) if (S->W[k].b && S->W[k].b == b) return S->W[k].slot;
	return -1;
}
/* the pump's event as a script's: 1, 0 (nothing to the script) */
static int convert(ms_t *S, const struct msb_ev *b, struct ms_event *e)
{
	int s = win_by(S, b->win);
	if (s < 0) return 0;
	memset(e, 0, sizeof *e);
	e->source = handle(S, s);
	switch (b->type) {
	case MSB_CLOSE: e->kind = MS_CLOSED; break;
	case MSB_RESIZE:
		e->kind = MS_RESIZED; e->x = b->x; e->y = b->y;
		S->W[S->O[s].id].cw = b->x;     /* О11.3: win.w, win.h, a WIDE / TALL element's w, h */
		S->W[S->O[s].id].ch = b->y;
		break;
	case MSB_MENU: {
		struct wslot *w = &S->W[S->O[s].id];
		if (b->id < 1 || b->id > w->nmenu || !w->menu[b->id - 1].level || w->menu[b->id - 1].sep) return 0;
		e->kind = MS_MENU;
		e->value = b->id;
		memcpy(e->text, w->menu[b->id - 1].text, sizeof e->text);
		e->item = 0;
		for (int i = b->id - 1; i >= 0 && w->menu[i].level; i--) e->item++;   /* back to its title */
		break;
	}
	case MSB_MOUSE: case MSB_KEY: {         /* О10.4: a canvas's */
		int el;
		for (el = 1; el < MS_OBJS && !(S->O[el].used && S->O[el].win == s && el != s && S->O[el].id == b->id); el++) ;
		if (el == MS_OBJS || S->O[el].kind != MS_CANVAS) return 0;
		e->source = handle(S, el);
		e->value = b->value;
		if (b->type == MSB_KEY) {
			e->kind = MS_KEY;
			memcpy(e->text, b->key, sizeof b->key);
			e->text[sizeof b->key - 1] = 0;
		} else {
			if (b->what < 1 || b->what > 3) return 0;
			e->kind = b->what == 1 ? MS_PRESSED : b->what == 2 ? MS_DRAGGED : MS_RELEASED;
			e->x = b->x;
			e->y = b->y;
		}
		break;
	}
	case MSB_ACT: {
		static const int8_t kinds[8] = { 0, MS_PRESSED, MS_CHANGED, MS_EDITED, MS_ENTERED, 0, MS_SORTED, MS_CONTEXT };
		if (b->what < 1 || b->what > 7 || !kinds[b->what]) return 0;
		int el;
		for (el = 1; el < MS_OBJS && !(S->O[el].used && S->O[el].win == s && el != s && S->O[el].id == b->id); el++) ;
		if (el == MS_OBJS) return 0;
		e->kind = kinds[b->what];
		e->source = handle(S, el);
		e->value = b->value;
		e->x = b->x;
		e->y = b->y;
		break;
	}
	default: return 0;
	}
	S->cur = S->O[s].id;
	return 1;
}
static void push(ms_t *S, const struct ms_event *e)
{
	if (S->npend == PEND) { memmove(S->pend, S->pend + 1, sizeof S->pend[0] * (PEND - 1)); S->npend--; }
	S->pend[S->npend++] = *e;
}
int ms_wait(ms_t *S, int32_t ms, struct ms_event *e)
{
	while (S->npend) {
		*e = S->pend[0];
		memmove(S->pend, S->pend + 1, sizeof S->pend[0] * (size_t)--S->npend);
		if (get(S, e->source)) return 0;
	}
	if (current(S) < 0) return MS_ENOWIN;
	uint32_t t0 = msb_ms();
	for (;;) {
		flush(S);
		int32_t left = -1;
		if (ms >= 0) {
			uint32_t gone = msb_ms() - t0;
			if (gone >= (uint32_t)ms) { memset(e, 0, sizeof *e); e->kind = MS_TIMEOUT; return 0; }
			left = ms - (int32_t)gone;
		}
		struct msb_ev b;
		if (msb_wait(S->M, &b, left, NULL) < 0) return MS_EBREAK;
		if (convert(S, &b, e)) return 0;
	}
}
/* a dialog of the current window open (id): its answer (value), others' close and size kept for later */
static int modal(ms_t *S, struct wslot *w, int32_t id, int32_t *value)
{
	for (;;) {
		flush(S);
		struct msb_ev b;
		if (msb_wait(S->M, &b, -1, w->b) < 0) return MS_EBREAK;
		if (b.type == MSB_ACT && b.win == w->b && b.what == MSB_ANSWER && b.id == id) { *value = b.value; return 0; }
		struct ms_event e;
		if ((b.type == MSB_CLOSE || b.type == MSB_RESIZE) && convert(S, &b, &e)) push(S, &e);
	}
}
int ms_ask(ms_t *S, const char *title, const char *text, const char *const *buttons, int n)
{
	if (!title || !text || n < 1 || n > 3) return MS_EARG;
	for (int i = 0; i < n; i++) if (!buttons[i]) return MS_EARG;
	int k = current(S);
	if (k < 0) return MS_ENOWIN;
	flush(S);
	int32_t id = msb_alert(S->W[k].b, title, text, buttons, n), v;
	if (id < 0) return id;
	int r = modal(S, &S->W[k], id, &v);
	return r ? r : v + 1;
}
int ms_file(ms_t *S, int save, const char *path, const char *types, char *out, int32_t size)
{
	int k = current(S);
	if (k < 0) return MS_ENOWIN;
	flush(S);
	int32_t id = msb_file(S->W[k].b, save, path, types), v;
	if (id < 0) return id;
	int r = modal(S, &S->W[k], id, &v);
	if (r) return r;
	if (v != 0) { if (size > 0) out[0] = 0; return 0; }
	int32_t n = msb_file_path(S->W[k].b, out, size);
	if (n < 0) { if (size > 0) out[0] = 0; return 0; }
	return n < size ? 1 : MS_EARG;
}
int ms_error_box(ms_t *S, const char *title, const char *text, const char *button)
{
	int k = current(S);
	if (k < 0) return MS_ENOWIN;
	int32_t id = msb_alert(S->W[k].b, title, text, &button, 1), v;
	if (id < 0) return id;
	return modal(S, &S->W[k], id, &v);
}
void ms_sync(ms_t *S)
{
	flush(S);
	msb_sync(S->M);
}
int ms_windows(ms_t *S)
{
	int n = 0;
	for (int k = 0; k < MS_WINDOWS; k++) n += S->W[k].b != NULL;
	return n;
}
int ms_kind_of(ms_t *S, ms_h h)
{
	struct obj *o = get(S, h);
	return o ? o->kind : MS_EHANDLE;
}
void ms_free_all(ms_t *S)
{
	for (int k = 0; k < MS_WINDOWS; k++) if (S->W[k].b) win_close(S, S->W[k].slot);
	S->npend = 0;
	S->cur = -1;
	msb_play_stop(S->M);
	if (S->named) { msb_app_name(NULL); S->named = 0; }
}
uint32_t ms_ticks(ms_t *S) { (void)S; return msb_ms(); }
int ms_sleep(ms_t *S, int32_t ms)
{
	if (ms_windows(S)) ms_sync(S);
	return ms > 0 && msb_sleep(S->M, ms) < 0 ? MS_EBREAK : 0;
}
struct msb *ms_machine(ms_t *S) { return S->M; }
ms_t *ms_new(void)
{
	ms_t *S = calloc(1, sizeof *S);
	if (!S) return NULL;
	if (!(S->M = msb_new())) { free(S); return NULL; }
	S->cur = -1;
	return S;
}
void ms_delete(ms_t *S)
{
	if (!S) return;
	ms_free_all(S);
	for (int s = 1; S->O && s < MS_OBJS; s++) if (S->O[s].used) slot_free(S, s);
	free(S->O);
	msb_free(S->M);
	free(S);
}
const char *ms_error(int e)
{
	switch (e) {
	case MS_EHANDLE: return "no such window or element";
	case MS_EKIND: return "not for this kind of element";
	case MS_EFULL: return "too many windows or elements";
	case MS_ENOMEM: return "out of memory";
	case MS_ENOWIN: return "this program has no windows";
	case MS_EBREAK: return "interrupted";
	case MS_EBUSY: return "the window cannot be S->opened";
	case MS_EFILE: return "the file cannot be read or written";
	}
	return "a bad argument";
}
