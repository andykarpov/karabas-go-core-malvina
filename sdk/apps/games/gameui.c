/* Malvina OS (О21): the net half every game with an opponent shares (the approved sketch docs/sketches/o21-games.png
 * D, E and the join dialog): the player known to the server (hello: the name and token of games.cfg "net." lines),
 * «Пригласить по сети» (D: the code shown while the game goes on in the main window), «Войти по коду» (the code
 * checked on the server as typed), «Мои партии» (E: the net games of all the games), the dialogs' loop (Ctrl+V / C / X
 * in their fields). The game gives its hooks (struct gu_game): its rules, what a game made / joined / left means.
 * The texts: the program's catalog (its l10n_cat), numbers 650..749 kept for this file in every game's catalog. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "locale.h"
#include "l10n.h"
#include "gamecfg.h"
#include "gameui.h"

extern mv_catalog_t *l10n_cat;          /* the program's catalog: these texts in it (650..749) */
const struct gu_game *gu_g;
mv_ui_t *gu_ui;
const char *gu_server = MG_BASE;
char gu_nick[MG_NICK + 1], gu_token[33];
mv_font_t *gu_r12, *gu_r13, *gu_b24;
int gu_fast;
const char *const gu_okb[1] = { "OK" };
static char peek_rules[44];
static int64_t now_fix;                 /* <GAME>_NOW: the tests' time (s) */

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

void gu_init(const struct gu_game *g, mv_ui_t *main_ui)
{
	gu_g = g;
	gu_ui = main_ui;
	char v[64];
	snprintf(v, sizeof v, "%s_NOW", g->env);
	const char *t = mv_getenv(v);
	if (t) now_fix = strtoll(t, 0, 10);
}
int gu_cfg_line(const char *ln)
{
	if (!strncmp(ln, "net.nick = ", 11)) { mg_nick(gu_nick, ln + 11); return 1; }
	if (!strncmp(ln, "net.token = ", 12) && strlen(ln + 12) == 32) { memcpy(gu_token, ln + 12, 33); return 1; }
	return 0;
}
void gu_cfg_save(void)
{
	if (!gu_nick[0] && !gu_token[0]) return;
	char out[120];
	snprintf(out, sizeof out, "net.nick = %s\nnet.token = %s\n", gu_nick, gu_token);
	gc_save("net.", out);
}
int64_t gu_now(void) { return now_fix ? now_fix : mv_clock(); }

/* ---------------------------------------------------------------- the net calls from the dialogs */
static int net_up;
static int call_any(int op, const char *a, const char *b, int x, const char *prev, struct mn_result *out)
{                                        /* a call, waited for (the dialogs: their window drawn, input waits) */
	static struct mn_result tmp;
	if (!out) out = &tmp;
	if (gu_g->calling) gu_g->calling();   /* a call of the game's own in flight: its result is overwritten */
	for (int k = 0; mn_busy() && k < 600; k++) mv_sleep_us(50000);
	if (!(op == MN_NEW ? mn_new(a, b, x, prev) : mn_call(op, a, b, x))) return 0;
	for (int k = 0; k < 600; k++) {     /* 30 s: mghttp gives up sooner */
		if (mn_result(out)) return out->st == MG_S_POLLED || out->st == MG_S_SENT;
		mv_sleep_us(50000);
	}
	return 0;
}
int gu_call(int op, const char *a, const char *b, int x, struct mn_result *out) { return call_any(op, a, b, x, 0, out); }
void gu_stop(void) { if (net_up) { mn_stop(); net_up = 0; } }
static int new_wait(const char *rules, int deck, const char *prev, struct mn_result *out)
{
	return call_any(MN_NEW, gu_g->id, rules, deck, prev, out);
}
int gu_hello(void)              /* the task started, the player known to the server (a token kept) */
{
	if (!net_up) {
		if (mn_start(gu_server, gu_token) < 0) return 0;
		net_up = 1;
	}
	struct mn_result *res = malloc(sizeof *res);
	int ok = res && gu_call(MN_HELLO, gu_nick[0] ? gu_nick : "Malvina", 0, 0, res);
	if (ok && res->r.nick[0]) mg_nick(gu_nick, res->r.nick);
	free(res);
	if (ok && mn_token()[0] && strcmp(gu_token, mn_token())) { snprintf(gu_token, sizeof gu_token, "%s", mn_token()); if (gu_g->cfg) gu_g->cfg(); }
	return ok;
}
const char *gu_why(const char *why)
{
	if (!strcmp(why, "nogame")) return T(650, "No such game");
	if (!strcmp(why, "taken")) return T(651, "The game has two players already");
	if (!strcmp(why, "many")) return T(652, "Too many games wait for you (5 at most)");
	if (!strcmp(why, "limit")) return T(653, "The server is busy: try again in a minute");
	if (!why[0]) return T(654, "No answer from karabas.uk");
	return why;
}

/* ---------------------------------------------------------------- the dialogs */
int gu_dialog_loop(mv_win_t *d, mv_ui_t *du, int32_t ok, int32_t cancel, int32_t extra, int *pressed_extra,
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
mv_win_t *gu_dlg_open(const char *title, int ww, int hh, mv_ui_t **du)
{
	struct mv_win_new n = { sizeof n, title, MV_WIN_CENTER, MV_WIN_CENTER, ww, hh, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&n);
	*du = d ? mv_ui_new(d) : 0;
	if (d && !*du) { mv_win_close(d); d = 0; }
	if (d) { mv_surface_t *s = mv_win_surface(d); if (s) mv_fill(s, 0, (mv_color_t)GU_PAGE); }
	return d;
}
int32_t gu_add(mv_ui_t *du, int kind, int fl, int x, int y, int ww, int hh, const char *t, int32_t value, int group)
{
	struct mv_ui_item it = { sizeof it, (uint16_t)kind, (uint16_t)fl, (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh, 0, (uint8_t)group, 0, t, 0, value, 0, 0, 0 };
	return mv_ui_add(du, &it);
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
	rect(s, x, y, 210, 52, GU_WHITE);
	frame(s, x, y, 210, 52, GU_ACC_L);
	ctext(s, gu_b24, x + 105, y + 36, c, GU_ACC);
}
void gu_invite(const char *rules, int deck, const char *prev)
{
	if (!gu_hello()) { mv_ui_alert(gu_ui, T(680, "Invite over the net"), gu_why(""), gu_okb, 1); return; }
	gu_g->quit();
	struct mn_result *res = malloc(sizeof *res);
	int ok = res && new_wait(rules, deck, prev, res) && res->r.code[0];
	if (!ok) {
		char why[16] = "";
		if (res) snprintf(why, sizeof why, "%s", res->st == MG_S_NET ? "" : res->r.why);
		mv_ui_alert(gu_ui, T(680, "Invite over the net"), gu_why(why), gu_okb, 1);
		free(res);
		gu_g->local();
		return;
	}
	int side = res->r.side, joined = res->r.state == MG_PLAY;
	char theirs[44];                    /* a rematch the opponent had made: joined, by its rules (the chess colours) */
	snprintf(theirs, sizeof theirs, "%s", gu_g->rules_ok(res->r.rules) ? res->r.rules : rules);
	free(res);
	if (joined) { gu_g->begin(side, theirs, GU_JOIN); return; }
	gu_g->begin(side, rules, GU_INVITE);
	char code[8];
	struct mn_status NS;
	mn_status(&NS);
	snprintf(code, sizeof code, "%s", NS.code);
	mv_ui_t *du;
	mv_win_t *d = gu_dlg_open(T(680, "Invite over the net"), 420, 254, &du);
	if (!d) return;
	int32_t copy = gu_add(du, MV_UI_BUTTON, 0, 250, 57, 140, 0, T(681, "Copy"), 0, 0);
	int32_t cancel = gu_add(du, MV_UI_BUTTON, 0, 420 - 220, 254 - 40, 100, 0, T(682, "Cancel game"), 0, 0);
	int32_t wait = gu_add(du, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_CANCEL, 420 - 112, 254 - 40, 96, 0, T(683, "Wait"), 0, 0);
	mv_ui_draw(du);
	mv_surface_t *s = mv_win_surface(d);
	if (s) {
		mv_text(s, gu_r13, 20, 30, T(684, "The game is made on karabas.uk. Its code:"), -1, (mv_color_t)GU_TXT);
		code_box(s, 20, 44, code);
		mv_text(s, gu_r13, 20, 124, T(685, "Give the code to the opponent: they choose"), -1, (mv_color_t)GU_TXT);
		mv_text(s, gu_r13, 20, 142, T(686, "«Game → Join by code» on their Malvina."), -1, (mv_color_t)GU_TXT);
		mv_text(s, gu_r12, 20, 166, T(687, "The game waits for them 7 days; a move a day is fine."), -1, (mv_color_t)GU_DIM);
		mv_text(s, gu_r13, 46, 205, T(688, "Waiting for the opponent…"), -1, (mv_color_t)GU_TXT);
		spinner(s, 20, 200, 0);
	}
	mv_win_update(d, 0);
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	int quit = 0, k0 = 0;
	while (!quit) {
		int got = mv_event(&e, 120000) == 1;
		if (!got) {
			if (gu_g->tick) gu_g->tick();
			mn_status(&NS);
			if (s) { rect(s, 20, 190, 22, 22, GU_PAGE); spinner(s, 20, 200, gu_fast ? 0 : k0++); mv_win_update(d, &(mv_rect_t){ 20, 190, 22, 22 }); }
			if (NS.state != MG_WAIT) quit = 1;           /* the opponent came */
			continue;
		}
		if (e.win != d) continue;
		if (e.type == MV_EV_CLOSE) break;
		if (mv_ui_event(du, &e, &a) == 1 && a.what == MV_UI_PRESS) {
			if (a.id == copy) mv_clip_put("text/plain;charset=utf-8", code, (uint32_t)strlen(code));   /* ui's type: a field pastes it */
			if (a.id == wait) quit = 1;
			if (a.id == cancel) {
				gu_call(MN_BYE, 0, 0, 0, 0);
				mn_leave();
				gu_g->local();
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
	uint32_t col = GU_HIT;
	if (mg_code(c, t)) {
		struct mn_result *res = malloc(sizeof *res);
		int ok = res && gu_call(MN_PEEK, c, 0, 0, res);
		if (!ok) snprintf(line, sizeof line, "%s", gu_why(res && res->st != MG_S_NET ? res->r.why : ""));
		else if (strcmp(res->r.game, gu_g->id) || !gu_g->rules_ok(res->r.rules))
			snprintf(line, sizeof line, "%s", T(690, "This code is a game of another kind"));
		else {
			snprintf(peek_rules, sizeof peek_rules, "%s", res->r.rules);
			gu_g->peek_line(line, sizeof line, res->r.rules, res->r.by[0] ? res->r.by : "—");
			col = GU_GREEN;
			jd_good = 1;
		}
		free(res);
	}
	mv_ui_enable(jd_u, jd_ok, jd_good);
	mv_ui_draw(jd_u);
	if (s && line[0]) {
		mv_text(s, gu_r12, 20, 110, line, mv_text_fit(gu_r12, line, -1, 370), (mv_color_t)col);
		mv_text(s, gu_r12, 20, 128, T(695, "(checked on karabas.uk as typed)"), -1, (mv_color_t)GU_DIM);
	}
	mv_win_update(jd_w, 0);
}
static void jd_on(const struct mv_ui_act *a)
{
	if ((a->id == jd_f || a->id == -1) && a->what == MV_UI_EDIT) jd_check();
}
void gu_join(const char *given)
{
	if (!gu_hello()) { mv_ui_alert(gu_ui, T(696, "Join by code"), gu_why(""), gu_okb, 1); return; }
	mv_ui_t *du;
	mv_win_t *d = gu_dlg_open(T(696, "Join by code"), 400, 190, &du);
	if (!d) return;
	jd_u = du;
	jd_w = d;
	gu_add(du, MV_UI_LABEL, 0, 20, 24, 300, 16, T(697, "The game's code from a friend:"), 0, 0);
	struct mv_ui_item f = { sizeof f, MV_UI_FIELD, 0, 20, 44, 200, 0, 0, 0, 0, given ? given : "", "K7Q-42M", 0, 12, 0, 0 };
	jd_f = mv_ui_add(du, &f);
	int32_t cancel = gu_add(du, MV_UI_BUTTON, MV_UI_CANCEL, 400 - 214, 190 - 40, 96, 0, T(676, "Cancel"), 0, 0);
	jd_ok = gu_add(du, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_OFF, 400 - 110, 190 - 40, 96, 0, T(698, "Join"), 0, 0);
	mv_ui_focus(du, jd_f);
	mv_ui_draw(du);
	mv_win_update(d, 0);
	jd_good = 0;
	if (given) jd_check();
	int go;
	while ((go = gu_dialog_loop(d, du, jd_ok, cancel, -1, 0, jd_on)) && !jd_good) { }
	char t[32], c[8] = "";
	mv_ui_text_get(du, jd_f, t, sizeof t);
	mg_code(c, t);
	mv_ui_free(du);
	mv_win_close(d);
	jd_u = 0;
	if (!go) return;
	struct mn_result *res = malloc(sizeof *res);
	gu_g->quit();
	int ok = res && gu_call(MN_JOIN, c, 0, 0, res) && res->r.code[0];
	if (!ok) {
		mv_ui_alert(gu_ui, T(696, "Join by code"), gu_why(res && res->st != MG_S_NET ? res->r.why : ""), gu_okb, 1);
		free(res);
		gu_g->local();
		return;
	}
	int side = res->r.side;
	free(res);
	gu_g->begin(side, peek_rules, GU_JOIN);
}
void gu_open(const char *c)             /* «Мои партии»: a game of this player opened again (the server knows the seat) */
{
	struct mn_result *res = malloc(sizeof *res);
	gu_g->quit();
	int ok = res && gu_call(MN_JOIN, c, 0, 0, res) && res->r.code[0];
	if (ok && (strcmp(res->r.game, gu_g->id) || !gu_g->rules_ok(res->r.rules))) ok = 0;
	if (!ok) { free(res); mv_ui_alert(gu_ui, T(700, "My games"), gu_why(""), gu_okb, 1); gu_g->local(); return; }
	int side = res->r.side;
	char rl[44];
	snprintf(rl, sizeof rl, "%s", res->r.rules);
	free(res);
	gu_g->begin(side, rl, GU_RESUME);
}

/* «Мои партии» (E): the player's net games of every game; Battleship's open here */
static void when_text(char *t, int size, int64_t last)
{
	static const struct mv_tstr mon[12] = {
		TS(710, "Jan"), TS(711, "Feb"), TS(712, "Mar"), TS(713, "Apr"), TS(714, "May"), TS(715, "Jun"),
		TS(716, "Jul"), TS(717, "Aug"), TS(718, "Sep"), TS(719, "Oct"), TS(720, "Nov"), TS(721, "Dec") };
	int64_t now = gu_now(), l = last + mv_tz_offset(last), n = now + mv_tz_offset(now);
	int32_t d = gc_day(l), dn = gc_day(n);
	int hm = (int)(((l % 86400) + 86400) % 86400 / 60);
	if (d == dn) snprintf(t, (size_t)size, T(722, "today %d:%02d"), hm / 60, hm % 60);
	else if (gc_day(n - 86400) == d) snprintf(t, (size_t)size, T(723, "yesterday %d:%02d"), hm / 60, hm % 60);
	else snprintf(t, (size_t)size, "%d %s %d:%02d", (int)(d % 100), TT(mon[(d / 100 % 100 + 11) % 12]), hm / 60, hm % 60);
}
static const char *game_prog(const char *g)     /* its program in /disk/Programs/Games, 0: not here */
{
	return !strcmp(g, "ships") ? "Ships" : !strcmp(g, "durak") ? "Durak" : !strcmp(g, "chess") ? "Chess" : !strcmp(g, "checkers") ? "Checkers" : !strcmp(g, "corners") ? "Corners" : !strcmp(g, "gomoku") ? "Gomoku" : !strcmp(g, "nardy") ? "Nardy" : !strcmp(g, "tictac") ? "TicTac" : 0;
}
static const char *game_name(const char *g)
{
	if (!strcmp(g, "ships")) return T(740, "Battleship");
	if (!strcmp(g, "durak")) return T(724, "Durak");
	if (!strcmp(g, "chess")) return T(742, "Chess");
	if (!strcmp(g, "checkers")) return T(743, "Checkers");
	if (!strcmp(g, "corners")) return T(744, "Corners");
	if (!strcmp(g, "gomoku")) return T(745, "Gomoku");
	if (!strcmp(g, "nardy")) return T(746, "Nardy");
	if (!strcmp(g, "tictac")) return T(747, "Noughts and crosses");
	return g;
}
void gu_my_games(void)
{
	if (!gu_hello()) { mv_ui_alert(gu_ui, T(700, "My games"), gu_why(""), gu_okb, 1); return; }
	enum { DW = 680, DH = 400 };
	mv_ui_t *du;
	mv_win_t *d = gu_dlg_open(T(700, "My games"), DW, DH, &du);
	if (!d) return;
	struct mn_result *res = malloc(sizeof *res);
	static char cells[MN_ITEMS][160];
	static struct mv_ui_row rows[MN_ITEMS];
	int32_t refresh = gu_add(du, MV_UI_BUTTON, 0, DW - 116, 8, 100, 0, T(701, "Refresh"), 0, 0);
	int32_t tab = gu_add(du, MV_UI_TABLE, 0, 10, 44, DW - 20, DH - 44 - 78, 0, -1, 0);
	struct mv_ui_col cols[5] = { { T(702, "Game"), 170, 0 }, { T(703, "Opponent"), 120, 0 }, { T(704, "State"), 160, 0 },
	                             { T(705, "Last move"), 120, 0 }, { T(706, "Code"), 0, 0 } };
	mv_ui_columns(du, tab, cols, 5);
	int32_t joinb = gu_add(du, MV_UI_BUTTON, 0, 16, DH - 46, 150, 0, T(707, "Join by code…"), 0, 0);
	int32_t drop = gu_add(du, MV_UI_BUTTON, 0, 176, DH - 46, 140, 0, T(708, "Remove from list"), 0, 0);
	int32_t openb = gu_add(du, MV_UI_BUTTON, MV_UI_DEFAULT, DW - 116, DH - 46, 100, 0, T(709, "Open"), 0, 0);
	int n = 0, act = 0;
	char pick[8] = "", pick_game[16] = "";
	for (int again = 1; again; ) {
		again = 0;
		int ok = res && gu_call(MN_LIST, 0, 0, 0, res);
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
			if (it->state == MG_WAIT) st = T(725, "Waiting for the opponent");
			else if (it->state == MG_END) st = it->res == 'd' ? T(726, "A draw") : it->res - '0' == it->side ? T(727, "You won") : T(728, "You lost");
			else st = it->mine ? T(729, "Your turn") : T(730, "Their turn");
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
			if (!ok) snprintf(t, sizeof t, "%s", gu_why(res && res->st != MG_S_NET ? res->r.why : ""));
			else {
				char hm[16];
				int64_t now = gu_now(), l = now + mv_tz_offset(now);
				int m = (int)(((l % 86400) + 86400) % 86400 / 60);
				snprintf(hm, sizeof hm, "%d:%02d", m / 60, m % 60);
				snprintf(t, sizeof t, T(731, "The net games of all the games · karabas.uk · updated %s"), hm);
			}
			mv_text(s, gu_r13, 16, 28, t, -1, (mv_color_t)(ok ? GU_TXT : GU_HIT));
			char a[64];
			if (mine) snprintf(a, sizeof a, P(734, mine, "A move waits for you in %d game", "A move waits for you in %d games"), mine);
			else snprintf(a, sizeof a, "%s", T(732, "No game waits for your move"));
			snprintf(t, sizeof t, "%s · %s", a, T(733, "A game without moves for 30 days is removed from the server."));
			mv_text(s, gu_r12, 16, DH - 58, t, mv_text_fit(gu_r12, t, -1, DW - 32), (mv_color_t)GU_DIM);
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
				snprintf(pick, sizeof pick, "%s", res->items[sel].code);
				snprintf(pick_game, sizeof pick_game, "%s", res->items[sel].game);
				act = strcmp(pick_game, gu_g->id) ? 3 : 1;  /* another game's: opened by its program */
				if (act == 3 && !game_prog(pick_game)) { act = 0; continue; }
				break;
			}
			struct mn_status NS;
			mn_status(&NS);
			if (a.what == MV_UI_PRESS && a.id == drop && strcmp(res->items[sel].code, NS.code)) {
				int was = NS.code[0] != 0;   /* bye acts on the task's game: it joined first */
				char cur[8];
				snprintf(cur, sizeof cur, "%s", NS.code);
				if (gu_call(MN_JOIN, res->items[sel].code, 0, 0, 0)) gu_call(MN_BYE, 0, 0, 0, 0);
				if (was && cur[0]) gu_call(MN_JOIN, cur, 0, 0, 0);
				else mn_leave();
				again = 1;
				break;
			}
		}
	}
	free(res);
	mv_ui_free(du);
	mv_win_close(d);
	if (act == 1) gu_open(pick);
	if (act == 3) {                     /* another game's: its program, the code given (--open) */
		char path[64];
		snprintf(path, sizeof path, "/disk/Programs/Games/%s.mvx", game_prog(pick_game));
		const char *av[4] = { path, "--open", pick, 0 };
		struct mv_exec x = { sizeof x, path, av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
		if (mv_exec(&x) <= 0) mv_ui_alert(gu_ui, T(700, "My games"), T(741, "The game's program did not start"), gu_okb, 1);
	}
	if (act == 2) gu_join(0);
}

