/* Malvina OS: mvscript's machine (О10.3, msb.h): a window of wm with a set of ui elements. Windows open hidden and
 * show when first drawn (the pump, a dialog, msb_sync): no empty frame, no redraw per element added. */
#include <string.h>
#include "exec.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "mvscript.h"
#include "msb.h"

_Static_assert(MS_RIGHT == MV_UI_RIGHT && MS_BOTTOM == MV_UI_BOTTOM && MS_WIDE == MV_UI_WIDE && MS_TALL == MV_UI_TALL
               && MS_OFF == MV_UI_OFF && MS_DEFAULT == MV_UI_DEFAULT && MS_CANCEL == MV_UI_CANCEL
               && MS_HIDDEN == MV_UI_HIDDEN && MS_MULTI == MV_UI_MULTI, "mvscript's flags are ui's");
_Static_assert(MS_LABEL == MV_UI_LABEL && MS_LIST == MV_UI_LIST && MS_TABS == MV_UI_TABS && MS_DROP == MV_UI_DROP
               && MS_TABLE == MV_UI_TABLE && MS_NUMBER == MV_UI_NUMBER && MS_PROGRESS == MV_UI_PROGRESS
               && MS_SLIDER == MV_UI_SLIDER && MS_CANVAS == MV_UI_OWN && MSB_ANSWER == MV_UI_ANSWER, "kinds are ui's");
_Static_assert(MSB_CTRL == MV_MOD_CTRL && MSB_SHIFT == MV_MOD_SHIFT && MSB_ALT == MV_MOD_ALT, "mods are wm's");

struct msb_win {
	mv_win_t *w;
	mv_ui_t *u;
	uint8_t stale;                  /* elements added since its last drawing */
	uint8_t shown;
};
static msb_win wins[MS_WINDOWS];

static int err(int32_t e) { return e == MV_ENOMEM ? MS_ENOMEM : e == MV_EBUSY ? MS_EBUSY : MS_EARG; }

msb_win *msb_open(const char *title, int32_t w, int32_t h, int resize)
{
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
	wins[k] = (msb_win){ win, u, 1, 0 };
	return &wins[k];
}
void msb_close(msb_win *w)
{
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
	if (it->kind == MS_CANVAS) {            /* the program's place starts white (О10.4 draws in it) */
		mv_surface_t *s = mv_win_surface(w->w);
		if (s) mv_fill(s, &(mv_rect_t){ (int16_t)it->x, (int16_t)it->y, (int16_t)it->w, (int16_t)it->h }, MV_RGB(255, 255, 255));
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
int msb_show(msb_win *w, int32_t id, int on) { int32_t e = mv_ui_show(w->u, id, on); return e < 0 ? err(e) : 0; }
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
int msb_menu(msb_win *w, const struct msb_menu *m, int32_t n)
{
	struct mv_menu_item k[MV_MENU_ITEMS];
	if (n > MV_MENU_ITEMS) return MS_EFULL;
	for (int32_t i = 0; i < n; i++)
		k[i] = (struct mv_menu_item){ m[i].text, m[i].id, (uint16_t)(m[i].sep ? MV_MENU_SEP : 0), (uint8_t)m[i].level, 0,
		                              m[i].key, m[i].mods, 0, 0 };
	int32_t e = mv_win_menu(w->w, k, (uint32_t)n);
	return e < 0 ? err(e) : 0;
}
static void sync(void)                  /* the windows with new elements drawn (and shown the first time) */
{
	for (int k = 0; k < MS_WINDOWS; k++) {
		msb_win *w = &wins[k];
		if (!w->w || !w->stale) continue;
		w->stale = 0;
		mv_ui_draw(w->u);
		if (!w->shown) { w->shown = 1; mv_win_show(w->w, 2); }
	}
}
void msb_sync(void) { sync(); }
int32_t msb_alert(msb_win *w, const char *title, const char *text, const char *const *buttons, int32_t n)
{
	sync();
	int32_t id = mv_ui_alert(w->u, title, text, buttons, (uint32_t)n);
	return id < 0 ? err(id) : id;
}
int32_t msb_file(msb_win *w, int save, const char *path, const char *types)
{
	sync();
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
	*e = (struct msb_ev){ MSB_ACT, w, a->id, (int32_t)a->what, a->value, a->x, a->y };
}
int msb_wait(struct msb_ev *e, int32_t ms, msb_win *modal)
{
	sync();
	*e = (struct msb_ev){ MSB_NONE, 0, 0, 0, 0, 0, 0 };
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
		mv_ui_event(w->u, &ev, &a);     /* placed again, drawn */
		*e = (struct msb_ev){ MSB_RESIZE, w, 0, 0, 0, ev.w, ev.h };
		return 1;
	case MV_EV_MENU:
		if (!modal && ev.key) { e->type = MSB_MENU; e->win = w; e->id = (int32_t)ev.key; }
		return 1;
	}
	if (modal && input(ev.type)) return 1;  /* under a dialog: no input (a check box would still change) */
	if (mv_ui_event(w->u, &ev, &a) == 1) act(e, w, &a);
	return 1;
}
uint32_t msb_ms(void) { return (uint32_t)(mv_time_us() / 1000); }
void msb_app_name(const char *name) { mv_app_name(name); }
