/* Malvina OS: /disk/Programs/Games/Checkers.mvx, «Шашки» (О21.5, the approved sketch docs/sketches/o21-checkers.png):
 * Russian, international (10 x 10) or English rules (ckcore.c); against the computer (Лёгкий / Обычный / Сильный: ckai.c
 * in a task of its own, the window never waits), two players at this computer, or over the net through karabas.uk (MG1:
 * apps/games; both machines check every move). The window is Chess's (apps/chess/chess.c). A move: a click on the piece,
 * then on the square, or dragged; arrows and Enter; a take of several jumps: its last square at once, or jump by jump.
 * The pieces: three ready sets (pieces/README.md) in /disk/System/Games/checkers.set. Settings and the score: games.cfg
 * ("checkers." lines; "net." the player, shared by the net games). The texts: English, the catalog "checkers" (ru:
 * apps/checkers/ru.cat); the net dialogs: apps/games/gameui.c.
 * The net game's rules: "russian,white" (the inviter's colour); its log: "c3-d4", "28x19x10" (every jump); " =" after it
 * offers a draw; "draw" takes it; "resign"; "timeout" (the server).
 * The tests (tests/o21checkers): CHECKERS_SEED, CHECKERS_SERVER, CHECKERS_DUMP a file of the state, CHECKERS_FAST no
 * pause before the computer's move, CHECKERS_FEN the local games' start (of the rules it is right for). "--open CODE":
 * that game. */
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
#include "ckcore.h"
#include "ckpics.h"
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
#define C_LIGHT 0xFFEEE2CCu             /* the squares */
#define C_DARK 0xFFAC8662u
#define C_LAST_L 0xFFF0DE82u            /* the last move's */
#define C_LAST_D 0xFFCCAC4Au
#define C_SEL 0xFF7EA85Cu
#define C_MUST 0xFF3C6EBEu              /* another piece that can take */
#define C_DOT 0xFF5C8046u
#define C_SHADOW 0x40000000u

#define CW 660                          /* the window's content */
#define CH 488
#define BAR 34
#define STATUS 24
#define SQ (G.n == 10 ? 40 : 50)        /* a square */
#define N (G.n)                         /* squares a side */
#define SM 22                           /* a taken piece */
#define BX 24                           /* the board */
#define BY (G.rules == CK_RU ? 44 : 48)  /* numbers over the board */
#define PY 44                           /* the panel on the right */
#define PX 440                          /* the panel on the right */
#define PW 206
#define LY (PY + 28)                    /* the moves */
#define SETFILE "/disk/System/Games/checkers.set"

enum { OPP_AI, OPP_HERE, OPP_INVITE, OPP_JOIN, OPP_RESUME };
enum { PH_NONE, PH_PLAY, PH_END };
enum { E_RESIGN = 20, E_TIME, E_AGREED, E_FALSE };                       /* how it ended: CK_* or these */

static struct ck_game G;
static char said[CK_MAX][32];           /* the moves' texts */
static int opp = OPP_AI, choice = OPP_AI, level = 1, kind = CK_RU, color = 0, sound = 1, hints = 1, set = 0;   /* kind: the rules of the next game here; color: «Я играю» 0 white 1 black 2 by chance */
static int phase = PH_NONE, me, flip, how, winner;      /* me: my colour (0 white); winner: a colour, -1 a draw */
static char opp_name[MG_NICK + 1] = "";
static uint32_t rng;
static int fast, ai_ms, draw_ms, drag_ms;       /* the longest: the computer's move, a redraw, a step of a drag */
static const char *dump_file, *start_fen;
static int sel = -1, cur = -1;          /* the square picked; the keyboard's */
static uint8_t trail[CK_CAP];           /* the jumps named so far of a take */
static int ntrail, ways;                /* ways: the last square named has two takes to it, not told apart */
static int drag = -1, drag_x, drag_y, press_x, press_y, dragged, was_sel;
static int offer = -1;                  /* a draw offered by this colour, open now */
static int my_offer, refused;           /* mine goes with my next move; the computer said no */
static int scroll;                      /* the moves' list: lines up from the end */

/* the computer's task */
static struct ck_game A;                /* its copy of the game */
static struct ck_ask ask;
static struct ck_answer ans;
static struct ck_tt *tt;
static int tbits;
static volatile int ai_stop, ai_done;
static mv_tid_t ai_task;
static uint64_t ai_t0;
static int ai_score;                    /* the last move's, its view */

/* the net game */
static uint64_t wrote_at;
static int net, side, inflight, dropped_seen, net_err, mismatch, broken;
static struct ck_move pend;             /* my move on its way, shown already */
static int has_pend;
static char err_why[16], rules[8];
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
static mv_surface_t *big, *small;       /* the set's 4 pieces in a row: man, king, then the black ones */
static int set_shown = -1;

static uint64_t now_us(void) { return mv_time_us(); }
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng >> 8; }
static const char *kind_name(int k)
{
	static const struct mv_tstr t[3] = { TS(1, "Russian"), TS(2, "International"), TS(3, "English") };
	return TT(t[k]);
}
static const char *kind_small(int k)
{
	static const struct mv_tstr t[3] = { TS(4, "Russian rules"), TS(5, "international rules"), TS(6, "English rules") };
	return TT(t[k]);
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
		if (sscanf(ln, "checkers.level = %d", &a) == 1 && a >= 0 && a <= 2) level = a;
		else if (sscanf(ln, "checkers.rules = %d", &a) == 1 && a >= 0 && a <= 2) kind = a;
		else if (sscanf(ln, "checkers.opp = %d", &a) == 1 && a >= 0 && a <= OPP_JOIN) choice = a;
		else if (sscanf(ln, "checkers.color = %d", &a) == 1 && a >= 0 && a <= 2) color = a;
		else if (sscanf(ln, "checkers.sound = %d", &a) == 1) sound = a != 0;
		else if (sscanf(ln, "checkers.hints = %d", &a) == 1) hints = a != 0;
		else if (sscanf(ln, "checkers.set = %d", &a) == 1 && a >= 0 && a <= 2) set = a;
		else if (sscanf(ln, "checkers.ai.%d = %d %d %d", &d, &a, &b, &c) == 4 && d >= 0 && d <= 22 && d % 10 < 3) { int *v = ai_v[d / 10][d % 10]; v[0] = a; v[1] = b; v[2] = c; }
		else if (sscanf(ln, "checkers.vs.%8s = %d %d %d%n", id, &a, &b, &c, &d) == 4 && nscore < NSCORE) {
			struct vs *v = &score[nscore++];
			snprintf(v->id, sizeof v->id, "%s", id);
			v->v[0] = a; v->v[1] = b; v->v[2] = c;
			const char *nm = ln + d;
			while (*nm == ' ') nm++;
			snprintf(v->name, sizeof v->name, "%s", nm);
		} else if (!strncmp(ln, "checkers.done =", 15)) {
			const char *q = ln + 15;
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
	int p = snprintf(out, sizeof out, "checkers.level = %d\ncheckers.rules = %d\ncheckers.opp = %d\ncheckers.color = %d\ncheckers.sound = %d\ncheckers.hints = %d\ncheckers.set = %d\n",
	                 level, kind, choice, color, sound, hints, set);
	for (int k = 0; k < 9; k++) { const int *v = ai_v[k / 3][k % 3]; p += snprintf(out + p, sizeof out - (size_t)p, "checkers.ai.%d%d = %d %d %d\n", k / 3, k % 3, v[0], v[1], v[2]); }
	for (int k = 0; k < nscore && p < (int)sizeof out - 90; k++)
		p += snprintf(out + p, sizeof out - (size_t)p, "checkers.vs.%s = %d %d %d %s\n", score[k].id, score[k].v[0], score[k].v[1], score[k].v[2], score[k].name);
	p += snprintf(out + p, sizeof out - (size_t)p, "checkers.done =");
	for (int k = 0; k < 12 && done_codes[k][0] && p < (int)sizeof out - 16; k++) p += snprintf(out + p, sizeof out - (size_t)p, " %s", done_codes[k]);
	snprintf(out + p, sizeof out - (size_t)p, "\n");
	gc_save("checkers.", out);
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
static int my_color(void) { return two_here() ? G.side : me; }   /* who moves at this computer */
static int can_move(void)
{
	if (phase != PH_PLAY || thinking() || inflight || net_err || mismatch || broken) return 0;
	if (net && NS.state != MG_PLAY) return 0;
	return two_here() || G.side == me;
}
static int view(void) { return (two_here() ? 0 : me) ^ flip; }   /* 1: black below */
static int can_back(void) { return !net && phase == PH_PLAY && G.ply >= (two_here() || (thinking() && G.side != me) ? 1 : 2); }
static int can_offer(void)
{
	if (phase != PH_PLAY || offer >= 0) return 0;
	if (net) return NS.state == MG_PLAY && !net_err && !mismatch && !broken;
	return two_here() || (can_move() && G.ply > 1);
}
static const char *name_me(void) { return two_here() ? T(10, "White") : gu_nick[0] ? gu_nick : T(12, "You"); }
static const char *name_opp(void)
{
	return two_here() ? T(11, "Black") : net ? (opp_name[0] ? opp_name : T(13, "The opponent")) : T(14, "Computer");
}

/* the moves of the position (every way of a take) while it is mine: the marks, the clicks */
static struct ck_move all[CK_MOVES];
static int nall;

/* ---------------------------------------------------------------- the test's dump */
static int dump_owed;
static void dump(void)
{
	if (!dump_file) return;
	static char b[1400];
	struct vs *v = net && NS.opp_id[0] ? score_of(NS.opp_id, 0) : 0;
	int n = snprintf(b, sizeof b, "phase=%d opp=%d side=%d me=%d ply=%ld how=%d winner=%d can=%d sel=%d jumps=%d rules=%d offer=%d my_offer=%d refused=%d think=%d flip=%d set=%d level=%d net=%d code=%s applied=%ld inflight=%d err=%d broken=%d mismatch=%d counted=%d st=%d next=%d ai_ms=%d scroll=%d draw_ms=%d drag_ms=%d\nvs=%d,%d,%d\nai=%d,%d,%d\nmoves=",
		phase, opp, G.side, me, (long)G.ply, how, winner, can_move(), sel, ntrail, G.rules, offer, my_offer, refused, thinking(), flip, set, level, net, code,
		(long)applied, inflight, net_err, broken, mismatch, counted, NS.state, net && NS.next[0], ai_ms, scroll, draw_ms, drag_ms,
		v ? v->v[0] : 0, v ? v->v[1] : 0, v ? v->v[2] : 0, ai_v[G.rules][level][0], ai_v[G.rules][level][1], ai_v[G.rules][level][2]);
	for (int32_t i = G.ply > 30 ? G.ply - 30 : 0; i < G.ply; i++) n += snprintf(b + n, sizeof b - (size_t)n, "%s ", said[i]);
	char t[CK_TEXT] = "-";              /* a move the test may make: the first one, each jump named */
	if (nall) ck_text(&G, &all[0], 1, t, sizeof t);
	n += snprintf(b + n, sizeof b - (size_t)n, "\nhint=%s\nend=1\n", t);
	int32_t fd = mv_open(dump_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	dump_owed = fd < 0;                 /* the test reading it just now: written again on the next turn of the loop */
	if (fd >= 0) { dump_owed = mv_write(fd, b, (uint32_t)n) != n; mv_close(fd); }
}

/* ---------------------------------------------------------------- the pieces' pictures */
static void set_load(void)              /* checkers.set (tools/mkckset.py): the chosen set into video memory */
{
	static const uint8_t side_of[3] = { 50, 40, SM };
	static uint16_t band[4 * 50 * 10];
	static int shown_n;
	if (set_shown == set && shown_n == G.n) return;
	set_shown = set;
	shown_n = G.n;
	if (big) mv_surface_free(big);
	big = mv_surface_new((uint32_t)(4 * SQ), (uint32_t)SQ, MV_FMT_ARGB4444, 0);
	if (!small) small = mv_surface_new(4 * SM, SM, MV_FMT_ARGB4444, 0);
	int32_t fd = mv_open(SETFILE, MV_O_RDONLY, 0);
	uint8_t h[16];
	const int32_t one = 4 * (50 * 50 + 40 * 40 + SM * SM) * 2;
	int ok = big && small && fd >= 0 && mv_read(fd, h, 16) == 16 && !memcmp(h, "MVCHECK1", 8) && h[9] == 3 && h[11] == 50 && h[13] == 40 && h[15] == SM;
	if (ok) mv_seek(fd, 16 + (int64_t)set * one, MV_SEEK_SET, 0);
	for (int k = 0; k < 3 && ok; k++) {
		int z = side_of[k];
		mv_surface_t *f = k == 2 ? small : z == SQ ? big : 0;
		for (int y = 0, r; y < z && ok; y += r) {
			r = z - y < 10 ? z - y : 10;
			ok = mv_read(fd, band, (uint32_t)(4 * z * r * 2)) == 4 * z * r * 2;
			if (ok && f) mv_put(f, 0, y, band, 4 * z, r, 4 * z * 2, MV_FMT_ARGB4444);
		}
	}
	if (fd >= 0) mv_close(fd);
	if (!ok) {                          /* no file: letters (piece_at) */
		if (big) mv_surface_free(big);
		if (small) mv_surface_free(small);
		big = small = 0;
	}
}
static void piece_at(mv_surface_t *s, int x, int y, int p, int tiny)
{
	mv_surface_t *f = tiny ? small : big;
	int z = tiny ? SM : SQ, k = (p & 3) - 1 + (p >> 2) * 2;
	if (f) { mv_blend(s, x, y, f, &(mv_rect_t){ (int16_t)(k * z), 0, (int16_t)z, (int16_t)z }); return; }
	mv_text(s, tiny ? r13 : b24, x + z / 2 - 8, y + z / 2 + 8, (p & 3) == CK_WK ? "K" : "O", 1, (mv_color_t)(p >> 2 ? 0xFF000000u : 0xFFFFFFFFu));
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
static void sq_xy(int q, int *x, int *y)        /* a cell (ck_cell) */
{
	int f = q % 12 - 1, r = q / 12 - 1;
	*x = BX + SQ * (view() ? N - 1 - f : f);
	*y = BY + SQ * (view() ? N - 1 - r : r);
}
static int sq_at(int x, int y)          /* -1: not on the board */
{
	if (x < BX || y < BY || x >= BX + N * SQ || y >= BY + N * SQ) return -1;
	int f = (x - BX) / SQ, r = (y - BY) / SQ;
	return view() ? ck_cell(&G, N - 1 - f, N - 1 - r) : ck_cell(&G, f, r);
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
	else if (two_here()) st = G.side ? T(22, "Black to move") : T(21, "White to move");
	else st = tm ? T(23, "Your turn") : net ? T(24, "Their turn") : T(25, "Thinking…");
	int lit = lit_a || (two_here() && on);
	tw = mv_text_width(b13, st, -1);
	rect(s, rx - tw - 16, 6, tw + 16, 22, lit ? C_BADGE : C_BADGE2);
	frame(s, rx - tw - 16, 6, tw + 16, 22, lit ? C_ACC_L : C_LINE);
	mv_text(s, b13, rx - tw - 8, 22, st, -1, (mv_color_t)(lit ? C_ACC : C_TXT));
}
static void look(void) { nall = can_move() && !has_pend ? ck_legal(&G, all, 1) : 0; }
static int goes(const struct ck_move *m, int at[2])     /* it is the picked piece's, by the jumps named: where the next ones are in via */
{
	int k = 0;
	if (m->from != sel) return 0;
	for (int i = 0; i < m->n && k < ntrail; i++) if (m->via[i] == trail[k] && ++k == ntrail) at[0] = i + 1;
	if (!ntrail) at[0] = 0;
	at[1] = m->n;
	return k == ntrail;
}
static struct { int from, shown, lf, lt; uint8_t go[CK_CELLS]; } bd;    /* what square() marks (board()): 1 a dot, 2 can take, 3 jumped to */
static void square(mv_surface_t *s, int q)
{
	int light = !((q / 12 + q % 12) & 1), p = G.b[q], x, y;
	if (has_pend) {                         /* my move before the server has it: the piece there already */
		if (q == pend.from) p = 0;
		for (int i = 0; i < pend.n; i++) if (q == pend.cap[i]) p = 0;
		if (q == pend.to) p = G.b[pend.from] + pend.king;
	}
	uint32_t c = light ? C_LIGHT : C_DARK;
	if (bd.shown && (q == bd.lf || q == bd.lt)) c = C_LAST_D;
	if (q == bd.from || bd.go[q] == 3) c = C_SEL;
	sq_xy(q, &x, &y);
	rect(s, x, y, SQ, SQ, c);
	if (bd.go[q] == 2) for (int k = 0; k < 3; k++) frame(s, x + k, y + k, SQ - 2 * k, SQ - 2 * k, C_MUST);
	if (p && !(dragged && q == drag)) piece_at(s, x, y, p, 0);
	if (bd.go[q] == 1) {
		rect(s, x + SQ / 2 - 6, y + SQ / 2 - 4, 12, 8, C_DOT);
		rect(s, x + SQ / 2 - 4, y + SQ / 2 - 6, 8, 12, C_DOT);
		rect(s, x + SQ / 2 - 5, y + SQ / 2 - 5, 10, 10, C_DOT);
	}
	if (q == cur) { frame(s, x, y, SQ, SQ, C_ACC); frame(s, x + 1, y + 1, SQ - 2, SQ - 2, C_ACC); }
}
static int held_x, held_y;              /* where the dragged piece is drawn: its corner, kept on the board */
static int on_board(int v, int b) { v -= SQ / 2; return v < b ? b : v > b + (N - 1) * SQ ? b + (N - 1) * SQ : v; }
static void held(mv_surface_t *s)
{
	held_x = on_board(drag_x, BX);
	held_y = on_board(drag_y, BY);
	piece_at(s, held_x, held_y, G.b[drag], 0);
}
static void drag_draw(void)             /* the pointer moved with the piece: the squares it was over, the piece */
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s || drag < 0) return;
	uint64_t t0 = now_us();
	int ox = held_x, oy = held_y, x, y;
	for (int r = 0; r < N; r++)
		for (int f = 0; f < N; f++) {
			int q = ck_cell(&G, f, r);
			sq_xy(q, &x, &y);
			if (x < ox + SQ && ox < x + SQ && y < oy + SQ && oy < y + SQ) square(s, q);
		}
	held(s);
	x = ox < held_x ? ox : held_x;
	y = oy < held_y ? oy : held_y;
	mv_rect_t r = { (int16_t)x, (int16_t)y, (int16_t)((ox > held_x ? ox : held_x) + SQ - x), (int16_t)((oy > held_y ? oy : held_y) + SQ - y) };
	mv_win_update(w, &r);
	int ms = (int)((now_us() - t0) / 1000);
	if (ms > drag_ms) drag_ms = ms;
}
static void board(mv_surface_t *s)
{
	char t[4];
	look();
	bd.from = sel;
	bd.shown = has_pend || G.ply;
	if (bd.shown) { bd.lf = has_pend ? pend.from : G.u[G.ply - 1].from; bd.lt = has_pend ? pend.to : G.u[G.ply - 1].to; }
	memset(bd.go, 0, sizeof bd.go);
	for (int i = 0; i < nall && hints; i++) {
		int at[2];
		if (all[i].n && all[i].from != sel) bd.go[all[i].from] = 2;
		if (!goes(&all[i], at)) continue;
		if (!all[i].n) bd.go[all[i].to] = 1;
		for (int k = at[0]; k < at[1]; k++) bd.go[all[i].via[k]] = 1;
	}
	for (int k = 0; k < ntrail; k++) bd.go[trail[k]] = 3;
	frame(s, BX - 1, BY - 1, N * SQ + 2, N * SQ + 2, C_EDGE);
	for (int r = 0; r < N; r++) for (int f = 0; f < N; f++) square(s, ck_cell(&G, f, r));
	for (int k = 0; k < N; k++) {
		int v = view() ? N - 1 - k : k, cx = BX + SQ * k + SQ / 2, cy = BY + SQ * k + SQ / 2 + 4;
		if (G.rules == CK_RU) {
			t[0] = (char)('a' + v); t[1] = 0;
			ctext(s, r12, cx, BY + 8 * SQ + 15, t, C_DIM);
			t[0] = (char)('8' - v);
			ctext(s, r12, BX - 10, cy, t, C_DIM);
			continue;
		}
		/* the squares' numbers: the edge rows' under and over the board, at the left each row's leftmost */
		int top = view() ? N - 1 : 0;
		if ((v + top) & 1) { ck_name(&G, ck_cell(&G, v, top), t); ctext(s, r12, cx, BY - 2, t, C_DIM); }
		else { ck_name(&G, ck_cell(&G, v, N - 1 - top), t); ctext(s, r12, cx, BY + N * SQ + 12, t, C_DIM); }
		if (k) { ck_name(&G, ck_cell(&G, view() ? N - 1 - (v & 1) : !(v & 1), v), t); ctext(s, r12, BX - 12, cy, t, C_DIM); }
	}
	if (dragged && drag >= 0) held(s);
}
static void taken(mv_surface_t *s, int by, int y)   /* what that colour took: on the board's colour, white ones are lost on the window's */
{
	int men = (N == 10 ? 20 : 12) - G.men[by ^ 1] - G.kings[by ^ 1], st = 15;
	if (start_fen) {                    /* a position set up: what the moves took */
		men = 0;
		for (int32_t i = 0; i < G.ply; i++) if (G.u[i].pc >> 2 == by) men += G.u[i].n;
	}
	if (men < 1) return;
	if ((men - 1) * st + SM + 2 > PW) st = (PW - SM - 2) / (men - 1);
	rect(s, PX, y - 1, (men - 1) * st + SM + 2, SM + 2, C_DARK);
	for (int k = 0; k < men; k++) piece_at(s, PX + 1 + k * st, y, by ? CK_WM : CK_BM, 1);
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
			mv_text(s, fn, x, y + 14, said[i], mv_text_fit(fn, said[i], -1, 76), (mv_color_t)C_TXT);
		}
	}
}
static const char *how_text(void)
{
	switch (how) {
	case CK_TAKEN: return T(30, "Every piece is taken");
	case CK_BLOCKED: return T(31, "No move is left");
	case CK_REP3: return T(32, "The position three times");
	case CK_KINGS: return T(33, "Too many moves of kings only");
	case CK_FEW: return T(34, "Too few pieces to win");
	case CK_LONG: return T(35, "The game is too long");
	case E_TIME: return T(36, "No move for 7 days");
	case E_AGREED: return T(37, "By agreement");
	case E_FALSE: return T(9, "The game is not counted");
	}
	if (two_here()) return winner ? T(39, "White gave up") : T(38, "Black gave up");
	return winner == me ? T(40, "The opponent gave up") : T(41, "You gave up");
}
static void end_panel(mv_surface_t *s)
{
	int y = LY + 152, cx = PX + PW / 2;
	rect(s, PX + 1, y, PW - 2, 131, TH(0xFFF6F8FCu, 0xFF1C2536u));
	rect(s, PX + 1, y, PW - 2, 1, C_LINE);
	const char *hd = how == E_FALSE ? T(8, "Not an honest game") : winner < 0 ? T(44, "A draw") : two_here() ? (winner ? T(46, "Black won") : T(45, "White won")) : winner == me ? T(42, "You won!") : T(43, "You lost");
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
	const char *cl = (two_here() ? G.side : me) ? T(64, "black") : T(63, "white");
	int on = phase == PH_PLAY;
	if (on && broken) { snprintf(t, (size_t)size, "%s", T(65, "The opponent sent a wrong move: the game cannot go on (Game: Give up)")); return; }
	if (mismatch) { snprintf(t, (size_t)size, "%s", T(66, "The server's end of the game does not follow from the moves: not counted")); return; }
	if (on && net_err) { snprintf(t, (size_t)size, T(67, "The server refused the move (%s): the game cannot go on (Game: Give up)"), err_why); return; }
	if (ways && sel >= 0) { snprintf(t, (size_t)size, "%s", T(79, "Two ways lead there: name the squares between")); return; }
	if (ntrail) { snprintf(t, (size_t)size, "%s", T(68, "Jump on: the next square (the same one again: the take ends here; Esc: from the start)")); return; }
	if (my_offer && on) { snprintf(t, (size_t)size, "%s", T(69, "The draw offer goes with your move")); return; }
	if (refused && on && !thinking()) { snprintf(t, (size_t)size, "%s", T(70, "The computer does not agree to a draw")); return; }
	int p;
	if (net) p = snprintf(t, (size_t)size, T(71, "Game %s · %s"), code, name_opp());
	else if (nall && all[0].n && on && can_move()) p = snprintf(t, (size_t)size, "%s", T(78, "A take is a must"));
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
	taken(s, view() ? 0 : 1, PY);
	taken(s, view() ? 1 : 0, PY + 318);
	list(s, ask_me ? 196 : 284);
	if (ask_me) {
		int y = LY + 202;
		char t[100];
		rect(s, PX, y, PW, 78, TH(0xFFF0F8F0u, 0xFF1E3A2Au));
		frame(s, PX, y, PW, 78, C_GREEN);
		if (two_here()) snprintf(t, sizeof t, "%s", offer ? T(51, "Black offers a draw") : T(50, "White offers a draw"));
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
static void sfx(int what)               /* 0 won, 1 lost, 2 a check to me */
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
	sel = drag = offer = -1;
	dragged = my_offer = scroll = ntrail = 0;
	sfx(two_here() || winner == me || winner < 0 ? 0 : 1);
	if (!net) count_end();
}
static void apply(struct ck_move m)     /* a legal move onto the board, its text into the list, the end seen */
{
	char t[CK_TEXT];
	ck_text(&G, &m, 0, t, sizeof t);
	snprintf(said[G.ply], sizeof said[0], "%s", t);
	ck_make(&G, &m);
	sel = drag = offer = -1;
	dragged = scroll = refused = has_pend = ntrail = ways = 0;
	int st = ck_state(&G);
	if (st) ended(st, st <= CK_BLOCKED ? G.side ^ 1 : -1);
}
static int32_t think(void *arg)
{
	(void)arg;
	if (!ck_think(&A, &ask, &ans)) ans.m.from = ans.m.to = 0;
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
	static const struct { uint32_t nodes; int noise; } L[3] = { { 200, 60 }, { 2000, 4 }, { 10000, 4 } };
	if (net || opp != OPP_AI || phase != PH_PLAY || G.side == me || thinking()) return;
	A = G;
	ask = (struct ck_ask){ G.n == 10 ? L[level].nodes * 2 / 3 : L[level].nodes, 0, L[level].noise, tt, tbits, rnd() | 1, &ai_stop };
	ai_stop = ai_done = 0;
	ai_t0 = now_us();
	struct mv_spawn sp = { sizeof sp, think, 0, 24576, -1, { 0, 0, 0 }, "checkers engine" };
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
	if (ans.m.from == ans.m.to) return 0;
	ai_score = ans.score;
	apply(ans.m);
	return 1;
}
static void game_reset(void)
{
	ai_quit();
	sel = cur = drag = offer = -1;
	ntrail = dragged = my_offer = refused = scroll = flip = has_pend = ai_score = 0;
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
	if (!start_fen || !ck_fen(&G, kind, start_fen)) ck_start(&G, kind);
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
		char t[CK_TEXT + 4];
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
		struct ck_move m;
		if (of) t[l - 2] = 0;
		if (col != G.side || !ck_parse(&G, t, &m)) { broken = 1; continue; }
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
static const char *const KIND[3] = { "russian", "international", "english" };
static int rules_of(const char *s, int *black)  /* "russian,white": -1 not such */
{
	for (int k = 0; k < 3; k++) {
		size_t l = strlen(KIND[k]);
		if (strncmp(s, KIND[k], l) || s[l] != ',') continue;
		*black = !strcmp(s + l + 1, "black");
		return *black || !strcmp(s + l + 1, "white") ? k : -1;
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
	snprintf(rules, sizeof rules, "%s", rl);
	side = sd;
	int bl;
	ck_start(&G, rules_of(rl, &bl));
	me = bl ^ sd;                       /* the rules' colour: the inviter's */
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

static void play(struct ck_move m)      /* a legal move of the side here */
{
	if (!net) {
		apply(m);
		ai_start();
		return;
	}
	char t[CK_TEXT + 4];
	ck_text(&G, &m, 1, t, CK_TEXT);
	ck_make(&G, &m);                    /* looked at: does it end the game */
	int st = ck_state(&G);
	ck_unmake(&G);
	if (my_offer && !st) strcat(t, " =");
	net_write(t, st ? -1 : me ^ 1, st && st <= CK_BLOCKED ? me : st ? -1 : -2);
	if (!inflight) return;
	pend = m;
	has_pend = 1;
	my_offer = 0;
	sel = offer = -1;
	ntrail = 0;
}
static int own(int q) { return q > 0 && G.b[q] && G.b[q] < 8 && G.b[q] >> 2 == my_color(); }
/* a square named for the picked piece: 2 its move made, 1 a jump of a take named, 0 no such move. The last square plays
 * at once when every move through it that ends there leaves one board; else jump by jump, the same square again ends it */
static int step(int q)
{
	ways = 0;
	int some = 0, other = 0, here = -1, two = 0, again = ntrail && trail[ntrail - 1] == q;
	for (int i = 0; i < nall; i++) {
		int at[2], in = 0;
		if (!goes(&all[i], at)) continue;
		if (!all[i].n) { if (all[i].to == q) { play(all[i]); return 2; } continue; }
		if (again && at[0] == at[1]) in = 1;
		for (int k = at[0]; k < at[1]; k++) in |= all[i].via[k] == q;
		if (!in) continue;
		some = 1;
		if (all[i].to != q) { other |= !again; continue; }
		if (here < 0) here = i; else if (!ck_same_move(&all[here], &all[i])) two = 1;
	}
	if (!some) return 0;
	if (here >= 0 && !two && !other) { play(all[here]); return 2; }
	if (here >= 0 && !other) { ways = 1; return 1; }
	if (again || ntrail == CK_CAP) return 0;
	trail[ntrail++] = (uint8_t)q;
	return 1;
}
static void pick(int q)                 /* a click on a square (or Enter on it) */
{
	if (!can_move()) return;
	look();
	if (sel >= 0 && q > 0 && step(q)) return;
	ntrail = 0;
	sel = own(q) && q != sel ? q : -1;
}
static void back(void)                  /* «Ход назад»: here only; against the computer to my move before */
{
	if (!can_back()) return;
	ai_quit();
	int n = two_here() || G.side != me ? 1 : 2;
	while (n-- && G.ply) ck_unmake(&G);
	sel = offer = -1;
	refused = scroll = ntrail = 0;
	ai_start();                         /* (black against the computer's first move) */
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
	else if (ai_score < 0 || (G.ply > 80 && ai_score < 30)) ended(E_AGREED, -1);   /* the computer takes it when it stands worse */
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
	static char o[CK_MAX * 14];
	int p = 0;
	for (int32_t i = 0; i < G.ply && p < (int)sizeof o - 48; i++) {
		long n = (long)i;
		if (!(n & 1)) p += snprintf(o + p, sizeof o - (size_t)p, "%ld. ", n / 2 + 1);
		p += snprintf(o + p, sizeof o - (size_t)p, "%s ", said[i]);
	}
	if (phase == PH_END) p += snprintf(o + p, sizeof o - (size_t)p, "%s", winner < 0 ? "1/2-1/2" : winner == G.begins ? "1-0" : "0-1");
	while (p && o[p - 1] == ' ') p--;
	if (p) mv_clip_put("text/plain;charset=utf-8", o, (uint32_t)p);
}

/* ---------------------------------------------------------------- the shared net dialogs' hooks (gameui.h) */
static int rules_ok(const char *s) { int b; return rules_of(s, &b) >= 0; }
static const char *net_rules(int k, int black)
{
	static char t[24];
	snprintf(t, sizeof t, "%s,%s", KIND[k], black ? "black" : "white");
	return t;
}
static void peek_line(char *t, int size, const char *rl, const char *by)
{
	int b, k = rules_of(rl, &b);
	if (k < 0) k = 0;
	snprintf(t, (size_t)size, b ? T(76, "Checkers (%s), you play white · invited by %s") : T(77, "Checkers (%s), you play black · invited by %s"), kind_small(k), by);
}
static const struct gu_game GAME = { "checkers", "CHECKERS", rules_ok, peek_line, net_begin, new_local, net_tick, 0, cfg_write, net_idle };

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
	const char *cl[3] = { T(113, "White"), T(114, "Black"), T(115, "By chance") };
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
static void again(void)                 /* the end's first button: a rematch over the net with the colours changed, another game here */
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
		mv_text(s, b13, 80, 34, T(0, "Checkers"), -1, (mv_color_t)C_TXT);
		mv_text(s, r13, 80, 54, T(121, "With the computer, together or over the net"), -1, (mv_color_t)C_DIM);
		mv_text(s, r13, 80, 72, T(122, "Russian, international, English rules"), -1, (mv_color_t)C_DIM);
		mv_text(s, r13, 80, 90, T(123, "The pieces: lidraughts.org"), -1, (mv_color_t)C_DIM);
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
enum { M_NEW = 1001, M_INVITE, M_JOIN, M_GAMES, M_RECORDS, M_BACK, M_DRAW, M_RESIGN, M_FLIP, M_HINTS, M_SOUND, M_SET, M_SET2, M_SET3, M_COPY, M_CLOSE, M_ABOUT,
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
	item(T(87, "Turn the board"), M_FLIP, 0, 1, 0x09, 0);           /* F */
	item(T(88, "Show the moves"), M_HINTS, 0, 1, 0, 0);
	item(T(89, "Sound"), M_SOUND, 0, 1, 0, 0);
	item("", M_SEP + 2, MV_MENU_SEP, 1, 0, 0);
	item(T(91, "Pieces: Classic"), M_SET, 0, 1, 0, 0);
	item(T(92, "Pieces: Wooden"), M_SET2, 0, 1, 0, 0);
	item(T(93, "Pieces: Solid"), M_SET3, 0, 1, 0, 0);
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
	mv_win_menu_state(w, M_HINTS, hints ? MV_MENU_CHECKED : 0);
	for (int k = 0; k < 3; k++) mv_win_menu_state(w, (uint32_t)(M_SET + k), set == k ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_BACK, can_back() ? 0 : MV_MENU_OFF);
	mv_win_menu_state(w, M_DRAW, (can_offer() ? 0 : MV_MENU_OFF) | (my_offer ? MV_MENU_CHECKED : 0));
	mv_win_menu_state(w, M_RESIGN, phase == PH_PLAY ? 0 : MV_MENU_OFF);
	mv_win_menu_state(w, M_COPY, G.ply ? 0 : MV_MENU_OFF);
}

/* ---------------------------------------------------------------- input */
static void on_key(const struct mv_event *e)
{
	int d = view() ? -1 : 1;
	if (e->key == 0x29) { if (ntrail) ntrail = 0; else sel = cur = -1; return; }   /* Esc */
	if (e->key >= 0x4F && e->key <= 0x52) {
		static const int8_t st[4] = { 1, -1, 12, -12 };         /* Right, Left, Down, Up */
		if (cur < 0) { cur = sel >= 0 ? sel : view() ? ck_cell(&G, N - 1 - 3, 2) : ck_cell(&G, 2, N - 3); return; }
		int q = cur + st[e->key - 0x4F] * d;
		if (G.b[q] != 8) cur = q;
		return;
	}
	if ((e->key == 0x28 || e->key == 0x2C || e->key == 0x58) && cur >= 0) pick(cur);        /* Enter, Space */
}
static void title(void)
{
	static char t[120], shown[120];
	if (net && opp_name[0]) snprintf(t, sizeof t, "%s — %s", T(0, "Checkers"), opp_name);
	else snprintf(t, sizeof t, "%s", T(0, "Checkers"));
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
static void press(const struct mv_event *e)
{
	int q = sq_at(e->x, e->y);
	cur = -1;
	if (q < 0 || !can_move()) { sel = -1; ntrail = 0; return; }
	look();
	if (sel >= 0 && step(q)) return;    /* (a king may end where a piece of mine began: its own square) */
	if (own(q)) {                       /* picked at once, perhaps dragged; a second click on it lets it go (release) */
		was_sel = sel == q;
		sel = drag = q;
		ntrail = dragged = 0;
		press_x = drag_x = e->x;
		press_y = drag_y = e->y;
	} else { sel = -1; ntrail = 0; }
}
static void release(const struct mv_event *e)
{
	if (drag < 0) return;
	int from = drag, was = dragged, q = sq_at(e->x, e->y);
	drag = -1;
	dragged = 0;
	if (!was) { if (was_sel) sel = -1; return; }
	look();
	if (q == from || q < 0 || !can_move() || !step(q)) sel = -1;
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
	l10n_cat = mv_cat_open("checkers");
	const char *v;
	uint32_t seed = (uint32_t)mv_time_us();
	if ((v = mv_getenv("CHECKERS_SEED"))) seed = (uint32_t)strtoul(v, 0, 10);
	else { uint8_t e[4]; mv_entropy(e, 4); seed ^= (uint32_t)e[0] << 24 | (uint32_t)e[1] << 16 | (uint32_t)e[2] << 8 | e[3]; }
	rng = seed ? seed : 1;
	gu_server = (v = mv_getenv("CHECKERS_SERVER")) ? v : MG_BASE;
	dump_file = mv_getenv("CHECKERS_DUMP");
	start_fen = mv_getenv("CHECKERS_FEN");
	fast = mv_getenv("CHECKERS_FAST") != 0;
	cfg_read();
	for (tbits = 13; tbits >= 10 && !(tt = calloc((size_t)1 << tbits, sizeof *tt)); tbits--) ;
	if (!tt) tbits = 0;
	th_take();
	fonts();
	struct mv_win_new n = { sizeof n, T(0, "Checkers"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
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
				case M_FLIP: flip = !flip; break;
				case M_HINTS: hints = !hints; cfg_write(); break;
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
			case MV_EV_MOUSE_MOVE:
				if (drag >= 0) {
					drag_x = e.x; drag_y = e.y;
					if (dragged) drag_draw();
					else if ((e.x - press_x) * (e.x - press_x) + (e.y - press_y) * (e.y - press_y) > 36) dragged = dirty = 1;
				}
				break;
			case MV_EV_BUTTON_DOWN: if (e.button == 1) { press(&e); dirty = 1; } break;
			case MV_EV_BUTTON_UP: if (drag >= 0) { release(&e); dirty = 1; } break;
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
