/* Malvina OS: mvscript's machine (О10.3, msb.h): a window of wm with a set of ui elements. Windows open hidden and
 * show when first drawn (the pump, a dialog, msb_sync): no empty frame, no redraw per element added.
 * О10.4: a canvas (ui's MV_UI_OWN) keeps its picture in a surface of its own, copied into the window at the pump (ui
 * keeps the window's pixels of its places when it draws, OS-API 82); grown with the window, its new place the colour
 * of its last cls. The mouse on a canvas, the keys while it has the focus: to the script (MSB_MOUSE, MSB_KEY).
 * О11.2: no static state: the program's in msb (msb_mv.h), a window's back to it. */
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "mvscript.h"
#include "msb.h"
#include "msb_mv.h"

_Static_assert(MS_RIGHT == MV_UI_RIGHT && MS_BOTTOM == MV_UI_BOTTOM && MS_WIDE == MV_UI_WIDE && MS_TALL == MV_UI_TALL
               && MS_OFF == MV_UI_OFF && MS_DEFAULT == MV_UI_DEFAULT && MS_CANCEL == MV_UI_CANCEL
               && MS_HIDDEN == MV_UI_HIDDEN && MS_MULTI == MV_UI_MULTI, "mvscript's flags are ui's");
_Static_assert(MS_LABEL == MV_UI_LABEL && MS_LIST == MV_UI_LIST && MS_TABS == MV_UI_TABS && MS_DROP == MV_UI_DROP
               && MS_TABLE == MV_UI_TABLE && MS_NUMBER == MV_UI_NUMBER && MS_PROGRESS == MV_UI_PROGRESS
               && MS_SLIDER == MV_UI_SLIDER && MS_CANVAS == MV_UI_OWN && MSB_ANSWER == MV_UI_ANSWER, "kinds are ui's");
_Static_assert(MSB_CTRL == MV_MOD_CTRL && MSB_SHIFT == MV_MOD_SHIFT && MSB_ALT == MV_MOD_ALT, "mods are wm's");

#define CV_MAX 8                        /* canvases a window */
struct cv {
	int32_t id;                     /* ui's */
	int32_t x0, y0, w0, h0;         /* as added: placed as ui places (RIGHT / BOTTOM / WIDE / TALL) */
	uint32_t flags;
	int32_t page, tabs;
	mv_surface_t *s;                /* its picture; at least its size */
	int32_t sw, sh;
	uint32_t bg;                    /* its last cls */
	uint8_t dirty, was_shown, hidden;
};
struct msb_win {
	msb *M;                         /* its program's */
	mv_win_t *w;
	mv_ui_t *u;
	uint8_t stale;                  /* elements added since its last drawing */
	uint8_t shown;
	int32_t bw, bh, cw, ch;         /* the content: as opened, now */
	struct cv cv[CV_MAX];
	int ncv;
	int keys;                       /* the canvas with the keys, -1 */
	int press, button;              /* the canvas the button went down on, -1; which */
};

msb *msb_new(void)
{
	msb *M = calloc(1, sizeof *M);
	if (!M) return 0;
	if (!(M->wins = calloc(MS_WINDOWS, sizeof *M->wins))) { free(M); return 0; }
	return M;
}
void msb_free(msb *M)
{
	if (!M) return;
	msb_cooked(M);
	msb_snd_free(M);
	for (int k = 0; k < MS_WINDOWS; k++) if (M->wins[k].w) msb_close(&M->wins[k]);
	for (int i = 0; i < 25; i++) if (M->fonts[i]) mv_font_close(M->fonts[i]);
	free(M->wins);
	free(M);
}

static int err(int32_t e) { return e == MV_ENOMEM ? MS_ENOMEM : e == MV_EBUSY ? MS_EBUSY : MS_EARG; }

msb_win *msb_open(msb *M, const char *title, int32_t w, int32_t h, int resize)
{
	msb_win *wins = M->wins;
	int k;
	for (k = 0; k < MS_WINDOWS && wins[k].w; k++) ;
	if (k == MS_WINDOWS) return 0;
	struct mv_win_new n = { sizeof n, title, MV_WIN_CENTER, MV_WIN_CENTER, w, h,
	                        MV_WIN_DECOR | MV_WIN_SHADOW | MV_WIN_HIDDEN | (resize ? MV_WIN_RESIZE : 0), MV_FMT_RGB565, 255,
	                        resize ? (w < 120 ? w : 120) : 0, resize ? (h < 80 ? h : 80) : 0 };
	mv_win_t *win = mv_win_open(&n);
	if (!win) return 0;
	mv_ui_t *u = mv_ui_new(win);
	if (!u) { mv_win_close(win); return 0; }
	memset(&wins[k], 0, sizeof wins[k]);
	wins[k].M = M;
	wins[k].w = win;
	wins[k].u = u;
	wins[k].stale = 1;
	wins[k].bw = wins[k].cw = w;
	wins[k].bh = wins[k].ch = h;
	wins[k].keys = wins[k].press = -1;
	return &wins[k];
}
void msb_close(msb_win *w)
{
	for (int i = 0; i < w->ncv; i++) if (w->cv[i].s) mv_surface_free(w->cv[i].s);
	mv_ui_free(w->u);
	mv_win_close(w->w);
	memset(w, 0, sizeof *w);
}
int32_t msb_add(msb_win *w, const struct msb_item *it)
{
	struct mv_ui_item i = { sizeof i, (uint16_t)it->kind, (uint16_t)it->flags, (int16_t)it->x, (int16_t)it->y,
	                        (int16_t)it->w, (int16_t)it->h, (uint8_t)it->page, (uint8_t)it->group, (int16_t)it->tabs,
	                        it->text, it->hint, it->value, it->max, 0, it->min };
	int32_t id = mv_ui_add(w->u, &i);
	if (id < 0) return err(id);
	if (it->kind == MS_CANVAS) {            /* its picture: white */
		if (w->ncv == CV_MAX) { mv_ui_show(w->u, id, 0); return MS_EFULL; }
		struct cv *c = &w->cv[w->ncv++];
		memset(c, 0, sizeof *c);
		*c = (struct cv){ id, it->x, it->y, it->w, it->h, it->flags, it->page, it->tabs, 0, 0, 0, 0xFFFFFF, 1, 0,
		                  (it->flags & MS_HIDDEN) != 0 };
	}
	w->stale = 1;
	return id;
}
int msb_set(msb_win *w, int32_t id, int32_t v) { int32_t e = mv_ui_set(w->u, id, v); return e < 0 ? err(e) : 0; }
int32_t msb_get(msb_win *w, int32_t id) { return mv_ui_get(w->u, id); }
int msb_text(msb_win *w, int32_t id, const char *s) { int32_t e = mv_ui_text(w->u, id, s); return e < 0 ? err(e) : 0; }
int32_t msb_text_get(msb_win *w, int32_t id, char *buf, int32_t size)
{
	int32_t n = mv_ui_text_get(w->u, id, buf, (uint32_t)size);
	return n < 0 ? err(n) : n;
}
int msb_enable(msb_win *w, int32_t id, int on) { int32_t e = mv_ui_enable(w->u, id, on); return e < 0 ? err(e) : 0; }
static struct cv *cv_of(msb_win *w, int32_t id)
{
	for (int i = 0; i < w->ncv; i++) if (w->cv[i].id == id) return &w->cv[i];
	return 0;
}
int msb_show(msb_win *w, int32_t id, int on)
{
	struct cv *c = cv_of(w, id);
	if (c) { c->hidden = !on; c->dirty = 1; }
	int32_t e = mv_ui_show(w->u, id, on);
	return e < 0 ? err(e) : 0;
}
int msb_focus(msb_win *w, int32_t id) { int32_t e = mv_ui_focus(w->u, id); return e < 0 ? err(e) : 0; }
int msb_items(msb_win *w, int32_t id, const char *const *rows, int32_t n)
{
	int32_t e = mv_ui_items(w->u, id, rows, (uint32_t)n);
	return e < 0 ? err(e) : 0;
}
int msb_columns(msb_win *w, int32_t id, const struct msb_col *c, int32_t n)
{
	struct mv_ui_col k[8];
	for (int32_t i = 0; i < n && i < 8; i++) k[i] = (struct mv_ui_col){ c[i].title, c[i].width, c[i].right ? MV_UI_COL_RIGHT : 0 };
	int32_t e = mv_ui_columns(w->u, id, k, (uint32_t)n);
	w->stale = 1;
	return e < 0 ? err(e) : 0;
}
int msb_title(msb_win *w, const char *s) { int32_t e = mv_win_title(w->w, s); return e < 0 ? err(e) : 0; }
#define MENU_BASE 1000u                 /* О16: menu ids above a drop-down's rows (ui's MV_EV_MENU 1..n) */
int msb_menu(msb_win *w, const struct msb_menu *m, int32_t n)
{
	struct mv_menu_item k[MV_MENU_ITEMS];
	if (n > MV_MENU_ITEMS) return MS_EFULL;
	for (int32_t i = 0; i < n; i++)
		k[i] = (struct mv_menu_item){ m[i].text, m[i].id + MENU_BASE, (uint16_t)(m[i].sep ? MV_MENU_SEP : 0), (uint8_t)m[i].level, 0,
		                              m[i].key, m[i].mods, 0, 0 };
	int32_t e = mv_win_menu(w->w, k, (uint32_t)n);
	return e < 0 ? err(e) : 0;
}
/* ------------------------------------------------------------------------------------------ canvases (О10.4) */
static void place(const msb_win *w, const struct cv *c, int32_t *x, int32_t *y, int32_t *cw, int32_t *ch)   /* as ui's */
{
	int32_t dx = w->cw - w->bw, dy = w->ch - w->bh;
	*x = c->x0 + ((c->flags & MS_RIGHT) ? dx : 0);
	*y = c->y0 + ((c->flags & MS_BOTTOM) ? dy : 0);
	*cw = c->w0 + ((c->flags & MS_WIDE) ? dx : 0);
	*ch = c->h0 + ((c->flags & MS_TALL) ? dy : 0);
	if (*cw < 0) *cw = 0;
	if (*ch < 0) *ch = 0;
}
static int cv_shown(msb_win *w, const struct cv *c)
{
	return !c->hidden && (!c->page || mv_ui_get(w->u, c->tabs) == c->page - 1);
}
static int cv_ready(struct cv *c, int32_t cw, int32_t ch)   /* its surface at least cw x ch: grown, the old kept */
{
	if (c->s && c->sw >= cw && c->sh >= ch) return 1;
	int32_t nw = c->sw > cw ? c->sw : cw, nh = c->sh > ch ? c->sh : ch;
	if (nw < 1) nw = 1;
	if (nh < 1) nh = 1;
	mv_surface_t *n = mv_surface_new((uint32_t)nw, (uint32_t)nh, MV_FMT_RGB565, 0);
	if (!n) return 0;
	mv_clip(n, 0);
	mv_fill(n, 0, 0xFF000000u | c->bg);
	if (c->s) { mv_clip(c->s, 0); mv_copy(n, 0, 0, c->s, 0); mv_surface_free(c->s); }
	c->s = n;
	c->sw = nw;
	c->sh = nh;
	return 1;
}
static mv_surface_t *cv_draw(msb_win *w, int32_t id, int *e)   /* its surface clipped to its size now, or NULL (*e) */
{
	struct cv *c = cv_of(w, id);
	if (!c) { *e = MS_EKIND; return 0; }
	int32_t x, y, cw, ch;
	place(w, c, &x, &y, &cw, &ch);
	if (!cv_ready(c, cw, ch)) { *e = MS_ENOMEM; return 0; }
	mv_clip(c->s, &(mv_rect_t){ 0, 0, (int16_t)cw, (int16_t)ch });
	c->dirty = 1;
	*e = 0;
	return c->s;
}
/* the canvases into the window's surface: the changed ones (all: force); update: told to wm */
static void present(msb_win *w, int force, int update)
{
	mv_surface_t *ws = mv_win_surface(w->w);
	if (!ws) return;
	for (int i = 0; i < w->ncv; i++) {
		struct cv *c = &w->cv[i];
		int on = cv_shown(w, c);
		if (on && !c->was_shown) c->dirty = 1;      /* its page came up: ui drew the place from the window */
		c->was_shown = (uint8_t)on;
		if (!on || !(c->dirty || force)) continue;
		int32_t x, y, cw, ch;
		place(w, c, &x, &y, &cw, &ch);
		if (!cw || !ch || !cv_ready(c, cw, ch)) continue;
		mv_rect_t r = { (int16_t)x, (int16_t)y, (int16_t)cw, (int16_t)ch };
		mv_clip(ws, &r);
		mv_clip(c->s, 0);
		mv_copy(ws, x, y, c->s, &(mv_rect_t){ 0, 0, (int16_t)cw, (int16_t)ch });
		mv_clip(ws, 0);
		c->dirty = 0;
		if (update) mv_win_update(w->w, &r);
	}
}
static void sync(msb *M)                /* the windows with new elements drawn (and shown the first time) */
{
	msb_win *wins = M->wins;
	for (int k = 0; k < MS_WINDOWS; k++) {
		msb_win *w = &wins[k];
		if (!w->w) continue;
		if (!w->stale) { present(w, 0, w->shown); continue; }
		w->stale = 0;
		present(w, 1, 0);               /* first: ui keeps the window's pixels of the canvases */
		mv_ui_draw(w->u);
		if (!w->shown) { w->shown = 1; mv_win_show(w->w, 2); }
	}
}
int msb_cls(msb_win *w, int32_t id, uint32_t rgb)
{
	int e;
	mv_surface_t *s = cv_draw(w, id, &e);
	if (!s) return e;
	cv_of(w, id)->bg = rgb;
	mv_clip(s, 0);
	mv_fill(s, 0, 0xFF000000u | rgb);
	return 0;
}
int msb_fill(msb_win *w, int32_t id, int32_t x, int32_t y, int32_t fw, int32_t fh, uint32_t rgb)
{
	int e;
	mv_surface_t *s = cv_draw(w, id, &e);
	if (!s) return e;
	if (x < -30000 || y < -30000 || x > 30000 || y > 30000) return 0;   /* far outside: nothing (mv_rect_t is 16 bits) */
	if (x < 0) { fw += x; x = 0; }
	if (y < 0) { fh += y; y = 0; }
	if (fw > 4000) fw = 4000;
	if (fh > 4000) fh = 4000;
	if (fw > 0 && fh > 0) mv_fill(s, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)fw, (int16_t)fh }, 0xFF000000u | rgb);
	return 0;
}
int msb_plot(msb_win *w, int32_t id, int32_t x, int32_t y, uint32_t rgb)
{
	int e;
	mv_surface_t *s = cv_draw(w, id, &e);
	if (!s) return e;
	mv_plot(s, x, y, 0xFF000000u | rgb);
	return 0;
}
int msb_line(msb_win *w, int32_t id, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t rgb)
{
	int e;
	mv_surface_t *s = cv_draw(w, id, &e);
	if (!s) return e;
	mv_line(s, x1, y1, x2, y2, 0xFF000000u | rgb);
	return 0;
}
int msb_print(msb_win *w, int32_t id, int32_t x, int32_t y, const char *t, uint32_t rgb, int32_t px)
{
	int e;
	mv_surface_t *s = cv_draw(w, id, &e);
	if (!s) return e;
	if (px < 10 || px > 24) return MS_EARG;
	mv_font_t **fonts = w->M->fonts;
	if (!fonts[px] && !(fonts[px] = mv_font_open(0, (uint32_t)px, 0))) return MS_ENOMEM;
	struct mv_font_metrics m = { sizeof m, 0, 0, 0, 0, 0, 0 };
	mv_font_metrics(fonts[px], &m);
	mv_text(s, fonts[px], x, y + m.ascent, t, -1, 0xFF000000u | rgb);
	return 0;
}
int msb_image(msb_win *w, int32_t id, int32_t x, int32_t y, const char *path)
{
	int e;
	mv_surface_t *s = cv_draw(w, id, &e);
	if (!s) return e;
	mv_surface_t *im = mv_image_load(path, MV_FMT_RGB565);
	if (!im) return MS_EFILE;
	mv_copy(s, x, y, im, 0);
	mv_sync();
	mv_surface_free(im);
	return 0;
}
int msb_save(msb_win *w, int32_t id, const char *path)
{
	struct cv *c = cv_of(w, id);
	if (!c) return MS_EKIND;
	int32_t x, y, cw, ch;
	place(w, c, &x, &y, &cw, &ch);
	if (!cw || !ch || !cv_ready(c, cw, ch)) return MS_ENOMEM;
	mv_surface_t *t = mv_surface_new((uint32_t)cw, (uint32_t)ch, MV_FMT_RGB565, 0);
	if (!t) return MS_ENOMEM;
	mv_clip(c->s, 0);
	mv_copy(t, 0, 0, c->s, &(mv_rect_t){ 0, 0, (int16_t)cw, (int16_t)ch });
	mv_sync();
	int32_t r = mv_image_save(t, path);
	mv_surface_free(t);
	return r < 0 ? MS_EFILE : 0;
}
int msb_canvas_focus(msb_win *w, int32_t id)
{
	struct cv *c = cv_of(w, id);
	if (!c) return MS_EKIND;
	w->keys = (int)(c - w->cv);
	mv_ui_focus(w->u, 0);                   /* OS-API 85: no element of ui has it */
	return 0;
}
void msb_sync(msb *M) { sync(M); }
int32_t msb_alert(msb_win *w, const char *title, const char *text, const char *const *buttons, int32_t n)
{
	sync(w->M);
	int32_t id = mv_ui_alert(w->u, title, text, buttons, (uint32_t)n);
	return id < 0 ? err(id) : id;
}
int32_t msb_file(msb_win *w, int save, const char *path, const char *types)
{
	sync(w->M);
	struct mv_ui_file f = { sizeof f, save ? MV_UI_FILE_SAVE : 0, 0, path, types };
	int32_t id = mv_ui_file(w->u, &f);
	return id < 0 ? err(id) : id;
}
int32_t msb_file_path(msb_win *w, char *buf, int32_t size) { return mv_ui_file_path(w->u, buf, (uint32_t)size); }

static int input(uint32_t t)
{
	return t == MV_EV_KEY_DOWN || t == MV_EV_KEY_UP || t == MV_EV_CHAR || t == MV_EV_MOUSE_MOVE || t == MV_EV_BUTTON_DOWN
	       || t == MV_EV_BUTTON_UP || t == MV_EV_WHEEL || t == MV_EV_MENU || t == MV_EV_DROP;
}
static void act(struct msb_ev *e, msb_win *w, const struct mv_ui_act *a)
{
	*e = (struct msb_ev){ MSB_ACT, w, a->id, (int32_t)a->what, a->value, a->x, a->y, "" };
}
/* О10.4: the keys without a character (or with Ctrl / Alt): a name; the others come as MV_EV_CHAR */
static const char *key_name(uint32_t k, uint32_t mods, char *b)
{
	static const struct { uint8_t k; char n[10]; } N[] = {
		{ 40, "ENTER" }, { 41, "ESC" }, { 42, "BACKSPACE" }, { 43, "TAB" }, { 73, "INSERT" }, { 74, "HOME" },
		{ 75, "PGUP" }, { 76, "DELETE" }, { 77, "END" }, { 78, "PGDN" }, { 79, "RIGHT" }, { 80, "LEFT" }, { 81, "DOWN" },
		{ 82, "UP" }, { 88, "ENTER" },
	};
	for (unsigned i = 0; i < sizeof N / sizeof N[0]; i++) if (N[i].k == k) return N[i].n;
	if (k >= 58 && k <= 69) { b[0] = 'F'; if (k < 67) { b[1] = (char)('1' + k - 58); b[2] = 0; } else { b[1] = '1'; b[2] = (char)('0' + k - 67); b[3] = 0; } return b; }
	if (mods & (MV_MOD_CTRL | MV_MOD_ALT)) {    /* Ctrl+letter: no character comes */
		if (k >= 4 && k <= 29) { b[0] = (char)('a' + k - 4); b[1] = 0; return b; }
		if (k >= 30 && k <= 39) { b[0] = k == 39 ? '0' : (char)('1' + k - 30); b[1] = 0; return b; }
	}
	return 0;
}
static int utf8(uint32_t c, char *o)
{
	if (c < 0x80) { o[0] = (char)c; o[1] = 0; return 1; }
	if (c < 0x800) { o[0] = (char)(0xC0 | c >> 6); o[1] = (char)(0x80 | (c & 63)); o[2] = 0; return 2; }
	if (c < 0x10000) { o[0] = (char)(0xE0 | c >> 12); o[1] = (char)(0x80 | (c >> 6 & 63)); o[2] = (char)(0x80 | (c & 63)); o[3] = 0; return 3; }
	o[0] = (char)(0xF0 | c >> 18); o[1] = (char)(0x80 | (c >> 12 & 63)); o[2] = (char)(0x80 | (c >> 6 & 63)); o[3] = (char)(0x80 | (c & 63)); o[4] = 0;
	return 4;
}
static int mods_of(uint32_t m)
{
	return ((m & MV_MOD_SHIFT) ? MS_MOD_SHIFT : 0) | ((m & MV_MOD_CTRL) ? MS_MOD_CTRL : 0) | ((m & MV_MOD_ALT) ? MS_MOD_ALT : 0);
}
/* the mouse and the keys of a window for its canvases: 1 (e filled or the event taken), 0 ui's */
static int canvas_input(msb_win *w, const struct mv_event *ev, struct msb_ev *e)
{
	int32_t x, y, cw, ch;
	switch (ev->type) {
	case MV_EV_BUTTON_DOWN:
		for (int i = w->ncv - 1; i >= 0; i--) {
			struct cv *c = &w->cv[i];
			place(w, c, &x, &y, &cw, &ch);
			if (!cv_shown(w, c) || ev->x < x || ev->y < y || ev->x >= x + cw || ev->y >= y + ch) continue;
			if (w->press < 0) { w->press = i; w->button = (int)ev->button; }
			if (w->keys != i) { w->keys = i; mv_ui_focus(w->u, 0); }   /* OS-API 85 */
			*e = (struct msb_ev){ MSB_MOUSE, w, c->id, 1, (int32_t)ev->button, ev->x - x, ev->y - y, "" };
			return 1;
		}
		w->keys = -1;                   /* a click elsewhere: the keys to ui again */
		return 0;
	case MV_EV_MOUSE_MOVE: case MV_EV_BUTTON_UP: {
		if (w->press < 0) return 0;
		struct cv *c = &w->cv[w->press];
		place(w, c, &x, &y, &cw, &ch);
		if (ev->type == MV_EV_BUTTON_UP) {
			if ((int)ev->button != w->button) return 1;
			w->press = -1;
		}
		*e = (struct msb_ev){ MSB_MOUSE, w, c->id, ev->type == MV_EV_BUTTON_UP ? 3 : 2, w->button, ev->x - x, ev->y - y, "" };
		return 1;
	}
	case MV_EV_KEY_DOWN: case MV_EV_CHAR: case MV_EV_KEY_UP: {
		if (w->keys < 0 || !cv_shown(w, &w->cv[w->keys])) return 0;
		char b[8];
		const char *n = ev->type == MV_EV_KEY_DOWN ? key_name(ev->key, ev->mods, b)
		                : ev->type == MV_EV_CHAR && ev->ch >= 32 && ev->ch != 127 && utf8(ev->ch, b) ? b : 0;
		if (n) {
			*e = (struct msb_ev){ MSB_KEY, w, w->cv[w->keys].id, 0, mods_of(ev->mods), 0, 0, "" };
			strncpy(e->key, n, sizeof e->key - 1);
		}
		return 1;
	}
	case MV_EV_FOCUS_OUT: w->press = -1; return 0;
	}
	return 0;
}
int msb_wait(msb *M, struct msb_ev *e, int32_t ms, msb_win *modal)
{
	msb_win *wins = M->wins;
	sync(M);
	*e = (struct msb_ev){ MSB_NONE, 0, 0, 0, 0, 0, 0, "" };
	uint32_t to = ms < 0 ? MV_FOREVER : (uint32_t)ms * 1000u;
	for (int k = 0; k < MS_WINDOWS; k++) if (wins[k].w) { uint32_t t = mv_ui_timeout(wins[k].u); if (t < to) to = t; }
	struct mv_event ev;
	memset(&ev, 0, sizeof ev);
	ev.size = sizeof ev;
	struct mv_ui_act a = { sizeof a, 0, 0, 0, 0, 0 };
	int32_t r = mv_event(&ev, to);
	if (r == MV_EINTR) return -1;
	if (r != 1) {                           /* time: ui's ticks (a held arrow repeats) */
		for (int k = 0; k < MS_WINDOWS; k++)
			if (wins[k].w && mv_ui_timeout(wins[k].u) == 0 && mv_ui_event(wins[k].u, 0, &a) == 1) { act(e, &wins[k], &a); return 1; }
		return 1;
	}
	msb_win *w = 0;
	for (int k = 0; k < MS_WINDOWS && !w; k++) if (wins[k].w && wins[k].w == ev.win) w = &wins[k];
	if (!w) {                               /* not one of the windows: a dialog's (an alert, the file dialog) */
		if (modal && mv_ui_event(modal->u, &ev, &a) == 1) act(e, modal, &a);
		return 1;
	}
	switch (ev.type) {
	case MV_EV_CLOSE: e->type = MSB_CLOSE; e->win = w; return 1;
	case MV_EV_RESIZE:
		w->cw = ev.w;
		w->ch = ev.h;
		mv_ui_event(w->u, &ev, &a);     /* placed again, drawn */
		present(w, 1, 1);               /* the canvases over what ui took from the new surface */
		*e = (struct msb_ev){ MSB_RESIZE, w, 0, 0, 0, ev.w, ev.h, "" };
		return 1;
	case MV_EV_MENU:                        /* О16: the program's (MENU_BASE + id) or a drop-down's row (ui's: 1..n, 0 closed) */
		if (ev.key < MENU_BASE) { if (mv_ui_event(w->u, &ev, &a) == 1) act(e, w, &a); return 1; }
		if (!modal) { e->type = MSB_MENU; e->win = w; e->id = (int32_t)(ev.key - MENU_BASE); }
		return 1;
	}
	if (modal && input(ev.type)) return 1;  /* under a dialog: no input (a check box would still change) */
	if (canvas_input(w, &ev, e)) return 1;
	if (mv_ui_event(w->u, &ev, &a) == 1) act(e, w, &a);
	return 1;
}
uint32_t msb_ms(void) { return (uint32_t)(mv_time_us() / 1000); }
void msb_app_name(const char *name) { mv_app_name(name); }
