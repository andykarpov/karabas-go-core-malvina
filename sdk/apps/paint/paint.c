/* Malvina OS: /disk/Programs/Paint.mvx, «Рисовалка» (Б1.4, the approved sketch docs/sketches/b14-paint.png).
 * The canvas: RGB565 in SRAM (the CPU draws: paintcore.c's spans; the video memory is slower to it, HW.md), up to
 * 800 x 600; on the screen the rectangles changed (mv_put, zoom 2 / 4: rows widened here, a grid at 400 %). Beside it in
 * the video memory "ref": the canvas as of the last finished step; a step's rectangle is copied from it first (the
 * blitter) as its undo, so undo / redo swap the rectangle (20 steps, 2 MB at most); PNG is saved from it
 * (mv_image_save), BMP 24 bits from the canvas here. Shapes being dragged: drawn on the screen only (the same spans by
 * mv_fill), the canvas only when let go. Tools: pencil, brush, spray, eraser, fill, pipette, line, rectangle,
 * ellipse, polygon; the left button the main colour, the right the background. Opening: mv_image_load_ex, shown band
 * by band. The settings: /disk/System/Settings/paint.cfg (the size, the grid, the recent files). The texts: English,
 * the catalog "paint" (as the file: Paint.mvx; ru: apps/paint/ru.cat). */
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
#include "paintcore.h"
#include "paintart.h"

static mv_catalog_t *l10n_cat;

#define CFG "/disk/System/Settings/paint.cfg"
#define NPATH 256
#define RECENT 5
#define PANEL 66                        /* the tools on the left */
#define PALH 44                         /* the palette at the bottom */
#define STH 22                          /* the status line under it */
#define SB 15                           /* a scroll bar */
#define UNDO_MAX 20
#define UNDO_BYTES (2u << 20)
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_RULE TH(0xFFD6DAE0u, TD_SEP)
#define C_GROUND TH(0xFFC4C8D0u, 0xFF151C2Au)
#define C_SHADOW TH(0xFFA0A4ACu, 0xFF0A0F18u)
#define C_SEL TH(0xFFD6E2F4u, TD_SEL)
#define C_ACC TH(0xFF3C5A8Cu, TD_ACC)
#define C_ACC_L TH(0xFF5474AAu, 0xFF8CB0F0u)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF646A74u, TD_DIM)
#define C_INK TH(0xFF323842u, TD_TXT)
#define C_SWF TH(0xFF969CA6u, TD_LINE)               /* a swatch's frame */
#define C_SWF2 TH(0xFF5A606Au, TD_LINE)
#define C_WHITE TH(0xFFFFFFFFu, TD_FIELD)
#define C_TRACK TH(0xFFECEEF2u, TD_SIDE)
#define C_TRACK_L TH(0xFFD2D6DCu, TD_SEP)
#define C_THUMB TH(0xFFB0B8C4u, TD_THUMB)
#define C_LINE TH(0xFF969EAAu, TD_LINE)

enum { T_PENCIL, T_BRUSH, T_ERASER, T_FILL, T_LINE, T_RECT, T_ELLIPSE, T_PIPETTE, T_SPRAY, T_POLY };
static const int32_t SIZES[4] = { 2, 4, 8, 14 }, THICK[3] = { 1, 3, 5 };

static mv_win_t *w;
static mv_ui_t *du;                     /* the alerts, the file dialog */
static mv_font_t *r12, *f13, *b13;
static int32_t cw, ch;                  /* the content */
static uint16_t *pix;                   /* the canvas */
static struct pc_canvas cv;
static mv_surface_t *ref;               /* the canvas as of the last step, in the video memory */
static mv_surface_t *s_tools, *s_opts, *s_sizes, *s_cur;
static int tool = T_PENCIL, prev_tool = T_PENCIL, size_k = 1, mode = PC_OUTLINE, thick_k;
static uint16_t fg = 0x0000, bg = 0xFFFF;
static int zoom = 1, grid = 1;
static int32_t sx, sy;                  /* the canvas' pixel at the view's top left */
static int32_t vw, vh, ox, oy;          /* the view (without the bars), the canvas in it */
static int hbar, vbar;
static int changed, save_as_only;       /* save_as_only: opened reduced / JPEG / with alpha: Save asks for a name */
static char path[NPATH];
static char recent[RECENT][NPATH];
static int nrecent;
static int32_t cfg_w = 778, cfg_h = 496;
static const char *cost_file;           /* PAINT_COST (the test): costs written there, a line each */
static int32_t px_x = -1, px_y = -1;    /* the pointer on the canvas (-1: not over it) */

static int32_t clampi(int32_t v, int32_t a, int32_t b) { return v < a ? a : v > b ? b : v; }

/* ---------------------------------------------------------------- the layout */
static void layout(void)
{
	int32_t aw = cw - PANEL, ah = ch - PALH - STH, zw = cv.w * zoom, zh = cv.h * zoom;
	vbar = zh > ah;
	hbar = zw > aw - (vbar ? SB : 0);
	vbar = zh > ah - (hbar ? SB : 0);
	vw = aw - (vbar ? SB : 0);
	vh = ah - (hbar ? SB : 0);
	if (vw < 1) vw = 1;
	if (vh < 1) vh = 1;
	ox = zw < vw ? (vw - zw) / 2 : 0;
	oy = zh < vh ? (vh - zh) / 2 : 0;
	sx = clampi(sx, 0, cv.w - vw / zoom > 0 ? cv.w - vw / zoom : 0);
	sy = clampi(sy, 0, cv.h - vh / zoom > 0 ? cv.h - vh / zoom : 0);
}
static int32_t fdiv(int32_t a, int32_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static int32_t to_cx(int32_t x) { return fdiv(x - PANEL - ox, zoom) + sx; }   /* the content -> the canvas */
static int32_t to_cy(int32_t y) { return fdiv(y - oy, zoom) + sy; }
static int in_view(int32_t x, int32_t y) { return x >= PANEL && x < PANEL + vw && y >= 0 && y < vh; }

static void fill(mv_surface_t *s, int32_t x, int32_t y, int32_t ww, int32_t hh, uint32_t c)
{
	mv_rect_t r = { (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh };
	mv_fill(s, &r, c);
}
static void frame(mv_surface_t *s, int32_t x, int32_t y, int32_t ww, int32_t hh, uint32_t c)
{
	mv_rect_t r = { (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh };
	mv_frame(s, &r, c);
}
static void update(int32_t x, int32_t y, int32_t ww, int32_t hh)
{
	mv_rect_t r = { (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh };
	mv_win_update(w, &r);
}

/* ---------------------------------------------------------------- the canvas on the screen */
static uint16_t *strip;                 /* rows widened for zoom 2 / 4 */
static int32_t strip_w;
#define STRIP_ROWS 16
static void show(struct pc_rect r)      /* canvas rectangle r drawn again (the bars' corner kept) */
{
	mv_surface_t *s = mv_win_surface(w);
	int32_t cx1 = sx + (vw + zoom - 1) / zoom - 1, cy1 = sy + (vh + zoom - 1) / zoom - 1;
	if (r.x0 < sx) r.x0 = sx;
	if (r.y0 < sy) r.y0 = sy;
	if (r.x1 > cx1) r.x1 = cx1;
	if (r.y1 > cy1) r.y1 = cy1;
	if (r.x0 < 0) r.x0 = 0;
	if (r.y0 < 0) r.y0 = 0;
	if (r.x1 > cv.w - 1) r.x1 = cv.w - 1;
	if (r.y1 > cv.h - 1) r.y1 = cv.h - 1;
	if (!s || r.x0 > r.x1 || r.y0 > r.y1) return;
	int32_t X = PANEL + ox + (r.x0 - sx) * zoom, Y = oy + (r.y0 - sy) * zoom;
	int32_t W = (r.x1 - r.x0 + 1) * zoom, H = (r.y1 - r.y0 + 1) * zoom;
	if (X + W > PANEL + vw) W = PANEL + vw - X;
	if (Y + H > vh) H = vh - Y;
	if (W <= 0 || H <= 0) return;
	if (zoom == 1) mv_put(s, X, Y, pix + r.y0 * cv.w + r.x0, (uint32_t)W, (uint32_t)H, (uint32_t)cv.w * 2, MV_FMT_RGB565);
	else {
		if (strip_w < W) {
			free(strip);
			strip = malloc((size_t)W * STRIP_ROWS * 2);
			strip_w = strip ? W : 0;
			if (!strip) return;
		}
		int g = grid && zoom >= 4, n = 0;
		int32_t y0 = Y;
		for (int32_t yy = 0; yy < H; yy++) {
			int32_t cy = r.y0 + yy / zoom, sub = yy % zoom;
			uint16_t *o = strip + n * W;
			if (sub == 0 || (g && sub == 1)) pc_zoom_row(pix + cy * cv.w + r.x0, W, zoom, g, g && sub == 0, o);
			else memcpy(o, o - W, (size_t)W * 2);
			if (++n == STRIP_ROWS || yy == H - 1) {
				mv_put(s, X, y0, strip, (uint32_t)W, (uint32_t)n, (uint32_t)W * 2, MV_FMT_RGB565);
				y0 += n;
				n = 0;
			}
		}
	}
	update(X, Y, W, H);
}
static void show_all(void) { struct pc_rect r = { 0, 0, cv.w - 1, cv.h - 1 }; show(r); }

static void thumb(int32_t len, int32_t total, int32_t view, int32_t at, int32_t *p, int32_t *t)
{
	int32_t L = len - 4;
	*t = total > 0 ? L * view / total : L;
	if (*t < 16) *t = 16;
	if (*t > L) *t = L;
	int32_t m = total - view;
	*p = m > 0 ? (L - *t) * at / m : 0;
}
static void draw_bars(void)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	int32_t p, t;
	if (vbar) {
		int32_t x = PANEL + vw;
		fill(s, x, 0, SB, vh, C_TRACK);
		fill(s, x, 0, 1, vh, C_TRACK_L);
		thumb(vh, cv.h, vh / zoom, sy, &p, &t);
		fill(s, x + 3, 2 + p, 9, t, C_THUMB);
	}
	if (hbar) {
		fill(s, PANEL, vh, vw, SB, C_TRACK);
		fill(s, PANEL, vh, vw, 1, C_TRACK_L);
		thumb(vw, cv.w, vw / zoom, sx, &p, &t);
		fill(s, PANEL + 2 + p, vh + 3, t, 9, C_THUMB);
	}
	if (hbar && vbar) fill(s, PANEL + vw, vh, SB, SB, C_TRACK);
}
static void draw_view(void)             /* the ground, the shadow, the canvas, the bars */
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	int32_t ah = ch - PALH - STH;
	fill(s, PANEL, 0, cw - PANEL, ah, C_GROUND);
	if (ox > 0 || oy > 0) {
		int32_t zw = cv.w * zoom, zh = cv.h * zoom;
		mv_rect_t c = { PANEL, 0, (int16_t)vw, (int16_t)vh };
		mv_clip(s, &c);
		fill(s, PANEL + ox + 3, oy + 3, zw, zh, C_SHADOW);
		mv_clip(s, 0);
	}
	draw_bars();
	update(PANEL, 0, cw - PANEL, ah);
	show_all();
}

/* ---------------------------------------------------------------- the panel, the palette, the status line */
static int is_brush(int t) { return t == T_BRUSH || t == T_ERASER || t == T_SPRAY; }
static int is_shape(int t) { return t == T_RECT || t == T_ELLIPSE || t == T_POLY; }
static void icon(mv_surface_t *s, mv_surface_t *from, int k, int32_t side, int32_t x, int32_t y)
{
	mv_rect_t r = { (int16_t)(k * side), 0, (int16_t)side, (int16_t)side };
	mv_blend(s, x, y, from, &r);
}
static void option_box(mv_surface_t *s, int32_t y, int32_t h, int on)
{
	if (!on) return;
	fill(s, 6, y, 54, h, C_SEL);
	frame(s, 6, y, 54, h, C_ACC);
}
#define OPT_Y 168
static void draw_panel(void)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	int32_t h = ch - PALH - STH;
	fill(s, 0, 0, PANEL, h, C_PAGE);
	fill(s, PANEL - 1, 0, 1, h, C_RULE);
	for (int k = 0; k < 10; k++) {
		int t = TOOL_ORDER[k];
		int32_t x = 4 + (k % 2) * 30, y = 6 + (k / 2) * 30;
		if (t == tool) { fill(s, x, y, 28, 28, C_SEL); frame(s, x, y, 28, 28, C_ACC); }
		icon(s, s_tools, t, 20, x + 4, y + 4);
	}
	fill(s, 6, 160, 54, 1, C_RULE);
	if (is_brush(tool))
		for (int k = 0; k < 4; k++) { option_box(s, OPT_Y + k * 26, 24, k == size_k); icon(s, s_sizes, k, 24, 21, OPT_Y + k * 26); }
	if (is_shape(tool)) {
		for (int k = 0; k < 3; k++) { option_box(s, OPT_Y + k * 26, 24, k == mode); icon(s, s_opts, k, 20, 23, OPT_Y + k * 26 + 2); }
		fill(s, 6, OPT_Y + 82, 54, 1, C_RULE);
	}
	if (is_shape(tool) || tool == T_LINE) {
		int32_t y0 = tool == T_LINE ? OPT_Y : OPT_Y + 90;
		for (int k = 0; k < 3; k++) {
			int32_t y = y0 + k * 22;
			option_box(s, y, 20, k == thick_k);
			fill(s, 14, y + 10 - THICK[k] / 2, 38, THICK[k], C_INK);
		}
	}
	update(0, 0, PANEL, h);
}
static void draw_palette(void)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	int32_t y = ch - PALH - STH;
	fill(s, 0, y, cw, PALH, C_PAGE);
	fill(s, 0, y, cw, 1, C_RULE);
	fill(s, 22, y + 15, 22, 22, pc_argb(bg));
	frame(s, 22, y + 15, 22, 22, C_SWF2);
	fill(s, 10, y + 6, 22, 22, pc_argb(fg));
	frame(s, 10, y + 6, 22, 22, C_SWF2);
	frame(s, 9, y + 5, 24, 24, 0xFFFFFFFFu);
	for (int k = 0; k < 28; k++) {
		int32_t x = 62 + (k % 14) * 20, yy = y + 4 + (k / 14) * 19;
		uint32_t c = 0xFF000000u | PAL[k];
		fill(s, x, yy, 17, 17, c);
		frame(s, x, yy, 17, 17, C_SWF);
		if (pc_565(c) == fg) frame(s, x - 2, yy - 2, 21, 21, C_ACC);
	}
	update(0, y, cw, PALH);
}
static char st_left[160], st_right[96];
static int32_t st_prog = -1;            /* 0..1000: the opening's progress bar */
static void draw_status(void)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	int32_t y = ch - STH;
	fill(s, 0, y, cw, STH, C_PAGE);
	fill(s, 0, y, cw, 1, C_RULE);
	mv_text(s, r12, 8, y + 16, st_left, -1, C_DIM);
	if (st_prog >= 0) {
		int32_t x = cw - 220;
		fill(s, x, y + 4, 200, 14, C_WHITE);
		frame(s, x, y + 4, 200, 14, C_LINE);
		fill(s, x + 2, y + 6, 196 * st_prog / 1000, 10, C_ACC);
	} else mv_text(s, r12, cw - 8 - mv_text_width(r12, st_right, -1), y + 16, st_right, -1, C_DIM);
	update(0, y, cw, STH);
}
static const char *tool_name(int t)
{
	switch (t) {
	case T_PENCIL: return T(40, "Pencil");
	case T_BRUSH: return T(41, "Brush");
	case T_ERASER: return T(42, "Eraser");
	case T_FILL: return T(43, "Fill");
	case T_LINE: return T(44, "Line");
	case T_RECT: return T(45, "Rectangle");
	case T_ELLIPSE: return T(46, "Ellipse");
	case T_PIPETTE: return T(47, "Pipette");
	case T_SPRAY: return T(48, "Spray");
	default: return T(49, "Polygon");
	}
}
static const char *tool_hint(int t)
{
	switch (t) {
	case T_PENCIL: case T_BRUSH: return T(50, "left — main colour, right — background");
	case T_ERASER: return T(51, "paints with the background colour");
	case T_FILL: return T(52, "a click fills the area of one colour");
	case T_LINE: return T(53, "Shift — by 45°, Esc — cancel");
	case T_RECT: return T(54, "Shift — square, Esc — cancel");
	case T_ELLIPSE: return T(55, "Shift — circle, Esc — cancel");
	case T_PIPETTE: return T(50, "left — main colour, right — background");
	case T_SPRAY: return T(57, "hold the button");
	default: return T(58, "clicks — corners, a double click or Enter — close");
	}
}
static void hint(void)
{
	if (zoom > 1) snprintf(st_left, sizeof st_left, T(59, "%s (%d %%): wheel — scroll, Ctrl+wheel — zoom"), tool_name(tool), zoom * 100);
	else snprintf(st_left, sizeof st_left, "%s: %s", tool_name(tool), tool_hint(tool));
}
enum { D_NONE, D_FREE, D_SHAPE, D_SPRAY, D_POLY, D_VBAR, D_HBAR };
static int drag;                        /* what the pointer drags */
static int32_t ax, ay, bx, by;          /* a shape: from, to */
static void where(void)
{
	char sz[40];
	snprintf(sz, sizeof sz, "%ld × %ld · %d %%", (long)cv.w, (long)cv.h, zoom * 100);
	if (drag == D_SHAPE && tool != T_LINE)
		snprintf(st_right, sizeof st_right, "%ld, %ld → %ld × %ld · %s", (long)(ax < bx ? ax : bx), (long)(ay < by ? ay : by),
		         (long)(ax < bx ? bx - ax + 1 : ax - bx + 1), (long)(ay < by ? by - ay + 1 : ay - by + 1), sz);
	else if (px_x >= 0) snprintf(st_right, sizeof st_right, "%ld, %ld · %s", (long)px_x, (long)px_y, sz);
	else snprintf(st_right, sizeof st_right, "%s", sz);
}
static void status(void) { hint(); where(); draw_status(); }
static void title(void)
{
	char t[NPATH + 64];
	const char *b = strrchr(path, '/');
	snprintf(t, sizeof t, "%s%s — %s", changed ? "*" : "", path[0] ? (b ? b + 1 : path) : T(60, "Untitled"), T(0, "Paint"));
	mv_win_title(w, t);
}
static void draw_all(void)
{
	layout();
	draw_panel();
	draw_palette();
	status();
	draw_view();
}

/* ---------------------------------------------------------------- the cursor */
static int cur_kind = -1;               /* 0 the arrow, 1 the cross, 2.. a ring that wide */
static void cursor_at(int32_t x, int32_t y)
{
	int k = 0;
	if (in_view(x, y)) {
		k = 1;
		if (tool == T_BRUSH || tool == T_ERASER) k = SIZES[size_k] * zoom;
		else if (tool == T_SPRAY) k = (2 * SIZES[size_k] + 1) * zoom;
		if (k > 30) k = 30;
		if (k < 6 && k != 1) k = 1;
	}
	if (k == cur_kind) return;
	cur_kind = k;
	if (!k || !s_cur) { mv_win_cursor(w, MV_CURSOR_ARROW); return; }
	static uint16_t px[32 * 32];
	if (k == 1) pc_cursor_cross(px);
	else pc_cursor_ring(px, k);
	mv_put(s_cur, 0, 0, px, 32, 32, 64, MV_FMT_ARGB4444);
	mv_win_cursor_image(w, s_cur, 16, 16);
}

/* ---------------------------------------------------------------- undo */
struct step { mv_surface_t *s; int32_t x, y, w, h; };
static struct step steps[UNDO_MAX];
static int nsteps, cur_step;            /* steps[0 .. cur_step - 1] undone by Undo, the rest by Redo */
static uint32_t step_bytes;
static void menu_state(void);
static void steps_drop(int from)        /* from .. the end */
{
	for (int k = from; k < nsteps; k++) { step_bytes -= (uint32_t)(steps[k].w * steps[k].h * 2); mv_surface_free(steps[k].s); }
	nsteps = from;
	if (cur_step > nsteps) cur_step = nsteps;
}
static void steps_oldest(void)
{
	if (!nsteps) return;
	step_bytes -= (uint32_t)(steps[0].w * steps[0].h * 2);
	mv_surface_free(steps[0].s);
	memmove(steps, steps + 1, (size_t)(nsteps - 1) * sizeof steps[0]);
	nsteps--;
	if (cur_step) cur_step--;
}
static void ref_put(int32_t x, int32_t y, int32_t ww, int32_t hh)
{
	if (ref) mv_put(ref, x, y, pix + y * cv.w + x, (uint32_t)ww, (uint32_t)hh, (uint32_t)cv.w * 2, MV_FMT_RGB565);
}
static void commit(struct pc_rect r)    /* the canvas changed in r: a step */
{
	if (r.x0 < 0) r.x0 = 0;
	if (r.y0 < 0) r.y0 = 0;
	if (r.x1 > cv.w - 1) r.x1 = cv.w - 1;
	if (r.y1 > cv.h - 1) r.y1 = cv.h - 1;
	if (r.x0 > r.x1 || r.y0 > r.y1) return;
	int32_t ww = r.x1 - r.x0 + 1, hh = r.y1 - r.y0 + 1;
	uint32_t b = (uint32_t)(ww * hh * 2);
	steps_drop(cur_step);
	while (nsteps && (nsteps == UNDO_MAX || step_bytes + b > UNDO_BYTES)) steps_oldest();
	mv_surface_t *s = b <= UNDO_BYTES && ref ? mv_surface_new((uint32_t)ww, (uint32_t)hh, MV_FMT_RGB565, 0) : 0;
	while (!s && nsteps && ref) { steps_oldest(); s = mv_surface_new((uint32_t)ww, (uint32_t)hh, MV_FMT_RGB565, 0); }
	if (s) {
		mv_rect_t from = { (int16_t)r.x0, (int16_t)r.y0, (int16_t)ww, (int16_t)hh };
		mv_copy(s, 0, 0, ref, &from);
		mv_sync();
		steps[nsteps++] = (struct step){ s, r.x0, r.y0, ww, hh };
		cur_step = nsteps;
		step_bytes += b;
	} else steps_drop(0);                   /* no memory for it: the older ones would not join up */
	ref_put(r.x0, r.y0, ww, hh);
	if (!changed) { changed = 1; title(); }
	menu_state();
}
static void undo(int redo)
{
	if (redo ? cur_step >= nsteps : cur_step <= 0) return;
	struct step *p = &steps[redo ? cur_step : cur_step - 1];
	mv_rect_t all = { 0, 0, (int16_t)p->w, (int16_t)p->h }, at = { (int16_t)p->x, (int16_t)p->y, (int16_t)p->w, (int16_t)p->h };
	mv_sync();
	mv_get(p->s, &all, pix + p->y * cv.w + p->x, (uint32_t)cv.w * 2);   /* the other pixels into the canvas */
	mv_copy(p->s, 0, 0, ref, &at);          /* these into the step */
	mv_sync();
	ref_put(p->x, p->y, p->w, p->h);
	cur_step += redo ? 1 : -1;
	struct pc_rect r = { p->x, p->y, p->x + p->w - 1, p->y + p->h - 1 };
	show(r);
	if (!changed) { changed = 1; title(); }
	menu_state();
}

/* ---------------------------------------------------------------- the canvas: new, size */
static int canvas_set(int32_t nw, int32_t nh, uint16_t c, int keep)   /* 0, -1 no memory (the old one kept) */
{
	uint16_t *np = malloc((size_t)nw * (size_t)nh * 2);
	mv_surface_t *nr = np ? mv_surface_new((uint32_t)nw, (uint32_t)nh, MV_FMT_RGB565, 0) : 0;
	if (!np || !nr) { free(np); return -1; }
	if (keep && pix) pc_resize(&cv, np, nw, nh, c);
	else for (int32_t k = 0; k < nw * nh; k++) np[k] = c;
	free(pix);
	if (ref) mv_surface_free(ref);
	pix = np; ref = nr;
	pc_canvas_init(&cv, pix, nw, nh);
	ref_put(0, 0, nw, nh);
	steps_drop(0);
	cur_step = 0;
	sx = sy = 0;
	px_x = px_y = -1;
	menu_state();
	return 0;
}

/* ---------------------------------------------------------------- shapes dragged: on the screen only */
struct pv { struct pc_sink k; struct pc_rect r; mv_surface_t *s; };
static void pv_span(struct pc_sink *k, int32_t y, int32_t x0, int32_t x1, uint16_t c)
{
	struct pv *p = (struct pv *)k;
	if (y < 0 || y >= cv.h) return;
	if (x0 < 0) x0 = 0;
	if (x1 > cv.w - 1) x1 = cv.w - 1;
	if (x0 > x1) return;
	pc_rect_add(&p->r, x0, y, x1, y);
	int32_t X = PANEL + ox + (x0 - sx) * zoom, Y = oy + (y - sy) * zoom, W = (x1 - x0 + 1) * zoom, H = zoom;
	if (X < PANEL) { W -= PANEL - X; X = PANEL; }
	if (X + W > PANEL + vw) W = PANEL + vw - X;
	if (Y < 0) { H += Y; Y = 0; }
	if (Y + H > vh) H = vh - Y;
	if (W > 0 && H > 0) fill(p->s, X, Y, W, H, pc_argb(c));
}
static struct pc_rect pv_last = { 0, 0, -1, -1 };
static uint16_t dc, df;                 /* the drag's colours: the outline / pencil, the inside */
static int32_t poly[2 * PC_POLY], npoly;
static int shift_on(void) { return (mv_mods() & MV_MOD_SHIFT) != 0; }
static void shape_draw(struct pc_sink *k)
{
	int32_t t = THICK[thick_k], x1 = bx, y1 = by;
	switch (tool) {
	case T_LINE: if (shift_on()) pc_snap45(ax, ay, &x1, &y1); pc_line(k, ax, ay, x1, y1, t, dc); break;
	case T_RECT: pc_box(ax, ay, &x1, &y1, shift_on()); pc_rectangle(k, ax, ay, x1, y1, mode, t, dc, df); break;
	case T_ELLIPSE: pc_box(ax, ay, &x1, &y1, shift_on()); pc_ellipse(k, ax, ay, x1, y1, mode, t, dc, df); break;
	case T_POLY: {
		int32_t p[2 * PC_POLY + 2];
		memcpy(p, poly, (size_t)npoly * 8);
		int n = npoly;
		if (n < PC_POLY) { p[2 * n] = bx; p[2 * n + 1] = by; n++; }
		pc_polyline(k, p, n, t, dc);
		break;
	}
	}
}
static void preview(void)
{
	struct pv p = { { pv_span, 0 }, { 0, 0, -1, -1 }, mv_win_surface(w) };
	if (!p.s) return;
	show(pv_last);                          /* the last one gone: the canvas there again */
	shape_draw(&p.k);
	pv_last = p.r;
	struct pc_rect r = p.r;
	if (r.x0 <= r.x1) {
		int32_t X = PANEL + ox + (r.x0 - sx) * zoom, Y = oy + (r.y0 - sy) * zoom;
		update(X, Y, (r.x1 - r.x0 + 1) * zoom, (r.y1 - r.y0 + 1) * zoom);
	}
}
static void preview_off(void) { show(pv_last); pv_last.x0 = 0; pv_last.x1 = -1; }

/* ---------------------------------------------------------------- the tools */
static int dbtn;                        /* the button of the drag */
static int32_t lx, ly;                  /* the last point drawn */
static struct pc_rect op;               /* what the drag changed */
static uint32_t spray_seed = 14;
static uint32_t poly_ms;                /* the last corner's click: a double click closes */
static void drawn(void)                 /* the spans since the last: on the screen, into op */
{
	struct pc_rect r = cv.dirty;
	if (r.x0 <= r.x1) { show(r); pc_rect_add(&op, r.x0, r.y0, r.x1, r.y1); }
	pc_dirty_clear(&cv);
}
static void spray(void) { pc_spray(&cv.sink, lx, ly, SIZES[size_k], 2 + SIZES[size_k], &spray_seed, dc); drawn(); }
static void cost_put(const char *what, uint64_t us)
{
	if (!cost_file) return;
	char b[200], o[2048];
	int32_t f = mv_open(cost_file, MV_O_RDONLY, 0), n = f >= 0 ? mv_read(f, o, sizeof o - 200) : 0;
	if (f >= 0) mv_close(f);
	if (n < 0) n = 0;
	int k = snprintf(b, sizeof b, "%s %lu\n", what, (unsigned long)us);
	memcpy(o + n, b, (size_t)k);
	f = mv_open(cost_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (f >= 0) { mv_write(f, o, (uint32_t)(n + k)); mv_close(f); }
}
static void poly_close(void)
{
	if (npoly >= 2) {
		pc_dirty_clear(&cv);
		pc_polygon(&cv.sink, poly, npoly, mode, THICK[thick_k], dc, df);
		pv_last.x0 = 0; pv_last.x1 = -1;
		op = cv.dirty;
		drawn();
		commit(op);
	} else preview_off();
	npoly = 0;
	drag = D_NONE;
	status();
}
static void cancel(void)                /* Esc: the shape / the polygon dropped */
{
	if (drag != D_SHAPE && drag != D_POLY) return;
	preview_off();
	npoly = 0;
	drag = D_NONE;
	status();
}
static void tool_set(int t)
{
	if (drag == D_POLY || drag == D_SHAPE) cancel();
	if (t != T_PIPETTE) prev_tool = t;
	else if (tool != T_PIPETTE) prev_tool = tool;
	tool = t;
	cur_kind = -1;
	draw_panel();
	status();
}
static void press(const struct mv_event *e)   /* a button down on the view */
{
	int32_t x = to_cx(e->x), y = to_cy(e->y);
	if (e->button != 1 && e->button != 2) return;
	int right = e->button == 2;
	dc = right ? bg : fg;
	df = right ? fg : bg;
	if (drag == D_POLY) {                   /* a corner more; near the first, or a double click: closed */
		int32_t dx = (x - poly[0]) * zoom, dy = (y - poly[1]) * zoom;
		int dbl = e->time_ms - poly_ms < 400 && x == poly[2 * npoly - 2] && y == poly[2 * npoly - 1];
		if (dbl || (npoly >= 3 && dx * dx + dy * dy <= 16)) { poly_close(); return; }
		if (npoly < PC_POLY) { poly[2 * npoly] = x; poly[2 * npoly + 1] = y; npoly++; }
		poly_ms = e->time_ms;
		bx = x; by = y;
		preview();
		return;
	}
	if (drag) return;
	dbtn = (int)e->button;
	pc_dirty_clear(&cv);
	op.x0 = 0; op.x1 = -1;
	lx = x; ly = y;
	switch (tool) {
	case T_PENCIL: drag = D_FREE; pc_line(&cv.sink, x, y, x, y, 1, dc); drawn(); break;
	case T_BRUSH: drag = D_FREE; pc_disc(&cv.sink, x, y, SIZES[size_k], dc); drawn(); break;
	case T_ERASER: drag = D_FREE; dc = bg; pc_disc(&cv.sink, x, y, SIZES[size_k], dc); drawn(); break;
	case T_SPRAY: drag = D_SPRAY; spray(); break;
	case T_FILL: {
		uint64_t t0 = mv_time_us();
		pc_flood(&cv, x, y, dc);
		drawn();
		commit(op);
		cost_put("fill", mv_time_us() - t0);
		break;
	}
	case T_PIPETTE:
		if (x >= 0 && y >= 0 && x < cv.w && y < cv.h) {
			if (right) bg = pc_get(&cv, x, y); else fg = pc_get(&cv, x, y);
			draw_palette();
			tool_set(prev_tool);
		}
		break;
	case T_POLY:
		drag = D_POLY;
		npoly = 1; poly[0] = x; poly[1] = y;
		poly_ms = e->time_ms;
		ax = bx = x; ay = by = y;
		pv_last.x0 = 0; pv_last.x1 = -1;
		preview();
		break;
	default:
		drag = D_SHAPE;
		ax = bx = x; ay = by = y;
		pv_last.x0 = 0; pv_last.x1 = -1;
		preview();
		status();
	}
}
static void moved(int32_t ex, int32_t ey)
{
	int32_t x = to_cx(ex), y = to_cy(ey);
	if (drag == D_FREE) {
		if (tool == T_PENCIL) pc_line(&cv.sink, lx, ly, x, y, 1, dc);
		else pc_brush(&cv.sink, lx, ly, x, y, SIZES[size_k], dc);
		lx = x; ly = y;
		drawn();
	} else if (drag == D_SPRAY) { lx = x; ly = y; }
	else if (drag == D_SHAPE || drag == D_POLY) {
		if (x == bx && y == by) return;
		bx = x; by = y;
		preview();
	}
}
static void release(void)
{
	if (drag == D_FREE || drag == D_SPRAY) commit(op);
	else if (drag == D_SHAPE) {
		pc_dirty_clear(&cv);
		shape_draw(&cv.sink);
		pv_last.x0 = 0; pv_last.x1 = -1;
		op.x0 = 0; op.x1 = -1;
		drawn();
		commit(op);
	} else return;
	drag = D_NONE;
	status();
}

/* ---------------------------------------------------------------- scrolling, zoom */
static void scroll_to(int32_t x, int32_t y)
{
	int32_t ox0 = sx, oy0 = sy;
	sx = x; sy = y;
	layout();
	if (sx == ox0 && sy == oy0) return;
	draw_bars();
	update(PANEL, 0, cw - PANEL, ch - PALH - STH);
	show_all();
}
static void menu_set(void);
static void zoom_set(int z, int32_t at_x, int32_t at_y)   /* at: a content point kept in place (-1: the middle) */
{
	if (z == zoom) return;
	if (drag == D_SHAPE || drag == D_POLY) cancel();
	if (at_x < 0 || !in_view(at_x, at_y)) { at_x = PANEL + vw / 2; at_y = vh / 2; }
	int32_t cx = to_cx(at_x), cy = to_cy(at_y);
	zoom = z;
	layout();
	sx = cx - (at_x - PANEL - ox) / zoom;
	sy = cy - (at_y - oy) / zoom;
	cur_kind = -1;
	menu_set();
	uint64_t t0 = mv_time_us();
	draw_all();
	char b[24];
	snprintf(b, sizeof b, "view %d", zoom * 100);
	cost_put(b, mv_time_us() - t0);
}

/* ---------------------------------------------------------------- files */
static int32_t fdlg;                    /* the file dialog's id, 0 none */
static int fdlg_save;
static int32_t ask;                     /* the question's id (changes: save?), 0 none */
enum { A_NONE, A_NEW, A_OPEN, A_PATH, A_EXIT };
static int pending;
static char pend_path[NPATH];
static int quit;
static void say(const char *what, const char *name, int32_t err)
{
	char t[NPATH + 120];
	const char *b = strrchr(name, '/');
	snprintf(t, sizeof t, "%s «%s» (%ld)", what, b ? b + 1 : name, (long)err);
	const char *ok[1] = { "OK" };
	mv_ui_alert(du, T(0, "Paint"), t, ok, 1);
}
/* no memory for it: in words (fmt: %s the file's name), any other error with its code */
static void say_err(const char *what, const char *fmt, const char *p, int32_t err)
{
	char t[NPATH + 160];
	const char *b = strrchr(p, '/'), *ok[1] = { "OK" };
	if (err != MV_ENOMEM) { say(what, p, err); return; }
	snprintf(t, sizeof t, fmt, b ? b + 1 : p);
	mv_ui_alert(du, T(0, "Paint"), t, ok, 1);
}
static void say_canvas(void)
{
	const char *ok[1] = { "OK" };
	mv_ui_alert(du, T(0, "Paint"), T(99, "Not enough memory for the canvas. Close other programs."), ok, 1);
}
static void recent_add(const char *p)
{
	int k;
	for (k = 0; k < nrecent && strcmp(recent[k], p); k++) ;
	if (k == nrecent) k = nrecent < RECENT ? nrecent++ : RECENT - 1;
	for (; k > 0; k--) strcpy(recent[k], recent[k - 1]);
	snprintf(recent[0], NPATH, "%s", p);
	menu_set();
}
static int ext_is(const char *p, const char *e)
{
	size_t l = strlen(p), n = strlen(e);
	if (l <= n || p[l - n - 1] != '.') return 0;
	for (size_t k = 0; k < n; k++) if ((p[l - n + k] | 0x20) != e[k]) return 0;
	return 1;
}
/* old: the canvas before it (0: freed, its picture is in ref); np: the new one's place, nw x nh */
struct ld { uint16_t *old, *np; int32_t ow, oh, nw, nh; int started; uint64_t us; };
static int32_t band(void *arg, mv_surface_t *s, uint32_t y0, uint32_t y1)   /* the picture so far: shown */
{
	struct ld *l = arg;
	uint64_t t0 = mv_time_us();
	struct mv_surface_info si = { .size = sizeof si };
	mv_surface_info(s, &si);
	if (!l->started) {
		uint16_t *np = l->np;
		if ((int32_t)si.w != l->nw || (int32_t)si.h != l->nh) return 1;
		l->started = 1;
		for (uint32_t k = 0; k < si.w * si.h; k++) np[k] = 0xFFFF;
		pc_canvas_init(&cv, np, (int32_t)si.w, (int32_t)si.h);
		pix = np;
		sx = sy = 0;
		px_x = px_y = -1;
		draw_all();
	}
	mv_rect_t r = { 0, (int16_t)y0, (int16_t)si.w, (int16_t)(y1 - y0) };
	mv_sync();
	mv_get(s, &r, pix + y0 * si.w, si.w * 2);
	struct pc_rect pr = { 0, (int32_t)y0, (int32_t)si.w - 1, (int32_t)y1 - 1 };
	show(pr);
	st_prog = (int32_t)(y1 * 1000 / si.h);
	draw_status();
	l->us += mv_time_us() - t0;
	return 0;
}
static void fit(int32_t iw, int32_t ih, int32_t *nw, int32_t *nh)   /* its size here: as mv_image_load_ex reduces it */
{
	*nw = iw; *nh = ih;
	if (iw <= PC_MAXW && ih <= PC_MAXH) return;
	if (iw * PC_MAXH >= ih * PC_MAXW) { *nw = PC_MAXW; *nh = (ih * PC_MAXW + iw / 2) / iw; }
	else { *nh = PC_MAXH; *nw = (iw * PC_MAXH + ih / 2) / ih; }
	if (!*nw) *nw = 1;
	if (!*nh) *nh = 1;
}
static void old_back(struct ld *l)      /* not opened: the canvas before it again */
{
	free(l->np);
	pix = l->old;
	if (!pix && (pix = malloc((size_t)l->ow * (size_t)l->oh * 2)) != 0) {
		mv_rect_t all = { 0, 0, (int16_t)l->ow, (int16_t)l->oh };
		mv_sync();
		mv_get(ref, &all, pix, (uint32_t)l->ow * 2);
	}
	if (pix) { pc_canvas_init(&cv, pix, l->ow, l->oh); return; }
	path[0] = 0;                            /* its place taken by another program meanwhile: a new small one */
	changed = save_as_only = 0;
	if (canvas_set(320, 200, 0xFFFF, 0)) { pc_canvas_init(&cv, 0, 0, 0); quit = 1; }
	title();
	menu_state();
}
static int load(const char *p)
{
	struct mv_image_info ii = { .size = sizeof ii };
	int32_t e = mv_image_info(p, &ii);
	const char *nomem = T(100, "Not enough memory to open «%s». Close other programs.");
	if (e < 0) { say_err(T(70, "Cannot open"), nomem, p, e); return -1; }
	struct ld l = { .old = pix, .ow = cv.w, .oh = cv.h };
	fit((int32_t)ii.w, (int32_t)ii.h, &l.nw, &l.nh);
	size_t nb = (size_t)l.nw * (size_t)l.nh * 2;
	/* its place first, before the decoder's buffers; none: the old canvas' (ref, in the video memory, has the same) */
	if (!(l.np = malloc(nb)) && ref) { free(pix); pix = l.old = 0; l.np = malloc(nb); }
	if (!l.np) { old_back(&l); draw_all(); say_err(T(70, "Cannot open"), nomem, p, MV_ENOMEM); return -1; }
	const char *b = strrchr(p, '/');
	snprintf(st_left, sizeof st_left, T(71, "Opening «%s»…"), b ? b + 1 : p);
	st_prog = 0;
	draw_status();
	uint64_t t0 = mv_time_us();
	struct mv_image_load how = { sizeof how, p, MV_FMT_RGB565, PC_MAXW, PC_MAXH, band, &l };
	*__mv_errno() = 0;
	mv_surface_t *s = mv_image_load_ex(&how);
	int32_t err = s ? 0 : -*__mv_errno();   /* errno: minus MV_E* */
	struct mv_surface_info si = { .size = sizeof si };
	if (s) mv_surface_info(s, &si);
	if (s && (!l.started || si.w != (uint32_t)cv.w || si.h != (uint32_t)cv.h)) { mv_surface_free(s); s = 0; err = MV_ENOMEM; }
	st_prog = -1;
	if (!s) {
		old_back(&l);
		draw_all();
		say_err(T(70, "Cannot open"), nomem, p, err ? err : MV_EIO);
		return -1;
	}
	free(l.old);
	if (ref) mv_surface_free(ref);
	ref = s;
	steps_drop(0);
	cur_step = 0;
	snprintf(path, sizeof path, "%s", p);
	changed = 0;
	save_as_only = si.w != ii.w || si.h != ii.h || (ii.flags & MV_IMAGE_ALPHA) || ext_is(p, "jpg") || ext_is(p, "jpeg");
	recent_add(p);
	title();
	menu_state();
	draw_all();
	cost_put("open bands", l.us);       /* Paint's own part of the open */
	cost_put("open", mv_time_us() - t0);
	return 0;
}
static int32_t bmp_write(const char *p)
{
	int32_t fd = mv_open(p, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644), e = fd < 0 ? fd : 0;
	if (fd < 0) return fd;
	uint32_t rb = pc_bmp_row_bytes(cv.w);
	uint8_t *b = malloc(rb * 16 > 54 ? rb * 16 : 54);
	if (!b) e = MV_ENOMEM;
	if (!e) { pc_bmp_header(b, cv.w, cv.h); if (mv_write(fd, b, 54) != 54) e = MV_EIO; }
	for (int32_t y = cv.h - 1; y >= 0 && !e; ) {   /* bottom-up, 16 rows a write */
		uint32_t n = 0;
		for (int k = 0; k < 16 && y >= 0; k++, y--) n += pc_bmp_row(pix + y * cv.w, cv.w, b + n);
		int32_t k = mv_write(fd, b, n);
		if (k != (int32_t)n) e = k < 0 ? k : MV_EIO;
	}
	free(b);
	int32_t c = mv_close(fd);
	if (!e && c < 0) e = c;
	if (e) mv_unlink(p);
	return e;
}
static int save_to(const char *p)       /* 0 written, -1 (said) */
{
	if (drag == D_POLY || drag == D_SHAPE) cancel();
	const char *b = strrchr(p, '/');
	snprintf(st_left, sizeof st_left, T(72, "Saving «%s»…"), b ? b + 1 : p);
	draw_status();
	mv_sync();
	uint64_t t0 = mv_time_us();
	int bmp = ext_is(p, "bmp");
	int32_t e = bmp ? bmp_write(p) : ref ? mv_image_save(ref, p) : MV_ENOMEM;
	cost_put(bmp ? "save bmp" : "save png", mv_time_us() - t0);
	status();
	if (e) { say_err(T(73, "Cannot save"), T(101, "Not enough memory to save «%s». Close other programs."), p, e); return -1; }
	if (strcmp(path, p)) snprintf(path, sizeof path, "%s", p);
	recent_add(p);
	changed = 0;
	save_as_only = 0;
	title();
	return 0;
}
static void dialog(int save)
{
	if (fdlg) return;
	int bmp = path[0] && ext_is(path, "bmp");
	const char *types = save ? (bmp ? T(74, "BMP\tbmp\nPNG\tpng") : T(75, "PNG\tpng\nBMP\tbmp"))
	                         : T(76, "Pictures\tpng bmp jpg jpeg\nAll files\t*");
	struct mv_ui_file f = { sizeof f, save ? MV_UI_FILE_SAVE : 0, 0, 0, types };
	char p[NPATH + 16];
	if (save) {
		snprintf(p, sizeof p, "%s", path[0] ? path : "Untitled.png"   /* О15.5 */);
		if (ext_is(p, "jpg") || ext_is(p, "jpeg")) { char *d = strrchr(p, '.'); strcpy(d, ".png"); }
		f.path = p;
	} else if (path[0]) f.path = path;
	int32_t id = mv_ui_file(du, &f);
	if (id > 0) { fdlg = id; fdlg_save = save; }
}
static void act(int a);
static void then(void) { int a = pending; pending = A_NONE; act(a); }
static void request(int a)              /* a: if there are changes, asked first */
{
	if (ask || fdlg) return;
	if (drag == D_POLY || drag == D_SHAPE) cancel();
	if (!changed) { act(a); return; }
	pending = a;
	char t[NPATH + 80];
	const char *b = strrchr(path, '/');
	snprintf(t, sizeof t, T(78, "Save the changes to «%s»?"), path[0] ? (b ? b + 1 : path) : T(60, "Untitled"));
	const char *bt[3] = { T(79, "Save"), T(80, "Don't save"), T(81, "Cancel") };
	ask = mv_ui_alert(du, T(0, "Paint"), t, bt, 3);
	if (ask <= 0) { ask = 0; pending = A_NONE; }
}
static int new_dialog(int resize);
static void act(int a)
{
	switch (a) {
	case A_NEW: new_dialog(0); break;
	case A_OPEN: dialog(0); break;
	case A_PATH: load(pend_path); break;
	case A_EXIT: quit = 1; break;
	}
}
static void save(int as)
{
	if (fdlg) return;
	if (path[0] && !as && !save_as_only) save_to(path);
	else dialog(1);
}
static void dlg_act(const struct mv_ui_act *a)
{
	if (a->what != MV_UI_ANSWER) return;
	if (a->id == ask) {
		ask = 0;
		if (a->value == 0) {                    /* Save */
			if (!path[0] || save_as_only) { dialog(1); if (!fdlg) pending = A_NONE; return; }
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
static void open_path(const char *p)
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

/* ---------------------------------------------------------------- «New picture», «Canvas size» */
static int new_dialog(int resize)       /* 1: done */
{
	const int32_t DW = 360, DH = resize ? 130 : 186;
	struct mv_win_new n = { sizeof n, resize ? T(90, "Canvas size") : T(91, "New picture"), MV_WIN_CENTER, MV_WIN_CENTER, DW, DH,
	                        MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&n);
	if (!d) return 0;
	mv_ui_t *u = mv_ui_new(d);
	if (!u) { mv_win_close(d); return 0; }
	struct mv_ui_item it = { sizeof it, MV_UI_LABEL, 0, 20, 16, 80, 0, 0, 0, 0, T(92, "Width:"), 0, 0, 0, 0, 0 };
	mv_ui_add(u, &it);
	it.y = 50; it.text = T(93, "Height:");
	mv_ui_add(u, &it);
	it.x = 190; it.y = 16; it.text = T(94, "points");
	mv_ui_add(u, &it);
	it.y = 50;
	mv_ui_add(u, &it);
	struct mv_ui_item nb = { sizeof nb, MV_UI_NUMBER, 0, 100, 12, 80, 0, 0, 0, 0, 0, 0, cv.w, PC_MAXW, 0, 1 };
	int32_t fw = mv_ui_add(u, &nb);
	nb.y = 46; nb.value = cv.h; nb.max = PC_MAXH;
	int32_t fh = mv_ui_add(u, &nb);
	int32_t q[3] = { 0, 0, 0 }, chk = 0;
	static const int32_t QW[3] = { 320, 640, 800 }, QH[3] = { 200, 400, 600 };
	if (!resize) {
		it.x = 20; it.y = 84; it.text = T(95, "Quick:");
		mv_ui_add(u, &it);
		for (int k = 0; k < 3; k++) {
			char t[24];
			snprintf(t, sizeof t, "%ld × %ld", (long)QW[k], (long)QH[k]);
			struct mv_ui_item b = { sizeof b, MV_UI_BUTTON, 0, (int16_t)(100 + k * 84), 80, 78, 0, 0, 0, 0, t, 0, 0, 0, 0, 0 };
			q[k] = mv_ui_add(u, &b);
		}
		struct mv_ui_item c = { sizeof c, MV_UI_CHECK, 0, 20, 116, 320, 0, 0, 0, 0, T(96, "Background — the background colour (else white)"), 0, 0, 0, 0, 0 };
		chk = mv_ui_add(u, &c);
	}
	struct mv_ui_item ok = { sizeof ok, MV_UI_BUTTON, MV_UI_DEFAULT, DW - 14 - 110, DH - 40, 110, 0, 0, 0, 0,
	                         resize ? T(97, "Change") : T(98, "Create"), 0, 0, 0, 0, 0 };
	int32_t bok = mv_ui_add(u, &ok);
	struct mv_ui_item cn = { sizeof cn, MV_UI_BUTTON, MV_UI_CANCEL, DW - 14 - 110 - 10 - 100, DH - 40, 100, 0, 0, 0, 0, T(81, "Cancel"), 0, 0, 0, 0, 0 };
	int32_t bcn = mv_ui_add(u, &cn);
	mv_ui_draw(u);
	mv_win_update(d, 0);
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	int done = 0;
	for (;;) {
		int got = mv_event(&e, mv_ui_timeout(u)) == 1;
		if (got && e.win != d) continue;        /* modal */
		if (got && e.type == MV_EV_CLOSE) break;
		if (mv_ui_event(u, got ? &e : 0, &a) != 1 || a.what != MV_UI_PRESS) continue;
		if (a.id == bcn) break;
		for (int k = 0; k < 3; k++) if (a.id == q[k]) { mv_ui_set(u, fw, QW[k]); mv_ui_set(u, fh, QH[k]); }
		if (a.id == bok) { done = 1; break; }
	}
	int32_t nw = clampi(mv_ui_get(u, fw), 1, PC_MAXW), nh = clampi(mv_ui_get(u, fh), 1, PC_MAXH);
	int use_bg = chk && mv_ui_get(u, chk);
	mv_ui_free(u);
	mv_win_close(d);
	if (!done) return 0;
	if (resize) {
		if (nw == cv.w && nh == cv.h) return 0;
		if (canvas_set(nw, nh, bg, 1)) { say_canvas(); return 0; }
		changed = 1;
	} else {
		if (canvas_set(nw, nh, use_bg ? bg : 0xFFFF, 0)) { say_canvas(); return 0; }
		path[0] = 0;
		changed = 0;
		save_as_only = 0;
	}
	title();
	draw_all();
	return 1;
}

/* ---------------------------------------------------------------- the menu */
enum { M_NEW = 1001, M_OPEN, M_RECENT, M_SAVE, M_SAVEAS, M_CLOSE, M_UNDO, M_REDO, M_CLEAR, M_SIZE, M_Z1, M_Z2, M_Z4,
       M_GRID, M_ABOUT, M_R0 = 1100 };
static struct mv_menu_item menu[32];
static int nmenu;
static void item(const char *t, uint32_t id, uint16_t fl, uint8_t lv, uint32_t key, uint32_t mods)
{
	menu[nmenu++] = (struct mv_menu_item){ t, id, fl, lv, 0, key, mods, 0, 0 };
}
static void menu_set(void)
{
	nmenu = 0;
	item(T(1, "File"), 1, 0, 0, 0, 0);
	item(T(2, "New…"), M_NEW, 0, 1, 0x11, MV_MOD_CTRL);
	item(T(3, "Open…"), M_OPEN, 0, 1, 0x12, MV_MOD_CTRL);
	item(T(4, "Recent"), M_RECENT, MV_MENU_SUB | (nrecent ? 0 : MV_MENU_OFF), 1, 0, 0);
	for (int k = 0; k < nrecent; k++) item(recent[k], M_R0 + (uint32_t)k, 0, 2, 0, 0);
	item("", 90, MV_MENU_SEP, 1, 0, 0);
	item(T(5, "Save"), M_SAVE, 0, 1, 0x16, MV_MOD_CTRL);
	item(T(6, "Save as…"), M_SAVEAS, 0, 1, 0x16, MV_MOD_CTRL | MV_MOD_SHIFT);
	item("", 91, MV_MENU_SEP, 1, 0, 0);
	item(T(7, "Close"), M_CLOSE, 0, 1, 0x1A, MV_MOD_CTRL);
	item(T(8, "Edit"), 2, 0, 0, 0, 0);
	item(T(9, "Undo"), M_UNDO, cur_step > 0 ? 0 : MV_MENU_OFF, 1, 0x1D, MV_MOD_CTRL);
	item(T(10, "Redo"), M_REDO, cur_step < nsteps ? 0 : MV_MENU_OFF, 1, 0x1C, MV_MOD_CTRL);
	item("", 92, MV_MENU_SEP, 1, 0, 0);
	item(T(11, "Clear"), M_CLEAR, 0, 1, 0x4C, 0);
	item(T(12, "Canvas size…"), M_SIZE, 0, 1, 0, 0);
	item(T(13, "View"), 3, 0, 0, 0, 0);
	item(T(14, "Zoom 100 %"), M_Z1, zoom == 1 ? MV_MENU_CHECKED : 0, 1, 0x1E, MV_MOD_CTRL);
	item(T(15, "Zoom 200 %"), M_Z2, zoom == 2 ? MV_MENU_CHECKED : 0, 1, 0x1F, MV_MOD_CTRL);
	item(T(16, "Zoom 400 %"), M_Z4, zoom == 4 ? MV_MENU_CHECKED : 0, 1, 0x21, MV_MOD_CTRL);
	item("", 93, MV_MENU_SEP, 1, 0, 0);
	item(T(17, "Grid (from 400 %)"), M_GRID, grid ? MV_MENU_CHECKED : 0, 1, 0, 0);
	item(T(18, "Help"), 4, 0, 0, 0, 0);
	item(T(19, "About"), M_ABOUT, 0, 1, 0, 0);
	if (w) mv_win_menu(w, menu, (uint32_t)nmenu);
}
static void menu_state(void)
{
	if (!w) return;
	mv_win_menu_state(w, M_UNDO, cur_step > 0 ? 0 : MV_MENU_OFF);
	mv_win_menu_state(w, M_REDO, cur_step < nsteps ? 0 : MV_MENU_OFF);
}
static void about(void)
{
	struct mv_win_new n = { sizeof n, T(19, "About"), MV_WIN_CENTER, MV_WIN_CENTER, 318, 144, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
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
		if (ic) { mv_put(ic, 0, 0, PAINT_ICON48, 48, 48, 96, MV_FMT_ARGB4444); mv_blend(s, 16, 16, ic, 0); }
		mv_text(s, b13, 80, 34, T(0, "Paint"), -1, C_TXT);
		mv_text(s, f13, 80, 54, T(20, "Pictures: PNG, BMP, JPEG"), -1, C_DIM);
		mv_text(s, f13, 80, 72, "Malvina, 2026", -1, C_DIM);
		mv_win_update(d, 0);
	}
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	for (;;) {
		int got = mv_event(&e, au ? mv_ui_timeout(au) : MV_FOREVER) == 1;
		if (got && e.win != d) continue;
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
	if (id >= M_R0 && id < M_R0 + RECENT) { if ((int)(id - M_R0) < nrecent) { char p[NPATH]; strcpy(p, recent[id - M_R0]); open_path(p); } return; }
	if (drag == D_SHAPE || drag == D_POLY) cancel();
	switch (id) {
	case M_NEW: request(A_NEW); return;
	case M_OPEN: request(A_OPEN); return;
	case M_SAVE: save(0); return;
	case M_SAVEAS: save(1); return;
	case M_CLOSE: request(A_EXIT); return;
	case M_UNDO: undo(0); return;
	case M_REDO: undo(1); return;
	case M_CLEAR: {
		pc_dirty_clear(&cv);
		pc_rectangle(&cv.sink, 0, 0, cv.w - 1, cv.h - 1, PC_FILL, 1, bg, bg);
		op.x0 = 0; op.x1 = -1;
		drawn();
		commit(op);
		return;
	}
	case M_SIZE: new_dialog(1); return;
	case M_Z1: zoom_set(1, -1, -1); return;
	case M_Z2: zoom_set(2, -1, -1); return;
	case M_Z4: zoom_set(4, -1, -1); return;
	case M_GRID: grid = !grid; menu_set(); if (zoom >= 4) show_all(); return;
	case M_ABOUT: about(); return;
	}
}

/* ---------------------------------------------------------------- the settings */
static char cfgbuf[RECENT * (NPATH + 16) + 256];
static void cfg_read(void)
{
	int32_t fd = mv_open(CFG, MV_O_RDONLY, 0), n = fd < 0 ? fd : mv_read(fd, cfgbuf, sizeof cfgbuf - 1);
	if (fd >= 0) mv_close(fd);
	if (n <= 0) return;
	cfgbuf[n] = 0;
	for (char *ln = cfgbuf; ln && *ln; ) {
		char *nl = strchr(ln, '\n');
		if (nl) *nl = 0;
		if (!strncmp(ln, "width = ", 8)) cfg_w = clampi(atoi(ln + 8), 400, 1024);
		else if (!strncmp(ln, "height = ", 9)) cfg_h = clampi(atoi(ln + 9), 300, 768);
		else if (!strncmp(ln, "grid = ", 7)) grid = atoi(ln + 7) != 0;
		else if (!strncmp(ln, "recent = ", 9) && nrecent < RECENT && strlen(ln + 9) < NPATH) strcpy(recent[nrecent++], ln + 9);
		ln = nl ? nl + 1 : 0;
	}
}
static void cfg_write(void)
{
	int n = snprintf(cfgbuf, sizeof cfgbuf, "width = %ld\nheight = %ld\ngrid = %d\n", (long)cw, (long)ch, grid);
	for (int k = 0; k < nrecent && n < (int)sizeof cfgbuf; k++) n += snprintf(cfgbuf + n, sizeof cfgbuf - (size_t)n, "recent = %s\n", recent[k]);
	int32_t fd = mv_open(CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, cfgbuf, (uint32_t)n); mv_close(fd); }
}

/* ---------------------------------------------------------------- the panel's and palette's clicks, the bars */
static void panel_click(int32_t x, int32_t y)
{
	for (int k = 0; k < 10; k++) {
		int32_t bx0 = 4 + (k % 2) * 30, by0 = 6 + (k / 2) * 30;
		if (x >= bx0 && x < bx0 + 28 && y >= by0 && y < by0 + 28) { tool_set(TOOL_ORDER[k]); return; }
	}
	if (x < 6 || x >= 60) return;
	if (is_brush(tool)) { for (int k = 0; k < 4; k++) if (y >= OPT_Y + k * 26 && y < OPT_Y + k * 26 + 24) { size_k = k; cur_kind = -1; draw_panel(); } return; }
	if (is_shape(tool)) for (int k = 0; k < 3; k++) if (y >= OPT_Y + k * 26 && y < OPT_Y + k * 26 + 24) { mode = k; draw_panel(); return; }
	if (is_shape(tool) || tool == T_LINE) {
		int32_t y0 = tool == T_LINE ? OPT_Y : OPT_Y + 90;
		for (int k = 0; k < 3; k++) if (y >= y0 + k * 22 && y < y0 + k * 22 + 20) { thick_k = k; draw_panel(); }
	}
}
static void palette_click(int32_t x, int32_t y, int right)
{
	y -= ch - PALH - STH;
	if (x >= 9 && x < 44 && y >= 5 && y < 37) { uint16_t t = fg; fg = bg; bg = t; draw_palette(); return; }   /* the pair: swapped */
	for (int k = 0; k < 28; k++) {
		int32_t px = 62 + (k % 14) * 20, py = 4 + (k / 14) * 19;
		if (x >= px && x < px + 17 && y >= py && y < py + 17) {
			uint16_t c = pc_565(0xFF000000u | PAL[k]);
			if (right) bg = c; else fg = c;
			draw_palette();
			return;
		}
	}
}
static int32_t bar_off;                 /* the thumb's offset of the press */
static int bar_press(int32_t x, int32_t y)   /* 1: on a bar */
{
	int32_t p, t;
	if (vbar && x >= PANEL + vw && x < PANEL + vw + SB && y < vh) {
		thumb(vh, cv.h, vh / zoom, sy, &p, &t);
		int32_t ty = y - 2;
		if (ty >= p && ty < p + t) { drag = D_VBAR; bar_off = ty - p; }
		else scroll_to(sx, sy + (ty < p ? -1 : 1) * (vh / zoom - 1));
		return 1;
	}
	if (hbar && y >= vh && y < vh + SB && x >= PANEL && x < PANEL + vw) {
		thumb(vw, cv.w, vw / zoom, sx, &p, &t);
		int32_t tx = x - PANEL - 2;
		if (tx >= p && tx < p + t) { drag = D_HBAR; bar_off = tx - p; }
		else scroll_to(sx + (tx < p ? -1 : 1) * (vw / zoom - 1), sy);
		return 1;
	}
	return 0;
}
static void bar_move(int32_t x, int32_t y)
{
	int32_t p, t;
	if (drag == D_VBAR) {
		thumb(vh, cv.h, vh / zoom, sy, &p, &t);
		int32_t L = vh - 4 - t, m = cv.h - vh / zoom;
		if (L > 0) scroll_to(sx, (y - 2 - bar_off) * m / L);
	} else {
		thumb(vw, cv.w, vw / zoom, sx, &p, &t);
		int32_t L = vw - 4 - t, m = cv.w - vw / zoom;
		if (L > 0) scroll_to((x - PANEL - 2 - bar_off) * m / L, sy);
	}
}

static void tools_put(void)             /* the tools' pictures, by the theme */
{
	for (int k = 0; k < 10; k++) th_put(s_tools, k * 20, 0, TOOL_ICON + k * 400, 20);
	for (int k = 0; k < 3; k++) th_put(s_opts, k * 20, 0, OPT_ICON + k * 400, 20);
	for (int k = 0; k < 4; k++) th_put(s_sizes, k * 24, 0, SIZE_ICON + k * 576, 24);
}
static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&r12, 0, 12, 0);
	th_font(&f13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
}
int main(int argc, char **argv)
{
	l10n_cat = mv_cat_open("paint");        /* named as its file (mvx2_local_name: the top bar, the menus) */
	cost_file = mv_getenv("PAINT_COST");
	cfg_read();
	th_take();
	fonts();
	s_tools = mv_surface_new(200, 20, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	s_opts = mv_surface_new(60, 20, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	s_sizes = mv_surface_new(96, 24, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	s_cur = mv_surface_new(32, 32, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	if (!s_tools || !s_opts || !s_sizes) return 1;
	tools_put();
	if (canvas_set(640, 400, 0xFFFF, 0)) return 1;
	menu_set();
	struct mv_win_new n = { sizeof n, T(0, "Paint"), MV_WIN_CENTER, MV_WIN_CENTER, cfg_w, cfg_h, MV_WIN_DECOR | MV_WIN_RESIZE,
	                        MV_FMT_RGB565, 255, 400, 300 };
	if (!(w = mv_win_open(&n)) || !(du = mv_ui_new(w))) return 1;
	cw = cfg_w; ch = cfg_h;
	mv_win_menu(w, menu, (uint32_t)nmenu);
	menu_state();
	mv_win_opens(w, 1);
	title();
	draw_all();
	if (argc > 1) open_path(argv[1]);
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	while (!quit) {
		uint32_t t = mv_ui_timeout(du);
		if (drag == D_SPRAY && t > 30000) t = 30000;
		int got = mv_event(&e, t) == 1;
		if (th_new()) { fonts(); tools_put(); draw_all(); }
		if (!got) {
			if (drag == D_SPRAY) spray();
			if (mv_ui_event(du, 0, &a) == 1) dlg_act(&a);
			continue;
		}
		if (e.win != w) {
			if (mv_ui_event(du, &e, &a) == 1) dlg_act(&a);
			continue;
		}
		switch (e.type) {
		case MV_EV_CLOSE: request(A_EXIT); break;
		case MV_EV_RESIZE:
			cw = e.w; ch = e.h;
			if (drag == D_SHAPE || drag == D_POLY) cancel();
			draw_all();
			break;
		case MV_EV_MENU: menu_act(e.key); break;
		case MV_EV_OPEN: case MV_EV_DROP: open_path(e.text); break;
		case MV_EV_KEY_DOWN:
			if (e.key == 0x29) cancel();                                    /* Esc */
			else if ((e.key == 0x28 || e.key == 0x58) && drag == D_POLY) poly_close();   /* Enter */
			break;
		case MV_EV_BUTTON_DOWN:
			if (in_view(e.x, e.y)) press(&e);
			else if (drag == D_POLY) break;
			else if (e.x < PANEL && e.y < ch - PALH - STH) panel_click(e.x, e.y);
			else if (e.y >= ch - PALH - STH && e.y < ch - STH) palette_click(e.x, e.y, e.button == 2);
			else if (e.button == 1) bar_press(e.x, e.y);
			break;
		case MV_EV_BUTTON_UP:
			if (drag == D_VBAR || drag == D_HBAR) drag = D_NONE;
			else if ((int)e.button == dbtn) release();
			break;
		case MV_EV_MOUSE_MOVE: {
			int32_t x = to_cx(e.x), y = to_cy(e.y);
			if ((drag == D_FREE || drag == D_SPRAY || drag == D_SHAPE) && !(e.buttons & (1u << (dbtn - 1)))) { moved(e.x, e.y); release(); }   /* its up lost */
			else if (drag == D_VBAR || drag == D_HBAR) bar_move(e.x, e.y);
			else if (drag) moved(e.x, e.y);
			cursor_at(e.x, e.y);
			int over = in_view(e.x, e.y) && x >= 0 && y >= 0 && x < cv.w && y < cv.h;
			if (over ? (x != px_x || y != px_y) : px_x >= 0) {
				px_x = over ? x : -1; px_y = over ? y : -1;
				where();
				draw_status();
			}
			break;
		}
		case MV_EV_WHEEL: {
			int32_t d = e.dy > 0 ? -1 : 1;
			if (e.mods & MV_MOD_CTRL) zoom_set(d < 0 ? (zoom == 4 ? 4 : zoom * 2) : (zoom == 1 ? 1 : zoom / 2), e.x, e.y);
			else if (e.mods & MV_MOD_SHIFT) scroll_to(sx + d * 48 / zoom, sy);
			else scroll_to(sx, sy + d * 48 / zoom);
			break;
		}
		}
	}
	cfg_write();
	mv_ui_free(du);
	mv_win_close(w);
	return 0;
}
