/* Malvina OS: the ui library (OS-API 51): the elements of a window - labels, buttons, fields, check boxes,
 * radio buttons, lists, tabs, scroll bars, drop-down lists - and alerts. Looks: the approved sketches
 * o4-toolkit.png (finish B) and o4-ui.png; colours and marks from ui.h (docs/sketches/o4_ui.py --c).
 *
 * Built in, run in the caller's process: all the state is in mv_ui_t (the caller's memory, MV_MEM_PROCESS),
 * no static data. The program adds the elements once, passes its window's events to mv_ui_event and gets
 * actions back; an element is drawn again only when it changes. */
#include <stdint.h>
#include <string.h>
#include <stddef.h>
#include "exec.h"
#include "ui.h"
#include "wm.h"
#include "gfx.h"
#include "dos.h"
#include "../kernel/kernel.h"
#include "look.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-const-variable"
#include "dark.h"                       /* О27: the dark pairs */
#pragma GCC diagnostic pop
#include "os/docs.h"

#define EMAX 256                        /* elements in one set (О15: was 64 in place; Settings with Network had more) */
#define ECAP0 16                        /* the array's first size: it doubles as elements come (an alert: 16) */
#define AMAX 4                          /* alerts open at once */
#define FPATH_UI 256                    /* the file dialog's paths */
uint32_t __mv_wm_look(void);            /* О27: wm's: the look for this program: 1 dark, 2 small */
#define C(t) (u->dark ? t##_D : t)      /* a colour of look.h in the set's theme (dark.h) */
#define ROW(e) ((e)->sm ? 16 : 20)                          /* a list's row */
#define BH 26                           /* a button's, a drop-down's height */
#define FH 24                           /* a field's */
#define TH 27                           /* the tabs' */
#define SB 16                           /* a scroll bar's thickness, its arrow buttons square (o4-scroll.png B) */
#define REP_FIRST 400000                /* us: an arrow held: the first repeat, then each */
#define REP_NEXT 60000
#define DCLICK 400                      /* ms: a double click on a list row */

#define K_ENTER 0x28
#define K_ESC 0x29
#define K_BS 0x2A
#define K_TAB 0x2B
#define K_SPACE 0x2C
#define K_HOME 0x4A
#define K_PGUP 0x4B
#define K_DEL 0x4C
#define K_END 0x4D
#define K_PGDN 0x4E
#define K_RIGHT 0x4F
#define K_LEFT 0x50
#define K_DOWN 0x51
#define K_UP 0x52
#define K_F10 0x43
#define K_MENU 0x65
#define K_A 0x04

struct el {
	uint16_t kind, flags;
	uint8_t sm;                     /* О27: the small font: the rows of lists, tables, side lists lower (sketch o27-size.png) */
	int16_t x0, y0, w0, h0;         /* as added (the window's first size) */
	int32_t x, y, w, h;             /* now */
	uint8_t page, group;
	int16_t tabs;
	char *text, *hint;
	int32_t value, max, pg;
	char **rows;
	int32_t nrows;
	int32_t top;                    /* a list: the first row shown */
	int32_t cur, anchor, scroll;    /* a field: the cursor and the selection's other end (bytes), the text's shift */
	char *undo;                     /* a field: the text before the last change */
	int32_t ucur;
	uint8_t hover, pressed;
	uint32_t last_ms;               /* a list: the last click's time, row */
	int32_t last_row;
	int32_t *ricon;                 /* OS-API 61: the rows' icons (-1 none; NULL: none at all) */
	uint8_t *rflag;                 /* their MV_UI_ROW_* */
	mv_surface_t *icons;            /* a grid's icons (the program's): 16 a row, their side */
	int32_t isz;
	char **rsub;                    /* the side list's sub lines (NULL entries: none) */
	struct ucol { char *title; int32_t width; uint32_t flags; } *cols;   /* a table's columns */
	int32_t ncols;
	uint8_t *mk;                    /* OS-API 61 с: MV_UI_MULTI's selected rows, a bit each (anchor: the range's other end) */
	int32_t min;                    /* a number field's range: min..max */
};

struct alert {
	mv_win_t *win;
	mv_ui_t *u;                     /* its own set: the text and the buttons */
	int32_t id, n;                  /* MV_UI_ANSWER's id; buttons */
	int32_t check;                  /* its check box's id in u, 0: none (OS-API 61 н) */
};

struct mv_ui {
	mv_win_t *win;
	mv_surface_t *s;
	int32_t bw, bh, ww, wh;         /* the window's first size, its size now */
	struct el *e;                   /* cap of them, n used (О15: grown by mv_ui_add, was 64 in the set: ~9.6 KB each) */
	int32_t cap;
	int32_t n;
	int32_t focus, hover, press;    /* indices, -1 none */
	int32_t drop;                   /* a drop-down open by mv_menu_popup: its index, -1 none */
	int32_t thumb, thumb_d;         /* a scroll thumb dragged: index, the grip's offset */
	int32_t slide;                  /* a slider's knob dragged: index */
	int32_t sel_drag;               /* a field's text selected by the mouse */
	int32_t ar_hv, ar_hp, ar_pr, ar_pp;   /* a scroll bar's arrow under the pointer, pressed: element, part 1 / 2 */
	uint32_t ar_due;                /* the pressed arrow's next repeat (mv_time_us) */
	uint8_t active;                 /* the window has the keyboard */
	uint8_t dark, sm;               /* О27: the look it is drawn in (look_take) */
	mv_font_t *r13, *b13, *r12, *r11, *b11;
	mv_surface_t *marks;            /* A4: check, dot, ring, disc, down (16 each, one column), the alert's 28 */
	mv_surface_t *d;                /* drawn into now: an element's redraw goes to scr (no half-drawn element on a */
	int32_t ox, oy;                 /* hardware layer), then one copy; ox, oy: scr's place in the window */
	mv_surface_t *scr;
	int32_t scr_w, scr_h;
	uint8_t whole;                  /* mv_ui_draw: all drawn into d (the window's size), then one copy */
	struct alert al[AMAX];
	int32_t alerts;                 /* ids given */
	int32_t tip_key;                /* a cut text under the pointer: element << 20 | row << 4 | column, -1 none */
	char tip_s[128];                /* it (a copy), its length; the pointer on the screen */
	int32_t tip_len, tip_x, tip_y;
	uint32_t tip_due;               /* when its tooltip comes (mv_time_us) */
	mv_win_t *tip;                  /* the tooltip shown */
	struct fdlg *fd;                /* OS-API 70: the file dialog open, 0 none */
	char *fd_path, *fd_last;        /* its last answer's path (0: cancelled), the folder it was in */
};

static void set_errno(int32_t e) { K_PUB->cur->errno_ = -e; }
static void *zalloc(uint32_t n) { return mv_alloc(n, MV_MEM_CLEAR | MV_MEM_PROCESS); }
static char *sdup(const char *s, uint32_t cap)
{
	uint32_t n = s ? (uint32_t)strlen(s) : 0;
	if (cap && n > cap) { n = cap; while (n && ((uint8_t)s[n] & 0xC0) == 0x80) n--; }
	char *d = zalloc(n + 1);
	if (d && n) memcpy(d, s, n);
	return d;
}
static void sfree(char *s) { if (s) mv_free(s); }
/* n strings (at base + k * stride, a const char *) in one block: the pointers, then the texts (mv_ui_items,
 * mv_ui_rows: one allocation, not one a row; freed by mv_free); NULL kept if keep_null, else ""; cap as sdup's */
static char **pack(const void *base, uint32_t stride, uint32_t n, uint32_t cap, int keep_null)
{
	uint32_t total = n * (uint32_t)sizeof(char *);
	for (uint32_t k = 0; k < n; k++) {
		const char *s = *(const char *const *)((const char *)base + k * stride);
		uint32_t l = s ? (uint32_t)strlen(s) : 0;
		total += (cap && l > cap ? cap : l) + 1;
	}
	char **p = zalloc(total);
	if (!p) return 0;
	char *o = (char *)(p + n);
	for (uint32_t k = 0; k < n; k++) {
		const char *s = *(const char *const *)((const char *)base + k * stride);
		if (!s && keep_null) continue;
		uint32_t l = s ? (uint32_t)strlen(s) : 0;
		if (cap && l > cap) { l = cap; while (l && ((uint8_t)s[l] & 0xC0) == 0x80) l--; }
		if (l) memcpy(o, s, l);
		p[k] = o;
		o += l + 1;                     /* zalloc: the 0 is there */
	}
	return p;
}

/* ---------------------------------------------------------------- drawing */

#define M_CHECK 0
#define M_DOT 16
#define M_RING 32
#define M_DISC 48
#define M_DOWN 64
#define M_ALERT 80
#define M_AR 108                        /* the arrows up, down, left, right: 16 each */
#define M_SORT 172                      /* a table's sort marks up, down: 12 each */
#define M_TR 196                        /* OS-API 63: play, pause, stop, prev, next, speaker, muted: 16 each */
#define M_KNOB 308                      /* the slider's knob 14: its fill, its ring */
#define M_KRING 322
#define M_TR2 336                       /* OS-API 81: rew, ff: 16 each */

#define DS(u) ((u)->d ? (u)->d : (u)->s)
static void rect(mv_ui_t *u, int32_t x, int32_t y, int32_t w, int32_t h, mv_color_t c)
{
	if (w > 0 && h > 0) mv_fill(DS(u), &(mv_rect_t){ (int16_t)(x - u->ox), (int16_t)(y - u->oy), (int16_t)w, (int16_t)h }, c);
}
static void clip(mv_ui_t *u, const mv_rect_t *r)
{
	if (!r) { mv_clip(DS(u), 0); return; }
	mv_clip(DS(u), &(mv_rect_t){ (int16_t)(r->x - u->ox), (int16_t)(r->y - u->oy), r->w, r->h });
}
/* a 1-pixel outline, its corners cut (cut 0: whole) */
static void frame(mv_ui_t *u, int32_t x, int32_t y, int32_t w, int32_t h, mv_color_t c, int cut)
{
	rect(u, x + cut, y, w - 2 * cut, 1, c);
	rect(u, x + cut, y + h - 1, w - 2 * cut, 1, c);
	rect(u, x, y + 1, 1, h - 2, c);
	rect(u, x + w - 1, y + 1, 1, h - 2, c);
}
static void grad(mv_ui_t *u, int32_t x, int32_t y, int32_t w, int32_t h, mv_color_t top, mv_color_t bot)
{
	if (w > 0 && h > 0) mv_gradient(DS(u), &(mv_rect_t){ (int16_t)(x - u->ox), (int16_t)(y - u->oy), (int16_t)w, (int16_t)h }, top, bot);
}
static void mark(mv_ui_t *u, int32_t x, int32_t y, int m, int n, mv_color_t c)
{
	if (u->marks) mv_mask(DS(u), x - u->ox, y - u->oy, u->marks, &(mv_rect_t){ 0, (int16_t)m, (int16_t)n, (int16_t)n }, c);
}
static int32_t text(mv_ui_t *u, mv_font_t *f, int32_t x, int32_t y, const char *s, int32_t len, mv_color_t c)
{
	return f && s ? mv_text(DS(u), f, x - u->ox, y - u->oy, s, len, c) : 0;
}
static int32_t twidth(mv_font_t *f, const char *s, int32_t len) { return f && s ? mv_text_width(f, s, len) : 0; }
/* a field's text as shown: the width of its first len bytes (-1: all); MV_UI_SECRET (OS-API 78): a • per character */
static int32_t chars_of(const char *s, int32_t len)
{
	int32_t n = 0;
	for (int32_t i = 0; s[i] && (len < 0 || i < len); i++) n += ((uint8_t)s[i] & 0xC0) != 0x80;
	return n;
}
#define SECRET_DOT "\xE2\x80\xA2"          /* • */
#define FW(u, e, len) ((e)->flags & MV_UI_SECRET ? chars_of((e)->text, len) * twidth((u)->r13, SECRET_DOT, -1) : twidth((u)->r13, (e)->text, len))
/* s (len bytes) cut to whole characters so that it and "…" after it fit maxw: its width; *ew the "…"'s (0: whole) */
static int32_t fit(mv_font_t *f, const char *s, int32_t *len, int32_t maxw, int32_t *ew)
{
	int32_t tw = twidth(f, s, *len);
	*ew = 0;
	if (tw > maxw) {
		*ew = twidth(f, "…", -1);
		while (*len > 0 && tw + *ew > maxw) {
			do (*len)--; while (*len > 0 && ((uint8_t)s[*len] & 0xC0) == 0x80);
			tw = twidth(f, s, *len);
		}
	}
	return tw;
}
/* a text in maxw: from x (align 0), ending at x (1), centred on x (2); cut with "…" */
static void cell(mv_ui_t *u, mv_font_t *f, int32_t x, int32_t y, const char *s, int32_t len, int32_t maxw, int align, mv_color_t c)
{
	int32_t ew, tw = fit(f, s, &len, maxw, &ew);
	if (align == 1) x -= tw + ew;
	if (align == 2) x -= (tw + ew) / 2;
	text(u, f, x, y, s, len, c);
	if (ew) text(u, f, x + tw, y, "…", -1, c);
}
/* О34: MV_UI_ROW_TAG's mark ("SD2"): framed, its top left at x, y; on a lit row white */
#define TAG_H(u) ((u)->sm ? 12 : 14)
static int32_t tag_w(mv_ui_t *u, const char *s) { return twidth(u->b11, s, -1) + 8; }
static void tag_draw(mv_ui_t *u, int32_t x, int32_t y, const char *s, int lit)
{
	int32_t w = tag_w(u, s), h = TAG_H(u);
	if (!lit) rect(u, x + 1, y + 1, w - 2, h - 2, C(UI_FIELD));
	frame(u, x, y, w, h, lit ? C(UI_WHITE) : C(UI_ACC), 1);
	text(u, u->b11, x + 4, y + (u->sm ? 9 : 11), s, -1, lit ? C(UI_WHITE) : C(UI_ACC));
}
static void cut_text(mv_ui_t *u, mv_font_t *f, int32_t cx, int32_t y, const char *s, int32_t maxw, mv_color_t c)
{
	cell(u, f, cx, y, s, (int32_t)strlen(s), maxw, 2, c);
}
static void halo(mv_ui_t *u, int32_t x, int32_t y, int32_t w, int32_t h) { frame(u, x - 2, y - 2, w + 4, h + 4, C(UI_HALO), 1); }
static uint16_t c565(mv_color_t c) { return (uint16_t)((c >> 19 & 0x1F) << 11 | (c >> 10 & 0x3F) << 5 | (c >> 3 & 0x1F)); }
/* the cursor row (OS-API 61 с): a dot every 2 px on bg; each side one put of a dot / bg pattern (not a fill a dot: slow) */
static void dots(mv_ui_t *u, int32_t x, int32_t y, int32_t w, int32_t h, mv_color_t c, mv_color_t bg)
{
	uint16_t p[128], d = c565(c), g = c565(bg);
	for (int i = 0; i < 128; i++) p[i] = i & 1 ? g : d;
	for (int32_t i = 0; i < w; i += 128) {
		uint32_t n = (uint32_t)(w - i < 128 ? w - i : 128);
		mv_put(DS(u), x + i - u->ox, y - u->oy, p, n, 1, 256, MV_FMT_RGB565);
		mv_put(DS(u), x + i - u->ox, y + h - 1 - u->oy, p, n, 1, 256, MV_FMT_RGB565);
	}
	if (h > 2 && h - 2 <= 127) {             /* the sides: rows 1 .. h - 2, a dot on the even ones */
		mv_put(DS(u), x - u->ox, y + 1 - u->oy, p + 1, 1, (uint32_t)(h - 2), 2, MV_FMT_RGB565);
		mv_put(DS(u), x + w - 1 - u->ox, y + 1 - u->oy, p + 1, 1, (uint32_t)(h - 2), 2, MV_FMT_RGB565);
	}
}

static int shown(mv_ui_t *u, const struct el *e)
{
	if (e->flags & MV_UI_HIDDEN) return 0;
	if (!e->page) return 1;
	if (e->tabs < 1 || e->tabs > u->n) return 0;
	const struct el *t = &u->e[e->tabs - 1];
	return shown(u, t) && t->value == e->page - 1;
}
static int focusable(mv_ui_t *u, const struct el *e)
{
	return e->kind != MV_UI_LABEL && e->kind != MV_UI_SCROLL && e->kind != MV_UI_SIDE && e->kind != MV_UI_PROGRESS && e->kind != MV_UI_OWN && !(e->flags & MV_UI_OFF) && shown(u, e);
}
/* the part of the window an element covers (with the focus halo) */
static mv_rect_t area(mv_ui_t *u, const struct el *e)
{
	int32_t w = e->w;
	if (e->kind == MV_UI_CHECK || e->kind == MV_UI_RADIO) w = 24 + twidth(u->r13, e->text, -1);
	if (e->kind == MV_UI_LABEL && !e->w0) w = twidth(u->r13, e->text, -1);
	return (mv_rect_t){ (int16_t)(e->x - 2), (int16_t)(e->y - 2), (int16_t)(w + 4), (int16_t)(e->h + 4) };
}

/* a field: the cursor kept in sight */
static void field_scroll(mv_ui_t *u, struct el *e)
{
	int32_t room = e->w - 12, cx = FW(u, e, e->cur);
	if (cx - e->scroll > room) e->scroll = cx - room;
	if (cx < e->scroll) e->scroll = cx;
	int32_t tw = FW(u, e, -1);
	if (e->scroll > 0 && tw - e->scroll < room) e->scroll = tw > room ? tw - room : 0;
	if (e->scroll < 0) e->scroll = 0;
}
#define TEXTUAL(e) ((e)->kind == MV_UI_FIELD || (e)->kind == MV_UI_NUMBER)
#define NB_W 16                         /* a number field's ▲▼ column */
/* a number field (OS-API 61, О6.3): its text from its value, with zeros to max's digits ("07" of 0..59, "2026") */
static void num_text(struct el *e)
{
	int32_t v = e->value, a = v < 0 ? -v : v, m = e->max < 0 ? -e->max : e->max, d = 1, n = 0;
	while (m >= 10) { m /= 10; d++; }
	char b[16];
	do { b[n++] = (char)('0' + a % 10); a /= 10; } while (a || n < d);
	if (v < 0) b[n++] = '-';
	for (int32_t k = 0; k < n; k++) e->text[k] = b[n - 1 - k];
	e->text[n] = 0;
	e->cur = e->anchor = n;
	e->scroll = 0;
}
static int32_t num_clamp(const struct el *e, int32_t v) { return v < e->min ? e->min : v > e->max ? e->max : v; }
static int32_t num_digits(const struct el *e) { int32_t m = e->max > -e->min ? e->max : -e->min, d = 1; while (m >= 10) { m /= 10; d++; } return d; }
/* its text as typed: the value when it is a number in min..max (1), else as before (0) */
static int num_parse(struct el *e)
{
	const char *p = e->text;
	int neg = *p == '-';
	if (neg) p++;
	if (!*p) return 0;
	int32_t v = 0;
	for (; *p; p++) v = v * 10 + (*p - '0');
	if (neg) v = -v;
	if (v < e->min || v > e->max || v == e->value) return 0;
	e->value = v;
	return 1;
}

/* a scroll bar (an element's, a list's own): its place, value, range, page, the arrows' step */
struct bar { int32_t x, y, w, h, vert, value, max, pg, step; };
#define THEAD(e) ((e)->sm ? 19 : 23)    /* a table's header (22 and its line; О27: 18) */
#define LISTLIKE(e) ((e)->kind == MV_UI_LIST || (e)->kind == MV_UI_TABLE)
static int32_t row0(const struct el *e) { return e->y + (e->kind == MV_UI_TABLE ? THEAD(e) : 1); }   /* the first row's top */
static int32_t list_rows(const struct el *e) { return (e->y + e->h - 1 - row0(e)) / ROW(e); }
static int list_bar(const struct el *e) { return e->nrows > list_rows(e); }
/* OS-API 61 с: several rows selected (MV_UI_MULTI: a bit a row in mk; value the cursor); else the value's row */
#define MULTI(e) (((e)->flags & MV_UI_MULTI) && (e)->mk)
static int marked(const struct el *e, int32_t r) { return MULTI(e) ? r >= 0 && r < e->nrows && (e->mk[r >> 3] >> (r & 7) & 1) : r >= 0 && r == e->value; }
static void mk_put(struct el *e, int32_t r, int on) { if (on) e->mk[r >> 3] |= (uint8_t)(1 << (r & 7)); else e->mk[r >> 3] &= (uint8_t)~(1 << (r & 7)); }
static void mk_range(struct el *e, int32_t a, int32_t b)   /* only a..b (a < 0: none) */
{
	memset(e->mk, 0, (uint32_t)(e->nrows + 7) / 8);
	if (a < 0 || b < 0) return;
	for (int32_t r = a < b ? a : b, z = a < b ? b : a; r <= z && r < e->nrows; r++) mk_put(e, r, 1);
}
static int32_t mk_count(const struct el *e)
{
	int32_t n = 0;
	if (!MULTI(e)) return e->value >= 0;
	for (int32_t k = 0; k < (e->nrows + 7) / 8; k++) for (uint8_t b = e->mk[k]; b; b &= (uint8_t)(b - 1)) n++;
	return n;
}
static int cursor_dots(const struct el *e, int32_t r)  /* the cursor's dotted frame: several selected, or it off the set */
{
	return MULTI(e) && r == e->value && !(mk_count(e) == 1 && marked(e, r));
}
/* OS-API 61: a grid (sketches o6-launch.png B: 48, o6-files.png: 32): the cells' columns in the middle of the
 * width (left of the scroll bar), from 6 below the top (a plain one: 16), the selection a rectangle 4 narrower
 * than the cell, the icon in the middle, the name under it (cut with "…") */
struct gg { int32_t cw, ch, sel, iy, ty, tw, cols, vis, nr, bar, ox, oy; };
static void grid_geo(const struct el *e, struct gg *g)
{
	int big = !e->isz || e->isz >= 48, p = (e->flags & MV_UI_PLAIN) != 0;
	g->cw = big ? 106 : 88; g->ch = big ? 96 : 76; g->sel = big ? 88 : 72;
	g->iy = big ? 10 : 6; g->ty = big ? 76 : 56; g->tw = big ? 98 : 80;
	g->oy = e->y + (p ? 16 : 6);
	g->vis = (e->y + e->h - (p ? 0 : 1) - g->oy - g->sel) / g->ch + 1;
	if (g->vis < 1) g->vis = 1;
	int32_t room = 0;
	for (g->bar = 0; g->bar < 2; g->bar++) {   /* without a scroll bar if all fit, else with one */
		room = e->w - (p ? 0 : 2) - (g->bar ? SB : 0);
		g->cols = room / g->cw;
		if (g->cols < 1) g->cols = 1;
		g->nr = (e->nrows + g->cols - 1) / g->cols;
		if (g->nr <= g->vis) break;
	}
	g->bar = g->nr > g->vis;
	g->ox = e->x + (p ? 0 : 1) + (room - g->cols * g->cw) / 2;
}
static void grid_show(struct el *e)
{
	struct gg g;
	grid_geo(e, &g);
	int32_t r = e->value >= 0 ? e->value / g.cols : -1, last = g.nr - g.vis;
	if (r >= 0 && r < e->top) e->top = r;
	if (r >= e->top + g.vis) e->top = r - g.vis + 1;
	if (e->top > last) e->top = last;
	if (e->top < 0) e->top = 0;
}
/* a table's columns: their left edges from the rows' left (x[0] = 0), x[n] = width; 0-wide ones share what is left */
static int32_t columns(const struct el *e, int32_t width, int32_t *x)
{
	int32_t n = e->ncols ? e->ncols : 1, fixed = 0, zeros = 0;
	for (int32_t k = 0; k < e->ncols; k++) { fixed += e->cols[k].width; zeros += !e->cols[k].width; }
	int32_t rest = width - fixed, seen = 0;
	x[0] = 0;
	for (int32_t k = 0; k < n; k++) {
		int32_t w = !e->ncols ? width : e->cols[k].width;
		if (e->ncols && !w) { seen++; w = rest > 0 ? (seen == zeros ? rest - rest / zeros * (zeros - 1) : rest / zeros) : 0; }
		x[k + 1] = x[k] + w;
	}
	return n;
}
static int32_t side_rh(const struct el *e, int32_t k)   /* a side list's row: a heading 24, with a sub line 40, else 24 (icons 24: 36) */
{
	if (e->rflag && (e->rflag[k] & MV_UI_ROW_HEAD)) return e->sm ? 19 : 24;
	if (e->rsub && e->rsub[k]) return e->sm ? 32 : 40;
	return e->isz > 16 ? (e->sm ? 30 : 36) : e->sm ? 19 : 24;
}
static int get_bar(const struct el *e, struct bar *b)
{
	struct gg g;
	if (e->kind == MV_UI_GRID) {
		grid_geo(e, &g);
		if (!g.bar) return 0;
		int p = (e->flags & MV_UI_PLAIN) != 0;
		*b = (struct bar){ e->x + e->w - SB - (p ? 0 : 1), e->y + (p ? 0 : 1), SB, e->h - (p ? 0 : 2), 1, e->top, g.nr - g.vis, g.vis, 1 };
	} else if (LISTLIKE(e) && list_bar(e))
		*b = (struct bar){ e->x + e->w - 1 - SB, row0(e), SB, e->y + e->h - 1 - row0(e), 1, e->top, e->nrows - list_rows(e), list_rows(e), 1 };
	else if (e->kind == MV_UI_SCROLL)
		*b = (struct bar){ e->x, e->y, e->w, e->h, e->w <= e->h, e->value, e->max, e->pg, e->pg >= 16 ? e->pg / 8 : 1 };
	else return 0;
	return 1;
}
/* the thumb between the arrows: its offset from the track's start (after the first arrow, + 2) and length */
static void bar_thumb(const struct bar *b, int32_t *pos, int32_t *size)
{
	int32_t room = (b->vert ? b->h : b->w) - 2 * SB - 4, sz = b->max + b->pg > 0 ? room * b->pg / (b->max + b->pg) : room;
	if (room < 16) { *pos = *size = 0; return; }   /* too short: the arrows only, no thumb */
	if (sz < 16) sz = 16;
	if (sz > room) sz = room;
	*size = sz;
	*pos = b->max > 0 ? (room - sz) * b->value / b->max : 0;
}
/* which part of the bar is at p (along it): 1 the first arrow, 2 the second, 3 the thumb, 4 before it, 5 after */
static int bar_part(const struct bar *b, int32_t px, int32_t py)
{
	int32_t p = b->vert ? py - b->y : px - b->x, len = b->vert ? b->h : b->w, pos, sz;
	if (p < SB) return 1;
	if (p >= len - SB) return 2;
	bar_thumb(b, &pos, &sz);
	p -= SB + 2;
	return p < pos ? 4 : p < pos + sz ? 3 : 5;
}
static void bar_draw(mv_ui_t *u, int idx, const struct bar *b)
{
	int32_t pos, sz;
	rect(u, b->x, b->y, b->w, b->h, C(UI_TRACK));
	for (int part = 1; part <= 2; part++) {
		int32_t ax = b->x + (!b->vert && part == 2 ? b->w - SB : 0), ay = b->y + (b->vert && part == 2 ? b->h - SB : 0);
		int pr = u->ar_pr == idx && u->ar_pp == part, hv = u->ar_hv == idx && u->ar_hp == part;
		if (pr || hv) {                 /* flat (B): a box only under the pointer or pressed */
			grad(u, ax + 1, ay + 1, SB - 2, SB - 2, pr ? C(UI_PR_TOP) : C(UI_HV_TOP), pr ? C(UI_PR_BOT) : C(UI_HV_BOT));
			frame(u, ax, ay, SB, SB, pr ? C(UI_PR_LINE) : C(UI_ACC_L), 1);
		}
		mark(u, ax, ay, M_AR + 16 * ((b->vert ? 0 : 2) + part - 1), 16, C(UI_ARROW));
	}
	if (b->vert) rect(u, b->x, b->y, 1, b->h, C(UI_TRACK_EDGE));
	else rect(u, b->x, b->y, b->w, 1, C(UI_TRACK_EDGE));
	bar_thumb(b, &pos, &sz);
	if (!sz) return;
	if (b->vert) grad(u, b->x + 4, b->y + SB + 2 + pos, 9, sz, C(UI_THUMB_TOP), C(UI_THUMB_BOT));
	else grad(u, b->x + SB + 2 + pos, b->y + 4, sz, 9, C(UI_THUMB_TOP), C(UI_THUMB_BOT));
}

static void button_box(mv_ui_t *u, const struct el *e, int state, int dflt, int32_t *tc)
{
	mv_color_t top = C(UI_BT_TOP), bot = C(UI_BT_BOT), line = C(UI_LINE);
	*tc = C(UI_TEXT);
	if (state == 3) { top = C(UI_OFF_BG); bot = C(UI_OFF_BOT); line = C(UI_OFF_LINE); *tc = C(UI_OFF); }
	else if (state == 2) { top = C(UI_PR_TOP); bot = C(UI_PR_BOT); line = C(UI_PR_LINE); }
	else if (state == 1) { top = C(UI_HV_TOP); bot = C(UI_HV_BOT); line = C(UI_ACC_L); }
	if (dflt && state != 3) {
		top = C(UI_ACC_L); bot = C(UI_ACC); line = C(UI_DF_LINE); *tc = C(UI_WHITE);
		if (state == 1) { top = C(UI_DF_HV_TOP); bot = C(UI_DF_HV_BOT); }
		if (state == 2) { top = C(UI_DF_PR_TOP); bot = C(UI_DF_PR_BOT); }
	}
	grad(u, e->x + 1, e->y + 1, e->w - 2, e->h - 2, top, bot);
	frame(u, e->x, e->y, e->w, e->h, line, 1);
}

/* OS-API 63: a slider's geometry: the groove from a to b along it (9 in from the ends: the knob 14 and its halo inside),
 * the knob's centre k on it (vertical: min at the bottom), the line across through cx / cy */
#define SLD_IN 9
struct sld { int vert; int32_t a, b, k, cx, cy; };
static void sld_get(const struct el *e, struct sld *g)
{
	g->vert = e->w <= e->h;
	g->cx = e->x + e->w / 2; g->cy = e->y + e->h / 2;
	g->a = (g->vert ? e->y : e->x) + SLD_IN;
	g->b = (g->vert ? e->y + e->h : e->x + e->w) - SLD_IN;
	int32_t span = e->max - e->min, len = g->b - g->a;
	int32_t d = span > 0 ? (int32_t)((int64_t)(e->value - e->min) * len / span) : 0;
	g->k = g->vert ? g->b - d : g->a + d;
}
static int32_t sld_value(const struct el *e, int32_t x, int32_t y)   /* the value at a point (rounded), clamped */
{
	struct sld g;
	sld_get(e, &g);
	int32_t len = g.b - g.a, p = g.vert ? g.b - y : x - g.a, span = e->max - e->min;
	if (len <= 0) return e->min;
	if (p < 0) p = 0;
	if (p > len) p = len;
	return e->min + (int32_t)(((int64_t)p * span + len / 2) / len);
}

static void draw_el(mv_ui_t *u, struct el *e, int update)
{
	const int dy = u->sm;           /* О27: the small font's baseline a pixel higher in what keeps its size */
	if (!u->s || !shown(u, e) || e->kind == MV_UI_OWN) return;   /* another tab's: its place is the shown one's; OS-API 82: the program's */
	mv_rect_t a = area(u, e);
	int idx = (int)(e - u->e), foc = u->active && u->focus == idx, off = (e->flags & MV_UI_OFF) != 0;
	if (update && a.w > 0 && a.h > 0 && (a.w > u->scr_w || a.h > u->scr_h)) {   /* the scratch grows to the largest */
		int32_t w = a.w > u->scr_w ? a.w : u->scr_w, h = a.h > u->scr_h ? a.h : u->scr_h;
		if (u->scr) mv_surface_free(u->scr);
		u->scr = mv_surface_new((uint32_t)w, (uint32_t)h, MV_FMT_RGB565, 0);
		u->scr_w = u->scr ? w : 0; u->scr_h = u->scr ? h : 0;
	}
	if (update && u->scr && a.w > 0 && a.h > 0) { u->d = u->scr; u->ox = a.x; u->oy = a.y; }
	clip(u, &a);
	rect(u, a.x, a.y, a.w, a.h, C(UI_PAGE));
	switch (e->kind) {
	case MV_UI_LABEL:
		text(u, u->r13, e->x, e->y + 13 - dy, e->text, -1, off ? C(UI_OFF) : C(UI_TEXT));
		break;
	case MV_UI_BUTTON: {
		int32_t tc;
		int st = off ? 3 : e->pressed && e->hover ? 2 : e->hover ? 1 : 0, d = (e->flags & MV_UI_DEFAULT) != 0;
		button_box(u, e, st, d, &tc);
		mv_font_t *f = d ? u->b13 : u->r13;
		int32_t sh = st == 2, mk = e->value >= MV_UI_MARK_UP && e->value <= MV_UI_MARK_FF, tw = twidth(f, e->text, -1);
		int32_t lx = e->x + (e->w - tw - (mk ? 16 + (tw ? 4 : 0) : 0)) / 2 + sh;   /* the mark and the text centred together */
		if (mk) {                       /* the arrows grey; the signs (OS-API 63) as the text: white on the default */
			int tr = e->value >= MV_UI_MARK_PLAY;
			mark(u, lx, e->y + (e->h - 16) / 2 + sh, tr ? (e->value >= MV_UI_MARK_REW ? M_TR2 + 16 * (int)(e->value - MV_UI_MARK_REW) : M_TR + 16 * (int)(e->value - MV_UI_MARK_PLAY)) : M_AR + 16 * (int)(e->value - 1), 16,
			     off ? C(UI_OFF) : tr ? (mv_color_t)tc : C(UI_ARROW));
			lx += 16 + (tw ? 4 : 0);
		}
		text(u, f, lx, e->y + 18 - dy + sh, e->text, -1, tc);
		if (foc) halo(u, e->x, e->y, e->w, e->h);
		break;
	}
	case MV_UI_FIELD: {
		rect(u, e->x, e->y, e->w, e->h, off ? C(UI_OFF_BG) : C(UI_FIELD));
		frame(u, e->x, e->y, e->w, e->h, foc ? C(UI_ACC) : off ? C(UI_OFF_LINE) : C(UI_LINE), 0);
		if (foc) frame(u, e->x - 1, e->y - 1, e->w + 2, e->h + 2, C(UI_HALO), 1);
		mv_rect_t in = { (int16_t)(e->x + 1), (int16_t)(e->y + 1), (int16_t)(e->w - 2), (int16_t)(e->h - 2) };
		clip(u, &in);
		int32_t tx = e->x + 6 - e->scroll;
		if (!e->text[0] && e->hint && !foc) text(u, u->r13, tx, e->y + 17 - dy, e->hint, -1, C(UI_OFF));
		int32_t a0 = e->cur < e->anchor ? e->cur : e->anchor, a1 = e->cur < e->anchor ? e->anchor : e->cur;
		if (foc && a1 > a0) {
			int32_t x0 = tx + FW(u, e, a0), x1 = tx + FW(u, e, a1);
			rect(u, x0, e->y + 4, x1 - x0, 16, C(UI_SEL));
		}
		if (e->flags & MV_UI_SECRET) {          /* OS-API 78: a • per character */
			int32_t dw = twidth(u->r13, SECRET_DOT, -1), n = chars_of(e->text, -1);
			for (int32_t k = 0; k < n; k++) text(u, u->r13, tx + k * dw, e->y + 17 - dy, SECRET_DOT, -1, off ? C(UI_OFF) : C(UI_TEXT));
		} else text(u, u->r13, tx, e->y + 17 - dy, e->text, -1, off ? C(UI_OFF) : C(UI_TEXT));
		if (foc && a1 == a0) rect(u, tx + FW(u, e, e->cur) + 1, e->y + 5, 1, 15, C(UI_TEXT));
		break;
	}
	case MV_UI_NUMBER: {                    /* OS-API 61, О6.3: a field and ▲▼ on its right (the sketch o6-settings-pages.png) */
		rect(u, e->x, e->y, e->w, e->h, off ? C(UI_OFF_BG) : C(UI_FIELD));
		frame(u, e->x, e->y, e->w, e->h, foc ? C(UI_ACC) : off ? C(UI_OFF_LINE) : C(UI_LINE), 0);
		if (foc) frame(u, e->x - 1, e->y - 1, e->w + 2, e->h + 2, C(UI_HALO), 1);
		int32_t bx = e->x + e->w - NB_W, hh = (e->h - 2) / 2;
		rect(u, bx, e->y + 1, NB_W - 1, e->h - 2, C(UI_TRACK));
		rect(u, bx, e->y + 1, 1, e->h - 2, C(UI_TRACK_EDGE));
		int idx = (int)(e - u->e);
		for (int p = 1; p <= 2; p++) {
			int32_t py = p == 1 ? e->y + 1 : e->y + 1 + hh;
			if (u->ar_pr == idx && u->ar_pp == p) rect(u, bx + 1, py, NB_W - 2, hh, C(UI_PR_TOP));
			mv_rect_t half = { (int16_t)(bx + 1), (int16_t)py, (int16_t)(NB_W - 2), (int16_t)hh };
			clip(u, &half);
			mark(u, bx, py + hh / 2 - 8, M_AR + 16 * (p - 1), 16, off ? C(UI_OFF) : C(UI_ARROW));
			clip(u, &a);
		}
		mv_rect_t in = { (int16_t)(e->x + 1), (int16_t)(e->y + 1), (int16_t)(e->w - 2 - NB_W), (int16_t)(e->h - 2) };
		clip(u, &in);
		int32_t tx = e->x + 6;
		int32_t a0 = e->cur < e->anchor ? e->cur : e->anchor, a1 = e->cur < e->anchor ? e->anchor : e->cur;
		if (foc && a1 > a0) {
			int32_t x0 = tx + twidth(u->r13, e->text, a0), x1 = tx + twidth(u->r13, e->text, a1);
			rect(u, x0, e->y + 4, x1 - x0, 16, C(UI_SEL));
		}
		text(u, u->r13, tx, e->y + 17 - dy, e->text, -1, off ? C(UI_OFF) : C(UI_TEXT));
		if (foc && a1 == a0) rect(u, tx + twidth(u->r13, e->text, e->cur) + 1, e->y + 5, 1, 15, C(UI_TEXT));
		break;
	}
	case MV_UI_CHECK:
		rect(u, e->x, e->y, 16, 16, off ? C(UI_OFF_BG) : C(UI_FIELD));
		frame(u, e->x, e->y, 16, 16, off ? C(UI_OFF_LINE) : C(UI_LINE), 0);
		if (e->value) {
			rect(u, e->x, e->y, 16, 16, off ? C(UI_CHECK_OFF) : C(UI_ACC));
			mark(u, e->x, e->y, M_CHECK, 16, C(UI_WHITE));
		}
		text(u, u->r13, e->x + 24, e->y + 13 - dy, e->text, -1, off ? C(UI_OFF) : C(UI_TEXT));
		if (foc) halo(u, e->x, e->y, 16, 16);
		break;
	case MV_UI_RADIO:
		mark(u, e->x, e->y, M_DISC, 16, C(UI_FIELD));
		mark(u, e->x, e->y, M_RING, 16, e->value && !off ? C(UI_MARK) : off ? C(UI_OFF_LINE) : C(UI_LINE));
		if (e->value) mark(u, e->x, e->y, M_DOT, 16, off ? C(UI_CHECK_OFF) : C(UI_MARK));
		text(u, u->r13, e->x + 24, e->y + 13 - dy, e->text, -1, off ? C(UI_OFF) : C(UI_TEXT));
		if (foc) halo(u, e->x, e->y, 16, 16);
		break;
	case MV_UI_LIST: {
		int bar = list_bar(e);
		int32_t rw = e->w - 2 - (bar ? SB + 1 : 0);
		rect(u, e->x, e->y, e->w, e->h, C(UI_FIELD));
		frame(u, e->x, e->y, e->w, e->h, C(UI_LINE), 0);
		mv_rect_t in = { (int16_t)(e->x + 1), (int16_t)(e->y + 1), (int16_t)rw, (int16_t)(e->h - 2) };
		clip(u, &in);
		int ic = e->ricon && e->icons;          /* OS-API 78: the rows' icons, as a table's */
		for (int32_t k = 0; k < list_rows(e) && e->top + k < e->nrows; k++) {
			int32_t r = e->top + k, yy = e->y + 1 + ROW(e) * k;
			int lit = marked(e, r);
			if (lit) rect(u, e->x + 1, yy, rw, ROW(e), foc ? C(UI_ACC) : C(UI_LIST_GREY));
			if (foc && cursor_dots(e, r)) dots(u, e->x + 2, yy + 1, rw - 2, ROW(e) - 2, lit ? C(UI_WHITE) : C(UI_ACC), lit ? C(UI_ACC) : C(UI_FIELD));
			if (ic && e->ricon[r] >= 0)
				mv_blend(DS(u), e->x + 6 - u->ox, yy + (ROW(e) - e->isz) / 2 - u->oy, e->icons,
				         &(mv_rect_t){ (int16_t)(e->isz * (e->ricon[r] % 16)), (int16_t)(e->isz * (e->ricon[r] / 16)), (int16_t)e->isz, (int16_t)e->isz });
			text(u, u->r13, e->x + (ic ? 12 + e->isz : 8), yy + (u->sm ? 12 : 15), e->rows[r], -1, lit && foc ? C(UI_WHITE) : off ? C(UI_OFF) : C(UI_TEXT));
		}
		clip(u, &a);
		struct bar b;
		if (get_bar(e, &b)) bar_draw(u, idx, &b);
		break;
	}
	case MV_UI_TABLE: {
		int bar = list_bar(e);
		int32_t rw = e->w - 2 - (bar ? SB : 0), cx[9], n = columns(e, rw, cx), x0 = e->x + 1, r0 = row0(e);
		rect(u, e->x, e->y, e->w, e->h, C(UI_FIELD));
		grad(u, x0, e->y + 1, e->w - 2, THEAD(e) - 2, C(UI_HEAD_TOP), C(UI_BT_BOT));
		rect(u, x0, e->y + THEAD(e) - 1, e->w - 2, 1, C(UI_LINE));
		mv_rect_t hd = { (int16_t)x0, (int16_t)(e->y + 1), (int16_t)(e->w - 2), (int16_t)(THEAD(e) - 2) };
		clip(u, &hd);
		for (int32_t k = 0; k < e->ncols; k++) {
			const struct ucol *c = &e->cols[k];
			int srt = (c->flags & (MV_UI_COL_UP | MV_UI_COL_DOWN)) != 0;
			mv_font_t *f = srt ? u->b13 : u->r13;
			if (k) rect(u, x0 + cx[k], e->y + 4, 1, THEAD(e) - 7, C(UI_OFF_LINE));
			int32_t tw = twidth(f, c->title, -1);
			text(u, f, x0 + cx[k] + 8, e->y + (u->sm ? 13 : 16), c->title, -1, off ? C(UI_OFF) : C(UI_HEAD_TEXT));
			if (srt) mark(u, x0 + cx[k] + 14 + tw, e->y + (u->sm ? 4 : 6), M_SORT + ((c->flags & MV_UI_COL_DOWN) ? 12 : 0), 12, off ? C(UI_OFF) : C(UI_HEAD_TEXT));
		}
		mv_rect_t in = { (int16_t)x0, (int16_t)r0, (int16_t)rw, (int16_t)(e->y + e->h - 1 - r0) };
		clip(u, &in);
		int ic = e->ricon && e->icons;
		for (int32_t k = 0; k < list_rows(e) + 1 && e->top + k < e->nrows; k++) {
			int32_t r = e->top + k, yy = r0 + ROW(e) * k;
			int lit = marked(e, r), grey = off || (e->rflag && (e->rflag[r] & MV_UI_ROW_OFF));
			if (lit) rect(u, x0, yy, rw, ROW(e), foc ? C(UI_ACC) : C(UI_LIST_GREY));
			if (foc && cursor_dots(e, r)) dots(u, x0 + 1, yy + 1, rw - 2, ROW(e) - 2, lit ? C(UI_WHITE) : C(UI_ACC), lit ? C(UI_ACC) : C(UI_FIELD));
			if (ic && e->ricon[r] >= 0)
				mv_blend(DS(u), e->x + 6 - u->ox, yy + (ROW(e) - e->isz) / 2 - u->oy, e->icons,
				         &(mv_rect_t){ (int16_t)(e->isz * (e->ricon[r] % 16)), (int16_t)(e->isz * (e->ricon[r] / 16)), (int16_t)e->isz, (int16_t)e->isz });
			const char *p = e->rows[r];
			for (int32_t c = 0; c < n && p; c++) {
				const char *t = strchr(p, '\t');
				int32_t len = t ? (int32_t)(t - p) : (int32_t)strlen(p);
				mv_color_t tc = lit && foc ? C(UI_WHITE) : grey ? C(UI_OFF) : c ? C(UI_CELL) : C(UI_TEXT);
				int right = c < e->ncols && (e->cols[c].flags & MV_UI_COL_RIGHT);
				int32_t lx = c ? x0 + cx[c] + 8 : e->x + (ic ? 28 : 8), rx = x0 + cx[c + 1] - 8;
				const char *tg = !c && e->rsub && e->rflag && (e->rflag[r] & MV_UI_ROW_TAG) ? e->rsub[r] : 0;
				if (tg) {                       /* О34: the name, cut before its mark */
					int32_t m = len, ew, tw = fit(u->r13, p, &m, rx - lx - tag_w(u, tg) - 6, &ew);
					text(u, u->r13, lx, yy + (u->sm ? 12 : 15), p, m, tc);
					if (ew) text(u, u->r13, lx + tw, yy + (u->sm ? 12 : 15), "…", -1, tc);
					tag_draw(u, lx + tw + ew + 6, yy + (ROW(e) - TAG_H(u)) / 2, tg, lit && foc);
				} else cell(u, u->r13, right ? rx : lx, yy + (u->sm ? 12 : 15), p, len, rx - lx, right, tc);
				p = t ? t + 1 : 0;
			}
		}
		if (!e->nrows && e->hint && e->hint[0])
			text(u, u->r13, e->x + (e->w - twidth(u->r13, e->hint, -1)) / 2, e->y + 80, e->hint, -1, C(UI_OFF));
		clip(u, &a);
		frame(u, e->x, e->y, e->w, e->h, C(UI_LINE), 0);
		struct bar b;
		if (get_bar(e, &b)) bar_draw(u, idx, &b);
		break;
	}
	case MV_UI_SIDE: {
		rect(u, e->x, e->y, e->w, e->h, C(UI_SIDE));
		rect(u, e->x + e->w - 1, e->y, 1, e->h, C(UI_TRACK_EDGE));
		mv_rect_t in = { (int16_t)e->x, (int16_t)e->y, (int16_t)(e->w - 1), (int16_t)e->h };
		clip(u, &in);
		int32_t yy = e->y + 4, is = e->isz ? e->isz : 16, tx = e->x + 20 + is;
		for (int32_t k = 0; k < e->nrows && yy < e->y + e->h; k++) {
			int32_t rh = side_rh(e, k);
			if (e->rflag && (e->rflag[k] & MV_UI_ROW_HEAD)) {
				text(u, u->b11, e->x + 10, yy + (u->sm ? 12 : 14), e->rows[k], -1, C(UI_SIDE_HEAD));
				yy += rh;
				continue;
			}
			int lit = k == e->value, on = lit && u->active, grey = off || (e->rflag && (e->rflag[k] & MV_UI_ROW_OFF));
			if (lit) rect(u, e->x + 4, yy, e->w - 9, rh - 2, u->active ? C(UI_ACC) : C(UI_LIST_GREY));
			if (e->ricon && e->icons && e->ricon[k] >= 0)
				mv_blend(DS(u), e->x + 10 + (24 - is) / 2 - u->ox, yy + (rh - 2 - is) / 2 - u->oy, e->icons,
				         &(mv_rect_t){ (int16_t)(is * (e->ricon[k] % 16)), (int16_t)(is * (e->ricon[k] / 16)), (int16_t)is, (int16_t)is });
			mv_color_t tc = on ? C(UI_WHITE) : grey ? C(UI_OFF) : C(UI_TEXT);
			int32_t room = e->x + e->w - 8 - tx;
			if (e->rsub && e->rsub[k]) {
				cell(u, u->b13, tx, yy + (u->sm ? 13 : 16), e->rows[k], (int32_t)strlen(e->rows[k]), room, 0, tc);
				cell(u, u->r11, tx, yy + (u->sm ? 25 : 31), e->rsub[k], (int32_t)strlen(e->rsub[k]), room, 0, on ? C(UI_SIDE_SUB_SEL) : C(UI_OFF));
			} else
				cell(u, u->r13, tx, yy + (rh - 2) / 2 + 5 - dy, e->rows[k], (int32_t)strlen(e->rows[k]), room, 0, tc);
			yy += rh;
		}
		clip(u, &a);
		break;
	}
	case MV_UI_PROGRESS:
		rect(u, e->x, e->y, e->w, e->h, C(UI_FIELD));
		frame(u, e->x, e->y, e->w, e->h, C(UI_LINE), 0);
		if (e->max > 0) grad(u, e->x + 2, e->y + 2, (e->w - 4) * e->value / e->max, e->h - 4, C(UI_ACC_L), C(UI_ACC));
		break;
	case MV_UI_GRID: {
		struct gg g;
		grid_geo(e, &g);
		int plain = (e->flags & MV_UI_PLAIN) != 0;
		rect(u, e->x, e->y, e->w, e->h, plain ? C(UI_PAGE) : C(UI_FIELD));
		if (!plain) frame(u, e->x, e->y, e->w, e->h, C(UI_LINE), 0);
		int32_t fr = plain ? 0 : 1;
		mv_rect_t in = { (int16_t)(e->x + fr), (int16_t)(e->y + fr), (int16_t)(e->w - 2 * fr - (g.bar ? SB : 0)), (int16_t)(e->h - 2 * fr) };
		clip(u, &in);
		mv_font_t *f = g.cw > 100 ? u->r13 : u->r12;
		for (int32_t r = 0; r <= g.vis; r++)
			for (int32_t c = 0; c < g.cols; c++) {
				int32_t k = (e->top + r) * g.cols + c, xx = g.ox + g.cw * c, yy = g.oy + g.ch * r;
				if (k >= e->nrows) break;
				if (marked(e, k)) {
					rect(u, xx + 2, yy, g.cw - 4, g.sel, foc ? C(UI_GRID_SEL) : C(UI_LIST_GREY));
					if (foc) frame(u, xx + 2, yy, g.cw - 4, g.sel, C(UI_ACC_L), 0);
				}
				if (foc && cursor_dots(e, k)) dots(u, xx + 4, yy + 2, g.cw - 8, g.sel - 4, C(UI_ACC), marked(e, k) ? C(UI_GRID_SEL) : C(UI_FIELD));
				int32_t ic = e->ricon ? e->ricon[k] : -1;
				if (ic >= 0 && e->icons)
					mv_blend(DS(u), xx + (g.cw - e->isz) / 2 - u->ox, yy + g.iy - u->oy, e->icons,
					         &(mv_rect_t){ (int16_t)(e->isz * (ic % 16)), (int16_t)(e->isz * (ic / 16)), (int16_t)e->isz, (int16_t)e->isz });
				cut_text(u, f, xx + g.cw / 2, yy + g.ty, e->rows[k], g.tw, off || (e->rflag && (e->rflag[k] & MV_UI_ROW_OFF)) ? C(UI_OFF) : C(UI_TEXT));
				if (e->rsub && e->rflag && (e->rflag[k] & MV_UI_ROW_TAG) && e->rsub[k])   /* О34: on the icon's lower right corner */
					tag_draw(u, xx + (g.cw + e->isz) / 2 - 8, yy + g.iy + e->isz - TAG_H(u) + 3, e->rsub[k], 0);
			}
		clip(u, &a);
		struct bar b;
		if (get_bar(e, &b)) bar_draw(u, idx, &b);
		break;
	}
	case MV_UI_TABS: {
		int32_t xx = e->x;
		for (int32_t k = 0; k < e->nrows; k++) {
			int act = k == e->value;
			mv_font_t *f = act ? u->b13 : u->r13;
			int32_t tw = twidth(f, e->rows[k], -1) + 24;
			if (act) {
				rect(u, xx, e->y, tw, 26, C(UI_PAGE));
				frame(u, xx, e->y, tw, 27, C(UI_LINE), 1);
				rect(u, xx + 1, e->y, tw - 2, 2, C(UI_ACC));
				text(u, f, xx + 12, e->y + 18 - dy, e->rows[k], -1, C(UI_TEXT));
				if (foc) rect(u, xx + 6, e->y + 22, tw - 12, 2, C(UI_HALO));
			} else {
				grad(u, xx + 1, e->y + 4, tw - 2, 21, C(UI_TAB_TOP), C(UI_TAB_BOT));
				frame(u, xx, e->y + 3, tw, 23, C(UI_TAB_LINE), 1);
				text(u, f, xx + 12, e->y + 19 - dy, e->rows[k], -1, C(UI_TAB_TEXT));
			}
			xx += tw + 2;
		}
		rect(u, e->x, e->y + 26, e->w, 1, C(UI_LINE));
		break;
	}
	case MV_UI_SCROLL: {
		struct bar b;
		if (get_bar(e, &b)) bar_draw(u, idx, &b);
		break;
	}
	case MV_UI_SLIDER: {                    /* OS-API 63 (o7-media.png): a groove 4, the part to the knob blue, the knob 14 */
		struct sld g;
		sld_get(e, &g);
		if (g.vert) {
			rect(u, g.cx - 2, g.a, 4, g.b - g.a, off ? C(UI_OFF_LINE) : C(UI_GROOVE));
			rect(u, g.cx - 2, g.k, 4, g.b - g.k, off ? C(UI_CHECK_OFF) : C(UI_ACC));
			mark(u, g.cx - 7, g.k - 7, M_KNOB, 14, off ? C(UI_OFF_BG) : C(UI_WHITE));
			mark(u, g.cx - 7, g.k - 7, M_KRING, 14, off ? C(UI_OFF_LINE) : C(UI_KNOB_LINE));
			if (foc) halo(u, g.cx - 7, g.k - 7, 14, 14);
		} else {
			rect(u, g.a, g.cy - 2, g.b - g.a, 4, off ? C(UI_OFF_LINE) : C(UI_GROOVE));
			rect(u, g.a, g.cy - 2, g.k - g.a, 4, off ? C(UI_CHECK_OFF) : C(UI_ACC));
			mark(u, g.k - 7, g.cy - 7, M_KNOB, 14, off ? C(UI_OFF_BG) : C(UI_WHITE));
			mark(u, g.k - 7, g.cy - 7, M_KRING, 14, off ? C(UI_OFF_LINE) : C(UI_KNOB_LINE));
			if (foc) halo(u, g.k - 7, g.cy - 7, 14, 14);
		}
		break;
	}
	case MV_UI_DROP: {
		int open = u->drop == idx;
		mv_color_t top = open ? C(UI_PR_TOP) : off ? C(UI_OFF_BG) : C(UI_BT_TOP), bot = open ? C(UI_PR_BOT) : off ? C(UI_OFF_BOT) : C(UI_BT_BOT);
		grad(u, e->x + 1, e->y + 1, e->w - 2, e->h - 2, top, bot);
		frame(u, e->x, e->y, e->w, e->h, open ? C(UI_PR_LINE) : off ? C(UI_OFF_LINE) : C(UI_LINE), 1);
		mv_rect_t in = { (int16_t)(e->x + 1), (int16_t)(e->y + 1), (int16_t)(e->w - 26), (int16_t)(e->h - 2) };
		clip(u, &in);
		if (e->value >= 0 && e->value < e->nrows) text(u, u->r13, e->x + 8, e->y + 18 - dy, e->rows[e->value], -1, off ? C(UI_OFF) : C(UI_TEXT));
		clip(u, &a);
		mark(u, e->x + e->w - 22, e->y + 5, M_DOWN, 16, off ? C(UI_OFF) : C(UI_TEXT));
		if (foc && !open) halo(u, e->x, e->y, e->w, e->h);
		break;
	}
	}
	clip(u, 0);
	if (u->d && !u->whole) {                /* the element whole, in one copy */
		mv_copy(u->s, a.x, a.y, u->d, &(mv_rect_t){ 0, 0, a.w, a.h });
		u->d = 0; u->ox = u->oy = 0;
	}
	if (update) mv_win_update(u->win, &a);
}

/* the surface asked again each time: after a resize the old one may be gone before MV_EV_RESIZE is read */
static void redraw(mv_ui_t *u, int i)
{
	if (i < 0 || i >= u->n) return;
	u->s = mv_win_surface(u->win);
	draw_el(u, &u->e[i], 1);
	if (u->e[i].kind != MV_UI_TABS) return;
	/* the tabs' strip is the window's width: the elements on it (Audius' «This week») drawn again over it, else
	 * a focus on the tabs (a click on the strip's empty part, the window's focus) wiped them (О16) */
	mv_rect_t t = area(u, &u->e[i]);
	for (int k = 0; k < u->n; k++) {
		struct el *e = &u->e[k];
		if (k == i || e->kind == MV_UI_TABS || !shown(u, e)) continue;
		mv_rect_t b = area(u, e);
		if (b.x < t.x + t.w && t.x < b.x + b.w && b.y < t.y + t.h && t.y < b.y + b.h) draw_el(u, e, 1);
	}
}

static void look_take(mv_ui_t *u);
void mv_ui_draw(mv_ui_t *u)
{
	if (!u) return;
	look_take(u);                           /* О27: the look as it is now; between two whole drawings a set keeps its own */
	u->s = mv_win_surface(u->win);
	if (!u->s) return;
	/* the page built off the screen, then one copy: the window's surface is on a hardware layer, drawn into
	 * straight it showed the page blank and the elements one by one (no memory for it: straight, as before) */
	mv_surface_t *w = u->ww > 0 && u->wh > 0 ? mv_surface_new((uint32_t)u->ww, (uint32_t)u->wh, MV_FMT_RGB565, 0) : 0;
	if (w) { u->d = w; u->ox = u->oy = 0; u->whole = 1; }
	rect(u, 0, 0, u->ww, u->wh, C(UI_PAGE));
	if (w)                                  /* OS-API 82: the program's places as the window has them, the elements over them */
		for (int i = 0; i < u->n; i++) {
			struct el *e = &u->e[i];
			if (e->kind != MV_UI_OWN || !shown(u, e)) continue;
			int32_t x0 = e->x < 0 ? 0 : e->x, y0 = e->y < 0 ? 0 : e->y;
			int32_t x1 = e->x + e->w > u->ww ? u->ww : e->x + e->w, y1 = e->y + e->h > u->wh ? u->wh : e->y + e->h;
			if (x1 > x0 && y1 > y0) {
				mv_clip(w, 0);
				mv_copy(w, x0, y0, u->s, &(mv_rect_t){ (int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0) });
			}
		}
	for (int i = 0; i < u->n; i++) if (u->e[i].kind == MV_UI_TABS) draw_el(u, &u->e[i], 0);
	for (int i = 0; i < u->n; i++) if (u->e[i].kind != MV_UI_TABS && shown(u, &u->e[i])) draw_el(u, &u->e[i], 0);
	if (w) {
		u->d = 0; u->whole = 0;
		mv_clip(w, 0);
		mv_copy(u->s, 0, 0, w, &(mv_rect_t){ 0, 0, (int16_t)u->ww, (int16_t)u->wh });
		mv_surface_free(w);
	}
	mv_win_update(u->win, 0);
}

/* ---------------------------------------------------------------- the set */

static void place(mv_ui_t *u, struct el *e)
{
	int32_t dx = u->ww - u->bw, dy = u->wh - u->bh;
	e->x = e->x0 + ((e->flags & MV_UI_RIGHT) ? dx : 0);
	e->y = e->y0 + ((e->flags & MV_UI_BOTTOM) ? dy : 0);
	e->w = e->w0 + ((e->flags & MV_UI_WIDE) ? dx : 0);
	e->h = e->h0 + ((e->flags & MV_UI_TALL) ? dy : 0);
	if (e->kind == MV_UI_FIELD) field_scroll(u, e);
	if (e->kind == MV_UI_GRID) grid_show(e);
	if (LISTLIKE(e)) {
		int32_t last = e->nrows - list_rows(e);
		if (e->top > last) e->top = last;
		if (e->top < 0) e->top = 0;
	}
}

/* the tests': the live sets (another program's window found by its size, __mv_ui_find; not an API) */
#define LIVE 16
static mv_ui_t *live[LIVE];
mv_ui_t *__mv_ui_find(int32_t ww, int32_t wh)
{
	for (int k = 0; k < LIVE; k++) if (live[k] && live[k]->ww == ww && live[k]->wh == wh) return live[k];
	return 0;
}
/* О27 (OS-API 95): the look for this program: the fonts, the colours, the rows' heights; a new set, mv_ui_draw */
static void look_take(mv_ui_t *u)
{
	uint32_t l = __mv_wm_look();
	if (u->r13 && l == (uint32_t)(u->dark | u->sm << 1)) return;
	u->dark = l & 1; u->sm = l >> 1 & 1;
	uint32_t n = u->sm ? 11 : 13, m = u->sm ? 10 : 12, k = u->sm ? 10 : 11;
	u->r13 = mv_font_open(0, n, 0);         /* the fonts stay in gfx's cache: nothing to close */
	u->b13 = mv_font_open(0, n, MV_FONT_BOLD);
	u->r12 = mv_font_open(0, m, 0);
	if (u->b11 || u->r11) { u->b11 = mv_font_open(0, k, MV_FONT_BOLD); u->r11 = mv_font_open(0, k, 0); }
	for (int i = 0; i < u->n; i++) { u->e[i].sm = u->sm; place(u, &u->e[i]); }
}
mv_ui_t *mv_ui_new(mv_win_t *w)
{
	struct mv_surface_info si = { sizeof si };
	mv_surface_t *s = w ? mv_win_surface(w) : 0;
	if (!s || mv_surface_info(s, &si) < 0) { set_errno(MV_EINVAL); return 0; }
	mv_ui_t *u = zalloc(sizeof *u);
	if (!u) { set_errno(MV_ENOMEM); return 0; }
	u->win = w; u->s = s;
	u->bw = u->ww = (int32_t)si.w; u->bh = u->wh = (int32_t)si.h;
	u->focus = u->hover = u->press = u->drop = u->thumb = u->sel_drag = u->ar_hv = u->ar_pr = u->slide = -1;
	u->active = 1;
	u->tip_key = -1;
	for (int k = 0; k < LIVE; k++) if (!live[k]) { live[k] = u; break; }
	look_take(u);
	u->marks = mv_surface_new(28, 368, MV_FMT_A4, 0);
	if (u->marks) {
		const uint8_t *m[5] = { ui_check, ui_dot, ui_ring, ui_disc, ui_down };
		for (int k = 0; k < 5; k++) mv_put(u->marks, 0, 16 * k, m[k], 16, 16, 8, MV_FMT_A4);
		mv_put(u->marks, 0, M_ALERT, ui_alert, 28, 28, 14, MV_FMT_A4);
		const uint8_t *ar[4] = { ui_ar_up, ui_ar_down, ui_ar_left, ui_ar_right };
		for (int k = 0; k < 4; k++) mv_put(u->marks, 0, M_AR + 16 * k, ar[k], 16, 16, 8, MV_FMT_A4);
		mv_put(u->marks, 0, M_SORT, ui_sort_up, 12, 12, 6, MV_FMT_A4);
		mv_put(u->marks, 0, M_SORT + 12, ui_sort_down, 12, 12, 6, MV_FMT_A4);
		const uint8_t *tr[7] = { ui_tr_play, ui_tr_pause, ui_tr_stop, ui_tr_prev, ui_tr_next, ui_tr_spk, ui_tr_spk0 };
		for (int k = 0; k < 7; k++) mv_put(u->marks, 0, M_TR + 16 * k, tr[k], 16, 16, 8, MV_FMT_A4);
		mv_put(u->marks, 0, M_KNOB, ui_knob, 14, 14, 7, MV_FMT_A4);
		mv_put(u->marks, 0, M_KRING, ui_knob_ring, 14, 14, 7, MV_FMT_A4);
		mv_put(u->marks, 0, M_TR2, ui_tr_rew, 16, 16, 8, MV_FMT_A4);
		mv_put(u->marks, 0, M_TR2 + 16, ui_tr_ff, 16, 16, 8, MV_FMT_A4);
	}
	return u;
}

static void el_free(struct el *e)
{
	sfree(e->text); sfree(e->hint); sfree(e->undo);
	if (e->rows) mv_free(e->rows);
	if (e->ricon) mv_free(e->ricon);
	if (e->rflag) mv_free(e->rflag);
	if (e->rsub) mv_free(e->rsub);
	if (e->cols) { for (int32_t k = 0; k < e->ncols; k++) sfree(e->cols[k].title); mv_free(e->cols); }
	if (e->mk) mv_free(e->mk);
}

static void alert_close(mv_ui_t *u, int k);
static void fd_close(mv_ui_t *u);
void mv_ui_free(mv_ui_t *u)
{
	if (!u) return;
	for (int k = 0; k < LIVE; k++) if (live[k] == u) live[k] = 0;
	for (int k = 0; k < AMAX; k++) if (u->al[k].win) alert_close(u, k);
	fd_close(u);
	sfree(u->fd_path); sfree(u->fd_last);
	if (u->tip) mv_win_close(u->tip);
	for (int i = 0; i < u->n; i++) el_free(&u->e[i]);
	if (u->e) mv_free(u->e);
	if (u->marks) mv_surface_free(u->marks);
	if (u->scr) mv_surface_free(u->scr);
	if (u->r13) mv_font_close(u->r13);
	if (u->b13) mv_font_close(u->b13);
	if (u->r12) mv_font_close(u->r12);
	if (u->r11) mv_font_close(u->r11);
	if (u->b11) mv_font_close(u->b11);
	mv_free(u);
}

static struct el *get(mv_ui_t *u, int32_t id) { return u && id >= 1 && id <= u->n ? &u->e[id - 1] : 0; }

int32_t mv_ui_add(mv_ui_t *u, const struct mv_ui_item *it)
{
	if (!u || !it || it->size < offsetof(struct mv_ui_item, min) || it->kind < MV_UI_LABEL || it->kind > MV_UI_OWN) return MV_EINVAL;   /* min: О6.3 (an older size: 0) */
	int32_t min = it->size >= sizeof *it ? it->min : 0;
	if (it->kind == MV_UI_NUMBER && min > it->max) return MV_EINVAL;
	if (it->kind == MV_UI_SLIDER && min >= it->max) return MV_EINVAL;
	if (it->page && (it->tabs < 1 || it->tabs > u->n || u->e[it->tabs - 1].kind != MV_UI_TABS)) return MV_EINVAL;
	if (u->n >= EMAX) return MV_ENOMEM;
	if (u->n >= u->cap) {           /* О15: no pointer to an element is kept across an add: moved freely */
		int32_t nc = u->cap ? u->cap * 2 : ECAP0;
		struct el *ne = zalloc((uint32_t)nc * sizeof *ne);
		if (!ne) return MV_ENOMEM;
		if (u->e) { memcpy(ne, u->e, (uint32_t)u->n * sizeof *ne); mv_free(u->e); }
		u->e = ne; u->cap = nc;
	}
	struct el *e = &u->e[u->n];
	memset(e, 0, sizeof *e);
	e->kind = it->kind; e->flags = it->flags; e->sm = u->sm;
	e->x0 = it->x; e->y0 = it->y; e->w0 = it->w; e->h0 = it->h;
	if (!e->h0) e->h0 = it->kind == MV_UI_BUTTON || it->kind == MV_UI_DROP ? BH : TEXTUAL(it) ? FH :
	                    it->kind == MV_UI_TABS ? TH : it->kind == MV_UI_SCROLL ? 100 : it->kind == MV_UI_PROGRESS ? 14 :
	                    it->kind == MV_UI_SLIDER ? 2 * SLD_IN : 16;
	if (it->kind == MV_UI_SCROLL && !e->w0) e->w0 = SB;
	e->page = it->page; e->group = it->group; e->tabs = it->tabs;
	e->max = it->kind == MV_UI_FIELD ? (it->max > 0 ? it->max : 255) : it->max;
	e->pg = it->page_size;
	e->text = it->kind == MV_UI_NUMBER ? zalloc(16) : sdup(it->text, it->kind == MV_UI_FIELD ? (uint32_t)e->max : 0);
	e->hint = it->hint ? sdup(it->hint, 0) : 0;
	if (!e->text || (it->hint && !e->hint)) { el_free(e); return MV_ENOMEM; }
	e->value = it->value;
	if (it->kind == MV_UI_LIST || it->kind == MV_UI_DROP || it->kind == MV_UI_GRID || it->kind == MV_UI_TABLE || it->kind == MV_UI_SIDE)
		e->value = it->value < 0 ? -1 : it->value;
	if (it->kind == MV_UI_PROGRESS) e->value = it->value < 0 ? 0 : it->value > it->max ? it->max : it->value;
	if (it->kind == MV_UI_NUMBER) { e->min = min; e->value = num_clamp(e, it->value); num_text(e); }
	if (it->kind == MV_UI_SLIDER) { e->min = min; e->value = it->value < min ? min : it->value > it->max ? it->max : it->value; }
	if (it->kind == MV_UI_SIDE && !u->b11) { u->b11 = mv_font_open(0, u->sm ? 10 : 11, MV_FONT_BOLD); u->r11 = mv_font_open(0, u->sm ? 10 : 11, 0); }
	if (it->kind == MV_UI_FIELD) e->cur = e->anchor = (int32_t)strlen(e->text);
	e->last_row = -1;
	u->n++;
	place(u, e);
	return u->n;
}

static void radio_on(mv_ui_t *u, int i)
{
	struct el *e = &u->e[i];
	for (int k = 0; k < u->n; k++)
		if (k != i && u->e[k].kind == MV_UI_RADIO && u->e[k].group == e->group && e->group && u->e[k].value) { u->e[k].value = 0; redraw(u, k); }
	e->value = 1;
}
static void list_show(struct el *e)
{
	if (e->value >= 0 && e->value < e->top) e->top = e->value;
	if (e->value >= e->top + list_rows(e)) e->top = e->value - list_rows(e) + 1;
	if (e->top < 0) e->top = 0;
}
static int32_t clampv(const struct el *e, int32_t v)
{
	if (e->kind == MV_UI_CHECK || e->kind == MV_UI_RADIO) return v != 0;
	if (e->kind == MV_UI_LIST || e->kind == MV_UI_DROP || e->kind == MV_UI_GRID || e->kind == MV_UI_TABLE || e->kind == MV_UI_SIDE)
		return v < -1 ? -1 : v >= e->nrows ? e->nrows - 1 : v;
	if (e->kind == MV_UI_PROGRESS) return v < 0 ? 0 : v > e->max ? e->max : v;
	if (e->kind == MV_UI_TABS) return v < 0 ? 0 : v >= e->nrows ? (e->nrows ? e->nrows - 1 : 0) : v;
	if (e->kind == MV_UI_SCROLL) return v < 0 ? 0 : v > e->max ? e->max : v;
	if (e->kind == MV_UI_NUMBER) return num_clamp(e, v);
	if (e->kind == MV_UI_SLIDER) return v < e->min ? e->min : v > e->max ? e->max : v;
	return v;
}

mv_err_t mv_ui_set(mv_ui_t *u, int32_t id, int32_t value)
{
	struct el *e = get(u, id);
	if (!e) return MV_EINVAL;
	int32_t v = clampv(e, value);
	if (v == e->value && (e->kind == MV_UI_PROGRESS || e->kind == MV_UI_CHECK || e->kind == MV_UI_NUMBER)) return 0;   /* the same: not drawn (a number: what is typed kept) */
	if (e->kind == MV_UI_RADIO && v) radio_on(u, id - 1);
	e->value = v;
	if (MULTI(e)) { mk_range(e, v, v); e->anchor = v; }   /* OS-API 61 с: only it */
	if (e->kind == MV_UI_NUMBER) num_text(e);
	if (LISTLIKE(e)) list_show(e);
	if (e->kind == MV_UI_GRID) grid_show(e);
	if (e->kind == MV_UI_TABS) mv_ui_draw(u);
	else redraw(u, id - 1);
	return 0;
}
int32_t mv_ui_get(mv_ui_t *u, int32_t id) { struct el *e = get(u, id); return e ? e->value : MV_EINVAL; }

mv_err_t mv_ui_text(mv_ui_t *u, int32_t id, const char *s)
{
	struct el *e = get(u, id);
	if (!e || !s || e->kind == MV_UI_NUMBER) return MV_EINVAL;   /* a number field: mv_ui_set */
	if (e->kind != MV_UI_FIELD && e->text && !strcmp(e->text, s)) return 0;   /* the same: not drawn again (a progress window's
	                                         * labels set 10 times a second blinked) */
	char *t = sdup(s, e->kind == MV_UI_FIELD ? (uint32_t)e->max : 0);
	if (!t) return MV_ENOMEM;
	mv_rect_t old = area(u, e);
	sfree(e->text); e->text = t;
	if (e->kind == MV_UI_FIELD) { e->cur = e->anchor = (int32_t)strlen(t); e->scroll = 0; field_scroll(u, e); }
	redraw(u, id - 1);
	if ((e->kind == MV_UI_CHECK || e->kind == MV_UI_RADIO || e->kind == MV_UI_LABEL) && u->s && shown(u, e)) {   /* shrunk: the old
		                                 * text's tail cleared after the new one is drawn (never a blank between) */
		mv_rect_t n = area(u, e);
		int32_t r0 = n.x + n.w, r1 = old.x + old.w;
		if (r1 > r0) {
			mv_rect_t t2 = { (int16_t)r0, old.y, (int16_t)(r1 - r0), old.h };
			mv_fill(u->s, &t2, C(UI_PAGE)); mv_win_update(u->win, &t2);
		}
	}
	return 0;
}
int32_t mv_ui_text_get(mv_ui_t *u, int32_t id, char *buf, uint32_t size)
{
	struct el *e = get(u, id);
	if (!e || (size && !buf)) return MV_EINVAL;
	int32_t n = (int32_t)strlen(e->text);
	if (size) {
		uint32_t c = (uint32_t)n < size - 1 ? (uint32_t)n : size - 1;
		while (c && c < (uint32_t)n && ((uint8_t)e->text[c] & 0xC0) == 0x80) c--;
		memcpy(buf, e->text, c);
		buf[c] = 0;
	}
	return n;
}
static void next_focus(mv_ui_t *u, int back);
/* element i off or hidden: no press, drag or held arrow of it goes on */
static void let_go(mv_ui_t *u, int i)
{
	if (u->ar_pr == i) u->ar_pr = -1;
	if (u->ar_hv == i) u->ar_hv = -1;
	if (u->thumb == i) u->thumb = -1;
	if (u->slide == i) u->slide = -1;
	if (u->sel_drag == i) u->sel_drag = -1;
	if (u->press == i) u->press = -1;
	if (u->hover == i) u->hover = -1;
}
mv_err_t mv_ui_enable(mv_ui_t *u, int32_t id, int32_t on)
{
	struct el *e = get(u, id);
	if (!e) return MV_EINVAL;
	if (on) e->flags &= (uint16_t)~MV_UI_OFF; else e->flags |= MV_UI_OFF;
	e->hover = e->pressed = 0;
	if (!on) let_go(u, id - 1);
	if (!on && u->focus == id - 1) { u->focus = -1; next_focus(u, 0); }
	redraw(u, id - 1);
	return 0;
}
mv_err_t mv_ui_show(mv_ui_t *u, int32_t id, int32_t on)
{
	struct el *e = get(u, id);
	if (!e) return MV_EINVAL;
	if (on) e->flags &= (uint16_t)~MV_UI_HIDDEN; else e->flags |= MV_UI_HIDDEN;
	if (!on) { let_go(u, id - 1); e->hover = e->pressed = 0; }
	if (!on && u->focus == id - 1) u->focus = -1;
	if (e->kind == MV_UI_TABS || !on) mv_ui_draw(u); else redraw(u, id - 1);
	return 0;
}
/* OS-API 78 (Н1.5): a password field's dots on / off («показать») */
mv_err_t mv_ui_secret(mv_ui_t *u, int32_t id, int32_t on)
{
	struct el *e = get(u, id);
	if (!e || e->kind != MV_UI_FIELD) return MV_EINVAL;
	if (on) e->flags |= MV_UI_SECRET; else e->flags &= (uint16_t)~MV_UI_SECRET;
	field_scroll(u, e);
	redraw(u, id - 1);
	return 0;
}
static void set_focus(mv_ui_t *u, int i)
{
	if (i == u->focus) return;
	int was = u->focus;
	u->focus = i;
	if (was >= 0) { struct el *o = &u->e[was]; if (o->kind == MV_UI_FIELD) o->anchor = o->cur; if (o->kind == MV_UI_NUMBER) num_text(o); redraw(u, was); }   /* a number: as its value again */
	if (i >= 0) {
		struct el *e = &u->e[i];
		if (TEXTUAL(e)) { e->anchor = 0; e->cur = (int32_t)strlen(e->text); field_scroll(u, e); }   /* by the keyboard: all selected */
		redraw(u, i);
	}
}
mv_err_t mv_ui_focus(mv_ui_t *u, int32_t id)
{
	if (u && id == 0) { set_focus(u, -1); return 0; }   /* OS-API 85: none (the program's own place takes the keys) */
	struct el *e = get(u, id);
	if (!e || !focusable(u, e)) return MV_EINVAL;
	set_focus(u, id - 1);
	return 0;
}
mv_err_t mv_ui_items(mv_ui_t *u, int32_t id, const char *const *rows, uint32_t n)
{
	struct el *e = get(u, id);
	if (!e || (n && !rows) || n > 4096 || (!LISTLIKE(e) && e->kind != MV_UI_TABS && e->kind != MV_UI_DROP && e->kind != MV_UI_GRID)) return MV_EINVAL;
	char **r = n ? pack(rows, sizeof *rows, n, e->kind == MV_UI_DROP ? 63 : 0, 0)   /* the menu's (OS-API 61 р: was 31) */ : 0;
	uint8_t *mk = n && (e->flags & MV_UI_MULTI) && e->kind != MV_UI_TABS && e->kind != MV_UI_DROP ? zalloc((n + 7) / 8) : 0;
	if (n && (!r || ((e->flags & MV_UI_MULTI) && e->kind != MV_UI_TABS && e->kind != MV_UI_DROP && !mk))) { if (r) mv_free(r); if (mk) mv_free(mk); return MV_ENOMEM; }
	if (e->mk) mv_free(e->mk);
	e->mk = mk;
	if (e->rows) mv_free(e->rows);
	if (e->ricon) { mv_free(e->ricon); e->ricon = 0; }
	if (e->rflag) { mv_free(e->rflag); e->rflag = 0; }
	if (e->rsub) { mv_free(e->rsub); e->rsub = 0; }
	e->rows = r; e->nrows = (int32_t)n;
	e->value = clampv(e, e->value);
	if (MULTI(e)) { mk_range(e, e->value, e->value); e->anchor = e->value; }   /* the set: the cursor's row only */
	if (LISTLIKE(e)) { e->top = 0; list_show(e); }
	if (e->kind == MV_UI_GRID) { e->top = 0; grid_show(e); }
	if (e->kind == MV_UI_TABS) mv_ui_draw(u); else redraw(u, id - 1);
	return 0;
}

static void tip_off(mv_ui_t *u);
static int side_off(const struct el *e, int32_t k)   /* a side list's row not chosen: a heading or grey */
{
	return k < 0 || k >= e->nrows || (e->rflag && (e->rflag[k] & (MV_UI_ROW_HEAD | MV_UI_ROW_OFF)));
}
mv_err_t mv_ui_rows(mv_ui_t *u, int32_t id, const struct mv_ui_row *rows, uint32_t n)
{
	struct el *e = get(u, id);
	if (!e || (n && !rows) || n > 4096 || (!LISTLIKE(e) && e->kind != MV_UI_GRID && e->kind != MV_UI_SIDE)) return MV_EINVAL;
	char **t = n ? pack(&rows[0].text, sizeof *rows, n, 0, 0) : 0;
	int tags = 0;                           /* О34: a table's, a grid's marks (MV_UI_ROW_TAG) */
	for (uint32_t k = 0; k < n && !tags && e->kind != MV_UI_SIDE; k++) tags = (rows[k].flags & MV_UI_ROW_TAG) && rows[k].sub;
	if (tags && !u->b11) { u->b11 = mv_font_open(0, u->sm ? 10 : 11, MV_FONT_BOLD); u->r11 = mv_font_open(0, u->sm ? 10 : 11, 0); }
	char **sb = n && (e->kind == MV_UI_SIDE || tags) ? pack(&rows[0].sub, sizeof *rows, n, 0, 1) : 0;
	int32_t *ic = n ? zalloc(n * sizeof *ic) : 0;
	uint8_t *fl = n ? zalloc(n) : 0;
	int wm = n && (e->flags & MV_UI_MULTI) && e->kind != MV_UI_SIDE;
	uint8_t *mk = wm ? zalloc((n + 7) / 8) : 0;
	if (n && (!t || !ic || !fl || ((e->kind == MV_UI_SIDE || tags) && !sb) || (wm && !mk))) {
		if (mk) mv_free(mk);
		if (t) mv_free(t);
		if (sb) mv_free(sb);
		if (ic) mv_free(ic);
		if (fl) mv_free(fl);
		return MV_ENOMEM;
	}
	for (uint32_t k = 0; k < n; k++) { ic[k] = rows[k].icon; fl[k] = (uint8_t)rows[k].flags; }
	if (e->rows) mv_free(e->rows);
	if (e->rsub) mv_free(e->rsub);
	if (e->ricon) mv_free(e->ricon);
	if (e->rflag) mv_free(e->rflag);
	tip_off(u);                             /* a tooltip pending / shown: its text may be gone */
	if (e->mk) mv_free(e->mk);
	e->mk = mk;
	e->rows = t; e->rsub = sb; e->ricon = ic; e->rflag = fl; e->nrows = (int32_t)n;
	e->value = clampv(e, e->value);
	if (MULTI(e)) { mk_range(e, e->value, e->value); e->anchor = e->value; }   /* the set: the cursor's row only */
	if (e->kind == MV_UI_SIDE && side_off(e, e->value)) e->value = -1;
	e->top = 0;
	if (LISTLIKE(e)) list_show(e);
	if (e->kind == MV_UI_GRID) grid_show(e);
	redraw(u, id - 1);
	return 0;
}
mv_err_t mv_ui_icons(mv_ui_t *u, int32_t id, mv_surface_t *icons)
{
	struct el *e = get(u, id);
	struct mv_surface_info si = { sizeof si };
	if (!e || (e->kind != MV_UI_GRID && e->kind != MV_UI_TABLE && e->kind != MV_UI_SIDE && e->kind != MV_UI_LIST)) return MV_EINVAL;   /* LIST: OS-API 78 */
	if (icons && (mv_surface_info(icons, &si) < 0 || si.format != MV_FMT_ARGB4444 || si.w % 16 || si.w < 128 || si.h % (si.w / 16))) return MV_EINVAL;
	e->icons = icons;
	e->isz = icons ? (int32_t)si.w / 16 : 0;
	if (e->kind == MV_UI_GRID) grid_show(e);
	redraw(u, id - 1);
	return 0;
}
mv_err_t mv_ui_columns(mv_ui_t *u, int32_t id, const struct mv_ui_col *cols, uint32_t n)
{
	struct el *e = get(u, id);
	if (!e || e->kind != MV_UI_TABLE || (n && !cols) || n > 8) return MV_EINVAL;
	struct ucol *c = n ? zalloc(n * sizeof *c) : 0;
	int bad = n && !c;
	for (uint32_t k = 0; k < n && !bad; k++) {
		bad = !(c[k].title = sdup(cols[k].title ? cols[k].title : "", 0));
		c[k].width = cols[k].width < 0 ? 0 : cols[k].width;
		c[k].flags = cols[k].flags;
	}
	if (bad) {
		for (uint32_t k = 0; c && k < n; k++) if (c[k].title) sfree(c[k].title);
		if (c) mv_free(c);
		return MV_ENOMEM;
	}
	if (e->cols) { for (int32_t k = 0; k < e->ncols; k++) sfree(e->cols[k].title); mv_free(e->cols); }
	e->cols = c; e->ncols = (int32_t)n;
	redraw(u, id - 1);
	return 0;
}

static int sel_all(mv_ui_t *u, struct el *e, int on);
/* OS-API 61 с: the set read / changed by the program */
int32_t mv_ui_marked(mv_ui_t *u, int32_t id, int32_t *rows, uint32_t max)
{
	struct el *e = get(u, id);
	if (!e || (!LISTLIKE(e) && e->kind != MV_UI_GRID) || (max && !rows)) return MV_EINVAL;
	int32_t n = 0;
	for (int32_t r = 0; r < e->nrows; r++) if (marked(e, r)) { if ((uint32_t)n < max) rows[n] = r; n++; }
	return n;
}
mv_err_t mv_ui_mark(mv_ui_t *u, int32_t id, int32_t row, int32_t on)
{
	struct el *e = get(u, id);
	if (!e || (!LISTLIKE(e) && e->kind != MV_UI_GRID) || row < -1 || row >= e->nrows) return MV_EINVAL;
	if (!MULTI(e)) {
		if (row < 0) return mv_ui_set(u, id, on && e->nrows ? (e->value >= 0 ? e->value : 0) : -1);
		return on ? mv_ui_set(u, id, row) : row == e->value ? mv_ui_set(u, id, -1) : 0;
	}
	if (row < 0) { sel_all(u, e, on != 0); return 0; }
	if (marked(e, row) == (on != 0)) return 0;
	mk_put(e, row, on != 0);
	redraw(u, id - 1);
	return 0;
}

/* ---------------------------------------------------------------- input */

static void next_focus(mv_ui_t *u, int back)
{
	if (!u->n) return;
	int i = u->focus;
	for (int k = 0; k < u->n; k++) {
		i = back ? (i <= 0 ? u->n - 1 : i - 1) : (i + 1) % u->n;
		struct el *e = &u->e[i];
		if (!focusable(u, e)) continue;
		if (e->kind == MV_UI_RADIO && e->group && !e->value) {   /* a group: one stop, at its checked one */
			int any = 0;
			for (int j = 0; j < u->n; j++) if (u->e[j].kind == MV_UI_RADIO && u->e[j].group == e->group && u->e[j].value && focusable(u, &u->e[j])) any = 1;
			if (any) continue;
		}
		set_focus(u, i);
		return;
	}
}
static int act(struct mv_ui_act *a, int i, uint32_t what, int32_t v)
{
	if (a) {
		a->size = a->size >= sizeof *a ? sizeof *a : 16;   /* an older program's: no x, y (OS-API 61 п) */
		a->id = i + 1; a->what = what; a->value = v;
		if (a->size == sizeof *a) a->x = a->y = 0;
	}
	return 1;
}
static int act_at(struct mv_ui_act *a, int i, uint32_t what, int32_t v, int32_t x, int32_t y)
{
	act(a, i, what, v);
	if (a && a->size == sizeof *a) { a->x = x; a->y = y; }
	return 1;
}
static int find_flag(mv_ui_t *u, uint16_t f)
{
	for (int i = 0; i < u->n; i++)
		if (u->e[i].kind == MV_UI_BUTTON && (u->e[i].flags & f) && focusable(u, &u->e[i])) return i;
	return -1;
}
static int at(mv_ui_t *u, int32_t x, int32_t y)
{
	for (int i = u->n - 1; i >= 0; i--) {
		struct el *e = &u->e[i];
		if (!shown(u, e) || e->kind == MV_UI_LABEL || e->kind == MV_UI_OWN) continue;   /* OS-API 82: the program's */
		mv_rect_t r = area(u, e);
		if (x >= r.x + 2 && y >= r.y + 2 && x < r.x + r.w - 2 && y < r.y + r.h - 2) return i;
	}
	return -1;
}

/* a field's editing */
static void keep_undo(struct el *e)
{
	char *t = sdup(e->text, 0);
	if (!t) return;
	sfree(e->undo); e->undo = t; e->ucur = e->cur;
}
static int32_t prev_char(const char *s, int32_t i) { if (i > 0) do i--; while (i > 0 && ((uint8_t)s[i] & 0xC0) == 0x80); return i; }
static int32_t next_char(const char *s, int32_t i) { if (s[i]) do i++; while (s[i] && ((uint8_t)s[i] & 0xC0) == 0x80); return i; }
static int sel_cut(struct el *e)
{
	int32_t a0 = e->cur < e->anchor ? e->cur : e->anchor, a1 = e->cur < e->anchor ? e->anchor : e->cur;
	if (a1 == a0) return 0;
	memmove(e->text + a0, e->text + a1, strlen(e->text + a1) + 1);
	e->cur = e->anchor = a0;
	return 1;
}
/* bytes s[0..n) put at the cursor (over the selection); 0: no room */
static int insert(struct el *e, const char *s, int32_t n)
{
	for (int32_t k = 0; k < n; k++) if ((uint8_t)s[k] < 0x20) n = k;   /* one line: up to a control character */
	sel_cut(e);
	int32_t len = (int32_t)strlen(e->text);
	if (len + n > e->max) { n = e->max - len; while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80) n--; }
	if (n <= 0) return 0;
	char *t = zalloc((uint32_t)(len + n + 1));
	if (!t) return 0;
	memcpy(t, e->text, (size_t)e->cur);
	memcpy(t + e->cur, s, (size_t)n);
	memcpy(t + e->cur + n, e->text + e->cur, (size_t)(len - e->cur + 1));
	sfree(e->text); e->text = t;
	e->cur += n; e->anchor = e->cur;
	return 1;
}
static int32_t field_hit(mv_ui_t *u, struct el *e, int32_t x)
{
	int32_t px = x - (e->x + 6) + e->scroll, i = 0;
	while (e->text[i]) {
		int32_t j = next_char(e->text, i);
		int32_t a = FW(u, e, i), b = FW(u, e, j);
		if (px < (a + b) / 2) break;
		i = j;
	}
	return i;
}
static const char CLIP_T[] = "text/plain;charset=utf-8";

mv_err_t mv_ui_edit(mv_ui_t *u, uint32_t op)
{
	if (!u || op < MV_UI_CUT || op > MV_UI_UNDO) return MV_EINVAL;
	if (op == MV_UI_ALL && u->focus >= 0 && MULTI(&u->e[u->focus])) { sel_all(u, &u->e[u->focus], 1); return 0; }   /* OS-API 61 с */
	if (u->focus < 0 || u->e[u->focus].kind != MV_UI_FIELD) return MV_ENOENT;
	struct el *e = &u->e[u->focus];
	int32_t a0 = e->cur < e->anchor ? e->cur : e->anchor, a1 = e->cur < e->anchor ? e->anchor : e->cur;
	mv_err_t r = 0;
	switch (op) {
	case MV_UI_COPY:
	case MV_UI_CUT:
		if (a1 == a0 || (e->flags & MV_UI_SECRET)) return 0;   /* OS-API 78: a password is not copied */
		r = mv_clip_put(CLIP_T, e->text + a0, (uint32_t)(a1 - a0));
		if (r < 0 || op == MV_UI_COPY || (e->flags & MV_UI_OFF)) return r;
		keep_undo(e);
		sel_cut(e);
		break;
	case MV_UI_PASTE: {
		if (e->flags & MV_UI_OFF) return 0;
		uint32_t cap = (uint32_t)e->max + 4;        /* the field's room and a character more: cut whole (insert) */
		char *buf = zalloc(cap + 1);
		if (!buf) return MV_ENOMEM;
		int32_t n = mv_clip_get(CLIP_T, buf, cap);
		if (n < 0) { mv_free(buf); return n; }
		if (n > (int32_t)cap) n = (int32_t)cap;
		keep_undo(e);
		int ok = insert(e, buf, n) || sel_cut(e);
		mv_free(buf);
		if (!ok) return 0;
		break;
	}
	case MV_UI_ALL:
		e->anchor = 0; e->cur = (int32_t)strlen(e->text);
		break;
	case MV_UI_UNDO: {
		if (!e->undo) return 0;
		char *t = e->text; int32_t c = e->cur;
		e->text = e->undo; e->cur = e->anchor = e->ucur < (int32_t)strlen(e->undo) ? e->ucur : (int32_t)strlen(e->undo);
		e->undo = t; e->ucur = c;
		break;
	}
	}
	field_scroll(u, e);
	redraw(u, u->focus);
	return r;
}

/* OS-API 61 с: the cursor to v by a key or a click: plain - only v selected, Shift - the range from the anchor, Ctrl - the cursor
 * only (a click with Ctrl, toggle: v added / taken out); MV_UI_CHANGE when the set or the cursor changed */
#define SEL_TOGGLE 0x10000
static int sel_to(mv_ui_t *u, struct el *e, int32_t v, uint32_t mods, struct mv_ui_act *a)
{
	int i = (int)(e - u->e);
	if (!e->nrows || v < 0 || v >= e->nrows) return 0;
	if (!MULTI(e)) {
		if (v == e->value) return 0;
		e->value = v;
	} else {
		uint8_t old[512];
		int32_t nb = (e->nrows + 7) / 8, ov = e->value;
		memcpy(old, e->mk, (uint32_t)nb);
		if (mods & SEL_TOGGLE) { mk_put(e, v, !marked(e, v)); e->anchor = v; }
		else if (mods & MV_MOD_CTRL) ;
		else if (mods & MV_MOD_SHIFT) { if (e->anchor < 0 || e->anchor >= e->nrows) e->anchor = ov >= 0 ? ov : v; mk_range(e, e->anchor, v); }
		else { mk_range(e, v, v); e->anchor = v; }
		e->value = v;
		if (ov == v && !memcmp(old, e->mk, (uint32_t)nb)) { redraw(u, i); return 0; }
	}
	if (LISTLIKE(e)) list_show(e); else grid_show(e);
	redraw(u, i);
	return act(a, i, MV_UI_CHANGE, v);
}
static int sel_all(mv_ui_t *u, struct el *e, int on)   /* all rows selected / none: 1 if the set changed */
{
	if (!MULTI(e)) return 0;
	int32_t was = mk_count(e);
	if (on) mk_range(e, 0, e->nrows - 1); else mk_range(e, -1, -1);
	redraw(u, (int)(e - u->e));
	return was != (on ? e->nrows : 0);
}

/* a key for the focused element: 1 with an action in a, 0 taken, -1 not its */
static int num_step(mv_ui_t *u, struct el *e, int32_t d, struct mv_ui_act *a);
static int sld_set(mv_ui_t *u, struct el *e, int32_t v, struct mv_ui_act *a)   /* OS-API 63: a new value drawn, CHANGE */
{
	v = clampv(e, v);
	if (v == e->value) return 0;
	e->value = v;
	int i = (int)(e - u->e);
	redraw(u, i);
	return act(a, i, MV_UI_CHANGE, v);
}
static int32_t sld_step(const struct el *e) { int32_t s = (e->max - e->min) / 20; return s > 0 ? s : 1; }
static int key_el(mv_ui_t *u, struct el *e, uint32_t k, uint32_t mods, struct mv_ui_act *a)
{
	int i = (int)(e - u->e), shift = (mods & MV_MOD_SHIFT) != 0;
	switch (e->kind) {
	case MV_UI_BUTTON:
		if (k == K_SPACE) return act(a, i, MV_UI_PRESS, 0);
		return -1;
	case MV_UI_SLIDER:                      /* OS-API 63: ← ↓ less, → ↑ more by 1/20, Home / End */
		if (k == K_LEFT || k == K_DOWN) return sld_set(u, e, e->value - sld_step(e), a);
		if (k == K_RIGHT || k == K_UP) return sld_set(u, e, e->value + sld_step(e), a);
		if (k == K_HOME) return sld_set(u, e, e->min, a);
		if (k == K_END) return sld_set(u, e, e->max, a);
		return -1;
	case MV_UI_CHECK:
		if (k != K_SPACE) return -1;
		e->value = !e->value; redraw(u, i);
		return act(a, i, MV_UI_CHANGE, e->value);
	case MV_UI_RADIO: {
		if (k == K_SPACE && !e->value) { radio_on(u, i); redraw(u, i); return act(a, i, MV_UI_CHANGE, 1); }
		if (k != K_UP && k != K_DOWN && k != K_LEFT && k != K_RIGHT) return k == K_SPACE ? 0 : -1;
		int back = k == K_UP || k == K_LEFT;
		for (int s = 1; s < u->n; s++) {    /* the next of its group */
			int j = back ? (i - s + u->n) % u->n : (i + s) % u->n;
			struct el *o = &u->e[j];
			if (o->kind == MV_UI_RADIO && o->group == e->group && e->group && focusable(u, o)) {
				radio_on(u, j); set_focus(u, j); redraw(u, j);
				return act(a, j, MV_UI_CHANGE, 1);
			}
		}
		return 0;
	}
	case MV_UI_LIST:
	case MV_UI_TABLE: {
		int32_t v = e->value, rows = list_rows(e);
		if (k == K_UP) v = v > 0 ? v - 1 : 0;
		else if (k == K_DOWN) v = v + 1 < e->nrows ? v + 1 : e->nrows - 1;
		else if (k == K_HOME) v = 0;
		else if (k == K_END) v = e->nrows - 1;
		else if (k == K_PGUP) v = v - rows + 1 > 0 ? v - rows + 1 : 0;
		else if (k == K_PGDN) v = v + rows - 1 < e->nrows ? v + rows - 1 : e->nrows - 1;
		else if (k == K_ENTER && e->value >= 0) return act(a, i, MV_UI_ENTER, e->value);
		else if (k == K_SPACE && (mods & MV_MOD_CTRL) && MULTI(e)) return sel_to(u, e, e->value, SEL_TOGGLE, a);
		else if (k == K_A && (mods & MV_MOD_CTRL) && MULTI(e)) return sel_all(u, e, 1) ? act(a, i, MV_UI_CHANGE, e->value) : 0;
		else return -1;
		if (v < 0 && e->nrows) v = 0;
		return sel_to(u, e, v, mods, a);
	}
	case MV_UI_GRID: {
		struct gg g;
		grid_geo(e, &g);
		int32_t v = e->value, n = e->nrows, pg = g.cols * g.vis;
		if (k == K_LEFT) v = v > 0 ? v - 1 : 0;
		else if (k == K_RIGHT) v = v + 1 < n ? v + 1 : n - 1;
		else if (k == K_UP) v = v < 0 ? 0 : v >= g.cols ? v - g.cols : v;
		else if (k == K_DOWN) v = v < 0 ? 0 : v + g.cols < n ? v + g.cols : v;
		else if (k == K_HOME) v = 0;
		else if (k == K_END) v = n - 1;
		else if (k == K_PGUP) v = v < 0 ? 0 : v >= pg ? v - pg : v % g.cols;
		else if (k == K_PGDN) { if (v < 0) v = 0; while (v + g.cols < n && pg > 0) { v += g.cols; pg -= g.cols; } }
		else if (k == K_ENTER && e->value >= 0) return act(a, i, MV_UI_ENTER, e->value);
		else if (k == K_SPACE && (mods & MV_MOD_CTRL) && MULTI(e)) return sel_to(u, e, e->value, SEL_TOGGLE, a);
		else if (k == K_A && (mods & MV_MOD_CTRL) && MULTI(e)) return sel_all(u, e, 1) ? act(a, i, MV_UI_CHANGE, e->value) : 0;
		else return -1;
		return sel_to(u, e, v, mods, a);
	}
	case MV_UI_TABS: {
		int32_t v = e->value;
		if (k == K_LEFT && v > 0) v--;
		else if (k == K_RIGHT && v + 1 < e->nrows) v++;
		else return k == K_LEFT || k == K_RIGHT ? 0 : -1;
		e->value = v; mv_ui_draw(u);
		return act(a, i, MV_UI_CHANGE, v);
	}
	case MV_UI_DROP:
		if (k != K_SPACE && k != K_DOWN && k != K_ENTER) return -1;
		{
			int32_t n = e->nrows < 64 ? e->nrows : 64;
			struct mv_menu_item *m = n ? zalloc((uint32_t)n * sizeof *m) : 0;
			if (!m) return 0;
			for (int32_t r = 0; r < n; r++) {
				m[r].text = e->rows[r]; m[r].id = (uint32_t)r + 1; m[r].level = 1;   /* a context menu's items */
				m[r].flags = r == e->value ? MV_MENU_CHECKED : 0;
			}
			if (mv_menu_popup(u->win, m, (uint32_t)n, e->x, e->y + e->h) == 0) { u->drop = i; redraw(u, i); }
			mv_free(m);
		}
		return 0;
	case MV_UI_NUMBER:
		if (e->flags & MV_UI_OFF) return -1;
		if (k == K_UP || k == K_DOWN) return num_step(u, e, k == K_UP ? 1 : -1, a);
		if (k == K_PGUP || k == K_PGDN) return num_step(u, e, k == K_PGUP ? 10 : -10, a);
		/* fall through */
		__attribute__((fallthrough));
	case MV_UI_FIELD: {
		if (e->flags & MV_UI_OFF) return -1;
		int32_t len = (int32_t)strlen(e->text), c = e->cur, ch = 0;
		if (k == K_LEFT) c = !shift && e->anchor != e->cur ? (e->cur < e->anchor ? e->cur : e->anchor) : prev_char(e->text, c);
		else if (k == K_RIGHT) c = !shift && e->anchor != e->cur ? (e->cur > e->anchor ? e->cur : e->anchor) : next_char(e->text, c);
		else if (k == K_HOME) c = 0;
		else if (k == K_END) c = len;
		else if (k == K_BS || k == K_DEL) {
			keep_undo(e);
			if (!sel_cut(e)) {
				int32_t b = k == K_BS ? prev_char(e->text, e->cur) : e->cur, f = k == K_BS ? e->cur : next_char(e->text, e->cur);
				if (b == f) return 0;
				memmove(e->text + b, e->text + f, strlen(e->text + f) + 1);
				e->cur = e->anchor = b;
			}
			ch = 1;
		} else return -1;
		if (!ch) { e->cur = c; if (!shift) e->anchor = c; }
		if (e->kind == MV_UI_FIELD) field_scroll(u, e);
		redraw(u, i);
		if (e->kind == MV_UI_NUMBER) return !ch ? 0 : num_parse(e) ? act(a, i, MV_UI_CHANGE, e->value) : act(a, i, MV_UI_EDIT, 0);
		return ch ? act(a, i, MV_UI_EDIT, 0) : 0;
	}
	}
	return -1;
}

static void bar_press(mv_ui_t *u, struct el *e, int32_t x, int32_t y, struct mv_ui_act *a, int *r);
/* a number field stepped (▲▼, the keys, the wheel): clamped, its text again all selected; MV_UI_CHANGE if it changed */
static int num_step(mv_ui_t *u, struct el *e, int32_t d, struct mv_ui_act *a)
{
	int64_t w = (int64_t)e->value + d;
	int32_t v = num_clamp(e, w < INT32_MIN ? INT32_MIN : w > INT32_MAX ? INT32_MAX : (int32_t)w);
	int ch = v != e->value;
	e->value = v;
	num_text(e);
	if (u->focus == (int)(e - u->e)) e->anchor = 0;
	redraw(u, (int)(e - u->e));
	return ch ? act(a, (int)(e - u->e), MV_UI_CHANGE, v) : 0;
}
/* OS-API 61 п: the right button on a list / table / grid: the row (cell) under it selected, the empty place: none;
 * MV_UI_CONTEXT at the pointer. Its scroll bar, a table's titles: nothing. */
static int ctx_click(mv_ui_t *u, int i, int32_t x, int32_t y, struct mv_ui_act *a)
{
	struct el *e = &u->e[i];
	int32_t row = -1;
	if (e->kind == MV_UI_GRID) {
		struct gg g;
		struct bar b;
		if (get_bar(e, &b) && x >= b.x) return 0;
		grid_geo(e, &g);
		int32_t dx = x - g.ox, dy = y - g.oy, c = dx / g.cw;
		if (dx >= 0 && dy >= 0 && c < g.cols && dx % g.cw >= 2 && dx % g.cw < g.cw - 2 && dy % g.ch < g.sel) {
			row = (e->top + dy / g.ch) * g.cols + c;
			if (row >= e->nrows) row = -1;
		}
	} else {
		if (list_bar(e) && x >= e->x + e->w - 1 - SB && y >= row0(e)) return 0;
		if (y < row0(e)) return 0;
		row = e->top + (y - row0(e)) / ROW(e);
		if (row >= e->nrows) row = -1;
	}
	if (focusable(u, e)) set_focus(u, i);
	e->last_row = -1;
	if (MULTI(e)) {                         /* OS-API 61 с: on a selected row the set stays (the menu is for all of it) */
		if (row < 0 || !marked(e, row)) { mk_range(e, row, row); e->anchor = row; }
		e->value = row; redraw(u, i);
	} else if (row != e->value) { e->value = row; redraw(u, i); }
	return act_at(a, i, MV_UI_CONTEXT, row, x, y);
}
static int ctx_key(mv_ui_t *u, int i, struct mv_ui_act *a)   /* Menu, Shift+F10: under the selected row (cell), else the top */
{
	struct el *e = &u->e[i];
	int32_t v = e->value, x = e->x + 24, y = e->y + 24;
	if (e->kind == MV_UI_GRID) {
		struct gg g;
		grid_geo(e, &g);
		if (v >= 0 && v < e->nrows && v / g.cols >= e->top && v / g.cols < e->top + g.vis) {
			x = g.ox + (v % g.cols) * g.cw + g.cw / 2;
			y = g.oy + (v / g.cols - e->top) * g.ch + g.sel;
		}
	} else if (v >= 0 && v >= e->top && v < e->top + list_rows(e)) y = row0(e) + (v - e->top + 1) * ROW(e);
	else y = row0(e) + 4;
	return act_at(a, i, MV_UI_CONTEXT, v, x, y);
}
static void list_click(mv_ui_t *u, struct el *e, int32_t x, int32_t y, uint32_t ms, uint32_t mods, struct mv_ui_act *a, int *r)
{
	int i = (int)(e - u->e);
	if (list_bar(e) && x >= e->x + e->w - 1 - SB && y >= row0(e)) { bar_press(u, e, x, y, a, r); return; }   /* its scroll bar */
	if (e->kind == MV_UI_TABLE && y < row0(e)) {      /* a column's title: MV_UI_SORT, down if it was up */
		int32_t cx[9], n = columns(e, e->w - 2 - (list_bar(e) ? SB : 0), cx);
		for (int32_t k = 0; k < n && k < e->ncols; k++)
			if (x >= e->x + 1 + cx[k] && x < e->x + 1 + cx[k + 1]) { *r = act(a, i, MV_UI_SORT, k | ((e->cols[k].flags & MV_UI_COL_UP) ? 0x100 : 0)); return; }
		return;
	}
	int32_t row = e->top + (y - row0(e)) / ROW(e);
	if (y < row0(e) || row >= e->nrows) return;
	if (MULTI(e) && (mods & (MV_MOD_CTRL | MV_MOD_SHIFT))) { e->last_row = -1; *r = sel_to(u, e, row, mods & MV_MOD_CTRL ? SEL_TOGGLE : MV_MOD_SHIFT, a); return; }
	if (row == e->last_row && ms - e->last_ms < DCLICK) { e->last_row = -1; *r = act(a, i, MV_UI_ENTER, row); return; }
	e->last_row = row; e->last_ms = ms;
	*r = sel_to(u, e, row, 0, a);
}
static void side_click(mv_ui_t *u, struct el *e, int32_t y, struct mv_ui_act *a, int *r)
{
	int32_t yy = e->y + 4;
	for (int32_t k = 0; k < e->nrows; k++) {
		int32_t rh = side_rh(e, k);
		if (y >= yy && y < yy + rh) {
			if (!side_off(e, k) && k != e->value) { e->value = k; redraw(u, (int)(e - u->e)); *r = act(a, (int)(e - u->e), MV_UI_CHANGE, k); }
			return;
		}
		yy += rh;
	}
}
static void grid_click(mv_ui_t *u, struct el *e, int32_t x, int32_t y, uint32_t ms, uint32_t mods, struct mv_ui_act *a, int *r)
{
	int i = (int)(e - u->e);
	struct gg g;
	struct bar b;
	if (get_bar(e, &b) && x >= b.x) { bar_press(u, e, x, y, a, r); return; }   /* its scroll bar */
	grid_geo(e, &g);
	int32_t dx = x - g.ox, dy = y - g.oy, c = dx / g.cw, row = dy / g.ch;
	if (dx < 0 || dy < 0 || c >= g.cols || dx % g.cw < 2 || dx % g.cw >= g.cw - 2 || dy % g.ch >= g.sel) return;   /* between the cells */
	int32_t k = (e->top + row) * g.cols + c;
	if (k >= e->nrows) return;
	if (MULTI(e) && (mods & (MV_MOD_CTRL | MV_MOD_SHIFT))) { e->last_row = -1; *r = sel_to(u, e, k, mods & MV_MOD_CTRL ? SEL_TOGGLE : MV_MOD_SHIFT, a); return; }
	if (k == e->last_row && ms - e->last_ms < DCLICK) { e->last_row = -1; *r = act(a, i, MV_UI_ENTER, k); return; }
	e->last_row = k; e->last_ms = ms;
	*r = sel_to(u, e, k, 0, a);
}
/* the bar's value set: a list's first row, or the element's value (an action) */
static int bar_set(mv_ui_t *u, struct el *e, int32_t v, struct mv_ui_act *a)
{
	struct bar b;
	if (!get_bar(e, &b)) return 0;
	v = v < 0 ? 0 : v > b.max ? b.max : v;
	int i = (int)(e - u->e);
	if (LISTLIKE(e) || e->kind == MV_UI_GRID) { if (v != e->top) { e->top = v; redraw(u, i); } return 0; }
	if (v == e->value) return 0;
	e->value = v; redraw(u, i);
	return act(a, i, MV_UI_CHANGE, v);
}
static int32_t thumb_value(struct el *e, int32_t x, int32_t y, int32_t d)
{
	struct bar b;
	int32_t pos, sz;
	if (!get_bar(e, &b)) return 0;
	bar_thumb(&b, &pos, &sz);
	int32_t room = (b.vert ? b.h : b.w) - 2 * SB - 4 - sz, o = (b.vert ? y - b.y : x - b.x) - d - SB - 2;
	if (room <= 0) return 0;
	return (o * b.max + room / 2) / room;
}
static void bar_press(mv_ui_t *u, struct el *e, int32_t x, int32_t y, struct mv_ui_act *a, int *r)
{
	struct bar b;
	int32_t pos, sz;
	int i = (int)(e - u->e), part;
	if (!get_bar(e, &b)) return;
	bar_thumb(&b, &pos, &sz);
	part = bar_part(&b, x, y);
	if (part == 3) { u->thumb = i; u->thumb_d = (b.vert ? y - b.y : x - b.x) - SB - 2 - pos; return; }
	if (part <= 2) {                        /* an arrow: a step now, again while held (mv_ui_timeout) */
		u->ar_pr = i; u->ar_pp = part; u->ar_hv = i; u->ar_hp = part;
		u->ar_due = mv_time_us() + REP_FIRST;
		redraw(u, i);
		*r = bar_set(u, e, b.value + (part == 1 ? -b.step : b.step), a);
		return;
	}
	*r = bar_set(u, e, b.value + (part == 4 ? -b.pg : b.pg), a);   /* the track: a page */
}
/* the pointer over a bar's arrow: lit (flat B), the element and the part; -1 none */
static void arrow_hover(mv_ui_t *u, int32_t x, int32_t y)
{
	int i = at(u, x, y), part = 0;
	struct bar b;
	const struct el *e = i >= 0 ? &u->e[i] : 0;
	if (e && e->kind == MV_UI_NUMBER) {
		if (!(e->flags & MV_UI_OFF) && x >= e->x + e->w - NB_W) part = y < e->y + 1 + (e->h - 2) / 2 ? 1 : 2;
	} else if (e && !(e->flags & MV_UI_OFF) && get_bar(&u->e[i], &b) && x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
		part = bar_part(&b, x, y);
		if (part > 2) part = 0;
	}
	if (!part) i = -1;
	if (i == u->ar_hv && (i < 0 || part == u->ar_hp)) return;
	int was = u->ar_hv;
	u->ar_hv = i; u->ar_hp = part;
	if (was >= 0) redraw(u, was);
	if (i >= 0 && i != was) redraw(u, i);
}

static uint32_t fd_timeout(mv_ui_t *u);
uint32_t mv_ui_timeout(mv_ui_t *u)
{
	if (!u) return MV_FOREVER;
	uint32_t t = MV_FOREVER;
	if (u->ar_pr >= 0) { int32_t d = (int32_t)(u->ar_due - mv_time_us()); t = d > 0 ? (uint32_t)d : 0; }
	if (u->tip_key >= 0 && !u->tip) { int32_t d = (int32_t)(u->tip_due - mv_time_us()); if (d < 0) d = 0; if ((uint32_t)d < t) t = (uint32_t)d; }
	if (u->fd) { uint32_t f = fd_timeout(u); if (f < t) t = f; }   /* OS-API 70: the file dialog's */
	return t;
}
/* ---------------------------------------------------------------- a cut text's tooltip (OS-API 61 О6.2 (б)) */
#define TIP_US 600000
static void tip_off(mv_ui_t *u)
{
	if (u->tip) { mv_win_close(u->tip); u->tip = 0; }
	u->tip_key = -1;
}
/* the text under (x, y) if it is shown cut: its key (else -1), *s, *len */
static int32_t tip_at(mv_ui_t *u, int32_t x, int32_t y, const char **s, int32_t *len)
{
	int i = at(u, x, y);
	if (i < 0) return -1;
	struct el *e = &u->e[i];
	int32_t ew;
	if (e->kind == MV_UI_BUTTON) {          /* (л): its hint, cut or not */
		if (!e->hint || !e->hint[0]) return -1;
		*s = e->hint; *len = (int32_t)strlen(e->hint);
		return i << 20 | 0xFFFFF;
	}
	if (e->kind == MV_UI_GRID) {
		struct gg g;
		struct bar b;
		if (get_bar(e, &b) && x >= b.x) return -1;
		grid_geo(e, &g);
		int32_t dx = x - g.ox, dy = y - g.oy, c = dx / g.cw, k = (e->top + dy / g.ch) * g.cols + c;
		if (dx < 0 || dy < 0 || c >= g.cols || dx % g.cw < 2 || dx % g.cw >= g.cw - 2 || dy % g.ch >= g.sel || k >= e->nrows) return -1;
		*s = e->rows[k]; *len = (int32_t)strlen(*s);
		int32_t l = *len;
		fit(e->isz && e->isz < 48 ? u->r12 : u->r13, *s, &l, g.tw, &ew);
		return ew ? i << 20 | k << 4 : -1;
	}
	if (e->kind == MV_UI_TABLE) {
		if ((list_bar(e) && x >= e->x + e->w - 1 - SB) || y < row0(e)) return -1;
		int32_t r = e->top + (y - row0(e)) / ROW(e), cx[9], n = columns(e, e->w - 2 - (list_bar(e) ? SB : 0), cx), ic = e->ricon && e->icons;
		if (r >= e->nrows) return -1;
		const char *p = e->rows[r];
		for (int32_t c = 0; c < n && p; c++) {
			const char *t = strchr(p, '\t');
			int32_t l = t ? (int32_t)(t - p) : (int32_t)strlen(p);
			if (x >= e->x + 1 + cx[c] && x < e->x + 1 + cx[c + 1]) {
				int32_t lx = c ? e->x + 1 + cx[c] + 8 : e->x + (ic ? 28 : 8), rx = e->x + 1 + cx[c + 1] - 8, m = l;
				fit(u->r13, p, &m, rx - lx, &ew);
				*s = p; *len = l;
				return ew ? i << 20 | r << 4 | c : -1;
			}
			p = t ? t + 1 : 0;
		}
		return -1;
	}
	if (e->kind == MV_UI_SIDE) {
		int32_t yy = e->y + 4, room = e->x + e->w - 8 - (e->x + 20 + (e->isz ? e->isz : 16));
		for (int32_t k = 0; k < e->nrows; k++) {
			int32_t rh = side_rh(e, k);
			if (y >= yy && y < yy + rh) {
				if (e->rflag && (e->rflag[k] & MV_UI_ROW_HEAD)) return -1;
				int32_t l = (int32_t)strlen(e->rows[k]), m = l, sub = e->rsub && e->rsub[k];
				fit(sub ? u->b13 : u->r13, e->rows[k], &m, room, &ew);
				if (ew) { *s = e->rows[k]; *len = l; return i << 20 | k << 4; }
				if (!sub) return -1;
				l = m = (int32_t)strlen(e->rsub[k]);
				fit(u->r11, e->rsub[k], &m, room, &ew);
				*s = e->rsub[k]; *len = l;
				return ew ? i << 20 | k << 4 | 1 : -1;
			}
			yy += rh;
		}
	}
	return -1;
}
static void tip_move(mv_ui_t *u, int32_t x, int32_t y)
{
	const char *s = 0;
	int32_t len = 0, key = u->active ? tip_at(u, x, y, &s, &len) : -1;
	if (key == u->tip_key) return;
	tip_off(u);
	if (key < 0) return;
	mv_rect_t c;
	if (mv_win_rect(u->win, &c, 0) < 0) return;
	if (len > (int32_t)sizeof u->tip_s - 1) { len = (int32_t)sizeof u->tip_s - 1; while (len && ((uint8_t)s[len] & 0xC0) == 0x80) len--; }
	memcpy(u->tip_s, s, (size_t)len);
	u->tip_key = key; u->tip_len = len;
	u->tip_x = c.x + x; u->tip_y = c.y + y;
	u->tip_due = mv_time_us() + TIP_US;
}
/* a tooltip as the Dock's: 20 high, the text 12 px at 6, 14; under the pointer, on the screen */
static void tip_show(mv_ui_t *u)
{
	int32_t tw = twidth(u->r12, u->tip_s, u->tip_len), w = tw + 12, x = u->tip_x, y = u->tip_y + 20;
	if (w > 800) w = 800;
	if (x + w > 800) x = 800 - w;
	if (x < 0) x = 0;
	if (y + 20 > 600) y = u->tip_y - 26;
	struct mv_win_new wn = { sizeof wn, "", x, y, w, 20, MV_WIN_NOFOCUS | MV_WIN_TOPMOST | MV_WIN_HIDDEN, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *t = mv_win_open(&wn);
	if (!t) { u->tip_key = -1; return; }
	mv_surface_t *s = mv_win_surface(t);
	mv_fill(s, 0, C(UI_TIP));
	mv_fill(s, &(mv_rect_t){ 1, 0, (int16_t)(w - 2), 1 }, C(UI_TIP_LINE));
	mv_fill(s, &(mv_rect_t){ 1, 19, (int16_t)(w - 2), 1 }, C(UI_TIP_LINE));
	mv_fill(s, &(mv_rect_t){ 0, 1, 1, 18 }, C(UI_TIP_LINE));
	mv_fill(s, &(mv_rect_t){ (int16_t)(w - 1), 1, 1, 18 }, C(UI_TIP_LINE));
	if (u->r12) mv_text(s, u->r12, 6, 14, u->tip_s, u->tip_len, C(UI_TIP_TEXT));
	mv_win_update(t, 0);
	mv_win_show(t, 1);
	u->tip = t;
}
/* a tick (mv_ui_event with no event): the held arrow repeats while the pointer is on it */
static int fd_tick(mv_ui_t *u, struct mv_ui_act *a);
static int tick(mv_ui_t *u, struct mv_ui_act *a)
{
	if (u->fd && fd_tick(u, a)) return 1;   /* OS-API 70: the file dialog's held arrows, tooltips */
	if (u->tip_key >= 0 && !u->tip && (int32_t)(mv_time_us() - u->tip_due) >= 0) tip_show(u);
	if (u->ar_pr < 0 || (int32_t)(mv_time_us() - u->ar_due) < 0) return 0;
	u->ar_due = mv_time_us() + REP_NEXT;
	if (u->ar_hv != u->ar_pr || u->ar_hp != u->ar_pp) return 0;
	struct el *e = &u->e[u->ar_pr];
	struct bar b;
	if (e->kind == MV_UI_NUMBER) return num_step(u, e, u->ar_pp == 1 ? 1 : -1, a);
	if (!get_bar(e, &b)) return 0;
	return bar_set(u, e, b.value + (u->ar_pp == 1 ? -b.step : b.step), a);
}

static int alert_event(mv_ui_t *u, const struct mv_event *ev, struct mv_ui_act *a);
static int fd_owns(struct fdlg *d, mv_win_t *w);
static int file_event(mv_ui_t *u, const struct mv_event *ev, struct mv_ui_act *a);

int32_t mv_ui_event(mv_ui_t *u, const struct mv_event *ev, struct mv_ui_act *a)
{
	if (!u) return 0;
	if (!ev) return tick(u, a);
	if (u->tip && ev->win == u->tip) return 0;
	if (ev->win != u->win) return u->fd && fd_owns(u->fd, ev->win) ? file_event(u, ev, a) : alert_event(u, ev, a);
	if (ev->type != MV_EV_MOUSE_MOVE && ev->type != MV_EV_ENTER) tip_off(u);   /* a button, a key, the wheel, leaving: gone */
	int r = 0;
	switch (ev->type) {
	case MV_EV_RESIZE:
		u->ww = ev->w; u->wh = ev->h;
		for (int i = 0; i < u->n; i++) place(u, &u->e[i]);
		mv_ui_draw(u);
		return 0;
	case MV_EV_FOCUS_IN:
	case MV_EV_FOCUS_OUT:
		u->active = ev->type == MV_EV_FOCUS_IN;
		if (u->focus >= 0) redraw(u, u->focus);
		for (int i = 0; i < u->n; i++) if (u->e[i].kind == MV_UI_SIDE && i != u->focus) redraw(u, i);   /* its choice: blue only while active */
		return 0;
	case MV_EV_MENU:
		if (u->drop < 0) return 0;          /* the program's own menu */
		{
			int i = u->drop;
			struct el *e = &u->e[i];
			u->drop = -1;
			if (ev->key >= 1 && (int32_t)ev->key <= e->nrows && (int32_t)ev->key - 1 != e->value) {
				e->value = (int32_t)ev->key - 1;
				r = act(a, i, MV_UI_CHANGE, e->value);
			}
			redraw(u, i);
			return r ? r : 0;
		}
	case MV_EV_LEAVE:
		if (u->hover >= 0) { u->e[u->hover].hover = 0; redraw(u, u->hover); u->hover = -1; }
		if (u->ar_hv >= 0) { int w = u->ar_hv; u->ar_hv = -1; redraw(u, w); }
		return 0;
	case MV_EV_MOUSE_MOVE: {
		if (u->thumb >= 0) {
			struct el *e = &u->e[u->thumb];
			return bar_set(u, e, thumb_value(e, ev->x, ev->y, u->thumb_d), a);
		}
		if (u->slide >= 0) {
			struct el *e = &u->e[u->slide];
			return sld_set(u, e, sld_value(e, ev->x, ev->y), a);
		}
		if (u->sel_drag >= 0) {
			struct el *e = &u->e[u->sel_drag];
			int32_t c = field_hit(u, e, ev->x);
			if (c != e->cur) { e->cur = c; field_scroll(u, e); redraw(u, u->sel_drag); }
			return 0;
		}
		arrow_hover(u, ev->x, ev->y);
		if (u->ar_pr >= 0) return 0;           /* an arrow held: only it lit */
		tip_move(u, ev->x, ev->y);
		int i = at(u, ev->x, ev->y);
		if (i >= 0 && (u->e[i].kind != MV_UI_BUTTON || (u->e[i].flags & MV_UI_OFF))) i = -1;
		if (i != u->hover) {
			if (u->hover >= 0) { u->e[u->hover].hover = 0; redraw(u, u->hover); }
			u->hover = i;
			if (i >= 0) { u->e[i].hover = 1; redraw(u, i); }
		}
		return 0;
	}
	case MV_EV_BUTTON_DOWN: {
		if (ev->button == 2) {          /* OS-API 61 п */
			int i = at(u, ev->x, ev->y);
			if (i < 0 || (u->e[i].flags & MV_UI_OFF) || !(LISTLIKE(&u->e[i]) || u->e[i].kind == MV_UI_GRID)) return 0;
			return ctx_click(u, i, ev->x, ev->y, a);
		}
		if (ev->button != 1) return 0;
		int i = at(u, ev->x, ev->y);
		if (i < 0 || (u->e[i].flags & MV_UI_OFF)) return 0;
		struct el *e = &u->e[i];
		int32_t hit = TEXTUAL(e) ? field_hit(u, e, ev->x) : 0;   /* by the text as shown, before the focus moves it */
		if (focusable(u, e)) set_focus(u, i);   /* a field: the place clicked below, not all selected */
		switch (e->kind) {
		case MV_UI_BUTTON: e->pressed = 1; e->hover = 1; u->press = i; u->hover = i; redraw(u, i); break;
		case MV_UI_CHECK: e->value = !e->value; redraw(u, i); r = act(a, i, MV_UI_CHANGE, e->value); break;
		case MV_UI_RADIO: if (!e->value) { radio_on(u, i); redraw(u, i); r = act(a, i, MV_UI_CHANGE, 1); } break;
		case MV_UI_LIST: case MV_UI_TABLE: list_click(u, e, ev->x, ev->y, ev->time_ms, ev->mods, a, &r); break;
		case MV_UI_SIDE: side_click(u, e, ev->y, a, &r); break;
		case MV_UI_GRID: grid_click(u, e, ev->x, ev->y, ev->time_ms, ev->mods, a, &r); break;
		case MV_UI_SCROLL: bar_press(u, e, ev->x, ev->y, a, &r); break;
		case MV_UI_SLIDER: u->slide = i; r = sld_set(u, e, sld_value(e, ev->x, ev->y), a); break;   /* there at once, then dragged */
		case MV_UI_DROP: key_el(u, e, K_SPACE, 0, a); break;
		case MV_UI_NUMBER:
			if (ev->x >= e->x + e->w - NB_W) {   /* ▲▼: a step now, again while held (mv_ui_timeout) */
				int part = ev->y < e->y + 1 + (e->h - 2) / 2 ? 1 : 2;
				u->ar_pr = i; u->ar_pp = part; u->ar_hv = i; u->ar_hp = part;
				u->ar_due = mv_time_us() + REP_FIRST;
				r = num_step(u, e, part == 1 ? 1 : -1, a);
				break;
			}
			__attribute__((fallthrough));   /* the text */
		case MV_UI_FIELD:
			e->cur = hit;
			if (!(ev->mods & MV_MOD_SHIFT)) e->anchor = e->cur;
			u->sel_drag = i;
			field_scroll(u, e);
			redraw(u, i);
			break;
		case MV_UI_TABS: {
			int32_t xx = e->x;
			for (int32_t k = 0; k < e->nrows; k++) {
				int32_t tw = twidth(k == e->value ? u->b13 : u->r13, e->rows[k], -1) + 24;
				if (ev->x >= xx && ev->x < xx + tw) {
					if (k != e->value) { e->value = k; mv_ui_draw(u); r = act(a, i, MV_UI_CHANGE, k); }
					break;
				}
				xx += tw + 2;
			}
			break;
		}
		}
		return r;
	}
	case MV_EV_BUTTON_UP:
		if (ev->button != 1) return 0;
		u->thumb = -1; u->sel_drag = -1; u->slide = -1;
		if (u->ar_pr >= 0) { int w = u->ar_pr; u->ar_pr = -1; redraw(u, w); }
		if (u->press >= 0) {
			int i = u->press;
			struct el *e = &u->e[i];
			u->press = -1;
			int in = at(u, ev->x, ev->y) == i;
			e->pressed = 0; e->hover = (uint8_t)in;
			if (!in && u->hover == i) u->hover = -1;
			redraw(u, i);
			if (in) return act(a, i, MV_UI_PRESS, 0);
		}
		return 0;
	case MV_EV_WHEEL: {
		int i = at(u, ev->x, ev->y);
		if (i < 0) return 0;
		struct el *e = &u->e[i];
		struct bar b;
		if (e->kind == MV_UI_NUMBER && !(e->flags & MV_UI_OFF)) return num_step(u, e, ev->dy, a);   /* up: more */
		if (e->kind == MV_UI_SLIDER && !(e->flags & MV_UI_OFF)) return sld_set(u, e, e->value + ev->dy * sld_step(e), a);
		if (e->flags & MV_UI_OFF || !get_bar(e, &b)) return 0;
		return bar_set(u, e, b.value - ev->dy * (LISTLIKE(e) ? 3 : b.pg > 3 ? b.pg / 4 : 1), a);
	}
	case MV_EV_CHAR: {
		if (u->focus < 0) return 0;
		struct el *e = &u->e[u->focus];
		if (!TEXTUAL(e) || (e->flags & MV_UI_OFF) || ev->ch < 0x20 || (ev->mods & (MV_MOD_CTRL | MV_MOD_GUI))) return 0;
		if (e->kind == MV_UI_NUMBER) {  /* digits, '-' first when min < 0; no more than max's digits; refused: the text as it was */
			char was[16];
			int32_t wc = e->cur, wa = e->anchor;
			memcpy(was, e->text, sizeof was);
			sel_cut(e);
			int32_t len = (int32_t)strlen(e->text), digs = len - (e->text[0] == '-');
			int ok = (ev->ch >= '0' && ev->ch <= '9' && digs < num_digits(e) && !(e->cur == 0 && e->text[0] == '-')) ||
			         (ev->ch == '-' && e->min < 0 && e->cur == 0 && e->text[0] != '-');
			if (!ok) { memcpy(e->text, was, sizeof was); e->cur = wc; e->anchor = wa; return 0; }
			memmove(e->text + e->cur + 1, e->text + e->cur, (size_t)(len - e->cur + 1));
			e->text[e->cur++] = (char)ev->ch;
			e->anchor = e->cur;
			redraw(u, u->focus);
			return num_parse(e) ? act(a, u->focus, MV_UI_CHANGE, e->value) : act(a, u->focus, MV_UI_EDIT, 0);   /* EDIT: typed, not a value yet */
		}
		char b[4];
		uint32_t c = ev->ch;
		int32_t n = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
		if (n == 1) b[0] = (char)c;
		else if (n == 2) { b[0] = (char)(0xC0 | c >> 6); b[1] = (char)(0x80 | (c & 63)); }
		else if (n == 3) { b[0] = (char)(0xE0 | c >> 12); b[1] = (char)(0x80 | (c >> 6 & 63)); b[2] = (char)(0x80 | (c & 63)); }
		else { b[0] = (char)(0xF0 | c >> 18); b[1] = (char)(0x80 | (c >> 12 & 63)); b[2] = (char)(0x80 | (c >> 6 & 63)); b[3] = (char)(0x80 | (c & 63)); }
		keep_undo(e);
		if (!insert(e, b, n)) return 0;
		field_scroll(u, e);
		redraw(u, u->focus);
		return act(a, u->focus, MV_UI_EDIT, 0);
	}
	case MV_EV_KEY_DOWN: {
		uint32_t k = ev->key;
		if ((ev->mods & MV_MOD_CTRL) && !(ev->mods & (MV_MOD_ALT | MV_MOD_GUI)) && u->focus >= 0 && MULTI(&u->e[u->focus]) &&
		    (k == K_UP || k == K_DOWN || k == K_LEFT || k == K_RIGHT || k == K_HOME || k == K_END || k == K_PGUP || k == K_PGDN || k == K_SPACE || k == K_A))
			return key_el(u, &u->e[u->focus], k, ev->mods, a) > 0;   /* OS-API 61 с: the cursor alone, Ctrl+Space, Ctrl+A */
		if (ev->mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI)) return 0;
		if (k == K_TAB) { next_focus(u, (ev->mods & MV_MOD_SHIFT) != 0); return 0; }
		if (u->focus >= 0 && (k == K_MENU || (k == K_F10 && (ev->mods & MV_MOD_SHIFT))) &&
		    (LISTLIKE(&u->e[u->focus]) || u->e[u->focus].kind == MV_UI_GRID)) return ctx_key(u, u->focus, a);   /* OS-API 61 п */
		if (u->focus >= 0) {
			int x = key_el(u, &u->e[u->focus], k, ev->mods, a);
			if (x >= 0) return x;
		}
		if (k == K_ENTER && u->focus >= 0 && u->e[u->focus].kind == MV_UI_NUMBER) { num_text(&u->e[u->focus]); u->e[u->focus].anchor = 0; redraw(u, u->focus); }   /* as its value again */
		if (k == K_ENTER || k == K_ESC) {
			int i = find_flag(u, k == K_ENTER ? MV_UI_DEFAULT : MV_UI_CANCEL);
			if (i >= 0) return act(a, i, MV_UI_PRESS, 0);
			if (k == K_ENTER && u->focus >= 0 && u->e[u->focus].kind == MV_UI_FIELD) return act(a, u->focus, MV_UI_ENTER, 0);
		}
		return 0;
	}
	}
	return 0;
}

/* ---------------------------------------------------------------- alerts */

#define AW 300                          /* the sketch's: 300 x 130 content + its frame; 400 with 3 buttons (o6-files-dlg.png C) */
static void alert_close(mv_ui_t *u, int k)
{
	struct alert *al = &u->al[k];
	if (al->u) mv_ui_free(al->u);
	if (al->win) mv_win_close(al->win);
	*al = (struct alert){ 0 };
}

static void alert_sign(mv_ui_t *u)
{
	mark(u, 16, 15, M_ALERT, 28, C(UI_ALERT));
	text(u, mv_font_open(0, 13, MV_FONT_BOLD), 28, 34, "!", -1, C(UI_WHITE));
}
static int32_t alert_open(mv_ui_t *u, const char *title, const char *msg, const char *check, const char *const *buttons, uint32_t n)
{
	if (!u || !msg || !buttons || !n || n > 3) return MV_EINVAL;
	int k;
	for (k = 0; k < AMAX && u->al[k].win; k++) ;
	if (k == AMAX) return MV_EBUSY;
	int32_t aw = n > 2 ? 400 : AW;          /* three buttons of 90 + 10 do not fit 300 */
	/* the text in lines of at most aw - 72 pixels (228), at most 4 */
	const char *line[4];
	int32_t len[4], nl = 0;
	const char *p = msg;
	while (*p && nl < 4) {
		int32_t rest = (int32_t)strlen(p), fit = u->r13 ? mv_text_fit(u->r13, p, rest, aw - 72) : rest;
		const char *nlp = memchr(p, '\n', (size_t)rest);
		if (nlp && nlp - p <= fit) fit = (int32_t)(nlp - p);
		else if (fit < rest) { int32_t s = fit; while (s > 0 && p[s] != ' ') s--; if (s > 0) fit = s; }
		line[nl] = p; len[nl++] = fit;
		p += fit;
		while (*p == ' ' || *p == '\n') p++;
	}
	int32_t h = 104 + (nl > 2 ? (nl - 2) * 18 : 0) + (check ? 26 : 0);   /* a check box under the text: 26 more */
	mv_rect_t c;
	mv_win_rect(u->win, &c, 0);
	struct mv_win_new wn = { sizeof wn, title ? title : "", c.x + (c.w - aw) / 2, c.y + (c.h - h) / 2, aw, h,
	                         MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_SHADOW, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *w = mv_win_open(&wn);
	if (!w) return K_PUB->cur->errno_ ? -K_PUB->cur->errno_ : MV_EBUSY;
	mv_ui_t *au = mv_ui_new(w);
	if (!au) { mv_win_close(w); return MV_ENOMEM; }
	for (int32_t j = 0; j < nl; j++) {
		char t[256];
		int32_t m = len[j] < 255 ? len[j] : 255;
		memcpy(t, line[j], (size_t)m); t[m] = 0;
		struct mv_ui_item it = { sizeof it, MV_UI_LABEL, 0, 56, (int16_t)(14 + 18 * j), 0, 16 };
		it.text = t;
		mv_ui_add(au, &it);
	}
	int32_t cid = 0;
	if (check) {                                   /* sketch o6-files-over.png: under the text, off */
		struct mv_ui_item it = { sizeof it, MV_UI_CHECK, 0, 56, (int16_t)(29 + 18 * (nl > 2 ? nl : 2)), (int16_t)(aw - 72), 16 };
		it.text = check;
		cid = mv_ui_add(au, &it);
	}
	for (uint32_t b = 0; b < n; b++) {             /* right to left: the first (the default) on the right */
		struct mv_ui_item it = { sizeof it, MV_UI_BUTTON, (uint16_t)(b == 0 ? MV_UI_DEFAULT : 0) | (b == n - 1 && n > 1 ? MV_UI_CANCEL : 0),
		                         (int16_t)(aw - 14 - 90 - (int32_t)b * 100), (int16_t)(h - 40), 90, 0 };
		it.text = buttons[b];
		mv_ui_add(au, &it);
	}
	u->alerts++;
	u->al[k] = (struct alert){ w, au, 1000 + u->alerts, (int32_t)n, cid > 0 ? cid : 0 };
	mv_ui_draw(au);
	au->s = mv_win_surface(w);
	alert_sign(au);
	mv_win_update(w, 0);
	mv_win_show(w, 2);
	return 1000 + u->alerts;
}
int32_t mv_ui_alert(mv_ui_t *u, const char *title, const char *msg, const char *const *buttons, uint32_t n)
{
	return alert_open(u, title, msg, 0, buttons, n);
}
int32_t mv_ui_alert_check(mv_ui_t *u, const char *title, const char *msg, const char *check, const char *const *buttons, uint32_t n)
{
	return check ? alert_open(u, title, msg, check, buttons, n) : MV_EINVAL;
}

static int alert_event(mv_ui_t *u, const struct mv_event *ev, struct mv_ui_act *a)
{
	for (int k = 0; k < AMAX; k++) {
		struct alert *al = &u->al[k];
		if (!al->win || ev->win != al->win) continue;
		int32_t id = al->id, n = al->n, b = -1;
		struct mv_ui_act x;
		if (ev->type == MV_EV_CLOSE) b = n - 1;
		else if (ev->type == MV_EV_KEY_DOWN && ev->key == K_ESC && !(ev->mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI))) b = n - 1;
		else if (mv_ui_event(al->u, ev, &x) && x.what == MV_UI_PRESS) b = x.id - 1 - (al->u->n - n);
		else {
			if (ev->type == MV_EV_LOOK) { alert_sign(al->u); mv_win_update(al->win, 0); }   /* О27: ui drew over it */
			return 0;
		}
		if (ev->type == MV_EV_RESIZE) return 0;
		if (al->check && mv_ui_get(al->u, al->check) > 0) b |= MV_UI_CHECKED;   /* the check box ticked */
		alert_close(u, k);
		if (a) { a->size = sizeof *a; a->id = id; a->what = MV_UI_ANSWER; a->value = b; }
		return 1;
	}
	return 0;
}

/* ---------------------------------------------------------------- the file dialog (OS-API 70, Б1.2) */
/* «Открыть» / «Сохранить как» (sketch b12-notepad.png F, G): its own window and set like an alert's - the places
 * at the left (as in Files), back / up and the path, the folder as a table (folders first, by name), the name
 * (Save), the type, the buttons. Answered by MV_UI_ANSWER (0 chosen: mv_ui_file_path, 1 cancelled). Its texts:
 * the catalog "ui", opened while it is open. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-const-variable"
#include "../../apps/files/ficons.h"
#pragma GCC diagnostic pop
#define L10N_CAT (d->cat)
#include "l10n.h"

#define FD_W 620                        /* its content: the sketch's 620 x 420 with the frame */
#define FD_H 394
#define FD_SIDE 140
#define FD_MAX 1000                     /* entries of a folder (more: cut) */
#define FD_HIST 8
enum { FK_DIR, FK_PROG, FK_LUA, FK_IMG, FK_DOC, FK_DISK, FK_SD, FK_RAM };   /* ficons.h's order */
enum { FS_DISK = 1, FS_SD2, FS_RAM, FS_DOCS = 5, FS_PROGS, FS_N };
static const char *const fd_place[FS_N] = { [FS_DISK] = "/disk", [FS_SD2] = "/sd2", [FS_RAM] = "/ram",
	[FS_DOCS] = MV_DOCS_DISK, [FS_PROGS] = "/disk/Programs" };
static const char *fd_at(int k) { return k == FS_DOCS ? mv_docs_dir() : fd_place[k]; }   /* О23: the documents may be on SD2 */

struct fent { uint32_t name; uint8_t dir, kind; uint64_t bytes; int64_t mtime; };
#define FD_WATCH 0x7501                 /* Б1.2: mv_dir_watch's message type */
#define FD_POLL 300000
struct fdlg {
	mv_win_t *win;
	mv_ui_t *u;                     /* its set */
	mv_catalog_t *cat;
	mv_surface_t *ic;               /* ficon16: 16 a row */
	int32_t id, save;
	int32_t side, back, up, path, table, name, type, cancel, ok;
	char cur[FPATH_UI];
	char hist[FD_HIST][FPATH_UI];
	int32_t nhist;
	char *types;                    /* a copy of mv_ui_file's: "name\text ext\n..." (0: all files) */
	int32_t ntypes, type_v;
	struct fent *ents;
	int32_t nent;
	char *pool;
	uint32_t pool_n, pool_cap;
	int32_t *shown, nshown;
	int32_t ask;                    /* the "replace?" alert's id, 0: none */
	char want[FPATH_UI];            /* the path it asks about */
	uint32_t last_day;              /* the date's day cached (a folder's files share days) */
	mv_port_t *wp;                  /* Б1.2 (OS-API 71): the folder's changes by other programs */
	int stale;                      /* told: read again when no alert is over it */
	char day[12];
};

static char *fd_put(char *o, const char *s) { while (*s) *o++ = *s++; return o; }
static char *fd_u(char *o, uint32_t v)
{
	char t[10];
	int n = 0;
	do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
	while (n) *o++ = t[--n];
	return o;
}
static char *fd_2(char *o, uint32_t v) { *o++ = (char)('0' + v / 10); *o++ = (char)('0' + v % 10); return o; }
/* as Files' size_text: "N Б", "N КБ", "X,Y МБ" (b: 24 bytes) */
static void fd_size(struct fdlg *d, char *b, uint64_t v)
{
	char *o = b;
	if (v < 1024) o = fd_put(fd_u(o, (uint32_t)v), T(20, "\xC2\xA0" "B"));
	else if (v < 1024 * 1024) o = fd_put(fd_u(o, ((uint32_t)v + 1023) >> 10), T(21, "\xC2\xA0" "KB"));
	else {
		int gb = v >= 1024ull * 1024 * 1024;
		uint32_t t = ((uint32_t)(gb ? v >> 20 : v >> 10) * 10 + 512) >> 10;
		if (t >= 100) o = fd_u(o, (t + 5) / 10);
		else { o = fd_u(o, t / 10); o = fd_put(o, T(22, ".")); *o++ = (char)('0' + t % 10); }
		o = fd_put(o, gb ? T(23, "\xC2\xA0" "GB") : T(24, "\xC2\xA0" "MB"));
	}
	*o = 0;
}
static void fd_date(struct fdlg *d, char *b, int64_t t)   /* "dd.mm.yyyy hh:mm" (b: 17 bytes) */
{
	if (t <= 0 || t > 0xFFFFFFFFll) { b[0] = 0; return; }
	uint32_t s = (uint32_t)t, days = s / 86400, r = s - days * 86400;
	if (days != d->last_day) {
		uint32_t z = days + 719468, era = z / 146097, doe = z - era * 146097;   /* civil from days (H. Hinnant) */
		uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
		uint32_t mp = (5 * doy + 2) / 153, dd = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
		char *o = fd_2(d->day, dd);
		*o++ = '.'; o = fd_2(o, m); *o++ = '.'; o = fd_u(o, yoe + era * 400 + (m <= 2)); *o++ = ' '; *o = 0;
		d->last_day = days;
	}
	char *o = fd_put(b, d->day);
	uint32_t mins = r / 60;
	o = fd_2(o, mins / 60); *o++ = ':'; o = fd_2(o, mins % 60);
	*o = 0;
}
static int fd_lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int fd_icmp(const char *a, const char *b)
{
	for (;; a++, b++) {
		int x = fd_lower((uint8_t)*a), y = fd_lower((uint8_t)*b);
		if (x != y || !x) return x - y;
	}
}
static int fd_ieq(const char *a, const char *b, int32_t n)   /* the first n bytes of a and b the same, any case */
{
	for (int32_t k = 0; k < n; k++) if (fd_lower((uint8_t)a[k]) != fd_lower((uint8_t)b[k])) return 0;
	return 1;
}
static int fd_kind(const char *name, int dir)
{
	if (dir) return FK_DIR;
	const char *e = strrchr(name, '.');
	if (!e) return FK_DOC;
	e++;
	if (!fd_icmp(e, "mvx")) return FK_PROG;
	if (!fd_icmp(e, "lua") || !fd_icmp(e, "bas")) return FK_LUA;   /* О10.5: BASIC as a script */
	if (!fd_icmp(e, "png") || !fd_icmp(e, "bmp") || !fd_icmp(e, "jpg") || !fd_icmp(e, "jpeg") || !fd_icmp(e, "gif")) return FK_IMG;
	return FK_DOC;
}
/* the k-th type's line: its name (n bytes) and extensions (*ext, e bytes: "txt md", "*") */
static int fd_type(const struct fdlg *d, int32_t k, const char **ext, int32_t *e)
{
	const char *p = d->types;
	for (; p && k > 0; k--) { p = strchr(p, '\n'); if (p) p++; }
	if (!p || !*p) return 0;
	const char *nl = strchr(p, '\n'), *tab = strchr(p, '\t');
	if (!nl) nl = p + strlen(p);
	if (!tab || tab > nl) { *ext = "*"; *e = 1; return 1; }
	*ext = tab + 1; *e = (int32_t)(nl - tab - 1);
	return 1;
}
static int fd_match(const struct fdlg *d, const char *name)   /* shown by the type chosen */
{
	const char *ext;
	int32_t n;
	if (!fd_type(d, d->type_v, &ext, &n)) return 1;
	const char *dot = strrchr(name, '.');
	for (int32_t k = 0; k < n;) {
		while (k < n && ext[k] == ' ') k++;
		int32_t s = k;
		while (k < n && ext[k] != ' ') k++;
		if (k - s == 1 && ext[s] == '*') return 1;
		if (dot && k > s && (int32_t)strlen(dot + 1) == k - s && fd_ieq(dot + 1, ext + s, k - s)) return 1;
	}
	return 0;
}
static void fd_join(char *o, const char *dir, const char *name)
{
	size_t l = strlen(dir);
	if (l > FPATH_UI - 2) l = FPATH_UI - 2;
	memcpy(o, dir, l);
	if (l && o[l - 1] != '/') o[l++] = '/';
	size_t m = strlen(name);
	if (l + m > FPATH_UI - 1) m = FPATH_UI - 1 - l;
	memcpy(o + l, name, m);
	o[l + m] = 0;
}
static int fd_is_dir(const char *p)
{
	struct mv_stat st = { sizeof st };
	return mv_stat(p, &st) == 0 && (st.mode & MV_S_IFMT) == MV_S_IFDIR;
}
static int fd_exists(const char *p)
{
	struct mv_stat st = { sizeof st };
	return mv_stat(p, &st) == 0;
}

/* the folder read: 0 or MV_E* (the old listing kept) */
static int32_t fd_read(struct fdlg *d, const char *path)
{
	int32_t dd = mv_opendir(path);
	if (dd < 0) return dd;
	if (!d->ents) d->ents = zalloc(FD_MAX * sizeof *d->ents);
	if (!d->shown) d->shown = zalloc(2 * FD_MAX * sizeof *d->shown);   /* the second half: the sort's */
	if (!d->ents || !d->shown) { mv_close(dd); return MV_ENOMEM; }
	struct mv_dirent *de = zalloc(sizeof *de);
	if (!de) { mv_close(dd); return MV_ENOMEM; }
	d->nent = 0; d->pool_n = 0;
	int32_t r;
	de->size = sizeof *de;
	while ((r = mv_readdir(dd, de)) == 0) {
		if (de->name[0] == '.' || (de->attr & 6) || d->nent == FD_MAX) continue;   /* hidden: not shown */
		uint32_t l = (uint32_t)strlen(de->name) + 1;
		if (d->pool_n + l > d->pool_cap) {
			uint32_t c = d->pool_cap ? d->pool_cap * 2 : 4096;
			while (c < d->pool_n + l) c *= 2;
			char *p = zalloc(c);
			if (!p) break;
			if (d->pool) { memcpy(p, d->pool, d->pool_n); mv_free(d->pool); }
			d->pool = p; d->pool_cap = c;
		}
		memcpy(d->pool + d->pool_n, de->name, l);
		int dir = (de->mode & MV_S_IFMT) == MV_S_IFDIR;
		d->ents[d->nent++] = (struct fent){ d->pool_n, (uint8_t)dir, (uint8_t)fd_kind(de->name, dir), de->bytes, de->mtime };
		d->pool_n += l;
	}
	mv_free(de);
	mv_close(dd);
	return r == MV_ENOENT ? 0 : r;
}
static int fd_cmp(const struct fdlg *d, int32_t x, int32_t y)   /* folders first, then by name */
{
	const struct fent *a = &d->ents[x], *b = &d->ents[y];
	if (a->dir != b->dir) return b->dir - a->dir;
	int r = fd_icmp(d->pool + a->name, d->pool + b->name);
	return r ? r : x - y;
}
static void fd_sort(struct fdlg *d)     /* a merge sort, bottom up (no context for qsort's compare) */
{
	int32_t n = d->nshown, *a = d->shown, *t = d->shown + FD_MAX;
	for (int32_t w = 1; w < n; w *= 2) {
		for (int32_t lo = 0; lo < n; lo += 2 * w) {
			int32_t mid = lo + w < n ? lo + w : n, hi = lo + 2 * w < n ? lo + 2 * w : n, i = lo, j = mid, k = lo;
			while (i < mid && j < hi) t[k++] = fd_cmp(d, a[i], a[j]) <= 0 ? a[i++] : a[j++];
			while (i < mid) t[k++] = a[i++];
			while (j < hi) t[k++] = a[j++];
		}
		memcpy(a, t, (size_t)n * sizeof *a);
	}
}
/* the table's rows again (filtered, sorted); sel: the name to select (0: the first) */
static void fd_show(struct fdlg *d, const char *sel)
{
	d->nshown = 0;
	for (int32_t k = 0; k < d->nent; k++)
		if (d->ents[k].dir || fd_match(d, d->pool + d->ents[k].name)) d->shown[d->nshown++] = k;
	fd_sort(d);
	struct mv_ui_row *rows = d->nshown ? zalloc((uint32_t)d->nshown * sizeof *rows) : 0;
	char *texts = d->nshown ? zalloc(d->pool_n + (uint32_t)d->nshown * 44u) : 0;
	int32_t n = rows && texts ? d->nshown : 0, at = 0, s = -1;
	for (int32_t k = 0; k < n; k++) {
		const struct fent *e = &d->ents[d->shown[k]];
		char sz[24] = "", dt[24];
		if (!e->dir) fd_size(d, sz, e->bytes);
		fd_date(d, dt, e->mtime);
		rows[k] = (struct mv_ui_row){ texts + at, 0, e->kind, 0 };
		char *o = fd_put(texts + at, d->pool + e->name);
		*o++ = '\t'; o = fd_put(o, sz); *o++ = '\t'; o = fd_put(o, dt); *o++ = 0;
		at = (int32_t)(o - texts);
		if (sel && s < 0 && !strcmp(d->pool + e->name, sel)) s = k;
	}
	mv_ui_rows(d->u, d->table, rows, (uint32_t)n);
	mv_ui_set(d->u, d->table, s >= 0 ? s : n ? 0 : -1);
	if (rows) mv_free(rows);
	if (texts) mv_free(texts);
}
static void fd_side(struct fdlg *d)     /* the places: the volumes with their free space, Documents, Programs */
{
	char sub[3][40];
	int off[3];
	for (int k = 0; k < 3; k++) {
		struct mv_volume v = { sizeof v };
		char a[24];
		int ok = mv_volume_info((uint32_t)k + 1, &v) == 0;
		off[k] = !ok || !(v.flags & MV_VOL_PRESENT);
		if (off[k]) strcpy(sub[k], ok ? T(9, "no card") : "");
		else { fd_size(d, a, v.free_bytes); __builtin_snprintf(sub[k], sizeof sub[k], T(10, "%s free"), a); }
	}
	struct mv_ui_row r[7] = {
		{ T(11, "VOLUMES"), 0, -1, MV_UI_ROW_HEAD }, { T(12, "Disk"), sub[0], FK_DISK, off[0] ? MV_UI_ROW_OFF : 0 },
		{ "SD2", sub[1], FK_SD, off[1] ? MV_UI_ROW_OFF : 0 }, { "RAM", sub[2], FK_RAM, off[2] ? MV_UI_ROW_OFF : 0 },
		{ T(13, "PLACES"), 0, -1, MV_UI_ROW_HEAD }, { T(14, "Documents"), 0, FK_DIR, 0 }, { T(15, "Programs"), 0, FK_DIR, 0 },
	};
	mv_ui_rows(d->u, d->side, r, 7);
}
static void fd_where(struct fdlg *d)    /* the path field, the place chosen, back / up */
{
	mv_ui_text(d->u, d->path, d->cur);
	int s = -1;
	for (int k = FS_PROGS; k >= FS_DISK && s < 0; k--) {
		if (!fd_place[k]) continue;
		const char *at = fd_at(k);
		int32_t l = (int32_t)strlen(at);
		if (fd_ieq(d->cur, at, l) && (d->cur[l] == 0 || d->cur[l] == '/')) s = k;
	}
	mv_ui_set(d->u, d->side, s);
	mv_ui_enable(d->u, d->back, d->nhist != 0);
	mv_ui_enable(d->u, d->up, strchr(d->cur + 1, '/') != 0);
}
/* to the folder p (push: the one left onto the back list; sel: a name to select): 0, or MV_E* (stays) */
static int32_t fd_go(struct fdlg *d, const char *p, int push, const char *sel)
{
	char q[FPATH_UI];
	size_t l = strlen(p);
	if (l >= sizeof q) return MV_EINVAL;
	memcpy(q, p, l + 1);
	while (l > 1 && q[l - 1] == '/') q[--l] = 0;
	int32_t r = fd_read(d, q);
	if (r < 0) return r;
	if (push && strcmp(q, d->cur)) {
		if (d->nhist == FD_HIST) { memmove(d->hist[0], d->hist[1], (FD_HIST - 1) * FPATH_UI); d->nhist--; }
		strcpy(d->hist[d->nhist++], d->cur);
	}
	strcpy(d->cur, q);
	if (!d->wp) d->wp = mv_port_create(0);
	if (d->wp) mv_dir_watch(d->wp, FD_WATCH, d->cur);
	fd_show(d, sel);
	fd_where(d);
	return 0;
}
/* Б1.2: the folder read again (another program changed it): the same listing - nothing redrawn; else the rows again,
 * the cursor on its name; the folder gone: the nearest one above it */
static uint32_t fd_sum(const struct fdlg *d)
{
	uint32_t h = 2166136261u ^ (uint32_t)d->nent;
	for (int32_t k = 0; k < d->nent; k++) {
		const struct fent *e = &d->ents[k];
		for (const char *c = d->pool + e->name; *c; c++) { h ^= (uint8_t)*c; h *= 16777619u; }
		uint32_t v[4] = { e->dir, (uint32_t)e->bytes, (uint32_t)e->mtime, (uint32_t)((uint64_t)e->mtime >> 32) };
		for (int i = 0; i < 4; i++) { h ^= v[i]; h *= 16777619u; }
	}
	return h;
}
static void fd_refresh(struct fdlg *d)
{
	char sel[FPATH_UI] = "";
	int32_t at = mv_ui_get(d->u, d->table);
	if (at >= 0 && at < d->nshown) strcpy(sel, d->pool + d->ents[d->shown[at]].name);
	uint32_t before = fd_sum(d);
	if (fd_read(d, d->cur) < 0) {
		char p[FPATH_UI];
		strcpy(p, d->cur);
		char *s;
		int32_t r = -1;
		while (r < 0 && (s = strrchr(p, '/')) && s > p) { *s = 0; r = fd_go(d, p, 0, 0); }
		if (r < 0) fd_go(d, "/disk", 0, 0);
		return;
	}
	if (fd_sum(d) != before) fd_show(d, sel);
}
static void fd_up(struct fdlg *d)
{
	char *s = strrchr(d->cur, '/');
	if (!s || s == d->cur || !strchr(d->cur + 1, '/')) return;
	char p[FPATH_UI], name[FPATH_UI];
	strcpy(name, s + 1);
	memcpy(p, d->cur, (size_t)(s - d->cur)); p[s - d->cur] = 0;
	fd_go(d, p, 1, name);
}
static void fd_back(struct fdlg *d)
{
	while (d->nhist) {
		char p[FPATH_UI];
		strcpy(p, d->hist[--d->nhist]);
		if (fd_go(d, p, 0, 0) == 0) return;
	}
	fd_where(d);
}

static void fd_close(mv_ui_t *u)
{
	struct fdlg *d = u->fd;
	if (!d) return;
	u->fd = 0;
	if (d->u) mv_ui_free(d->u);
	if (d->win) mv_win_close(d->win);
	if (d->ic) mv_surface_free(d->ic);
	if (d->cat) mv_cat_close(d->cat);
	if (d->ents) mv_free(d->ents);
	if (d->shown) mv_free(d->shown);
	if (d->pool) mv_free(d->pool);
	if (d->types) mv_free(d->types);
	if (d->wp) {                            /* Б1.2 */
		struct mv_msg *m;
		mv_dir_watch(d->wp, 0, 0);
		while ((m = mv_msg_get(d->wp))) mv_free(m);
		mv_port_delete(d->wp);
	}
	mv_free(d);
}
static int fd_finish(mv_ui_t *u, const char *path, struct mv_ui_act *a)   /* path 0: cancelled */
{
	struct fdlg *d = u->fd;
	int32_t id = d->id;
	sfree(u->fd_last);
	u->fd_last = sdup(d->cur, 0);
	sfree(u->fd_path);
	u->fd_path = path ? sdup(path, 0) : 0;
	fd_close(u);
	if (a) { a->size = a->size >= sizeof *a ? sizeof *a : 16; a->id = id; a->what = MV_UI_ANSWER; a->value = path ? 0 : 1; }
	return 1;
}
/* Save: the path p chosen - asked over when it is there */
static int fd_save_to(mv_ui_t *u, const char *p, struct mv_ui_act *a)
{
	struct fdlg *d = u->fd;
	if (!fd_exists(p)) return fd_finish(u, p, a);
	const char *b = strrchr(p, '/');
	char m[FPATH_UI + 64];
	__builtin_snprintf(m, sizeof m, T(16, "«%s» already exists. Replace it?"), b ? b + 1 : p);
	const char *bt[2] = { T(17, "Replace"), T(18, "Cancel") };
	int32_t id = mv_ui_alert(d->u, d->save ? T(2, "Save as") : T(1, "Open"), m, bt, 2);
	if (id > 0) { d->ask = id; strcpy(d->want, p); }
	return 0;
}
/* Save: the name field's text: a folder - into it; else the file (+ the type's extension when it has none) */
static int fd_save_name(mv_ui_t *u, struct mv_ui_act *a)
{
	struct fdlg *d = u->fd;
	char n[FPATH_UI], p[FPATH_UI + 16];
	mv_ui_text_get(d->u, d->name, n, sizeof n);
	if (!n[0]) return 0;
	if (n[0] == '/') strcpy(p, n); else fd_join(p, d->cur, n);
	if (fd_is_dir(p)) { mv_ui_text(d->u, d->name, ""); fd_go(d, p, 1, 0); return 0; }
	const char *b = strrchr(p, '/'), *ext;
	int32_t e;
	if (!strchr(b ? b : p, '.') && fd_type(d, d->type_v, &ext, &e) && !(e >= 1 && ext[0] == '*')) {
		int32_t k = 0, l = (int32_t)strlen(p);
		while (k < e && ext[k] != ' ' && l < FPATH_UI - 2) { if (!k) p[l++] = '.'; p[l++] = ext[k++]; }
		p[l] = 0;
	}
	char dir[FPATH_UI];
	b = strrchr(p, '/');
	if (!b || b == p) return 0;
	memcpy(dir, p, (size_t)(b - p)); dir[b - p] = 0;
	if (!fd_is_dir(dir)) return 0;
	return fd_save_to(u, p, a);
}
static int fd_pick(mv_ui_t *u, int32_t row, struct mv_ui_act *a)   /* a row's Enter / double click, the button */
{
	struct fdlg *d = u->fd;
	if (row < 0 || row >= d->nshown) return d->save ? fd_save_name(u, a) : 0;
	const struct fent *e = &d->ents[d->shown[row]];
	char p[FPATH_UI];
	fd_join(p, d->cur, d->pool + e->name);
	if (e->dir) { fd_go(d, p, 1, 0); return 0; }
	if (!d->save) return fd_finish(u, p, a);
	mv_ui_text(d->u, d->name, d->pool + e->name);
	return fd_save_to(u, p, a);
}
static int fd_typed(mv_ui_t *u, struct mv_ui_act *a)   /* Enter in the path field: a folder - there; a file - it */
{
	struct fdlg *d = u->fd;
	char p[FPATH_UI];
	mv_ui_text_get(d->u, d->path, p, sizeof p);
	if (!p[0]) return 0;
	if (fd_is_dir(p)) { fd_go(d, p, 1, 0); mv_ui_focus(d->u, d->table); return 0; }
	char *b = strrchr(p, '/');
	if (b && b != p) {
		*b = 0;
		if (fd_is_dir(p)) {
			char name[FPATH_UI];
			strcpy(name, b + 1);
			fd_go(d, p, 1, name);
			*b = '/';
			if (!d->save && fd_exists(p)) return fd_finish(u, p, a);
			if (d->save) { mv_ui_text(d->u, d->name, name); return fd_save_to(u, p, a); }
			return 0;
		}
	}
	mv_ui_text(d->u, d->path, d->cur);      /* nothing there: back as it was */
	return 0;
}
static uint32_t fd_timeout(mv_ui_t *u)  /* Б1.2: its watch port looked at 3 times a second */
{
	uint32_t t = mv_ui_timeout(u->fd->u);
	return u->fd->wp && t > FD_POLL ? FD_POLL : t;
}
static int fd_tick(mv_ui_t *u, struct mv_ui_act *a)
{
	struct mv_ui_act x = { sizeof x };
	struct fdlg *d = u->fd;
	struct mv_msg *m;
	(void)a;
	while (d->wp && (m = mv_msg_get(d->wp))) { d->stale = 1; mv_free(m); }
	int al = d->ask != 0;
	for (int k = 0; k < AMAX; k++) if (d->u->al[k].win) al = 1;
	if (d->stale && !al) { d->stale = 0; fd_refresh(d); }
	mv_ui_event(u->fd->u, 0, &x);           /* its scroll bars, number fields: nothing the program is told */
	return 0;
}
static int fd_owns(struct fdlg *d, mv_win_t *w)
{
	if (w == d->win || (d->u->tip && w == d->u->tip)) return 1;
	for (int k = 0; k < AMAX; k++) if (d->u->al[k].win && w == d->u->al[k].win) return 1;
	return 0;
}
static int file_event(mv_ui_t *u, const struct mv_event *ev, struct mv_ui_act *a)
{
	struct fdlg *d = u->fd;
	struct mv_ui_act x = { sizeof x };
	if (ev->win == d->win && ev->type == MV_EV_CLOSE) return fd_finish(u, 0, a);
	if (ev->win == d->win && ev->type == MV_EV_KEY_DOWN && !d->ask) {   /* Alt+Left back, Alt+Up / Backspace in the table up */
		int field = d->u->focus >= 0 && d->u->e[d->u->focus].kind == MV_UI_FIELD;
		if (ev->key == K_LEFT && (ev->mods & MV_MOD_ALT)) { fd_back(d); return 0; }
		if ((ev->key == K_UP && (ev->mods & MV_MOD_ALT)) || (ev->key == K_BS && !field && !ev->mods)) { fd_up(d); return 0; }
	}
	if (!mv_ui_event(d->u, ev, &x)) return 0;
	if (x.what == MV_UI_ANSWER) {
		if (x.id == d->ask) { d->ask = 0; if (x.value == 0) return fd_finish(u, d->want, a); }
		return 0;
	}
	if (x.id == d->cancel) return fd_finish(u, 0, a);
	if (x.id == d->ok) {                    /* Enter: the field with the focus, else the row */
		if (d->u->focus == d->path - 1) return fd_typed(u, a);
		if (d->save && d->u->focus != d->table - 1) return fd_save_name(u, a);
		return fd_pick(u, mv_ui_get(d->u, d->table), a);
	}
	if (x.id == d->side && x.what == MV_UI_CHANGE && x.value > 0 && x.value < FS_N && fd_place[x.value]) {
		if (fd_go(d, fd_at(x.value), 1, 0) < 0) fd_where(d);
	} else if (x.id == d->back) fd_back(d);
	else if (x.id == d->up) fd_up(d);
	else if (x.id == d->table && x.what == MV_UI_ENTER) return fd_pick(u, x.value, a);
	else if (x.id == d->table && x.what == MV_UI_CHANGE && d->save && x.value >= 0 && x.value < d->nshown && !d->ents[d->shown[x.value]].dir)
		mv_ui_text(d->u, d->name, d->pool + d->ents[d->shown[x.value]].name);
	else if (x.id == d->path && x.what == MV_UI_ENTER) return fd_typed(u, a);
	else if (x.id == d->type && x.what == MV_UI_CHANGE) { d->type_v = x.value; fd_show(d, 0); }
	return 0;
}

int32_t mv_ui_file(mv_ui_t *u, const struct mv_ui_file *f)
{
	if (!u || !f || f->size < sizeof *f) return MV_EINVAL;
	if (u->fd) return MV_EBUSY;
	struct fdlg *d = zalloc(sizeof *d);
	if (!d) return MV_ENOMEM;
	u->fd = d;
	d->save = (f->flags & MV_UI_FILE_SAVE) != 0;
	d->cat = mv_cat_open("ui");
	if (f->types && f->types[0]) d->types = sdup(f->types, 0);
	const char *tn[16];
	char tb[16][64];
	for (const char *p = d->types; p && *p && d->ntypes < 16; d->ntypes++) {
		const char *e = p + strcspn(p, "\t\n");
		size_t l = (size_t)(e - p) < sizeof tb[0] - 1 ? (size_t)(e - p) : sizeof tb[0] - 1;
		memcpy(tb[d->ntypes], p, l); tb[d->ntypes][l] = 0;
		tn[d->ntypes] = tb[d->ntypes];
		p = strchr(p, '\n');
		if (p) p++;
	}
	if (!d->ntypes) { tn[0] = T(19, "All files"); d->ntypes = 1; }
	mv_rect_t c;
	struct mv_screen_info si = { sizeof si };
	mv_screen_info(&si);
	mv_win_rect(u->win, &c, 0);
	int32_t x = c.x + (c.w - FD_W) / 2, y = c.y + (c.h - FD_H) / 2;
	if (x + FD_W > si.work.x + si.work.w) x = si.work.x + si.work.w - FD_W;
	if (y + FD_H + 26 > si.work.y + si.work.h) y = si.work.y + si.work.h - FD_H - 26;
	if (x < si.work.x) x = si.work.x;
	if (y < si.work.y + 26) y = si.work.y + 26;
	struct mv_win_new wn = { sizeof wn, f->title ? f->title : d->save ? T(2, "Save as") : T(1, "Open"), x, y, FD_W, FD_H,
	                         MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_SHADOW, MV_FMT_RGB565, 255, 0, 0 };
	if (!(d->win = mv_win_open(&wn)) || !(d->u = mv_ui_new(d->win)) ||
	    !(d->ic = mv_surface_new(256, 16, MV_FMT_ARGB4444, MV_SURF_CLEAR))) {
		int32_t e = d->win ? MV_ENOMEM : K_PUB->cur->errno_ ? -K_PUB->cur->errno_ : MV_EBUSY;
		fd_close(u);
		return e;
	}
	for (int k = 0; k <= FK_RAM; k++) mv_put(d->ic, 16 * k, 0, ficon16[k], 16, 16, 32, MV_FMT_ARGB4444);
	int32_t bot = FD_H - 36, ny = bot - 32, th = (d->save ? ny : bot) - 10 - 44, rx = FD_SIDE + 10, rw = FD_W - FD_SIDE - 20;
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_SIDE, 0, 0, 0, FD_SIDE, FD_H, 0, 0, 0, "", 0, -1, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_OFF, (int16_t)rx, 10, 26, 24, 0, 0, 0, "", T(3, "Back (Alt+Left)"), MV_UI_MARK_LEFT, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, 0, (int16_t)(rx + 30), 10, 26, 24, 0, 0, 0, "", T(4, "Up (Alt+Up)"), MV_UI_MARK_UP, 0, 0 },
		{ sizeof it[0], MV_UI_FIELD, 0, (int16_t)(rx + 64), 10, (int16_t)(rw - 64), 0, 0, 0, 0, "", 0, 0, FPATH_UI - 1, 0 },
		{ sizeof it[0], MV_UI_TABLE, 0, (int16_t)rx, 44, (int16_t)rw, (int16_t)th, 0, 0, 0, "", T(5, "The folder is empty"), -1, 0, 0 },
		{ sizeof it[0], MV_UI_LABEL, d->save ? 0 : MV_UI_HIDDEN, (int16_t)rx, (int16_t)(ny + 4), 46, 16, 0, 0, 0, T(6, "Name:"), 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_FIELD, d->save ? 0 : MV_UI_HIDDEN, (int16_t)(rx + 50), (int16_t)ny, (int16_t)(rw - 50), 0, 0, 0, 0, "", 0, 0, 200, 0 },
		{ sizeof it[0], MV_UI_LABEL, 0, (int16_t)rx, (int16_t)(bot + 5), 46, 16, 0, 0, 0, T(7, "Type:"), 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_DROP, 0, (int16_t)(rx + 50), (int16_t)bot, (int16_t)(rw - 50 - 230), 0, 0, 0, 0, "", 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_CANCEL, (int16_t)(FD_W - 230), (int16_t)bot, 100, 0, 0, 0, 0, T(18, "Cancel"), 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_DEFAULT, (int16_t)(FD_W - 120), (int16_t)bot, 110, 0, 0, 0, 0,
		  d->save ? T(8, "Save") : T(1, "Open"), 0, 0, 0, 0 },
	};
	int32_t *ids[] = { &d->side, &d->back, &d->up, &d->path, &d->table, 0, &d->name, 0, &d->type, &d->cancel, &d->ok };
	for (unsigned k = 0; k < sizeof it / sizeof it[0]; k++) {
		int32_t id = mv_ui_add(d->u, &it[k]);
		if (id < 0) { fd_close(u); return id; }
		if (ids[k]) *ids[k] = id;
	}
	mv_ui_icons(d->u, d->side, d->ic);
	mv_ui_icons(d->u, d->table, d->ic);
	const struct mv_ui_col cols[3] = { { T(25, "Name"), 0, MV_UI_COL_UP }, { T(26, "Size"), 80, MV_UI_COL_RIGHT }, { T(27, "Modified"), 124, 0 } };
	mv_ui_columns(d->u, d->table, cols, 3);
	mv_ui_items(d->u, d->type, tn, (uint32_t)d->ntypes);
	mv_ui_set(d->u, d->type, 0);
	fd_side(d);
	/* the start: f->path (a folder, or a file: its folder, it selected / its name), else the last one, Documents, /disk */
	char p[FPATH_UI] = "", name[FPATH_UI] = "";
	if (f->path && f->path[0] && strlen(f->path) < FPATH_UI) {
		strcpy(p, f->path);
		if (!fd_is_dir(p)) {
			char *b = strrchr(p, '/');
			if (b) { strcpy(name, b + 1); if (b == p) b[1] = 0; else *b = 0; }
			else { strcpy(name, p); p[0] = 0; }
		}
	}
	if (d->save && name[0]) mv_ui_text(d->u, d->name, name);
	strcpy(d->cur, "/disk");
	if (!(p[0] && fd_go(d, p, 0, name) == 0) && !(u->fd_last && fd_go(d, u->fd_last, 0, 0) == 0) &&
	    fd_go(d, fd_at(FS_DOCS), 0, 0) < 0 && fd_go(d, "/disk", 0, 0) < 0) fd_where(d);
	mv_ui_focus(d->u, d->save ? d->name : d->table);
	if (d->save && name[0]) {               /* the name without its extension selected (sketch G) */
		const char *dot = strrchr(name, '.');
		struct el *e = &d->u->e[d->name - 1];
		e->anchor = 0; e->cur = dot && dot != name ? (int32_t)(dot - name) : (int32_t)strlen(name);
	}
	u->alerts++;
	d->id = 1000 + u->alerts;
	mv_ui_draw(d->u);
	mv_win_update(d->win, 0);
	mv_win_show(d->win, 2);
	return d->id;
}
int32_t mv_ui_file_path(mv_ui_t *u, char *buf, uint32_t size)
{
	if (!u || !u->fd_path) return MV_ENOENT;
	uint32_t n = (uint32_t)strlen(u->fd_path);
	if (buf && size) { uint32_t m = n < size - 1 ? n : size - 1; memcpy(buf, u->fd_path, m); buf[m] = 0; }
	return (int32_t)n;
}

/* ---------------------------------------------------------------- the tests' view (not a slot) */
/* every element as "UIEL i kind flags x y w h shown value max pg top cur anchor scroll hover pressed text hint rows...",
 * then "UISET focus active drop ww wh" - the drawing's inputs, for a check that draws the window again */
static void hex(char *o, const char *s, int32_t cap)
{
	static const char d[] = "0123456789ABCDEF";
	int32_t k = 0;
	if (!s || !*s) { o[0] = '-'; o[1] = 0; return; }
	for (; *s && k < cap - 3; s++) { o[k++] = d[(uint8_t)*s >> 4]; o[k++] = d[*s & 15]; }
	o[k] = 0;
}
void __mv_ui_dump(mv_ui_t *u, void (*out)(const char *line))
{
	char b[1400], t[520], h[260];
	for (int i = 0; i < u->n; i++) {
		struct el *e = &u->e[i];
		hex(t, e->text, sizeof t);
		hex(h, e->hint, sizeof h);
		int k = 0;
		k += __builtin_snprintf(b + k, sizeof b - k, "UIEL %d %u %u %ld %ld %ld %ld %d %ld %ld %ld %ld %ld %ld %ld %u %u %s %s",
		                        i, e->kind, e->flags, (long)e->x, (long)e->y, (long)e->w, (long)e->h, shown(u, e), (long)e->value,
		                        (long)e->max, (long)e->pg, (long)e->top, (long)e->cur, (long)e->anchor, (long)e->scroll, e->hover,
		                        e->pressed, t, h);
		for (int32_t r = 0; r < e->nrows && k < (int)sizeof b - 140; r++) {
			hex(h, e->rows[r], 130);
			k += __builtin_snprintf(b + k, sizeof b - k, " %s", h);
		}
		__builtin_snprintf(b + k, sizeof b - k, "\n");
		out(b);
		if (e->kind == MV_UI_SLIDER) { __builtin_snprintf(b, sizeof b, "UIMIN %d %ld\n", i, (long)e->min); out(b); continue; }   /* OS-API 63 */
		if (e->kind < MV_UI_TABLE) continue;    /* OS-API 61: the icons' side, the rows whole, the columns */
		__builtin_snprintf(b, sizeof b, "UIX %d %ld %ld %ld\n", i, (long)e->isz, (long)e->ncols, (long)e->nrows);
		out(b);
		if (MULTI(e)) {                 /* OS-API 61 с: the selected rows, up to 100 a line */
			int32_t r = 0;
			do {
				k = __builtin_snprintf(b, sizeof b, "UIMK %d", i);
				for (int32_t c = 0; r < e->nrows && c < 100; r++) if (marked(e, r)) { k += __builtin_snprintf(b + k, sizeof b - k, " %ld", (long)r); c++; }
				__builtin_snprintf(b + k, sizeof b - k, "\n");
				out(b);
			} while (r < e->nrows);
		}
		for (int32_t r = 0; r < e->nrows; r++) {
			hex(t, e->rows[r], sizeof t);
			hex(h, e->rsub && e->rsub[r] ? e->rsub[r] : "", sizeof h);
			__builtin_snprintf(b, sizeof b, "UIR %d %ld %ld %u %s %s\n", i, (long)r, (long)(e->ricon ? e->ricon[r] : -1), e->rflag ? e->rflag[r] : 0, t, h);
			out(b);
		}
		for (int32_t c = 0; c < e->ncols; c++) {
			hex(t, e->cols[c].title, sizeof t);
			__builtin_snprintf(b, sizeof b, "UIC %d %ld %ld %lu %s\n", i, (long)c, (long)e->cols[c].width, (unsigned long)e->cols[c].flags, t);
			out(b);
		}
	}
	__builtin_snprintf(b, sizeof b, "UISET %ld %d %ld %ld %ld %ld %ld %ld %ld\n", (long)u->focus, u->active, (long)u->drop, (long)u->ww,
	                   (long)u->wh, (long)u->ar_hv, (long)u->ar_hp, (long)u->ar_pr, (long)u->ar_pp);
	out(b);
	if (u->tip) {                           /* the tooltip: its place on the screen, its width, its text */
		mv_rect_t c;
		char z[130];
		memcpy(z, u->tip_s, (size_t)u->tip_len); z[u->tip_len] = 0;
		hex(t, z, sizeof t);
		if (mv_win_rect(u->tip, &c, 0) == 0) { __builtin_snprintf(b, sizeof b, "UITIP %d %d %d %s\n", c.x, c.y, c.w, t); out(b); }
	}
	for (int k = 0; k < AMAX; k++) {       /* its alerts: their content on the screen, their own sets */
		mv_rect_t c;
		if (!u->al[k].win || mv_win_rect(u->al[k].win, &c, 0) < 0) continue;
		__builtin_snprintf(b, sizeof b, "UIALERT %d %d %d %d\n", c.x, c.y, c.w, c.h);
		out(b);
		__mv_ui_dump(u->al[k].u, out);
	}
}
