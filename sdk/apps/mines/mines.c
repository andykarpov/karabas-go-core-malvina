/* Malvina OS: /disk/Programs/Mines.mvx, «Сапёр» (Б1.8, the approved sketch docs/sketches/b18-games.png A-C).
 * The field: the left button opens a cell (pressed while held), the right one flags it, the middle one or the left on
 * an open number with as many flags around opens the rest; the keyboard: the arrows move a frame, Space opens (or the
 * number's rest), F flags; F2 a new game. Above: the mines left, «Новая», the time. Levels: Новичок 9 x 9 / 10,
 * Любитель 16 x 16 / 40, Профи 30 x 16 / 99, «Свой размер…» 9..30 x 9..20 (cells of 20 px over 16 rows: the window on
 * the screen). A lost game shows every mine, the one opened red, the wrong flags crossed; a won one flags them. The
 * records (the best time per level and its day), the level, the own size and the sound: /disk/System/Settings/games.cfg
 * ("mines." lines; the other games' lines kept). The cells are drawn once into a surface of pictures and copied.
 * The texts: English, the catalog "mines" (as the file: Mines.mvx; ru: apps/mines/ru.cat).
 * The tests (tests/b1mines): MINES_SEED the fields' seed, MINES_NOW the time (s), MINES_DUMP a file of the state,
 * MINES_TIME_CAP the game's seconds at most (the frames as the references whatever the emulator's speed). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "snd.h"
#include "locale.h"
#include "l10n.h"
#include "minecore.h"
#include "minepics.h"

static mv_catalog_t *l10n_cat;

#define CFG "/disk/System/Settings/games.cfg"
#define C_PAGE 0xFFF7F7F7u
#define C_WHITE 0xFFFFFFFFu
#define C_LINE 0xFF969EAAu
#define C_TXT 0xFF1E2228u
#define C_DIM 0xFF646A74u
#define C_STAT 0xFF5A606Au
#define C_SEP 0xFFD6DAE0u
#define C_ACC 0xFF3C5A8Cu
#define C_CL_T 0xFFD6DEECu              /* a closed cell: its gradient, the hovered one's, the edges */
#define C_CL_B 0xFFB6C2D6u
#define C_HV_T 0xFFE8EEF8u
#define C_HV_B 0xFFC8D4E8u
#define C_EDGE_L 0xFFF6F8FCu
#define C_EDGE_D 0xFF96A0B2u
#define C_OPEN 0xFFF0F2F5u
#define C_GRID 0xFFD2D6DEu
#define C_HIT 0xFFE85046u
static const uint32_t NUMC[9] = { 0, 0xFF2850C8u, 0xFF1E8232u, 0xFFC82828u, 0xFF1E2882u, 0xFF82321Eu, 0xFF148282u, 0xFF1E1E1Eu, 0xFF787878u };

#define TOP 52                          /* the counters' strip */
#define STATUS 24
enum { P_CLOSED, P_HOVER, P_FLAG, P_WRONG, P_MINE, P_HIT, P_OPEN0, P_N = P_OPEN0 + 9 };

static struct mines M;
static struct mc_best best;
static int level = MC_EASY, own_c = 24, own_r = 20, own_n = 90, sound = 1;
static mv_win_t *w;
static mv_ui_t *u;
static int32_t e_new;
static mv_font_t *r12, *r13, *b13, *b14, *b16;
static mv_surface_t *pics;              /* P_N cells of the size, side by side */
static int cell, pics_cell;             /* 24 or 20 */
static int32_t cw, ch, fx, fy;          /* the content, the field's corner */
static int hover = -1, pressed = -1, kfocus = -1;     /* cells; kfocus: the keyboard's frame (-1: not shown) */
static int chord_held;                  /* the press is a chord's (its neighbours shown pressed) */
static uint64_t t_start;                /* the game's first opening (us) */
static int32_t t_shown = -1, t_end = -1;      /* seconds shown; the end's time */
static int new_record;
static uint32_t seed_fix;               /* MINES_SEED: each game's seed from it */
static int64_t now_fix;                 /* MINES_NOW */
static const char *dump_file;
static int32_t time_cap = 0x7FFFFFFF;

/* ---------------------------------------------------------------- the settings, the records */
static char cfgbuf[4096];
static void cfg_read(void)
{
	int32_t fd = mv_open(CFG, MV_O_RDONLY, 0), n = fd < 0 ? fd : mv_read(fd, cfgbuf, sizeof cfgbuf - 1);
	if (fd >= 0) mv_close(fd);
	if (n <= 0) return;
	cfgbuf[n] = 0;
	for (char *ln = cfgbuf, *nl; *ln; ln = nl + 1) {
		if (!(nl = strchr(ln, '\n'))) nl = ln + strlen(ln) - 1;
		else *nl = 0;
		int a, b, c;
		if (sscanf(ln, "mines.level = %d", &a) == 1 && a >= MC_EASY && a <= MC_CUSTOM) level = a;
		else if (sscanf(ln, "mines.own = %d %d %d", &a, &b, &c) == 3) { own_c = a; own_r = b; own_n = c; }
		else if (sscanf(ln, "mines.sound = %d", &a) == 1) sound = a != 0;
		else mc_best_line(&best, ln);
	}
	struct mines t;
	mc_new(&t, own_c, own_r, own_n, 1);    /* the own size within the limits */
	own_c = t.cols; own_r = t.rows; own_n = t.n;
}
static void cfg_write(void)             /* the other games' lines kept */
{
	static char out[4096];
	int n = 0;
	int32_t fd = mv_open(CFG, MV_O_RDONLY, 0), got = fd < 0 ? fd : mv_read(fd, cfgbuf, sizeof cfgbuf - 1);
	if (fd >= 0) mv_close(fd);
	if (got < 0) got = 0;
	cfgbuf[got] = 0;
	if (!got) n = snprintf(out, sizeof out, "# the games' settings and records (Mines, Solitaire, Fifteen write their lines)\n");
	for (char *ln = cfgbuf, *nl; *ln; ln = nl + 1) {
		if (!(nl = strchr(ln, '\n'))) nl = ln + strlen(ln);
		int len = (int)(nl - ln);
		if (strncmp(ln, "mines.", 6) && n + len + 1 < (int)sizeof out) { memcpy(out + n, ln, (size_t)len); n += len; out[n++] = '\n'; }
		if (!*nl) break;
	}
	n += snprintf(out + n, sizeof out - (size_t)n, "mines.level = %d\nmines.own = %d %d %d\nmines.sound = %d\n", level, own_c, own_r, own_n, sound);
	for (int k = 0; k < MC_LEVELS && n < (int)sizeof out; k++)
		if (best.secs[k]) n += snprintf(out + n, sizeof out - (size_t)n, k == MC_CUSTOM ? "mines.best%d = %ld %ld %d %d %d\n" : "mines.best%d = %ld %ld\n",
		                                k, (long)best.secs[k], (long)best.day[k], best.cols, best.rows, best.n);
	if (n > (int)sizeof out - 1) n = (int)sizeof out - 1;
	mv_mkdir("/disk/System/Settings", 0755);
	fd = mv_open(CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, out, (uint32_t)n); mv_close(fd); }
}
static int64_t now_s(void) { int64_t t = now_fix ? now_fix : mv_clock(); return t + mv_tz_offset(t); }

static int pic_of(int i);
/* ---------------------------------------------------------------- the test's dump */
static void dump(void)
{
	if (!dump_file) return;
	static char b[MC_CELLS + MC_ROWS_MAX + 200];
	int n = snprintf(b, sizeof b, "level=%d size=%d,%d,%d state=%d opened=%d left=%d time=%ld record=%d sound=%d cell=%d\n",
	                 level, M.cols, M.rows, M.n, M.state, M.opened, mc_left(&M), (long)t_shown, new_record, sound, cell);
	for (int r = 0; r < M.rows; r++) {        /* as drawn: . closed, F flag, * a mine, X a wrong flag, 0-8 open */
		for (int c = 0; c < M.cols; c++) {
			int p = pic_of(r * M.cols + c);
			b[n++] = p >= P_OPEN0 ? (char)('0' + p - P_OPEN0) : p == P_FLAG ? 'F' : p == P_WRONG ? 'X' : p == P_MINE || p == P_HIT ? '*' : '.';
		}
		b[n++] = '\n';
	}
	int32_t f = mv_open(dump_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (f >= 0) { mv_write(f, b, (uint32_t)n); mv_close(f); }
}

/* ---------------------------------------------------------------- the pictures of a cell */
static mv_surface_t *pic16(const uint16_t *px)
{
	mv_surface_t *s = mv_surface_new(16, 16, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	if (s) mv_put(s, 0, 0, px, 16, 16, 32, MV_FMT_ARGB4444);
	return s;
}
static mv_surface_t *p_mine, *p_flag, *p_cross, *p_clock;

static void raised(mv_surface_t *s, int x, int top, int bot)
{
	int k = cell;
	mv_gradient(s, &(mv_rect_t){ (int16_t)(x + 1), 1, (int16_t)(k - 2), (int16_t)(k - 2) }, (mv_color_t)top, (mv_color_t)bot);
	mv_fill(s, &(mv_rect_t){ (int16_t)x, 0, (int16_t)k, 1 }, C_EDGE_L);
	mv_fill(s, &(mv_rect_t){ (int16_t)x, 0, 1, (int16_t)k }, C_EDGE_L);
	mv_fill(s, &(mv_rect_t){ (int16_t)x, (int16_t)(k - 1), (int16_t)k, 1 }, C_EDGE_D);
	mv_fill(s, &(mv_rect_t){ (int16_t)(x + k - 1), 0, 1, (int16_t)k }, C_EDGE_D);
}
static void flat(mv_surface_t *s, int x, uint32_t c)
{
	mv_fill(s, &(mv_rect_t){ (int16_t)x, 0, (int16_t)cell, (int16_t)cell }, C_GRID);
	mv_fill(s, &(mv_rect_t){ (int16_t)(x + 1), 1, (int16_t)(cell - 1), (int16_t)(cell - 1) }, (mv_color_t)c);
}
static void pics_make(void)
{
	if (pics && pics_cell == cell) return;
	if (pics) mv_surface_free(pics);
	pics = mv_surface_new((uint32_t)(cell * P_N), (uint32_t)cell, MV_FMT_RGB565, 0);
	pics_cell = cell;
	if (!pics) return;
	int o = (cell - 16) / 2;
	mv_font_t *nf = cell >= 24 ? b16 : b14;
	raised(pics, P_CLOSED * cell, C_CL_T, C_CL_B);
	raised(pics, P_HOVER * cell, C_HV_T, C_HV_B);
	raised(pics, P_FLAG * cell, C_CL_T, C_CL_B);
	if (p_flag) mv_blend(pics, P_FLAG * cell + o, o, p_flag, 0);
	raised(pics, P_WRONG * cell, C_CL_T, C_CL_B);
	if (p_flag) mv_blend(pics, P_WRONG * cell + o, o, p_flag, 0);
	if (p_cross) mv_blend(pics, P_WRONG * cell + o, o, p_cross, 0);
	flat(pics, P_MINE * cell, C_OPEN);
	if (p_mine) mv_blend(pics, P_MINE * cell + o, o, p_mine, 0);
	flat(pics, P_HIT * cell, C_HIT);
	if (p_mine) mv_blend(pics, P_HIT * cell + o, o, p_mine, 0);
	for (int k = 0; k <= 8; k++) {
		flat(pics, (P_OPEN0 + k) * cell, C_OPEN);
		if (!k) continue;
		char t[2] = { (char)('0' + k), 0 };
		int tw = mv_text_width(nf, t, 1);
		mv_text(pics, nf, (P_OPEN0 + k) * cell + (cell - tw) / 2 + 1, cell >= 24 ? 18 : 15, t, 1, (mv_color_t)NUMC[k]);
	}
}

/* ---------------------------------------------------------------- drawing */
static int over(void) { return M.state == MC_LOST || M.state == MC_WON; }
static int is_chord_cell(int i)         /* held: the cells around the pressed number show pressed */
{
	if (!chord_held || pressed < 0) return 0;
	int pc = pressed % M.cols, pr = pressed / M.cols, c = i % M.cols, r = i / M.cols;
	return i != pressed && c >= pc - 1 && c <= pc + 1 && r >= pr - 1 && r <= pr + 1;
}
static int pic_of(int i)
{
	int v = M.cell[i];
	if (v & MC_OPEN) return (v & MC_MINE) ? (i == M.hit ? P_HIT : P_MINE) : P_OPEN0 + (v & MC_NUM);
	if (M.state == MC_LOST) {
		if ((v & MC_FLAG) && !(v & MC_MINE)) return P_WRONG;
		if ((v & MC_MINE) && !(v & MC_FLAG)) return P_MINE;
	}
	if (v & MC_FLAG) return P_FLAG;
	if (!over() && (i == pressed && !chord_held)) return P_OPEN0;
	if (!over() && is_chord_cell(i)) return P_OPEN0;
	if (!over() && i == hover) return P_HOVER;
	return P_CLOSED;
}
static void cell_draw(mv_surface_t *s, int i)
{
	int c = i % M.cols, r = i / M.cols, x = fx + c * cell, y = fy + r * cell;
	if (pics) mv_copy(s, x, y, pics, &(mv_rect_t){ (int16_t)(pic_of(i) * cell), 0, (int16_t)cell, (int16_t)cell });
	if (i == kfocus) {
		mv_frame(s, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)cell, (int16_t)cell }, C_ACC);
		mv_frame(s, &(mv_rect_t){ (int16_t)(x + 1), (int16_t)(y + 1), (int16_t)(cell - 2), (int16_t)(cell - 2) }, C_ACC);
	}
}
static void cells_update(int i, int k)   /* cells i (and its 3 x 3 if k) redrawn and shown */
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s || i < 0 || i >= M.cols * M.rows) return;
	int c = i % M.cols, r = i / M.cols;
	int c0 = k && c > 0 ? c - 1 : c, c1 = k && c < M.cols - 1 ? c + 1 : c, r0 = k && r > 0 ? r - 1 : r, r1 = k && r < M.rows - 1 ? r + 1 : r;
	for (int rr = r0; rr <= r1; rr++)
		for (int cc = c0; cc <= c1; cc++) cell_draw(s, rr * M.cols + cc);
	mv_win_update(w, &(mv_rect_t){ (int16_t)(fx + c0 * cell), (int16_t)(fy + r0 * cell), (int16_t)((c1 - c0 + 1) * cell), (int16_t)((r1 - r0 + 1) * cell) });
}
static void counter(mv_surface_t *s, int x, mv_surface_t *ic, const char *t)
{
	mv_fill(s, &(mv_rect_t){ (int16_t)x, 12, 72, 28 }, C_WHITE);
	mv_frame(s, &(mv_rect_t){ (int16_t)x, 12, 72, 28 }, C_LINE);
	if (ic) mv_blend(s, x + 6, 18, ic, 0);
	mv_text(s, b16, x + 28, 33, t, -1, C_TXT);
}
static int32_t played(void)              /* the game's seconds */
{
	int32_t s = (int32_t)((mv_time_us() - t_start) / 1000000u);
	return s < time_cap ? s : time_cap;
}
static int32_t secs_now(void)
{
	if (t_end >= 0) return t_end;
	if (M.state != MC_PLAY) return 0;
	return played();
}
static void counters_draw(int show)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	char t[16];
	snprintf(t, sizeof t, "%d", mc_left(&M));
	counter(s, 12, p_mine, t);
	t_shown = secs_now();
	mc_time(t, sizeof t, t_shown);
	counter(s, cw - 12 - 72, p_clock, t);
	if (show) {
		mv_win_update(w, &(mv_rect_t){ 12, 12, 72, 28 });
		mv_win_update(w, &(mv_rect_t){ (int16_t)(cw - 84), 12, 72, 28 });
	}
}
static const char *level_name(int lv)
{
	return lv == MC_MEDIUM ? T(11, "Intermediate") : lv == MC_HARD ? T(12, "Expert") : lv == MC_CUSTOM ? T(13, "Custom") : T(10, "Beginner");
}
static void status_draw(int show)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	char t[200], tm[16];
	if (M.state == MC_LOST) {
		mc_time(tm, sizeof tm, t_end);
		snprintf(t, sizeof t, T(20, "Blown up in %s · F2: a new game"), tm);
	} else if (M.state == MC_WON) {
		mc_time(tm, sizeof tm, t_end);
		snprintf(t, sizeof t, new_record ? T(22, "Cleared in %s: a new record!") : T(21, "Cleared in %s · F2: a new game"), tm);
	} else {
		int k = snprintf(t, sizeof t, T(23, "«%s» %d × %d, %d mines"), level_name(level), M.cols, M.rows, M.n);
		if (best.secs[level] && (level != MC_CUSTOM || (best.cols == M.cols && best.rows == M.rows && best.n == M.n))) {
			mc_time(tm, sizeof tm, best.secs[level]);
			snprintf(t + k, sizeof t - (size_t)k, T(24, " · best time %s"), tm);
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
	pics_make();
	if (u) mv_ui_draw(u);                   /* the whole page (the button on it), then the own drawing over it */
	else mv_fill(s, 0, C_PAGE);
	counters_draw(0);
	mv_fill(s, &(mv_rect_t){ (int16_t)(fx - 1), (int16_t)(fy - 1), (int16_t)(M.cols * cell + 2), (int16_t)(M.rows * cell + 2) }, C_LINE);
	for (int i = 0; i < M.cols * M.rows; i++) cell_draw(s, i);
	status_draw(0);
	mv_win_update(w, 0);
}

/* ---------------------------------------------------------------- the game */
static void geometry(void)
{
	cell = M.rows > 16 ? 20 : 24;
	cw = M.cols * cell + 28;
	if (cw < 300) cw = 300;
	ch = TOP + M.rows * cell + 14 + STATUS;
	fx = (cw - M.cols * cell) / 2;
	fy = TOP;
}
static uint32_t game_seed(void)
{
	static uint32_t k;
	if (seed_fix) return seed_fix + 0x9E3779B9u * k++;
	return (uint32_t)mv_time_us() ^ (uint32_t)(mv_clock() << 7) ^ 0xA5A5A5A5u;
}
static void ui_place(void)
{
	if (u) { mv_ui_free(u); u = 0; }
	if (!(u = mv_ui_new(w))) return;
	struct mv_ui_item it = { sizeof it, MV_UI_BUTTON, 0, (int16_t)(cw / 2 - 40), 13, 80, 0, 0, 0, 0, T(5, "New"), 0, 0, 0, 0, 0 };
	e_new = mv_ui_add(u, &it);
}
static void menu_marks(void);
static void new_game(int lv)
{
	int c, r, n, oc = M.cols, orows = M.rows;
	level = lv;
	if (lv == MC_CUSTOM) { c = own_c; r = own_r; n = own_n; }
	else mc_level(lv, &c, &r, &n);
	mc_new(&M, c, r, n, game_seed());
	hover = pressed = kfocus = -1;
	chord_held = 0;
	t_end = -1;
	t_shown = -1;
	new_record = 0;
	geometry();
	if (w && (oc != M.cols || orows != M.rows)) {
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
static void ended(void)
{
	t_end = played();
	if (M.state == MC_WON) {
		new_record = mc_best_put(&best, level, t_end > 0 ? t_end : 1, mc_day(now_s()), &M);
		if (sound) mv_beep(MV_BEEP_INFO);
	} else if (sound) mv_beep(MV_BEEP_ERROR);
	redraw();
}
static void after(int state0, int i, int area)   /* a move made: the cells, the counters, the end */
{
	if (state0 == MC_READY && M.state != MC_READY) t_start = mv_time_us();
	if (over()) ended();
	else if (area) redraw();
	else { cells_update(i, 1); counters_draw(1); }
	dump();
}
static void open_at(int i)
{
	int s0 = M.state, c = i % M.cols, r = i / M.cols, v = M.cell[i];
	int got = (v & MC_OPEN) ? mc_chord(&M, c, r) : mc_open(&M, c, r);
	after(s0, i, got > 1 || s0 == MC_READY);
}
static void flag_at(int i)
{
	if (mc_flag(&M, i % M.cols, i / M.cols)) after(M.state, i, 0);
}
static int cell_at(int x, int y)
{
	if (x < fx || y < fy || x >= fx + M.cols * cell || y >= fy + M.rows * cell) return -1;
	return (y - fy) / cell * M.cols + (x - fx) / cell;
}
static void set_hover(int i)
{
	if (i == hover) return;
	int o = hover;
	hover = i;
	if (o >= 0) cells_update(o, 0);
	if (i >= 0) cells_update(i, 0);
}

/* ---------------------------------------------------------------- the menu */
enum { M_NEW = 1001, M_EASY, M_MEDIUM, M_HARD, M_OWN, M_BEST, M_SOUND, M_CLOSE, M_ABOUT, M_SEP = 1090 };
static struct mv_menu_item menu[16];
static int nmenu;
static void item(const char *t, uint32_t id, uint16_t fl, uint8_t lv, uint32_t key, uint32_t mods)
{
	menu[nmenu++] = (struct mv_menu_item){ t, id, fl, lv, 0, key, mods, 0, 0 };
}
static void menu_set(void)
{
	nmenu = 0;
	item(T(30, "Game"), 1, 0, 0, 0, 0);
	item(T(31, "New"), M_NEW, 0, 1, 0x3B, 0);                       /* F2 */
	item("", M_SEP, MV_MENU_SEP, 1, 0, 0);
	item(T(32, "Beginner: 9 × 9, 10 mines"), M_EASY, 0, 1, 0, 0);
	item(T(33, "Intermediate: 16 × 16, 40 mines"), M_MEDIUM, 0, 1, 0, 0);
	item(T(34, "Expert: 30 × 16, 99 mines"), M_HARD, 0, 1, 0, 0);
	item(T(35, "Custom size…"), M_OWN, 0, 1, 0, 0);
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
	mv_win_menu_state(w, M_EASY, level == MC_EASY ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_MEDIUM, level == MC_MEDIUM ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_HARD, level == MC_HARD ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_OWN, level == MC_CUSTOM ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_SOUND, sound ? MV_MENU_CHECKED : 0);
}

/* ---------------------------------------------------------------- the dialogs */
static int dialog_loop(mv_win_t *d, mv_ui_t *du, int32_t ok, int32_t cancel, int32_t extra, int *pressed_extra)
{                                        /* modal: 1 ok (or Enter), 0 cancel / close / Esc; extra: a third button */
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	for (;;) {
		int got = mv_event(&e, du ? mv_ui_timeout(du) : MV_FOREVER) == 1;
		if (got && e.win != d) continue;
		if (got && e.type == MV_EV_CLOSE) return 0;
		if (du && mv_ui_event(du, got ? &e : 0, &a) == 1 && a.what == MV_UI_PRESS) {
			if (a.id == ok) return 1;
			if (a.id == cancel) return 0;
			if (a.id == extra && pressed_extra) { *pressed_extra = 1; return 0; }
		}
	}
}
static void own_size(void)               /* «Свой размер»: 9..30 x 9..20, mines 10..(w-1)(h-1) */
{
	struct mv_win_new n = { sizeof n, T(50, "Custom size"), MV_WIN_CENTER, MV_WIN_CENTER, 298, 174, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&n);
	if (!d) return;
	mv_ui_t *du = mv_ui_new(d);
	int32_t f[3] = { -1, -1, -1 }, ok = -1, cancel = -1;
	static const int lo[3] = { MC_COLS_MIN, MC_ROWS_MIN, MC_MINES_MIN }, hi[3] = { MC_COLS_MAX, MC_ROWS_MAX, 999 };
	const char *lab[3] = { T(51, "Width:"), T(52, "Height:"), T(53, "Mines:") };
	int val[3] = { own_c, own_r, own_n };
	if (du) {
		for (int k = 0; k < 3; k++) {
			struct mv_ui_item it = { sizeof it, MV_UI_LABEL, 0, 18, (int16_t)(22 + 34 * k), 80, 16, 0, 0, 0, lab[k], 0, 0, 0, 0, 0 };
			mv_ui_add(du, &it);
			struct mv_ui_item nb = { sizeof nb, MV_UI_NUMBER, 0, 100, (int16_t)(18 + 34 * k), 70, 0, 0, 0, 0, 0, 0, val[k], hi[k], 0, lo[k] };
			f[k] = mv_ui_add(du, &nb);
		}
		struct mv_ui_item b1 = { sizeof b1, MV_UI_BUTTON, MV_UI_CANCEL, 298 - 210, 174 - 40, 96, 0, 0, 0, 0, T(54, "Cancel"), 0, 0, 0, 0, 0 };
		cancel = mv_ui_add(du, &b1);
		struct mv_ui_item b2 = { sizeof b2, MV_UI_BUTTON, MV_UI_DEFAULT, 298 - 108, 174 - 40, 96, 0, 0, 0, 0, T(55, "Play"), 0, 0, 0, 0, 0 };
		ok = mv_ui_add(du, &b2);
		mv_ui_draw(du);
		mv_surface_t *s = mv_win_surface(d);
		for (int k = 0; s && k < 3; k++) {     /* the limits, grey (the sketch) */
			char h[24];
			snprintf(h, sizeof h, "%d … %d", lo[k], k < 2 ? hi[k] : mc_mines_max(own_c, own_r));
			mv_text(s, r12, 182, 35 + 34 * k, h, -1, C_DIM);
		}
		mv_win_update(d, 0);
	}
	int go = du ? dialog_loop(d, du, ok, cancel, -1, 0) : 0;
	if (go) {
		struct mines t;
		mc_new(&t, mv_ui_get(du, f[0]), mv_ui_get(du, f[1]), mv_ui_get(du, f[2]), 1);
		own_c = t.cols; own_r = t.rows; own_n = t.n;
	}
	if (du) mv_ui_free(du);
	mv_win_close(d);
	if (go) new_game(MC_CUSTOM);
}
static void day_text(char *t, int size, int32_t day)
{
	static const struct mv_tstr mon[12] = {
		TS(60, "January"), TS(61, "February"), TS(62, "March"), TS(63, "April"), TS(64, "May"), TS(65, "June"),
		TS(66, "July"), TS(67, "August"), TS(68, "September"), TS(69, "October"), TS(70, "November"), TS(71, "December") };
	int m = (int)(day / 100 % 100), dd = (int)(day % 100);
	if (m < 1 || m > 12) { t[0] = 0; return; }
	snprintf(t, (size_t)size, T(72, "%d %s"), dd, TT(mon[m - 1]));
}
static void records(void)
{
	struct mv_win_new n = { sizeof n, T(56, "Records"), MV_WIN_CENTER, MV_WIN_CENTER, 328, 164, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&n);
	if (!d) return;
	for (;;) {
		mv_ui_t *du = mv_ui_new(d);
		int32_t ok = -1, reset = -1;
		int again = 0;
		mv_surface_t *s = mv_win_surface(d);
		if (s) mv_fill(s, 0, C_PAGE);
		if (du) {
			struct mv_ui_item b1 = { sizeof b1, MV_UI_BUTTON, 0, 16, 164 - 40, 100, 0, 0, 0, 0, T(57, "Reset"), 0, 0, 0, 0, 0 };
			reset = mv_ui_add(du, &b1);
			struct mv_ui_item b2 = { sizeof b2, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_CANCEL, 328 - 108, 164 - 40, 92, 0, 0, 0, 0, T(58, "Close"), 0, 0, 0, 0, 0 };
			ok = mv_ui_add(du, &b2);
			mv_ui_draw(du);
		}
		if (s) {
			for (int k = 0; k < MC_LEVELS; k++) {
				char t[64], tm[16], dt[40];
				if (k == MC_CUSTOM && best.secs[k]) snprintf(t, sizeof t, T(73, "Custom %d × %d, %d"), best.cols, best.rows, best.n);
				else if (k == MC_CUSTOM) snprintf(t, sizeof t, "%s", T(59, "Custom"));
				else snprintf(t, sizeof t, "%s", level_name(k));
				mv_text(s, r13, 18, 30 + 22 * k, t, -1, C_TXT);
				if (best.secs[k]) mc_time(tm, sizeof tm, best.secs[k]);
				else snprintf(tm, sizeof tm, "—");
				mv_text(s, b13, 170, 30 + 22 * k, tm, -1, C_TXT);
				day_text(dt, sizeof dt, best.secs[k] ? best.day[k] : 0);
				mv_text(s, r12, 220, 30 + 22 * k, dt, -1, C_DIM);
			}
			mv_win_update(d, 0);
		}
		if (du) dialog_loop(d, du, ok, -1, reset, &again);
		if (du) mv_ui_free(du);
		if (!again) break;
		mc_best_clear(&best);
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
		mv_text(s, b13, 80, 34, T(0, "Mines"), -1, C_TXT);
		mv_text(s, r13, 80, 54, T(42, "Find the mines by the numbers"), -1, C_DIM);
		mv_text(s, r13, 80, 72, "Malvina, 2026", -1, C_DIM);
		mv_win_update(d, 0);
	}
	if (du) dialog_loop(d, du, ok, -1, -1, 0);
	if (ic) mv_surface_free(ic);
	if (du) mv_ui_free(du);
	mv_win_close(d);
}

/* ---------------------------------------------------------------- input */
static void key(const struct mv_event *e)
{
	if (e->mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI)) return;
	int n = M.cols * M.rows, i = kfocus >= 0 ? kfocus : hover >= 0 ? hover : (M.rows / 2) * M.cols + M.cols / 2;
	int c = i % M.cols, r = i / M.cols, o = kfocus;
	switch (e->key) {
	case 0x4F: c = c < M.cols - 1 ? c + 1 : c; break;            /* → */
	case 0x50: c = c > 0 ? c - 1 : c; break;                      /* ← */
	case 0x51: r = r < M.rows - 1 ? r + 1 : r; break;             /* ↓ */
	case 0x52: r = r > 0 ? r - 1 : r; break;                      /* ↑ */
	case 0x2C: if (kfocus >= 0) open_at(kfocus); return;          /* Space */
	case 0x09: if (kfocus >= 0) flag_at(kfocus); return;          /* F */
	default: return;
	}
	kfocus = r * M.cols + c;
	if (kfocus >= n) kfocus = n - 1;
	if (o >= 0) cells_update(o, 0);
	cells_update(kfocus, 0);
}
static void button_down(const struct mv_event *e)
{
	int i = cell_at(e->x, e->y);
	if (i < 0 || over()) return;
	if (kfocus >= 0) { int o = kfocus; kfocus = -1; cells_update(o, 0); }
	if (e->button == 2) { flag_at(i); return; }
	if (M.cell[i] & MC_FLAG) return;
	pressed = i;
	chord_held = (M.cell[i] & MC_OPEN) != 0 || e->button == 3;
	cells_update(i, chord_held);
}
static void button_up(const struct mv_event *e)
{
	if (pressed < 0) return;
	int i = pressed, k = chord_held, in = cell_at(e->x, e->y) == i;
	pressed = -1;
	chord_held = 0;
	if (in && !over()) {
		if (k && !(M.cell[i] & MC_OPEN)) { cells_update(i, 1); return; }   /* the middle button on a closed cell */
		open_at(i);
		if (!over() && k) cells_update(i, 1);
	} else cells_update(i, k);
}

int main(int argc, char **argv)
{
	(void)argc; (void)argv;
	l10n_cat = mv_cat_open("mines");        /* named as its file (mvx2_local_name: the top bar, the menus) */
	const char *v;
	if ((v = mv_getenv("MINES_SEED"))) seed_fix = (uint32_t)strtoul(v, 0, 10);
	if ((v = mv_getenv("MINES_NOW"))) now_fix = strtoll(v, 0, 10);
	dump_file = mv_getenv("MINES_DUMP");
	if ((v = mv_getenv("MINES_TIME_CAP"))) time_cap = (int32_t)strtol(v, 0, 10);
	mc_best_clear(&best);
	cfg_read();
	r12 = mv_font_open(0, 12, 0);
	r13 = mv_font_open(0, 13, 0);
	b13 = mv_font_open(0, 13, MV_FONT_BOLD);
	b14 = mv_font_open(0, 14, MV_FONT_BOLD);
	b16 = mv_font_open(0, 16, MV_FONT_BOLD);
	p_mine = pic16(pic_mine);
	p_flag = pic16(pic_flag);
	p_cross = pic16(pic_cross);
	p_clock = pic16(pic_clock);
	new_game(level);
	struct mv_win_new n = { sizeof n, T(0, "Mines"), MV_WIN_CENTER, MV_WIN_CENTER, cw, ch, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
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
		if (M.state == MC_PLAY && t_end < 0) {                  /* the next second of the clock */
			uint64_t el = mv_time_us() - t_start;
			uint32_t us = (uint32_t)(1000000u - el % 1000000u) + 2000;
			if (to > us) to = us;
		}
		int got = mv_event(&e, to) == 1;
		if (M.state == MC_PLAY && t_end < 0 && secs_now() != t_shown) { counters_draw(1); dump(); }
		if (u && mv_ui_event(u, got ? &e : 0, &a) == 1) {
			if (a.id == e_new && a.what == MV_UI_PRESS) new_game(level);
			continue;
		}
		if (!got || e.win != w) continue;
		switch (e.type) {
		case MV_EV_CLOSE: quit = 1; break;
		case MV_EV_RESIZE: redraw(); break;
		case MV_EV_MENU:
			switch (e.key) {
			case M_NEW: new_game(level); break;
			case M_EASY: new_game(MC_EASY); break;
			case M_MEDIUM: new_game(MC_MEDIUM); break;
			case M_HARD: new_game(MC_HARD); break;
			case M_OWN: own_size(); break;
			case M_BEST: records(); break;
			case M_SOUND: sound = !sound; menu_marks(); dump(); break;
			case M_CLOSE: quit = 1; break;
			case M_ABOUT: about(); break;
			}
			break;
		case MV_EV_KEY_DOWN: key(&e); break;
		case MV_EV_MOUSE_MOVE: if (pressed < 0) set_hover(over() ? -1 : cell_at(e.x, e.y)); break;
		case MV_EV_LEAVE: set_hover(-1); break;
		case MV_EV_BUTTON_DOWN: button_down(&e); break;
		case MV_EV_BUTTON_UP: button_up(&e); break;
		}
	}
	cfg_write();
	if (u) mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
