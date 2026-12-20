/* Malvina OS: /disk/Programs/Notepad.mvx, «Блокнот» (Б1.2, the approved sketch docs/sketches/b12-notepad.png).
 * A text in a window: edcore.c's lines, undo and search; notecore.c's rows (word wrap by the window's width), moves and
 * view; drawn here in Malvina Mono 13 or 16. Its own scroll bars (ui's has no changing range), the status line;
 * find / replace / go to line: a bar of ui elements at the bottom. Open / Save as: ui's file dialog (OS-API 70); the
 * questions: ui's alerts, in a second ui set (du) that is never built again. The OS clipboard (text/plain).
 * A file: argv[1], MV_EV_OPEN (Files), a dropped path, the recent ones. The settings: /disk/System/Settings/notepad.cfg
 * (the font, wrap, the status line, the size, the recent files). The texts: English, the catalog "notepad" (as the file:
 * Notepad.mvx; ru: apps/notepad/ru.cat). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "locale.h"
#include "l10n.h"
#include "notecore.h"
#include "keys.h"
#include "nicon.h"

static mv_catalog_t *l10n_cat;

#define CFG "/disk/System/Settings/notepad.cfg"
#define CLIP "text/plain;charset=utf-8"
#define NPATH 256
#define RECENT 5
#define SB 16                           /* a scroll bar's thickness */
#define STATUS_H 22
#define C_WHITE TH(0xFFFFFFFFu, TD_FIELD)
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF5A606Au, TD_DIM)
#define C_RULE TH(0xFFD6DAE0u, TD_SEP)
#define C_SEL TH(0xFFC4D6F0u, TD_SEL)               /* the selection (sketch: SEL) */
#define C_SEL_OFF TH(0xFFDCE0E6u, 0xFF2A3346u)           /* the window without the keyboard */
#define C_FOUND TH(0xFFFFE278u, 0xFF6A5A1Eu)             /* the other matches */
#define C_TRACK TH(0xFFECEEF2u, TD_SIDE)
#define C_THUMB TH(0xFFC4CAD4u, TD_THUMB)
#define C_THUMB_ON TH(0xFFA8B0BCu, 0xFF7486A2u)

static mv_win_t *w;
static mv_ui_t *u, *du;                 /* the bar's elements; the alerts and the file dialog */
static struct ed E;
static struct nview V = { NC_NOWRAP, 0, 0, 0, -1 };
static mv_font_t *fm, *r12, *b13, *f13;
static int32_t cw, ch;                  /* the content */
static int32_t lh, chw, asc;            /* the font's line, character width, ascent */
static mv_surface_t *ts;                /* the text drawn off the screen, then copied */
static int32_t ts_w, ts_h;
static char path[NPATH];                /* the file, "" none yet */
static int wrap = 1, fpx = 13, status_on = 1, active = 1;
static int bar;                         /* 0, B_FIND, B_REPL, B_GOTO */
enum { B_FIND = 1, B_REPL, B_GOTO };
static int text_keys = 1;               /* the keyboard is the text's (else the bar's fields') */
static char find_s[200], repl_s[200];
static int match_case;
static char recent[RECENT][NPATH];
static int nrecent;
static int32_t max_cols;                /* the longest line's columns (no wrap: the horizontal bar), grows only */
static int shown_changed = -1;          /* the title's "*" as shown */
static char msg[80];                    /* the bar's count / "replaced N" */

/* ---------------------------------------------------------------- the layout */
static int32_t bar_h(void) { return bar == B_REPL ? 64 : bar ? 34 : 0; }
static int32_t text_w(void) { return cw - SB; }
static int32_t text_h(void) { int32_t h = ch - bar_h() - (status_on ? STATUS_H : 0) - (wrap ? 0 : SB); return h < lh ? lh : h; }
static int32_t vis_rows(void) { int32_t r = (text_h() - 4) / lh; return r < 1 ? 1 : r; }
static int32_t vis_cols(void) { int32_t c = (text_w() - 10) / chw; return c < 4 ? 4 : c; }
static void set_cols(void) { V.cols = wrap ? vis_cols() : NC_NOWRAP; }

/* ---------------------------------------------------------------- the text */
static int32_t line_cols(int32_t y) { return ed_col(&E, y, E.l[y].n); }
static void cols_all(void) { max_cols = 0; for (int32_t y = 0; y < E.nl; y++) { int32_t c = line_cols(y); if (c > max_cols) max_cols = c; } }
static char *rowbuf;
static int32_t rowcap;
/* a row's text with its tabs as spaces (columns from the row's start) */
static int32_t row_text(int32_t y, int32_t s, int32_t end)
{
	const struct ed_line *l = &E.l[y];
	int32_t need = (end - s) * 1 + 8 * (end - s) + 8;
	if (need > rowcap) { char *b = realloc(rowbuf, (size_t)need); if (!b) return 0; rowbuf = b; rowcap = need; }
	int32_t n = 0, c = 0;
	for (int32_t i = s; i < end; i++) {
		if (l->s[i] == '\t') { int32_t t = (c / ED_TAB + 1) * ED_TAB; while (c < t) { rowbuf[n++] = ' '; c++; } continue; }
		rowbuf[n++] = l->s[i];
		if (((uint8_t)l->s[i] & 0xC0) != 0x80) c++;
	}
	return n;
}
static void fill(mv_surface_t *s, int32_t x, int32_t y, int32_t ww, int32_t hh, uint32_t c)
{
	if (ww <= 0 || hh <= 0) return;
	mv_rect_t r = { (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh };
	mv_fill(s, &r, c);
}
static void hbar(mv_surface_t *s, int32_t x, int32_t y, int32_t len, int32_t total, int32_t at, int32_t vert, int on)
{
	if (vert) fill(s, x, y, SB, len, C_TRACK); else fill(s, x, y, len, SB, C_TRACK);
	if (total <= 0) return;
	int32_t t = len * len / (total + len), p;
	if (t < 24) t = 24;
	if (t > len) t = len;
	p = total > 0 ? (int32_t)((int64_t)(len - t) * at / total) : 0;
	if (p > len - t) p = len - t;
	if (vert) fill(s, x + 3, y + p + 2, SB - 6, t - 4, on ? C_THUMB_ON : C_THUMB);
	else fill(s, x + p + 2, y + 3, t - 4, SB - 6, on ? C_THUMB_ON : C_THUMB);
}
static int drag_bar;                    /* 1 the vertical thumb dragged, 2 the horizontal */
static int32_t drag_off;
static void thumb_of(int vert, int32_t *p, int32_t *t)   /* the thumb's place, length */
{
	int32_t len = vert ? text_h() : text_w(), total = vert ? E.nl - 1 : max_cols, at = vert ? V.tl : V.left;
	*t = total > 0 ? len * len / (total + len) : len;
	if (*t < 24) *t = 24;
	if (*t > len) *t = len;
	*p = total > 0 ? (int32_t)((int64_t)(len - *t) * at / total) : 0;
	if (*p > len - *t) *p = len - *t;
}
static void draw_bars(void)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	int32_t th = text_h();
	hbar(s, text_w(), 0, th, E.nl - 1, V.tl, 1, drag_bar == 1);
	mv_win_update(w, &(mv_rect_t){ (int16_t)text_w(), 0, SB, (int16_t)th });
	if (!wrap) {
		hbar(s, 0, th, text_w(), max_cols, V.left, 0, drag_bar == 2);
		fill(s, text_w(), th, SB, SB, C_TRACK);
		mv_win_update(w, &(mv_rect_t){ 0, (int16_t)th, (int16_t)cw, SB });
	}
}
/* the matches of find_s on row [s, end) of line y: highlighted (the bar open) */
static void found_on_row(int32_t y, int32_t s, int32_t end, int32_t x0, int32_t yy)
{
	if (!bar || bar == B_GOTO || !find_s[0]) return;
	int32_t me, x = s;
	while (x < end && (x = nc_next_match(&E, y, x, find_s, !match_case, &me)) >= 0 && x < end) {
		int32_t c1 = nc_col(&E, y, s, x), c2 = nc_col(&E, y, s, me > end ? end : me);
		fill(ts, x0 + c1 * chw, yy, (c2 - c1) * chw, lh, C_FOUND);
		x = me;
	}
}
static void draw_text(void)
{
	int32_t tw = text_w(), th = text_h();
	if (!ts || ts_w != tw || ts_h != th) {
		if (ts) mv_surface_free(ts);
		ts = mv_surface_new((uint32_t)tw, (uint32_t)th, MV_FMT_RGB565, 0);
		ts_w = tw; ts_h = th;
		if (!ts) return;
	}
	fill(ts, 0, 0, tw, th, C_WHITE);
	int32_t sy1, sx1, sy2, sx2, sel = ed_sel(&E, &sy1, &sx1, &sy2, &sx2), rows = vis_rows() + 1;
	int32_t x0 = 6 - (wrap ? 0 : V.left * chw), y = V.tl, r = V.tr, cs, cr = nc_row(&E, E.y, E.x, V.cols, &cs);
	for (int32_t k = 0; k < rows && y < E.nl; k++) {
		int32_t s = nc_start(&E, y, r, V.cols), end = nc_next(&E, y, s, V.cols), yy = 4 + k * lh;
		int last = end >= E.l[y].n;
		found_on_row(y, s, end, x0, yy);
		if (sel && !(y < sy1 || y > sy2)) {     /* the selection on this row */
			int32_t a = y == sy1 ? sx1 : 0, b = y == sy2 ? sx2 : E.l[y].n + 1;
			if (a < s) a = s;
			if (b > end + (last ? 1 : 0)) b = end + (last ? 1 : 0);
			if (b > a || (a == s && b > s)) {
				int32_t c1 = nc_col(&E, y, s, a), c2 = nc_col(&E, y, s, b > E.l[y].n ? E.l[y].n : b) + (b > E.l[y].n ? 1 : 0);
				fill(ts, x0 + c1 * chw, yy, (c2 - c1) * chw, lh, active ? C_SEL : C_SEL_OFF);
			}
		}
		int32_t n = row_text(y, s, end);
		if (n) mv_text(ts, fm, x0, yy + asc + (lh - asc - 3) / 2, rowbuf, n, C_TXT);
		if (y == E.y && r == cr && text_keys) fill(ts, x0 + nc_col(&E, y, s, E.x) * chw - 1, yy, 2, lh, C_TXT);
		if (last) { y++; r = 0; } else r++;
	}
	mv_surface_t *ws = mv_win_surface(w);
	if (ws) {
		mv_copy(ws, 0, 0, ts, &(mv_rect_t){ 0, 0, (int16_t)tw, (int16_t)th });
		mv_win_update(w, &(mv_rect_t){ 0, 0, (int16_t)tw, (int16_t)th });
	}
	draw_bars();
}
static void draw_status(void)
{
	if (!status_on) return;
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	int32_t y = ch - STATUS_H;
	fill(s, 0, y, cw, STATUS_H, C_PAGE);
	fill(s, 0, y, cw, 1, C_RULE);
	char a[80], b[80];
	snprintf(a, sizeof a, T(40, "Line %ld, column %ld"), (long)E.y + 1, (long)ed_col(&E, E.y, E.x) + 1);
	snprintf(b, sizeof b, "UTF-8 \xC2\xB7 %s \xC2\xB7 %ld %s", E.crlf ? "CR LF" : "LF", (long)E.nl, P(60, E.nl, "line", "lines"));
	mv_text(s, r12, 8, y + 16, a, -1, C_DIM);
	mv_text(s, r12, cw - 10 - mv_text_width(r12, b, -1), y + 16, b, -1, C_DIM);
	mv_win_update(w, &(mv_rect_t){ 0, (int16_t)y, (int16_t)cw, STATUS_H });
}
static void title(void)
{
	if (shown_changed == E.changed) return;
	shown_changed = E.changed;
	char t[NPATH + 64];
	const char *b = strrchr(path, '/');
	snprintf(t, sizeof t, "%s%s \xE2\x80\x94 %s", E.changed ? "*" : "", path[0] ? (b ? b + 1 : path) : T(42, "Untitled"), T(0, "Notepad"));
	mv_win_title(w, t);
}
static void shown(void)                 /* after a change or a move: the cursor in view, drawn */
{
	if (E.y < E.nl) { int32_t c = line_cols(E.y); if (c > max_cols) max_cols = c; }
	nc_show(&E, &V, vis_rows(), vis_cols());
	draw_text();
	draw_status();
	title();
}

/* ---------------------------------------------------------------- the bar (find, replace, go to line) */
static int32_t f_find, f_up, f_down, f_case, f_count, f_close, f_repl, f_one, f_all, f_line, f_go;
static void bar_count(void)
{
	if (!bar || bar == B_GOTO) return;
	if (!msg[0] && find_s[0]) {
		int32_t at, n = nc_count(&E, find_s, !match_case, &at);
		if (!n) snprintf(msg, sizeof msg, "%s", T(43, "not found"));
		else if (at) snprintf(msg, sizeof msg, T(44, "%ld of %ld"), (long)at, (long)n);
		else snprintf(msg, sizeof msg, "%ld", (long)n);
	}
	mv_ui_text(u, f_count, msg);
}
static void build(void)                 /* the bar's elements again (its kind, the size now); the page drawn */
{
	if (u) mv_ui_free(u);
	u = mv_ui_new(w);
	f_find = f_up = f_down = f_case = f_count = f_close = f_repl = f_one = f_all = f_line = f_go = 0;
	if (!u) return;
	int32_t y = ch - (status_on ? STATUS_H : 0) - bar_h();
	struct mv_ui_item it = { .size = sizeof it };
	it.flags = MV_UI_BOTTOM;
#define ADD(kind_, x_, y_, w_, h_, text_, val_) (it.kind = (kind_), it.x = (int16_t)(x_), it.y = (int16_t)(y_), it.w = (int16_t)(w_), \
	it.h = (int16_t)(h_), it.text = (text_), it.value = (val_), mv_ui_add(u, &it))
	if (bar == B_FIND || bar == B_REPL) {
		ADD(MV_UI_LABEL, 10, y + 9, 72, 16, T(20, "Find:"), 0);
		it.max = sizeof find_s - 1;
		f_find = ADD(MV_UI_FIELD, 84, y + 5, 220, 0, find_s, 0);
		if (bar == B_REPL) {                /* Tab: Найти -> Заменить -> the buttons (the order added) */
			ADD(MV_UI_LABEL, 10, y + 39, 72, 16, T(25, "Replace:"), 0);
			it.max = sizeof repl_s - 1;
			f_repl = ADD(MV_UI_FIELD, 84, y + 35, 220, 0, repl_s, 0);
		}
		it.max = 0;
		it.hint = T(21, "Previous (Shift+F3)");
		f_up = ADD(MV_UI_BUTTON, 310, y + 5, 26, 24, "", MV_UI_MARK_UP);
		it.hint = T(22, "Next (F3)");
		f_down = ADD(MV_UI_BUTTON, 340, y + 5, 26, 24, "", MV_UI_MARK_DOWN);
		it.hint = 0;
		f_case = ADD(MV_UI_CHECK, 378, y + 9, 56, 16, T(23, "Aa"), match_case);
		f_count = ADD(MV_UI_LABEL, 440, y + 9, 150, 16, "", 0);
		it.flags = MV_UI_BOTTOM | MV_UI_RIGHT | MV_UI_CANCEL;
		it.hint = T(24, "Close (Esc)");
		f_close = ADD(MV_UI_BUTTON, cw - 34, y + 5, 26, 24, "\xC3\x97", 0);
		it.flags = MV_UI_BOTTOM;
		it.hint = 0;
		if (bar == B_REPL) {
			f_one = ADD(MV_UI_BUTTON, 310, y + 35, 100, 0, T(26, "Replace"), 0);
			f_all = ADD(MV_UI_BUTTON, 416, y + 35, 120, 0, T(27, "Replace all"), 0);
		}
	} else if (bar == B_GOTO) {
		ADD(MV_UI_LABEL, 10, y + 9, 72, 16, T(28, "Line:"), 0);
		it.max = 9;
		f_line = ADD(MV_UI_FIELD, 84, y + 5, 100, 0, "", 0);
		it.max = 0;
		f_go = ADD(MV_UI_BUTTON, 190, y + 5, 90, 0, T(29, "Go"), 0);
		it.flags = MV_UI_BOTTOM | MV_UI_RIGHT | MV_UI_CANCEL;
		it.hint = T(24, "Close (Esc)");
		f_close = ADD(MV_UI_BUTTON, cw - 34, y + 5, 26, 24, "\xC3\x97", 0);
	}
#undef ADD
	mv_ui_draw(u);
	if (bar) {                              /* the bar's rule over it */
		mv_surface_t *s = mv_win_surface(w);
		if (s) { fill(s, 0, y, cw, 1, C_RULE); mv_win_update(w, &(mv_rect_t){ 0, (int16_t)y, (int16_t)cw, 1 }); }
	}
	bar_count();
}
static void keys_to(int text)           /* the keyboard to the text or to the bar's fields */
{
	text_keys = text || !bar;
	if (u && bar) {
		struct mv_event fe = { .size = sizeof fe };
		fe.type = text_keys || !active ? MV_EV_FOCUS_OUT : MV_EV_FOCUS_IN;
		fe.win = w;
		mv_ui_event(u, &fe, 0);
	}
}
static void relayout(void)              /* the bar, the status line, wrap or the font changed */
{
	set_cols();
	build();
	keys_to(text_keys);
	shown();
}
static void bar_open(int kind)
{
	int32_t y1, x1, y2, x2;
	if ((kind == B_FIND || kind == B_REPL) && ed_sel(&E, &y1, &x1, &y2, &x2) && y1 == y2 && x2 - x1 < (int32_t)sizeof find_s) {
		memcpy(find_s, E.l[y1].s + x1, (size_t)(x2 - x1));   /* the selection: what to find */
		find_s[x2 - x1] = 0;
	}
	msg[0] = 0;
	if (bar != kind) { bar = kind; text_keys = 0; relayout(); }
	else { mv_ui_text(u, f_find ? f_find : f_line, kind == B_GOTO ? "" : find_s); bar_count(); }
	text_keys = 0;
	mv_ui_focus(u, kind == B_GOTO ? f_line : f_find);
	keys_to(0);
	draw_text();
}
static void bar_close(void)
{
	if (!bar) return;
	bar = 0;
	text_keys = 1;
	relayout();
}
static void find(int back)
{
	if (!find_s[0]) { bar_open(B_FIND); return; }
	msg[0] = 0;
	if (!(back ? ed_find_back(&E, find_s, !match_case) : ed_find(&E, find_s, !match_case))) snprintf(msg, sizeof msg, "%s", T(43, "not found"));
	V.want = -1;
	bar_count();
	shown();
}

/* ---------------------------------------------------------------- the clipboard */
static void copy(int cut)
{
	int32_t y1, x1, y2, x2;
	if (!ed_sel(&E, &y1, &x1, &y2, &x2)) return;
	ed_key(&E, K_CTRL | (cut ? 'x' : 'c'), vis_rows());
	if (E.clip && mv_clip_put(CLIP, E.clip, (uint32_t)E.nclip) < 0) mv_clip_put(CLIP, "", 0);   /* more than 64 KB: ours */
	if (cut) { V.want = -1; shown(); }
}
static void paste(void)
{
	int32_t n = mv_clip_get(CLIP, 0, 0);
	if (n <= 0) n = mv_clip_get("text/plain", 0, 0) > 0 ? -2 : n;
	char *t = 0;
	if (n > 0 && (t = malloc((size_t)n + 1))) n = mv_clip_get(CLIP, t, (uint32_t)n);
	else if (n == -2 && (n = mv_clip_get("text/plain", 0, 0)) > 0 && (t = malloc((size_t)n + 1))) n = mv_clip_get("text/plain", t, (uint32_t)n);
	else if (E.clip && E.nclip && (t = malloc((size_t)E.nclip + 1))) { memcpy(t, E.clip, (size_t)E.nclip); n = E.nclip; }
	if (!t || n <= 0) { free(t); return; }
	int32_t k = 0;
	for (int32_t i = 0; i < n; i++) if (!(t[i] == '\r' && i + 1 < n && t[i + 1] == '\n')) t[k++] = t[i];   /* CR LF: LF */
	ed_insert(&E, t, k);
	free(t);
	V.want = -1;
	shown();
}

/* ---------------------------------------------------------------- the settings, recent files */
static char cfgbuf[RECENT * (NPATH + 16) + 256];
static int32_t cfg_w = 640, cfg_h = 460;
static void cfg_read(void)
{
	int32_t fd = mv_open(CFG, MV_O_RDONLY, 0), n = fd < 0 ? fd : mv_read(fd, cfgbuf, sizeof cfgbuf - 1);
	if (fd >= 0) mv_close(fd);
	if (n <= 0) return;
	cfgbuf[n] = 0;
	for (char *ln = cfgbuf, *nl; *ln; ln = nl + 1) {
		if (!(nl = strchr(ln, '\n'))) nl = ln + strlen(ln) - 1;
		else *nl = 0;
		int v, v2;
		if (sscanf(ln, "wrap = %d", &v) == 1) wrap = v != 0;
		else if (sscanf(ln, "font = %d", &v) == 1 && (v == 13 || v == 16)) fpx = v;
		else if (sscanf(ln, "status = %d", &v) == 1) status_on = v != 0;
		else if (sscanf(ln, "size = %d %d", &v, &v2) == 2 && v >= 320 && v2 >= 200 && v <= 800 && v2 <= 600) { cfg_w = v; cfg_h = v2; }
		else if (!strncmp(ln, "recent = ", 9) && nrecent < RECENT && strlen(ln + 9) < NPATH) strcpy(recent[nrecent++], ln + 9);
	}
}
static void cfg_write(void)
{
	int n = snprintf(cfgbuf, sizeof cfgbuf, "# Notepad's settings (it writes them at its end)\nwrap = %d\nfont = %d\nstatus = %d\nsize = %ld %ld\n",
		wrap, fpx, status_on, (long)cw, (long)ch);
	for (int k = 0; k < nrecent && n < (int)sizeof cfgbuf; k++) n += snprintf(cfgbuf + n, sizeof cfgbuf - (size_t)n, "recent = %s\n", recent[k]);
	if (n > (int)sizeof cfgbuf - 1) n = (int)sizeof cfgbuf - 1;
	mv_mkdir("/disk/System/Settings", 0755);
	int32_t fd = mv_open(CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, cfgbuf, (uint32_t)n); mv_close(fd); }
}
static void menu_set(void);
static void recent_add(const char *p)
{
	int k;
	for (k = 0; k < nrecent && strcmp(recent[k], p); k++) ;
	if (k == nrecent) k = nrecent < RECENT ? nrecent++ : RECENT - 1;
	for (; k > 0; k--) strcpy(recent[k], recent[k - 1]);
	snprintf(recent[0], NPATH, "%s", p);
	menu_set();
}

/* ---------------------------------------------------------------- files */
static int32_t fdlg;                    /* the file dialog's id, 0 none */
static int fdlg_save;
static int32_t ask;                     /* the question's id (changes: save?), 0 none */
enum { A_NONE, A_NEW, A_OPEN, A_PATH, A_EXIT };
static int pending;                     /* what the question (and a Save as after it) was for */
static char pend_path[NPATH];
static int quit;
static void say(const char *what, const char *name, int32_t err)
{
	char t[NPATH + 120];
	const char *b = strrchr(name, '/');
	snprintf(t, sizeof t, "%s «%s» (%ld)", what, b ? b + 1 : name, (long)err);
	const char *ok[1] = { "OK" };
	mv_ui_alert(du, T(0, "Notepad"), t, ok, 1);
}
static void reset_view(void) { V.tl = V.tr = V.left = 0; V.want = -1; shown_changed = -1; cols_all(); }
static int load(const char *p)
{
	int32_t fd = mv_open(p, MV_O_RDONLY, 0);
	if (fd < 0) { say(T(50, "Cannot open"), p, fd); return -1; }
	struct mv_stat st = { .size = sizeof st };
	int32_t r = mv_fstat(fd, &st);
	char *t = r == 0 && st.bytes < 0x7FFFFFF0ull ? malloc((size_t)st.bytes + 1) : 0;
	int32_t n = 0;
	if (!t) { mv_close(fd); say(T(51, "Not enough memory for"), p, MV_ENOMEM); return -1; }
	while (n < (int32_t)st.bytes) {
		int32_t k = mv_read(fd, t + n, (uint32_t)((int32_t)st.bytes - n));
		if (k <= 0) { if (k < 0) n = k; break; }
		n += k;
	}
	mv_close(fd);
	if (n < 0) { free(t); say(T(50, "Cannot open"), p, n); return -1; }
	if (ed_load(&E, t, n)) { free(t); say(T(51, "Not enough memory for"), p, MV_ENOMEM); return -1; }
	free(t);
	snprintf(path, sizeof path, "%s", p);
	recent_add(p);
	reset_view();
	shown();
	return 0;
}
static int save_to(const char *p)       /* 0 written (the text unchanged since), -1 (said) */
{
	int32_t n = ed_size(&E);
	char *t = malloc((size_t)n + 1);
	if (!t) { say(T(52, "Not enough memory to save"), p, MV_ENOMEM); return -1; }
	ed_save(&E, t);
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644), k = fd;
	if (fd >= 0) { k = n ? mv_write(fd, t, (uint32_t)n) : 0; int32_t c = mv_close(fd); if (k >= 0 && c < 0) k = c; }
	free(t);
	if (k < 0 || k != n) { say(T(53, "Cannot save"), p, k < 0 ? k : MV_EIO); return -1; }
	ed_saved(&E);
	if (strcmp(path, p)) { snprintf(path, sizeof path, "%s", p); recent_add(p); }
	shown_changed = -1;
	title();
	return 0;
}
static const char *types(void) { return T(54, "Text\ttxt md log cfg ini lua bas sh\nAll files\t*"); }
static void dialog(int save)
{
	if (fdlg) return;
	struct mv_ui_file f = { sizeof f, save ? MV_UI_FILE_SAVE : 0, 0, 0, types() };
	char p[NPATH + 16];
	if (save) { snprintf(p, sizeof p, "%s", path[0] ? path : "Untitled.txt"   /* О15.5 */); f.path = p; }
	else if (path[0]) f.path = path;
	int32_t id = mv_ui_file(du, &f);
	if (id > 0) { fdlg = id; fdlg_save = save; }
}
static void act(int a);
static void then(void)                  /* the text saved / given up: what was asked for */
{
	int a = pending;
	pending = A_NONE;
	act(a);
}
static void request(int a)              /* a: if there are changes, asked first */
{
	if (ask || fdlg) return;
	if (!E.changed) { act(a); return; }
	pending = a;
	char t[NPATH + 80];
	const char *b = strrchr(path, '/');
	snprintf(t, sizeof t, T(56, "Save the changes to «%s»?"), path[0] ? (b ? b + 1 : path) : T(42, "Untitled"));
	const char *bt[3] = { T(57, "Save"), T(58, "Don't save"), T(59, "Cancel") };
	ask = mv_ui_alert(du, T(0, "Notepad"), t, bt, 3);
	if (ask <= 0) { ask = 0; pending = A_NONE; }
}
static void act(int a)
{
	switch (a) {
	case A_NEW:
		ed_load(&E, "", 0);
		path[0] = 0;
		reset_view();
		shown();
		break;
	case A_OPEN: dialog(0); break;
	case A_PATH: load(pend_path); break;
	case A_EXIT: quit = 1; break;
	}
}
static void save(int as)
{
	if (fdlg) return;
	if (path[0] && !as) save_to(path);
	else dialog(1);
}
static void dlg_act(const struct mv_ui_act *a)   /* du's answers */
{
	if (a->what != MV_UI_ANSWER) return;
	if (a->id == ask) {
		ask = 0;
		if (a->value == 0) {                    /* Save */
			if (!path[0]) { dialog(1); if (!fdlg) pending = A_NONE; return; }
			if (save_to(path) == 0) then(); else pending = A_NONE;
		} else if (a->value == 1) then();      /* Don't save */
		else pending = A_NONE;
		return;
	}
	if (a->id == fdlg) {
		fdlg = 0;
		char p[NPATH];
		if (a->value != 0 || mv_ui_file_path(du, p, sizeof p) <= 0 || strlen(p) >= sizeof p - 1) { pending = A_NONE; return; }
		if (!fdlg_save) { load(p); return; }
		if (save_to(p) == 0 && pending) then(); else pending = A_NONE;
	}
}
static void open_path(const char *p)    /* argv, Files, a drop, a recent one: relative to the folder we run in */
{
	if (!p || !p[0]) return;
	if (p[0] == '/') snprintf(pend_path, sizeof pend_path, "%s", p);
	else {
		char cwd[NPATH];
		if (mv_getcwd(cwd, sizeof cwd) < 0) strcpy(cwd, "/disk");
		snprintf(pend_path, sizeof pend_path, "%s%s%s", cwd, cwd[strlen(cwd) - 1] == '/' ? "" : "/", p);
	}
	request(A_PATH);
}

/* ---------------------------------------------------------------- the menu */
enum { M_NEW = 1001, M_OPEN, M_RECENT, M_SAVE, M_SAVEAS, M_CLOSE, M_UNDO, M_REDO, M_CUT, M_COPY, M_PASTE, M_DEL, M_ALL,
       M_FIND, M_NEXT, M_PREV, M_REPL, M_GOTO, M_WRAP, M_F13, M_F16, M_STATUS, M_ABOUT, M_R0 = 1100 };
static struct mv_menu_item menu[40];
static int nmenu;
static void item(const char *t, uint32_t id, uint16_t fl, uint8_t lv, uint32_t key, uint32_t mods)
{
	menu[nmenu++] = (struct mv_menu_item){ t, id, fl, lv, 0, key, mods, 0, 0 };
}
static void menu_set(void)
{
	nmenu = 0;
	item(T(1, "File"), 1, 0, 0, 0, 0);
	item(T(2, "New"), M_NEW, 0, 1, 0x11, MV_MOD_CTRL);
	item(T(3, "Open…"), M_OPEN, 0, 1, 0x12, MV_MOD_CTRL);
	item(T(4, "Recent"), M_RECENT, MV_MENU_SUB | (nrecent ? 0 : MV_MENU_OFF), 1, 0, 0);
	for (int k = 0; k < nrecent; k++) item(recent[k], M_R0 + (uint32_t)k, 0, 2, 0, 0);
	item("", 90, MV_MENU_SEP, 1, 0, 0);
	item(T(5, "Save"), M_SAVE, 0, 1, 0x16, MV_MOD_CTRL);
	item(T(6, "Save as…"), M_SAVEAS, 0, 1, 0x16, MV_MOD_CTRL | MV_MOD_SHIFT);
	item("", 91, MV_MENU_SEP, 1, 0, 0);
	item(T(7, "Close"), M_CLOSE, 0, 1, 0x1A, MV_MOD_CTRL);
	item(T(8, "Edit"), 2, 0, 0, 0, 0);
	item(T(9, "Undo"), M_UNDO, 0, 1, 0x1D, MV_MOD_CTRL);
	item(T(10, "Redo"), M_REDO, 0, 1, 0x1C, MV_MOD_CTRL);
	item("", 92, MV_MENU_SEP, 1, 0, 0);
	item(T(11, "Cut"), M_CUT, 0, 1, 0x1B, MV_MOD_CTRL);
	item(T(12, "Copy"), M_COPY, 0, 1, 0x06, MV_MOD_CTRL);
	item(T(13, "Paste"), M_PASTE, 0, 1, 0x19, MV_MOD_CTRL);
	item(T(14, "Delete"), M_DEL, 0, 1, 0, 0);
	item("", 93, MV_MENU_SEP, 1, 0, 0);
	item(T(15, "Select all"), M_ALL, 0, 1, 0x04, MV_MOD_CTRL);
	item("", 94, MV_MENU_SEP, 1, 0, 0);
	item(T(16, "Find…"), M_FIND, 0, 1, 0x09, MV_MOD_CTRL);
	item(T(17, "Find next"), M_NEXT, 0, 1, 0x3C, 0);
	item(T(18, "Find previous"), M_PREV, 0, 1, 0x3C, MV_MOD_SHIFT);
	item(T(19, "Replace…"), M_REPL, 0, 1, 0x0B, MV_MOD_CTRL);
	item(T(30, "Go to line…"), M_GOTO, 0, 1, 0x0A, MV_MOD_CTRL);
	item(T(31, "View"), 3, 0, 0, 0, 0);
	item(T(32, "Word wrap"), M_WRAP, wrap ? MV_MENU_CHECKED : 0, 1, 0, 0);
	item("", 95, MV_MENU_SEP, 1, 0, 0);
	item(T(33, "Font 13"), M_F13, fpx == 13 ? MV_MENU_CHECKED : 0, 1, 0, 0);
	item(T(34, "Font 16"), M_F16, fpx == 16 ? MV_MENU_CHECKED : 0, 1, 0, 0);
	item("", 96, MV_MENU_SEP, 1, 0, 0);
	item(T(35, "Status bar"), M_STATUS, status_on ? MV_MENU_CHECKED : 0, 1, 0, 0);
	item(T(36, "Help"), 4, 0, 0, 0, 0);
	item(T(37, "About"), M_ABOUT, 0, 1, 0, 0);
	if (w) mv_win_menu(w, menu, (uint32_t)nmenu);
}
static void font_set(void)
{
	if (fm) mv_font_close(fm);
	fm = mv_font_open("Malvina Mono", (uint32_t)fpx, MV_FONT_MONO);
	struct mv_font_metrics m = { .size = sizeof m };
	if (fm) mv_font_metrics(fm, &m);
	chw = m.max_advance > 0 ? m.max_advance : 8;
	lh = fpx == 16 ? 20 : 17;
	asc = m.ascent > 0 ? m.ascent : fpx;
}
static void about(void)
{
	struct mv_win_new n = { sizeof n, T(37, "About"), MV_WIN_CENTER, MV_WIN_CENTER, 318, 144, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&n);
	if (!d) return;
	mv_ui_t *au = mv_ui_new(d);
	mv_surface_t *ic = mv_surface_new(48, 48, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	int32_t ok = -1;
	if (au) {
		struct mv_ui_item it = { sizeof it, MV_UI_BUTTON, MV_UI_DEFAULT, 318 - 96, 144 - 40, 80, 0, 0, 0, 0, "OK", 0, 0, 0, 0, 0 };
		ok = mv_ui_add(au, &it);
		mv_ui_draw(au);
	}
	mv_surface_t *s = mv_win_surface(d);
	if (s) {
		if (ic) { mv_put(ic, 0, 0, nicon48, 48, 48, 96, MV_FMT_ARGB4444); mv_blend(s, 16, 16, ic, 0); }
		mv_text(s, b13, 80, 34, T(0, "Notepad"), -1, C_TXT);
		mv_text(s, f13, 80, 54, T(38, "Plain text in UTF-8"), -1, C_DIM);
		mv_text(s, f13, 80, 72, "Malvina, 2026", -1, C_DIM);
		mv_win_update(d, 0);
	}
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	for (;;) {
		int got = mv_event(&e, au ? mv_ui_timeout(au) : MV_FOREVER) == 1;
		if (got && e.win != d) continue;                /* modal */
		if (got && e.type == MV_EV_CLOSE) break;
		if (got && e.type == MV_EV_KEY_DOWN && (e.key == 0x29 || e.key == 0x28)) break;
		if (au && mv_ui_event(au, got ? &e : 0, &a) == 1 && a.id == ok && a.what == MV_UI_PRESS) break;
	}
	if (ic) mv_surface_free(ic);
	if (au) mv_ui_free(au);
	mv_win_close(d);
}
static void menu_act(uint32_t id)
{
	int field = !text_keys;                 /* the Edit menu: to the bar's field that has the keyboard */
	if (id >= M_R0 && id < M_R0 + RECENT) { if ((int)(id - M_R0) < nrecent) { char p[NPATH]; strcpy(p, recent[id - M_R0]); open_path(p); } return; }
	switch (id) {
	case M_NEW: request(A_NEW); return;
	case M_OPEN: request(A_OPEN); return;
	case M_SAVE: save(0); return;
	case M_SAVEAS: save(1); return;
	case M_CLOSE: request(A_EXIT); return;
	case M_UNDO: if (field) mv_ui_edit(u, MV_UI_UNDO); else { ed_undo(&E); V.want = -1; shown(); } return;
	case M_REDO: if (!field) { ed_redo(&E); V.want = -1; shown(); } return;
	case M_CUT: if (field) mv_ui_edit(u, MV_UI_CUT); else copy(1); return;
	case M_COPY: if (field) mv_ui_edit(u, MV_UI_COPY); else copy(0); return;
	case M_PASTE: if (field) mv_ui_edit(u, MV_UI_PASTE); else paste(); return;
	case M_DEL: if (!field) { ed_key(&E, K_DEL, vis_rows()); V.want = -1; shown(); } return;
	case M_ALL: if (field) mv_ui_edit(u, MV_UI_ALL); else { ed_key(&E, K_CTRL | 'a', vis_rows()); shown(); } return;
	case M_FIND: bar_open(bar == B_REPL ? B_REPL : B_FIND); return;
	case M_NEXT: find(0); return;
	case M_PREV: find(1); return;
	case M_REPL: bar_open(B_REPL); return;
	case M_GOTO: bar_open(B_GOTO); return;
	case M_WRAP: wrap = !wrap; V.left = 0; menu_set(); relayout(); return;
	case M_F13: case M_F16: fpx = id == M_F13 ? 13 : 16; font_set(); menu_set(); relayout(); return;
	case M_STATUS: status_on = !status_on; menu_set(); relayout(); return;
	case M_ABOUT: about(); draw_text(); return;
	}
}

/* ---------------------------------------------------------------- input */
static uint32_t key_of(const struct mv_event *e)   /* a HID key as keys.h's (not a character), 0 none */
{
	uint32_t m = (e->mods & MV_MOD_SHIFT ? K_SHIFT : 0) | (e->mods & MV_MOD_CTRL ? K_CTRL : 0) | (e->mods & MV_MOD_ALT ? K_ALT : 0);
	switch (e->key) {
	case 0x52: return m | K_UP;
	case 0x51: return m | K_DOWN;
	case 0x50: return m | K_LEFT;
	case 0x4F: return m | K_RIGHT;
	case 0x4A: return m | K_HOME;
	case 0x4D: return m | K_END;
	case 0x4B: return m | K_PGUP;
	case 0x4E: return m | K_PGDN;
	case 0x4C: return m | K_DEL;
	case 0x2A: return m | K_BS;
	case 0x28: case 0x58: return m | K_ENTER;
	case 0x2B: return m | K_TAB;
	}
	return 0;
}
static void text_key(uint32_t k)
{
	if (k == K_TAB || k == K_ENTER || k == K_BS || k == K_DEL || (k & ~K_MODS) < K_KEY) msg[0] = 0;
	int rows = (k & ~K_MODS) == K_UP || (k & ~K_MODS) == K_DOWN || (k & ~K_MODS) == K_PGUP || (k & ~K_MODS) == K_PGDN;
	if (!nc_key(&E, &V, k, vis_rows())) {
		if ((k & K_ALT) || (k & ~K_MODS) == K_ESC) return;
		ed_key(&E, k, vis_rows());
	}
	if (!rows) V.want = -1;
	if (bar && bar != B_GOTO) { msg[0] = 0; bar_count(); }
	shown();
}
static int32_t click_ms, click_y, click_x, clicks;
static int dragging;
static void at_point(int32_t px, int32_t py, int32_t *y, int32_t *x)
{
	int32_t row = py < 4 ? -1 : (py - 4) / lh, col = (px - 6 + chw / 2) / chw;
	if (row < 0) { int32_t t = V.tl, r = V.tr; nc_scroll(&E, &V, -1); row = 0; if (V.tl == t && V.tr == r) { *y = 0; *x = 0; return; } }
	if (row >= vis_rows()) { nc_scroll(&E, &V, 1); row = vis_rows() - 1; }
	nc_hit(&E, &V, row, col, y, x);
}
static int word_ch(char c) { return (uint8_t)c >= 0x80 || (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; }
static void mouse_down(const struct mv_event *e)
{
	int32_t th = text_h(), tw = text_w();
	if (e->x >= tw && e->y < th) {          /* the vertical bar: the thumb dragged, else a page */
		int32_t p, t;
		thumb_of(1, &p, &t);
		if (e->y >= p && e->y < p + t) { drag_bar = 1; drag_off = e->y - p; draw_bars(); }
		else { nc_scroll(&E, &V, e->y < p ? -(vis_rows() - 1) : vis_rows() - 1); draw_text(); }
		return;
	}
	if (!wrap && e->y >= th && e->y < th + SB && e->x < tw) {
		int32_t p, t;
		thumb_of(0, &p, &t);
		if (e->x >= p && e->x < p + t) { drag_bar = 2; drag_off = e->x - p; draw_bars(); }
		else { V.left += e->x < p ? -vis_cols() : vis_cols(); if (V.left > max_cols) V.left = max_cols; if (V.left < 0) V.left = 0; draw_text(); }
		return;
	}
	if (e->y >= th || e->x >= tw) return;
	keys_to(1);
	int32_t y, x;
	at_point(e->x, e->y, &y, &x);
	int same = e->time_ms - (uint32_t)click_ms < 400 && y == click_y && x == click_x;
	clicks = same ? clicks + 1 : 1;
	click_ms = (int32_t)e->time_ms; click_y = y; click_x = x;
	if (clicks == 2) {                      /* a word */
		const struct ed_line *l = &E.l[y];
		int32_t a = x, b = x;
		while (a > 0 && word_ch(l->s[a - 1])) a--;
		while (b < l->n && word_ch(l->s[b])) b++;
		E.ay = y; E.ax = a; E.y = y; E.x = b;
	} else if (clicks >= 3) { E.ay = y; E.ax = 0; E.y = y; E.x = E.l[y].n; }   /* the line */
	else {
		if (e->mods & MV_MOD_SHIFT) { if (E.ay < 0) { E.ay = E.y; E.ax = E.x; } }
		else { E.ay = y; E.ax = x; }
		E.y = y; E.x = x;
		dragging = 1;
	}
	E.mark = E.kept = 0; E.typing = 0;
	E.want = ed_col(&E, E.y, E.x);
	V.want = -1;
	shown();
}
static void mouse_move(const struct mv_event *e)
{
	if (drag_bar == 1) {
		int32_t p, t, len = text_h();
		thumb_of(1, &p, &t);
		int32_t np = e->y - drag_off, room = len - t;
		int32_t line = room > 0 ? (int32_t)((int64_t)np * (E.nl - 1) / room) : 0;
		if (line < 0) line = 0;
		if (line > E.nl - 1) line = E.nl - 1;
		if (line != V.tl || V.tr) { V.tl = line; V.tr = 0; draw_text(); }
		return;
	}
	if (drag_bar == 2) {
		int32_t p, t, room;
		thumb_of(0, &p, &t);
		room = text_w() - t;
		int32_t c = room > 0 ? (int32_t)((int64_t)(e->x - drag_off) * max_cols / room) : 0;
		if (c < 0) c = 0;
		if (c > max_cols) c = max_cols;
		if (c != V.left) { V.left = c; draw_text(); }
		return;
	}
	if (!dragging || !(e->buttons & 1)) { dragging = 0; return; }
	int32_t y, x;
	at_point(e->x, e->y, &y, &x);
	if (y == E.y && x == E.x) return;
	E.y = y; E.x = x;
	E.want = ed_col(&E, y, x);
	nc_show(&E, &V, vis_rows(), vis_cols());
	draw_text();
	draw_status();
}

/* ---------------------------------------------------------------- the bar's actions */
static void bar_act(const struct mv_ui_act *a)
{
	if (a->id == f_close && a->what == MV_UI_PRESS) { bar_close(); return; }
	if (a->id == f_find && a->what == MV_UI_EDIT) {   /* found as typed: from the selection's start */
		mv_ui_text_get(u, f_find, find_s, sizeof find_s);
		int32_t y1, x1, y2, x2;
		if (ed_sel(&E, &y1, &x1, &y2, &x2)) { E.y = y1; E.x = x1; E.ay = -1; }
		msg[0] = 0;
		if (find_s[0] && !ed_find(&E, find_s, !match_case)) snprintf(msg, sizeof msg, "%s", T(43, "not found"));
		bar_count();
		shown();
		return;
	}
	if ((a->id == f_find && a->what == MV_UI_ENTER) || (a->id == f_down && a->what == MV_UI_PRESS)) { find(0); return; }
	if (a->id == f_up && a->what == MV_UI_PRESS) { find(1); return; }
	if (a->id == f_case && a->what == MV_UI_CHANGE) { match_case = a->value != 0; msg[0] = 0; bar_count(); draw_text(); return; }
	if (a->id == f_repl && a->what == MV_UI_EDIT) { mv_ui_text_get(u, f_repl, repl_s, sizeof repl_s); return; }
	if ((a->id == f_one && a->what == MV_UI_PRESS) || (a->id == f_repl && a->what == MV_UI_ENTER)) {
		mv_ui_text_get(u, f_repl, repl_s, sizeof repl_s);
		msg[0] = 0;
		if (find_s[0] && nc_replace(&E, find_s, repl_s, !match_case) == 0) snprintf(msg, sizeof msg, "%s", T(43, "not found"));
		V.want = -1;
		bar_count();
		shown();
		return;
	}
	if (a->id == f_all && a->what == MV_UI_PRESS) {
		mv_ui_text_get(u, f_repl, repl_s, sizeof repl_s);
		int32_t n = nc_replace_all(&E, find_s, repl_s, !match_case);
		snprintf(msg, sizeof msg, T(45, "replaced: %ld"), (long)(n < 0 ? 0 : n));
		V.want = -1;
		bar_count();
		shown();
		return;
	}
	if ((a->id == f_line && a->what == MV_UI_ENTER) || (a->id == f_go && a->what == MV_UI_PRESS)) {
		char t[16];
		mv_ui_text_get(u, f_line, t, sizeof t);
		long n = strtol(t, 0, 10);
		if (n > 0) { ed_goto(&E, (int32_t)n); V.want = -1; }
		bar_close();
		return;
	}
}
static void bar_rule(void)               /* the line over the search bar, after ui drew it */
{
	mv_surface_t *s = bar ? mv_win_surface(w) : 0;
	if (!s) return;
	fill(s, 0, ch - (status_on ? STATUS_H : 0) - bar_h(), cw, 1, C_RULE);
	mv_win_update(w, 0);
}

static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&r12, 0, 12, 0);
	th_font(&f13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
}
int main(int argc, char **argv)
{
	l10n_cat = mv_cat_open("notepad");      /* named as its file (mvx2_local_name: the top bar, the menus) */
	if (ed_init(&E)) return 1;
	cfg_read();
	th_take();
	fonts();
	font_set();
	menu_set();
	struct mv_win_new n = { sizeof n, T(0, "Notepad"), MV_WIN_CENTER, MV_WIN_CENTER, cfg_w, cfg_h, MV_WIN_DECOR | MV_WIN_RESIZE,
	                        MV_FMT_RGB565, 255, 320, 200 };
	if (!(w = mv_win_open(&n)) || !(du = mv_ui_new(w))) return 1;
	cw = cfg_w; ch = cfg_h;
	mv_win_menu(w, menu, (uint32_t)nmenu);
	mv_win_opens(w, 1);
	mv_win_cursor(w, MV_CURSOR_TEXT);
	set_cols();
	build();
	reset_view();
	shown();
	if (argc > 1) open_path(argv[1]);
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	while (!quit) {
		uint32_t t1 = u ? mv_ui_timeout(u) : MV_FOREVER, t2 = mv_ui_timeout(du);
		int got = mv_event(&e, t1 < t2 ? t1 : t2) == 1;
		if (th_new()) { fonts(); if (u) mv_ui_draw(u); bar_rule(); shown(); }
		if (!got) {
			if (u && mv_ui_event(u, 0, &a) == 1) bar_act(&a);
			if (mv_ui_event(du, 0, &a) == 1) dlg_act(&a);
			continue;
		}
		if (e.win != w) {                       /* the alerts', the file dialog's */
			if (mv_ui_event(du, &e, &a) == 1) dlg_act(&a);
			continue;
		}
		switch (e.type) {
		case MV_EV_CLOSE: request(A_EXIT); break;
		case MV_EV_RESIZE:
			cw = e.w; ch = e.h;
			set_cols();
			if (u) mv_ui_event(u, &e, &a);  /* the bar placed again, the page drawn */
			bar_rule();
			shown();
			break;
		case MV_EV_FOCUS_IN: case MV_EV_FOCUS_OUT:
			active = e.type == MV_EV_FOCUS_IN;
			if (u && !text_keys) mv_ui_event(u, &e, &a);
			draw_text();
			break;
		case MV_EV_MENU: menu_act(e.key); break;
		case MV_EV_OPEN: case MV_EV_DROP: open_path(e.text); break;
		case MV_EV_KEY_DOWN: {
			if (!text_keys) {
				if (u && mv_ui_event(u, &e, &a) == 1) bar_act(&a);
				break;
			}
			if (e.key == 0x29 && bar) { bar_close(); break; }   /* Esc: the bar closed */
			uint32_t k = key_of(&e);
			if (k) text_key(k);
			break;
		}
		case MV_EV_CHAR:
			if (!text_keys) { if (u && mv_ui_event(u, &e, &a) == 1) bar_act(&a); break; }
			if (e.ch >= 0x20 && e.ch != 0x7F && !(e.mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI))) text_key(e.ch);
			break;
		case MV_EV_BUTTON_DOWN:
			if (e.button != 1) break;
			if (bar && e.y >= ch - (status_on ? STATUS_H : 0) - bar_h() && e.y < ch - (status_on ? STATUS_H : 0)) {
				keys_to(0);
				if (u && mv_ui_event(u, &e, &a) == 1) bar_act(&a);
				draw_text();
				break;
			}
			mouse_down(&e);
			break;
		case MV_EV_BUTTON_UP:
			if (drag_bar) { drag_bar = 0; draw_bars(); }
			dragging = 0;
			if (u && mv_ui_event(u, &e, &a) == 1) bar_act(&a);
			break;
		case MV_EV_MOUSE_MOVE:
			if (drag_bar || dragging) mouse_move(&e);
			else if (u && mv_ui_event(u, &e, &a) == 1) bar_act(&a);
			break;
		case MV_EV_WHEEL:
			nc_scroll(&E, &V, e.dy > 0 ? -3 : 3);
			draw_text();
			break;
		default:
			if (u && mv_ui_event(u, &e, &a) == 1) bar_act(&a);
		}
	}
	cfg_write();
	if (u) mv_ui_free(u);
	mv_ui_free(du);
	mv_win_close(w);
	ed_free(&E);
	return 0;
}
