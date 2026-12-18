/* Malvina OS: /disk/Programs/Games/Ships.mvx, «Морской бой» (О21.2, the approved sketch docs/sketches/o21-games.png
 * A-F, icon B). The opponent: the computer (Лёгкий / Обычный / Сильный), a person at this computer (a curtain
 * between the turns: F), or over the net through karabas.uk (MG1: apps/games/mgnet.c; an invitation code, games by
 * correspondence: «Мои партии» E). The game itself: shipcore.c (the rules, the computer, the net game as its log:
 * the fleets hashed at the start, opened and checked at the end). The ships: dragged from the list on the right onto
 * the sea, Space or the right button turns the one in hand, «Случайно», «Очистить», «Готово». A shot: a click on the
 * opponent's sea, or the arrows and Space. Settings: games.cfg ("ships." lines; "net." the player's name and token,
 * shared by the net games). The texts: English, the catalog "ships" (ru: apps/ships/ru.cat).
 * The tests (tests/o21ships): SHIPS_SEED the random numbers, SHIPS_SERVER the game server, SHIPS_DUMP a file of the
 * state, SHIPS_FAST the computer without its pause, SHIPS_NOW the time «Мои партии» show (s). */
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
#include "shipcore.h"
#include "shippics.h"
#include "gamecfg.h"
#include "mgnet.h"

static mv_catalog_t *l10n_cat;

#define C_PAGE 0xFFF7F7F7u
#define C_WHITE 0xFFFFFFFFu
#define C_LINE 0xFFC4CAD4u
#define C_TXT 0xFF1E2228u
#define C_DIM 0xFF646A74u
#define C_STAT 0xFF5A606Au
#define C_SEP 0xFFD6DAE0u
#define C_ACC 0xFF3C5A8Cu
#define C_ACC_L 0xFF9CB4DCu
#define C_SEA 0xFFDCECF8u
#define C_SEA_L 0xFFB2CCE4u
#define C_SHIP 0xFF5C6C88u
#define C_SHIP_T 0xFF7A8AA6u
#define C_SHIP_D 0xFF3C465Au
#define C_SHIP_DT 0xFF5A6478u
#define C_EDGE 0xFF282E3Cu
#define C_HIT 0xFFCE2E28u
#define C_SUNK 0xFFECC4C0u
#define C_DOT 0xFF5A6E8Cu
#define C_HOV 0xFFCEE0F4u
#define C_HOV2 0xFFB0CCF0u
#define C_GREEN 0xFF289646u
#define C_OK_G 0x8096DCA0u
#define C_BAD_G 0x80F09696u
#define C_EMPTY 0xFFD6DAE2u
#define C_EMPTY_E 0xFFBEC4CEu
#define C_WAIT 0xFFC88214u
#define C_CURT 0xFF364664u
#define C_CURT_L 0xFF3C4E6Eu
#define C_CURT_T 0xFFD2DCECu
#define C_CURT_D 0xFFAAB8D0u
#define C_BADGE 0xFFDCE8FAu
#define C_BADGE2 0xFFEEF0F4u

#define CW 598                          /* the window's content */
#define CH 444
#define BAR 34
#define STATUS 24
#define CELL 22
#define SEA0 40                         /* the left sea (this side's), the right one (the opponent's) */
#define SEA1 320
#define SEAY 90
#define FLEETY 336
#define PANX 324                        /* placing: the list of ships */

enum { OPP_AI, OPP_HERE, OPP_INVITE, OPP_JOIN, OPP_RESUME };
enum { PH_NONE, PH_PLACE, PH_PLAY, PH_CURTAIN, PH_END };

static struct sh_game G;
static int opp = OPP_AI, choice = OPP_AI, level = 1, rules = SH_AGAIN, sound = 1;   /* opp: this game's; choice: the dialog's */
static int phase = PH_NONE, view, placing, curtain_to;
static char nick[MG_NICK + 1] = "", nick2[MG_NICK + 1] = "", token[33] = "", opp_name[MG_NICK + 1] = "";
static struct sh_fleet pf;              /* the fleet being placed */
static int hand = -1, hand_v, hand_back_c, hand_back_r, hand_back_v, hand_had, hand_moved;
static int32_t mx = -1, my = -1;
static int hover = -1, kcur = -1;
static uint32_t rng;
static uint64_t ai_at;
static int fast;
static const char *dump_file, *server;
static char letters[10][8];

/* the net game */
static uint64_t wrote_at;               /* my last move written: the answer polled for often a while */
static int note_fails;                  /* the note not kept: tried again after 2, 4, .. 64 s */
static uint64_t note_at;
static int net, inflight, dropped_seen, note_state;   /* note_state: 0 to send, 1 sent, 2 kept, 3 refused */
static int32_t applied;
static char code[8], salt[SH_SALT + 1], note[SH_NOTE];
static struct mn_status NS;
static char peek_rules[44];

static mv_win_t *w;
static mv_ui_t *u;
static int32_t e_rand, e_clear, e_done, e_show;
static mv_font_t *r12, *r13, *b13, *b20, *b24;

static const char *rules_text(int r) { return r & SH_CORNERS ? (r & SH_AGAIN ? "corners,again" : "corners") : (r & SH_AGAIN ? "classic,again" : "classic"); }
static int rules_of(const char *s)      /* -1: not a rules text of this game */
{
	for (int r = 0; r < 4; r++) if (!strcmp(s, rules_text(r))) return r;
	return -1;
}
static uint64_t now_us(void) { return mv_time_us(); }

/* ---------------------------------------------------------------- the settings */
static void cfg_read(void)
{
	static char buf[GC_SIZE];
	char *p = buf, *ln;
	gc_load(buf, sizeof buf);
	while ((ln = gc_line(&p))) {
		int a;
		if (sscanf(ln, "ships.level = %d", &a) == 1 && a >= 0 && a <= 2) level = a;
		else if (sscanf(ln, "ships.rules = %d", &a) == 1 && a >= 0 && a <= 3) rules = a;
		else if (sscanf(ln, "ships.opp = %d", &a) == 1 && a >= 0 && a <= 3) choice = a;
		else if (sscanf(ln, "ships.sound = %d", &a) == 1) sound = a != 0;
		else if (!strncmp(ln, "ships.nick2 = ", 14)) mg_nick(nick2, ln + 14);
		else if (!strncmp(ln, "net.nick = ", 11)) mg_nick(nick, ln + 11);
		else if (!strncmp(ln, "net.token = ", 12) && strlen(ln + 12) == 32) memcpy(token, ln + 12, 33);
	}
}
static void cfg_write(void)
{
	char out[400];
	snprintf(out, sizeof out, "ships.level = %d\nships.rules = %d\nships.opp = %d\nships.sound = %d\nships.nick2 = %s\n",
	         level, rules, choice, sound, nick2);
	gc_save("ships.", out);
	if (nick[0] || token[0]) {
		snprintf(out, sizeof out, "net.nick = %s\nnet.token = %s\n", nick, token);
		gc_save("net.", out);
	}
}

/* ---------------------------------------------------------------- the test's dump */
static void dump(void)
{
	if (!dump_file) return;
	static char b[2048];
	int n = snprintf(b, sizeof b, "phase=%d opp=%d view=%d placing=%d state=%d turn=%d pend=%d killed=%d,%d shots=%d,%d winner=%d how=%d check=%d,%d bad=%d code=%s applied=%ld inflight=%d level=%d rules=%d\n",
	                 phase, opp, view, placing, G.state, G.turn, G.pend, G.killed[0], G.killed[1], G.nshots[0], G.nshots[1],
	                 G.winner, G.how, G.check[0], G.check[1], G.bad, code, (long)applied, inflight, level, rules);
	for (int s = 0; s < 2; s++) {           /* what each side knows of the other's sea: . ? o * # */
		for (int r = 0; r < SH_N; r++) {
			for (int c = 0; c < SH_N; c++) b[n++] = ".o-x#"[G.sea[s][r * SH_N + c]];
			b[n++] = '\n';
		}
		b[n++] = '\n';
	}
	char ft[SH_FLEETTXT];
	sh_fleet_text(phase == PH_PLACE ? &pf : &G.fleet[view], ft);
	n += snprintf(b + n, sizeof b - (size_t)n, "fleet=%s\n", ft);
	int32_t f;
	for (int k = 0; (f = mv_open(dump_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644)) == MV_EBUSY && k < 40; k++) mv_sleep_us(5000);
	if (f >= 0) { mv_write(f, b, (uint32_t)n); mv_close(f); }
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
static const char *name_of(int side)    /* a side's name as this window shows it */
{
	if (opp == OPP_HERE) return side ? (nick2[0] ? nick2 : T(81, "Player 2")) : (nick[0] ? nick : T(80, "Player 1"));
	int me = net ? G.me : 0;
	if (side == me) return nick[0] ? nick : T(82, "You");
	if (net) return opp_name[0] ? opp_name : "—";
	return T(83, "Computer");
}
static int me_side(void) { return net ? G.me : opp == OPP_HERE ? view : 0; }

static void ship_block(mv_surface_t *s, int x0, int y0, const struct sh_ship *sp, int len, int dead)
{
	int x = x0 + sp->c * CELL + 2, y = y0 + sp->r * CELL + 2;
	int ww = (sp->v ? 1 : len) * CELL - 3, hh = (sp->v ? len : 1) * CELL - 3;
	mv_gradient(s, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh }, dead ? C_SHIP_DT : C_SHIP_T, dead ? C_SHIP_D : C_SHIP);
	frame(s, x, y, ww, hh, C_EDGE);
}
static void cross(mv_surface_t *s, int x, int y)       /* a hit: a red X over the cell */
{
	int cx = x + CELL / 2, cy = y + CELL / 2;
	for (int d = 0; d < 2; d++) {
		mv_line(s, cx - 6 + d, cy - 6, cx + 6 + d, cy + 6, (mv_color_t)C_HIT);
		mv_line(s, cx - 6 + d, cy + 6, cx + 6 + d, cy - 6, (mv_color_t)C_HIT);
	}
}
static void dot(mv_surface_t *s, int x, int y) { rect(s, x + CELL / 2 - 2, y + CELL / 2 - 2, 4, 4, C_DOT); }

static void sea_grid(mv_surface_t *s, int x0, int y0)
{
	for (int k = 0; k < SH_N; k++) {
		ctext(s, r12, x0 + k * CELL + CELL / 2, y0 - 5, letters[k], C_DIM);
		char t[4];
		snprintf(t, sizeof t, "%d", k + 1);
		mv_text(s, r12, x0 - 5 - mv_text_width(r12, t, -1), y0 + k * CELL + CELL / 2 + 5, t, -1, (mv_color_t)C_DIM);
	}
	rect(s, x0, y0, SH_N * CELL + 1, SH_N * CELL + 1, C_SEA_L);
	for (int r = 0; r < SH_N; r++)
		for (int c = 0; c < SH_N; c++) rect(s, x0 + c * CELL + 1, y0 + r * CELL + 1, CELL - 1, CELL - 1, C_SEA);
}
static int ship_dead(const struct sh_fleet *f, int k, const uint8_t *hurt)
{
	const struct sh_ship *sp = &f->s[k];
	for (int i = 0; i < sh_len[k]; i++) if (!hurt[(sp->r + (sp->v ? i : 0)) * SH_N + sp->c + (sp->v ? 0 : i)]) return 0;
	return 1;
}
static void sea_own(mv_surface_t *s, int side)          /* side's own sea: its ships, the other's shots */
{
	sea_grid(s, SEA0, SEAY);
	const struct sh_fleet *f = phase == PH_PLACE ? &pf : &G.fleet[side];
	for (int k = 0; k < SH_SHIPS; k++)
		if (f->s[k].on && !(phase == PH_PLACE && k == hand)) ship_block(s, SEA0, SEAY, &f->s[k], sh_len[k], phase != PH_PLACE && ship_dead(f, k, G.hurt[side]));
	if (phase == PH_PLACE) {
		if (hand >= 0 && mx >= SEA0 && my >= SEAY && mx < SEA0 + SH_N * CELL && my < SEAY + SH_N * CELL) {
			int len = sh_len[hand], c = (mx - SEA0) / CELL, r = (my - SEAY) / CELL;
			if (!hand_v && c + len > SH_N) c = SH_N - len;
			if (hand_v && r + len > SH_N) r = SH_N - len;
			int ok = sh_fits(f, hand, c, r, hand_v, G.rules);
			int x = SEA0 + c * CELL + 1, y = SEAY + r * CELL + 1, ww = (hand_v ? 1 : len) * CELL - 1, hh = (hand_v ? len : 1) * CELL - 1;
			rect(s, x, y, ww, hh, ok ? C_OK_G : C_BAD_G);
			frame(s, x, y, ww, hh, ok ? C_GREEN : C_HIT);
		}
		return;
	}
	for (int i = 0; i < SH_CELLS; i++) {
		if (!G.hurt[side][i]) continue;
		int x = SEA0 + i % SH_N * CELL, y = SEAY + i / SH_N * CELL;
		if (sh_ship_at(f, i) >= 0) cross(s, x, y);
		else dot(s, x, y);
	}
}
static void sea_target(mv_surface_t *s, int side)       /* the opponent's sea as side knows it */
{
	sea_grid(s, SEA1, SEAY);
	const uint8_t *k = G.sea[side];
	int my_turn = phase == PH_PLAY && sh_owes(&G, side) == SH_O_SHOOT && !inflight && (opp != OPP_AI || side == 0);
	int hv = my_turn ? (kcur >= 0 ? kcur : hover) : -1;
	if (hv >= 0) {
		int hc = hv % SH_N, hr = hv / SH_N;
		rect(s, SEA1 + 1, SEAY + hr * CELL + 1, SH_N * CELL - 1, CELL - 1, C_HOV);
		rect(s, SEA1 + hc * CELL + 1, SEAY + 1, CELL - 1, SH_N * CELL - 1, C_HOV);
		rect(s, SEA1 + hc * CELL + 1, SEAY + hr * CELL + 1, CELL - 1, CELL - 1, C_HOV2);
	}
	const struct sh_fleet *of = &G.fleet[1 - side];
	if (phase == PH_END && G.known[1 - side])           /* the end: the opponent's fleet shown */
		for (int n = 0; n < SH_SHIPS; n++)
			if (of->s[n].on && !ship_dead(of, n, G.hurt[1 - side])) ship_block(s, SEA1, SEAY, &of->s[n], sh_len[n], 0);
	for (int i = 0; i < SH_CELLS; i++) {             /* the killed ships: pink with a red edge */
		if (k[i] != SH_SUNK) continue;
		int c = i % SH_N, r = i / SH_N;
		if ((c && k[i - 1] == SH_SUNK) || (r && k[i - SH_N] == SH_SUNK)) continue;   /* not a bow */
		int len = 1, v = r + 1 < SH_N && k[i + SH_N] == SH_SUNK;
		while ((v ? r + len : c + len) < SH_N && k[i + (v ? len * SH_N : len)] == SH_SUNK) len++;
		int x = SEA1 + c * CELL + 2, y = SEAY + r * CELL + 2, ww = (v ? 1 : len) * CELL - 3, hh = (v ? len : 1) * CELL - 3;
		rect(s, x, y, ww, hh, C_SUNK);
		frame(s, x, y, ww, hh, C_HIT);
	}
	for (int i = 0; i < SH_CELLS; i++) {
		int x = SEA1 + i % SH_N * CELL, y = SEAY + i / SH_N * CELL;
		if (k[i] == SH_MISS || k[i] == SH_AUTO) dot(s, x, y);
		else if (k[i] == SH_HIT || k[i] == SH_SUNK) cross(s, x, y);
	}
	if (hv >= 0) mv_frame(s, &(mv_rect_t){ (int16_t)(SEA1 + hv % SH_N * CELL), (int16_t)(SEAY + hv / SH_N * CELL), CELL + 1, CELL + 1 }, (mv_color_t)C_ACC);
}
static void fleet_left(mv_surface_t *s, int x, int y, int side_killed, const char *title)
{                                        /* the ships left: of the side whose ships side_killed has killed */
	mv_text(s, r12, x, y, title, -1, (mv_color_t)C_DIM);
	int yy = y + 10;
	for (int n = 4; n >= 1; n--) {
		int xx = x, left = sh_left(&G, side_killed, n);
		for (int k = 0; k < 5 - n; k++) {
			for (int j = 0; j < n; j++) rect(s, xx + j * 11, yy, 10, 10, k < left ? C_SHIP : C_EMPTY);
			xx += n * 11 + 8;
		}
		yy += 14;
	}
}
static void who_bar(mv_surface_t *s)
{
	mv_gradient(s, &(mv_rect_t){ 0, 0, CW, BAR }, 0xFFF8F9FBu, 0xFFE8ECF2u);
	rect(s, 0, BAR - 1, CW, 1, C_LINE);
	int me = me_side(), other = 1 - me, turn_me;
	if (phase == PH_PLACE) turn_me = 1;
	else turn_me = phase == PH_PLAY && (G.pend >= 0 ? G.turn != me : G.turn == me);
	if (opp == OPP_HERE && phase != PH_PLACE) { me = 0; other = 1; turn_me = G.turn == 0; }
	int lit_a = phase == PH_END ? 0 : turn_me, lit_b = phase == PH_END || phase == PH_PLACE ? 0 : !turn_me;
	const char *a = name_of(me), *b = name_of(other);
	int x = 12;
	x += mv_text(s, lit_a ? b13 : r13, x, 22, a, -1, (mv_color_t)(lit_a ? C_ACC : C_TXT)) + 10;
	x += mv_text(s, r13, x, 22, T(84, "against"), -1, (mv_color_t)C_DIM) + 10;
	mv_text(s, lit_b ? b13 : r13, x, 22, b, -1, (mv_color_t)(lit_b ? C_ACC : C_TXT));
	int rx = CW - 12;
	if (net) {                          /* the connection: green, yellow when replies are missed */
		const char *t = NS.net ? T(85, "no connection") : "karabas.uk";
		int tw = mv_text_width(r12, t, -1);
		mv_text(s, r12, rx - tw, 22, t, -1, (mv_color_t)C_DIM);
		rect(s, rx - tw - 14, 13, 8, 8, NS.net ? 0xFFDC961Eu : C_GREEN);
		rx -= tw + 24;
	}
	char st[64];
	if (phase == PH_PLACE) snprintf(st, sizeof st, "%s", T(86, "Placing"));
	else if (phase == PH_END) snprintf(st, sizeof st, "%s", T(87, "Game over"));
	else if (net && NS.state == MG_WAIT) snprintf(st, sizeof st, "%s", T(88, "Waiting"));
	else if (net && G.state == SH_PLACE) snprintf(st, sizeof st, "%s", T(89, "Starting"));
	else if (opp == OPP_HERE) snprintf(st, sizeof st, T(90, "Turn: %s"), name_of(G.turn));
	else snprintf(st, sizeof st, "%s", turn_me ? T(91, "Your turn") : T(92, "Their turn"));
	int tw = mv_text_width(b13, st, -1);
	rect(s, rx - tw - 16, 6, tw + 16, 22, turn_me ? C_BADGE : C_BADGE2);
	frame(s, rx - tw - 16, 6, tw + 16, 22, turn_me ? C_ACC_L : C_LINE);
	mv_text(s, b13, rx - tw - 8, 22, st, -1, (mv_color_t)(turn_me ? C_ACC : C_TXT));
}
static const char *len_name(int len)
{
	return len == 4 ? T(93, "four-decker") : len == 3 ? T(94, "three-decker") : len == 2 ? T(95, "two-decker") : T(96, "one-decker");
}
static void status_text(char *t, int size)
{
	int moves = G.nshots[0] + G.nshots[1];
	if (phase == PH_PLACE) {
		const char *who = opp == OPP_AI ? T(100, "against: the computer") : opp == OPP_HERE ? T(101, "at this computer") : T(102, "over the net");
		snprintf(t, (size_t)size, T(103, "Place the ships: drag them, Space turns · %s"), who);
		return;
	}
	if (phase == PH_CURTAIN) { snprintf(t, (size_t)size, T(104, "Move %d · at this computer"), moves + 1); return; }
	int n = 0;
	if (phase == PH_END) {
		int me = me_side();
		const char *r = G.winner < 0 ? T(105, "Nobody won") :
			opp == OPP_HERE ? (G.winner ? T(106, "Player 2 won") : T(107, "Player 1 won")) :
			G.winner == me ? T(108, "You won!") : T(109, "You lost");
		if (opp == OPP_HERE && G.winner >= 0) { snprintf(t, (size_t)size, T(110, "%s won · F2: a new game"), name_of(G.winner)); return; }
		n = snprintf(t, (size_t)size, "%s", r);
		if (G.how == 1) n += snprintf(t + n, (size_t)(size - n), " · %s", G.winner == me ? T(111, "the opponent gave up") : T(112, "you gave up"));
		if (G.how == 2) n += snprintf(t + n, (size_t)(size - n), " · %s", T(113, "no move for 7 days"));
		if (net && G.how == 0) {
			int o = 1 - me;
			const char *c = G.check[o] == SH_V_OK ? T(114, "the opponent's fleet checked: honest") :
				G.check[o] == SH_V_CHEAT ? T(115, "the opponent's answers do not match the fleet!") : T(116, "the opponent's fleet not opened yet");
			n += snprintf(t + n, (size_t)(size - n), " · %s", c);
		}
		if (!net) snprintf(t + n, (size_t)(size - n), " · %s", T(117, "F2: a new game"));
		return;
	}
	if (net && note_state == 3) { snprintf(t, (size_t)size, "%s", T(145, "The server did not keep the fleet: the game cannot start")); return; }
	if (net && NS.state == MG_WAIT) { snprintf(t, (size_t)size, T(118, "Waiting for the opponent · game %s"), code); return; }
	if (G.bad) { snprintf(t, (size_t)size, "%s", T(119, "The opponent sent a wrong move: the game cannot go on (Game: Give up)")); return; }
	n = snprintf(t, (size_t)size, T(120, "Move %d"), moves + 1);
	if (G.last_res >= 0) {
		static const struct mv_tstr rs[3] = { TS(121, "«Miss»"), TS(122, "«Hit!»"), TS(123, "«Sunk!»") };
		n += snprintf(t + n, (size_t)(size - n), " · %s", TT(rs[G.last_res]));
		if (G.last_res == SH_R_KILL) {
			int c = G.last_cell, sh = G.sea[0][c] == SH_SUNK && G.sea[1][c] != SH_SUNK ? 0 : G.sea[1][c] == SH_SUNK ? 1 : 0;
			int len = 1;
			for (int d = 1; d < 4; d++) {
				int cc = c % SH_N, rr = c / SH_N;
				len += (cc + d < SH_N && G.sea[sh][c + d] == SH_SUNK) + (cc - d >= 0 && G.sea[sh][c - d] == SH_SUNK) +
				       (rr + d < SH_N && G.sea[sh][c + d * SH_N] == SH_SUNK) + (rr - d >= 0 && G.sea[sh][c - d * SH_N] == SH_SUNK);
			}
			n += snprintf(t + n, (size_t)(size - n), " — %s", len_name(len > 4 ? 4 : len));
		}
	}
	if (net || opp == OPP_AI) n += snprintf(t + n, (size_t)(size - n), " · ");
	if (net) snprintf(t + n, (size_t)(size - n), T(124, "game %s"), code);
	else if (opp == OPP_AI) {
		static const struct mv_tstr lv[3] = { TS(125, "easy"), TS(126, "normal"), TS(127, "strong") };
		snprintf(t + n, (size_t)(size - n), T(128, "against: the computer (%s)"), TT(lv[level]));
	}
}
static void status_draw(mv_surface_t *s)
{
	char t[240];
	status_text(t, sizeof t);
	rect(s, 0, CH - STATUS, CW, STATUS, C_PAGE);
	rect(s, 0, CH - STATUS, CW, 1, C_SEP);
	mv_text(s, r12, 8, CH - STATUS + 16, t, mv_text_fit(r12, t, -1, CW - 16), (mv_color_t)C_STAT);
}
static void panel(mv_surface_t *s)      /* placing: the ships left to place */
{
	rect(s, 300, 60, 1, 250, C_LINE);
	mv_text(s, b13, PANX, 62, T(130, "Ships"), -1, (mv_color_t)C_TXT);
	for (int row = 0; row < 4; row++) {
		int n = 4 - row, total = row + 1, left = 0;
		for (int k = 0; k < SH_SHIPS; k++) left += sh_len[k] == n && !pf.s[k].on;   /* the one in hand too */
		int yy = 82 + 30 * row;
		for (int j = 0; j < n; j++) {
			rect(s, PANX + j * 19, yy, 18, 18, left ? C_SHIP : C_EMPTY);
			frame(s, PANX + j * 19, yy, 18, 18, left ? C_EDGE : C_EMPTY_E);
		}
		char t[16];
		if (left) snprintf(t, sizeof t, "× %d", left);
		else snprintf(t, sizeof t, "%s", total > 1 ? T(131, "all") : T(132, "placed"));
		mv_text(s, r13, PANX + 90, yy + 14, t, -1, (mv_color_t)(left ? C_TXT : C_DIM));
	}
	mv_text(s, r12, PANX, 296, G.rules & SH_CORNERS ? T(133, "The ships may touch by the corners.") : T(134, "The ships do not touch, even by the corners."), -1, (mv_color_t)C_DIM);
}
static void curtain(mv_surface_t *s)
{
	rect(s, 0, BAR + 1, CW, CH - BAR - 1 - STATUS, C_CURT);
	for (int y = BAR + 1; y < CH - STATUS; y += 6) rect(s, 0, y, CW, 1, C_CURT_L);
	char t[120];
	int to = curtain_to;
	snprintf(t, sizeof t, G.state == SH_PLACE ? T(140, "%s places the ships") : T(141, "%s's turn"), name_of(to));
	ctext(s, b20, CW / 2, 150, t, C_WHITE);
	if (G.state == SH_PLACE) snprintf(t, sizeof t, T(144, "%s, look away: %s places the ships."), name_of(1 - to), name_of(to));
	else snprintf(t, sizeof t, T(142, "%s, look away: %s's sea opens now."), name_of(1 - to), name_of(to));
	ctext(s, r13, CW / 2, 180, t, C_CURT_T);
	ctext(s, r12, CW / 2, 264, T(143, "or Space"), C_CURT_D);
}
static void redraw(void)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	if (u) {
		mv_ui_show(u, e_rand, phase == PH_PLACE);
		mv_ui_show(u, e_clear, phase == PH_PLACE);
		mv_ui_show(u, e_done, phase == PH_PLACE);
		mv_ui_show(u, e_show, phase == PH_CURTAIN);
		int all = 1;
		for (int k = 0; k < SH_SHIPS; k++) all &= pf.s[k].on && k != hand;
		mv_ui_enable(u, e_done, all);
	}
	mv_fill(s, 0, (mv_color_t)C_PAGE);
	who_bar(s);
	if (phase == PH_CURTAIN) {
		curtain(s);
	} else if (phase != PH_NONE) {
		int me = me_side();
		mv_text(s, b13, SEA0, 62, phase == PH_PLACE && opp == OPP_HERE ? name_of(placing) : T(135, "Your sea"), -1, (mv_color_t)C_TXT);
		sea_own(s, phase == PH_PLACE ? placing : me);
		if (phase == PH_PLACE) panel(s);
		else {
			mv_text(s, b13, SEA1, 62, T(136, "The opponent's sea"), -1, (mv_color_t)C_TXT);
			sea_target(s, me);
			fleet_left(s, SEA1, FLEETY, me, T(137, "Left to the opponent"));
			fleet_left(s, SEA0, FLEETY, 1 - me, T(138, "Your ships"));
		}
	}
	status_draw(s);
	if (u) mv_ui_draw(u);                   /* its buttons over the own drawing (MV_UI_OWN: the whole content) */
	mv_win_update(w, 0);
}

/* ---------------------------------------------------------------- the game */
static void sfx(int what)               /* 0 a miss (quiet), 1 a hit, 2 a kill, 3 won, 4 lost: the system's beeps */
{
	static const int8_t b[5] = { -1, MV_BEEP_INFO, MV_BEEP_WARNING, MV_BEEP_INFO, MV_BEEP_ERROR };
	if (sound && !fast && b[what] >= 0) mv_beep((uint32_t)b[what]);
}
static void place_start(int side)
{
	placing = side;
	sh_fleet_clear(&pf);
	hand = -1;
	phase = PH_PLACE;
}
static void new_local(void)
{
	if (opp > OPP_HERE) opp = OPP_AI;   /* a net choice that failed: the computer */
	net = 0;
	code[0] = 0;
	sh_new(&G, rules, -1);
	view = 0;
	kcur = -1;
	if (opp == OPP_HERE) { curtain_to = 0; phase = PH_CURTAIN; placing = 0; }
	else place_start(0);
}
static void after_move(int res)         /* a shot answered here */
{
	if (G.state == SH_END) { sfx(G.winner == me_side() || opp == OPP_HERE ? 3 : 4); phase = PH_END; return; }
	sfx(res);
	if (opp == OPP_HERE && G.turn != view) { curtain_to = G.turn; phase = PH_CURTAIN; }
}
static int local_shot(int side, int cell)       /* a shot and its answer (both sides are here) */
{
	char t[96];
	snprintf(t, sizeof t, "shot %d %d", cell % SH_N, cell / SH_N);
	if (sh_move(&G, side, t, (int)strlen(t)) != SH_OK) return -1;
	if (sh_reply(&G, 1 - side, t, sizeof t) <= 0 || sh_move(&G, 1 - side, t, (int)strlen(t)) != SH_OK) return -1;
	int res = G.last_res;
	if (sh_owes(&G, 1 - side) == SH_O_OPEN || sh_owes(&G, side) == SH_O_OPEN) {   /* the end: here both are known */
		for (int s = 0; s < 2; s++)
			if (sh_owes(&G, s) == SH_O_OPEN && sh_reply(&G, s, t, sizeof t) > 0) sh_move(&G, s, t, (int)strlen(t));
	}
	after_move(res);
	return res;
}

/* the net game: the log is the game; this side's owed hash / answer / open written by itself */
static void net_note_salt(void)
{
	uint8_t raw[32], h[32];
	char hx[65];
	uint32_t n = mv_entropy(raw, sizeof raw);
	uint64_t t = now_us();
	memcpy(raw + (n < 24 ? n : 24), &t, sizeof t);
	sh_sha256(raw, sizeof raw, h);
	for (int i = 0; i < 8; i++) snprintf(hx + 2 * i, 3, "%02x", h[i] ^ (uint8_t)sh_rand(&rng));
	memcpy(salt, hx, SH_SALT);
	salt[SH_SALT] = 0;
}
static void net_apply(void)             /* the log's new moves into the game */
{
	int32_t n = mn_moves();
	while (applied < n) {
		int side;
		const char *m = mn_move(applied, &side);
		if (!m) break;
		int was = G.state, r0 = G.nshots[0] + G.nshots[1];
		int e = sh_move(&G, side, m, (int)strlen(m));
		applied++;
		if (side == G.me) inflight = 0;     /* my write came back (one at a time: this one) */
		if (e != SH_OK) continue;           /* the game is broken (G.bad), or a move of no meaning: skipped */
		if (G.state == SH_END && was != SH_END) phase = PH_END, sfx(G.winner == G.me ? 3 : 4);
		else if (!strncmp(m, "res", 3) && G.nshots[0] + G.nshots[1] == r0) sfx(G.last_res);
	}
}
static void net_owe(void)               /* write what this side owes (one at a time) */
{
	if (!net || inflight || G.bad || NS.writing) return;
	if (G.state == SH_PLACE && !G.known[G.me]) return;      /* still placing */
	if (NS.state == MG_WAIT || note_state != 2) return;          /* no moves while it waits; the fleet kept first */
	int o = sh_owes(&G, G.me);
	if (o == SH_O_NONE || o == SH_O_SHOOT) return;
	char t[96], ww[2], ee[2];
	if (sh_reply(&G, G.me, t, sizeof t) <= 0 || !sh_wire(&G, G.me, t, ww, ee)) return;
	if (mn_write(t, ww, ee)) { inflight = 1; wrote_at = now_us(); }
}
static int net_shot(int cell)
{
	char t[24], ww[2], ee[2];
	snprintf(t, sizeof t, "shot %d %d", cell % SH_N, cell / SH_N);
	if (!sh_wire(&G, G.me, t, ww, ee)) return 0;
	if (!mn_write(t, ww, ee)) return 0;
	inflight = 1;
	wrote_at = now_us();
	kcur = -1;
	return 1;
}
static void net_tick(void)
{
	if (!net) return;
	static struct mn_result nr;
	uint64_t t = now_us();
	if (note_state == 1 && mn_result(&nr)) {
		if (nr.op == MN_NOTE && nr.st == MG_S_POLLED) note_state = 2;
		else if (nr.st == MG_S_NET || nr.st == MG_S_LIMIT || nr.op != MN_NOTE) {
			note_state = 0;
			note_fails += note_fails < 6;
			note_at = t + (1000000ull << note_fails);
		} else note_state = 3;              /* refused: the game cannot start (shown) */
	}
	if (note_state == 0 && note[0] && t >= note_at && !mn_busy() && mn_call(MN_NOTE, note, 0, 0)) note_state = 1;
	static uint64_t kicked;                 /* 10 s after my move: polled every 0.8 s (an opponent online answers at once) */
	if (wrote_at && t - wrote_at < 10000000 && t - kicked > 800000) { kicked = t; mn_kick(); }
	mn_status(&NS);
	if (NS.opp[0]) mg_nick(opp_name, NS.opp);
	if (NS.dropped != dropped_seen) { dropped_seen = NS.dropped; inflight = 0; }
	net_apply();
	if (G.state == SH_END || (NS.state == MG_END && NS.res)) {      /* timeout / resign came: the server's word */
		if (G.state == SH_END) phase = PH_END;
	}
	if (phase == PH_PLAY || phase == PH_END) net_owe();
}
static void net_begin(int side, const char *rl)  /* a game made / joined: place the ships (or the note had them) */
{
	net = 1;
	applied = 0;
	inflight = 0;
	mn_status(&NS);
	dropped_seen = NS.dropped;
	snprintf(code, sizeof code, "%s", NS.code);
	sh_new(&G, rules_of(rl) < 0 ? rules : rules_of(rl), side);
	view = side;
	kcur = -1;
	opp_name[0] = 0;
	note[0] = 0;
	note_state = 0;
	note_fails = 0;
	note_at = 0;
	mn_open(1);
	if (NS.note[0] && sh_mine(&G, NS.note)) {
		snprintf(note, sizeof note, "%s", NS.note);
		note_state = 2; phase = PH_PLAY; net_apply(); if (G.state == SH_END) phase = PH_END; }
	else place_start(side);
}
static void net_flush(void)             /* my last move (the winner's open above all) taken before the game is left */
{
	for (int k = 0; net && k < 80; k++) {
		net_tick();
		if (!inflight && !NS.writing && note_state != 1 && (G.bad || sh_owes(&G, G.me) != SH_O_OPEN)) break;
		mv_sleep_us(100000);
	}
}
static void net_quit_game(void)
{
	if (!net) return;
	net_flush();
	mn_leave();
	net = 0;
}
static void net_placed(void)            /* this side's fleet placed: the note kept on the server, then the hash */
{
	net_note_salt();
	sh_note(note, &pf, salt);
	G.fleet[G.me] = pf;
	sh_mine(&G, note);
	note_state = 0;                     /* net_tick keeps it on the server, then the hash goes */
	phase = PH_PLAY;
	net_apply();
}

/* ---------------------------------------------------------------- the net calls from the dialogs */
static int net_up;
static int call_wait(int op, const char *a, const char *b, int x, struct mn_result *out)
{                                        /* a call, waited for (the dialogs: their window drawn, input waits) */
	static struct mn_result tmp;
	if (!out) out = &tmp;
	if (note_state == 1) note_state = 0;  /* its result is overwritten: the note sent again */
	for (int k = 0; mn_busy() && k < 600; k++) mv_sleep_us(50000);
	if (!mn_call(op, a, b, x)) return 0;
	for (int k = 0; k < 600; k++) {     /* 30 s: mghttp gives up sooner */
		if (mn_result(out)) return out->st == MG_S_POLLED || out->st == MG_S_SENT;
		mv_sleep_us(50000);
	}
	return 0;
}
static int net_hello(void)              /* the task started, the player known to the server (a token kept) */
{
	if (!net_up) {
		if (mn_start(server, token) < 0) return 0;
		net_up = 1;
	}
	struct mn_result *res = malloc(sizeof *res);
	int ok = res && call_wait(MN_HELLO, nick[0] ? nick : "Malvina", 0, 0, res);
	if (ok && res->r.nick[0]) mg_nick(nick, res->r.nick);
	free(res);
	if (ok && mn_token()[0] && strcmp(token, mn_token())) { snprintf(token, sizeof token, "%s", mn_token()); cfg_write(); }
	return ok;
}
static const char *why_text(const char *why)
{
	if (!strcmp(why, "nogame")) return T(150, "No such game");
	if (!strcmp(why, "taken")) return T(151, "The game has two players already");
	if (!strcmp(why, "many")) return T(152, "Too many games wait for you (5 at most)");
	if (!strcmp(why, "limit")) return T(153, "The server is busy: try again in a minute");
	if (!why[0]) return T(154, "No answer from karabas.uk");
	return why;
}

/* ---------------------------------------------------------------- the dialogs */
static int dialog_loop(mv_win_t *d, mv_ui_t *du, int32_t ok, int32_t cancel, int32_t extra, int *pressed_extra,
                       void (*on)(const struct mv_ui_act *a))
{                                        /* modal: 1 ok (or Enter), 0 cancel / close / Esc; extra: a third button */
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	for (;;) {
		int got = mv_event(&e, du ? mv_ui_timeout(du) : MV_FOREVER) == 1;
		if (got && e.win != d) continue;
		if (got && e.type == MV_EV_CLOSE) return 0;
		if (got && du && e.type == MV_EV_KEY_DOWN && (e.mods & MV_MOD_CTRL) && (e.key == 0x19 || e.key == 0x06 || e.key == 0x1B)) {
			mv_ui_edit(du, e.key == 0x19 ? MV_UI_PASTE : e.key == 0x06 ? MV_UI_COPY : MV_UI_CUT);   /* Ctrl+V C X */
			struct mv_ui_act x = { sizeof x, -1, MV_UI_EDIT, 0, 0, 0 };
			if (on && e.key != 0x06) on(&x);
			continue;
		}
		if (du && mv_ui_event(du, got ? &e : 0, &a) == 1) {
			if (on) on(&a);
			if (a.what != MV_UI_PRESS && a.what != MV_UI_ENTER) continue;
			if (a.id == ok || (a.what == MV_UI_ENTER && ok > 0)) return 1;
			if (a.id == cancel) return 0;
			if (a.id == extra && pressed_extra) { *pressed_extra = 1; return 0; }
		}
	}
}
static mv_win_t *dlg_open(const char *title, int ww, int hh, mv_ui_t **du)
{
	struct mv_win_new n = { sizeof n, title, MV_WIN_CENTER, MV_WIN_CENTER, ww, hh, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&n);
	*du = d ? mv_ui_new(d) : 0;
	if (d && !*du) { mv_win_close(d); d = 0; }
	if (d) { mv_surface_t *s = mv_win_surface(d); if (s) mv_fill(s, 0, (mv_color_t)C_PAGE); }
	return d;
}
static int32_t add(mv_ui_t *du, int kind, int fl, int x, int y, int ww, int hh, const char *t, int32_t value, int group)
{
	struct mv_ui_item it = { sizeof it, (uint16_t)kind, (uint16_t)fl, (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh, 0, (uint8_t)group, 0, t, 0, value, 0, 0, 0 };
	return mv_ui_add(du, &it);
}

static const char *const okb[1] = { "OK" };
static void join_dialog(const char *given);
static void invite(void);
static void my_games(void);

/* «Новая игра» (A) */
static mv_ui_t *na_u;
static int32_t na_r[4], na_lv, na_nick, na_rules, na_again;
static void na_on(const struct mv_ui_act *a)
{
	for (int k = 0; k < 4; k++)
		if (a->id == na_r[k] && a->what == MV_UI_CHANGE && a->value) {
			mv_ui_enable(na_u, na_lv, k == 0);
			mv_ui_enable(na_u, na_nick, k >= OPP_INVITE);
			mv_ui_enable(na_u, na_rules, k != OPP_JOIN);
			mv_ui_enable(na_u, na_again, k != OPP_JOIN);
		}
}
static void new_dialog(void)
{
	mv_ui_t *du;
	mv_win_t *d = dlg_open(T(160, "New game"), 400, 326, &du);
	if (!d) return;
	na_u = du;
	add(du, MV_UI_LABEL, 0, 20, 20, 200, 16, T(161, "Opponent"), 0, 0);
	static const struct mv_tstr rn[4] = { TS(162, "Computer"), TS(163, "A person at this computer"),
		TS(164, "Over the net: invite by a code"), TS(165, "Over the net: join by a friend's code") };
	for (int k = 0; k < 4; k++) na_r[k] = add(du, MV_UI_RADIO, 0, 20, 40 + 32 * k, 300, 0, TT(rn[k]), choice == k, 1);
	add(du, MV_UI_LABEL, 0, 160, 44, 60, 16, T(166, "level"), 0, 0);
	na_lv = add(du, MV_UI_DROP, choice ? MV_UI_OFF : 0, 220, 38, 150, 0, 0, level, 0);
	const char *lv[3] = { T(167, "Easy"), T(168, "Normal"), T(169, "Strong") };
	mv_ui_items(du, na_lv, lv, 3);
	add(du, MV_UI_LABEL, 0, 44, 172, 120, 16, T(170, "Your name online:"), 0, 0);
	struct mv_ui_item f = { sizeof f, MV_UI_FIELD, choice >= OPP_INVITE ? 0 : MV_UI_OFF, 160, 166, 210, 0, 0, 0, 0, nick, T(171, "a name"), 0, 40, 0, 0 };
	na_nick = mv_ui_add(du, &f);
	add(du, MV_UI_LABEL, 0, 20, 206, 200, 16, T(172, "Rules"), 0, 0);
	na_rules = add(du, MV_UI_DROP, choice == OPP_JOIN ? MV_UI_OFF : 0, 20, 224, 350, 0, 0, rules & SH_CORNERS ? 1 : 0, 0);
	const char *rl[2] = { T(173, "Classic: 10 × 10, the ships do not touch"), T(174, "The ships may touch by the corners") };
	mv_ui_items(du, na_rules, rl, 2);
	na_again = add(du, MV_UI_CHECK, choice == OPP_JOIN ? MV_UI_OFF : 0, 20, 258, 350, 0, T(175, "A hit shoots again"), (rules & SH_AGAIN) != 0, 0);
	int32_t cancel = add(du, MV_UI_BUTTON, MV_UI_CANCEL, 400 - 214, 326 - 40, 96, 0, T(176, "Cancel"), 0, 0);
	int32_t ok = add(du, MV_UI_BUTTON, MV_UI_DEFAULT, 400 - 110, 326 - 40, 96, 0, T(177, "Play"), 0, 0);
	mv_ui_draw(du);
	mv_win_update(d, 0);
	int go = dialog_loop(d, du, ok, cancel, -1, 0, na_on);
	if (go) {
		for (int k = 0; k < 4; k++) if (mv_ui_get(du, na_r[k])) choice = k;
		level = mv_ui_get(du, na_lv);
		if (level < 0 || level > 2) level = 1;
		rules = (mv_ui_get(du, na_rules) == 1 ? SH_CORNERS : 0) | (mv_ui_get(du, na_again) ? SH_AGAIN : 0);
		char nk[MG_NICK * 2];
		mv_ui_text_get(du, na_nick, nk, sizeof nk);
		if (nk[0]) mg_nick(nick, nk);
	}
	mv_ui_free(du);
	na_u = 0;
	mv_win_close(d);
	if (!go) { redraw(); return; }
	cfg_write();
	if (choice == OPP_INVITE) invite();
	else if (choice == OPP_JOIN) join_dialog(0);
	else { net_quit_game(); opp = choice; new_local(); }
	redraw();
	dump();
}

/* «Пригласить по сети» (D): the game made, its code shown; placing goes on in the main window meanwhile */
static void spinner(mv_surface_t *s, int x, int y, int k0)
{
	static const int8_t dx[8] = { 7, 5, 0, -5, -7, -5, 0, 5 }, dy[8] = { 0, 5, 7, 5, 0, -5, -7, -5 };
	for (int k = 0; k < 8; k++) {
		int f = (k + k0) % 8 + 1;       /* 1..8 */
		uint32_t c = 0xFF000000u | (uint32_t)((0x3C * f + 0xF7 * (8 - f)) / 8) << 16 | (uint32_t)((0x5A * f + 0xF7 * (8 - f)) / 8) << 8 | (uint32_t)((0x8C * f + 0xF7 * (8 - f)) / 8);
		rect(s, x + 8 + dx[k] - 1, y + dy[k] - 1, 3, 3, c);
	}
}
static void code_box(mv_surface_t *s, int x, int y, const char *c)
{
	rect(s, x, y, 210, 52, C_WHITE);
	frame(s, x, y, 210, 52, C_ACC_L);
	ctext(s, b24, x + 105, y + 36, c, C_ACC);
}
static void invite(void)
{
	if (!net_hello()) { mv_ui_alert(u, T(180, "Invite over the net"), why_text(""), okb, 1); return; }
	net_quit_game();
	struct mn_result *res = malloc(sizeof *res);
	int ok = res && call_wait(MN_NEW, "ships", rules_text(rules), 0, res) && res->r.code[0];
	if (!ok) {
		char why[16] = "";
		if (res) snprintf(why, sizeof why, "%s", res->st == MG_S_NET ? "" : res->r.why);
		mv_ui_alert(u, T(180, "Invite over the net"), why_text(why), okb, 1);
		free(res);
		new_local();
		return;
	}
	free(res);
	opp = OPP_INVITE;
	net_begin(0, rules_text(rules));
	redraw();
	dump();
	mv_ui_t *du;
	mv_win_t *d = dlg_open(T(180, "Invite over the net"), 420, 254, &du);
	if (!d) return;
	int32_t copy = add(du, MV_UI_BUTTON, 0, 250, 57, 140, 0, T(181, "Copy"), 0, 0);
	int32_t cancel = add(du, MV_UI_BUTTON, 0, 420 - 220, 254 - 40, 100, 0, T(182, "Cancel game"), 0, 0);
	int32_t wait = add(du, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_CANCEL, 420 - 112, 254 - 40, 96, 0, T(183, "Wait"), 0, 0);
	mv_ui_draw(du);
	mv_surface_t *s = mv_win_surface(d);
	if (s) {
		mv_text(s, r13, 20, 30, T(184, "The game is made on karabas.uk. Its code:"), -1, (mv_color_t)C_TXT);
		code_box(s, 20, 44, code);
		mv_text(s, r13, 20, 124, T(185, "Give the code to the opponent: they choose"), -1, (mv_color_t)C_TXT);
		mv_text(s, r13, 20, 142, T(186, "«Game → Join by code» on their Malvina."), -1, (mv_color_t)C_TXT);
		mv_text(s, r12, 20, 166, T(187, "The game waits for them 7 days; a move a day is fine."), -1, (mv_color_t)C_DIM);
		mv_text(s, r13, 46, 205, T(188, "Waiting for the opponent…"), -1, (mv_color_t)C_TXT);
		spinner(s, 20, 200, 0);
	}
	mv_win_update(d, 0);
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	int quit = 0, k0 = 0;
	while (!quit) {
		int got = mv_event(&e, 120000) == 1;
		if (!got) {
			net_tick();
			if (s) { rect(s, 20, 190, 22, 22, C_PAGE); spinner(s, 20, 200, fast ? 0 : k0++); mv_win_update(d, &(mv_rect_t){ 20, 190, 22, 22 }); }
			if (NS.state != MG_WAIT) quit = 1;           /* the opponent came */
			continue;
		}
		if (e.win != d) continue;
		if (e.type == MV_EV_CLOSE) break;
		if (mv_ui_event(du, &e, &a) == 1 && a.what == MV_UI_PRESS) {
			if (a.id == copy) mv_clip_put("text/plain;charset=utf-8", code, (uint32_t)strlen(code));   /* ui's type: a field pastes it */
			if (a.id == wait) quit = 1;
			if (a.id == cancel) {
				call_wait(MN_BYE, 0, 0, 0, 0);
				mn_leave();
				net = 0;
				new_local();
				quit = 1;
			}
		}
	}
	mv_ui_free(du);
	mv_win_close(d);
}

/* «Войти по коду»: the code checked on the server as it is typed (peek), then joined */
static mv_ui_t *jd_u;
static mv_win_t *jd_w;
static int32_t jd_f, jd_ok;
static int jd_good;
static void jd_check(void)
{
	char t[32], c[8];
	mv_ui_text_get(jd_u, jd_f, t, sizeof t);
	mv_surface_t *s = mv_win_surface(jd_w);
	jd_good = 0;
	char line[160] = "";
	uint32_t col = C_HIT;
	if (mg_code(c, t)) {
		struct mn_result *res = malloc(sizeof *res);
		int ok = res && call_wait(MN_PEEK, c, 0, 0, res);
		if (!ok) snprintf(line, sizeof line, "%s", why_text(res && res->st != MG_S_NET ? res->r.why : ""));
		else if (strcmp(res->r.game, "ships") || rules_of(res->r.rules) < 0)
			snprintf(line, sizeof line, "%s", T(190, "This code is a game of another kind"));
		else {
			int r = rules_of(res->r.rules);
			snprintf(peek_rules, sizeof peek_rules, "%s", res->r.rules);
			snprintf(line, sizeof line, T(191, "Battleship, %s%s · invited by %s"), r & SH_CORNERS ? T(192, "corners") : T(193, "classic"),
			         r & SH_AGAIN ? T(194, ", a hit shoots again") : "", res->r.by[0] ? res->r.by : "—");
			col = C_GREEN;
			jd_good = 1;
		}
		free(res);
	}
	mv_ui_enable(jd_u, jd_ok, jd_good);
	mv_ui_draw(jd_u);
	if (s && line[0]) {
		mv_text(s, r12, 20, 110, line, mv_text_fit(r12, line, -1, 370), (mv_color_t)col);
		mv_text(s, r12, 20, 128, T(195, "(checked on karabas.uk as typed)"), -1, (mv_color_t)C_DIM);
	}
	mv_win_update(jd_w, 0);
}
static void jd_on(const struct mv_ui_act *a)
{
	if ((a->id == jd_f || a->id == -1) && a->what == MV_UI_EDIT) jd_check();
}
static void join_dialog(const char *given)
{
	if (!net_hello()) { mv_ui_alert(u, T(196, "Join by code"), why_text(""), okb, 1); return; }
	mv_ui_t *du;
	mv_win_t *d = dlg_open(T(196, "Join by code"), 400, 190, &du);
	if (!d) return;
	jd_u = du;
	jd_w = d;
	add(du, MV_UI_LABEL, 0, 20, 24, 300, 16, T(197, "The game's code from a friend:"), 0, 0);
	struct mv_ui_item f = { sizeof f, MV_UI_FIELD, 0, 20, 44, 200, 0, 0, 0, 0, given ? given : "", "K7Q-42M", 0, 12, 0, 0 };
	jd_f = mv_ui_add(du, &f);
	int32_t cancel = add(du, MV_UI_BUTTON, MV_UI_CANCEL, 400 - 214, 190 - 40, 96, 0, T(176, "Cancel"), 0, 0);
	jd_ok = add(du, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_OFF, 400 - 110, 190 - 40, 96, 0, T(198, "Join"), 0, 0);
	mv_ui_focus(du, jd_f);
	mv_ui_draw(du);
	mv_win_update(d, 0);
	jd_good = 0;
	if (given) jd_check();
	int go;
	while ((go = dialog_loop(d, du, jd_ok, cancel, -1, 0, jd_on)) && !jd_good) { }
	char t[32], c[8] = "";
	mv_ui_text_get(du, jd_f, t, sizeof t);
	mg_code(c, t);
	mv_ui_free(du);
	mv_win_close(d);
	jd_u = 0;
	if (!go) return;
	struct mn_result *res = malloc(sizeof *res);
	net_quit_game();
	int ok = res && call_wait(MN_JOIN, c, 0, 0, res) && res->r.code[0];
	if (!ok) {
		mv_ui_alert(u, T(196, "Join by code"), why_text(res && res->st != MG_S_NET ? res->r.why : ""), okb, 1);
		free(res);
		new_local();
		return;
	}
	int side = res->r.side;
	free(res);
	opp = OPP_JOIN;
	net_begin(side, peek_rules);
}
static void open_code(const char *c)    /* «Мои партии»: a game of this player opened again (the server knows the seat) */
{
	struct mn_result *res = malloc(sizeof *res);
	net_quit_game();
	int ok = res && call_wait(MN_JOIN, c, 0, 0, res) && res->r.code[0];
	if (ok && (strcmp(res->r.game, "ships") || rules_of(res->r.rules) < 0)) ok = 0;
	if (!ok) { free(res); mv_ui_alert(u, T(200, "My games"), why_text(""), okb, 1); new_local(); return; }
	int side = res->r.side;
	char rl[44];
	snprintf(rl, sizeof rl, "%s", res->r.rules);
	free(res);
	opp = OPP_RESUME;
	net_begin(side, rl);
}

/* «Мои партии» (E): the player's net games of every game; Battleship's open here */
static int64_t now_fix;                 /* SHIPS_NOW */
static int64_t now_s(void) { return now_fix ? now_fix : mv_clock(); }
static void when_text(char *t, int size, int64_t last)
{
	static const struct mv_tstr mon[12] = {
		TS(210, "Jan"), TS(211, "Feb"), TS(212, "Mar"), TS(213, "Apr"), TS(214, "May"), TS(215, "Jun"),
		TS(216, "Jul"), TS(217, "Aug"), TS(218, "Sep"), TS(219, "Oct"), TS(220, "Nov"), TS(221, "Dec") };
	int64_t now = now_s(), l = last + mv_tz_offset(last), n = now + mv_tz_offset(now);
	int32_t d = gc_day(l), dn = gc_day(n);
	int hm = (int)(((l % 86400) + 86400) % 86400 / 60);
	if (d == dn) snprintf(t, (size_t)size, T(222, "today %d:%02d"), hm / 60, hm % 60);
	else if (gc_day(n - 86400) == d) snprintf(t, (size_t)size, T(223, "yesterday %d:%02d"), hm / 60, hm % 60);
	else snprintf(t, (size_t)size, "%d %s %d:%02d", (int)(d % 100), TT(mon[(d / 100 % 100 + 11) % 12]), hm / 60, hm % 60);
}
static const char *game_name(const char *g)
{
	if (!strcmp(g, "ships")) return T(0, "Battleship");
	if (!strcmp(g, "durak")) return T(224, "Durak");
	return g;
}
static void my_games(void)
{
	if (!net_hello()) { mv_ui_alert(u, T(200, "My games"), why_text(""), okb, 1); return; }
	enum { DW = 680, DH = 400 };
	mv_ui_t *du;
	mv_win_t *d = dlg_open(T(200, "My games"), DW, DH, &du);
	if (!d) return;
	struct mn_result *res = malloc(sizeof *res);
	static char cells[MN_ITEMS][160];
	static struct mv_ui_row rows[MN_ITEMS];
	int32_t refresh = add(du, MV_UI_BUTTON, 0, DW - 116, 8, 100, 0, T(201, "Refresh"), 0, 0);
	int32_t tab = add(du, MV_UI_TABLE, 0, 10, 44, DW - 20, DH - 44 - 78, 0, -1, 0);
	struct mv_ui_col cols[5] = { { T(202, "Game"), 170, 0 }, { T(203, "Opponent"), 120, 0 }, { T(204, "State"), 160, 0 },
	                             { T(205, "Last move"), 120, 0 }, { T(206, "Code"), 0, 0 } };
	mv_ui_columns(du, tab, cols, 5);
	int32_t joinb = add(du, MV_UI_BUTTON, 0, 16, DH - 46, 150, 0, T(207, "Join by code…"), 0, 0);
	int32_t drop = add(du, MV_UI_BUTTON, 0, 176, DH - 46, 140, 0, T(208, "Remove from list"), 0, 0);
	int32_t openb = add(du, MV_UI_BUTTON, MV_UI_DEFAULT, DW - 116, DH - 46, 100, 0, T(209, "Open"), 0, 0);
	int n = 0, act = 0;
	char pick[8] = "";
	for (int again = 1; again; ) {
		again = 0;
		int ok = res && call_wait(MN_LIST, 0, 0, 0, res);
		n = ok ? res->r.nitems : 0;
		if (n > MN_ITEMS) n = MN_ITEMS;
		for (int i = 1; i < n; i++)         /* my move first, then the latest, then by the code */
			for (int j = i; j > 0; j--) {
				struct mg_item *p = &res->items[j - 1], *q = &res->items[j];
				int pm = p->state == MG_PLAY && p->mine, qm = q->state == MG_PLAY && q->mine;
				if (pm > qm || (pm == qm && (p->last > q->last || (p->last == q->last && strcmp(p->code, q->code) <= 0)))) break;
				struct mg_item t = *p; *p = *q; *q = t;
			}
		int mine = 0;
		for (int k = 0; k < n; k++) {
			struct mg_item *it = &res->items[k];
			const char *st;
			if (it->state == MG_WAIT) st = T(225, "Waiting for the opponent");
			else if (it->state == MG_END) st = it->res == 'd' ? T(226, "A draw") : it->res - '0' == it->side ? T(227, "You won") : T(228, "You lost");
			else st = it->mine ? T(229, "Your turn") : T(230, "Their turn");
			mine += it->state == MG_PLAY && it->mine;
			char when[40];
			when_text(when, sizeof when, it->last);
			snprintf(cells[k], sizeof cells[k], "%s\t%s\t%s\t%s\t%s", game_name(it->game), it->opp[0] ? it->opp : "—", st, when, it->code);
			rows[k] = (struct mv_ui_row){ cells[k], 0, -1, (uint32_t)(it->state == MG_END ? MV_UI_ROW_OFF : 0) };
		}
		mv_ui_rows(du, tab, rows, (uint32_t)n);
		mv_ui_set(du, tab, n ? 0 : -1);
		mv_ui_draw(du);
		mv_surface_t *s = mv_win_surface(d);
		if (s) {
			char t[160];
			if (!ok) snprintf(t, sizeof t, "%s", why_text(res && res->st != MG_S_NET ? res->r.why : ""));
			else {
				char hm[16];
				int64_t now = now_s(), l = now + mv_tz_offset(now);
				int m = (int)(((l % 86400) + 86400) % 86400 / 60);
				snprintf(hm, sizeof hm, "%d:%02d", m / 60, m % 60);
				snprintf(t, sizeof t, T(231, "The net games of all the games · karabas.uk · updated %s"), hm);
			}
			mv_text(s, r13, 16, 28, t, -1, (mv_color_t)(ok ? C_TXT : C_HIT));
			char a[64];
			if (mine) snprintf(a, sizeof a, P(234, mine, "A move waits for you in %d game", "A move waits for you in %d games"), mine);
			else snprintf(a, sizeof a, "%s", T(232, "No game waits for your move"));
			snprintf(t, sizeof t, "%s · %s", a, T(233, "A game without moves for 30 days is removed from the server."));
			mv_text(s, r12, 16, DH - 58, t, mv_text_fit(r12, t, -1, DW - 32), (mv_color_t)C_DIM);
		}
		mv_win_update(d, 0);
		struct mv_event e = { .size = sizeof e };
		struct mv_ui_act a = { .size = sizeof a };
		for (;;) {
			int got = mv_event(&e, mv_ui_timeout(du)) == 1;
			if (got && e.win != d) continue;
			if (got && (e.type == MV_EV_CLOSE || (e.type == MV_EV_KEY_DOWN && e.key == 0x29))) break;   /* Esc */
			if (mv_ui_event(du, got ? &e : 0, &a) != 1) continue;
			int sel = mv_ui_get(du, tab);
			if (a.what == MV_UI_PRESS && a.id == refresh) { again = 1; break; }
			if (a.what == MV_UI_PRESS && a.id == joinb) { act = 2; break; }
			if (sel < 0 || sel >= n) continue;
			if ((a.what == MV_UI_PRESS && a.id == openb) || (a.what == MV_UI_ENTER && a.id == tab)) {
				if (strcmp(res->items[sel].game, "ships")) continue;    /* another game's: opened by its program */
				snprintf(pick, sizeof pick, "%s", res->items[sel].code);
				act = 1;
				break;
			}
			if (a.what == MV_UI_PRESS && a.id == drop && strcmp(res->items[sel].code, code)) {
				int was = net;               /* bye acts on the task's game: it joined first */
				char cur[8];
				snprintf(cur, sizeof cur, "%s", code);
				if (call_wait(MN_JOIN, res->items[sel].code, 0, 0, 0)) call_wait(MN_BYE, 0, 0, 0, 0);
				if (was && cur[0]) call_wait(MN_JOIN, cur, 0, 0, 0);
				else mn_leave();
				again = 1;
				break;
			}
		}
	}
	free(res);
	mv_ui_free(du);
	mv_win_close(d);
	if (act == 1) open_code(pick);
	if (act == 2) join_dialog(0);
	redraw();
	dump();
}

static void about(void)
{
	mv_ui_t *du;
	mv_win_t *d = dlg_open(T(240, "About"), 318, 144, &du);
	if (!d) return;
	mv_surface_t *ic = mv_surface_new(48, 48, MV_FMT_ARGB4444, MV_SURF_CLEAR), *s = mv_win_surface(d);
	int32_t ok = add(du, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_CANCEL, 318 - 96, 144 - 40, 80, 0, "OK", 0, 0);
	mv_ui_draw(du);
	if (s) {
		if (ic) { mv_put(ic, 0, 0, icon48, 48, 48, 96, MV_FMT_ARGB4444); mv_blend(s, 16, 16, ic, 0); }
		mv_text(s, b13, 80, 34, T(0, "Battleship"), -1, (mv_color_t)C_TXT);
		mv_text(s, r13, 80, 54, T(241, "With the computer, here or over the net"), -1, (mv_color_t)C_DIM);
		mv_text(s, r13, 80, 72, "Malvina, 2026", -1, (mv_color_t)C_DIM);
		mv_win_update(d, 0);
	}
	dialog_loop(d, du, ok, -1, -1, 0, 0);
	if (ic) mv_surface_free(ic);
	mv_ui_free(du);
	mv_win_close(d);
}

/* ---------------------------------------------------------------- the menu */
enum { M_NEW = 1001, M_GAMES, M_JOIN, M_RESIGN, M_SOUND, M_CLOSE, M_ABOUT, M_SEP = 1090 };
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
	item(T(31, "New…"), M_NEW, 0, 1, 0x3B, 0);                      /* F2 */
	item(T(32, "My games…"), M_GAMES, 0, 1, 0x3E, 0);               /* F5 */
	item(T(33, "Join by code…"), M_JOIN, 0, 1, 0, 0);
	item("", M_SEP, MV_MENU_SEP, 1, 0, 0);
	item(T(34, "Give up"), M_RESIGN, 0, 1, 0, 0);
	item(T(35, "Sound"), M_SOUND, 0, 1, 0, 0);
	item("", M_SEP + 1, MV_MENU_SEP, 1, 0, 0);
	item(T(36, "Close"), M_CLOSE, 0, 1, 0x1A, MV_MOD_CTRL);
	item(T(37, "Help"), 2, 0, 0, 0, 0);
	item(T(240, "About"), M_ABOUT, 0, 1, 0, 0);
	mv_win_menu(w, menu, (uint32_t)nmenu);
}
static void menu_marks(void)
{
	mv_win_menu_state(w, M_SOUND, sound ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_RESIGN, phase == PH_PLAY && G.state == SH_PLAY ? 0 : MV_MENU_OFF);
}
static void resign(void)
{
	if (phase != PH_PLAY || G.state != SH_PLAY) return;
	if (net) {
		char ww[2], ee[2];
		if (sh_wire(&G, G.me, "resign", ww, ee) && mn_write("resign", ww, ee)) inflight = 1;
		return;
	}
	int side = opp == OPP_HERE ? view : 0;
	if (sh_move(&G, side, "resign", 6) == SH_OK) { phase = PH_END; sfx(opp == OPP_HERE ? 3 : 4); }
}

/* ---------------------------------------------------------------- input */
static int cell_at(int x0, int x, int y)
{
	if (x < x0 || y < SEAY || x >= x0 + SH_N * CELL || y >= SEAY + SH_N * CELL) return -1;
	return (y - SEAY) / CELL * SH_N + (x - x0) / CELL;
}
static int can_shoot(void)
{
	if (phase != PH_PLAY || G.state != SH_PLAY || G.bad || inflight) return -1;
	int side = net ? G.me : opp == OPP_HERE ? view : 0;
	if (sh_owes(&G, side) != SH_O_SHOOT) return -1;
	return side;
}
static void shoot(int cell)
{
	int side = can_shoot();
	if (side < 0 || cell < 0 || G.sea[side][cell] != SH_UNK) return;
	if (net) { net_shot(cell); return; }
	local_shot(side, cell);
	if (opp == OPP_AI && G.state == SH_PLAY && G.turn == 1) ai_at = now_us() + (fast ? 0 : 700000);
}
static void place_drop(int x, int y)    /* the ship in hand let go at the mouse */
{
	int k = hand;
	hand = -1;
	if (k < 0) return;
	if (x >= SEA0 && y >= SEAY && x < SEA0 + SH_N * CELL && y < SEAY + SH_N * CELL) {
		int len = sh_len[k], c = (x - SEA0) / CELL, r = (y - SEAY) / CELL;
		if (!hand_v && c + len > SH_N) c = SH_N - len;
		if (hand_v && r + len > SH_N) r = SH_N - len;
		if (sh_fits(&pf, k, c, r, hand_v, G.rules)) { pf.s[k] = (struct sh_ship){ (int8_t)c, (int8_t)r, (int8_t)hand_v, 1 }; return; }
	}
	if (hand_had) pf.s[k] = (struct sh_ship){ (int8_t)hand_back_c, (int8_t)hand_back_r, (int8_t)hand_back_v, 1 };
}
static void turn_ship(int k)            /* a placed ship turned about its bow, if it fits */
{
	struct sh_ship o = pf.s[k];
	pf.s[k].on = 0;
	if (sh_fits(&pf, k, o.c, o.r, !o.v, G.rules)) pf.s[k] = (struct sh_ship){ o.c, o.r, (int8_t)!o.v, 1 };
	else pf.s[k] = o;
}
static void place_down(const struct mv_event *e)
{
	if (e->button == 2) { if (hand >= 0) hand_v = !hand_v; else { int i = cell_at(SEA0, e->x, e->y), k = i >= 0 ? sh_ship_at(&pf, i) : -1; if (k >= 0) turn_ship(k); } return; }
	int i = cell_at(SEA0, e->x, e->y);
	if (i >= 0) {
		int k = sh_ship_at(&pf, i);
		if (k < 0) return;
		hand = k;
		hand_had = 1;
		hand_moved = 0;
		hand_back_c = pf.s[k].c; hand_back_r = pf.s[k].r; hand_back_v = hand_v = pf.s[k].v;
		pf.s[k].on = 0;
		return;
	}
	for (int row = 0; row < 4; row++) {         /* the list: the first not placed of that length */
		int len = 4 - row, yy = 82 + 30 * row;
		if (e->y < yy || e->y >= yy + 18 || e->x < PANX || e->x >= PANX + 140) continue;
		for (int k = 0; k < SH_SHIPS; k++)
			if (sh_len[k] == len && !pf.s[k].on) { hand = k; hand_had = 0; hand_v = 0; hand_moved = 1; return; }
	}
}
static void place_up(const struct mv_event *e)
{
	if (hand < 0 || e->button != 1) return;
	if (hand_had && !hand_moved) {              /* a click on a ship: turned */
		int k = hand;
		hand = -1;
		pf.s[k] = (struct sh_ship){ (int8_t)hand_back_c, (int8_t)hand_back_r, (int8_t)hand_back_v, 1 };
		turn_ship(k);
		return;
	}
	place_drop(e->x, e->y);
}
static void placed_done(void)
{
	if (!sh_valid(&pf, G.rules)) return;
	hand = -1;
	if (net) { net_placed(); return; }
	G.fleet[placing] = pf;
	if (opp == OPP_HERE && placing == 0) { curtain_to = 1; phase = PH_CURTAIN; return; }
	if (opp == OPP_AI) sh_random(&G.fleet[1], G.rules, &rng);
	sh_start(&G);
	phase = PH_PLAY;
	view = 0;
	if (opp == OPP_HERE) { curtain_to = 0; phase = PH_CURTAIN; }
}
static void curtain_open(void)
{
	view = curtain_to;
	if (G.state == SH_PLACE) place_start(curtain_to);
	else phase = PH_PLAY;
}
static void key(const struct mv_event *e)
{
	if (e->mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI)) return;
	if (phase == PH_CURTAIN) { if (e->key == 0x2C || e->key == 0x28) curtain_open(); return; }
	if (phase == PH_PLACE) { if (e->key == 0x2C && hand >= 0) hand_v = !hand_v; return; }
	if (can_shoot() < 0) return;
	int i = kcur >= 0 ? kcur : hover >= 0 ? hover : 44, c = i % SH_N, r = i / SH_N;
	switch (e->key) {
	case 0x4F: c += c < SH_N - 1; break;
	case 0x50: c -= c > 0; break;
	case 0x51: r += r < SH_N - 1; break;
	case 0x52: r -= r > 0; break;
	case 0x2C: case 0x28: if (kcur >= 0) shoot(kcur); return;
	default: return;
	}
	kcur = r * SH_N + c;
}

/* ---------------------------------------------------------------- main */
static void title(void)
{
	static char t[120], shown[120];
	if (net && opp_name[0]) snprintf(t, sizeof t, "%s — %s", T(0, "Battleship"), opp_name);
	else snprintf(t, sizeof t, "%s", T(0, "Battleship"));
	if (strcmp(t, shown)) { snprintf(shown, sizeof shown, "%s", t); mv_win_title(w, t); }
}
static void ui_place(void)
{
	if (!(u = mv_ui_new(w))) return;
	add(u, MV_UI_OWN, 0, 0, 0, CW, CH, 0, 0, 0);       /* the seas, the bar, the curtain: drawn here, kept by mv_ui_draw */
	e_rand = add(u, MV_UI_BUTTON, 0, PANX, 214, 120, 0, T(250, "Random"), 0, 0);
	e_clear = add(u, MV_UI_BUTTON, 0, PANX + 130, 214, 110, 0, T(251, "Clear"), 0, 0);
	e_done = add(u, MV_UI_BUTTON, MV_UI_DEFAULT, PANX, 250, 240, 0, T(252, "Ready"), 0, 0);
	e_show = add(u, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_HIDDEN, CW / 2 - 90, 214, 180, 0, T(253, "Show the sea"), 0, 0);
}
static uint32_t sig(void)               /* what the net task changed: redraw when it differs */
{
	return (uint32_t)applied * 131u + (uint32_t)NS.state * 17u + (uint32_t)NS.net * 7u + (uint32_t)inflight * 3u +
	       (uint32_t)note_state + (uint32_t)(unsigned char)opp_name[0] * 1009u + (uint32_t)phase * 5u;
}
int main(int argc, char **argv)
{
	(void)argc; (void)argv;
	l10n_cat = mv_cat_open("ships");
	const char *v;
	uint32_t seed = (uint32_t)mv_time_us();
	if ((v = mv_getenv("SHIPS_SEED"))) seed = (uint32_t)strtoul(v, 0, 10);
	else { uint8_t e[4]; mv_entropy(e, 4); seed ^= (uint32_t)e[0] << 24 | (uint32_t)e[1] << 16 | (uint32_t)e[2] << 8 | e[3]; }
	sh_rand_seed(&rng, seed);
	server = (v = mv_getenv("SHIPS_SERVER")) ? v : MG_BASE;
	dump_file = mv_getenv("SHIPS_DUMP");
	fast = mv_getenv("SHIPS_FAST") != 0;
	if ((v = mv_getenv("SHIPS_NOW"))) now_fix = strtoll(v, 0, 10);
	cfg_read();
	if (opp > OPP_HERE) opp = OPP_AI;
	const char *lt = T(260, "ABCDEFGHIJ");     /* the columns' letters (ru: АБВГДЕЖЗИК) */
	for (int k = 0, i = 0; k < SH_N; k++) {
		int n = 1;
		while (lt[i + n] && (lt[i + n] & 0xC0) == 0x80) n++;
		if (!lt[i]) n = 0;
		memcpy(letters[k], lt + i, (size_t)n);
		letters[k][n] = 0;
		i += n;
	}
	r12 = mv_font_open(0, 12, 0);
	r13 = mv_font_open(0, 13, 0);
	b13 = mv_font_open(0, 13, MV_FONT_BOLD);
	b20 = mv_font_open(0, 20, MV_FONT_BOLD);
	b24 = mv_font_open(0, 24, MV_FONT_BOLD);
	struct mv_win_new n = { sizeof n, T(0, "Battleship"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	if (!(w = mv_win_open(&n))) return 1;
	menu_set();
	ui_place();
	new_local();
	menu_marks();
	redraw();
	dump();
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	int quit = 0;
	uint32_t last_sig = 0;
	while (!quit) {
		uint32_t to = u ? (uint32_t)mv_ui_timeout(u) : MV_FOREVER;
		if (net && to > 100000) to = 100000;
		int ai = opp == OPP_AI && phase == PH_PLAY && G.state == SH_PLAY && G.turn == 1 && G.pend < 0;
		if (ai) { uint64_t t = now_us(); uint32_t us = ai_at > t ? (uint32_t)(ai_at - t) : 0; if (to > us) to = us; }
		int got = mv_event(&e, to) == 1, dirty = 0;
		if (ai && now_us() >= ai_at) {
			local_shot(1, sh_ai(&G, 1, level, &rng));
			if (G.state == SH_PLAY && G.turn == 1) ai_at = now_us() + (fast ? 0 : 500000);
			dirty = 1;
		}
		if (net) {
			net_tick();
			uint32_t s = sig();
			if (s != last_sig) { last_sig = s; dirty = 1; title(); }
		}
		if (got && e.win == w && u && mv_ui_event(u, &e, &a) == 1) {
			if (a.what == MV_UI_PRESS) {
				if (a.id == e_rand) { hand = -1; sh_random(&pf, G.rules, &rng); }
				if (a.id == e_clear) { hand = -1; sh_fleet_clear(&pf); }
				if (a.id == e_done && phase == PH_PLACE) placed_done();
				if (a.id == e_show && phase == PH_CURTAIN) curtain_open();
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
				case M_GAMES: my_games(); break;
				case M_JOIN: join_dialog(0); break;
				case M_RESIGN: resign(); break;
				case M_SOUND: sound = !sound; break;
				case M_CLOSE: quit = 1; break;
				case M_ABOUT: about(); break;
				}
				dirty = 1;
				break;
			case MV_EV_KEY_DOWN: key(&e); dirty = 1; break;
			case MV_EV_MOUSE_MOVE:
				mx = e.x; my = e.y;
				if (phase == PH_PLACE) { if (hand >= 0) { hand_moved = 1; dirty = 1; } }
				else { int h = can_shoot() >= 0 ? cell_at(SEA1, e.x, e.y) : -1; if (h != hover || kcur >= 0) { hover = h; kcur = -1; dirty = 1; } }
				break;
			case MV_EV_LEAVE: mx = my = -1; if (hover >= 0) { hover = -1; dirty = 1; } break;
			case MV_EV_BUTTON_DOWN:
				if (phase == PH_PLACE) place_down(&e);
				else if (e.button == 1) shoot(cell_at(SEA1, e.x, e.y));
				dirty = 1;
				break;
			case MV_EV_BUTTON_UP: if (phase == PH_PLACE) { place_up(&e); dirty = 1; } break;
			}
		}
		if (dirty) { menu_marks(); title(); redraw(); dump(); }
	}
	cfg_write();
	net_flush();
	if (net_up) mn_stop();
	if (u) mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
