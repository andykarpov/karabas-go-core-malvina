/* Malvina OS: /disk/Programs/Fifteen.mvx, «Пятнашки» (Б1.8, the approved sketch docs/sketches/b18-games.png F, G).
 * A box of 3 x 3, 4 x 4 or 5 x 5 tiles: a click on a tile in the hole's row or column slides it (and those between),
 * the arrows move the tile beside the hole their way; a tile in its place is blue. Above: the moves, the time,
 * «Новая»; F2 a new game. Always a solvable order (fifcore.c). The records (per size: the fewest moves, the time),
 * the size and the sound: /disk/System/Settings/games.cfg ("fifteen." lines: apps/games/gamecfg.c).
 * The texts: English, the catalog "fifteen" (as the file: Fifteen.mvx; ru: apps/fifteen/ru.cat).
 * The tests (tests/b1fifteen): FIFTEEN_SEED the games' seed, FIFTEEN_ORDER the first game's order (n*n hex digits
 * pairs: 3 x 3, 4 x 4 or 5 x 5 by the length), FIFTEEN_NOW the time (s), FIFTEEN_DUMP a file of the state,
 * FIFTEEN_TIME_CAP the game's seconds at most. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "snd.h"
#include "locale.h"
#include "l10n.h"
#include "fifcore.h"
#include "fifpics.h"
#include "gamecfg.h"

static mv_catalog_t *l10n_cat;

#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF646A74u, TD_DIM)
#define C_STAT TH(0xFF5A606Au, TD_DIM)
#define C_SEP TH(0xFFD6DAE0u, TD_SEP)
#define C_LINE TH(0xFF969EAAu, TD_LINE)
#define C_FIELD TH(0xFFC4CCDAu, 0xFF182031u)             /* the box under the tiles */
#define C_T_TOP TH(0xFFFFFFFFu, 0xFF4A5A78u)             /* a tile: its gradient, its frame, its number */
#define C_T_BOT TH(0xFFDEE4EEu, 0xFF364358u)
#define C_T_FR TH(0xFF788498u, 0xFF62728Cu)
#define C_H_TOP TH(0xFFD6E4FAu, 0xFF4468A8u)             /* a tile in its place */
#define C_H_BOT TH(0xFFB0C6ECu, 0xFF34528Au)
#define C_H_FR TH(0xFF5474AAu, 0xFF6E96DCu)
#define C_H_TXT TH(0xFF3C5A8Cu, 0xFFE0EAFCu)

#define FTOP 44                         /* the box's top */
#define GAP 4
#define STATUS 24

static struct fifteen F;
static struct ff_best best;
static int size = 4, sound = 1;
static mv_win_t *w;
static mv_ui_t *u;
static int32_t e_new;
static mv_font_t *r12, *r13, *b13, *b20, *b24;
static mv_surface_t *p_clock;
static int ts, fw, cw, ch, fx, fy;      /* a tile's side, the box's side, the content, the box's corner */
static uint64_t t_start;
static int32_t t_shown = -1, t_end = -1, time_cap = 0x7FFFFFFF;
static int new_record;
static uint32_t seed_fix;
static int64_t now_fix;
static const char *dump_file;
static uint8_t order_fix[FF_CELLS];
static int order_n;                     /* FIFTEEN_ORDER's size (0: none) */

/* ---------------------------------------------------------------- the settings, the records */
static void cfg_read(void)
{
	static char buf[GC_SIZE];
	char *p = buf, *ln;
	gc_load(buf, sizeof buf);
	while ((ln = gc_line(&p))) {
		int a;
		if (sscanf(ln, "fifteen.size = %d", &a) == 1 && a >= FF_MIN && a <= FF_MAX) size = a;
		else if (sscanf(ln, "fifteen.sound = %d", &a) == 1) sound = a != 0;
		else ff_best_line(&best, ln);
	}
}
static void cfg_write(void)
{
	char out[300];
	int n = snprintf(out, sizeof out, "fifteen.size = %d\nfifteen.sound = %d\n", size, sound);
	for (int k = FF_MIN; k <= FF_MAX; k++)
		if (best.moves[k]) n += snprintf(out + n, sizeof out - (size_t)n, "fifteen.best%d = %ld %ld %ld\n", k, (long)best.moves[k], (long)best.secs[k], (long)best.day[k]);
	gc_save("fifteen.", out);
}
static int64_t now_s(void) { int64_t t = now_fix ? now_fix : mv_clock(); return t + mv_tz_offset(t); }

/* ---------------------------------------------------------------- the time */
static int32_t played(void)
{
	int32_t s = (int32_t)((mv_time_us() - t_start) / 1000000u);
	return s < time_cap ? s : time_cap;
}
static int32_t secs_now(void)
{
	if (t_end >= 0) return t_end;
	return F.state == FF_PLAY ? played() : 0;
}

/* ---------------------------------------------------------------- the test's dump */
static void dump(void)
{
	if (!dump_file) return;
	char b[300];
	int n = snprintf(b, sizeof b, "n=%d state=%d moves=%ld time=%ld record=%d sound=%d tiles=", F.n, F.state, (long)F.moves, (long)t_shown, new_record, sound);
	for (int i = 0; i < F.n * F.n; i++) n += snprintf(b + n, sizeof b - (size_t)n, "%s%d", i ? "," : "", F.t[i]);
	b[n++] = '\n';
	int32_t f;                              /* Б2.3: the test reading it holds it (FatFs' lock): again, or the line is lost */
	for (int k = 0; (f = mv_open(dump_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644)) == MV_EBUSY && k < 40; k++) mv_sleep_us(5000);
	if (f >= 0) { mv_write(f, b, (uint32_t)n); mv_close(f); }
}

/* ---------------------------------------------------------------- drawing */
static void frame_cut(mv_surface_t *s, int x, int y, int ww, int hh, uint32_t c)   /* corners cut (the sketch) */
{
	mv_fill(s, &(mv_rect_t){ (int16_t)(x + 1), (int16_t)y, (int16_t)(ww - 2), 1 }, (mv_color_t)c);
	mv_fill(s, &(mv_rect_t){ (int16_t)(x + 1), (int16_t)(y + hh - 1), (int16_t)(ww - 2), 1 }, (mv_color_t)c);
	mv_fill(s, &(mv_rect_t){ (int16_t)x, (int16_t)(y + 1), 1, (int16_t)(hh - 2) }, (mv_color_t)c);
	mv_fill(s, &(mv_rect_t){ (int16_t)(x + ww - 1), (int16_t)(y + 1), 1, (int16_t)(hh - 2) }, (mv_color_t)c);
}
static void cell_xy(int i, int *x, int *y) { *x = fx + GAP + (i % F.n) * (ts + GAP); *y = fy + GAP + (i / F.n) * (ts + GAP); }
static void cell_draw(mv_surface_t *s, int i)
{
	int x, y;
	cell_xy(i, &x, &y);
	mv_fill(s, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)ts, (int16_t)ts }, C_FIELD);
	if (!F.t[i]) return;
	int home = ff_home(&F, i);
	mv_gradient(s, &(mv_rect_t){ (int16_t)(x + 1), (int16_t)(y + 1), (int16_t)(ts - 2), (int16_t)(ts - 2) },
	            home ? C_H_TOP : C_T_TOP, home ? C_H_BOT : C_T_BOT);
	frame_cut(s, x, y, ts, ts, home ? C_H_FR : C_T_FR);
	char t[4];
	snprintf(t, sizeof t, "%d", F.t[i]);
	mv_font_t *nf = F.n <= 4 ? b24 : b20;
	int tw = mv_text_width(nf, t, -1);
	mv_text(s, nf, x + (ts - tw) / 2, y + ts / 2 + (F.n <= 4 ? 9 : 7), t, -1, home ? C_H_TXT : C_TXT);
}
static void top_draw(int show)          /* the moves, the time */
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	char t[40], tm[16];
	mv_fill(s, &(mv_rect_t){ 8, 8, (int16_t)(cw - 16 - 76 - 12), 28 }, C_PAGE);
	snprintf(t, sizeof t, T(10, "Moves: %ld"), (long)F.moves);
	mv_text(s, r13, 16, 26, t, -1, C_TXT);
	if (p_clock) mv_blend(s, cw / 2 - 26, 14, p_clock, 0);
	t_shown = secs_now();
	gc_time(tm, sizeof tm, t_shown);
	mv_text(s, r13, cw / 2 - 6, 26, tm, -1, C_TXT);
	if (show) mv_win_update(w, &(mv_rect_t){ 8, 8, (int16_t)(cw - 16 - 76 - 12), 28 });
}
static void status_draw(int show)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	char t[200], tm[16], bm[40];
	int k = 0;
	if (F.state == FF_WON) {
		gc_time(tm, sizeof tm, t_end);
		snprintf(bm, sizeof bm, P(23, F.moves, "%ld move", "%ld moves"), (long)F.moves);
		k = snprintf(t, sizeof t, T(20, "Solved! %s, %s"), bm, tm);
		if (new_record) snprintf(t + k, sizeof t - (size_t)k, T(21, " — a new record %d × %d"), F.n, F.n);
		else snprintf(t + k, sizeof t - (size_t)k, "%s", T(22, " · F2: a new game"));
	} else {
		k = snprintf(t, sizeof t, "%d × %d", F.n, F.n);
		if (best.moves[F.n]) {
			gc_time(tm, sizeof tm, best.secs[F.n]);
			snprintf(bm, sizeof bm, P(23, best.moves[F.n], "%ld move", "%ld moves"), (long)best.moves[F.n]);
			snprintf(t + k, sizeof t - (size_t)k, T(26, " · best: %s, %s"), bm, tm);
		}
	}
	mv_fill(s, &(mv_rect_t){ 0, (int16_t)(ch - STATUS), (int16_t)cw, STATUS }, C_PAGE);
	mv_fill(s, &(mv_rect_t){ 0, (int16_t)(ch - STATUS), (int16_t)cw, 1 }, C_SEP);
	mv_text(s, r12, 8, ch - STATUS + 16, t, mv_text_fit(r12, t, -1, cw - 16), C_STAT);
	if (show) mv_win_update(w, &(mv_rect_t){ 0, (int16_t)(ch - STATUS), (int16_t)cw, STATUS });
}
static void redraw(void)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	if (u) mv_ui_draw(u);                   /* the whole page (the button on it), then the own drawing over it */
	else mv_fill(s, 0, C_PAGE);
	top_draw(0);
	mv_fill(s, &(mv_rect_t){ (int16_t)fx, (int16_t)fy, (int16_t)fw, (int16_t)fw }, C_FIELD);
	mv_frame(s, &(mv_rect_t){ (int16_t)fx, (int16_t)fy, (int16_t)fw, (int16_t)fw }, C_LINE);
	for (int i = 0; i < F.n * F.n; i++) cell_draw(s, i);
	status_draw(0);
	mv_win_update(w, 0);
}
static void cells_update(int a, int b)  /* the cells a .. b of a row or a column drawn and shown */
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	if (a > b) { int x = a; a = b; b = x; }
	int step = a / F.n == b / F.n ? 1 : F.n;
	for (int i = a; i <= b; i += step) cell_draw(s, i);
	int x0, y0, x1, y1;
	cell_xy(a, &x0, &y0);
	cell_xy(b, &x1, &y1);
	mv_win_update(w, &(mv_rect_t){ (int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0 + ts), (int16_t)(y1 - y0 + ts) });
}

/* ---------------------------------------------------------------- the game */
static void geometry(void)
{
	ts = F.n == 3 ? 88 : F.n == 4 ? 72 : 60;
	fw = F.n * ts + (F.n + 1) * GAP;
	cw = fw + 30;
	ch = FTOP + fw + 16 + STATUS;
	fx = 15;
	fy = FTOP;
}
static uint32_t game_seed(void)
{
	static uint32_t k;
	if (seed_fix) return seed_fix + 0x9E3779B9u * k++;
	return (uint32_t)mv_time_us() ^ (uint32_t)(mv_clock() << 7) ^ 0x5AA55AA5u;
}
static void ui_place(void)
{
	if (u) { mv_ui_free(u); u = 0; }
	if (!(u = mv_ui_new(w))) return;
	struct mv_ui_item it = { sizeof it, MV_UI_BUTTON, 0, (int16_t)(cw - 16 - 76), 8, 76, 0, 0, 0, 0, T(5, "New"), 0, 0, 0, 0, 0 };
	e_new = mv_ui_add(u, &it);
}
static void menu_marks(void);
static void new_game(int n)
{
	int on = F.n;
	size = n;
	if (order_n == n) { ff_set(&F, n, order_fix); order_n = 0; }
	else ff_new(&F, n, game_seed());
	t_end = t_shown = -1;
	new_record = 0;
	geometry();
	if (w && on != F.n) {
		mv_win_resize(w, cw, ch);       /* MV_EV_RESIZE redraws */
		struct mv_screen_info si = { .size = sizeof si };
		mv_rect_t o;
		mv_screen_info(&si);
		if (mv_win_rect(w, 0, &o) == 0 && si.work.w > 0) {    /* grown: kept on the screen */
			int x = o.x, y = o.y;
			if (x + o.w > si.work.x + si.work.w) x = si.work.x + si.work.w - o.w;
			if (y + o.h > si.work.y + si.work.h) y = si.work.y + si.work.h - o.h;
			if (x < si.work.x) x = si.work.x;
			if (y < si.work.y) y = si.work.y;
			if (x != o.x || y != o.y) mv_win_move(w, x, y);
		}
		ui_place();
	}
	if (w) { menu_marks(); redraw(); }
	dump();
}
static void moved(int s0, int from, int to)   /* the tiles from .. to shifted */
{
	if (s0 == FF_READY) t_start = mv_time_us();
	if (F.state == FF_WON) {
		t_end = played();
		new_record = ff_best_put(&best, F.n, F.moves, t_end, gc_day(now_s()));
		if (new_record) cfg_write();    /* at once: the board may be switched off */
		if (sound) mv_beep(MV_BEEP_INFO);
	}
	cells_update(from, to);
	top_draw(1);
	if (F.state == FF_WON || s0 == FF_READY) status_draw(1);
	dump();
}
static void slide_at(int i)
{
	int s0 = F.state, h = F.hole;
	if (ff_slide(&F, i)) moved(s0, h, i);
}
static void key_way(int way)
{
	int s0 = F.state, h = F.hole;
	if (ff_key(&F, way)) moved(s0, h, F.hole);
}
static int cell_at(int x, int y)
{
	if (x < fx + GAP || y < fy + GAP) return -1;
	int c = (x - fx - GAP) / (ts + GAP), r = (y - fy - GAP) / (ts + GAP);
	if (c >= F.n || r >= F.n) return -1;
	if ((x - fx - GAP) % (ts + GAP) >= ts || (y - fy - GAP) % (ts + GAP) >= ts) return -1;   /* the gaps */
	return r * F.n + c;
}

/* ---------------------------------------------------------------- the menu */
enum { M_NEW = 1001, M_3, M_4, M_5, M_BEST, M_SOUND, M_CLOSE, M_ABOUT, M_SEP = 1090 };
static struct mv_menu_item menu[16];
static int nmenu;
static void item(const char *t, uint32_t id, uint16_t fl, uint8_t lv, uint32_t k, uint32_t mods)
{
	menu[nmenu++] = (struct mv_menu_item){ t, id, fl, lv, 0, k, mods, 0, 0 };
}
static void menu_set(void)
{
	nmenu = 0;
	item(T(30, "Game"), 1, 0, 0, 0, 0);
	item(T(31, "New"), M_NEW, 0, 1, 0x3B, 0);                       /* F2 */
	item("", M_SEP, MV_MENU_SEP, 1, 0, 0);
	item("3 × 3", M_3, 0, 1, 0, 0);
	item("4 × 4", M_4, 0, 1, 0, 0);
	item("5 × 5", M_5, 0, 1, 0, 0);
	item("", M_SEP + 1, MV_MENU_SEP, 1, 0, 0);
	item(T(36, "Records…"), M_BEST, 0, 1, 0, 0);
	item(T(37, "Sound"), M_SOUND, 0, 1, 0, 0);
	item("", M_SEP + 2, MV_MENU_SEP, 1, 0, 0);
	item(T(38, "Close"), M_CLOSE, 0, 1, 0x1A, MV_MOD_CTRL);
	item(T(39, "Help"), 2, 0, 0, 0, 0);
	item(T(40, "About"), M_ABOUT, 0, 1, 0, 0);
	mv_win_menu(w, menu, (uint32_t)nmenu);
}
static void menu_marks(void)
{
	mv_win_menu_state(w, M_3, F.n == 3 ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_4, F.n == 4 ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_5, F.n == 5 ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_SOUND, sound ? MV_MENU_CHECKED : 0);
}

/* ---------------------------------------------------------------- the dialogs */
static int dialog_loop(mv_win_t *d, mv_ui_t *du, int32_t ok, int32_t extra, int *pressed_extra)
{
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	for (;;) {
		int got = mv_event(&e, du ? mv_ui_timeout(du) : MV_FOREVER) == 1;
		if (got && e.win != d) continue;
		if (got && e.type == MV_EV_CLOSE) return 0;
		if (du && mv_ui_event(du, got ? &e : 0, &a) == 1 && a.what == MV_UI_PRESS) {
			if (a.id == ok) return 1;
			if (a.id == extra && pressed_extra) { *pressed_extra = 1; return 0; }
		}
	}
}
static void day_text(char *t, int sz, int32_t day)
{
	static const struct mv_tstr mon[12] = {
		TS(60, "January"), TS(61, "February"), TS(62, "March"), TS(63, "April"), TS(64, "May"), TS(65, "June"),
		TS(66, "July"), TS(67, "August"), TS(68, "September"), TS(69, "October"), TS(70, "November"), TS(71, "December") };
	int m = (int)(day / 100 % 100), dd = (int)(day % 100);
	if (m < 1 || m > 12) { t[0] = 0; return; }
	snprintf(t, (size_t)sz, T(72, "%d %s"), dd, TT(mon[m - 1]));
}
static void records(void)
{
	struct mv_win_new n = { sizeof n, T(50, "Records"), MV_WIN_CENTER, MV_WIN_CENTER, 360, 142, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&n);
	if (!d) return;
	for (;;) {
		mv_ui_t *du = mv_ui_new(d);
		int32_t ok = -1, reset = -1;
		int again = 0;
		mv_surface_t *s = mv_win_surface(d);
		if (s) mv_fill(s, 0, C_PAGE);
		if (du) {
			struct mv_ui_item b1 = { sizeof b1, MV_UI_BUTTON, 0, 16, 142 - 40, 100, 0, 0, 0, 0, T(51, "Reset"), 0, 0, 0, 0, 0 };
			reset = mv_ui_add(du, &b1);
			struct mv_ui_item b2 = { sizeof b2, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_CANCEL, 360 - 108, 142 - 40, 92, 0, 0, 0, 0, T(52, "Close"), 0, 0, 0, 0, 0 };
			ok = mv_ui_add(du, &b2);
			mv_ui_draw(du);
		}
		for (int k = FF_MIN; s && k <= FF_MAX; k++) {
			char t[40], tm[16], dt[40];
			int y = 30 + 22 * (k - FF_MIN);
			snprintf(t, sizeof t, "%d × %d", k, k);
			mv_text(s, r13, 18, y, t, -1, C_TXT);
			if (best.moves[k]) {
				snprintf(t, sizeof t, P(23, best.moves[k], "%ld move", "%ld moves"), (long)best.moves[k]);
				gc_time(tm, sizeof tm, best.secs[k]);
				mv_text(s, b13, 80, y, t, -1, C_TXT);
				mv_text(s, b13, 180, y, tm, -1, C_TXT);
				day_text(dt, sizeof dt, best.day[k]);
				mv_text(s, r12, 236, y, dt, -1, C_DIM);
			} else mv_text(s, b13, 80, y, "—", -1, C_TXT);
		}
		if (s) mv_win_update(d, 0);
		if (du) { dialog_loop(d, du, ok, reset, &again); mv_ui_free(du); }
		if (!again) break;
		ff_best_clear(&best);
		cfg_write();
	}
	mv_win_close(d);
	status_draw(1);
}
static void about(void)
{
	struct mv_win_new n = { sizeof n, T(41, "About"), MV_WIN_CENTER, MV_WIN_CENTER, 318, 144, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&n);
	if (!d) return;
	mv_ui_t *du = mv_ui_new(d);
	mv_surface_t *ic = mv_surface_new(48, 48, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	int32_t ok = -1;
	mv_surface_t *s = mv_win_surface(d);
	if (s) mv_fill(s, 0, C_PAGE);
	if (du) {
		struct mv_ui_item it = { sizeof it, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_CANCEL, 318 - 96, 144 - 40, 80, 0, 0, 0, 0, "OK", 0, 0, 0, 0, 0 };
		ok = mv_ui_add(du, &it);
		mv_ui_draw(du);
	}
	if (s) {
		if (ic) { mv_put(ic, 0, 0, icon48, 48, 48, 96, MV_FMT_ARGB4444); mv_blend(s, 16, 16, ic, 0); }
		mv_text(s, b13, 80, 34, T(0, "Fifteen"), -1, C_TXT);
		mv_text(s, r13, 80, 54, T(42, "Put the tiles in order"), -1, C_DIM);
		mv_text(s, r13, 80, 72, "Malvina, 2026", -1, C_DIM);
		mv_win_update(d, 0);
	}
	if (du) { dialog_loop(d, du, ok, -1, 0); mv_ui_free(du); }
	if (ic) mv_surface_free(ic);
	mv_win_close(d);
}

static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&r12, 0, 12, 0);
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
	th_font(&b20, 0, 20, MV_FONT_BOLD);
	th_font(&b24, 0, 24, MV_FONT_BOLD);
}
int main(int argc, char **argv)
{
	(void)argc; (void)argv;
	l10n_cat = mv_cat_open("fifteen");      /* named as its file (mvx2_local_name: the top bar, the menus) */
	const char *v;
	if ((v = mv_getenv("FIFTEEN_SEED"))) seed_fix = (uint32_t)strtoul(v, 0, 10);
	if ((v = mv_getenv("FIFTEEN_NOW"))) now_fix = strtoll(v, 0, 10);
	if ((v = mv_getenv("FIFTEEN_TIME_CAP"))) time_cap = (int32_t)strtol(v, 0, 10);
	dump_file = mv_getenv("FIFTEEN_DUMP");
	if ((v = mv_getenv("FIFTEEN_ORDER"))) {
		int l = (int)strlen(v), n = l == 18 ? 3 : l == 32 ? 4 : l == 50 ? 5 : 0;
		for (int i = 0; i < n * n; i++) { char hx[3] = { v[2 * i], v[2 * i + 1], 0 }; order_fix[i] = (uint8_t)strtol(hx, 0, 16); }
		if (n) { struct fifteen t; if (ff_set(&t, n, order_fix)) { order_n = n; size = n; } }
	}
	ff_best_clear(&best);
	cfg_read();
	if (order_n) size = order_n;
	th_take();
	fonts();
	p_clock = mv_surface_new(16, 16, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	if (p_clock) th_put(p_clock, 0, 0, pic_clock, 16);
	new_game(size);
	struct mv_win_new n = { sizeof n, T(0, "Fifteen"), MV_WIN_CENTER, MV_WIN_CENTER, cw, ch, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	if (!(w = mv_win_open(&n))) return 1;
	menu_set();
	menu_marks();
	ui_place();
	redraw();
	dump();
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	int quit = 0;
	while (!quit) {
		uint32_t to = u ? (uint32_t)mv_ui_timeout(u) : MV_FOREVER;
		if (F.state == FF_PLAY) {                               /* the next second of the clock */
			uint64_t el = mv_time_us() - t_start;
			uint32_t us = (uint32_t)(1000000u - el % 1000000u) + 2000;
			if (to > us) to = us;
		}
		int got = mv_event(&e, to) == 1;
		if (th_new()) { fonts(); if (p_clock) th_put(p_clock, 0, 0, pic_clock, 16); if (u) mv_ui_draw(u); redraw(); }
		if (F.state == FF_PLAY && secs_now() != t_shown) { top_draw(1); dump(); }
		if (u && mv_ui_event(u, got ? &e : 0, &a) == 1) {
			if (a.id == e_new && a.what == MV_UI_PRESS) new_game(F.n);
			continue;
		}
		if (!got || e.win != w) continue;
		switch (e.type) {
		case MV_EV_CLOSE: quit = 1; break;
		case MV_EV_RESIZE: redraw(); break;
		case MV_EV_MENU:
			switch (e.key) {
			case M_NEW: new_game(F.n); break;
			case M_3: case M_4: case M_5: new_game(3 + (int)(e.key - M_3)); break;
			case M_BEST: records(); break;
			case M_SOUND: sound = !sound; menu_marks(); dump(); break;
			case M_CLOSE: quit = 1; break;
			case M_ABOUT: about(); break;
			}
			break;
		case MV_EV_KEY_DOWN:
			if (e.mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI)) break;
			if (e.key == 0x50) key_way(FF_LEFT);
			else if (e.key == 0x4F) key_way(FF_RIGHT);
			else if (e.key == 0x52) key_way(FF_UP);
			else if (e.key == 0x51) key_way(FF_DOWN);
			break;
		case MV_EV_BUTTON_DOWN:
			if (e.button == 1) { int i = cell_at(e.x, e.y); if (i >= 0) slide_at(i); }
			break;
		}
	}
	cfg_write();
	if (u) mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
