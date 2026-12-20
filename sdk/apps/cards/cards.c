/* Malvina OS: /disk/Programs/Solitaire.mvx, «Косынка» (Б1.8, the approved sketch docs/sketches/b18-games.png D, E).
 * Klondike: the stock (a click deals one or three; empty: the waste back), the waste, four homes (♠ ♥ ♦ ♣ from the
 * ace), seven columns. The mouse carries a card or a face-up run (the place it may go lit); a double click sends a
 * card home; a column's top turns by itself; when nothing is hidden and the stock is out the rest goes home by itself.
 * Ctrl+Z takes moves back without a limit, F2 a new game, Space deals. The cards: the «Атласная» deck (Dmitry Fomin,
 * CC0) and the own back, /disk/System/Games/cards.deck (tools/mkdeck.py), in video memory, copied with a colour key.
 * Carried cards: the table without them kept in a surface, the moved part composed off the screen and copied.
 * The draw, the sound and the records (per draw): /disk/System/Settings/games.cfg ("cards." lines: apps/games/gamecfg.c).
 * The texts: English, the catalog "solitaire" (as the file: Solitaire.mvx; ru: apps/cards/ru.cat).
 * The tests (tests/b1cards): CARDS_SEED the deals' seed, CARDS_ORDER every deal's deck (104 hex digits),
 * CARDS_NOW the time (s), CARDS_DUMP a file of the state, CARDS_TIME_CAP the game's seconds at most. */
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
#include "cardcore.h"
#include "cardpics.h"
#include "gamecfg.h"

static mv_catalog_t *l10n_cat;

#define DECK "/disk/System/Games/cards.deck"
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_WHITE TH(0xFFFFFFFFu, TD_FIELD)
#define C_LINE TH(0xFF969EAAu, TD_LINE)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF646A74u, TD_DIM)
#define C_STAT TH(0xFF5A606Au, TD_DIM)
#define C_SEP TH(0xFFD6DAE0u, TD_SEP)
#define C_FELT 0xFF246850u
#define C_LIT 0xFFFAD25Au
#define C_SHADOW 0x50000000u

#define CW 72                           /* a card */
#define CH 108
#define GAP 14
#define TOPY 12                         /* the stock, the waste, the homes */
#define COLY (TOPY + CH + 14)           /* the columns */
#define FANX 16                         /* the waste's fanned cards */
#define WIN_W 618
#define WIN_H 514
#define STATUS 24
#define FELT_H (WIN_H - STATUS)
#define COL_H (FELT_H - COLY - 6)       /* a column's room */
enum { K_BACK = 52, K_SLOT, K_SLOT_S };  /* the deck's fifth row: the back, an empty place, the homes' ♠ ♥ ♦ ♣ */

static struct cards G;
static struct cc_best best;
static int draw3, sound = 1;
static mv_win_t *w;
static mv_ui_t *u;
static int32_t e_again;                 /* «Новая игра» on the won box (hidden while playing) */
static mv_font_t *r12, *r13, *b13, *b18;
static mv_surface_t *deck, *table, *scratch;
static uint32_t key = 0xF81F;
static int64_t deck_us;
static uint64_t t_start;
static int32_t t_shown = -1, t_end = -1, time_cap = 0x7FFFFFFF;
static int new_record, auto_on, again_on;   /* again_on: «Новая игра» shown */
static int32_t carry_us;                /* the dearest step of carrying (the test's cost line) */
static uint32_t seed_fix, game_k;
static int64_t now_fix;
static const char *dump_file;
static uint8_t order_fix[52];
static int order_on;

/* the carried cards */
static int d_from = -1, d_n, d_on;      /* from, how many, carried (moved past 3 px) */
static int d_gx, d_gy, d_px, d_py;      /* the grab within the first card, the press */
static int d_x, d_y, d_to = -1;         /* where its first card is, the lit place */
static mv_rect_t d_was;                 /* the last drawn part */
static uint32_t last_ms;                /* a double click: the last press's time and pile */
static int last_pile = -1;

/* ---------------------------------------------------------------- the settings, the records */
static void cfg_read(void)
{
	static char buf[GC_SIZE];
	char *p = buf, *ln;
	gc_load(buf, sizeof buf);
	while ((ln = gc_line(&p))) {
		int a;
		if (sscanf(ln, "cards.draw = %d", &a) == 1) draw3 = a == 3;
		else if (sscanf(ln, "cards.sound = %d", &a) == 1) sound = a != 0;
		else cc_best_line(&best, ln);
	}
}
static void cfg_write(void)
{
	char out[200];
	int n = snprintf(out, sizeof out, "cards.draw = %d\ncards.sound = %d\n", draw3 ? 3 : 1, sound);
	for (int k = 0; k < 2; k++)
		if (best.secs[k]) n += snprintf(out + n, sizeof out - (size_t)n, "cards.best%d = %ld %ld\n", k, (long)best.secs[k], (long)best.day[k]);
	gc_save("cards.", out);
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
	return G.state == CC_PLAY ? played() : 0;
}

/* ---------------------------------------------------------------- the test's dump */
static void card_code(char *b, int c) { b[0] = "A23456789TJQK"[CC_RANK(c)]; b[1] = "shdc"[CC_SUIT(c)]; }
static void dump(void)
{
	if (!dump_file) return;
	static char b[2000];
	int n = snprintf(b, sizeof b, "draw=%d state=%d moves=%ld fan=%d time=%ld record=%d sound=%d auto=%d carried=%d again=%d carry_us=%ld deck=%d\n",
	                 G.draw, G.state, (long)G.moves, G.fan, (long)t_shown, new_record, sound, auto_on, d_on, again_on, (long)carry_us, deck != 0);
	for (int p = 0; p < CC_PILES; p++) {          /* a pile a line: its face-down count, then the cards from the bottom */
		n += snprintf(b + n, sizeof b - (size_t)n, "%d:", G.p[p].down);
		for (int i = 0; i < G.p[p].n; i++) { b[n++] = ' '; card_code(b + n, G.p[p].c[i]); n += 2; }
		b[n++] = '\n';
	}
	int32_t f;                              /* Б2.3: the test reading it holds it (FatFs' lock): again, or the line is lost */
	for (int k = 0; (f = mv_open(dump_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644)) == MV_EBUSY && k < 40; k++) mv_sleep_us(5000);
	if (f >= 0) { mv_write(f, b, (uint32_t)n); mv_close(f); }
}

/* ---------------------------------------------------------------- the deck */
static int deck_load(void)              /* the file into video memory, 16 rows at a time */
{
	uint64_t t0 = mv_time_us();
	int32_t fd = mv_open(DECK, MV_O_RDONLY, 0);
	if (fd < 0) return 0;
	uint8_t h[20];
	int ok = 0;
	if (mv_read(fd, h, 20) == 20 && !memcmp(h, "MVDECK1", 8)) {
		uint32_t cw = (uint32_t)(h[8] << 8 | h[9]), chh = (uint32_t)(h[10] << 8 | h[11]);
		uint32_t cols = (uint32_t)(h[12] << 8 | h[13]), rows = (uint32_t)(h[14] << 8 | h[15]);
		key = (uint32_t)(h[16] << 8 | h[17]);
		uint32_t ww = cw * cols, hh = chh * rows;
		if (cw == CW && chh == CH && cols == 13 && rows == 5 && (deck = mv_surface_new(ww, hh, MV_FMT_RGB565, 0))) {
			static uint16_t band[936 * 16];
			ok = 1;
			for (uint32_t y = 0; y < hh && ok; y += 16) {
				uint32_t k = hh - y < 16 ? hh - y : 16, bytes = ww * k * 2;
				if ((uint32_t)mv_read(fd, band, bytes) != bytes) ok = 0;
				else mv_put(deck, 0, (int32_t)y, band, ww, k, ww * 2, MV_FMT_RGB565);
			}
			if (!ok) { mv_surface_free(deck); deck = 0; }
		}
	}
	mv_close(fd);
	deck_us = (int64_t)(mv_time_us() - t0);
	return ok;
}
static void card_at(mv_surface_t *s, int x, int y, int code)
{
	if (deck) {
		int col = code < 52 ? CC_RANK(code) : code - 52, row = code < 52 ? CC_SUIT(code) : 4;
		mv_copy_key(s, x, y, deck, &(mv_rect_t){ (int16_t)(col * CW), (int16_t)(row * CH), CW, CH }, key);
		return;
	}
	mv_fill(s, &(mv_rect_t){ (int16_t)x, (int16_t)y, CW, CH }, code == K_BACK ? 0xFF36548Cu : code >= K_SLOT ? 0xFF1C5440u : 0xFFFFFFFFu);
	mv_frame(s, &(mv_rect_t){ (int16_t)x, (int16_t)y, CW, CH }, 0xFF181C24u);
	if (code < 52) {                        /* no deck: the rank and the suit as text */
		char t[3] = { 0, 0, 0 };
		card_code(t, code);
		mv_text(s, b13, x + 6, y + 18, t, 2, CC_RED(code) ? 0xFFC42428u : 0xFF1E2228u);
	}
}

/* ---------------------------------------------------------------- the places */
static int colx(int k) { return GAP + k * (CW + GAP); }
static int pile_x(int p) { return p == CC_STOCK ? colx(0) : p == CC_WASTE ? colx(1) : p < CC_COL ? colx(3 + p - CC_HOME) : colx(p - CC_COL); }
static int waste_shown(void) { int f = G.fan ? G.fan : 1; return f < G.p[CC_WASTE].n ? f : G.p[CC_WASTE].n; }
static void card_pos(int p, int i, int *x, int *y)   /* card i of pile p (from the bottom) */
{
	*x = pile_x(p);
	*y = p < CC_COL ? TOPY : COLY;
	if (p == CC_WASTE) {
		int sh = waste_shown(), first = G.p[CC_WASTE].n - sh;
		if (i > first) *x += FANX * (i - first);
	} else if (p >= CC_COL) {
		int dn, up;
		cc_spacing(&G, p, CH, COL_H, &dn, &up);
		for (int j = 0; j < i; j++) *y += j < G.p[p].down ? dn : up;
	}
}
static mv_rect_t pile_rect(int p)       /* all of it (an empty one: its place) */
{
	int x0 = pile_x(p), y0 = p < CC_COL ? TOPY : COLY, x1 = x0 + CW, y1 = y0 + CH;
	if (G.p[p].n > 1) { int x, y; card_pos(p, G.p[p].n - 1, &x, &y); x1 = x + CW; y1 = y + CH; }
	return (mv_rect_t){ (int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0) };
}
static int hit(int x, int y, int *idx)  /* the pile at x, y and its card there (-1: its empty place) */
{
	for (int p = 0; p < CC_PILES; p++) {
		mv_rect_t r = pile_rect(p);
		if (x < r.x || y < r.y || x >= r.x + r.w || y >= r.y + r.h) continue;
		*idx = -1;
		for (int i = G.p[p].n - 1; i >= 0; i--) {          /* from the top: the first card under the point */
			int cx, cy;
			card_pos(p, i, &cx, &cy);
			if (x >= cx && x < cx + CW && y >= cy && y < cy + CH) { *idx = i; break; }
		}
		return p;
	}
	return -1;
}

/* ---------------------------------------------------------------- drawing */
static void pile_draw(mv_surface_t *s, int p, int skip)   /* skip: its top cards left out (carried) */
{
	int n = G.p[p].n - skip;
	if (p == CC_STOCK) { card_at(s, pile_x(p), TOPY, n ? K_BACK : K_SLOT); return; }
	if (p == CC_WASTE && n <= 0) return;
	if (n <= 0) { card_at(s, pile_x(p), p < CC_COL ? TOPY : COLY, p < CC_COL ? K_SLOT_S + p - CC_HOME : K_SLOT); return; }
	int from = p == CC_WASTE ? G.p[p].n - waste_shown() : p < CC_COL ? n - 1 : 0;
	if (from < 0) from = 0;
	for (int i = from; i < n; i++) {
		int x, y;
		card_pos(p, i, &x, &y);
		card_at(s, x, y, i < G.p[p].down ? K_BACK : G.p[p].c[i]);
	}
}
static void table_draw(mv_surface_t *s, int skip_p, int skip_n)
{
	mv_fill(s, &(mv_rect_t){ 0, 0, WIN_W, FELT_H }, C_FELT);
	for (int p = 0; p < CC_PILES; p++) pile_draw(s, p, p == skip_p ? skip_n : 0);
}
static void status_draw(int show)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	char t[200], tm[16];
	t_shown = secs_now();
	gc_time(tm, sizeof tm, t_shown);
	snprintf(t, sizeof t, T(20, "%s · moves %ld · %s"), draw3 ? T(22, "Draw three") : T(21, "Draw one"), (long)G.moves, tm);
	mv_fill(s, &(mv_rect_t){ 0, FELT_H, WIN_W, STATUS }, C_PAGE);
	mv_fill(s, &(mv_rect_t){ 0, FELT_H, WIN_W, 1 }, C_SEP);
	mv_text(s, r12, 8, FELT_H + 16, t, mv_text_fit(r12, t, -1, WIN_W - 16), C_STAT);
	if (show) mv_win_update(w, &(mv_rect_t){ 0, FELT_H, WIN_W, STATUS });
}
static void won_box(mv_surface_t *s)
{
	int bw = 300, bh = 120, bx = WIN_W / 2 - bw / 2, by = 170;
	char t[160], tm[16], bt[16];
	mv_fill(s, &(mv_rect_t){ (int16_t)(bx + 4), (int16_t)(by + 4), (int16_t)bw, (int16_t)bh }, C_SHADOW);
	mv_fill(s, &(mv_rect_t){ (int16_t)bx, (int16_t)by, (int16_t)bw, (int16_t)bh }, C_WHITE);
	mv_frame(s, &(mv_rect_t){ (int16_t)bx, (int16_t)by, (int16_t)bw, (int16_t)bh }, C_LINE);
	const char *h = T(30, "Solved!");
	mv_text(s, b18, bx + bw / 2 - mv_text_width(b18, h, -1) / 2, by + 34, h, -1, C_TXT);
	gc_time(tm, sizeof tm, t_end);
	int n = snprintf(t, sizeof t, P(36, G.moves, "%ld move", "%ld moves"), (long)G.moves);
	n += snprintf(t + n, sizeof t - (size_t)n, " · %s", tm);
	if (new_record) snprintf(t + n, sizeof t - (size_t)n, "%s", T(34, " · a new record!"));
	else if (best.secs[draw3]) { gc_time(bt, sizeof bt, best.secs[draw3]); snprintf(t + n, sizeof t - (size_t)n, T(35, " · best time %s"), bt); }
	mv_text(s, r13, bx + bw / 2 - mv_text_width(r13, t, -1) / 2, by + 58, t, -1, C_DIM);
}
static void redraw(void)                /* the table, the status line, the won box and its button */
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	if (table) { table_draw(table, -1, 0); mv_copy(s, 0, 0, table, &(mv_rect_t){ 0, 0, WIN_W, FELT_H }); }
	else table_draw(s, -1, 0);
	if (G.state == CC_WON && !auto_on) won_box(s);
	status_draw(0);
	mv_win_update(w, 0);
	if (u && G.state == CC_WON && !auto_on) { mv_ui_show(u, e_again, 1); again_on = 1; }   /* drawn over the box */
}

/* ---------------------------------------------------------------- carrying */
static void carry_draw(void)            /* the table without the carried cards (kept in table), them at d_x, d_y */
{
	mv_surface_t *s = mv_win_surface(w), *c = scratch ? scratch : 0;
	if (!s || !table) return;
	uint64_t t0 = mv_time_us();
	int x0 = pile_x(d_from), y0;
	card_pos(d_from, G.p[d_from].n - d_n, &x0, &y0);
	int lx, ly;
	card_pos(d_from, G.p[d_from].n - 1, &lx, &ly);
	int hgt = ly - y0 + CH;                 /* the run's height as it lay */
	mv_rect_t now = { (int16_t)(d_x - 3), (int16_t)(d_y - 3), CW + 10, (int16_t)(hgt + 10) };
	mv_rect_t lit = { 0, 0, 0, 0 };
	if (d_to >= 0) {
		int tx, ty;
		card_pos(d_to, G.p[d_to].n ? G.p[d_to].n - 1 : 0, &tx, &ty);
		lit = (mv_rect_t){ (int16_t)(tx - 3), (int16_t)(ty - 3), CW + 6, CH + 6 };
	}
	mv_rect_t r = now;                      /* the union of the old part, the new one and the lit place */
	mv_rect_t parts[2] = { d_was, lit };
	for (int k = 0; k < 2; k++) {
		mv_rect_t q = parts[k];
		if (!q.w) continue;
		int ax = r.x < q.x ? r.x : q.x, ay = r.y < q.y ? r.y : q.y;
		int bx = r.x + r.w > q.x + q.w ? r.x + r.w : q.x + q.w, by = r.y + r.h > q.y + q.h ? r.y + r.h : q.y + q.h;
		r = (mv_rect_t){ (int16_t)ax, (int16_t)ay, (int16_t)(bx - ax), (int16_t)(by - ay) };
	}
	if (r.x < 0) { r.w = (int16_t)(r.w + r.x); r.x = 0; }
	if (r.y < 0) { r.h = (int16_t)(r.h + r.y); r.y = 0; }
	if (r.x + r.w > WIN_W) r.w = (int16_t)(WIN_W - r.x);
	if (r.y + r.h > FELT_H) r.h = (int16_t)(FELT_H - r.y);
	if (r.w <= 0 || r.h <= 0) return;
	mv_surface_t *o = c ? c : s;            /* no memory for the scratch: straight on the window */
	mv_copy(o, r.x, r.y, table, &r);
	if (c) mv_clip(c, &r);
	if (lit.w) {
		mv_frame(o, &(mv_rect_t){ (int16_t)(lit.x + 1), (int16_t)(lit.y + 1), (int16_t)(lit.w - 2), (int16_t)(lit.h - 2) }, C_LIT);
		mv_frame(o, &lit, C_LIT);
	}
	mv_fill(o, &(mv_rect_t){ (int16_t)(d_x + 4), (int16_t)(d_y + 4), CW, (int16_t)hgt }, C_SHADOW);
	for (int i = 0; i < d_n; i++) {
		int cx, cy, k = G.p[d_from].n - d_n + i;
		card_pos(d_from, k, &cx, &cy);
		card_at(o, d_x + cx - x0, d_y + cy - y0, G.p[d_from].c[k]);
	}
	if (c) { mv_clip(c, 0); mv_copy(s, r.x, r.y, c, &r); }
	mv_win_update(w, &r);
	int32_t us = (int32_t)(mv_time_us() - t0);
	if (us > carry_us) carry_us = us;
	d_was = now;
	if (lit.w) {                            /* the lit frame is redrawn from the table when it moves away */
		int ax = d_was.x < lit.x ? d_was.x : lit.x, ay = d_was.y < lit.y ? d_was.y : lit.y;
		int bx = d_was.x + d_was.w > lit.x + lit.w ? d_was.x + d_was.w : lit.x + lit.w;
		int by = d_was.y + d_was.h > lit.y + lit.h ? d_was.y + d_was.h : lit.y + lit.h;
		d_was = (mv_rect_t){ (int16_t)ax, (int16_t)ay, (int16_t)(bx - ax), (int16_t)(by - ay) };
	}
}
static int target(void)                 /* the legal place the carried cards overlap most */
{
	int bestp = -1, most = 0;
	for (int p = CC_HOME; p < CC_PILES; p++) {
		if (p == d_from || !cc_can(&G, d_from, d_n, p)) continue;
		mv_rect_t r = pile_rect(p);
		if (G.p[p].n) { int x, y; card_pos(p, G.p[p].n - 1, &x, &y); r = (mv_rect_t){ (int16_t)x, (int16_t)y, CW, CH }; }
		int ox = (d_x + CW < r.x + r.w ? d_x + CW : r.x + r.w) - (d_x > r.x ? d_x : r.x);
		int oy = (d_y + CH < r.y + r.h ? d_y + CH : r.y + r.h) - (d_y > r.y ? d_y : r.y);
		if (ox > 0 && oy > 0 && ox * oy > most) { most = ox * oy; bestp = p; }
	}
	return bestp;
}

/* ---------------------------------------------------------------- the game */
static void ended(void)
{
	t_end = played();
	new_record = cc_best_put(&best, G.draw, t_end > 0 ? t_end : 1, gc_day(now_s()));
	if (new_record) cfg_write();            /* at once: the board may be switched off */
	if (sound) mv_beep(MV_BEEP_INFO);
}
static void after(int state0)           /* a move made: the clock, the finish by itself, the end */
{
	if (state0 == CC_READY && G.state != CC_READY) t_start = mv_time_us();
	if (G.state == CC_PLAY && cc_auto_ready(&G)) auto_on = 1;
	if (G.state == CC_WON && t_end < 0 && !auto_on) ended();
	redraw();
	dump();
}
static void again_hide(void)            /* a full ui draw (the table drawn again after it): only when shown */
{
	if (u && again_on) { mv_ui_show(u, e_again, 0); again_on = 0; }
}
static void menu_marks(void);
static void new_game(void)
{
	again_hide();
	if (order_on) cc_new_order(&G, draw3 ? 3 : 1, order_fix);
	else cc_new(&G, draw3 ? 3 : 1, seed_fix ? seed_fix + 0x9E3779B9u * game_k : (uint32_t)mv_time_us() ^ (uint32_t)(mv_clock() << 7) ^ 0x5A5A5A5Au);
	game_k++;
	t_end = t_shown = -1;
	new_record = auto_on = 0;
	d_from = -1; d_on = 0;
	if (w) { menu_marks(); redraw(); }
	dump();
}

/* ---------------------------------------------------------------- the menu */
enum { M_NEW = 1001, M_UNDO, M_ONE, M_THREE, M_BEST, M_SOUND, M_CLOSE, M_ABOUT, M_SEP = 1090 };
static struct mv_menu_item menu[16];
static int nmenu;
static void item(const char *t, uint32_t id, uint16_t fl, uint8_t lv, uint32_t k, uint32_t mods)
{
	menu[nmenu++] = (struct mv_menu_item){ t, id, fl, lv, 0, k, mods, 0, 0 };
}
static void menu_set(void)
{
	nmenu = 0;
	item(T(40, "Game"), 1, 0, 0, 0, 0);
	item(T(41, "New"), M_NEW, 0, 1, 0x3B, 0);                       /* F2 */
	item(T(42, "Undo"), M_UNDO, 0, 1, 0x1D, MV_MOD_CTRL);           /* Ctrl+Z */
	item("", M_SEP, MV_MENU_SEP, 1, 0, 0);
	item(T(43, "Draw one"), M_ONE, 0, 1, 0, 0);
	item(T(44, "Draw three"), M_THREE, 0, 1, 0, 0);
	item("", M_SEP + 1, MV_MENU_SEP, 1, 0, 0);
	item(T(45, "Records…"), M_BEST, 0, 1, 0, 0);
	item(T(46, "Sound"), M_SOUND, 0, 1, 0, 0);
	item("", M_SEP + 2, MV_MENU_SEP, 1, 0, 0);
	item(T(47, "Close"), M_CLOSE, 0, 1, 0x1A, MV_MOD_CTRL);
	item(T(48, "Help"), 2, 0, 0, 0, 0);
	item(T(49, "About"), M_ABOUT, 0, 1, 0, 0);
	mv_win_menu(w, menu, (uint32_t)nmenu);
}
static void menu_marks(void)
{
	mv_win_menu_state(w, M_ONE, draw3 ? 0 : MV_MENU_CHECKED);
	mv_win_menu_state(w, M_THREE, draw3 ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_SOUND, sound ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_UNDO, G.nh && !auto_on ? 0 : MV_MENU_OFF);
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
	struct mv_win_new n = { sizeof n, T(50, "Records"), MV_WIN_CENTER, MV_WIN_CENTER, 328, 120, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&n);
	if (!d) return;
	for (;;) {
		mv_ui_t *du = mv_ui_new(d);
		int32_t ok = -1, reset = -1;
		int again = 0;
		if (du) {
			struct mv_ui_item b1 = { sizeof b1, MV_UI_BUTTON, 0, 16, 120 - 40, 100, 0, 0, 0, 0, T(51, "Reset"), 0, 0, 0, 0, 0 };
			reset = mv_ui_add(du, &b1);
			struct mv_ui_item b2 = { sizeof b2, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_CANCEL, 328 - 108, 120 - 40, 92, 0, 0, 0, 0, T(52, "Close"), 0, 0, 0, 0, 0 };
			ok = mv_ui_add(du, &b2);
			mv_ui_draw(du);
		}
		mv_surface_t *s = mv_win_surface(d);
		if (s) {
			for (int k = 0; k < 2; k++) {
				char tm[16], dt[40];
				mv_text(s, r13, 18, 30 + 22 * k, k ? T(22, "Draw three") : T(21, "Draw one"), -1, C_TXT);
				if (best.secs[k]) gc_time(tm, sizeof tm, best.secs[k]);
				else snprintf(tm, sizeof tm, "—");
				mv_text(s, b13, 170, 30 + 22 * k, tm, -1, C_TXT);
				day_text(dt, sizeof dt, best.secs[k] ? best.day[k] : 0);
				mv_text(s, r12, 220, 30 + 22 * k, dt, -1, C_DIM);
			}
			mv_win_update(d, 0);
		}
		if (du) { dialog_loop(d, du, ok, reset, &again); mv_ui_free(du); }
		if (!again) break;
		cc_best_clear(&best);
		cfg_write();
	}
	mv_win_close(d);
}
static void about(void)
{
	struct mv_win_new n = { sizeof n, T(53, "About"), MV_WIN_CENTER, MV_WIN_CENTER, 340, 144, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&n);
	if (!d) return;
	mv_ui_t *du = mv_ui_new(d);
	mv_surface_t *ic = mv_surface_new(48, 48, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	int32_t ok = -1;
	if (du) {
		struct mv_ui_item it = { sizeof it, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_CANCEL, 340 - 96, 144 - 40, 80, 0, 0, 0, 0, "OK", 0, 0, 0, 0, 0 };
		ok = mv_ui_add(du, &it);
		mv_ui_draw(du);
	}
	mv_surface_t *s = mv_win_surface(d);
	if (s) {
		if (ic) { mv_put(ic, 0, 0, icon48, 48, 48, 96, MV_FMT_ARGB4444); mv_blend(s, 16, 16, ic, 0); }
		mv_text(s, b13, 80, 34, T(0, "Solitaire"), -1, C_TXT);
		mv_text(s, r13, 80, 54, T(54, "Klondike, by one or by three"), -1, C_DIM);
		mv_text(s, r12, 80, 74, T(55, "The cards: «Atlasnye», Dmitry Fomin (CC0)"), -1, C_DIM);
		mv_win_update(d, 0);
	}
	if (du) { dialog_loop(d, du, ok, -1, 0); mv_ui_free(du); }
	if (ic) mv_surface_free(ic);
	mv_win_close(d);
}

/* ---------------------------------------------------------------- input */
static void button_down(const struct mv_event *e)
{
	if (e->button != 1 || auto_on || G.state == CC_WON || e->y >= FELT_H) return;
	int idx = -1, p = hit(e->x, e->y, &idx);
	uint32_t was = last_ms;
	int was_p = last_pile;
	last_ms = e->time_ms;
	last_pile = p;
	if (p < 0) return;
	if (p == CC_STOCK) {
		int s0 = G.state;
		if (cc_deal(&G)) { menu_marks(); after(s0); }
		return;
	}
	if (p == was_p && e->time_ms - was < 450 && idx == G.p[p].n - 1 && idx >= 0 && cc_home_of(&G, p) >= 0) {   /* a double click */
		int s0 = G.state;
		d_from = -1;
		last_pile = -1;
		cc_move(&G, p, 1, cc_home_of(&G, p));
		menu_marks();
		after(s0);
		return;
	}
	if (idx < 0 || idx < G.p[p].down) return;
	if ((p == CC_WASTE || p < CC_COL) && idx != G.p[p].n - 1) return;
	d_from = p;
	d_n = G.p[p].n - idx;
	int x, y;
	card_pos(p, idx, &x, &y);
	d_gx = e->x - x; d_gy = e->y - y;
	d_px = e->x; d_py = e->y;
	d_on = 0;
}
static void mouse_move(const struct mv_event *e)
{
	if (d_from < 0) return;
	if (!d_on) {
		int dx = e->x - d_px, dy = e->y - d_py;
		if (dx * dx + dy * dy < 10) return;
		d_on = 1;
		int x0, y0, lx, ly;                     /* the run's place as it lay: drawn from the table too */
		card_pos(d_from, G.p[d_from].n - d_n, &x0, &y0);
		card_pos(d_from, G.p[d_from].n - 1, &lx, &ly);
		d_was = (mv_rect_t){ (int16_t)x0, (int16_t)y0, CW, (int16_t)(ly - y0 + CH) };
		if (table) table_draw(table, d_from, d_n);   /* the table without them, kept while they are carried */
		dump();
	}
	d_x = e->x - d_gx; d_y = e->y - d_gy;
	d_to = target();
	carry_draw();
}
static void button_up(const struct mv_event *e)
{
	if (e->button != 1 || d_from < 0) return;
	int from = d_from, n = d_n, on = d_on;
	d_from = -1;
	d_on = 0;
	if (!on) return;
	d_x = e->x - d_gx; d_y = e->y - d_gy;
	d_from = from;
	int to = target();
	d_from = -1;
	d_to = -1;
	int s0 = G.state;
	if (to >= 0) cc_move(&G, from, n, to);
	menu_marks();
	after(s0);
}

static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&r12, 0, 12, 0);
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
	th_font(&b18, 0, 18, MV_FONT_BOLD);
}
int main(int argc, char **argv)
{
	(void)argc; (void)argv;
	l10n_cat = mv_cat_open("solitaire");    /* named as its file (mvx2_local_name: the top bar, the menus) */
	const char *v;
	if ((v = mv_getenv("CARDS_SEED"))) seed_fix = (uint32_t)strtoul(v, 0, 10);
	if ((v = mv_getenv("CARDS_NOW"))) now_fix = strtoll(v, 0, 10);
	if ((v = mv_getenv("CARDS_TIME_CAP"))) time_cap = (int32_t)strtol(v, 0, 10);
	if ((v = mv_getenv("CARDS_ORDER")) && strlen(v) == 104) {
		int seen[52] = { 0 }, ok = 1;
		for (int k = 0; k < 52; k++) {
			char hx[3] = { v[2 * k], v[2 * k + 1], 0 };
			int c = (int)strtol(hx, 0, 16);
			if (c < 0 || c > 51 || seen[c]++) ok = 0;
			else order_fix[k] = (uint8_t)c;
		}
		order_on = ok;
	}
	dump_file = mv_getenv("CARDS_DUMP");
	cc_best_clear(&best);
	cfg_read();
	th_take();
	fonts();
	struct mv_win_new n = { sizeof n, T(0, "Solitaire"), MV_WIN_CENTER, MV_WIN_CENTER, WIN_W, WIN_H, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	if (!(w = mv_win_open(&n))) return 1;
	mv_surface_t *s = mv_win_surface(w);
	if (s) {                                /* the felt at once, the deck loading */
		mv_fill(s, 0, C_FELT);
		const char *t = T(1, "Shuffling the deck…");
		mv_text(s, r13, WIN_W / 2 - mv_text_width(r13, t, -1) / 2, FELT_H / 2, t, -1, 0xFFDCEBE4u);
		mv_win_update(w, 0);
	}
	deck_load();
	char cost[80];
	snprintf(cost, sizeof cost, "cards.deck: %ld ms", (long)(deck_us / 1000));
	if (dump_file) {                        /* the test's: the loading's cost */
		int32_t f = mv_open("/disk/cards.cost", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
		if (f >= 0) { mv_write(f, cost, (uint32_t)strlen(cost)); mv_close(f); }
	}
	table = mv_surface_new(WIN_W, FELT_H, MV_FMT_RGB565, 0);
	scratch = mv_surface_new(WIN_W, FELT_H, MV_FMT_RGB565, 0);
	if ((u = mv_ui_new(w))) {
		struct mv_ui_item it = { sizeof it, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_HIDDEN, WIN_W / 2 - 60, 170 + 120 - 40, 120, 0, 0, 0, 0, T(32, "New game"), 0, 0, 0, 0, 0 };
		e_again = mv_ui_add(u, &it);
	}
	menu_set();
	new_game();
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	int quit = 0;
	uint64_t auto_next = 0;
	while (!quit) {
		uint32_t to = u ? (uint32_t)mv_ui_timeout(u) : MV_FOREVER;
		if (G.state == CC_PLAY && t_end < 0) {                  /* the next second of the clock */
			uint64_t el = mv_time_us() - t_start;
			uint32_t us = (uint32_t)(1000000u - el % 1000000u) + 2000;
			if (to > us) to = us;
		}
		if (auto_on) to = to > 60000 ? 60000 : to;              /* the finish by itself: a card every 60 ms */
		int got = mv_event(&e, to) == 1;
		if (th_new()) { fonts(); if (u) mv_ui_draw(u); redraw(); }
		if (G.state == CC_PLAY && t_end < 0 && secs_now() != t_shown) { status_draw(1); dump(); }
		if (auto_on && mv_time_us() >= auto_next) {
			auto_next = mv_time_us() + 60000;
			if (!cc_auto_step(&G) || G.state == CC_WON) { auto_on = 0; if (G.state == CC_WON && t_end < 0) ended(); }
			menu_marks();
			redraw();
			dump();
		}
		if (u && mv_ui_event(u, got ? &e : 0, &a) == 1) {
			if (a.id == e_again && a.what == MV_UI_PRESS) new_game();
			continue;
		}
		if (!got || e.win != w) continue;
		switch (e.type) {
		case MV_EV_CLOSE: quit = 1; break;
		case MV_EV_RESIZE: redraw(); break;
		case MV_EV_MENU:
			switch (e.key) {
			case M_NEW: new_game(); break;
			case M_UNDO:
				if (!auto_on && d_from < 0 && cc_undo(&G)) {
					if (t_end >= 0) { t_end = -1; new_record = 0; again_hide(); }
					menu_marks(); redraw(); dump();
				}
				break;
			case M_ONE: case M_THREE:                           /* another draw: a new game */
				draw3 = e.key == M_THREE;
				new_game();
				break;
			case M_BEST: records(); break;
			case M_SOUND: sound = !sound; menu_marks(); dump(); break;
			case M_CLOSE: quit = 1; break;
			case M_ABOUT: about(); break;
			}
			break;
		case MV_EV_KEY_DOWN:
			if (e.key == 0x2C && !(e.mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI)) && !auto_on && d_from < 0) {   /* Space: deal */
				int s0 = G.state;
				if (cc_deal(&G)) { menu_marks(); after(s0); }
			}
			break;
		case MV_EV_BUTTON_DOWN: button_down(&e); break;
		case MV_EV_MOUSE_MOVE: mouse_move(&e); break;
		case MV_EV_BUTTON_UP: button_up(&e); break;
		case MV_EV_LEAVE: break;
		}
	}
	cfg_write();
	cc_free(&G);
	if (u) mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
