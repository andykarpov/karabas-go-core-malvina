/* Malvina OS: /disk/Programs/CharMap.mvx, «Таблица символов» (Б1.6, the approved sketch docs/sketches/b16-chars.png,
 * icon B). One window, resized:
 *  - the font row: the family, the style, the size - from the files of /disk/System/Fonts (charcore.c cc_faces);
 *  - the groups (ui's list) and the grid of the font's characters (own drawing: the cells, own scroll bar); the font's
 *    characters are its file's glyph table (charcore.c cc_mvf: no OS-API for it), drawn by mv_text;
 *  - under it the selected character: a loupe (the family's largest size, x3 / x4 by pixels: mv_text off the screen,
 *    mv_get, enlarged in SRAM, mv_put), the code, the Unicode name (cnames.h), UTF-8, decimal, HTML;
 *  - «Строка»: Enter / a double click adds the character, «Копировать» puts the line to the clipboard (text/plain utf-8);
 *    Ctrl+C the character (in a field: its selection), Ctrl+Shift+C the line; Ctrl+F «Перейти»: a code or the character.
 * The keys: the grid has them (arrows, PgUp / PgDn, Home / End, a typed character: there) until a ui element is
 * clicked or Tab pressed; a click on the grid gives them back (ui's focus put on the groups' list: no field's caret).
 * The settings: /disk/System/Settings/charmap.cfg. The texts: English, the catalog "charmap" (ru: apps/charmap/ru.cat).
 * The test (tests/b1chars): CM_DUMP=<file> the state after every action (the live checks), CM_COST=<file> the time of
 * the last drawing. */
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
#include "charcore.h"
#include "cicon.h"

static mv_catalog_t *l10n_cat;

#define CFG "/disk/System/Settings/charmap.cfg"
#define FONTS "/disk/System/Fonts"
#define CLIP_TYPE "text/plain;charset=utf-8"
#define CW 658                          /* the content (the sketch's window 660 x 500) */
#define CH 474
#define GX 168                          /* the grid's box: from GX, GY to the right edge - 26, the bottom - LOW */
#define GY 44
#define LOW 177                         /* under the grid: the info (12 + 100), the line row, the status line */
#define SBW 15                          /* own scroll bar */
#define LINE_H 24
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_WHITE TH(0xFFFFFFFFu, TD_FIELD)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF646A74u, TD_DIM)
#define C_OFF TH(0xFFA0A6B0u, TD_OFF)
#define C_LINE TH(0xFF969EAAu, TD_LINE)
#define C_SEP TH(0xFFD6DAE0u, TD_SEP)
#define C_GRID TH(0xFFE2E5EAu, 0xFF28324Au)
#define C_ACC 0xFF384E88u
#define C_SEL_OFF TH(0xFFD2D8E2u, 0xFF3A465Eu)           /* the selected cell while the keys are elsewhere */
#define C_TRACK TH(0xFFECEEF2u, TD_SIDE)
#define C_TRACK_EDGE TH(0xFFD2D6DCu, TD_SEP)
#define C_THUMB_TOP TH(0xFFC8CED8u, 0xFF62728Cu)
#define C_THUMB_BOT TH(0xFFB0B8C4u, 0xFF4C5A72u)

static mv_win_t *w;
static mv_ui_t *u;
static mv_font_t *r12, *r13, *b20, *gf, *lf;  /* gf: the grid's font, lf: the loupe's */
static int32_t ww = CW, wh = CH;
static int quit;

/* the font and its characters */
static struct cc_faces F;
static const char *fams[16];
static int nfams, styles[4], nstyles, sizes[16], nsizes;
static struct cc_cfg cfg;
static int face = -1, lface = -1, lscale = 3;
static uint32_t cps[CC_MAX];
static int ncp;
static uint16_t gidx[CC_MAX];           /* the group's characters: indexes into cps */
static int ng, sel, top;                /* sel: in gidx */
static int gfocus = 1;                  /* the grid has the keys */
static int cell = 28, cols = 16, rows = 9;
static const char *dump_file, *cost_file;
static char status_msg[200];            /* an action's message; "" : the group's line */

static int32_t e_fam, e_style, e_size, e_groups, e_gotol, e_goto, e_line, e_clear, e_copy;
static int goto_on;

static const char *group_name(int g)
{
	switch (g) {
	case CC_G_LATIN: return T(11, "Latin");
	case CC_G_LATIN1: return T(12, "Latin-1");
	case CC_G_LATINA: return T(13, "Latin extended");
	case CC_G_CYR: return T(14, "Cyrillic");
	case CC_G_SIGNS: return T(15, "Signs");
	case CC_G_MATH: return T(16, "Arrows, math");
	case CC_G_BOX: return T(17, "Box drawing");
	}
	return T(10, "All characters");
}
static const char *style_name(int s)
{
	switch (s) {
	case 1: return T(21, "Bold");
	case 2: return T(22, "Italic");
	case 3: return T(23, "Bold italic");
	}
	return T(20, "Regular");
}
static uint32_t sel_cp(void) { return ng ? cps[gidx[sel]] : 0; }

/* ---------------------------------------------------------------- the test's dump */
static void dump(void)
{
	if (!dump_file) return;
	char b[600];
	int n = snprintf(b, sizeof b, "faces=%d face=%s group=%d sel=%04lX idx=%d top=%d cols=%d rows=%d cell=%d n=%d gfocus=%d goto=%d loupe=%s scale=%d line=%s\n",
	                 F.n, face >= 0 ? F.f[face].file : "-", cfg.group, (unsigned long)sel_cp(), sel, top, cols, rows, cell, ng, gfocus, goto_on,
	                 lface >= 0 ? F.f[lface].file : "-", lscale, cfg.line);
	int32_t f;                              /* Б2.3: the test reading it holds it (FatFs' lock): again, or the line is lost */
	for (int k = 0; (f = mv_open(dump_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644)) == MV_EBUSY && k < 40; k++) mv_sleep_us(5000);
	if (f >= 0) { mv_write(f, b, (uint32_t)n); mv_close(f); }
}
static const char *const COST_K[6] = { "grid", "info", "select", "scroll", "font", "fonts" };
static uint32_t costs[6];
static void cost_put(const char *what, uint64_t us)   /* the last time of each kind of drawing, us */
{
	if (!cost_file) return;
	for (int k = 0; k < 6; k++) if (!strcmp(what, COST_K[k])) costs[k] = (uint32_t)us;
	char b[160];
	int n = 0;
	for (int k = 0; k < 6; k++) n += snprintf(b + n, sizeof b - (size_t)n, "%s %lu\n", COST_K[k], (unsigned long)costs[k]);
	int32_t f = mv_open(cost_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (f >= 0) { mv_write(f, b, (uint32_t)n); mv_close(f); }
}

/* ---------------------------------------------------------------- the geometry */
static int32_t grid_r(void) { return ww - 26; }           /* the box's right edge (the bar inside) */
static int32_t grid_b(void) { return wh - LOW; }          /* its bottom */
static void geometry(void)
{
	cell = cfg.px <= 18 ? 28 : cfg.px + 12;
	cols = (grid_r() - SBW - GX - 1) / cell;
	rows = (grid_b() - GY - 1) / cell;
	if (cols < 1) cols = 1;
	if (rows < 1) rows = 1;
	top = cc_top(sel, top, ng, cols, rows);
}

/* ---------------------------------------------------------------- the grid (off the screen, then copied) */
static mv_surface_t *gs;                /* the grid's box */
static int32_t gs_w, gs_h;
static mv_surface_t *grid_surface(void)
{
	int32_t bw = grid_r() - GX, bh = grid_b() - GY;
	if (gs && (gs_w != bw || gs_h != bh)) { mv_surface_free(gs); gs = 0; }
	if (!gs && bw > 0 && bh > 0) { gs = mv_surface_new((uint32_t)bw, (uint32_t)bh, MV_FMT_RGB565, 0); gs_w = bw; gs_h = bh; }
	return gs;
}
static void grid_show(int32_t x, int32_t y, int32_t rw, int32_t rh)   /* a part of the box onto the window */
{
	mv_surface_t *win = mv_win_surface(w);
	if (win && gs) mv_copy(win, GX + x, GY + y, gs, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)rw, (int16_t)rh });
}
static void space_mark(mv_surface_t *s, int32_t cx, int32_t cy, mv_color_t c)   /* ␣ (not in the fonts) */
{
	int32_t x = cx + cell / 2 - 5, y = cy + cell / 2 + 3;
	mv_fill(s, &(mv_rect_t){ (int16_t)x, (int16_t)y, 11, 1 }, c);
	mv_fill(s, &(mv_rect_t){ (int16_t)x, (int16_t)(y - 3), 1, 3 }, c);
	mv_fill(s, &(mv_rect_t){ (int16_t)(x + 10), (int16_t)(y - 3), 1, 3 }, c);
}
static void cell_draw(mv_surface_t *s, int i)  /* i: in gidx; at its place in the box */
{
	int r = i / cols - top;
	if (r < 0 || r >= rows || i >= ng) return;
	int32_t cx = (i % cols) * cell, cy = r * cell;
	int on = i == sel;
	mv_color_t bg = on ? (gfocus ? C_ACC : C_SEL_OFF) : C_WHITE, fg = on && gfocus ? 0xFFFFFFFFu : C_TXT;
	mv_fill(s, &(mv_rect_t){ (int16_t)(cx + 1), (int16_t)(cy + 1), (int16_t)(cell - 1), (int16_t)(cell - 1) }, bg);
	uint32_t cp = cps[gidx[i]];
	if (cp == 0x20 || cp == 0xA0) { space_mark(s, cx, cy, on && gfocus ? 0xFFFFFFFFu : C_OFF); return; }
	char u8[4];
	int n = cc_utf8(cp, u8);
	struct mv_font_metrics m = { .size = sizeof m };
	mv_font_metrics(gf, &m);
	int32_t adv = mv_text_width(gf, u8, n);
	mv_text(s, gf, cx + (cell - adv) / 2, cy + (cell - (m.ascent + m.descent)) / 2 + m.ascent, u8, n, fg);
}
static void bar_geo(int32_t *pos, int32_t *sz)  /* the thumb in the bar (from its top + 2) */
{
	int32_t room = gs_h - 2 - 4, all = (ng + cols - 1) / cols, mt = cc_maxtop(ng, cols, rows);
	int32_t s = all > rows ? room * rows / all : room;
	if (s < 16) s = 16;
	if (s > room) s = room;
	*sz = s;
	*pos = mt > 0 ? (room - s) * top / mt : 0;
}
static void bar_draw(mv_surface_t *s)
{
	int32_t x = gs_w - SBW, h = gs_h - 2, pos, sz;
	mv_fill(s, &(mv_rect_t){ (int16_t)x, 1, SBW - 1, (int16_t)h }, C_TRACK);
	mv_fill(s, &(mv_rect_t){ (int16_t)x, 1, 1, (int16_t)h }, C_TRACK_EDGE);
	bar_geo(&pos, &sz);
	for (int32_t k = 0; k < sz; k++) {      /* the thumb: top to bottom */
		uint32_t t = (uint32_t)(sz > 1 ? 255 * k / (sz - 1) : 0), a = C_THUMB_TOP, b = C_THUMB_BOT;
		uint32_t c = 0xFF000000u;
		for (int sh = 0; sh < 24; sh += 8) c |= ((((a >> sh) & 255) * (255 - t) + ((b >> sh) & 255) * t) / 255) << sh;
		mv_fill(s, &(mv_rect_t){ (int16_t)(x + 3), (int16_t)(1 + 2 + pos + k), 9, 1 }, c);
	}
}
static void lattice(mv_surface_t *s, int r0, int r1)   /* rows r0 .. r1 - 1 cleared, their lines (all columns, as the sketch) */
{
	int32_t wdt = cols * cell + 1;
	mv_fill(s, &(mv_rect_t){ 0, (int16_t)(r0 * cell), (int16_t)wdt, (int16_t)((r1 - r0) * cell + 1) }, C_WHITE);
	for (int r = r0; r <= r1; r++) mv_fill(s, &(mv_rect_t){ 0, (int16_t)(r * cell), (int16_t)wdt, 1 }, C_GRID);
	for (int c = 0; c <= cols; c++) mv_fill(s, &(mv_rect_t){ (int16_t)(c * cell), (int16_t)(r0 * cell), 1, (int16_t)((r1 - r0) * cell + 1) }, C_GRID);
	for (int i = (top + r0) * cols; i < ng && i < (top + r1) * cols; i++) cell_draw(s, i);
}
static void grid_draw(void)             /* the whole box */
{
	uint64_t t0 = mv_time_us();
	mv_surface_t *s = grid_surface();
	if (!s) return;
	mv_fill(s, &(mv_rect_t){ 0, 0, (int16_t)gs_w, (int16_t)gs_h }, C_WHITE);
	lattice(s, 0, rows);
	bar_draw(s);
	mv_frame(s, &(mv_rect_t){ 0, 0, (int16_t)gs_w, (int16_t)gs_h }, C_LINE);
	grid_show(0, 0, gs_w, gs_h);
	cost_put("grid", mv_time_us() - t0);
}
static void cell_show(int i)
{
	int r = i / cols - top;
	if (!gs || r < 0 || r >= rows || i < 0 || i >= ng) return;
	cell_draw(gs, i);
	grid_show((i % cols) * cell + 1, r * cell + 1, cell - 1, cell - 1);
}
static void scroll_to(int t)            /* the rows moved by mv_copy, the new ones drawn */
{
	uint64_t t0 = mv_time_us();
	int d = t - top;
	if (!d || !gs) { top = t; return; }
	if (d >= rows || d <= -rows) { top = t; grid_draw(); return; }
	int32_t by = (d > 0 ? d : -d) * cell, wdt = cols * cell + 1, keep = rows * cell + 1 - by;
	if (d > 0) mv_copy(gs, 0, 0, gs, &(mv_rect_t){ 0, (int16_t)by, (int16_t)wdt, (int16_t)keep });
	else mv_copy(gs, 0, by, gs, &(mv_rect_t){ 0, 0, (int16_t)wdt, (int16_t)keep });
	top = t;
	if (d > 0) lattice(gs, rows - d, rows);
	else lattice(gs, 0, -d);
	bar_draw(gs);
	mv_frame(gs, &(mv_rect_t){ 0, 0, (int16_t)gs_w, (int16_t)gs_h }, C_LINE);
	grid_show(0, 0, gs_w, gs_h);
	cost_put("scroll", mv_time_us() - t0);
}

/* ---------------------------------------------------------------- the selected character, the status line */
static mv_surface_t *is, *ls;           /* the info part, the loupe's glyph */
static int32_t is_w;
static uint16_t lpx[32 * 32], big[96 * 96];
static void info_draw(void)
{
	uint64_t t0 = mv_time_us();
	mv_surface_t *win = mv_win_surface(w);
	int32_t iw = ww - 20, y0 = grid_b() + 12;
	if (!win || iw <= 0) return;
	if (is && is_w != iw) { mv_surface_free(is); is = 0; }
	if (!is) { is = mv_surface_new((uint32_t)iw, 100, MV_FMT_RGB565, 0); is_w = iw; }
	if (!ls) ls = mv_surface_new(32, 32, MV_FMT_RGB565, 0);
	mv_surface_t *s = is ? is : win;
	int32_t ox = is ? 0 : 10, oy = is ? 0 : y0;
	mv_fill(s, &(mv_rect_t){ (int16_t)ox, (int16_t)oy, (int16_t)iw, 100 }, C_PAGE);
	mv_fill(s, &(mv_rect_t){ (int16_t)ox, (int16_t)oy, 100, 100 }, C_WHITE);
	mv_frame(s, &(mv_rect_t){ (int16_t)ox, (int16_t)oy, 100, 100 }, C_LINE);
	if (ng) {
		uint32_t cp = sel_cp();
		char u8[5], t[160], h[16], nm[120];
		int n = cc_utf8(cp, u8);
		u8[n] = 0;
		if (ls && lf) {                         /* the loupe */
			int32_t side = 96 / lscale;
			struct mv_font_metrics m = { .size = sizeof m };
			mv_font_metrics(lf, &m);
			mv_fill(ls, &(mv_rect_t){ 0, 0, 32, 32 }, C_WHITE);
			if (cp == 0x20 || cp == 0xA0) {
				int32_t x = side / 2 - 5, y = side / 2 + 3;
				mv_fill(ls, &(mv_rect_t){ (int16_t)x, (int16_t)y, 11, 1 }, C_OFF);
				mv_fill(ls, &(mv_rect_t){ (int16_t)x, (int16_t)(y - 3), 1, 3 }, C_OFF);
				mv_fill(ls, &(mv_rect_t){ (int16_t)(x + 10), (int16_t)(y - 3), 1, 3 }, C_OFF);
			} else
				mv_text(ls, lf, (side - mv_text_width(lf, u8, n)) / 2, (side - (m.ascent + m.descent)) / 2 + m.ascent, u8, n, C_TXT);
			mv_get(ls, &(mv_rect_t){ 0, 0, (int16_t)side, (int16_t)side }, lpx, 64);
			for (int32_t y = 0; y < side; y++) {        /* each pixel lscale x lscale: a row made, then copied */
				uint16_t *d = big + y * lscale * 96;
				const uint16_t *sp = lpx + y * 32;
				for (int32_t x = 0; x < side; x++)
					for (int r = 0; r < lscale; r++) *d++ = sp[x];
				for (int r = 1; r < lscale; r++) memcpy(big + (y * lscale + r) * 96, big + y * lscale * 96, 96 * 2);
			}
			mv_put(s, ox + 2, oy + 2, big, 96, 96, 192, MV_FMT_RGB565);
		}
		int32_t tx = ox + 116;
		snprintf(t, sizeof t, "U+%04lX", (unsigned long)cp);
		int32_t aw = mv_text(s, b20, tx, oy + 22, t, -1, C_TXT);
		snprintf(t, sizeof t, "·  %s", group_name(cfg.group ? cfg.group : cc_group_of(cp)));
		mv_text(s, r13, tx + aw + 14, oy + 21, t, -1, C_DIM);
		cc_name(cp, nm, sizeof nm);
		mv_text(s, r13, tx, oy + 46, nm, mv_text_fit(r13, nm, -1, iw - 116 - ox - 4), C_TXT);
		cc_hex(cp, h, sizeof h);
		snprintf(t, sizeof t, T(30, "UTF-8: %s   ·   decimal: %lu   ·   HTML: &#%lu;"), h, (unsigned long)cp, (unsigned long)cp);
		mv_text(s, r13, tx, oy + 68, t, mv_text_fit(r13, t, -1, iw - 116 - ox - 4), C_DIM);
		const char *hint = T(31, "Double click or Enter: to the line; Ctrl+C: copy the character");
		mv_text(s, r12, tx, oy + 90, hint, mv_text_fit(r12, hint, -1, iw - 116 - ox - 4), C_OFF);
	}
	if (is) mv_copy(win, 10, y0, is, &(mv_rect_t){ 0, 0, (int16_t)iw, 100 });
	cost_put("info", mv_time_us() - t0);
}
static mv_surface_t *line_s;
static int32_t line_w;
static void status_draw(void)
{
	mv_surface_t *win = mv_win_surface(w), *s;
	if (!win) return;
	if (line_s && line_w != ww) { mv_surface_free(line_s); line_s = 0; }
	if (!line_s && ww > 0) { line_s = mv_surface_new((uint32_t)ww, LINE_H, MV_FMT_RGB565, 0); line_w = ww; }
	s = line_s ? line_s : win;
	int32_t y = line_s ? 0 : wh - LINE_H;
	char t[260];
	if (status_msg[0]) snprintf(t, sizeof t, "%s", status_msg);
	else if (face >= 0) snprintf(t, sizeof t, T(32, "%s · characters: %d · %s, %d px"), group_name(cfg.group), ng, F.f[face].family, F.f[face].px);
	else snprintf(t, sizeof t, "%s", T(33, "No fonts in /disk/System/Fonts"));
	mv_fill(s, &(mv_rect_t){ 0, (int16_t)y, (int16_t)ww, LINE_H }, C_PAGE);
	mv_fill(s, &(mv_rect_t){ 0, (int16_t)y, (int16_t)ww, 1 }, C_SEP);
	mv_text(s, r12, 8, y + 16, t, mv_text_fit(r12, t, -1, ww - 16), C_DIM);
	if (line_s) mv_copy(win, 0, wh - LINE_H, line_s, &(mv_rect_t){ 0, 0, (int16_t)ww, LINE_H });
}
static void say(const char *m)          /* an action's message in the status line (until the selection moves) */
{
	snprintf(status_msg, sizeof status_msg, "%s", m);
	status_draw();
}
static void own_draw(void)
{
	geometry();
	grid_draw();
	info_draw();
	status_draw();
	mv_win_update(w, 0);
}

/* ---------------------------------------------------------------- the selection */
static void select_i(int i)             /* the grid scrolled to show it; two cells redrawn */
{
	uint64_t t0 = mv_time_us();
	if (i < 0 || i >= ng) return;
	int was = sel;
	sel = i;
	cfg.cp = sel_cp();
	int t = cc_top(sel, top, ng, cols, rows);
	if (t != top) scroll_to(t);
	cell_show(was);
	cell_show(sel);
	if (status_msg[0]) { status_msg[0] = 0; status_draw(); }
	info_draw();
	mv_win_update(w, 0);
	cost_put("select", mv_time_us() - t0);
	dump();
}
static void focus_grid(int on)
{
	if (on == gfocus) return;
	gfocus = on;
	cell_show(sel);
	mv_win_update(w, 0);
	dump();
}
static void group_set(int g)            /* the selected character kept if in the group */
{
	uint32_t cp = cfg.cp;
	cfg.group = g;
	ng = cc_group(cps, ncp, g, gidx);
	sel = 0;
	for (int k = 0; k < ng; k++) if (cps[gidx[k]] == cp) sel = k;
	cfg.cp = sel_cp();
	top = 0;
	geometry();
	top = cc_top(sel, sel / cols - rows / 2 > 0 ? sel / cols - rows / 2 : 0, ng, cols, rows);   /* it in the middle */
	if (u && mv_ui_get(u, e_groups) != g) mv_ui_set(u, e_groups, g);
}

/* ---------------------------------------------------------------- the font */
static uint8_t fbuf[64 + 20 * CC_MAX];
static int load_face(int k)             /* its characters from its file; 0: kept the old */
{
	char p[96];
	snprintf(p, sizeof p, FONTS "/%s", F.f[k].file);
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), n = fd < 0 ? fd : mv_read(fd, fbuf, sizeof fbuf);
	if (fd >= 0) mv_close(fd);
	static uint32_t c2[CC_MAX];
	int m = n < 64 || cc_mvf_need(fbuf, F.f[k].bytes) < 0 ? -1 : cc_mvf(fbuf, (uint32_t)n, c2, CC_MAX);   /* cut, not a font: -1 */
	uint32_t fl = (F.f[k].style & 1 ? MV_FONT_BOLD : 0) | (F.f[k].style & 2 ? MV_FONT_ITALIC : 0);
	mv_font_t *g = m > 0 ? mv_font_open(F.f[k].family, F.f[k].px, fl) : 0;
	if (!g) return 0;                       /* damaged: the system's font reading refused it too */
	memcpy(cps, c2, sizeof(uint32_t) * (size_t)m);
	ncp = m;
	face = k;
	gf = g;
	lface = cc_loupe(&F, k, &lscale);
	g = lface >= 0 ? mv_font_open(F.f[lface].family, F.f[lface].px, fl) : 0;
	if (!g) { lface = k; lscale = F.f[k].px > 16 ? 3 : 4; g = gf; }   /* its largest damaged: this one enlarged */
	lf = g;
	snprintf(cfg.family, sizeof cfg.family, "%s", F.f[k].family);
	cfg.style = F.f[k].style;
	cfg.px = F.f[k].px;
	return 1;
}
static char size_t_[16][8];
static const char *style_t[4];
static void drops(void)                 /* the drops' rows and values from the face */
{
	if (face < 0 || !u) return;
	nfams = cc_families(&F, fams, 16);
	mv_ui_items(u, e_fam, fams, (uint32_t)nfams);
	for (int k = 0; k < nfams; k++) if (!strcmp(fams[k], F.f[face].family)) mv_ui_set(u, e_fam, k);
	nstyles = cc_styles(&F, F.f[face].family, styles);
	for (int k = 0; k < nstyles; k++) style_t[k] = style_name(styles[k]);
	mv_ui_items(u, e_style, style_t, (uint32_t)nstyles);
	for (int k = 0; k < nstyles; k++) if (styles[k] == F.f[face].style) mv_ui_set(u, e_style, k);
	nsizes = cc_sizes(&F, F.f[face].family, F.f[face].style, sizes, 16);
	const char *sz[16];
	for (int k = 0; k < nsizes; k++) { snprintf(size_t_[k], sizeof size_t_[k], "%d", sizes[k]); sz[k] = size_t_[k]; }
	mv_ui_items(u, e_size, sz, (uint32_t)nsizes);
	for (int k = 0; k < nsizes; k++) if (sizes[k] == F.f[face].px) mv_ui_set(u, e_size, k);
}
static char damaged[48];                /* the last damaged file left out */
static int face_take(const char *fam, int style, int px)   /* the nearest face that reads; the damaged ones out */
{
	for (;;) {
		int k = cc_find(&F, fam, style, px);
		if (k < 0) return 0;
		if (load_face(k)) return 1;
		snprintf(damaged, sizeof damaged, "%s", F.f[k].file);
		cc_faces_drop(&F, k);
		if (face > k) face--;
		else if (face == k) face = -1;
	}
}
static void font_choose(const char *fam, int style, int px)
{
	uint64_t t0 = mv_time_us();
	damaged[0] = 0;
	if (!face_take(fam, style, px)) return;
	group_set(cfg.group);
	drops();
	status_msg[0] = 0;
	if (damaged[0]) snprintf(status_msg, sizeof status_msg, T(39, "The font file is damaged, left out: %s"), damaged);
	own_draw();
	cost_put("font", mv_time_us() - t0);
	dump();
}
static void faces_read(void)
{
	int32_t dd = mv_opendir(FONTS);
	if (dd < 0) return;
	struct mv_dirent e = { .size = sizeof e };
	while (mv_readdir(dd, &e) == 0) cc_faces_add(&F, e.name, (uint32_t)e.bytes);   /* by the names: a file read when chosen */
	mv_close(dd);
}

/* ---------------------------------------------------------------- the line, the clipboard, «Перейти» */
static void line_get(void) { if (u) mv_ui_text_get(u, e_line, cfg.line, sizeof cfg.line); }
static void add_char(void)
{
	line_get();
	if (!ng || !cc_append(cfg.line, sizeof cfg.line, sel_cp())) return;
	mv_ui_text(u, e_line, cfg.line);
	dump();
}
static void quoted(char *b, int size, const char *what, const char *s)   /* «s» cut to fit the status line */
{
	char q[120];
	int32_t n = mv_text_fit(r12, s, -1, 300);
	snprintf(q, sizeof q, "%.*s%s", (int)n, s, s[n] ? "…" : "");
	snprintf(b, (size_t)size, what, q);
}
static void copy_char(void)
{
	if (!ng) return;
	char u8[5], m[200];
	int n = cc_utf8(sel_cp(), u8);
	u8[n] = 0;
	if (mv_clip_put(CLIP_TYPE, u8, (uint32_t)n) < 0) return;
	quoted(m, sizeof m, T(34, "Copied: «%s»"), u8);
	say(m);
	mv_win_update(w, 0);
}
static void copy_line(void)
{
	line_get();
	char m[200], t[200];
	if (mv_clip_put(CLIP_TYPE, cfg.line, (uint32_t)strlen(cfg.line)) < 0) return;
	quoted(t, sizeof t, T(34, "Copied: «%s»"), cfg.line);
	snprintf(m, sizeof m, T(36, "%s (characters: %d, bytes: %d)"), t, cc_chars(cfg.line), (int)strlen(cfg.line));
	say(m);
	mv_win_update(w, 0);
}
static void copy_text(const char *s)
{
	char m[200];
	if (mv_clip_put(CLIP_TYPE, s, (uint32_t)strlen(s)) < 0) return;
	quoted(m, sizeof m, T(34, "Copied: «%s»"), s);
	say(m);
	mv_win_update(w, 0);
}
static void goto_show(void)
{
	if (goto_on) { mv_ui_focus(u, e_goto); return; }
	goto_on = 1;
	mv_ui_text(u, e_goto, "");
	mv_ui_show(u, e_gotol, 1);
	mv_ui_show(u, e_goto, 1);
	mv_ui_focus(u, e_goto);
	focus_grid(0);
	dump();
}
static void goto_hide(void)
{
	goto_on = 0;
	mv_ui_show(u, e_gotol, 0);              /* ui drawn again whole: own parts too */
	mv_ui_show(u, e_goto, 0);
	gfocus = 1;
	if (e_groups) mv_ui_focus(u, e_groups);
	own_draw();
	dump();
}
static void goto_do(void)
{
	char s[64], m[200];
	mv_ui_text_get(u, e_goto, s, sizeof s);
	int k = cc_goto(s, cps, ncp);
	if (k < 0) {
		quoted(m, sizeof m, T(37, "Not found: «%s»"), s);
		say(m);
		mv_win_update(w, 0);
		return;
	}
	cfg.cp = cps[k];
	if (cfg.group != CC_G_ALL && cc_group_of(cps[k]) != cfg.group) group_set(CC_G_ALL);
	else group_set(cfg.group);
	char u8[5];
	int n = cc_utf8(cps[k], u8);
	u8[n] = 0;
	snprintf(m, sizeof m, T(38, "Found: U+%04lX «%s» in the group «%s»"), (unsigned long)cps[k], u8, group_name(cc_group_of(cps[k])));
	goto_hide();
	say(m);
	mv_win_update(w, 0);
}

/* ---------------------------------------------------------------- the elements, the settings, the menus */
static void build(void)
{
	struct mv_ui_item it = { .size = sizeof it };
#define ADD(kind_, x_, y_, w_, h_, text_, val_) (it.kind = (kind_), it.x = (int16_t)(x_), it.y = (int16_t)(y_), \
	it.w = (int16_t)(w_), it.h = (int16_t)(h_), it.text = (text_), it.value = (val_), mv_ui_add(u, &it))
	it.flags = 0;
	ADD(MV_UI_LABEL, 12, 14, 48, 16, T(40, "Font:"), 0);
	e_fam = ADD(MV_UI_DROP, 62, 10, 170, 0, "", 0);
	e_style = ADD(MV_UI_DROP, 238, 10, 120, 0, "", 0);
	e_size = ADD(MV_UI_DROP, 364, 10, 70, 0, "", 0);
	it.flags = MV_UI_HIDDEN;
	e_gotol = ADD(MV_UI_LABEL, 452, 14, 58, 16, T(41, "Go to:"), 0);
	it.max = 32;
	e_goto = ADD(MV_UI_FIELD, 512, 10, 126, 0, "", 0);
	it.max = 0;
	it.flags = MV_UI_TALL;
	e_groups = ADD(MV_UI_LIST, 10, GY, 150, CH - LOW - GY, "", cfg.group);
	const char *gn[CC_GROUPS];
	for (int g = 0; g < CC_GROUPS; g++) gn[g] = group_name(g);
	mv_ui_items(u, e_groups, gn, CC_GROUPS);
	mv_ui_set(u, e_groups, cfg.group);
	it.flags = MV_UI_BOTTOM;
	ADD(MV_UI_LABEL, 10, CH - 62 + 4, 54, 16, T(42, "Line:"), 0);
	it.flags = MV_UI_BOTTOM | MV_UI_WIDE;
	it.max = (int32_t)sizeof cfg.line - 1;
	e_line = ADD(MV_UI_FIELD, 66, CH - 62, CW - 20 - 56 - 220, 0, cfg.line, 0);
	it.max = 0;
	it.flags = MV_UI_BOTTOM | MV_UI_RIGHT;
	e_clear = ADD(MV_UI_BUTTON, CW - 10 - 210, CH - 62, 100, 0, T(43, "Clear"), 0);
	it.flags = MV_UI_BOTTOM | MV_UI_RIGHT | MV_UI_DEFAULT;
	e_copy = ADD(MV_UI_BUTTON, CW - 10 - 104, CH - 62, 104, 0, T(44, "Copy"), 0);
#undef ADD
}
static void cfg_read(void)
{
	char b[1024];
	cc_cfg_default(&cfg);
	int32_t fd = mv_open(CFG, MV_O_RDONLY, 0), n = fd < 0 ? fd : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	if (n <= 0) return;
	b[n] = 0;
	cc_cfg_read(&cfg, b);
}
static void cfg_write(void)
{
	char b[1024];
	line_get();
	int n = cc_cfg_write(&cfg, b, sizeof b);
	mv_mkdir("/disk/System/Settings", 0755);
	int32_t fd = mv_open(CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, b, (uint32_t)n); mv_close(fd); }
}

enum { M_CLOSE = 1000, M_COPYCH, M_COPYLINE, M_CLEAR, M_GOTO, M_ABOUT, M_ADD, M_CODE, M_HTML, M_G0 = 1040, M_SEP = 1090 };
/* (past a drop's rows: ui's MV_EV_MENU while one is open is its row number, 1..n) */
static struct mv_menu_item menu[32];
static int nmenu;
static void item(const char *t, uint32_t id, uint16_t fl, uint8_t lv, uint32_t key, uint32_t mods)
{
	menu[nmenu++] = (struct mv_menu_item){ t, id, fl, lv, 0, key, mods, 0, 0 };
}
static void menu_set(void)
{
	nmenu = 0;
	item(T(100, "File"), 1, 0, 0, 0, 0);
	item(T(101, "Close"), M_CLOSE, 0, 1, 0x1A, MV_MOD_CTRL);
	item(T(102, "Edit"), 2, 0, 0, 0, 0);
	item(T(103, "Copy character"), M_COPYCH, 0, 1, 0x06, MV_MOD_CTRL);
	item(T(104, "Copy line"), M_COPYLINE, 0, 1, 0x06, MV_MOD_CTRL | MV_MOD_SHIFT);
	item(T(105, "Clear line"), M_CLEAR, 0, 1, 0, 0);
	item("", M_SEP, MV_MENU_SEP, 1, 0, 0);
	item(T(106, "Go to…"), M_GOTO, 0, 1, 0x09, MV_MOD_CTRL);
	item(T(107, "View"), 3, 0, 0, 0, 0);
	for (int g = 0; g < CC_GROUPS; g++) item(group_name(g), M_G0 + (uint32_t)g, g == cfg.group ? MV_MENU_CHECKED : 0, 1, 0, 0);
	item(T(108, "Help"), 4, 0, 0, 0, 0);
	item(T(109, "About"), M_ABOUT, 0, 1, 0, 0);
	if (w) mv_win_menu(w, menu, (uint32_t)nmenu);
}
static void context_menu(int32_t x, int32_t y)
{
	static char code[96], html[96];
	static struct mv_menu_item m[5];
	snprintf(code, sizeof code, T(110, "Copy code U+%04lX"), (unsigned long)sel_cp());
	snprintf(html, sizeof html, T(111, "Copy as &#%lu;"), (unsigned long)sel_cp());
	m[0] = (struct mv_menu_item){ T(103, "Copy character"), M_COPYCH, 0, 1, 0, 0x06, MV_MOD_CTRL, 0, 0 };
	m[1] = (struct mv_menu_item){ T(112, "Add to the line"), M_ADD, 0, 1, 0, 0x28, 0, 0, 0 };
	m[2] = (struct mv_menu_item){ "", M_SEP + 1, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 };
	m[3] = (struct mv_menu_item){ code, M_CODE, 0, 1, 0, 0, 0, 0, 0 };
	m[4] = (struct mv_menu_item){ html, M_HTML, 0, 1, 0, 0, 0, 0, 0 };
	mv_menu_popup(w, m, 5, x, y);
}
static void about(void)
{
	struct mv_win_new n = { sizeof n, T(109, "About"), MV_WIN_CENTER, MV_WIN_CENTER, 318, 144, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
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
	mv_font_t *b13 = mv_font_open(0, TH_PX(13), MV_FONT_BOLD);
	if (s) {
		if (ic) { mv_put(ic, 0, 0, cicon48, 48, 48, 96, MV_FMT_ARGB4444); mv_blend(s, 16, 16, ic, 0); }
		mv_text(s, b13, 80, 34, T(0, "Character map"), -1, C_TXT);
		mv_text(s, r13, 80, 54, T(113, "The system fonts' characters"), -1, C_DIM);
		mv_text(s, r13, 80, 72, "Malvina, 2026", -1, C_DIM);
		mv_win_update(d, 0);
	}
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	for (;;) {
		int got = mv_event(&e, au ? mv_ui_timeout(au) : MV_FOREVER) == 1;
		if (got && e.win != d) continue;        /* modal */
		if (got && e.type == MV_EV_CLOSE) break;
		if (got && e.type == MV_EV_KEY_DOWN && (e.key == 0x29 || e.key == 0x28)) break;
		if (au && mv_ui_event(au, got ? &e : 0, &a) == 1 && a.id == ok && a.what == MV_UI_PRESS) break;
	}
	if (ic) mv_surface_free(ic);
	if (au) mv_ui_free(au);
	mv_win_close(d);
}

/* ---------------------------------------------------------------- the loop */
static void menu_act(uint32_t id)
{
	char t[24];
	switch (id) {
	case M_CLOSE: quit = 1; break;
	case M_COPYCH:                          /* in a field: its selection */
		if (gfocus || mv_ui_edit(u, MV_UI_COPY) == MV_ENOENT) copy_char();
		break;
	case M_COPYLINE: copy_line(); break;
	case M_CLEAR: mv_ui_text(u, e_line, ""); line_get(); dump(); break;
	case M_GOTO: goto_show(); break;
	case M_ABOUT: about(); break;
	case M_ADD: add_char(); break;
	case M_CODE: snprintf(t, sizeof t, "U+%04lX", (unsigned long)sel_cp()); copy_text(t); break;
	case M_HTML: snprintf(t, sizeof t, "&#%lu;", (unsigned long)sel_cp()); copy_text(t); break;
	default:
		if (id >= M_G0 && id < M_G0 + CC_GROUPS) { group_set((int)(id - M_G0)); status_msg[0] = 0; own_draw(); menu_set(); dump(); }
	}
}
static void ui_act(const struct mv_ui_act *a)
{
	if (a->what == MV_UI_CHANGE && a->id == e_fam && a->value >= 0 && a->value < nfams) font_choose(fams[a->value], cfg.style, cfg.px);
	else if (a->what == MV_UI_CHANGE && a->id == e_style && a->value >= 0 && a->value < nstyles) font_choose(cfg.family, styles[a->value], cfg.px);
	else if (a->what == MV_UI_CHANGE && a->id == e_size && a->value >= 0 && a->value < nsizes) font_choose(cfg.family, cfg.style, sizes[a->value]);
	else if (a->what == MV_UI_CHANGE && a->id == e_groups && a->value >= 0 && a->value < CC_GROUPS && a->value != cfg.group) {
		group_set(a->value);
		status_msg[0] = 0;
		own_draw();
		menu_set();
		dump();
	} else if (a->what == MV_UI_PRESS && a->id == e_clear) { mv_ui_text(u, e_line, ""); line_get(); dump(); }
	else if (a->what == MV_UI_PRESS && a->id == e_copy) copy_line();
	else if (a->what == MV_UI_EDIT && a->id == e_line) { line_get(); dump(); }
}
static int in_grid(int32_t x, int32_t y) { return x >= GX && x < grid_r() && y >= GY && y < grid_b(); }
static int cell_at(int32_t x, int32_t y)        /* the index in gidx under x, y; -1: none */
{
	int32_t cx = x - GX, cy = y - GY;
	if (cx <= 0 || cy <= 0 || cx >= cols * cell || cy >= rows * cell) return -1;
	int i = (top + cy / cell) * cols + cx / cell;
	return i < ng ? i : -1;
}
static int drag = -1;                   /* the thumb held: the pointer's y minus the thumb's top */
static void bar_press(int32_t y)
{
	int32_t pos, sz, ty = GY + 1 + 2;
	bar_geo(&pos, &sz);
	int mt = cc_maxtop(ng, cols, rows);
	if (y >= ty + pos && y < ty + pos + sz) { drag = y - (ty + pos); return; }
	int t = top + (y < ty + pos ? -rows : rows);
	scroll_to(t < 0 ? 0 : t > mt ? mt : t);
	mv_win_update(w, 0);
	dump();
}
static void bar_drag(int32_t y)
{
	int32_t pos, sz, room = gs_h - 2 - 4;
	bar_geo(&pos, &sz);
	int mt = cc_maxtop(ng, cols, rows);
	if (room <= sz || !mt) return;
	int32_t p = y - drag - (GY + 1 + 2);
	int t = (int)((p * mt + (room - sz) / 2) / (room - sz));
	t = t < 0 ? 0 : t > mt ? mt : t;
	if (t != top) { scroll_to(t); mv_win_update(w, 0); }
}
static int key_move(uint32_t k)         /* CC_LEFT .., -1: not a move */
{
	switch (k) {
	case 0x50: return CC_LEFT;
	case 0x4F: return CC_RIGHT;
	case 0x52: return CC_UP;
	case 0x51: return CC_DOWN;
	case 0x4B: return CC_PGUP;
	case 0x4E: return CC_PGDN;
	case 0x4A: return CC_HOME;
	case 0x4D: return CC_END;
	}
	return -1;
}
static void jump(uint32_t ch)           /* a typed character: there (in all, if not in the group) */
{
	for (int k = 0; k < ng; k++) if (cps[gidx[k]] == ch) { select_i(k); return; }
	for (int k = 0; k < ncp; k++)
		if (cps[k] == ch) {
			cfg.cp = ch;
			group_set(CC_G_ALL);
			status_msg[0] = 0;
			own_draw();
			menu_set();
			dump();
			return;
		}
}
static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&r12, 0, 12, 0);
	th_font(&r13, 0, 13, 0);
	th_font(&b20, 0, 20, MV_FONT_BOLD);
}
int main(void)
{
	l10n_cat = mv_cat_open("charmap");      /* named as its file (mvx2_local_name: the top bar, the menus) */
	cfg_read();
	dump_file = mv_getenv("CM_DUMP");
	cost_file = mv_getenv("CM_COST");
	th_take();
	fonts();
	uint64_t t0 = mv_time_us();
	faces_read();
	face_take(cfg.family, cfg.style, cfg.px);
	cost_put("fonts", mv_time_us() - t0);
	menu_set();
	struct mv_win_new n = { sizeof n, T(0, "Character map"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR | MV_WIN_RESIZE,
	                        MV_FMT_RGB565, 255, 540, 400 };
	if (!(w = mv_win_open(&n)) || !(u = mv_ui_new(w))) return 1;
	mv_win_menu(w, menu, (uint32_t)nmenu);
	build();
	group_set(cfg.group);
	drops();
	mv_ui_draw(u);
	own_draw();
	dump();
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	uint32_t last_ms = 0;
	int last_i = -1;
	while (!quit) {
		int got = mv_event(&e, u ? mv_ui_timeout(u) : MV_FOREVER) == 1;
		if (th_new()) { fonts(); mv_ui_draw(u); own_draw(); }
		if (!got) {
			if (mv_ui_event(u, 0, &a) == 1) ui_act(&a);
			continue;
		}
		if (e.win != w) { if (mv_ui_event(u, &e, &a) == 1) ui_act(&a); continue; }
		uint32_t mods = e.mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI);
		switch (e.type) {
		case MV_EV_CLOSE: quit = 1; break;
		case MV_EV_MENU:                        /* a drop's row (ui's) or the program's */
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
			else if (e.key >= M_CLOSE) menu_act(e.key);
			break;
		case MV_EV_RESIZE:
			ww = e.w; wh = e.h;
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
			own_draw();
			dump();
			break;
		case MV_EV_KEY_DOWN:
			if (goto_on && !mods && (e.key == 0x28 || e.key == 0x29)) {
				if (e.key == 0x28) goto_do();
				else { status_msg[0] = 0; goto_hide(); }   /* Esc: its «not found» gone too */
				break;
			}
			if (mods == MV_MOD_CTRL && !gfocus && (e.key == 0x19 || e.key == 0x1B || e.key == 0x04 || e.key == 0x1D)) {   /* a field's V X A Z */
				mv_ui_edit(u, e.key == 0x19 ? MV_UI_PASTE : e.key == 0x1B ? MV_UI_CUT : e.key == 0x04 ? MV_UI_ALL : MV_UI_UNDO);
				line_get();
				dump();
				break;
			}
			if (gfocus && !mods) {
				int mk = key_move(e.key);
				if (mk >= 0) { select_i(cc_move(sel, ng, cols, rows, mk)); break; }
				if (e.key == 0x28) { add_char(); break; }
				if (e.key == 0x65) {            /* the Menu key: at the cell */
					int r = sel / cols - top;
					context_menu(GX + (sel % cols) * cell + cell / 2, GY + (r + 1) * cell);
					break;
				}
				if (e.key == 0x2B) { focus_grid(0); if (mv_ui_event(u, &e, &a) == 1) ui_act(&a); }   /* Tab: to ui */
				break;                          /* the rest: the characters come as MV_EV_CHAR */
			}
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
			break;
		case MV_EV_CHAR:
			if (gfocus && !mods && e.ch >= 0x20) { jump(e.ch); break; }
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
			break;
		case MV_EV_BUTTON_DOWN:
			if (in_grid(e.x, e.y)) {
				if (e.x >= grid_r() - SBW) { if (e.button == 1) bar_press(e.y); break; }
				int i = cell_at(e.x, e.y);
				if (!gfocus) { mv_ui_focus(u, e_groups); focus_grid(1); }
				if (i < 0) break;
				if (i != sel) select_i(i);
				if (e.button == 2) { context_menu(e.x, e.y); break; }
				if (e.button == 1 && i == last_i && e.time_ms - last_ms < 400) { add_char(); last_i = -1; break; }
				last_i = i;
				last_ms = e.time_ms;
				break;
			}
			if (e.y < GY || e.y >= wh - 62 || (e.x < GX && e.y < grid_b())) focus_grid(0);   /* the font row, the groups, the line row */
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
			break;
		case MV_EV_MOUSE_MOVE:
			if (drag >= 0) { bar_drag(e.y); break; }
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
			break;
		case MV_EV_BUTTON_UP:
			if (drag >= 0) { drag = -1; dump(); break; }
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
			break;
		case MV_EV_WHEEL:
			if (in_grid(e.x, e.y)) {
				int mt = cc_maxtop(ng, cols, rows), t = top - 3 * e.dy;
				scroll_to(t < 0 ? 0 : t > mt ? mt : t);
				mv_win_update(w, 0);
				dump();
				break;
			}
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
			break;
		default:
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
		}
	}
	cfg_write();
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
