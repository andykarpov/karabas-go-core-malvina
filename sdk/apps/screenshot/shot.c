/* Malvina OS: /disk/Programs/Screenshot.mvx, «Снимок экрана» (Б1.7, the approved sketch docs/sketches/b17-shot.png,
 * icon B). wm draws the screen as shown into the program's surface (mv_screen_grab, OS-API 73: the program's own
 * windows left out, the pointer if asked), mv_win_at tells the window at a point (for «Окно»).
 *  - the window (A): what (the whole screen, a window, an area), the delay, the pointer, the folder, PNG / BMP, «Снять»;
 *    taking hides it first;
 *  - «Окно» / «Область» (B, C): the screen taken first, shown frozen (a full-screen window, darker) - a window under the
 *    pointer lit (a click takes it), an area drawn with the mouse (its handles move the edges; Enter takes it);
 *  - the picture taken (D): saved at once to the folder as "Screenshot YYYY-MM-DD HH-MM-SS.png" (О15.5: English in any locale) (BMP: 24 bits, written
 *    here), shown reduced, «Открыть в Рисовалке», «Показать в папке», «Новый снимок».
 * wm's keys start it (or tell it, MV_EV_OPEN): PrtSc "screen" (saved at once), Alt+PrtSc "window x y w h" (the
 * focused window), Shift+PrtSc "area"; then only the picture's window, closing it ends the program.
 * The settings: /disk/System/Settings/screenshot.cfg. The texts: English, the catalog "screenshot" (ru:
 * apps/screenshot/ru.cat). The test (tests/b1shot): SC_DUMP=<file> the state after every action, SC_COST=<file> the
 * times. */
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
#include "shotcore.h"
#include "os/docs.h"
#include "sicon.h"

static mv_catalog_t *l10n_cat;

#define CFG "/disk/System/Settings/screenshot.cfg"
#define SW 800
#define SH 600
#define CW 378                          /* the window's content (the sketch's 380 x 316) */
#define CH 290
#define RW 578                          /* the picture's window (580 x 452) */
#define RH 426
#define PV_W (RW - 40)                  /* the picture reduced into PV_W x PV_H */
#define PV_H 300
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_FIELD TH(0xFFE4E6EAu, TD_SIDE)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF646A74u, TD_DIM)
#define C_OFF TH(0xFFA0A6B0u, TD_OFF)
#define C_LINE TH(0xFF969EAAu, TD_LINE)
#define C_SEP TH(0xFFD6DAE0u, TD_SEP)
#define C_HI 0xFF5A96F0u                /* the lit window, the area */
#define C_HINT 0xFF1C222Cu
#define C_HINT_EDGE 0xFF5A6474u
#define C_WHITE 0xFFFFFFFFu
#define C_DARK 0x73000000u              /* the frozen screen darker: 45 % black */

static mv_win_t *w, *rw;                /* the window (A), the picture's (D) */
static mv_ui_t *u, *ru;
static mv_font_t *r12, *r13, *b13;
static struct sc_cfg cfg;
static int quit, main_seen;             /* main_seen: the window (A) was shown (closing the picture goes back to it) */
static const char *dump_file, *cost_file;
static int64_t test_now;                /* SC_NOW (the tests): the time of the files' names, seconds since 1970 */
static char last_path[300], last_name[100], last_info[200], hover_name[64], shown[300];
static struct sc_rect last_r;
static struct sc_rect pr;               /* the picker's: lit / drawn; w 0: none */
static mv_win_t *pw;                    /* the picker, 0: none */
static uint32_t last_bytes;
static int32_t last_err;
static const char *mode = "main";

static int32_t e_r[3], e_delay, e_ptr, e_folder, e_dots, e_format, e_take;
static int32_t e_paint, e_show, e_new, file_dlg = -1;

/* ---------------------------------------------------------------- the test's dump */
static void dump(void)
{
	if (!dump_file) return;
	char b[900];
	int n = snprintf(b, sizeof b, "mode=%s what=%d delay=%d pointer=%d format=%d rect=%ld,%ld,%ld,%ld bytes=%lu err=%ld main=%d hover=%s\tfolder=%s\tfile=%s\tinfo=%s\tshown=%s\n",
	                 mode, cfg.what, cfg.delay, cfg.pointer, cfg.format, (long)(pw ? pr : last_r).x, (long)(pw ? pr : last_r).y,
	                 (long)(pw ? pr : last_r).w, (long)(pw ? pr : last_r).h,
	                 (unsigned long)last_bytes, (long)last_err, w != 0, hover_name[0] ? hover_name : "-", cfg.folder,
	                 last_path[0] ? last_path : "-", last_info, shown[0] ? shown : "-");
	int32_t f;
	for (int k = 0; (f = mv_open(dump_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644)) == MV_EBUSY && k < 100; k++)
		mv_sleep_us(10000);             /* the test reading it (FatFs's lock): the last state must not be lost */
	if (f >= 0) { mv_write(f, b, (uint32_t)n); mv_close(f); }
}
static const char *const COST_K[5] = { "grab", "save", "preview", "picker", "lit" };
static uint32_t costs[5];
static void cost_put(const char *what, uint64_t us)
{
	if (!cost_file) return;
	for (int k = 0; k < 5; k++) if (!strcmp(what, COST_K[k])) costs[k] = (uint32_t)us;
	char b[160];
	int n = 0;
	for (int k = 0; k < 5; k++) n += snprintf(b + n, sizeof b - (size_t)n, "%s %lu\n", COST_K[k], (unsigned long)costs[k]);
	int32_t f;
	for (int k = 0; (f = mv_open(cost_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644)) == MV_EBUSY && k < 100; k++)
		mv_sleep_us(10000);
	if (f >= 0) { mv_write(f, b, (uint32_t)n); mv_close(f); }
}

/* ---------------------------------------------------------------- the settings */
static void cfg_read(void)
{
	char b[1024];
	sc_cfg_default(&cfg);
	int32_t fd = mv_open(CFG, MV_O_RDONLY, 0), n = fd < 0 ? fd : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	if (n > 0) { b[n] = 0; sc_cfg_read(&cfg, b); }
	if (!strcmp(cfg.folder, MV_DOCS_DISK "/Screenshots"))   /* О23: the usual place: with the documents, on SD2 if they are there */
		snprintf(cfg.folder, sizeof cfg.folder, "%s/Screenshots", mv_docs_dir());
}
static void cfg_get(void)                       /* the window's elements -> cfg */
{
	if (!u) return;
	for (int k = 0; k < 3; k++) if (mv_ui_get(u, e_r[k])) cfg.what = k;
	cfg.delay = mv_ui_get(u, e_delay);
	cfg.pointer = mv_ui_get(u, e_ptr) != 0;
	cfg.format = mv_ui_get(u, e_format);
	char f[sizeof cfg.folder];
	if (mv_ui_text_get(u, e_folder, f, sizeof f) < (int32_t)sizeof f && f[0] == '/') {
		size_t l = strlen(f);
		while (l > 1 && f[l - 1] == '/') f[--l] = 0;
		strcpy(cfg.folder, f);
	}
}
static void cfg_write(void)
{
	char b[512];
	cfg_get();
	int n = sc_cfg_write(&cfg, b, sizeof b);
	mv_mkdir("/disk/System/Settings", 0755);
	int32_t fd = mv_open(CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, b, (uint32_t)n); mv_close(fd); }
}

/* ---------------------------------------------------------------- the menus */
enum { M_TAKE = 1000, M_SCREEN, M_WINDOW, M_AREA, M_FOLDER, M_CLOSE, M_COPY, M_ABOUT, M_SEP = 1090 };
static struct mv_menu_item menu[16];
static int nmenu;
static void item(const char *t, uint32_t id, uint16_t fl, uint8_t lv, uint32_t key, uint32_t mods)
{
	menu[nmenu++] = (struct mv_menu_item){ t, id, fl, lv, 0, key, mods, 0, 0 };
}
static void menu_set(void)
{
	nmenu = 0;
	item(T(100, "File"), 1, 0, 0, 0, 0);
	item(T(101, "Take"), M_TAKE, 0, 1, 0, 0);   /* no Enter: wm's menu keys go first (a drop's list, the field); the button's */
	item(T(102, "Whole screen"), M_SCREEN, 0, 1, 0x46, 0);
	item(T(103, "Window…"), M_WINDOW, 0, 1, 0x46, MV_MOD_ALT);
	item(T(104, "Area…"), M_AREA, 0, 1, 0x46, MV_MOD_SHIFT);
	item("", M_SEP, MV_MENU_SEP, 1, 0, 0);
	item(T(105, "Open the screenshots' folder"), M_FOLDER, 0, 1, 0, 0);
	item("", M_SEP + 1, MV_MENU_SEP, 1, 0, 0);
	item(T(106, "Close"), M_CLOSE, 0, 1, 0x1A, MV_MOD_CTRL);
	item(T(107, "Edit"), 2, 0, 0, 0, 0);
	item(T(108, "Copy the file's path"), M_COPY, last_path[0] ? 0 : MV_MENU_OFF, 1, 0x06, MV_MOD_CTRL);
	item(T(109, "Help"), 3, 0, 0, 0, 0);
	item(T(110, "About"), M_ABOUT, 0, 1, 0, 0);
	if (w) mv_win_menu(w, menu, (uint32_t)nmenu);
	if (rw) mv_win_menu(rw, menu, (uint32_t)nmenu);
}

/* ---------------------------------------------------------------- the window (A) */
static void main_draw(void)                     /* own: the heading, the keys' hints, the line */
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	mv_text(s, b13, 14, 24, T(10, "What to take"), -1, C_TXT);
	static const char *const keys[3] = { "PrtSc", "Alt+PrtSc", "Shift+PrtSc" };
	for (int k = 0; k < 3; k++) mv_text(s, r12, CW - 16 - mv_text_width(r12, keys[k], -1), 51 + 24 * k, keys[k], -1, C_OFF);
	mv_fill(s, &(mv_rect_t){ 14, 116, CW - 28, 1 }, C_SEP);
	mv_win_update(w, 0);
}
static void main_build(void)
{
	struct mv_ui_item it = { .size = sizeof it };
#define ADD(kind_, x_, y_, w_, h_, text_, val_) (it.kind = (kind_), it.x = (int16_t)(x_), it.y = (int16_t)(y_), \
	it.w = (int16_t)(w_), it.h = (int16_t)(h_), it.text = (text_), it.value = (val_), mv_ui_add(u, &it))
	static const char *radio[3];
	radio[0] = T(11, "Whole screen");
	radio[1] = T(12, "Window — click it");
	radio[2] = T(13, "Area — draw it with the mouse");
	it.group = 1;
	for (int k = 0; k < 3; k++) e_r[k] = ADD(MV_UI_RADIO, 22, 36 + 24 * k, 250, 20, radio[k], cfg.what == k);
	it.group = 0;
	ADD(MV_UI_LABEL, 14, 135, 84, 16, T(14, "Delay:"), 0);
	e_delay = ADD(MV_UI_DROP, 100, 128, 110, 0, "", 0);
	static char dl[SC_DELAYS][16];
	static const char *dn[SC_DELAYS];
	for (int k = 0; k < SC_DELAYS; k++) {
		if (!sc_delays[k]) snprintf(dl[k], sizeof dl[k], "%s", T(15, "None"));
		else snprintf(dl[k], sizeof dl[k], T(16, "%d s"), sc_delays[k]);
		dn[k] = dl[k];
	}
	mv_ui_items(u, e_delay, dn, SC_DELAYS);
	mv_ui_set(u, e_delay, cfg.delay);
	e_ptr = ADD(MV_UI_CHECK, 22, 162, 300, 20, T(17, "Mouse pointer in the picture"), cfg.pointer);
	ADD(MV_UI_LABEL, 14, 200, 84, 16, T(18, "Folder:"), 0);
	it.max = (int32_t)sizeof cfg.folder - 1;
	e_folder = ADD(MV_UI_FIELD, 100, 196, CW - 100 - 14 - 34, 0, cfg.folder, 0);
	it.max = 0;
	e_dots = ADD(MV_UI_BUTTON, CW - 44, 196, 30, 0, "…", 0);
	ADD(MV_UI_LABEL, 14, 234, 84, 16, T(19, "Format:"), 0);
	e_format = ADD(MV_UI_DROP, 100, 230, 90, 0, "", 0);
	static const char *fn[2] = { "PNG", "BMP" };
	mv_ui_items(u, e_format, fn, 2);
	mv_ui_set(u, e_format, cfg.format);
	it.flags = MV_UI_DEFAULT;
	e_take = ADD(MV_UI_BUTTON, CW - 124, CH - 40, 110, 0, T(20, "Take"), 0);
	it.flags = 0;
#undef ADD
}
static int main_open(void)
{
	if (w) { mv_win_show(w, 2); mv_win_opens(w, 1); mode = "main"; main_seen = 1; return 1; }
	struct mv_win_new n = { sizeof n, T(0, "Screenshot"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	if (!(w = mv_win_open(&n))) return 0;
	if (!(u = mv_ui_new(w))) { mv_win_close(w); w = 0; return 0; }
	main_build();
	menu_set();
	mv_ui_draw(u);
	main_draw();
	mv_win_opens(w, 1);
	mode = "main";
	main_seen = 1;
	return 1;
}

/* ---------------------------------------------------------------- taking */
static mv_surface_t *gs;                /* the screen taken (SW x SH) */
static int grab(void)
{
	if (!gs && !(gs = mv_surface_new(SW, SH, MV_FMT_RGB565, 0))) return 0;
	uint64_t t0 = mv_time_us();
	int32_t e = mv_screen_grab(gs, 0, 0, 0, cfg.pointer ? MV_GRAB_CURSOR : 0);
	cost_put("grab", mv_time_us() - t0);
	return e == 0;
}
static void hint_bar(mv_surface_t *s, const char *t)
{
	int32_t tw = mv_text_width(r13, t, -1) + 28, x = (SW - tw) / 2;
	mv_fill(s, &(mv_rect_t){ (int16_t)x, 36, (int16_t)tw, 28 }, C_HINT);
	mv_frame(s, &(mv_rect_t){ (int16_t)x, 36, (int16_t)tw, 28 }, C_HINT_EDGE);
	mv_text(s, r13, x + 14, 55, t, -1, C_WHITE);
}

/* The picker (B, C): a full-screen window with the frozen screen darker; the lit part from the screen as taken.
 * Only what changed is drawn again (the clip: the old and the new rectangle with their frames and the size). */
static mv_surface_t *ps, *ds;           /* the window's, the darker copy */
static int pwhat;
static int32_t hint_x0, hint_x1;
static void pick_paint(struct sc_rect a)
{
	uint64_t t0 = mv_time_us();
	struct sc_rect cl = { a.x - 8, a.y - 8, a.w + 16 + 90, a.h + 16 + 30 };   /* the frames, the size's box under it */
	if (!sc_clip(&cl, SW, SH)) return;
	mv_rect_t c = { (int16_t)cl.x, (int16_t)cl.y, (int16_t)cl.w, (int16_t)cl.h };
	mv_clip(ps, &c);
	mv_copy(ps, cl.x, cl.y, ds, &c);
	if (pr.w > 0) {
		mv_copy(ps, pr.x, pr.y, gs, &(mv_rect_t){ (int16_t)pr.x, (int16_t)pr.y, (int16_t)pr.w, (int16_t)pr.h });
		if (pwhat == SC_WINDOW)
			for (int i = 1; i <= 3; i++) mv_frame(ps, &(mv_rect_t){ (int16_t)(pr.x - i), (int16_t)(pr.y - i), (int16_t)(pr.w + 2 * i), (int16_t)(pr.h + 2 * i) }, C_HI);
		else {
			mv_frame(ps, &(mv_rect_t){ (int16_t)(pr.x - 1), (int16_t)(pr.y - 1), (int16_t)(pr.w + 2), (int16_t)(pr.h + 2) }, C_HI);
			int32_t xs[3] = { pr.x, pr.x + pr.w / 2, pr.x + pr.w - 1 }, ys[3] = { pr.y, pr.y + pr.h / 2, pr.y + pr.h - 1 };
			for (int j = 0; j < 3; j++)
				for (int i = 0; i < 3; i++) {
					if (i == 1 && j == 1) continue;
					mv_rect_t h = { (int16_t)(xs[i] - 3), (int16_t)(ys[j] - 3), 7, 7 };
					mv_fill(ps, &h, C_WHITE);
					mv_frame(ps, &h, C_HI);
				}
			char sz[32];
			snprintf(sz, sizeof sz, "%ld × %ld", (long)pr.w, (long)pr.h);
			int32_t tw = mv_text_width(r12, sz, -1) + 12, bx = pr.x + pr.w - tw, by = pr.y + pr.h + 6;
			if (bx < 0) bx = 0;
			if (by + 20 > SH) by = pr.y + pr.h - 26;
			mv_fill(ps, &(mv_rect_t){ (int16_t)bx, (int16_t)by, (int16_t)tw, 20 }, C_HINT);
			mv_text(ps, r12, bx + 6, by + 14, sz, -1, C_WHITE);
		}
	}
	mv_clip(ps, 0);
	mv_win_update(pw, &c);
	cost_put("lit", mv_time_us() - t0);
}
static void pick_hint(void)
{
	char t[200];
	if (pwhat == SC_AREA) snprintf(t, sizeof t, "%s", T(52, "Draw an area with the mouse; the edges can be moved   ·   Enter — take   ·   Esc — cancel"));
	else if (pr.w > 0) snprintf(t, sizeof t, T(50, "Click a window: «%s» %ld × %ld   ·   Esc — cancel"), hover_name, (long)pr.w, (long)pr.h);
	else snprintf(t, sizeof t, "%s", T(51, "Click a window   ·   Esc — cancel"));
	mv_copy(ps, hint_x0, 36, ds, &(mv_rect_t){ (int16_t)hint_x0, 36, (int16_t)(hint_x1 - hint_x0), 28 });   /* the old one gone */
	if (pr.w > 0) {                     /* the lit part under it */
		struct sc_rect o = { hint_x0, 36, hint_x1 - hint_x0, 28 }, l = pr;
		int32_t x0 = o.x > l.x ? o.x : l.x, y0 = o.y > l.y ? o.y : l.y;
		int32_t x1 = o.x + o.w < l.x + l.w ? o.x + o.w : l.x + l.w, y1 = o.y + o.h < l.y + l.h ? o.y + o.h : l.y + l.h;
		if (x1 > x0 && y1 > y0) mv_copy(ps, x0, y0, gs, &(mv_rect_t){ (int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0) });
	}
	int32_t tw = mv_text_width(r13, t, -1) + 28;
	int32_t ox0 = hint_x0, ox1 = hint_x1;
	hint_x0 = (SW - tw) / 2;
	hint_x1 = hint_x0 + tw;
	hint_bar(ps, t);
	int32_t a = ox0 < hint_x0 ? ox0 : hint_x0, b = ox1 > hint_x1 ? ox1 : hint_x1;
	mv_win_update(pw, &(mv_rect_t){ (int16_t)a, 36, (int16_t)(b - a), 28 });
}
static void pick_set(struct sc_rect n)
{
	struct sc_rect o = pr;
	pr = n;
	if (o.w > 0) pick_paint(o);
	if (n.w > 0) pick_paint(n);
	pick_hint();
	dump();
}
static uint32_t shape_of(int h)
{
	switch (h) {
	case SC_H_NW: case SC_H_SE: return MV_CURSOR_SIZE_D1;
	case SC_H_NE: case SC_H_SW: return MV_CURSOR_SIZE_D2;
	case SC_H_N: case SC_H_S: return MV_CURSOR_SIZE_V;
	case SC_H_E: case SC_H_W: return MV_CURSOR_SIZE_H;
	case SC_H_IN: return MV_CURSOR_MOVE;
	}
	return MV_CURSOR_ARROW;
}
static int pick(int what, struct sc_rect *out)  /* 1: chosen, 0: cancelled */
{
	uint64_t t0 = mv_time_us();
	struct mv_win_new n = { sizeof n, T(0, "Screenshot"), 0, 0, SW, SH, MV_WIN_FULLSCREEN | MV_WIN_TOPMOST, MV_FMT_RGB565, 255, 0, 0 };
	if (!(ds = mv_surface_new(SW, SH, MV_FMT_RGB565, 0))) return 0;
	if (!(pw = mv_win_open(&n)) || !(ps = mv_win_surface(pw))) { if (pw) mv_win_close(pw); pw = 0; mv_surface_free(ds); ds = 0; return 0; }
	mv_copy(ds, 0, 0, gs, 0);
	mv_fill(ds, 0, C_DARK);
	mv_copy(ps, 0, 0, ds, 0);
	pwhat = what;
	pr = (struct sc_rect){ 0, 0, 0, 0 };
	hover_name[0] = 0;
	hint_x0 = hint_x1 = SW / 2;
	pick_hint();
	mv_win_update(pw, 0);
	mode = what == SC_AREA ? "area" : "pick";
	cost_put("picker", mv_time_us() - t0);
	dump();
	struct mv_event e = { .size = sizeof e };
	enum { NEW = 100 };                     /* drag: a new area drawn (else a handle, SC_H_IN: all moved) */
	int done = -1, drag = SC_H_NONE;
	int32_t ax = 0, ay = 0, lx = 0, ly = 0;
	uint32_t last_ms = 0;
	while (done < 0) {
		if (mv_event(&e, MV_FOREVER) != 1) continue;
		if (e.win != pw) continue;              /* modal */
		switch (e.type) {
		case MV_EV_CLOSE: done = 0; break;
		case MV_EV_KEY_DOWN:
			if (e.key == 0x29) done = 0;
			else if (e.key == 0x28 && what == SC_AREA && pr.w > 0) done = 1;
			break;
		case MV_EV_MOUSE_MOVE:
			if (what == SC_WINDOW) {
				mv_rect_t o;
				char nm[64];
				struct sc_rect r = { 0, 0, 0, 0 };
				if (mv_win_at(e.x, e.y, &o, nm, sizeof nm) == 0) { r = (struct sc_rect){ o.x, o.y, o.w, o.h }; sc_clip(&r, SW, SH); }
				else nm[0] = 0;
				if (r.x != pr.x || r.y != pr.y || r.w != pr.w || r.h != pr.h) { strcpy(hover_name, nm); pick_set(r); }
			} else if (drag == NEW) pick_set(sc_norm(ax, ay, e.x, e.y, SW, SH));   /* a new one drawn */
			else if (drag != SC_H_NONE) { pick_set(sc_drag(&pr, drag, e.x - lx, e.y - ly, SW, SH)); lx = e.x; ly = e.y; }
			else mv_win_cursor(pw, shape_of(sc_hit(&pr, e.x, e.y)));
			break;
		case MV_EV_BUTTON_DOWN:
			if (e.button == 2) { done = 0; break; }
			if (e.button != 1) break;
			if (what == SC_WINDOW) { if (pr.w > 0) done = 1; break; }
			{
				int h = sc_hit(&pr, e.x, e.y);
				if (h == SC_H_IN && e.time_ms - last_ms < 400) { done = 1; break; }   /* a double click inside: taken */
				last_ms = e.time_ms;
				if (h != SC_H_NONE) { drag = h; lx = e.x; ly = e.y; }
				else { drag = NEW; ax = e.x; ay = e.y; pick_set(sc_norm(ax, ay, ax, ay, SW, SH)); }
			}
			break;
		case MV_EV_BUTTON_UP:
			if (drag != SC_H_NONE) { drag = SC_H_NONE; dump(); }
			break;
		}
	}
	*out = pr;
	mv_win_close(pw);
	pw = 0; ps = 0;
	mv_surface_free(ds);
	ds = 0;
	return done == 1 && pr.w > 0 && pr.h > 0;
}

/* ---------------------------------------------------------------- saving */
static int32_t bmp_write(const char *path, struct sc_rect r)
{
	static uint16_t px[SW];
	static uint8_t buf[32768];              /* written in big pieces: few writes (each row alone: seconds more) */
	int32_t fd = mv_open(path, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return fd;
	sc_bmp_head(buf, r.w, r.h);
	uint32_t n = 54, rb = ((uint32_t)r.w * 3 + 3) & ~3u;
	int32_t e = 0;
	for (int32_t y = r.y + r.h - 1; !e && y >= r.y; y--) {   /* the bottom row first */
		if (n + rb > sizeof buf) { if (mv_write(fd, buf, n) != (int32_t)n) e = MV_EIO; n = 0; }
		mv_get(gs, &(mv_rect_t){ (int16_t)r.x, (int16_t)y, (int16_t)r.w, 1 }, px, sizeof px);
		n += sc_bmp_row(px, r.w, buf + n);
	}
	if (!e && n && mv_write(fd, buf, n) != (int32_t)n) e = MV_EIO;
	if (mv_close(fd) && !e) e = MV_EIO;
	return e;
}
static void mkdirs(const char *dir)     /* the folder and the ones above it made (as mkdir -p) */
{
	char p[200];
	snprintf(p, sizeof p, "%s", dir);
	for (char *q = p + 1; *q; q++)
		if (*q == '/') { *q = 0; mv_mkdir(p, 0755); *q = '/'; }
	mv_mkdir(p, 0755);
}
static int32_t name_pick(void)          /* the file's name: the time, " (n)" while taken */
{
	int32_t t[6];
	int64_t now = test_now ? test_now : mv_clock();
	sc_civil(now + mv_tz_offset(now), t);
	mkdirs(cfg.folder);
	struct mv_stat st = { .size = sizeof st };
	for (int n = 1; n < 100; n++) {
		if (sc_name(last_name, sizeof last_name, "Screenshot"   /* О15.5: English in any locale */, t, n, cfg.format) < 0) return MV_EINVAL;
		snprintf(last_path, sizeof last_path, "%s/%s", cfg.folder, last_name);
		if (mv_stat(last_path, &st)) return 0;
	}
	return MV_EEXIST;
}
static int32_t save(struct sc_rect r)
{
	uint64_t t0 = mv_time_us();
	struct mv_stat st = { .size = sizeof st };
	int32_t e;
	if (cfg.format == SC_BMP) e = bmp_write(last_path, r);
	else {
		mv_surface_t *c = mv_surface_new((uint32_t)r.w, (uint32_t)r.h, MV_FMT_RGB565, 0);
		if (!c) e = MV_ENOMEM;
		else {
			mv_copy(c, 0, 0, gs, &(mv_rect_t){ (int16_t)r.x, (int16_t)r.y, (int16_t)r.w, (int16_t)r.h });
			e = mv_image_save(c, last_path);
			mv_surface_free(c);
		}
	}
	last_bytes = 0;
	if (!e && mv_stat(last_path, &st) == 0) last_bytes = (uint32_t)st.bytes;
	cost_put("save", mv_time_us() - t0);
	return e;
}

/* ---------------------------------------------------------------- the picture's window (D) */
static void result_text(int upd)        /* the name, what was taken and where (or «saving», or the error) */
{
	mv_surface_t *s = mv_win_surface(rw);
	if (!s) return;
	mv_fill(s, &(mv_rect_t){ 10, 334, RW - 20, 46 }, C_PAGE);
	mv_text(s, b13, 14, 352, last_name, -1, C_TXT);
	mv_text(s, r13, 14, 372, last_info, -1, last_err ? TH(0xFFB02020u, 0xFFF08078u) : C_DIM);
	if (upd) mv_win_update(rw, &(mv_rect_t){ 10, 334, RW - 20, 46 });
}
static void result_draw(void)
{
	uint64_t t0 = mv_time_us();
	mv_surface_t *s = mv_win_surface(rw);
	if (!s) return;
	mv_fill(s, &(mv_rect_t){ 10, 10, RW - 20, 320 }, C_FIELD);
	int32_t pw_, ph_;
	sc_fit(last_r.w, last_r.h, PV_W, PV_H, &pw_, &ph_);
	int32_t px = (RW - pw_) / 2, py = 20 + (PV_H - ph_) / 2;
	static uint16_t out[PV_W], x0[PV_W + 1];
	static uint16_t buf[8][SW];
	sc_shrink_cols(last_r.w, pw_, x0);
	const uint16_t *rows[8];
	for (int32_t y = 0; y < ph_; y++) {     /* each row: the mean of its box of rows (at most 8 taken) */
		int32_t a = y * last_r.h / ph_, b = (y + 1) * last_r.h / ph_;
		if (b <= a) b = a + 1;
		int n = 0;
		for (int32_t k = a; k < b && n < 8; k += (b - a + 7) / 8) {
			mv_get(gs, &(mv_rect_t){ (int16_t)last_r.x, (int16_t)(last_r.y + k), (int16_t)last_r.w, 1 }, buf[n], sizeof buf[n]);
			rows[n] = buf[n];
			n++;
		}
		sc_shrink_row(rows, n, x0, out, pw_);
		mv_put(s, px, py + y, out, (uint32_t)pw_, 1, sizeof out, MV_FMT_RGB565);
	}
	mv_frame(s, &(mv_rect_t){ (int16_t)(px - 1), (int16_t)(py - 1), (int16_t)(pw_ + 2), (int16_t)(ph_ + 2) }, C_LINE);
	result_text(0);
	mv_win_update(rw, 0);
	cost_put("preview", mv_time_us() - t0);
}
static void result_open(void)
{
	const char *title = last_name;          /* the program's name is in the bar (wm keeps 63 bytes of a title) */
	if (!rw) {
		struct mv_win_new n = { sizeof n, title, MV_WIN_CENTER, MV_WIN_CENTER, RW, RH, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
		if (!(rw = mv_win_open(&n))) return;
		if (!(ru = mv_ui_new(rw))) { mv_win_close(rw); rw = 0; return; }
		struct mv_ui_item it = { .size = sizeof it };
		it.kind = MV_UI_BUTTON;
		it.y = RH - 40;
		it.x = 14; it.w = 150; it.text = T(40, "Open in Paint"); e_paint = mv_ui_add(ru, &it);
		it.x = 172; it.w = 130; it.text = T(41, "Show in the folder"); e_show = mv_ui_add(ru, &it);
		it.flags = MV_UI_DEFAULT;
		it.x = RW - 134; it.w = 120; it.text = T(42, "New screenshot"); e_new = mv_ui_add(ru, &it);
		mv_ui_draw(ru);
	} else {
		mv_win_title(rw, title);
		mv_win_show(rw, 2);
	}
	mv_ui_enable(ru, e_paint, !last_err);
	menu_set();
	result_draw();
	mv_win_opens(rw, 1);
}
static void result_close(void)
{
	if (ru) mv_ui_free(ru);
	if (rw) mv_win_close(rw);
	rw = 0; ru = 0;
}

/* the whole action: hide, wait, take, (pick), save, show */
static void take(int what, const struct sc_rect *given)
{
	cfg_get();
	if (w) mv_win_show(w, 0);
	if (rw) mv_win_show(rw, 0);
	mode = "wait";
	dump();
	uint32_t ms = (given ? 0 : sc_delays[cfg.delay] * 1000u) + 100;   /* + the hidden windows gone from the screen */
	mv_sleep_us(ms * 1000u);
	struct sc_rect r = { 0, 0, SW, SH };
	char what_s[100];
	snprintf(what_s, sizeof what_s, "%s", T(43, "Whole screen"));
	if (!grab()) { last_err = MV_ENOMEM; r.w = 0; }
	else if (given) {
		r = *given;
		mv_rect_t o;
		char nm[64];
		if (mv_win_at(r.x + 2, r.y + 2, &o, nm, sizeof nm) == 0) snprintf(what_s, sizeof what_s, T(44, "Window «%s»"), nm);
		else snprintf(what_s, sizeof what_s, "%s", T(45, "Area"));
		if (!sc_clip(&r, SW, SH)) r = (struct sc_rect){ 0, 0, SW, SH };
	} else if (what != SC_SCREEN) {
		if (!pick(what, &r)) {          /* cancelled: back as it was */
			if (rw) { mv_win_show(rw, 2); mode = "result"; }
			else if (main_seen) { if (!main_open()) quit = 1; }
			else quit = 1;              /* started by a key, nothing taken */
			dump();
			return;
		}
		if (what == SC_WINDOW) snprintf(what_s, sizeof what_s, T(44, "Window «%s»"), hover_name);
		else snprintf(what_s, sizeof what_s, "%s", T(45, "Area"));
	}
	last_r = r;
	if (!r.w) {
		if (!main_open()) quit = 1;
		dump();
		return;
	}
	int32_t named = name_pick();        /* the picture shown at once, then saved (a PNG: seconds) */
	snprintf(last_info, sizeof last_info, T(48, "%s, %ld × %ld · saving in %s…"), what_s, (long)r.w, (long)r.h, cfg.folder);
	last_err = 0;
	result_open();
	if (rw) mv_ui_enable(ru, e_paint, 0);
	mode = "saving";
	dump();
	last_err = named ? named : save(r);
	if (last_err) snprintf(last_info, sizeof last_info, T(47, "Not saved (error %ld): %s"), (long)last_err, cfg.folder);
	else snprintf(last_info, sizeof last_info, T(46, "%s, %ld × %ld, %lu KB · saved in %s"), what_s, (long)r.w, (long)r.h,
	              (unsigned long)((last_bytes + 1023) / 1024), cfg.folder);
	if (rw) { mv_ui_enable(ru, e_paint, !last_err); result_text(1); menu_set(); }
	mode = "result";
	dump();
}

/* ---------------------------------------------------------------- the about box */
static void about(void)
{
	struct mv_win_new n = { sizeof n, T(110, "About"), MV_WIN_CENTER, MV_WIN_CENTER, 318, 144, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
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
		if (ic) { mv_put(ic, 0, 0, sicon48, 48, 48, 96, MV_FMT_ARGB4444); mv_blend(s, 16, 16, ic, 0); }
		mv_text(s, b13, 80, 34, T(0, "Screenshot"), -1, C_TXT);
		mv_text(s, r13, 80, 54, T(111, "Pictures of the screen"), -1, C_DIM);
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
static void open_arg(const char *s)     /* wm's keys: argv[1] or MV_EV_OPEN */
{
	struct sc_req q;
	if (!sc_parse_arg(s, &q)) return;
	take(q.what, q.has_rect ? &q.r : 0);
}
static int running(const char *path)    /* a process of that program */
{
	uint32_t t[64];
	char p[300];
	int32_t n = mv_task_list(t, 64);
	for (int32_t k = 0; k < n; k++)
		if (mv_proc_path((mv_tid_t)t[k], p, sizeof p) >= 0 && !strcmp(p, path)) return 1;
	return 0;
}
static void folder_show(void)           /* Files started with the file: its folder, the file selected; Files running: a
                                         * file in MV_EV_OPEN is opened, so the folder only */
{
	static const char files[] = "/disk/Programs/Files.mvx";
	snprintf(shown, sizeof shown, "%s", last_path[0] && !running(files) ? last_path : cfg.folder);
	mv_app_open(files, shown);
	dump();
}
static int field_key(const struct mv_event *e)   /* Ctrl+A, X, V, Z, C in the folder's field: 1 taken (C: while the menu's
                                         * «Copy the file's path» is off; on, wm gives it the key) */
{
	if (!(e->mods & MV_MOD_CTRL) || (e->mods & (MV_MOD_ALT | MV_MOD_GUI))) return 0;
	uint32_t op = e->key == 0x04 ? MV_UI_ALL : e->key == 0x1B ? MV_UI_CUT : e->key == 0x19 ? MV_UI_PASTE : e->key == 0x1D ? MV_UI_UNDO :
	              e->key == 0x06 ? MV_UI_COPY : 0;
	if (!op || mv_ui_edit(u, op) == MV_ENOENT) return 0;
	cfg_get();
	dump();
	return 1;
}
static void menu_act(uint32_t id, int inr)
{
	switch (id) {
	case M_TAKE: cfg_get(); take(cfg.what, 0); break;
	case M_SCREEN: take(SC_SCREEN, 0); break;
	case M_WINDOW: take(SC_WINDOW, 0); break;
	case M_AREA: take(SC_AREA, 0); break;
	case M_FOLDER: cfg_get(); mv_mkdir(cfg.folder, 0755); folder_show(); break;
	case M_CLOSE: quit = 1; break;
	case M_COPY:                            /* in the main window with the field focused: its selection */
		if ((inr || !w || mv_ui_edit(u, MV_UI_COPY) == MV_ENOENT) && last_path[0])
			mv_clip_put("text/plain;charset=utf-8", last_path, (uint32_t)strlen(last_path));
		break;
	case M_ABOUT: about(); break;
	}
}
static void main_act(const struct mv_ui_act *a)
{
	if (a->what == MV_UI_PRESS && a->id == e_take) { cfg_get(); take(cfg.what, 0); }
	else if (a->what == MV_UI_PRESS && a->id == e_dots) {
		cfg_get();
		char p[260];
		snprintf(p, sizeof p, "%s/", cfg.folder);
		struct mv_ui_file f = { sizeof f, MV_UI_FILE_SAVE, T(112, "The screenshots' folder"), p, 0 };
		file_dlg = mv_ui_file(u, &f);
	} else if (a->what == MV_UI_ANSWER && a->id == file_dlg) {
		char p[260];
		int32_t l = mv_ui_file_path(u, p, sizeof p);
		if (l > 0 && l < (int32_t)sizeof p) {
			char *s = strrchr(p, '/');      /* a name typed or not: its folder */
			if (s && s > p) { *s = 0; mv_ui_text(u, e_folder, p); }
			else if (s) mv_ui_text(u, e_folder, "/");
		}
		cfg_get();
		file_dlg = -1;
	} else if (a->what == MV_UI_CHANGE || a->what == MV_UI_EDIT) cfg_get();
	dump();
}
static void result_act(const struct mv_ui_act *a)
{
	if (a->what != MV_UI_PRESS) return;
	if (a->id == e_paint) mv_app_open("/disk/Programs/Paint.mvx", last_path);
	else if (a->id == e_show) folder_show();
	else if (a->id == e_new) { result_close(); if (!main_open()) quit = 1; }
	dump();
}
static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&r12, 0, 12, 0);
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
}
int main(int argc, char **argv)
{
	l10n_cat = mv_cat_open("screenshot");   /* named as its file (mvx2_local_name: the top bar, the menus) */
	cfg_read();
	dump_file = mv_getenv("SC_DUMP");
	const char *tn = mv_getenv("SC_NOW");
	if (tn) for (; *tn >= '0' && *tn <= '9'; tn++) test_now = test_now * 10 + (*tn - '0');
	cost_file = mv_getenv("SC_COST");
	th_take();
	fonts();
	if (argc > 1) open_arg(argv[1]);
	if (!w && !rw && !quit && !main_open()) return 1;
	dump();
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	while (!quit) {
		uint32_t to = MV_FOREVER;
		if (u) to = mv_ui_timeout(u);
		if (ru && mv_ui_timeout(ru) < to) to = mv_ui_timeout(ru);
		int got = mv_event(&e, to) == 1;
		if (th_new()) { fonts(); if (u) { mv_ui_draw(u); main_draw(); } if (ru) { mv_ui_draw(ru); result_draw(); } }
		if (!got) {
			if (u && mv_ui_event(u, 0, &a) == 1) main_act(&a);
			if (ru && mv_ui_event(ru, 0, &a) == 1) result_act(&a);
			continue;
		}
		if (e.type == MV_EV_OPEN) { open_arg(e.text); continue; }
		int inr = rw && e.win == rw;
		mv_ui_t *eu = inr ? ru : u;
		if (!eu) continue;
		switch (e.type) {
		case MV_EV_CLOSE:
			if (inr) {
				result_close();
				if (main_seen) { if (!main_open()) quit = 1; }
				else quit = 1;
			} else quit = 1;
			dump();
			break;
		case MV_EV_MENU:
			if (mv_ui_event(eu, &e, &a) == 1) { if (inr) result_act(&a); else main_act(&a); }
			else if (e.key >= M_TAKE) menu_act(e.key, inr);
			break;
		default:
			if (!inr && e.type == MV_EV_KEY_DOWN && field_key(&e)) break;
			if (mv_ui_event(eu, &e, &a) == 1) { if (inr) result_act(&a); else main_act(&a); }
		}
	}
	cfg_write();
	if (gs) mv_surface_free(gs);
	result_close();
	if (u) mv_ui_free(u);
	if (w) mv_win_close(w);
	return 0;
}
