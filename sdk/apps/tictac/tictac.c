/* Malvina OS: /disk/Programs/Games/TicTac.mvx, «Крестики-нолики» (О21.9, the approved sketch docs/sketches/o21-tictac.png):
 * three kinds of rules (ttcore.c): 3 x 3, vanishing marks, nine fields; against the computer (Лёгкий / Обычный /
 * Сильный: ttai.c in a task of its own, the window never waits), two players at this computer, or over the net through
 * karabas.uk (MG1: apps/games; both machines check every move). The window is that of Gomoku (apps/gomoku/gomoku.c), the
 * marks KDE Bovo's on squared paper (/disk/System/Games/tictac.set, tools/mkttset.py). A move: a click; the mark to come
 * is seen under the pointer; arrows and Enter. Settings and the score: games.cfg ("tictac." lines; "net." the player,
 * shared by the net games). The texts: English, the catalog "tictac" (ru: apps/tictac/ru.cat); the net dialogs:
 * apps/games/gameui.c.
 * The net game's rules: "3x3,cross" / "vanish" / "nine" (the inviter's marks); its log: "b2"; " =" after it offers a
 * draw; "draw" takes it; "resign"; "timeout" (the server).
 * The tests (tests/o21tictac): TICTAC_SEED, TICTAC_SERVER, TICTAC_DUMP a file of the state, TICTAC_FAST no pause before
 * the computer's move, TICTAC_FEN the start of every game (net ones too). "--open CODE": that game. */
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
#include "ttcore.h"
#include "ttpics.h"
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
#define C_PAPER 0xFFFCFCF8u             /* the squared paper */
#define C_PLINE 0xFFB0C8E4u
#define C_INK 0xFF5C6C94u               /* the fields' lines */
#define C_OPEN 0xFFE2F4DCu              /* the field to play in */
#define C_WON 0xFFBAE2A2u               /* the winning three */
#define C_LAST 0xFFD6A028u              /* the last move */

#define CW 660                          /* the window's content */
#define CH 488
#define BAR 34
#define STATUS 24
#define SQ 120                          /* 3 x 3: a square, its mark */
#define BIG 104
#define FD 132                          /* nine: from field to field, a square, its mark, a field's */
#define SQ9 38
#define MK9 36
#define WHOLE 112
#define SM 22                           /* the panel's mark */
#define BX 24                           /* the board, 400 x 400 */
#define BY 44
#define BS 400
#define PY 44                           /* the panel on the right */
#define PX 440                          /* the panel on the right */
#define PW 206
#define LY (PY + 28)                    /* the moves */
#define SETFILE "/disk/System/Games/tictac.set"

enum { OPP_AI, OPP_HERE, OPP_INVITE, OPP_JOIN, OPP_RESUME };
enum { PH_NONE, PH_PLAY, PH_END };
enum { E_RESIGN = 20, E_TIME, E_AGREED, E_FALSE };                       /* how it ended: TT_* or these */

static struct tt_game G;
static int opp = OPP_AI, choice = OPP_AI, level = 1, kind = TT_PLAIN, color = 0, sound = 1;   /* kind: the rules of the next game here; color: «Я играю» 0 crosses 1 noughts 2 by chance */
static int phase = PH_NONE, me, how, winner;            /* me: my marks (0 crosses); winner: a side, -1 a draw */
static char opp_name[MG_NICK + 1] = "";
static uint32_t rng;
static int fast, ai_ms, draw_ms, hover_ms;      /* the longest: the computer's move, a redraw, the stone under the pointer moved */
static const char *dump_file, *start_fen;
static int hover = -1, cur = -1;        /* the square under the pointer; the keyboard's */
static int why;                         /* a square of another field was asked for */
static int offer = -1;                  /* a draw offered by this side, open now */
static int my_offer, refused;           /* mine goes with my next move; the computer said no */
static int scroll;                      /* the moves' list: lines up from the end */

/* the computer's task */
static struct tt_game A;                /* its copy of the game */
static struct tt_ask ask;
static struct tt_answer ans;
static struct tt_tt *tt;
static int tbits;
static volatile int ai_stop, ai_done;
static mv_tid_t ai_task;
static uint64_t ai_t0;
static int ai_score;                    /* the last move's, its view */

/* the net game */
static uint64_t wrote_at;
static int net, side, inflight, dropped_seen, net_err, mismatch, broken;
static int pend;                        /* my move on its way, shown already */
static int has_pend;
static char err_why[16];
static int32_t applied;
static char code[8];
static struct mn_status NS;

/* the score: per opponent (its id), against the computer by rules and level; a net game counted once (its code) */
#define NSCORE 12
struct vs { char id[9]; int v[3]; char name[MG_NICK + 1]; };    /* v: won, lost, drawn */
static struct vs score[NSCORE];
static int nscore, ai_v[3][3][3];
static char done_codes[12][8];
static int counted;

static mv_win_t *w;
static mv_ui_t *u;
static int32_t e_b1, e_b2, e_yes, e_no;
static mv_font_t *r12, *r13, *b13, *b18, *b24;
static mv_surface_t *marks;             /* the set: tools/mkttset.py */

static uint64_t now_us(void) { return mv_time_us(); }
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng >> 8; }
static const char *kind_name(int k)
{
	static const struct mv_tstr t[3] = { TS(1, "Plain, 3×3"), TS(2, "Vanishing"), TS(3, "Nine fields") };
	return TT(t[k]);
}
static const char *kind_small(int k)
{
	static const struct mv_tstr t[3] = { TS(4, "3×3"), TS(5, "vanishing"), TS(6, "nine fields") };
	return TT(t[k]);
}

/* the two sides' words */
enum { W_NAME, W_SMALL, W_TURN, W_WON, W_LEFT, W_DRAW };
static const char *word(int what, int c)
{
	static const struct mv_tstr t[6][2] = {
		{ TS(150, "Crosses"), TS(151, "Noughts") },
		{ TS(152, "crosses"), TS(153, "noughts") },
		{ TS(154, "Crosses to move"), TS(155, "Noughts to move") },
		{ TS(156, "Crosses won"), TS(157, "Noughts won") },
		{ TS(158, "Crosses gave up"), TS(159, "Noughts gave up") },
		{ TS(160, "Crosses offer a draw"), TS(161, "Noughts offer a draw") },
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
		int a, b, c, d;
		char id[16];
		if (sscanf(ln, "tictac.level = %d", &a) == 1 && a >= 0 && a <= 2) level = a;
		else if (sscanf(ln, "tictac.rules = %d", &a) == 1 && a >= 0 && a <= 2) kind = a;
		else if (sscanf(ln, "tictac.opp = %d", &a) == 1 && a >= 0 && a <= OPP_JOIN) choice = a;
		else if (sscanf(ln, "tictac.color = %d", &a) == 1 && a >= 0 && a <= 2) color = a;
		else if (sscanf(ln, "tictac.sound = %d", &a) == 1) sound = a != 0;
		else if (sscanf(ln, "tictac.ai.%d = %d %d %d", &d, &a, &b, &c) == 4 && d >= 0 && d <= 22 && d % 10 < 3) { int *v = ai_v[d / 10][d % 10]; v[0] = a; v[1] = b; v[2] = c; }
		else if (sscanf(ln, "tictac.vs.%8s = %d %d %d%n", id, &a, &b, &c, &d) == 4 && nscore < NSCORE) {
			struct vs *v = &score[nscore++];
			snprintf(v->id, sizeof v->id, "%s", id);
			v->v[0] = a; v->v[1] = b; v->v[2] = c;
			const char *nm = ln + d;
			while (*nm == ' ') nm++;
			snprintf(v->name, sizeof v->name, "%s", nm);
		} else if (!strncmp(ln, "tictac.done =", 13)) {
			const char *q = ln + 13;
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
	int p = snprintf(out, sizeof out, "tictac.level = %d\ntictac.rules = %d\ntictac.opp = %d\ntictac.color = %d\ntictac.sound = %d\n",
	                 level, kind, choice, color, sound);
	for (int k = 0; k < 9; k++) { const int *v = ai_v[k / 3][k % 3]; p += snprintf(out + p, sizeof out - (size_t)p, "tictac.ai.%d%d = %d %d %d\n", k / 3, k % 3, v[0], v[1], v[2]); }
	for (int k = 0; k < nscore && p < (int)sizeof out - 90; k++)
		p += snprintf(out + p, sizeof out - (size_t)p, "tictac.vs.%s = %d %d %d %s\n", score[k].id, score[k].v[0], score[k].v[1], score[k].v[2], score[k].name);
	p += snprintf(out + p, sizeof out - (size_t)p, "tictac.done =");
	for (int k = 0; k < 12 && done_codes[k][0] && p < (int)sizeof out - 16; k++) p += snprintf(out + p, sizeof out - (size_t)p, " %s", done_codes[k]);
	snprintf(out + p, sizeof out - (size_t)p, "\n");
	gc_save("tictac.", out);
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
	int r = winner < 0 ? 2 : winner == me ? 0 : 1;
	if (!net) { ai_v[G.rules][level][r]++; cfg_write(); return; }
	for (int k = 0; k < 12; k++) if (!strcmp(done_codes[k], code)) return;
	memmove(done_codes[1], done_codes[0], sizeof done_codes[0] * 11);
	snprintf(done_codes[0], sizeof done_codes[0], "%s", code);
	if (NS.opp_id[0]) {
		struct vs *v = score_of(NS.opp_id, 1);
		v->v[r]++;
		if (opp_name[0]) snprintf(v->name, sizeof v->name, "%s", opp_name);
	}
	cfg_write();
}

/* ---------------------------------------------------------------- the state */
static int thinking(void) { return ai_task > 0; }
static int two_here(void) { return !net && opp == OPP_HERE; }
static int can_move(void)
{
	if (phase != PH_PLAY || thinking() || inflight || net_err || mismatch || broken) return 0;
	if (net && NS.state != MG_PLAY) return 0;
	return two_here() || G.side == me;
}
static int can_back(void) { return !net && phase == PH_PLAY && G.ply - G.base >= (two_here() || (thinking() && G.side != me) ? 1 : 2); }
static int can_offer(void)
{
	if (phase != PH_PLAY || offer >= 0) return 0;
	if (net) return NS.state == MG_PLAY && !net_err && !mismatch && !broken;
	return two_here() || (can_move() && G.ply > 1);
}
static const char *name_me(void) { return two_here() ? word(W_NAME, 0) : gu_nick[0] ? gu_nick : T(12, "You"); }
static const char *name_opp(void)
{
	return two_here() ? word(W_NAME, 1) : net ? (opp_name[0] ? opp_name : T(13, "The opponent")) : T(14, "Computer");
}

static const char *said(int32_t i)       /* the move's text */
{
	static char t[TT_TEXT];
	tt_text(G.rules, G.log[i], t);
	return t;
}

/* ---------------------------------------------------------------- the test's dump */
static int dump_owed;
static void dump(void)
{
	if (!dump_file) return;
	static char b[1400];
	struct vs *v = net && NS.opp_id[0] ? score_of(NS.opp_id, 0) : 0;
	int n = snprintf(b, sizeof b, "phase=%d opp=%d side=%d me=%d ply=%ld how=%d winner=%d can=%d why=%d field=%d rules=%d offer=%d my_offer=%d refused=%d think=%d hover=%d cur=%d level=%d net=%d code=%s applied=%ld inflight=%d err=%d broken=%d mismatch=%d counted=%d st=%d next=%d ai_ms=%d scroll=%d draw_ms=%d hover_ms=%d\nvs=%d,%d,%d\nai=%d,%d,%d\nmoves=",
		phase, opp, G.side, me, (long)G.ply, how, winner, can_move(), why, tt_field(&G), G.rules, offer, my_offer, refused, thinking(), hover, cur, level, net, code,
		(long)applied, inflight, net_err, broken, mismatch, counted, NS.state, net && NS.next[0], ai_ms, scroll, draw_ms, hover_ms,
		v ? v->v[0] : 0, v ? v->v[1] : 0, v ? v->v[2] : 0, ai_v[G.rules][level][0], ai_v[G.rules][level][1], ai_v[G.rules][level][2]);
	for (int32_t i = G.ply > 30 ? G.ply - 30 : 0; i < G.ply; i++) n += snprintf(b + n, sizeof b - (size_t)n, "%s ", said(i));
	n += snprintf(b + n, sizeof b - (size_t)n, "\nend=1\n");
	int32_t fd = mv_open(dump_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	dump_owed = fd < 0;                 /* the test reading it just now: written again on the next turn of the loop */
	if (fd >= 0) { dump_owed = mv_write(fd, b, (uint32_t)n) != n; mv_close(fd); }
}

/* ---------------------------------------------------------------- the marks' pictures */
static void set_load(void)              /* into video memory, once */
{
	static uint16_t band[520 * 24];
	static int tried;
	if (tried) return;
	tried = 1;
	marks = mv_surface_new(520, 600, MV_FMT_ARGB4444, 0);
	int32_t fd = mv_open(SETFILE, MV_O_RDONLY, 0);
	uint8_t h[16];
	int ok = marks && fd >= 0 && mv_read(fd, h, 16) == 16 && !memcmp(h, "MVTICTC1", 8);
	for (int y = 0; y < 600 && ok; y += 24) {
		ok = mv_read(fd, band, sizeof band) == (int32_t)sizeof band;
		if (ok) mv_put(marks, 0, y, band, 520, 24, 520 * 2, MV_FMT_ARGB4444);
	}
	if (fd >= 0) mv_close(fd);
	if (!ok && marks) { mv_surface_free(marks); marks = 0; }        /* no file: letters */
}
enum { P_FULL, P_PALE, P_COME };
static void pic(mv_surface_t *s, int x, int y, int d, int c, int v, int how_)   /* side c's mark v (0 .. 4), d x d, its corner there */
{
	mv_rect_t r = { 0, 0, (int16_t)d, (int16_t)d };
	if (!marks) { mv_text(s, d > 40 ? b24 : b13, x + d / 2 - 5, y + d / 2 + 5, c ? "O" : "X", 1, (mv_color_t)(how_ == P_FULL ? C_TXT : C_DIM)); return; }
	switch (d) {
	case BIG:
		r.x = (int16_t)((how_ == P_COME ? c : v) * BIG);
		r.y = (int16_t)(how_ == P_COME ? 416 : how_ * 208 + c * BIG);
		break;
	case MK9:
		r.x = (int16_t)(how_ == P_COME ? 360 + c * MK9 : (c * 5 + v) * MK9);
		r.y = (int16_t)(how_ == P_PALE ? 564 : 528);
		break;
	case WHOLE: r.x = (int16_t)(208 + c * WHOLE); r.y = 416; break;
	default: r.x = (int16_t)(432 + c * SM); r.y = 416;
	}
	mv_blend(s, x, y, marks, &r);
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
static void sq_xy(int m, int *x, int *y)        /* a square's corner */
{
	int f = m / 9, q = m % 9;
	if (G.rules == TT_NINE) { *x = BX + 11 + f % 3 * FD + q % 3 * SQ9; *y = BY + 11 + f / 3 * FD + q / 3 * SQ9; }
	else { *x = BX + 20 + q % 3 * SQ; *y = BY + 20 + q / 3 * SQ; }
}
static int sq_at(int x, int y)          /* the square there; -1: none */
{
	int nine = G.rules == TT_NINE, d = nine ? 11 : 20;
	x -= BX + d;
	y -= BY + d;
	if (x < 0 || y < 0 || x >= (nine ? 378 : 360) || y >= (nine ? 378 : 360)) return -1;
	if (!nine) return y / SQ * 3 + x / SQ;
	int fx = x / FD, fy = y / FD;
	x = (x - fx * FD) / SQ9;
	y = (y - fy * FD) / SQ9;
	return x > 2 || y > 2 ? -1 : (fy * 3 + fx) * 9 + y * 3 + x;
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
static uint8_t three[9];                /* the winning squares or fields (board()) */
static int lit(int f)                   /* nine: a field to play in */
{
	return phase == PH_PLAY && tt_open(&G, f);
}
static void paper(mv_surface_t *s, int x, int y, int ww, int hh)        /* plain squared paper, its part from the board's corner */
{
	rect(s, BX + x, BY + y, ww, hh, C_PAPER);
	for (int k = (x + 19) / 20 * 20; k < x + ww; k += 20) if (k) rect(s, BX + k, BY + y, 1, hh, C_PLINE);
	for (int k = (y + 19) / 20 * 20; k < y + hh; k += 20) if (k) rect(s, BX + x, BY + k, ww, 1, C_PLINE);
}
static void square(mv_surface_t *s, int m, int ground)   /* a square, its mark; ground: the paper under it first */
{
	int x, y, nine = G.rules == TT_NINE, p = G.b[m], last = has_pend ? pend : G.ply ? G.log[G.ply - 1] : -1;
	int d = nine ? SQ9 : SQ, at = nine ? 1 : 8, f = m / 9, q = m % 9, v = nine ? (f + q) % 5 : (q * 2 + p + 4) % 5;
	if (has_pend && m == pend) { p = me + 1; if (!nine) v = (q * 2 + p + 4) % 5; }      /* my move before the server has it */
	sq_xy(m, &x, &y);
	if (nine && G.won[f] && (G.won[f] < 3 || three[f])) { if (p) pic(s, x + 1 + at, y + 1 + at, MK9, p - 1, v, P_PALE); return; }
	if (!nine && three[q]) rect(s, x + 2, y + 2, d - 3, d - 3, C_WON);
	else if (ground && nine) rect(s, x + 1, y + 1, d - 1, d - 1, lit(f) ? C_OPEN : C_PAPER);
	else if (ground) paper(s, x + 2 - BX, y + 2 - BY, d - 3, d - 3);
	if (p) pic(s, x + 1 + at, y + 1 + at, nine ? MK9 : BIG, p - 1, v, phase == PH_PLAY && m == tt_fade(&G) ? P_PALE : P_FULL);
	else if (m == hover && !has_pend && can_move() && tt_legal(&G, m)) pic(s, x + 1 + at, y + 1 + at, nine ? MK9 : BIG, G.side, 0, P_COME);
	if (m == last && !three[nine ? f : q]) for (int k = nine ? 1 : 6; k < (nine ? 3 : 8); k++) frame(s, x + k, y + k, d + 1 - 2 * k, d + 1 - 2 * k, C_LAST);
	if (m == cur) for (int k = nine ? 1 : 2; k < (nine ? 3 : 5); k++) frame(s, x + k, y + k, d + 1 - 2 * k, d + 1 - 2 * k, C_ACC);
}
static void one(mv_surface_t *s, int m)         /* a free square drawn anew */
{
	int x, y, d = G.rules == TT_NINE ? SQ9 : SQ;
	if (m < 0 || G.b[m] || (G.rules == TT_NINE && G.won[m / 9])) return;
	sq_xy(m, &x, &y);
	square(s, m, 1);
	mv_win_update(w, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)(d + 1), (int16_t)(d + 1) });
}
static void hover_to(int q)             /* the pointer went to another square: those two only */
{
	mv_surface_t *s = mv_win_surface(w);
	int was = hover;
	if (q == was) return;
	hover = q;
	dump_owed = dump_file != 0;
	if (!s) return;
	uint64_t t0 = now_us();
	one(s, was);
	one(s, q);
	int ms = (int)((now_us() - t0) / 1000);
	if (ms > hover_ms) hover_ms = ms;
}
static void board(mv_surface_t *s)
{
	char t[4];
	uint8_t l[9];
	int nine = G.rules == TT_NINE, n = nine ? 9 : 3;
	memset(three, 0, sizeof three);
	if (phase == PH_END && how == TT_THREE) for (int k = tt_line(&G, l); k--;) three[l[k]] = 1;
	frame(s, BX - 1, BY - 1, BS + 2, BS + 2, C_EDGE);
	if (nine) {
		rect(s, BX, BY, BS, BS, C_PAPER);
		for (int f = 0; f < 9; f++) {
			int x = BX + 11 + f % 3 * FD, y = BY + 11 + f / 3 * FD;
			if (three[f] || lit(f)) rect(s, x - 3, y - 3, 121, 121, three[f] ? C_WON : C_OPEN);
			for (int k = 1; k < 3; k++) { rect(s, x + k * SQ9, y, 1, 115, C_INK); rect(s, x, y + k * SQ9, 115, 1, C_INK); }
		}
		for (int k = 1; k < 3; k++) { rect(s, BX + 1 + k * FD, BY + 8, 3, 384, C_INK); rect(s, BX + 8, BY + 1 + k * FD, 384, 3, C_INK); }
	} else {
		paper(s, 0, 0, BS, BS);
		for (int k = 1; k < 3; k++) { rect(s, BX + 19 + k * SQ, BY + 20, 3, 361, C_INK); rect(s, BX + 20, BY + 19 + k * SQ, 361, 3, C_INK); }
	}
	for (int m = 0; m < n * n; m++) square(s, m, 0);
	for (int f = 0; f < 9 && nine; f++)
		if (G.won[f] == 1 || G.won[f] == 2) pic(s, BX + 12 + f % 3 * FD, BY + 12 + f / 3 * FD, WHOLE, G.won[f] - 1, 0, P_FULL);
	for (int k = 0; k < n; k++) {
		int c = nine ? 11 + k / 3 * FD + k % 3 * SQ9 + SQ9 / 2 : 80 + k * SQ;
		t[0] = (char)('a' + k); t[1] = 0;
		ctext(s, r12, BX + c, BY + BS + 15, t, C_DIM);
		t[0] = (char)('0' + n - k);
		ctext(s, r12, BX - 11, BY + c + 4, t, C_DIM);
	}
}
static void whose(mv_surface_t *s, int c, int y)        /* a side's mark, its word, its player */
{
	char t[120];
	rect(s, PX, y - 1, SM + 2, SM + 2, C_PAPER);
	pic(s, PX + 1, y, SM, c, 0, P_FULL);
	if (two_here()) snprintf(t, sizeof t, "%s", word(W_SMALL, c));
	else snprintf(t, sizeof t, "%s — %s", word(W_SMALL, c), c == me ? name_me() : name_opp());
	mv_text(s, r13, PX + 32, y + 16, t, mv_text_fit(r13, t, -1, PW - 32), (mv_color_t)C_TXT);
}
static void list(mv_surface_t *s, int hh)   /* the moves, the last at the bottom */
{
	rect(s, PX, LY, PW, hh, C_WHITE);
	frame(s, PX, LY, PW, hh, C_LINE);
	int lines = (int)((G.ply + 1) / 2), room = (hh - 4) / 20;
	if (phase == PH_END) room = (hh - 134) / 20;
	if (scroll > lines - room) scroll = lines - room;
	if (scroll < 0) scroll = 0;
	int top = lines - room - scroll;
	if (top < 0) top = 0;
	for (int k = 0; k < room && top + k < lines; k++) {
		int y = LY + 4 + 20 * k, ln = top + k;
		char t[12];
		snprintf(t, sizeof t, "%ld.", (long)(ln + 1));
		mv_text(s, r13, PX + 8, y + 14, t, -1, (mv_color_t)C_DIM);
		for (int c = 0; c < 2; c++) {
			int32_t i = ln * 2 + c;
			int x = PX + (c ? 124 : 46);
			if (i >= G.ply) continue;
			if (i == G.ply - 1) rect(s, x - 6, y, 78, 19, C_BADGE);
			mv_font_t *fn = i == G.ply - 1 ? b13 : r13;
			mv_text(s, fn, x, y + 14, said(i), mv_text_fit(fn, said(i), -1, 76), (mv_color_t)C_TXT);
		}
	}
}
static const char *how_text(void)
{
	switch (how) {
	case TT_THREE: return G.rules == TT_NINE ? T(31, "Three fields in a row") : T(30, "Three in a row");
	case TT_FULL: return T(32, "No free squares left");
	case TT_LONG: return T(33, "A hundred moves without a win");
	case E_TIME: return T(36, "No move for 7 days");
	case E_AGREED: return T(37, "By agreement");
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
	const char *hd = how == E_FALSE ? T(8, "Not an honest game") : winner < 0 ? T(44, "A draw") : two_here() ? word(W_WON, winner) : winner == me ? T(42, "You won!") : T(43, "You lost");
	ctext(s, b18, cx, y + 40, hd, C_TXT);
	ctext(s, r13, cx, y + 66, how_text(), C_DIM);
	char t[80];
	t[0] = 0;
	if (net) {
		struct vs *v = NS.opp_id[0] ? score_of(NS.opp_id, 0) : 0;
		if (v) snprintf(t, sizeof t, T(47, "Score with the opponent: %d : %d"), v->v[0], v->v[1]);
	} else if (opp == OPP_AI) snprintf(t, sizeof t, T(48, "Against the computer: %d : %d"), ai_v[G.rules][level][0], ai_v[G.rules][level][1]);
	ctext(s, r12, cx, y + 90, t, C_DIM);
	if (net && NS.next[0]) ctext(s, b13, cx, y + 116, T(49, "Offers a rematch"), C_GREEN);
}
static void status_text(char *t, int size)
{
	static const struct mv_tstr lv[3] = { TS(60, "easy"), TS(61, "normal"), TS(62, "strong") };
	long mv = (long)(G.ply / 2 + 1);
	const char *cl = word(W_SMALL, two_here() ? G.side : me);
	int on = phase == PH_PLAY;
	if (on && broken) { snprintf(t, (size_t)size, "%s", T(65, "The opponent sent a wrong move: the game cannot go on (Game: Give up)")); return; }
	if (mismatch) { snprintf(t, (size_t)size, "%s", T(66, "The server's end of the game does not follow from the moves: not counted")); return; }
	if (on && net_err) { snprintf(t, (size_t)size, T(67, "The server refused the move (%s): the game cannot go on (Game: Give up)"), err_why); return; }
	if (why && on) { snprintf(t, (size_t)size, "%s", T(68, "This move goes into a green field")); return; }
	if (my_offer && on) { snprintf(t, (size_t)size, "%s", T(69, "The draw offer goes with your move")); return; }
	if (refused && on && !thinking()) { snprintf(t, (size_t)size, "%s", T(70, "The computer does not agree to a draw")); return; }
	int p;
	if (net) p = snprintf(t, (size_t)size, T(71, "Game %s · %s"), code, name_opp());
	else if (two_here()) p = snprintf(t, (size_t)size, "%s", T(72, "Two players at this computer"));
	else p = snprintf(t, (size_t)size, T(73, "Against: computer (%s)"), TT(lv[level]));
	if (p < size) p += snprintf(t + p, (size_t)(size - p), " · %s", kind_small(G.rules));
	if (p >= size) return;
	if (net && NS.state == MG_WAIT) snprintf(t + p, (size_t)(size - p), "%s", T(74, " · waiting for the opponent"));
	else if (phase == PH_END) snprintf(t + p, (size_t)(size - p), " · %s", how_text());
	else snprintf(t + p, (size_t)(size - p), T(75, " · move %ld · %s"), mv, cl);
}
static void redraw(void)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	int ask_me = offer >= 0 && phase == PH_PLAY && (two_here() || (offer != me && can_move()));
	/* before anything is painted: hiding one draws the others, those still to be hidden too */
	if (u) {
		mv_ui_show(u, e_yes, ask_me);
		mv_ui_show(u, e_no, ask_me);
	}
	set_load();
	uint64_t t0 = now_us();
	rect(s, 0, BAR, CW, CH - STATUS - BAR, C_PAGE);
	who_bar(s);
	board(s);
	whose(s, two_here() ? 1 : me ^ 1, PY);
	whose(s, two_here() ? 0 : me, PY + 318);
	list(s, ask_me ? 196 : 284);
	if (ask_me) {
		int y = LY + 202;
		char t[100];
		rect(s, PX, y, PW, 78, TH(0xFFF0F8F0u, 0xFF1E3A2Au));
		frame(s, PX, y, PW, 78, C_GREEN);
		if (two_here()) snprintf(t, sizeof t, "%s", word(W_DRAW, offer));
		else snprintf(t, sizeof t, T(52, "%s offers a draw"), name_opp());
		if (mv_text_width(b13, t, -1) > PW - 8) snprintf(t, sizeof t, "%s", T(53, "A draw is offered"));
		ctext(s, b13, PX + PW / 2, y + 22, t, C_GREEN);
	}
	if (phase == PH_END) end_panel(s);
	char t[240];
	status_text(t, sizeof t);
	rect(s, 0, CH - STATUS, CW, STATUS, C_PAGE);
	rect(s, 0, CH - STATUS, CW, 1, C_SEP);
	mv_text(s, r12, 8, CH - STATUS + 16, t, mv_text_fit(r12, t, -1, CW - 16), (mv_color_t)C_STAT);
	if (u) {
		int end = phase == PH_END;
		mv_ui_text(u, e_b1, end ? (net ? T(56, "Rematch") : T(57, "Again")) : net ? T(55, "Draw?") : T(54, "Take back"));
		mv_ui_text(u, e_b2, end ? (net ? T(58, "My games") : T(59, "New…")) : T(90, "Give up"));
		mv_ui_enable(u, e_b1, end || (net ? can_offer() && !my_offer : can_back()));
		mv_ui_enable(u, e_b2, end || phase == PH_PLAY);
		mv_ui_draw(u);
	}
	mv_win_update(w, 0);
	int ms = (int)((now_us() - t0) / 1000);
	if (ms > draw_ms) draw_ms = ms;
}

/* ---------------------------------------------------------------- the game */
static void sfx(int what)               /* 0 won, 1 lost */
{
	static const uint8_t b[3] = { MV_BEEP_INFO, MV_BEEP_ERROR, MV_BEEP_WARNING };
	if (sound && !fast) mv_beep(b[what]);
}
static void ended(int h, int win)
{
	if (phase != PH_PLAY) return;
	phase = PH_END;
	how = h;
	winner = win;
	offer = -1;
	my_offer = scroll = why = 0;
	sfx(two_here() || winner == me || winner < 0 ? 0 : 1);
	if (!net) count_end();
}
static void apply(int m)     /* a legal move onto the board, the end seen */
{
	tt_make(&G, m);
	offer = -1;
	scroll = refused = has_pend = why = 0;
	int win, st = tt_state(&G, &win);
	if (st) ended(st, win);
}
static int32_t think(void *arg)
{
	(void)arg;
	if (!tt_think(&A, &ask, &ans)) ans.m = -1;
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
static void ai_start(void)
{
	static const struct tt_level L[3] = TT_LEVELS;
	if (net || opp != OPP_AI || phase != PH_PLAY || G.side == me || thinking()) return;
	A = G;
	ask = (struct tt_ask){ L[level].nodes, L[level].depth[G.rules], L[level].noise[G.rules], tt, tbits, rnd() | 1, &ai_stop };
	ai_stop = ai_done = 0;
	ai_t0 = now_us();
	struct mv_spawn sp = { sizeof sp, think, 0, 24576, -1, { 0, 0, 0 }, "tictac engine" };
	ai_task = mv_task_spawn(&sp);
	if (ai_task > 0) return;
	ai_task = 0;                        /* no memory for a task: here */
	think(0);
	apply(ans.m);
}
static int ai_tick(void)                /* 1: its move made */
{
	if (!thinking() || !__atomic_load_n(&ai_done, __ATOMIC_SEQ_CST)) return 0;
	uint64_t t = now_us() - ai_t0;
	if (!fast && t < 500000) return 0;  /* seen to move, not at once */
	mv_task_wait(ai_task, 0, MV_FOREVER);
	ai_task = 0;
	if ((int)(t / 1000) > ai_ms) ai_ms = (int)(t / 1000);
	if (ans.m < 0) return 0;
	ai_score = ans.score;
	apply(ans.m);
	return 1;
}
static void game_reset(void)
{
	ai_quit();
	cur = hover = offer = -1;
	my_offer = refused = scroll = has_pend = ai_score = why = 0;
	inflight = net_err = mismatch = broken = counted = 0;
	how = 0;
	winner = -1;
	phase = PH_PLAY;
}
static void new_local(void)
{
	if (opp > OPP_HERE) opp = OPP_AI;   /* a net choice that failed: the computer */
	game_reset();
	net = 0;
	code[0] = opp_name[0] = 0;
	if (!start_fen || !tt_fen(&G, kind, start_fen)) tt_start(&G, kind);
	me = opp == OPP_HERE ? 0 : color == 2 ? (int)(rnd() & 1) : color;
	ai_start();
}

/* the net game: the log is the game */
static void net_apply(void)
{
	int32_t n = mn_moves();
	while (applied < n) {
		int sd;
		const char *x = mn_move(applied, &sd);
		if (!x) break;
		applied++;
		int col = sd == side ? me : me ^ 1;
		char t[TT_TEXT + 8];
		snprintf(t, sizeof t, "%s", x);
		if (sd == side) inflight = has_pend = 0;        /* my write came back (one at a time: this one) */
		if (phase != PH_PLAY) { broken = sd != side; continue; }
		if (!strcmp(t, "resign")) { ended(E_RESIGN, col ^ 1); continue; }
		if (!strcmp(t, "timeout")) { ended(E_TIME, col ^ 1); continue; }
		if (broken) continue;           /* only «Сдаться» goes on */
		if (!strcmp(t, "draw")) {
			if (offer == (col ^ 1) && G.side == col) ended(E_AGREED, -1); else broken = 1;
			continue;
		}
		int l = (int)strlen(t), of = l > 2 && !strcmp(t + l - 2, " =");
		int m;
		if (of) t[l - 2] = 0;
		if (col != G.side || (m = tt_parse(&G, t)) < 0) { broken = 1; continue; }
		apply(m);
		if (phase == PH_PLAY && of) offer = col;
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
		inflight = has_pend = 0;
		if (strcmp(NS.why, "stale")) { net_err = 1; snprintf(err_why, sizeof err_why, "%s", NS.why); }   /* not again: shown */
	}
	net_apply();
	if (NS.state == MG_END && applied == mn_moves() && !NS.writing) {
		char r = phase != PH_END ? 0 : winner < 0 ? 'd' : (char)('0' + (winner == me ? side : side ^ 1));
		mismatch = r == 0 || (NS.res && NS.res != r) || how == E_FALSE;
		if (r == 0) ended(E_FALSE, -1);     /* an end the moves do not give: the game is over, not counted */
		if (!mismatch && !broken) count_end();
	}
}
static const char *const KIND[3] = { "3x3", "vanish", "nine" };
static int rules_of(const char *s, int *nought)  /* "3x3,cross": -1 not such */
{
	for (int k = 0; k < 3; k++) {
		size_t l = strlen(KIND[k]);
		if (strncmp(s, KIND[k], l) || s[l] != ',') continue;
		*nought = !strcmp(s + l + 1, "nought");
		return *nought || !strcmp(s + l + 1, "cross") ? k : -1;
	}
	return -1;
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
	int wh;
	int k0 = rules_of(rl, &wh);
	if (!start_fen || !tt_fen(&G, k0, start_fen)) tt_start(&G, k0);
	me = wh ^ sd;                       /* the rules' marks: the inviter's */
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

static void play(int m)      /* a legal move of the side here */
{
	if (!net) {
		apply(m);
		ai_start();
		return;
	}
	char t[TT_TEXT + 4];
	tt_text(G.rules, m, t);
	tt_make(&G, m);                     /* looked at: does it end the game */
	int win, st = tt_state(&G, &win);
	tt_unmake(&G);
	if (my_offer && !st) strcat(t, " =");
	net_write(t, st ? -1 : me ^ 1, st ? win : -2);
	if (!inflight) return;
	pend = m;
	has_pend = 1;
	my_offer = why = 0;
	offer = -1;
}
static void pick(int q)                 /* a click on a square (or Enter on it) */
{
	if (!can_move() || has_pend || q < 0 || G.b[q]) return;
	if (tt_legal(&G, q)) play(q);
	else why = 1;
}
static void back(void)                  /* «Ход назад»: here only; against the computer to my move before */
{
	if (!can_back()) return;
	ai_quit();
	int n = two_here() || G.side != me ? 1 : 2;
	while (n-- && G.ply > G.base) tt_unmake(&G);
	offer = -1;
	refused = scroll = why = 0;
	ai_start();                         /* (noughts against the computer's first move) */
}
static void resign(void)
{
	if (phase != PH_PLAY) return;
	if (net) { if (!inflight && NS.state == MG_PLAY) net_write("resign", -1, me ^ 1); return; }
	ai_quit();
	ended(E_RESIGN, two_here() ? G.side ^ 1 : me ^ 1);
}
static void offer_draw(void)
{
	if (!can_offer()) return;
	if (net) my_offer = !my_offer;
	else if (two_here()) offer = G.side;
	else if (ai_score < -100) ended(E_AGREED, -1);   /* the computer takes it when it stands worse */
	else refused = 1;
}
static void answer(int yes)             /* the offered draw */
{
	if (offer < 0 || phase != PH_PLAY) return;
	if (!yes) { offer = -1; return; }
	if (net) { if (can_move()) net_write("draw", -1, -1); }
	else ended(E_AGREED, -1);
}
static void copy_moves(void)
{
	static char o[1400];
	int p = 0;
	for (int32_t i = 0; i < G.ply && p < (int)sizeof o - 48; i++) {
		long n = (long)i;
		if (!(n & 1)) p += snprintf(o + p, sizeof o - (size_t)p, "%ld. ", n / 2 + 1);
		p += snprintf(o + p, sizeof o - (size_t)p, "%s ", said(i));
	}
	if (phase == PH_END) p += snprintf(o + p, sizeof o - (size_t)p, "%s", winner < 0 ? "1/2-1/2" : winner ? "0-1" : "1-0");
	while (p && o[p - 1] == ' ') p--;
	if (p) mv_clip_put("text/plain;charset=utf-8", o, (uint32_t)p);
}

/* ---------------------------------------------------------------- the shared net dialogs' hooks (gameui.h) */
static int rules_ok(const char *s) { int b; return rules_of(s, &b) >= 0; }
static const char *net_rules(int k, int nought)
{
	static char t[24];
	snprintf(t, sizeof t, "%s,%s", KIND[k], nought ? "nought" : "cross");
	return t;
}
static void peek_line(char *t, int size, const char *rl, const char *by)
{
	int b, k = rules_of(rl, &b);
	if (k < 0) k = 0;
	snprintf(t, (size_t)size, b ? T(77, "Noughts and crosses (%s), you play crosses · invited by %s") : T(76, "Noughts and crosses (%s), you play noughts · invited by %s"), kind_small(k), by);
}
static const struct gu_game GAME = { "tictac", "TICTAC", rules_ok, peek_line, net_begin, new_local, net_tick, 0, cfg_write, net_idle };

/* «Новая игра» (A) */
static mv_ui_t *na_u;
static int32_t na_r[4], na_lv, na_nick, na_col, na_rul;
static void na_on(const struct mv_ui_act *a)
{
	for (int k = 0; k < 4; k++)
		if (a->id == na_r[k] && a->what == MV_UI_CHANGE && a->value) {
			mv_ui_enable(na_u, na_lv, k == OPP_AI);
			mv_ui_enable(na_u, na_nick, k >= OPP_INVITE);
			mv_ui_enable(na_u, na_col, k == OPP_AI || k == OPP_INVITE);
			mv_ui_enable(na_u, na_rul, k != OPP_JOIN);
		}
}
static void invite(const char *prev) { gu_invite(net_rules(kind, color == 2 ? (int)(rnd() & 1) : color), 0, prev); }
static void new_dialog(void)
{
	enum { DW = 400, DH = 336 };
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
	gu_add(du, MV_UI_LABEL, 0, 20, 216, 120, 16, T(118, "Rules"), 0, 0);
	na_rul = gu_add(du, MV_UI_DROP, choice == OPP_JOIN ? MV_UI_OFF : 0, 160, 210, 210, 0, 0, kind, 0);
	const char *rl[3] = { kind_name(0), kind_name(1), kind_name(2) };
	mv_ui_items(du, na_rul, rl, 3);
	gu_add(du, MV_UI_LABEL, 0, 20, 256, 120, 16, T(112, "I play"), 0, 0);
	na_col = gu_add(du, MV_UI_DROP, choice == OPP_AI || choice == OPP_INVITE ? 0 : MV_UI_OFF, 160, 250, 210, 0, 0, color, 0);
	const char *cl[3] = { T(113, "Crosses (the first move)"), T(114, "Noughts"), T(115, "By chance") };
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
		v = mv_ui_get(du, na_rul);
		if (v >= 0 && v <= 2) kind = v;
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
static void again(void)                 /* the end's first button: a rematch over the net with the sides changed, another game here */
{
	if (!net) { new_local(); return; }
	char prev[8];
	snprintf(prev, sizeof prev, "%s", code);
	gu_invite(net_rules(G.rules, !me), 0, prev);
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
		mv_text(s, b13, 80, 34, T(0, "Noughts and crosses"), -1, (mv_color_t)C_TXT);
		mv_text(s, r13, 80, 54, T(121, "With the computer, together or over the net"), -1, (mv_color_t)C_DIM);
		mv_text(s, r13, 80, 72, T(122, "3×3, vanishing marks or nine fields"), -1, (mv_color_t)C_DIM);
		mv_text(s, r13, 80, 90, T(123, "The crosses and noughts: KDE Bovo"), -1, (mv_color_t)C_DIM);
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
			char t[100];
			mv_text(s, b13, 20, 25, T(133, "The computer"), -1, (mv_color_t)C_TXT);
			static const struct mv_tstr lv[3] = { TS(107, "Easy"), TS(108, "Normal"), TS(109, "Strong") };
			for (int k = 0; k < 3; k++) {
				mv_text(s, r13, 160 + 92 * k, 25, TT(lv[k]), -1, (mv_color_t)C_DIM);
				mv_text(s, r13, 30, 49 + 22 * k, kind_name(k), -1, (mv_color_t)C_TXT);
				for (int c = 0; c < 3; c++) {
					const int *v = ai_v[k][c];
					snprintf(t, sizeof t, "%d : %d : %d", v[0], v[1], v[2]);
					mv_text(s, r13, 160 + 92 * c, 49 + 22 * k, t, -1, (mv_color_t)C_TXT);
				}
			}
			mv_text(s, r12, 160, 135, T(137, "won : lost : drawn"), -1, (mv_color_t)C_DIM);
			mv_text(s, b13, 20, 135, T(135, "Over the net"), -1, (mv_color_t)C_TXT);
			if (!nscore) mv_text(s, r13, 30, 159, T(136, "No net games yet"), -1, (mv_color_t)C_DIM);
			for (int k = 0; k < rows && k < nscore; k++) {
				const struct vs *v = &score[nscore - 1 - k];
				const char *nm = v->name[0] ? v->name : T(13, "The opponent");
				mv_text(s, r13, 30, 159 + 22 * k, nm, mv_text_fit(r13, nm, -1, 124), (mv_color_t)C_TXT);
				snprintf(t, sizeof t, "%d : %d : %d", v->v[0], v->v[1], v->v[2]);
				mv_text(s, r13, 160, 159 + 22 * k, t, -1, (mv_color_t)C_TXT);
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
enum { M_NEW = 1001, M_INVITE, M_JOIN, M_GAMES, M_RECORDS, M_BACK, M_DRAW, M_RESIGN, M_SOUND, M_COPY, M_CLOSE, M_ABOUT,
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
	item(T(54, "Take back"), M_BACK, 0, 1, 0x1D, MV_MOD_CTRL);
	item(T(86, "Offer a draw"), M_DRAW, 0, 1, 0, 0);
	item(T(90, "Give up"), M_RESIGN, 0, 1, 0, 0);
	item("", M_SEP + 1, MV_MENU_SEP, 1, 0, 0);
	item(T(89, "Sound"), M_SOUND, 0, 1, 0, 0);
	item("", M_SEP + 2, MV_MENU_SEP, 1, 0, 0);
	item(T(94, "Copy the moves"), M_COPY, 0, 1, 0x06, MV_MOD_CTRL);
	item(T(95, "Close"), M_CLOSE, 0, 1, 0x1A, MV_MOD_CTRL);
	item(T(96, "Help"), 2, 0, 0, 0, 0);
	item(T(120, "About"), M_ABOUT, 0, 1, 0, 0);
	mv_win_menu(w, menu, (uint32_t)nmenu);
}
static void menu_marks(void)
{
	mv_win_menu_state(w, M_SOUND, sound ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_BACK, can_back() ? 0 : MV_MENU_OFF);
	mv_win_menu_state(w, M_DRAW, (can_offer() ? 0 : MV_MENU_OFF) | (my_offer ? MV_MENU_CHECKED : 0));
	mv_win_menu_state(w, M_RESIGN, phase == PH_PLAY ? 0 : MV_MENU_OFF);
	mv_win_menu_state(w, M_COPY, G.ply ? 0 : MV_MENU_OFF);
}

/* ---------------------------------------------------------------- input */
static void on_key(const struct mv_event *e)
{
	if (e->key == 0x29) { cur = -1; return; }        /* Esc */
	if (e->key >= 0x4F && e->key <= 0x52) {
		static const int8_t dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };   /* Right, Left, Down, Up */
		int nine = G.rules == TT_NINE, n = nine ? 9 : 3, k = e->key - 0x4F;
		if (cur < 0) { cur = G.ply ? G.log[G.ply - 1] : nine ? 40 : 4; return; }
		int x = (nine ? cur / 9 % 3 * 3 : 0) + cur % 3 + dx[k], y = (nine ? cur / 27 * 3 : 0) + cur % 9 / 3 + dy[k];
		if (x >= 0 && y >= 0 && x < n && y < n) cur = (y / 3 * 3 + x / 3) * 9 + y % 3 * 3 + x % 3;
		return;
	}
	if ((e->key == 0x28 || e->key == 0x2C || e->key == 0x58) && cur >= 0) pick(cur);        /* Enter, Space */
}
static void title(void)
{
	static char t[120], shown[120];
	if (net && opp_name[0]) snprintf(t, sizeof t, "%s — %s", T(0, "Noughts and crosses"), opp_name);
	else snprintf(t, sizeof t, "%s", T(0, "Noughts and crosses"));
	if (strcmp(t, shown)) { snprintf(shown, sizeof shown, "%s", t); mv_win_title(w, t); }
}
static void ui_place(void)
{
	if (!(u = mv_ui_new(w))) return;
	gu_add(u, MV_UI_OWN, 0, 0, 0, CW, CH, 0, 0, 0);       /* the board, the panel: drawn here, kept by mv_ui_draw */
	e_b1 = gu_add(u, MV_UI_BUTTON, 0, PX, PY + 354, 100, 0, T(54, "Take back"), 0, 0);
	e_b2 = gu_add(u, MV_UI_BUTTON, 0, PX + 106, PY + 354, 100, 0, T(90, "Give up"), 0, 0);
	e_yes = gu_add(u, MV_UI_BUTTON, MV_UI_HIDDEN, PX + 8, LY + 242, 92, 0, T(97, "Accept"), 0, 0);
	e_no = gu_add(u, MV_UI_BUTTON, MV_UI_HIDDEN, PX + PW - 100, LY + 242, 92, 0, T(98, "No"), 0, 0);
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
	l10n_cat = mv_cat_open("tictac");
	const char *v;
	uint32_t seed = (uint32_t)mv_time_us();
	if ((v = mv_getenv("TICTAC_SEED"))) seed = (uint32_t)strtoul(v, 0, 10);
	else { uint8_t e[4]; mv_entropy(e, 4); seed ^= (uint32_t)e[0] << 24 | (uint32_t)e[1] << 16 | (uint32_t)e[2] << 8 | e[3]; }
	rng = seed ? seed : 1;
	gu_server = (v = mv_getenv("TICTAC_SERVER")) ? v : MG_BASE;
	dump_file = mv_getenv("TICTAC_DUMP");
	start_fen = mv_getenv("TICTAC_FEN");
	fast = mv_getenv("TICTAC_FAST") != 0;
	cfg_read();
	for (tbits = 13; tbits >= 10 && !(tt = calloc((size_t)1 << tbits, sizeof *tt)); tbits--) ;
	if (!tt) tbits = 0;
	th_take();
	fonts();
	struct mv_win_new n = { sizeof n, T(0, "Noughts and crosses"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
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
				if (a.id == e_b1) { if (phase == PH_END) again(); else if (net) offer_draw(); else back(); }
				else if (a.id == e_b2) { if (phase != PH_END) resign(); else if (net) gu_my_games(); else new_dialog(); }
				else if (a.id == e_yes) answer(1);
				else if (a.id == e_no) answer(0);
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
				case M_BACK: back(); break;
				case M_DRAW: offer_draw(); break;
				case M_RESIGN: resign(); break;
				case M_SOUND: sound = !sound; cfg_write(); break;
				case M_COPY: copy_moves(); break;
				case M_CLOSE: quit = 1; break;
				case M_ABOUT: about(); break;
				}
				dirty = 1;
				break;
			case MV_EV_KEY_DOWN: on_key(&e); dirty = 1; break;
			case MV_EV_WHEEL: scroll += e.dy; dirty = 1; break;
			case MV_EV_MOUSE_MOVE: hover_to(sq_at(e.x, e.y)); break;
			case MV_EV_LEAVE: hover_to(-1); break;
			case MV_EV_BUTTON_DOWN: if (e.button == 1) { cur = -1; pick(sq_at(e.x, e.y)); dirty = 1; } break;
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
