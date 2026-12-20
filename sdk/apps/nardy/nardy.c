/* Malvina OS: /disk/Programs/Games/Nardy.mvx, «Длинные нарды» (О21.8, the approved sketch docs/sketches/o21-nardy.png):
 * the rules ndcore.c; against the computer (Лёгкий / Обычный / Сильный: ndai.c in a task of its own, the window never
 * waits), two players at this computer, or over the net through karabas.uk (MG1: apps/games; the server throws the dice,
 * both machines check every turn). The window is that of Checkers; the boards, pieces and dice three ready sets
 * (/disk/System/Games/nardy.set, tools/mkndset.py). A turn: «Бросить», a click on a piece, then where it goes (each die
 * shown), «Отменить» a step, «Готово»; a piece off the board: to the board's right edge. Arrows, Space (pick), Enter
 * (the button), Ctrl+Z. Settings and the score: games.cfg ("nardy." lines; "net." the player, shared by the net games).
 * The texts: English, the catalog "nardy" (ru: apps/nardy/ru.cat); the net dialogs: apps/games/gameui.c.
 * The net game's rules: "long,white" (the inviter's colour); its log: the server's "roll 6 5.2", then the turn
 * "24:5 19:2" or "pass"; "resign"; "timeout" (the server).
 * The tests (tests/o21nardy): NARDY_SEED, NARDY_SERVER, NARDY_DUMP a file of the state, NARDY_FAST no pause before the
 * computer's turn, NARDY_FEN the start of every game (net ones too), NARDY_DICE "5.2.6.6" the first dice thrown here.
 * "--open CODE": that game. */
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
#include "ndcore.h"
#include "ndpics.h"
#include "gamecfg.h"
#include "gameui.h"

mv_catalog_t *l10n_cat;                 /* gameui.c's texts too */

#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_WHITE TH(0xFFFFFFFFu, TD_FIELD)
#define C_LINE TH(0xFFC4CAD4u, TD_LINE)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF646A74u, TD_DIM)
#define C_STAT TH(0xFF5A606Au, TD_DIM)
#define C_SEP TH(0xFFD6DAE0u, TD_SEP)
#define C_ACC TH(0xFF3C5A8Cu, 0xFF8CB0F0u)
#define C_ACC_L TH(0xFF9CB4DCu, 0xFF50689Au)
#define C_GREEN TH(0xFF289646u, 0xFF6CC88Au)
#define C_HIT TH(0xFFCE2E28u, 0xFFF08078u)
#define C_BADGE TH(0xFFDCE8FAu, 0xFF2E446Au)
#define C_BADGE2 TH(0xFFEEF0F4u, 0xFF2A3346u)
#define C_EDGE 0xFF463628u
#define C_SEL 0xFF7EA85Cu               /* under the picked piece */

#define CW 778                          /* the window's content */
#define CH 488
#define BAR 34
#define STATUS 24
#define BX 18                           /* the board's picture */
#define BY 52
#define BW 520
#define BH 400
#define S 32                            /* a piece */
#define SM 22                           /* a small one, a tiny one */
#define TINY 13
#define SD 34                           /* a die */
#define STRIPW 444                      /* the set's strip: tools/mkndset.py */
#define STRIPH 100
#define OFFX 503                        /* the place of a piece going off: the board's right edge */
#define PY 44                           /* the panel on the right */
#define PX 554
#define PW 206
#define LY (PY + 28)                    /* the turns */
#define SETFILE "/disk/System/Games/nardy.set"
#define MAXT 400                        /* turns kept */

enum { OPP_AI, OPP_HERE, OPP_INVITE, OPP_JOIN, OPP_RESUME };
enum { PH_NONE, PH_PLAY, PH_END };
enum { E_OFF = 1, E_RESIGN = 20, E_TIME, E_FALSE = 23 };                /* how it ended */

static struct nd_game G;
static struct { uint8_t side, a, b; struct nd_turn t; } said[MAXT];     /* the turns ended */
static int nsaid;
static int opp = OPP_AI, choice = OPP_AI, level = 1, color = 0, sound = 1, set = 0;     /* color: «Я играю» 0 white 1 black 2 by chance */
static int phase = PH_NONE, me, how, winner, pts;       /* me: my colour (0 white); winner: a colour, -1 nobody; pts: its points */
static char opp_name[MG_NICK + 1] = "";
static uint32_t rng;
static int fast, ai_ms, draw_ms;        /* the longest: the computer's turn, a redraw */
static const char *dump_file, *start_fen, *start_dice;
static int sel;                         /* the piece picked: its point by the mover's numbers, 0 none */
static int cur = -1;                    /* the keyboard's point, by the view's numbers; 0 the edge */
static int why;                         /* the piece asked for does not go: 1, the head 2 */
static int scroll;                      /* the turns' list: lines up from the end */

/* the computer's task */
static struct nd_game A;                /* its copy of the game */
static struct nd_ask ask;
static struct nd_answer ans;
static uint32_t mem[ND_MEM / 4];
static volatile int ai_stop, ai_done;
static mv_tid_t ai_task;
static uint64_t ai_t0;

/* the net game */
static uint64_t wrote_at;
static int net, side, inflight, dropped_seen, net_err, mismatch, broken;
static char err_why[16];
static int32_t applied;
static char code[8];
static struct mn_status NS;

/* the score: per opponent (its id), against the computer by level; a net game counted once (its code) */
#define NSCORE 12
struct vs { char id[9]; int v[4]; char name[MG_NICK + 1]; };    /* v: games won, lost, points won, lost */
static struct vs score[NSCORE];
static int nscore, ai_v[3][4];
static char done_codes[12][8];
static int counted;

static mv_win_t *w;
static mv_ui_t *u;
static int32_t e_b1, e_go, e_b2;
static mv_font_t *r12, *r13, *b13, *b18, *b24;
static mv_surface_t *strip, *wood;      /* the set: the pieces and dice; the board */
static int set_shown = -1;

static uint64_t now_us(void) { return mv_time_us(); }
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng >> 8; }
enum { W_NAME, W_SMALL, W_TURN, W_WON, W_LEFT };
static const char *word(int what, int c)
{
	static const struct mv_tstr t[5][2] = {
		{ TS(10, "White"), TS(11, "Black") },
		{ TS(63, "white"), TS(64, "black") },
		{ TS(21, "White to move"), TS(22, "Black to move") },
		{ TS(45, "White won"), TS(46, "Black won") },
		{ TS(39, "White gave up"), TS(38, "Black gave up") },
	};
	return TT(t[what][c]);
}

/* ---------------------------------------------------------------- the settings, the score */
static void cfg_read(void)
{
	static char buf[GC_SIZE];
	char *p = buf, *ln;
	gc_load(buf, sizeof buf);
	while ((ln = gc_line(&p))) {
		int a, b, c, d, n;
		char id[16];
		if (sscanf(ln, "nardy.level = %d", &a) == 1 && a >= 0 && a <= 2) level = a;
		else if (sscanf(ln, "nardy.opp = %d", &a) == 1 && a >= 0 && a <= OPP_JOIN) choice = a;
		else if (sscanf(ln, "nardy.color = %d", &a) == 1 && a >= 0 && a <= 2) color = a;
		else if (sscanf(ln, "nardy.sound = %d", &a) == 1) sound = a != 0;
		else if (sscanf(ln, "nardy.set = %d", &a) == 1 && a >= 0 && a <= 2) set = a;
		else if (sscanf(ln, "nardy.ai.%d = %d %d %d %d", &d, &a, &b, &c, &n) == 5 && d >= 0 && d < 3) { int *v = ai_v[d]; v[0] = a; v[1] = b; v[2] = c; v[3] = n; }
		else if (sscanf(ln, "nardy.vs.%8s = %d %d %d %d%n", id, &a, &b, &c, &n, &d) == 5 && nscore < NSCORE) {
			struct vs *v = &score[nscore++];
			snprintf(v->id, sizeof v->id, "%s", id);
			v->v[0] = a; v->v[1] = b; v->v[2] = c; v->v[3] = n;
			const char *nm = ln + d;
			while (*nm == ' ') nm++;
			snprintf(v->name, sizeof v->name, "%s", nm);
		} else if (!strncmp(ln, "nardy.done =", 12)) {
			const char *q = ln + 12;
			for (int k = 0; k < 12; k++) {
				while (*q == ' ') q++;
				if (strlen(q) < 7) break;
				memcpy(done_codes[k], q, 7); done_codes[k][7] = 0;
				q += 7;
			}
		} else gu_cfg_line(ln);
	}
}
static void cfg_write(void)
{
	static char out[2000];
	int p = snprintf(out, sizeof out, "nardy.level = %d\nnardy.opp = %d\nnardy.color = %d\nnardy.sound = %d\nnardy.set = %d\n",
	                 level, choice, color, sound, set);
	for (int k = 0; k < 3; k++) { const int *v = ai_v[k]; p += snprintf(out + p, sizeof out - (size_t)p, "nardy.ai.%d = %d %d %d %d\n", k, v[0], v[1], v[2], v[3]); }
	for (int k = 0; k < nscore && p < (int)sizeof out - 90; k++)
		p += snprintf(out + p, sizeof out - (size_t)p, "nardy.vs.%s = %d %d %d %d %s\n", score[k].id, score[k].v[0], score[k].v[1], score[k].v[2], score[k].v[3], score[k].name);
	p += snprintf(out + p, sizeof out - (size_t)p, "nardy.done =");
	for (int k = 0; k < 12 && done_codes[k][0] && p < (int)sizeof out - 16; k++) p += snprintf(out + p, sizeof out - (size_t)p, " %s", done_codes[k]);
	snprintf(out + p, sizeof out - (size_t)p, "\n");
	gc_save("nardy.", out);
	gu_cfg_save();
}
static struct vs *score_of(const char *id, int make)   /* that opponent's; make: moved last (the latest) */
{
	struct vs t;
	int k = 0;
	while (k < nscore && strcmp(score[k].id, id)) k++;
	if (!make) return k < nscore ? &score[k] : 0;
	if (k < nscore) t = score[k];
	else {
		memset(&t, 0, sizeof t);
		snprintf(t.id, sizeof t.id, "%s", id);
		if (nscore < NSCORE) nscore++;
		else k = 0;                     /* full: the oldest goes */
	}
	memmove(score + k, score + k + 1, sizeof score[0] * (size_t)(nscore - 1 - k));
	score[nscore - 1] = t;
	return &score[nscore - 1];
}
static void count_end(void)             /* the end into the score, once a game */
{
	if (counted || phase != PH_END) return;
	counted = 1;
	if (!net && opp != OPP_AI) return;
	int r = winner != me;
	if (!net) { ai_v[level][r]++; ai_v[level][2 + r] += pts; cfg_write(); return; }
	for (int k = 0; k < 12; k++) if (!strcmp(done_codes[k], code)) return;
	memmove(done_codes[1], done_codes[0], sizeof done_codes[0] * 11);
	snprintf(done_codes[0], sizeof done_codes[0], "%s", code);
	if (NS.opp_id[0]) {
		struct vs *v = score_of(NS.opp_id, 1);
		v->v[r]++;
		v->v[2 + r] += pts;
		if (opp_name[0]) snprintf(v->name, sizeof v->name, "%s", opp_name);
	}
	cfg_write();
}

/* ---------------------------------------------------------------- the state */
static int thinking(void) { return ai_task > 0; }
static int two_here(void) { return !net && opp == OPP_HERE; }
static int view(void) { return two_here() ? 0 : me; }   /* whose numbers the board shows: its home at the right below */
static int can_move(void)               /* a person here is at it: the dice or the pieces */
{
	if (phase != PH_PLAY || thinking() || inflight || net_err || mismatch || broken) return 0;
	if (net && NS.state != MG_PLAY) return 0;
	return two_here() || G.side == me;
}
static int can_roll(void) { return can_move() && !G.rolled; }
static int can_done(void) { return can_move() && nd_ready(&G); }
static int can_undo(void) { return can_move() && G.t.n; }
static const char *name_me(void) { return two_here() ? word(W_NAME, 0) : gu_nick[0] ? gu_nick : T(12, "You"); }
static const char *name_opp(void)
{
	return two_here() ? word(W_NAME, 1) : net ? (opp_name[0] ? opp_name : T(13, "The opponent")) : T(14, "Computer");
}

/* ---------------------------------------------------------------- the test's dump */
static int dump_owed;
static void dump(void)
{
	if (!dump_file) return;
	static char b[1400];
	char pos[2][26], last[ND_TEXT] = "-", now[ND_TEXT];
	struct vs *v = net && NS.opp_id[0] ? score_of(NS.opp_id, 0) : 0;
	for (int c = 0; c < 2; c++) { for (int q = 0; q < 25; q++) pos[c][q] = "0123456789abcdef"[G.p.n[c][24 - q]]; pos[c][25] = 0; }
	if (nsaid) nd_text(&said[nsaid - 1].t, last);
	nd_text(&G.t, now);
	int n = snprintf(b, sizeof b, "phase=%d opp=%d side=%d me=%d turns=%ld rolled=%d d1=%d d2=%d need=%d nt=%d sel=%d cur=%d how=%d winner=%d pts=%d can=%d why=%d think=%d set=%d level=%d net=%d code=%s applied=%ld inflight=%d err=%d broken=%d mismatch=%d counted=%d st=%d next=%d ai_ms=%d scroll=%d draw_ms=%d\nvs=%d,%d,%d,%d\nai=%d,%d,%d,%d\nwhite=%s\nblack=%s\nlast=%s;\nnow=%s;\nend=1\n",
		phase, opp, G.side, me, (long)G.turns, G.rolled, G.dice[0], G.dice[1], G.need, G.t.n, sel, cur, how, winner, pts, can_move(), why, thinking(), set, level, net, code,
		(long)applied, inflight, net_err, broken, mismatch, counted, NS.state, net && NS.next[0], ai_ms, scroll, draw_ms,
		v ? v->v[0] : 0, v ? v->v[1] : 0, v ? v->v[2] : 0, v ? v->v[3] : 0, ai_v[level][0], ai_v[level][1], ai_v[level][2], ai_v[level][3], pos[0], pos[1], last, now);
	int32_t fd = mv_open(dump_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	dump_owed = fd < 0;                 /* the test reading it just now: written again on the next turn of the loop */
	if (fd >= 0) { dump_owed = mv_write(fd, b, (uint32_t)n) != n; mv_close(fd); }
}

/* ---------------------------------------------------------------- the set's pictures */
static int rows_in(int32_t fd, mv_surface_t *s, int ww, int hh, uint32_t fmt)      /* a picture from the file by bands */
{
	static uint16_t band[BW * 20];
	int step = BW * 20 / ww;
	for (int y = 0; y < hh; y += step) {
		int n = hh - y < step ? hh - y : step;
		if (mv_read(fd, band, (uint32_t)(ww * n * 2)) != ww * n * 2) return 0;
		mv_put(s, 0, y, band, (uint32_t)ww, (uint32_t)n, (uint32_t)ww * 2, fmt);
	}
	return 1;
}
static void set_load(void)              /* the chosen set into video memory; the wooden pieces lie on the classic board */
{
	static int board_shown = -1;
	if (set_shown == set) return;
	set_shown = set;
	if (!strip) strip = mv_surface_new(STRIPW, STRIPH, MV_FMT_ARGB4444, 0);
	if (!wood) wood = mv_surface_new(BW, BH, MV_FMT_RGB565, 0);
	int32_t fd = mv_open(SETFILE, MV_O_RDONLY, 0);
	uint8_t h[16];
	int bd = set == 1, ok = strip && fd >= 0 && mv_read(fd, h, 16) == 16 && !memcmp(h, "MVNARDY1", 8) && h[9] == 3 && h[13] == STRIPH;
	if (ok) { mv_seek(fd, 16 + (int64_t)set * STRIPW * STRIPH * 2, MV_SEEK_SET, 0); ok = rows_in(fd, strip, STRIPW, STRIPH, MV_FMT_ARGB4444); }
	if (ok && wood && bd != board_shown) {
		mv_seek(fd, 16 + (int64_t)3 * STRIPW * STRIPH * 2 + (int64_t)bd * BW * BH * 2, MV_SEEK_SET, 0);
		ok = rows_in(fd, wood, BW, BH, MV_FMT_RGB565);
		board_shown = bd;
	}
	if (fd >= 0) mv_close(fd);
	if (!ok) {                          /* no file: plain pieces and points */
		if (strip) mv_surface_free(strip);
		if (wood) mv_surface_free(wood);
		strip = wood = 0;
		board_shown = -1;
	}
}

/* ---------------------------------------------------------------- drawing */
static void rect(mv_surface_t *s, int x, int y, int ww, int hh, uint32_t c)
{
	mv_fill(s, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh }, (mv_color_t)c);
}
static void frame(mv_surface_t *s, int x, int y, int ww, int hh, uint32_t c)
{
	mv_frame(s, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh }, (mv_color_t)c);
}
static void ctext(mv_surface_t *s, mv_font_t *f, int x, int y, const char *t, uint32_t c)
{
	mv_text(s, f, x - mv_text_width(f, t, -1) / 2, y, t, -1, (mv_color_t)c);
}
static void piece(mv_surface_t *s, int x, int y, int c, int faint)
{
	if (strip) { mv_blend(s, x, y, strip, &(mv_rect_t){ (int16_t)((faint * 2 + c) * S), 0, S, S }); return; }
	rect(s, x + 2, y + 2, S - 4, S - 4, c ? 0xFF202020u : 0xFFFFFFFFu);
	frame(s, x + 2, y + 2, S - 4, S - 4, C_HIT);
}
static void mini(mv_surface_t *s, int x, int y, int c, int tiny)
{
	int d = tiny ? TINY : SM;
	if (strip) mv_blend(s, x, y, strip, &(mv_rect_t){ (int16_t)((tiny ? 172 : 128) + c * d), 0, (int16_t)d, (int16_t)d });
	else { rect(s, x, y, d, d, c ? 0xFF202020u : 0xFFFFFFFFu); frame(s, x, y, d, d, C_LINE); }
}
static void die(mv_surface_t *s, int x, int y, int c, int v, int used)
{
	if (strip) { mv_blend(s, x, y, strip, &(mv_rect_t){ (int16_t)((c * 6 + v - 1) * 37), (int16_t)(used ? 66 : 32), SD, SD }); return; }
	char t[2] = { (char)('0' + v), 0 };
	rect(s, x, y, SD, SD, 0xFFFFFFFFu);
	ctext(s, b18, x + SD / 2, y + 23, t, used ? 0xFF646A74u : 0xFF1E2228u);
}
static int spot(int p, int *top)        /* the middle of the view's point p, from the board's edge; the edge: 0 */
{
	int k = p > 12 ? p - 13 : 12 - p;
	*top = p > 12;
	if (!p) return OFFX;
	return ((k < 6 ? 426 : 3410) + 427 * (k % 6) + 213) * BW / 6400;
}
static int place(int n, int k, int top)         /* the y of the k-th piece of n (from the board's edge of it) */
{
	int step = n > 1 ? (150 - S) * 64 / (n - 1) : 0, d;
	if (step > (S - 3) * 64) step = (S - 3) * 64;
	d = k * step / 64;
	return top ? 27 + d : BH - 27 - S - d;
}
static int at_view(int c, int p) { return c == view() ? p : nd_other(p); }      /* c's point by the view's numbers */
static int point_at(int x, int y)       /* the view's point there, 0 the edge, -1 none */
{
	x -= BX;
	y -= BY;
	if (x < 0 || y < 0 || x >= BW || y >= BH) return -1;
	if (x >= OFFX - 17 && y >= BH / 2) return 0;
	for (int p = 1; p < 25; p++) {
		int top, m = spot(p, &top);
		if (top == (y < BH / 2) && x >= m - 17 && x < m + 18) return p;
	}
	return -1;
}
static int die_to(int from, int to)     /* the die that takes the piece there (the mover's numbers), 0 none */
{
	int best = 0;
	for (int k = 0; k < G.nleft; k++) if (nd_can(&G, from, G.left[k]) == to && (!best || G.left[k] < best)) best = G.left[k];
	return best;
}
static void who_bar(mv_surface_t *s)
{
	mv_gradient(s, &(mv_rect_t){ 0, 0, CW, BAR }, TH(0xFFF8F9FBu, 0xFF2A3346u), TH(0xFFE8ECF2u, 0xFF222B3Du));
	rect(s, 0, BAR - 1, CW, 1, C_LINE);
	int on = phase == PH_PLAY && !net_err && !broken && !mismatch && (!net || NS.state == MG_PLAY);
	int tm = two_here() ? G.side == 0 : G.side == me, lit_a = on && tm, lit_b = on && !tm;
	int x = 12;
	x += mv_text(s, lit_a ? b13 : r13, x, 22, name_me(), -1, (mv_color_t)(lit_a ? C_ACC : C_TXT)) + 10;
	x += mv_text(s, r13, x, 22, T(15, "against"), -1, (mv_color_t)C_DIM) + 10;
	mv_text(s, lit_b ? b13 : r13, x, 22, name_opp(), -1, (mv_color_t)(lit_b ? C_ACC : C_TXT));
	int rx = CW - 12, tw;
	if (net) {
		const char *t = NS.net ? T(16, "no connection") : "karabas.uk";
		tw = mv_text_width(r12, t, -1);
		mv_text(s, r12, rx - tw, 22, t, -1, (mv_color_t)C_DIM);
		rect(s, rx - tw - 14, 13, 8, 8, NS.net ? 0xFFDC961Eu : C_GREEN);
		rx -= tw + 24;
	}
	const char *st;
	if (phase == PH_END) st = T(17, "Game over");
	else if (broken || mismatch) st = T(18, "Game broken");
	else if (net_err) st = T(19, "Game stopped");
	else if (net && NS.state == MG_WAIT) st = T(20, "Waiting");
	else if (two_here()) st = word(W_TURN, G.side);
	else st = tm ? T(23, "Your turn") : net ? T(24, "Their turn") : T(25, "Thinking…");
	int lit = lit_a || (two_here() && on);
	tw = mv_text_width(b13, st, -1);
	rect(s, rx - tw - 16, 6, tw + 16, 22, lit ? C_BADGE : C_BADGE2);
	frame(s, rx - tw - 16, 6, tw + 16, 22, lit ? C_ACC_L : C_LINE);
	mv_text(s, b13, rx - tw - 8, 22, st, -1, (mv_color_t)(lit ? C_ACC : C_TXT));
}
static void pieces(mv_surface_t *s, int c, int p)     /* c's pieces on its point p; the last one picked */
{
	int top, v = at_view(c, p), x = BX + spot(v, &top), n = G.p.n[c][p], y = 0;
	char t[4];
	for (int k = 0; k < n; k++) {
		y = BY + place(n, k, top);
		if (k == n - 1 && c == G.side && p == sel) rect(s, x - 18, y - 2, 36, 36, C_SEL);
		piece(s, x - S / 2, y, c, 0);
	}
	if (n > 5) {
		snprintf(t, sizeof t, "%d", n);
		ctext(s, b13, x, y + 21, t, c ? 0xFFF0F0ECu : 0xFF282828u);
	}
	/* where the other's last turn went */
	if (n && nsaid && said[nsaid - 1].side == c && phase == PH_PLAY)
		for (int k = 0; k < said[nsaid - 1].t.n; k++)
			if (said[nsaid - 1].t.from[k] - said[nsaid - 1].t.die[k] == p && n <= 5) rect(s, x - 3, y + S / 2 - 3, 7, 7, C_HIT);
}
static void board(mv_surface_t *s)
{
	char t[4];
	int top;
	frame(s, BX - 1, BY - 1, BW + 2, BH + 2, C_EDGE);
	if (wood) mv_copy(s, BX, BY, wood, 0);
	else rect(s, BX, BY, BW, BH, 0xFFB88A58u);
	for (int p = 1; p < 25; p++) {
		int x = spot(p, &top);
		snprintf(t, sizeof t, "%d", p);
		ctext(s, r12, BX + x, BY + (top ? 18 : BH - 9), t, set == 1 ? 0xFF5A645Au : 0xFFF0E2C8u);
	}
	for (int c = 0; c < 2; c++) for (int p = 1; p < 25; p++) if (G.p.n[c][p]) pieces(s, c, p);
	if (sel && can_move()) {
		int last = -1;
		for (int k = 0; k < G.nleft; k++) {
			int to = nd_can(&G, sel, G.left[k]);
			if (to < 0 || to == last) continue;
			last = to;
			int x = BX + spot(to ? at_view(G.side, to) : 0, &top), n = to ? G.p.n[G.side][to] : 0, y = BY + place(n + 1, n, top);
			piece(s, x - S / 2, y, G.side, 1);
			rect(s, x - 4, y + 12, 9, 9, C_GREEN);
		}
	}
	if (cur >= 0) {
		int x = BX + spot(cur, &top), y = BY + (top ? 24 : BH / 2 + 26);
		frame(s, x - 18, y, 36, 151, C_ACC);
		frame(s, x - 17, y + 1, 34, 149, C_ACC);
	}
	/* the dice: those of the turn, else the last turn's, spent */
	int c = G.side, a = G.dice[0], b = G.dice[1], left[4] = { 0 }, n;
	if (G.rolled) for (int k = 0; k < G.nleft; k++) left[k] = G.left[k];
	else if (nsaid) { c = said[nsaid - 1].side; a = said[nsaid - 1].a; b = said[nsaid - 1].b; }
	if (!a || (!G.rolled && !nsaid)) return;
	n = a == b ? 4 : 2;
	for (int k = 0; k < n; k++) {
		int v = k & 1 ? b : a, used = 1;
		for (int j = 0; j < 4 && used; j++) if (left[j] == v) { left[j] = 0; used = 0; }
		die(s, BX + (c == view() ? 385 : 122) - (n * 42 - 8) / 2 + k * 42, BY + BH / 2 - SD / 2, c, v, used);
	}
}
static void turn_text(const struct nd_turn *t, char *s, int size)       /* "24/13 6/off": a piece's steps together */
{
	int a[4], z[4], n = 0, p = 0;
	for (int k = 0; k < t->n; k++) {
		int from = t->from[k], to = from > t->die[k] ? from - t->die[k] : 0, j = 0;
		while (j < n && z[j] != from) j++;
		if (j == n) a[n++] = from;
		z[j] = to;
	}
	if (!n) snprintf(s, (size_t)size, "%s", T(30, "no move"));
	for (int j = 0; j < n && p < size - 8; j++) {
		if (z[j]) p += snprintf(s + p, (size_t)(size - p), "%s%d/%d", j ? " " : "", a[j], z[j]);
		else p += snprintf(s + p, (size_t)(size - p), "%s%d/%s", j ? " " : "", a[j], T(31, "off"));
	}
}
static void whose(mv_surface_t *s, int c, int y)        /* a side: its piece, its player, how many are off */
{
	char t[8];
	const char *nm = two_here() ? word(W_NAME, c) : c == me ? name_me() : name_opp();
	mini(s, PX + 1, y, c, 0);
	mv_text(s, r13, PX + 32, y + 16, nm, mv_text_fit(r13, nm, -1, PW - 64), (mv_color_t)C_TXT);
	snprintf(t, sizeof t, "%d", G.p.n[c][0]);
	mv_text(s, b13, PX + PW - 6 - mv_text_width(b13, t, -1), y + 16, t, -1, (mv_color_t)C_TXT);
}
static void list(mv_surface_t *s, int hh)   /* the turns, the last at the bottom */
{
	rect(s, PX, LY, PW, hh, C_WHITE);
	frame(s, PX, LY, PW, hh, C_LINE);
	int room = phase == PH_END ? (hh - 134) / 20 : (hh - 4) / 20;
	if (scroll > nsaid - room) scroll = nsaid - room;
	if (scroll < 0) scroll = 0;
	int top = nsaid - room - scroll;
	if (top < 0) top = 0;
	for (int k = 0; k < room && top + k < nsaid; k++) {
		int y = LY + 4 + 20 * k, i = top + k;
		char t[60];
		if (i == nsaid - 1) rect(s, PX + 1, y, PW - 2, 19, C_BADGE);
		mini(s, PX + 8, y + 3, said[i].side, 1);
		snprintf(t, sizeof t, "%d-%d", said[i].a, said[i].b);
		mv_text(s, b13, PX + 28, y + 14, t, -1, (mv_color_t)C_TXT);
		turn_text(&said[i].t, t, sizeof t);
		mv_text(s, r13, PX + 60, y + 14, t, mv_text_fit(r13, t, -1, PW - 64), (mv_color_t)C_TXT);
	}
}
static const char *pts_text(void) { return pts == 2 ? T(33, "A mars: 2 points") : T(32, "All the pieces are off: 1 point"); }
static const char *how_text(void)
{
	switch (how) {
	case E_OFF: return pts_text();
	case E_TIME: return T(36, "No move for 7 days");
	case E_FALSE: return T(9, "The game is not counted");
	}
	if (two_here()) return word(W_LEFT, winner ^ 1);
	return winner == me ? T(40, "The opponent gave up") : T(41, "You gave up");
}
static void end_panel(mv_surface_t *s)
{
	int y = LY + 152, cx = PX + PW / 2;
	rect(s, PX + 1, y, PW - 2, 131, TH(0xFFF6F8FCu, 0xFF1C2536u));
	rect(s, PX + 1, y, PW - 2, 1, C_LINE);
	const char *hd = how == E_FALSE ? T(8, "Not an honest game") : two_here() ? word(W_WON, winner) : winner == me ? T(42, "You won!") : T(43, "You lost");
	ctext(s, b18, cx, y + 40, hd, C_TXT);
	ctext(s, r13, cx, y + 66, how_text(), C_DIM);
	char t[80];
	t[0] = 0;
	if (net) {
		struct vs *v = NS.opp_id[0] ? score_of(NS.opp_id, 0) : 0;
		if (v) snprintf(t, sizeof t, T(47, "Score with the opponent: %d : %d"), v->v[2], v->v[3]);
	} else if (opp == OPP_AI) snprintf(t, sizeof t, T(48, "Against the computer: %d : %d"), ai_v[level][2], ai_v[level][3]);
	ctext(s, r12, cx, y + 90, t, C_DIM);
	if (net && NS.next[0]) ctext(s, b13, cx, y + 116, T(49, "Offers a rematch"), C_GREEN);
}
static void status_text(char *t, int size)
{
	static const struct mv_tstr lv[3] = { TS(60, "easy"), TS(61, "normal"), TS(62, "strong") };
	int on = phase == PH_PLAY, p;
	if (on && broken) { snprintf(t, (size_t)size, "%s", T(65, "The opponent sent a wrong move: the game cannot go on (Game: Give up)")); return; }
	if (mismatch) { snprintf(t, (size_t)size, "%s", T(66, "The server's end of the game does not follow from the moves: not counted")); return; }
	if (on && net_err) { snprintf(t, (size_t)size, T(67, "The server refused the move (%s): the game cannot go on (Game: Give up)"), err_why); return; }
	if (on && why) { snprintf(t, (size_t)size, "%s", why == 2 ? T(69, "One piece a turn goes off the head") : T(68, "This piece cannot go with these dice")); return; }
	if (can_done() && !G.t.n) { snprintf(t, (size_t)size, T(70, "%d-%d: nothing can go, press Done"), G.dice[0], G.dice[1]); return; }
	if (net) p = snprintf(t, (size_t)size, T(71, "Game %s · %s"), code, name_opp());
	else if (two_here()) p = snprintf(t, (size_t)size, "%s", T(72, "Two players at this computer"));
	else p = snprintf(t, (size_t)size, T(73, "Against: computer (%s)"), TT(lv[level]));
	if (p >= size) return;
	if (net && NS.state == MG_WAIT) snprintf(t + p, (size_t)(size - p), "%s", T(74, " · waiting for the opponent"));
	else if (!on) snprintf(t + p, (size_t)(size - p), " · %s", how_text());
	else {
		p += snprintf(t + p, (size_t)(size - p), T(75, " · move %ld · %s"), (long)(G.turns / 2 + 1), word(W_SMALL, G.side));
		if (G.rolled && p < size) snprintf(t + p, (size_t)(size - p), T(76, " · dice %d-%d"), G.dice[0], G.dice[1]);
	}
}
static void redraw(void)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	/* before anything is painted: hiding one draws the others, those still to be hidden too */
	if (u) {
		mv_ui_show(u, e_go, phase != PH_END);
		mv_ui_show(u, e_b2, phase == PH_END);
	}
	set_load();
	uint64_t t0 = now_us();
	rect(s, 0, BAR, CW, CH - STATUS - BAR, C_PAGE);
	who_bar(s);
	board(s);
	whose(s, view() ^ 1, PY);
	whose(s, view(), PY + 318);
	list(s, 284);
	if (phase == PH_END) end_panel(s);
	char t[240];
	status_text(t, sizeof t);
	rect(s, 0, CH - STATUS, CW, STATUS, C_PAGE);
	rect(s, 0, CH - STATUS, CW, 1, C_SEP);
	mv_text(s, r12, 8, CH - STATUS + 16, t, mv_text_fit(r12, t, -1, CW - 16), (mv_color_t)C_STAT);
	if (u) {
		int end = phase == PH_END;
		mv_ui_text(u, e_b1, end ? (net ? T(56, "Rematch") : T(57, "Again")) : T(54, "Undo"));
		mv_ui_text(u, e_go, G.rolled ? T(55, "Done") : T(53, "Throw"));
		mv_ui_text(u, e_b2, net ? T(58, "My games") : T(59, "New…"));
		mv_ui_enable(u, e_b1, end || can_undo());
		mv_ui_enable(u, e_go, can_roll() || can_done());
		mv_ui_draw(u);
	}
	mv_win_update(w, 0);
	int ms = (int)((now_us() - t0) / 1000);
	if (ms > draw_ms) draw_ms = ms;
}

/* ---------------------------------------------------------------- the game */
static void sfx(int what)               /* 0 won, 1 lost */
{
	static const uint8_t b[2] = { MV_BEEP_INFO, MV_BEEP_ERROR };
	if (sound && !fast) mv_beep(b[what]);
}
static void ended(int h, int win, int points)
{
	if (phase != PH_PLAY) return;
	phase = PH_END;
	how = h;
	winner = win;
	pts = points;
	sel = scroll = why = 0;
	cur = -1;
	sfx(two_here() || winner == me || winner < 0 ? 0 : 1);
	if (!net) count_end();
}
static int lost_pts(int c)              /* c gives up (or lets the time go): a mars when it would surely be one */
{
	return !G.p.n[c][0] && G.p.n[c ^ 1][0] ? 2 : 1;
}
static void turn_end(void)              /* the turn made in G is over: into the list; the end seen */
{
	int win, p = nd_over(&G, &win);
	if (nsaid == MAXT) { memmove(said, said + 1, sizeof said[0] * (MAXT - 1)); nsaid--; }
	said[nsaid].side = (uint8_t)G.side;
	said[nsaid].a = (uint8_t)G.dice[0];
	said[nsaid].b = (uint8_t)G.dice[1];
	said[nsaid++].t = G.t;
	nd_end(&G);
	sel = scroll = why = 0;
	if (p) ended(E_OFF, win, p);
}
static int one_die(void)                /* a die thrown here */
{
	if (start_dice && *start_dice >= '1' && *start_dice <= '6') { int v = *start_dice++ - '0'; if (*start_dice == '.') start_dice++; return v; }
	return (int)(rnd() % 6) + 1;
}
static void throw_dice(void)
{
	int a = one_die(), b = one_die();
	nd_roll(&G, a, b);
	sel = why = 0;
}
static int32_t think(void *arg)
{
	(void)arg;
	if (!nd_think(&A, &ask, &ans)) ans.t.n = 99;
	__atomic_store_n(&ai_done, 1, __ATOMIC_SEQ_CST);
	return 0;
}
static void ai_quit(void)               /* the search given up, its task gone */
{
	if (!thinking()) return;
	__atomic_store_n(&ai_stop, 1, __ATOMIC_SEQ_CST);
	mv_task_wait(ai_task, 0, MV_FOREVER);
	ai_task = 0;
}
static void ai_made(void)               /* its answer played */
{
	if (ans.t.n > 4) return;
	for (int k = 0; k < ans.t.n; k++) nd_step(&G, ans.t.from[k], ans.t.die[k]);
	turn_end();
}
static void ai_start(void)
{
	static const struct { uint32_t budget; int noise; } L[3] = ND_LEVELS;
	if (net || opp != OPP_AI || phase != PH_PLAY || G.side == me || thinking()) return;
	if (!G.rolled) throw_dice();
	A = G;
	ask = (struct nd_ask){ L[level].budget, L[level].noise, rnd() | 1, &ai_stop, mem };
	ai_stop = ai_done = 0;
	ai_t0 = now_us();
	struct mv_spawn sp = { sizeof sp, think, 0, 16384, -1, { 0, 0, 0 }, "nardy engine" };
	ai_task = mv_task_spawn(&sp);
	if (ai_task > 0) return;
	ai_task = 0;                        /* no memory for a task: here */
	think(0);
	ai_made();
}
static int ai_tick(void)                /* 1: its turn made */
{
	if (!thinking() || !__atomic_load_n(&ai_done, __ATOMIC_SEQ_CST)) return 0;
	uint64_t t = now_us() - ai_t0;
	if (!fast && t < 900000) return 0;  /* the dice seen first */
	mv_task_wait(ai_task, 0, MV_FOREVER);
	ai_task = 0;
	if ((int)(t / 1000) > ai_ms) ai_ms = (int)(t / 1000);
	ai_made();
	return 1;
}
static void game_reset(void)
{
	ai_quit();
	cur = winner = -1;
	sel = scroll = why = nsaid = how = pts = 0;
	inflight = net_err = mismatch = broken = counted = 0;
	phase = PH_PLAY;
	if (!start_fen || !nd_fen(&G, start_fen)) nd_start(&G);
}
static void new_local(void)
{
	if (opp > OPP_HERE) opp = OPP_AI;   /* a net choice that failed: the computer */
	game_reset();
	net = 0;
	code[0] = opp_name[0] = 0;
	me = opp == OPP_HERE ? 0 : color == 2 ? (int)(rnd() & 1) : color;
	ai_start();
}

/* the net game: the log is the game */
static void net_apply(void)
{
	int32_t n = mn_moves();
	while (applied < n) {
		int sd, a, b;
		const char *x = mn_move(applied, &sd);
		if (!x) break;
		applied++;
		int col = sd == side ? me : me ^ 1;
		char t[60], r[16];
		snprintf(t, sizeof t, "%s", x);
		if (sd == side) inflight = 0;   /* my write came back (one at a time: this one) */
		if (phase != PH_PLAY) { broken = sd != side; continue; }
		if (!strcmp(t, "resign")) { ended(E_RESIGN, col ^ 1, lost_pts(col)); continue; }
		if (!strcmp(t, "timeout")) { ended(E_TIME, col ^ 1, lost_pts(col)); continue; }
		if (broken) continue;           /* only «Сдаться» goes on */
		if (col != G.side) { broken = 1; continue; }
		if (!strncmp(t, "roll ", 5)) {  /* the server's own event: two dice of six faces, once a turn */
			if (G.rolled || sscanf(t, "roll 6 %1d.%1d", &a, &b) != 2 || a < 1 || a > 6 || b < 1 || b > 6) { broken = 1; continue; }
			snprintf(r, sizeof r, "roll 6 %d.%d", a, b);
			if (strcmp(r, t)) { broken = 1; continue; }
			nd_roll(&G, a, b);
			sel = why = 0;
			continue;
		}
		while (nd_undo(&G)) ;           /* (mine: the steps shown already) */
		if (!nd_parse(&G, t)) { broken = 1; continue; }
		turn_end();
	}
}
static void net_write(const char *t, int next, int e)   /* next: the colour to move, -1 nobody; e: the winner's colour, -1 a draw, -2 no end */
{
	char ww[2] = "-", ee[2] = "";
	if (next >= 0) ww[0] = (char)('0' + (next == me ? side : side ^ 1));
	if (e == -1) ee[0] = 'd';
	if (e >= 0) ee[0] = (char)('0' + (e == me ? side : side ^ 1));
	ee[1] = 0;
	if (mn_write(t, ww, ee)) { inflight = 1; wrote_at = now_us(); }
}
static void net_tick(void)
{
	if (!net) return;
	uint64_t t = now_us();
	static uint64_t kicked;             /* 10 s after my move: polled every 0.8 s (an opponent online answers at once) */
	if (wrote_at && t - wrote_at < 10000000 && t - kicked > 800000) { kicked = t; mn_kick(); }
	mn_status(&NS);
	if (NS.opp[0]) mg_nick(opp_name, NS.opp);
	if (NS.dropped != dropped_seen) {
		dropped_seen = NS.dropped;
		inflight = 0;
		if (strcmp(NS.why, "stale")) { net_err = 1; snprintf(err_why, sizeof err_why, "%s", NS.why); }   /* not again: shown */
	}
	net_apply();
	if (NS.state == MG_END && applied == mn_moves() && !NS.writing) {
		char r = phase != PH_END ? 0 : winner < 0 ? 'd' : (char)('0' + (winner == me ? side : side ^ 1));
		mismatch = r == 0 || (NS.res && NS.res != r) || how == E_FALSE;
		if (r == 0) ended(E_FALSE, -1, 0);     /* an end the moves do not give: the game is over, not counted */
		if (!mismatch && !broken) count_end();
	}
}
static int rules_of(const char *s)      /* "long,black": the inviter's colour; -1 not such */
{
	return !strcmp(s, "long,white") ? 0 : !strcmp(s, "long,black") ? 1 : -1;
}
static void net_begin(int sd, const char *rl, int how_)
{
	game_reset();
	net = 1;
	opp = how_ == GU_INVITE ? OPP_INVITE : how_ == GU_JOIN ? OPP_JOIN : OPP_RESUME;
	applied = 0;
	mn_status(&NS);
	dropped_seen = NS.dropped;
	snprintf(code, sizeof code, "%s", NS.code);
	side = sd;
	me = (rules_of(rl) == 1) ^ sd;      /* the rules' colour: the inviter's */
	opp_name[0] = 0;
	for (int k = 0; k < 12; k++) if (!strcmp(done_codes[k], code)) counted = 1;
	mn_open(1);
	net_apply();
	redraw();
	dump();
}
static int net_idle(void)               /* nothing of mine on its way to the server */
{
	if (net) net_tick();
	return !net || (!inflight && !NS.writing);
}
static void net_flush(void)             /* my last move taken before the game is left */
{
	for (int k = 0; k < 80 && !net_idle(); k++) mv_sleep_us(100000);
}
static void net_quit_game(void)
{
	if (!net) return;
	net_flush();
	mn_leave();
	net = 0;
}

static void go(void)                    /* «Бросить» / «Готово» */
{
	if (can_roll()) {
		if (!net) { throw_dice(); return; }
		char ww[2] = { (char)('0' + side), 0 };
		if (mn_roll(2, 6, ww)) { inflight = 1; wrote_at = now_us(); }
		return;
	}
	if (!can_done()) return;
	if (!net) { turn_end(); ai_start(); return; }
	char t[ND_TEXT];
	int win, p = nd_over(&G, &win);
	nd_text(&G.t, t);
	sel = why = 0;
	net_write(t, p ? -1 : me ^ 1, p ? win : -2);
}
static void undo(void) { if (can_undo() && nd_undo(&G)) sel = why = 0; }
static void pick(int v)                 /* a click on the view's point (0 the edge), or Space on it */
{
	if (!can_move() || !G.rolled || v < 0) return;
	int c = G.side, p = v ? at_view(c, v) : 0, d;           /* (the two numberings turn into each other the same way) */
	why = 0;
	if (sel && (d = die_to(sel, p))) {
		nd_step(&G, sel, d);
		sel = 0;
		for (int k = 0; p && k < G.nleft; k++) if (nd_can(&G, p, G.left[k]) >= 0) sel = p;      /* the same piece may go on */
		return;
	}
	if (p && p != sel && G.p.n[c][p]) {
		int any = 0;
		for (int k = 0; k < G.nleft; k++) any |= nd_can(&G, p, G.left[k]) >= 0;
		sel = any ? p : 0;
		if (!any && G.need) why = p == 24 && !G.head ? 2 : 1;
		return;
	}
	sel = 0;
}
static void resign(void)
{
	if (phase != PH_PLAY) return;
	if (net) { if (!inflight && NS.state == MG_PLAY) net_write("resign", -1, me ^ 1); return; }
	ai_quit();
	int c = two_here() ? G.side : me;
	while (nd_undo(&G)) ;
	ended(E_RESIGN, c ^ 1, lost_pts(c));
}
static void copy_moves(void)
{
	static char o[MAXT * 64];
	int p = 0;
	for (int i = 0; i < nsaid && p < (int)sizeof o - 100; i++) {
		char t[60];
		turn_text(&said[i].t, t, sizeof t);
		p += snprintf(o + p, sizeof o - (size_t)p, "%d. %s %d-%d: %s\n", i / 2 + 1, word(W_SMALL, said[i].side), said[i].a, said[i].b, t);
	}
	if (p) mv_clip_put("text/plain;charset=utf-8", o, (uint32_t)p);
}

/* ---------------------------------------------------------------- the shared net dialogs' hooks (gameui.h) */
static int rules_ok(const char *s) { return rules_of(s) >= 0; }
static const char *net_rules(int c) { return c ? "long,black" : "long,white"; }
static void peek_line(char *t, int size, const char *rl, const char *by)
{
	snprintf(t, (size_t)size, rules_of(rl) == 1 ? T(78, "Nardy, you play white · invited by %s") : T(77, "Nardy, you play black · invited by %s"), by);
}
static const struct gu_game GAME = { "nardy", "NARDY", rules_ok, peek_line, net_begin, new_local, net_tick, 0, cfg_write, net_idle };

/* «Новая игра» (A) */
static mv_ui_t *na_u;
static int32_t na_r[4], na_lv, na_nick, na_col;
static void na_on(const struct mv_ui_act *a)
{
	for (int k = 0; k < 4; k++)
		if (a->id == na_r[k] && a->what == MV_UI_CHANGE && a->value) {
			mv_ui_enable(na_u, na_lv, k == OPP_AI);
			mv_ui_enable(na_u, na_nick, k >= OPP_INVITE);
			mv_ui_enable(na_u, na_col, k == OPP_AI || k == OPP_INVITE);
		}
}
static void invite(const char *prev) { gu_invite(net_rules(color == 2 ? (int)(rnd() & 1) : color), 0, prev); }
static void new_dialog(void)
{
	enum { DW = 400, DH = 296 };
	mv_ui_t *du;
	mv_win_t *d = gu_dlg_open(T(100, "New game"), DW, DH, &du);
	if (!d) return;
	na_u = du;
	gu_add(du, MV_UI_LABEL, 0, 20, 20, 200, 16, T(101, "Opponent"), 0, 0);
	static const struct mv_tstr rn[4] = { TS(102, "Computer"), TS(103, "A person at this computer"), TS(104, "Over the net: invite by a code"),
		TS(105, "Over the net: join by a friend's code") };
	for (int k = 0; k < 4; k++) na_r[k] = gu_add(du, MV_UI_RADIO, 0, 20, 40 + 32 * k, 340, 0, TT(rn[k]), choice == k, 1);
	gu_add(du, MV_UI_LABEL, 0, 160, 44, 60, 16, T(106, "level"), 0, 0);
	na_lv = gu_add(du, MV_UI_DROP, choice == OPP_AI ? 0 : MV_UI_OFF, 220, 38, 150, 0, 0, level, 0);
	const char *lv[3] = { T(107, "Easy"), T(108, "Normal"), T(109, "Strong") };
	mv_ui_items(du, na_lv, lv, 3);
	gu_add(du, MV_UI_LABEL, 0, 44, 176, 120, 16, T(110, "Your name online:"), 0, 0);
	struct mv_ui_item f = { sizeof f, MV_UI_FIELD, choice >= OPP_INVITE ? 0 : MV_UI_OFF, 160, 170, 210, 0, 0, 0, 0, gu_nick, T(111, "a name"), 0, 40, 0, 0 };
	na_nick = mv_ui_add(du, &f);
	gu_add(du, MV_UI_LABEL, 0, 20, 216, 120, 16, T(112, "I play"), 0, 0);
	na_col = gu_add(du, MV_UI_DROP, choice == OPP_AI || choice == OPP_INVITE ? 0 : MV_UI_OFF, 160, 210, 210, 0, 0, color, 0);
	const char *cl[3] = { T(113, "White (the first move)"), T(114, "Black"), T(115, "By chance") };
	mv_ui_items(du, na_col, cl, 3);
	int32_t cancel = gu_add(du, MV_UI_BUTTON, MV_UI_CANCEL, DW - 214, DH - 40, 96, 0, T(116, "Cancel"), 0, 0);
	int32_t ok = gu_add(du, MV_UI_BUTTON, MV_UI_DEFAULT, DW - 110, DH - 40, 96, 0, T(117, "Play"), 0, 0);
	mv_ui_draw(du);
	mv_win_update(d, 0);
	int go = gu_dialog_loop(d, du, ok, cancel, -1, 0, na_on);
	if (go) {
		for (int k = 0; k < 4; k++) if (mv_ui_get(du, na_r[k])) choice = k;
		int v = mv_ui_get(du, na_lv);
		if (v >= 0 && v <= 2 && v != level && choice == OPP_AI) { ai_quit(); level = v; }
		v = mv_ui_get(du, na_col);
		if (v >= 0 && v <= 2) color = v;
		char nk[MG_NICK * 2];
		mv_ui_text_get(du, na_nick, nk, sizeof nk);
		if (nk[0]) mg_nick(gu_nick, nk);
	}
	mv_ui_free(du);
	na_u = 0;
	mv_win_close(d);
	if (!go) { redraw(); return; }
	cfg_write();
	if (choice == OPP_INVITE) invite(0);
	else if (choice == OPP_JOIN) gu_join(0);
	else { net_quit_game(); opp = choice; new_local(); }
	redraw();
	dump();
}
static void again(void)                 /* the end's first button: a rematch over the net with the colours changed, another game here */
{
	if (!net) { new_local(); return; }
	char prev[8];
	snprintf(prev, sizeof prev, "%s", code);
	gu_invite(net_rules(!me), 0, prev);
}
static void about(void)
{
	enum { DW = 400, DH = 162 };
	mv_ui_t *du;
	mv_win_t *d = gu_dlg_open(T(120, "About"), DW, DH, &du);
	if (!d) return;
	mv_surface_t *ic = mv_surface_new(48, 48, MV_FMT_ARGB4444, MV_SURF_CLEAR), *s = mv_win_surface(d);
	int32_t ok = gu_add(du, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_CANCEL, DW - 96, DH - 40, 80, 0, "OK", 0, 0);
	mv_ui_draw(du);
	if (s) {
		if (ic) { mv_put(ic, 0, 0, icon48, 48, 48, 96, MV_FMT_ARGB4444); mv_blend(s, 16, 16, ic, 0); }
		mv_text(s, b13, 80, 34, T(0, "Nardy"), -1, (mv_color_t)C_TXT);
		mv_text(s, r13, 80, 54, T(121, "With the computer, together or over the net"), -1, (mv_color_t)C_DIM);
		mv_text(s, r13, 80, 72, T(122, "Long backgammon: once round, nobody is hit"), -1, (mv_color_t)C_DIM);
		mv_text(s, r13, 80, 90, T(123, "The boards, pieces and dice: PlayStrategy"), -1, (mv_color_t)C_DIM);
		mv_text(s, r13, 80, 108, "Malvina, 2026", -1, (mv_color_t)C_DIM);
		mv_win_update(d, 0);
	}
	gu_dialog_loop(d, du, ok, -1, -1, 0, 0);
	if (ic) mv_surface_free(ic);
	mv_ui_free(du);
	mv_win_close(d);
}

/* «Рекорды», as the Durak's: against the computer by level, over the net by opponent (the latest first) */
static int reset_ask(void)
{
	mv_ui_t *du;
	mv_win_t *d = gu_dlg_open(T(139, "Reset the records"), 400, 120, &du);
	if (!d) return 0;
	int32_t cancel = gu_add(du, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_CANCEL, 400 - 214, 120 - 40, 96, 0, T(116, "Cancel"), 0, 0);
	int32_t ok = gu_add(du, MV_UI_BUTTON, 0, 400 - 110, 120 - 40, 96, 0, T(140, "Reset"), 0, 0);
	mv_ui_draw(du);
	mv_surface_t *s = mv_win_surface(d);
	if (s) { mv_text(s, r13, 20, 34, T(141, "Clear the score with the computer and the opponents?"), -1, (mv_color_t)C_TXT); mv_win_update(d, 0); }
	int yes = 0;
	gu_dialog_loop(d, du, cancel, -1, ok, &yes, 0);   /* (Enter: «Отмена») */
	mv_ui_free(du);
	mv_win_close(d);
	return yes;
}
static void pairs(mv_surface_t *s, int y, const int *v)
{
	char t[40];
	snprintf(t, sizeof t, "%d : %d", v[0], v[1]);
	mv_text(s, r13, 190, y, t, -1, (mv_color_t)C_TXT);
	snprintf(t, sizeof t, "%d : %d", v[2], v[3]);
	mv_text(s, r13, 320, y, t, -1, (mv_color_t)C_TXT);
}
static void records(void)
{
	for (;;) {
		enum { DW = 440, NROWS = 6 };
		int rows = nscore < 1 ? 1 : nscore > NROWS ? NROWS : nscore, DH = 159 + 22 * rows + 44;
		mv_ui_t *du;
		mv_win_t *d = gu_dlg_open(T(130, "Records"), DW, DH, &du);
		if (!d) return;
		int32_t reset = gu_add(du, MV_UI_BUTTON, 0, 20, DH - 40, 120, 0, T(131, "Reset…"), 0, 0);
		int32_t ok = gu_add(du, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_CANCEL, DW - 110, DH - 40, 96, 0, T(132, "Close"), 0, 0);
		mv_ui_draw(du);
		mv_surface_t *s = mv_win_surface(d);
		if (s) {
			mv_text(s, b13, 20, 25, T(133, "The computer"), -1, (mv_color_t)C_TXT);
			mv_text(s, r12, 190, 25, T(137, "games won : lost"), -1, (mv_color_t)C_DIM);
			mv_text(s, r12, 320, 25, T(138, "points"), -1, (mv_color_t)C_DIM);
			static const struct mv_tstr lv[3] = { TS(107, "Easy"), TS(108, "Normal"), TS(109, "Strong") };
			for (int k = 0; k < 3; k++) {
				mv_text(s, r13, 30, 49 + 22 * k, TT(lv[k]), -1, (mv_color_t)C_TXT);
				pairs(s, 49 + 22 * k, ai_v[k]);
			}
			mv_text(s, b13, 20, 135, T(135, "Over the net"), -1, (mv_color_t)C_TXT);
			if (!nscore) mv_text(s, r13, 30, 159, T(136, "No net games yet"), -1, (mv_color_t)C_DIM);
			for (int k = 0; k < rows && k < nscore; k++) {
				const struct vs *v = &score[nscore - 1 - k];
				const char *nm = v->name[0] ? v->name : T(13, "The opponent");
				mv_text(s, r13, 30, 159 + 22 * k, nm, mv_text_fit(r13, nm, -1, 154), (mv_color_t)C_TXT);
				pairs(s, 159 + 22 * k, v->v);
			}
			mv_win_update(d, 0);
		}
		int rs = 0;
		gu_dialog_loop(d, du, ok, -1, reset, &rs, 0);
		mv_ui_free(du);
		mv_win_close(d);
		if (!rs || !reset_ask()) return;
		memset(ai_v, 0, sizeof ai_v);
		nscore = 0;
		cfg_write();
	}
}

/* ---------------------------------------------------------------- the menu */
enum { M_NEW = 1001, M_INVITE, M_JOIN, M_GAMES, M_RECORDS, M_UNDO, M_RESIGN, M_SOUND, M_SET, M_SET2, M_SET3, M_COPY, M_CLOSE, M_ABOUT,
	M_SEP = 1090 };
static struct mv_menu_item menu[26];
static int nmenu;
static void item(const char *t, uint32_t id, uint16_t fl, uint8_t lv, uint32_t k, uint32_t mods)
{
	menu[nmenu++] = (struct mv_menu_item){ t, id, fl, lv, 0, k, mods, 0, 0 };
}
static void menu_set(void)
{
	nmenu = 0;
	item(T(80, "Game"), 1, 0, 0, 0, 0);
	item(T(81, "New…"), M_NEW, 0, 1, 0x3B, 0);                      /* F2 */
	item(T(82, "Invite over the net…"), M_INVITE, 0, 1, 0, 0);
	item(T(83, "Join by code…"), M_JOIN, 0, 1, 0, 0);
	item(T(84, "My games…"), M_GAMES, 0, 1, 0x3E, 0);               /* F5 */
	item(T(85, "Records…"), M_RECORDS, 0, 1, 0, 0);
	item("", M_SEP, MV_MENU_SEP, 1, 0, 0);
	item(T(54, "Undo"), M_UNDO, 0, 1, 0x1D, MV_MOD_CTRL);
	item(T(90, "Give up"), M_RESIGN, 0, 1, 0, 0);
	item("", M_SEP + 1, MV_MENU_SEP, 1, 0, 0);
	item(T(89, "Sound"), M_SOUND, 0, 1, 0, 0);
	item("", M_SEP + 2, MV_MENU_SEP, 1, 0, 0);
	item(T(91, "Classic"), M_SET, 0, 1, 0, 0);
	item(T(92, "Modern"), M_SET2, 0, 1, 0, 0);
	item(T(93, "Wooden"), M_SET3, 0, 1, 0, 0);
	item("", M_SEP + 3, MV_MENU_SEP, 1, 0, 0);
	item(T(94, "Copy the moves"), M_COPY, 0, 1, 0x06, MV_MOD_CTRL);
	item(T(95, "Close"), M_CLOSE, 0, 1, 0x1A, MV_MOD_CTRL);
	item(T(96, "Help"), 2, 0, 0, 0, 0);
	item(T(120, "About"), M_ABOUT, 0, 1, 0, 0);
	mv_win_menu(w, menu, (uint32_t)nmenu);
}
static void menu_marks(void)
{
	mv_win_menu_state(w, M_SOUND, sound ? MV_MENU_CHECKED : 0);
	for (int k = 0; k < 3; k++) mv_win_menu_state(w, (uint32_t)(M_SET + k), set == k ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_UNDO, can_undo() ? 0 : MV_MENU_OFF);
	mv_win_menu_state(w, M_RESIGN, phase == PH_PLAY ? 0 : MV_MENU_OFF);
	mv_win_menu_state(w, M_COPY, nsaid ? 0 : MV_MENU_OFF);
}

/* ---------------------------------------------------------------- input */
static void on_key(const struct mv_event *e)
{
	if (e->key == 0x29) { cur = -1; sel = why = 0; return; }        /* Esc */
	if (e->key == 0x2A) { undo(); return; }         /* Backspace */
	if (e->key == 0x28 || e->key == 0x58) { go(); return; }         /* Enter */
	if (e->key == 0x2C && cur >= 0) { pick(cur); return; }          /* Space */
	if (e->key < 0x4F || e->key > 0x52) return;
	if (cur < 0) { cur = sel ? at_view(G.side, sel) : 24; return; }
	if (e->key > 0x50) { if (cur) cur = 25 - cur; return; }         /* Down, Up: the other row */
	int right = e->key == 0x4F;
	if (cur > 12) cur += right ? cur < 24 : -(cur > 13);
	else cur += right ? -(cur > 0) : cur < 12;
}
static void title(void)
{
	static char t[120], shown[120];
	if (net && opp_name[0]) snprintf(t, sizeof t, "%s — %s", T(0, "Nardy"), opp_name);
	else snprintf(t, sizeof t, "%s", T(0, "Nardy"));
	if (strcmp(t, shown)) { snprintf(shown, sizeof shown, "%s", t); mv_win_title(w, t); }
}
static void ui_place(void)
{
	if (!(u = mv_ui_new(w))) return;
	gu_add(u, MV_UI_OWN, 0, 0, 0, CW, CH, 0, 0, 0);       /* the board, the panel: drawn here, kept by mv_ui_draw */
	e_b1 = gu_add(u, MV_UI_BUTTON, 0, PX, PY + 354, 100, 0, T(54, "Undo"), 0, 0);
	e_go = gu_add(u, MV_UI_BUTTON, MV_UI_DEFAULT, PX + 106, PY + 354, 100, 0, T(53, "Throw"), 0, 0);
	e_b2 = gu_add(u, MV_UI_BUTTON, MV_UI_HIDDEN, PX + 106, PY + 354, 100, 0, T(59, "New…"), 0, 0);
}
static uint32_t sig(void)               /* what the net task changed: redraw when it differs */
{
	return (uint32_t)applied * 131u + (uint32_t)NS.state * 17u + (uint32_t)(NS.net != 0) * 7u + (uint32_t)inflight * 3u +
	       (uint32_t)(unsigned char)opp_name[0] * 1009u + (uint32_t)phase * 5u + (uint32_t)counted * 11u +
	       (uint32_t)(unsigned char)NS.next[0] * 13u + (uint32_t)net_err * 19u + (uint32_t)mismatch * 23u + (uint32_t)broken * 29u;
}
static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&r12, 0, 12, 0);
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
	th_font(&b18, 0, 18, MV_FONT_BOLD);
	th_font(&b24, 0, 24, MV_FONT_BOLD);
}
int main(int argc, char **argv)
{
	l10n_cat = mv_cat_open("nardy");
	const char *v;
	uint32_t seed = (uint32_t)mv_time_us();
	if ((v = mv_getenv("NARDY_SEED"))) seed = (uint32_t)strtoul(v, 0, 10);
	else { uint8_t e[4]; mv_entropy(e, 4); seed ^= (uint32_t)e[0] << 24 | (uint32_t)e[1] << 16 | (uint32_t)e[2] << 8 | e[3]; }
	rng = seed ? seed : 1;
	gu_server = (v = mv_getenv("NARDY_SERVER")) ? v : MG_BASE;
	dump_file = mv_getenv("NARDY_DUMP");
	start_fen = mv_getenv("NARDY_FEN");
	start_dice = mv_getenv("NARDY_DICE");
	fast = mv_getenv("NARDY_FAST") != 0;
	cfg_read();
	th_take();
	fonts();
	struct mv_win_new n = { sizeof n, T(0, "Nardy"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	if (!(w = mv_win_open(&n))) return 1;
	menu_set();
	ui_place();
	gu_init(&GAME, u);
	gu_r12 = r12; gu_r13 = r13; gu_b24 = b24;
	gu_fast = fast;
	opp = choice == OPP_HERE ? OPP_HERE : OPP_AI;
	new_local();
	if (argc == 3 && !strcmp(argv[1], "--open")) { redraw(); gu_open(argv[2]); }   /* «Мои партии» of another game */
	menu_marks();
	redraw();
	dump();
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	int quit = 0;
	uint32_t last_sig = 0;
	while (!quit) {
		uint32_t to = u ? (uint32_t)mv_ui_timeout(u) : MV_FOREVER;
		if ((net || dump_owed) && to > 100000) to = 100000;
		if (thinking() && to > 50000) to = 50000;
		int got = mv_event(&e, to) == 1, dirty = ai_tick();
		if (th_new()) { fonts(); gu_r12 = r12; gu_r13 = r13; gu_b24 = b24; dirty = 1; }
		if (net) {
			net_tick();
			uint32_t sg = sig();
			if (sg != last_sig) { last_sig = sg; dirty = 1; }
		}
		if (got && e.win == w && u && mv_ui_event(u, &e, &a) == 1) {
			if (a.what == MV_UI_PRESS) {
				if (a.id == e_b1) { if (phase == PH_END) again(); else undo(); }
				else if (a.id == e_go) go();
				else if (a.id == e_b2) { if (net) gu_my_games(); else new_dialog(); }
			}
			dirty = 1;
			got = 0;
		}
		if (got && e.win == w) {
			switch (e.type) {
			case MV_EV_CLOSE: quit = 1; break;
			case MV_EV_RESIZE: dirty = 1; break;
			case MV_EV_FOCUS_IN: if (net) { mn_open(1); mn_kick(); } break;
			case MV_EV_FOCUS_OUT: if (net) mn_open(0); break;
			case MV_EV_MENU:
				switch (e.key) {
				case M_NEW: new_dialog(); break;
				case M_INVITE: choice = OPP_INVITE; cfg_write(); invite(0); break;
				case M_JOIN: gu_join(0); break;
				case M_GAMES: gu_my_games(); break;
				case M_RECORDS: records(); break;
				case M_UNDO: undo(); break;
				case M_RESIGN: resign(); break;
				case M_SOUND: sound = !sound; cfg_write(); break;
				case M_SET: case M_SET2: case M_SET3: set = (int)(e.key - M_SET); cfg_write(); break;
				case M_COPY: copy_moves(); break;
				case M_CLOSE: quit = 1; break;
				case M_ABOUT: about(); break;
				}
				dirty = 1;
				break;
			case MV_EV_KEY_DOWN: on_key(&e); dirty = 1; break;
			case MV_EV_WHEEL: scroll += e.dy; dirty = 1; break;
			case MV_EV_BUTTON_DOWN: if (e.button == 1) { cur = -1; pick(point_at(e.x, e.y)); dirty = 1; } break;
			}
		}
		ai_start();                     /* (its turn and no search: one given up for a dialog then cancelled) */
		if (dirty) { menu_marks(); title(); redraw(); dump(); }
		else if (dump_owed) dump();
	}
	ai_quit();
	cfg_write();
	net_flush();
	gu_stop();
	if (u) mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
