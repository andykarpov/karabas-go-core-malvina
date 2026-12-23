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
/* О21.10 (the approved sketch docs/sketches/o21-netwait.png): no dialog waits in silence. A call is a job the dialog's
 * loop steps between its events, so its window is there at once, shows how far the job is and can give it up. A job
 * makes the player known to the server first (hello: once a run, again for another name or a forgotten token) */
enum { J_HELLO, J_CALL };
enum { J_RUNS, J_OK, J_BAD, J_GONE };   /* (J_GONE: given up) */
static struct { int op, stage, posted, again, x; char a[80], b[80], prev[8]; uint64_t t0; } J;
static struct mn_result JR;             /* its outcome */
static int net_up, known;
static char known_nick[MG_NICK + 1];
static uint64_t now_us(void) { return mv_time_us(); }
void gu_stop(void) { if (net_up) { mn_stop(); net_up = 0; } }
static void job(int op, const char *a, const char *b, int x, const char *prev)  /* op 0: the hello alone */
{
	memset(&J, 0, sizeof J);
	J.op = op;
	J.x = x;
	snprintf(J.a, sizeof J.a, "%s", a ? a : "");
	snprintf(J.b, sizeof J.b, "%s", b ? b : "");
	snprintf(J.prev, sizeof J.prev, "%s", prev ? prev : "");
	J.stage = known && !strcmp(known_nick, gu_nick) ? J_CALL : J_HELLO;
	J.t0 = now_us();
	if (!net_up && mn_start(gu_server, gu_token) > 0) net_up = 1;
}
static int job_bad(void) { JR.st = MG_S_NET; JR.r.why[0] = 0; return J_BAD; }
static int job_step(void)
{
	if (!net_up) return job_bad();
	if (!J.posted) {
		if (J.stage == J_CALL && !J.op) return J_OK;
		if (J.stage == J_CALL && (J.op == MN_NEW || J.op == MN_JOIN) && gu_g->idle && !gu_g->idle()) {
			struct mn_status ns;        /* my last move on its way goes first; no server: nothing is left, nothing is lost */
			if (now_us() - J.t0 < 8000000) return J_RUNS;
			mn_status(&ns);
			if (ns.net) return job_bad();
		}
		if (mn_busy()) return now_us() - J.t0 > 30000000 ? job_bad() : J_RUNS;
		if (gu_g->calling) gu_g->calling();     /* a call of the game's own: its result is lost */
		mn_result(&JR);             /* (an old call's) */
		J.posted = J.stage == J_HELLO ? mn_call(MN_HELLO, gu_nick[0] ? gu_nick : "Malvina", 0, 0)
			: J.op == MN_NEW ? mn_new(J.a, J.b, J.x, J.prev) : mn_call(J.op, J.a, J.b, J.x);
		return J_RUNS;
	}
	int busy = mn_busy();
	if (!mn_result(&JR)) {
		if (!busy) return J_GONE;
		if (now_us() - J.t0 < 45000000) return J_RUNS;  /* (mghttp gives up sooner) */
		mn_abort();
		return job_bad();
	}
	int ok = JR.st == MG_S_POLLED || JR.st == MG_S_SENT;
	if (JR.st == MG_S_NET) JR.r.why[0] = 0;
	if (J.stage == J_HELLO) {
		if (!ok) return J_BAD;
		if (JR.r.nick[0]) mg_nick(gu_nick, JR.r.nick);
		known = 1;
		snprintf(known_nick, sizeof known_nick, "%s", gu_nick);
		if (mn_token()[0] && strcmp(gu_token, mn_token())) { snprintf(gu_token, sizeof gu_token, "%s", mn_token()); if (gu_g->cfg) gu_g->cfg(); }
		J.stage = J_CALL;
		J.posted = 0;
		return J_RUNS;
	}
	if (!ok && JR.st == MG_S_ERR && !strcmp(JR.r.why, "token") && !J.again) {       /* the server forgot the player */
		J.again = 1;
		J.stage = J_HELLO;
		J.posted = known = 0;
		return J_RUNS;
	}
	return ok ? J_OK : J_BAD;
}
static int job_drop(void)               /* given up: 1; 0: its result is here already, step it */
{
	return !J.posted || mn_abort();
}
static int slow(void) { return now_us() - J.t0 > 5000000; }
static void slow_text(char *t, int size)        /* the line under a wait */
{
	if (!slow()) snprintf(t, (size_t)size, "%s", T(659, "This takes a few seconds."));
	else if (gu_fast) snprintf(t, (size_t)size, "%s", T(661, "The server is slow to answer…"));
	else snprintf(t, (size_t)size, T(660, "The server is slow to answer — %d s…"), (int)((now_us() - J.t0) / 1000000));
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
/* the system's look changed under a dialog: ui draws its elements anew over the texts; 1: the dialog paints all again */
static int relook(const struct mv_event *e)
{
	if (e->type != MV_EV_LOOK) return 0;
	th_take();
	return 1;
}
mv_win_t *gu_dlg_open(const char *title, int ww, int hh, mv_ui_t **du)
{
	struct mv_win_new n = { sizeof n, title, MV_WIN_CENTER, MV_WIN_CENTER, ww, hh, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	th_take();                          /* the look is each file's own (theme.h: static): the game's th_take is not this one's */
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


static void spinner(mv_surface_t *s, int x, int y, int k0)
{
	static const int8_t dx[8] = { 7, 5, 0, -5, -7, -5, 0, 5 }, dy[8] = { 0, 5, 7, 5, 0, -5, -7, -5 };
	for (int k = 0; k < 8; k++) {
		int f = (k + k0) % 8 + 1;       /* 1..8 */
		uint32_t c = 0xFF000000u | (uint32_t)((TH(0x3C, 0x8C) * f + TH(0xF7, 0x21) * (8 - f)) / 8) << 16 | (uint32_t)((TH(0x5A, 0xB0) * f + TH(0xF7, 0x28) * (8 - f)) / 8) << 8 | (uint32_t)((TH(0x8C, 0xF0) * f + TH(0xF7, 0x39) * (8 - f)) / 8);
		rect(s, x + 8 + dx[k] - 1, y + dy[k] - 1, 3, 3, c);
	}
}
static int beat;                        /* the waits' pictures: a step each 120 ms (the tests: still) */
static void spin_at(mv_surface_t *s, int x, int y)
{
	spinner(s, x, y, gu_fast ? 0 : beat);       /* its dots stay in place, only their colours go round: nothing to wipe */
}
static void bar_at(mv_surface_t *s, int x, int y)       /* 182 x 6: how long is not known, a piece goes from side to side */
{
	int at = gu_fast ? 34 : beat * 9 % 274;
	if (at > 137) at = 274 - at;
	if (at) rect(s, x, y, at, 6, TH(0xFFDEE4EEu, 0xFF364358u));      /* nothing painted twice: no flicker */
	rect(s, x + at, y, 45, 6, GU_ACC);
	if (at < 137) rect(s, x + at + 45, y, 137 - at, 6, TH(0xFFDEE4EEu, 0xFF364358u));
}
/* the dialog's line that tells how the wait goes: wiped and drawn only when it says another thing (all: on a page just
 * painted), else it would flicker. y its base line */
static void wait_line(mv_surface_t *s, const mv_font_t *f, int x, int y, int ww, const char *t, uint32_t col, uint32_t back, int all)
{
	static char was[160];
	if (!all && !strcmp(was, t)) return;
	snprintf(was, sizeof was, "%s", t);
	if (!all) rect(s, x, y - 12, ww, 17, back);
	mv_text(s, f, x, y, t, mv_text_fit(f, t, -1, ww), (mv_color_t)col);
}
enum { ST_LATER, ST_NOW, ST_DONE, ST_BAD };
static void step_at(mv_surface_t *s, int x, int y, int how, const char *t)
{
	if (how == ST_NOW) spin_at(s, x, y - 4);
	else if (how == ST_DONE) {
		for (int k = 0; k < 4; k++) rect(s, x + 2 + k, y - 5 + k, 2, 2, GU_GREEN);
		for (int k = 0; k < 7; k++) rect(s, x + 5 + k, y - 2 - k, 2, 2, GU_GREEN);
	} else if (how == ST_BAD) {
		for (int k = 0; k < 8; k++) { rect(s, x + 3 + k, y - 8 + k, 2, 2, GU_HIT); rect(s, x + 10 - k, y - 8 + k, 2, 2, GU_HIT); }
	} else rect(s, x + 6, y - 5, 3, 3, TH(0xFFB4BAC4u, TD_OFF));
	mv_text(s, gu_r13, x + 24, y, t, mv_text_fit(gu_r13, t, -1, 350), (mv_color_t)(how == ST_LATER ? GU_DIM : how == ST_BAD ? GU_HIT : GU_TXT));
}
static int tick_due(uint64_t *at)
{
	uint64_t t = now_us();
	if (t - *at < 120000) return 0;
	*at = t;
	beat++;
	return 1;
}
static void code_box(mv_surface_t *s, int x, int y, const char *c)
{
	rect(s, x, y, 210, 52, GU_WHITE);
	frame(s, x, y, 210, 52, GU_ACC_L);
	ctext(s, gu_b24, x + 105, y + 36, c, GU_ACC);
}
/* «Пригласить по сети» (D): the window at once, the steps and then the code in it; the game before it stays on the table
 * until the code is here; then placing goes on in the main window meanwhile */
enum { IV_MAKES, IV_BAD, IV_READY, IV_BYE };
static void iv_paint(mv_win_t *d, mv_ui_t *du, int st, const char *code, int all)
{
	mv_surface_t *s = mv_win_surface(d);
	char t[160];
	if (!s) return;
	if (all) mv_ui_draw(du);
	if (st == IV_READY || st == IV_BYE) {
		if (all) {
			mv_text(s, gu_r13, 20, 30, T(684, "The game is made on karabas.uk. Its code:"), -1, (mv_color_t)GU_TXT);
			code_box(s, 20, 44, code);
			mv_text(s, gu_r13, 20, 124, T(685, "Give the code to the opponent: they choose"), -1, (mv_color_t)GU_TXT);
			mv_text(s, gu_r13, 20, 142, T(686, "«Game → Join by code» on their Malvina."), -1, (mv_color_t)GU_TXT);
			mv_text(s, gu_r12, 20, 166, T(687, "The game waits for them 7 days; a move a day is fine."), -1, (mv_color_t)GU_DIM);
			mv_text(s, gu_r13, 46, 205, st == IV_BYE ? T(670, "Cancelling the game…") : T(688, "Waiting for the opponent…"), -1, (mv_color_t)GU_TXT);
		}
		spin_at(s, 20, 200);
		mv_win_update(d, all ? 0 : &(mv_rect_t){ 20, 190, 22, 22 });
		return;
	}
	int call = J.stage == J_CALL;
	if (all) {
		mv_text(s, gu_r13, 20, 30, st == IV_BAD ? T(662, "The game is not made") : T(655, "Making a game on karabas.uk…"), -1, (mv_color_t)GU_TXT);
		code_box(s, 20, 44, "");
		mv_text(s, gu_r12, 34, 65, T(656, "the game's code will be here"), -1, (mv_color_t)GU_DIM);
	}
	static int stage;
	if (all || stage != J.stage) rect(s, 20, 117, 390, 47, GU_PAGE);
	if (st == IV_BAD) {
		const char *why = gu_why(JR.r.why);
		step_at(s, 20, 131, call ? ST_DONE : ST_BAD, call ? T(657, "The link to the server") : why);
		step_at(s, 20, 153, call ? ST_BAD : ST_LATER, call ? why : T(658, "A new game and its code"));
		snprintf(t, sizeof t, "%s", JR.r.why[0] ? "" : T(664, "Check the network: «Settings → Network»."));
	} else {
		bar_at(s, 34, 76);
		if (all || stage != J.stage) {
			step_at(s, 20, 131, call ? ST_DONE : ST_NOW, T(657, "The link to the server"));
			step_at(s, 20, 153, call ? ST_NOW : ST_LATER, T(658, "A new game and its code"));
		} else spin_at(s, 20, call ? 149 : 127);
		slow_text(t, sizeof t);
	}
	stage = J.stage;
	wait_line(s, gu_r12, 20, 181, 390, t, GU_DIM, GU_PAGE, all);
	mv_win_update(d, all ? 0 : &(mv_rect_t){ 20, 76, 390, 113 });
}
void gu_invite(const char *rules, int deck, const char *prev)
{
	mv_ui_t *du;
	job(MN_NEW, gu_g->id, rules, deck, prev);
	job_step();                         /* asked already while the window is drawn */
	mv_win_t *d = gu_dlg_open(T(680, "Invite over the net"), 420, 254, &du);
	if (!d) { job_drop(); return; }
	int32_t copy = gu_add(du, MV_UI_BUTTON, MV_UI_OFF, 250, 57, 140, 0, T(681, "Copy"), 0, 0);
	int32_t cancel = gu_add(du, MV_UI_BUTTON, MV_UI_HIDDEN, 420 - 220, 254 - 40, 100, 0, T(682, "Cancel game"), 0, 0);
	int32_t wait = gu_add(du, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_CANCEL | MV_UI_HIDDEN, 420 - 112, 254 - 40, 96, 0, T(683, "Wait"), 0, 0);
	int32_t no = gu_add(du, MV_UI_BUTTON, MV_UI_CANCEL, 420 - 112, 254 - 40, 96, 0, T(676, "Cancel"), 0, 0);
	int32_t no2 = gu_add(du, MV_UI_BUTTON, MV_UI_CANCEL | MV_UI_HIDDEN, 420 - 220, 254 - 40, 96, 0, T(676, "Cancel"), 0, 0);
	int32_t retry = gu_add(du, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_HIDDEN, 420 - 116, 254 - 40, 100, 0, T(663, "Retry"), 0, 0);
	char code[8] = "";
	struct mn_status NS;
	int st = IV_MAKES, quit = 0;
	uint64_t at = now_us();
	beat = 0;
	iv_paint(d, du, st, code, 1);
	while (!quit) {
		struct mv_event e = { .size = sizeof e };
		struct mv_ui_act a = { .size = sizeof a };
		int got = mv_event(&e, 20000) == 1, was = st, stage = J.stage, stop = 0, all = 0;
		if (got && e.win == d) {
			all = relook(&e);
			if (e.type == MV_EV_CLOSE) stop = 1;
			else if (mv_ui_event(du, &e, &a) == 1 && a.what == MV_UI_PRESS) {
				if (a.id == copy) mv_clip_put("text/plain;charset=utf-8", code, (uint32_t)strlen(code));   /* ui's type: a field pastes it */
				if (a.id == wait || a.id == no || a.id == no2) stop = 1;
				if (a.id == retry) { job(MN_NEW, gu_g->id, rules, deck, prev); st = IV_MAKES; }
				if (a.id == cancel && st == IV_READY) { job(MN_BYE, 0, 0, 0, 0); st = IV_BYE; }
			}
		}
		if (stop && (st != IV_MAKES || job_drop())) {
			if (st == IV_BYE) { st = IV_READY; mn_leave(); gu_g->local(); }  /* (the server told, or the game waits out its 7 days) */
			break;
		}
		if (st == IV_MAKES) {
			int r = job_step();
			if (r == J_GONE) break;
			if (r == J_BAD || (r == J_OK && !JR.r.code[0])) st = IV_BAD;
			else if (r == J_OK) {
				int side = JR.r.side, joined = JR.r.state == MG_PLAY;
				char theirs[44];    /* a rematch the opponent had made: joined, by its rules (the chess colours) */
				snprintf(theirs, sizeof theirs, "%s", gu_g->rules_ok(JR.r.rules) ? JR.r.rules : rules);
				if (joined) { mv_ui_free(du); mv_win_close(d); gu_g->begin(side, theirs, GU_JOIN); return; }
				gu_g->begin(side, rules, GU_INVITE);
				mn_status(&NS);
				snprintf(code, sizeof code, "%s", NS.code);
				st = IV_READY;
			}
		} else if (st == IV_BYE && job_step() != J_RUNS) {
			mn_leave();
			gu_g->local();
			break;
		}
		if (st != was) {
			mv_ui_show(du, no, st == IV_MAKES);
			mv_ui_show(du, no2, st == IV_BAD);
			mv_ui_show(du, retry, st == IV_BAD);
			mv_ui_show(du, cancel, st >= IV_READY);
			mv_ui_show(du, wait, st >= IV_READY);
			mv_ui_enable(du, copy, st >= IV_READY);
			mv_ui_enable(du, cancel, st == IV_READY);
		}
		int due = tick_due(&at);
		if (due && st == IV_READY) {
			if (gu_g->tick) gu_g->tick();
			mn_status(&NS);
			if (NS.state != MG_WAIT) quit = 1;      /* the opponent came */
		}
		if (st != was || all) iv_paint(d, du, st, code, 1);
		else if ((due || stage != J.stage) && st != IV_BAD) iv_paint(d, du, st, code, 0);
	}
	mv_ui_free(du);
	mv_win_close(d);
}

/* «Войти по коду»: the window at once, the code typed while the server is reached, checked there as it is typed (peek),
 * then joined */
enum { JN_HELLO, JN_IDLE, JN_PEEK, JN_GOOD, JN_ENTER, JN_BAD, JN_NONET };
static void jn_paint(mv_win_t *d, mv_ui_t *du, int st, const char *line, const char *c, int all)
{
	mv_surface_t *s = mv_win_surface(d);
	char t[160] = "";
	if (!s) return;
	if (all) mv_ui_draw(du);
	int y = st == JN_ENTER ? 109 : 87, spins = st == JN_HELLO || st == JN_PEEK || st == JN_ENTER;
	if (all && line[0]) mv_text(s, gu_r12, 20, 87, line, mv_text_fit(gu_r12, line, -1, 370), (mv_color_t)(st == JN_GOOD || st == JN_ENTER ? GU_GREEN : GU_HIT));
	if (all && (st == JN_GOOD || st == JN_BAD)) mv_text(s, gu_r12, 20, 106, T(695, "(checked on karabas.uk as typed)"), -1, (mv_color_t)GU_DIM);
	if (spins) {
		spin_at(s, 20, y - 4);
		if (st == JN_HELLO) snprintf(t, sizeof t, "%s", T(665, "Linking to karabas.uk… type the code meanwhile"));
		else if (st == JN_PEEK) snprintf(t, sizeof t, T(666, "Looking for the game %s…"), c);
		else snprintf(t, sizeof t, "%s", T(667, "Joining the game…"));
		if (slow()) slow_text(t, sizeof t);
		wait_line(s, gu_r12, 44, y, 340, t, GU_DIM, GU_PAGE, all);
	}
	if (all) mv_win_update(d, 0);
	else if (spins) mv_win_update(d, &(mv_rect_t){ 20, (int16_t)(y - 13), 364, 19 });
}
void gu_join(const char *given)
{
	mv_ui_t *du;
	mv_win_t *d = gu_dlg_open(T(696, "Join by code"), 400, 190, &du);
	if (!d) return;
	gu_add(du, MV_UI_LABEL, 0, 20, 24, 300, 16, T(697, "The game's code from a friend:"), 0, 0);
	struct mv_ui_item f = { sizeof f, MV_UI_FIELD, 0, 20, 44, 200, 0, 0, 0, 0, given ? given : "", "K7Q-42M", 0, 12, 0, 0 };
	int32_t fld = mv_ui_add(du, &f);
	int32_t cancel = gu_add(du, MV_UI_BUTTON, MV_UI_CANCEL, 400 - 214, 190 - 40, 96, 0, T(676, "Cancel"), 0, 0);
	int32_t okb = gu_add(du, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_OFF, 400 - 110, 190 - 40, 96, 0, T(698, "Join"), 0, 0);
	int32_t retry = gu_add(du, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_HIDDEN, 400 - 110, 190 - 40, 96, 0, T(663, "Retry"), 0, 0);
	mv_ui_focus(du, fld);
	char c[8] = "", line[160] = "", rl[44] = "";
	int st = JN_HELLO, edited = given != 0;
	uint64_t at = now_us();
	beat = 0;
	job(0, 0, 0, 0, 0);
	if (job_step() == J_OK) st = JN_IDLE;       /* known already: no wait to show */
	jn_paint(d, du, st, line, c, 1);
	for (;;) {
		struct mv_event e = { .size = sizeof e };
		struct mv_ui_act a = { .size = sizeof a };
		int32_t to = mv_ui_timeout(du);
		int was = st, stop = 0, go = 0, all = 0;
		if (to < 0 || to > 20000) to = 20000;
		int got = mv_event(&e, to) == 1;
		if (got && e.win != d) got = 0;
		if (got) all = relook(&e);
		if (got && e.type == MV_EV_CLOSE) stop = 1;
		else if (got && e.type == MV_EV_KEY_DOWN && (e.mods & MV_MOD_CTRL) && (e.key == 0x19 || e.key == 0x06 || e.key == 0x1B)) {
			mv_ui_edit(du, e.key == 0x19 ? MV_UI_PASTE : e.key == 0x06 ? MV_UI_COPY : MV_UI_CUT);   /* Ctrl+V C X */
			edited |= e.key != 0x06;
		} else if (mv_ui_event(du, got ? &e : 0, &a) == 1) {
			if (a.id == fld && a.what == MV_UI_EDIT) edited = 1;
			if (a.what == MV_UI_PRESS && a.id == cancel) stop = 1;
			if ((a.what == MV_UI_PRESS && a.id == okb) || (a.what == MV_UI_ENTER && st == JN_GOOD)) go = 1;
			if (a.what == MV_UI_PRESS && a.id == retry) { edited = 1; c[0] = 0; st = JN_IDLE; }
		}
		if (stop && (st == JN_IDLE || st == JN_GOOD || st == JN_BAD || st == JN_NONET || job_drop())) break;
		if (edited && st != JN_HELLO && st != JN_ENTER) {
			char t[32], n[8] = "";
			mv_ui_text_get(du, fld, t, sizeof t);
			if (!mg_code(n, t)) n[0] = 0;
			edited = 0;
			if (strcmp(n, c) || !n[0]) {
				if (st == JN_PEEK) job_drop();
				snprintf(c, sizeof c, "%s", n);
				line[0] = 0;
				st = JN_IDLE;
				all = 1;
				if (c[0] || was == JN_NONET) { job(c[0] ? MN_PEEK : 0, c, 0, 0, 0); st = c[0] ? JN_PEEK : JN_HELLO; }
			}
		}
		if (go && st == JN_GOOD) { job(MN_JOIN, c, 0, 0, 0); st = JN_ENTER; }
		int r = st == JN_HELLO || st == JN_PEEK || st == JN_ENTER ? job_step() : J_RUNS;
		if (r == J_GONE) { if (stop || st == JN_ENTER) break; st = JN_IDLE; }
		else if (r == J_BAD) {
			snprintf(line, sizeof line, "%s", gu_why(JR.r.why));
			st = JR.r.why[0] ? JN_BAD : JN_NONET;
		} else if (r == J_OK && st == JN_HELLO) { st = JN_IDLE; edited = 1; }
		else if (r == J_OK && st == JN_PEEK) {
			if (strcmp(JR.r.game, gu_g->id) || !gu_g->rules_ok(JR.r.rules)) {
				snprintf(line, sizeof line, "%s", T(690, "This code is a game of another kind"));
				st = JN_BAD;
			} else {
				snprintf(rl, sizeof rl, "%s", JR.r.rules);
				gu_g->peek_line(line, sizeof line, rl, JR.r.by[0] ? JR.r.by : "—");
				st = JN_GOOD;
			}
		} else if (r == J_OK && st == JN_ENTER) {
			int side = JR.r.side;
			mv_ui_free(du);
			mv_win_close(d);
			gu_g->begin(side, rl, GU_JOIN);
			return;
		}
		if (st != was || all) {
			mv_ui_show(du, retry, st == JN_NONET);
			mv_ui_show(du, okb, st != JN_NONET);
			mv_ui_enable(du, okb, st == JN_GOOD);
			mv_ui_enable(du, fld, st != JN_ENTER);
			if (st != JN_ENTER) mv_ui_focus(du, fld);
			jn_paint(d, du, st, line, c, 1);
		} else if (tick_due(&at)) jn_paint(d, du, st, line, c, 0);
	}
	mv_ui_free(du);
	mv_win_close(d);
}
/* a game of this player opened again («Мои партии», --open; the server knows the seat): a small window while it comes */
void gu_open(const char *c)
{
	mv_ui_t *du;
	mv_win_t *d = gu_dlg_open(T(700, "My games"), 340, 130, &du);
	if (!d) return;
	int32_t no = gu_add(du, MV_UI_BUTTON, MV_UI_CANCEL, 340 - 112, 130 - 40, 96, 0, T(676, "Cancel"), 0, 0);
	int32_t retry = gu_add(du, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_HIDDEN, 340 - 220, 130 - 40, 100, 0, T(663, "Retry"), 0, 0);
	uint64_t at = now_us();
	int bad = 0, was = -1;
	beat = 0;
	job(MN_JOIN, c, 0, 0, 0);
	for (;;) {
		mv_surface_t *s = mv_win_surface(d);
		if (s && (bad != was || (!bad && tick_due(&at)))) {
			char t[160];
			if (bad != was) { mv_ui_show(du, retry, bad); mv_ui_draw(du); }
			if (bad) snprintf(t, sizeof t, "%s", gu_why(bad == 2 ? "nogame" : JR.r.why));
			else if (slow()) slow_text(t, sizeof t);
			else snprintf(t, sizeof t, T(669, "Opening the game %s…"), c);
			wait_line(s, gu_r13, 20, 32, 310, t, bad ? GU_HIT : GU_TXT, GU_PAGE, bad != was);
			if (!bad) bar_at(s, 20, 50);
			mv_win_update(d, bad != was ? 0 : &(mv_rect_t){ 20, 18, 310, 40 });
			was = bad;
		}
		struct mv_event e = { .size = sizeof e };
		struct mv_ui_act a = { .size = sizeof a };
		int stop = 0;
		if (mv_event(&e, 20000) == 1 && e.win == d) {
			if (relook(&e)) was = -1;
			if (e.type == MV_EV_CLOSE) stop = 1;
			else if (mv_ui_event(du, &e, &a) == 1 && a.what == MV_UI_PRESS) {
				if (a.id == no) stop = 1;
				if (a.id == retry) { job(MN_JOIN, c, 0, 0, 0); bad = 0; }
			}
		}
		if (stop && (bad || job_drop())) break;
		if (bad) continue;
		int r = job_step();
		if (r == J_GONE) break;
		if (r == J_BAD) bad = 1;
		if (r == J_OK && (!JR.r.code[0] || strcmp(JR.r.game, gu_g->id) || !gu_g->rules_ok(JR.r.rules))) { bad = 2; mn_leave(); gu_g->local(); }
		else if (r == J_OK) {
			int side = JR.r.side;
			char rl[44];
			snprintf(rl, sizeof rl, "%s", JR.r.rules);
			mv_ui_free(du);
			mv_win_close(d);
			gu_g->begin(side, rl, GU_RESUME);
			return;
		}
	}
	mv_ui_free(du);
	mv_win_close(d);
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
	enum { DW = 680, DH = 400 };
	mv_ui_t *du;
	mv_win_t *d = gu_dlg_open(T(700, "My games"), DW, DH, &du);
	if (!d) return;
	static struct mg_item items[MN_ITEMS];      /* the list shown (JR is the next job's) */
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
	int n = 0, act = 0, loaded = 0;
	job(MN_LIST, 0, 0, 0, 0);
	char pick[8] = "", pick_game[16] = "";
	for (int again = 1; again; ) {
		again = 0;
		const char *doing = J.op == MN_DROP ? T(671, "Removing the game…") : T(668, "Loading the list…");
		uint64_t at = now_us();
		int r, first = 1, gone = 0;
		beat = 0;
		mv_ui_enable(du, refresh, 0);
		mv_ui_enable(du, drop, 0);
		mv_ui_enable(du, openb, 0);
		while ((r = job_step()) == J_RUNS && !gone) {   /* the window is there, the list comes */
			mv_surface_t *s = mv_win_surface(d);
			if (s && (first || tick_due(&at))) {
				char t[160];
				if (first) mv_ui_draw(du);
				snprintf(t, sizeof t, "%s", doing);
				if (slow()) slow_text(t, sizeof t);
				if (first) rect(s, 16, 12, DW - 140, 24, GU_PAGE);
				if (loaded) {           /* the list read again: it stays, the line above it says so */
					spin_at(s, 16, 24);
					wait_line(s, gu_r13, 40, 28, DW - 170, t, GU_TXT, GU_PAGE, first);
				} else {
					if (first) mv_text(s, gu_r13, 16, 28, T(672, "The net games of all the games · karabas.uk"), -1, (mv_color_t)GU_TXT);
					static char was[160];
					if (first || strcmp(was, t)) {
						snprintf(was, sizeof was, "%s", t);
						rect(s, 20, 156, DW - 40, 22, GU_WHITE);
						mv_text(s, gu_r13, (DW - mv_text_width(gu_r13, t, -1)) / 2, 173, t, -1, (mv_color_t)GU_DIM);
					}
					bar_at(s, DW / 2 - 91, 188);
				}
				mv_win_update(d, first ? 0 : &(mv_rect_t){ 10, 10, DW - 20, 190 });
				first = 0;
			}
			struct mv_event e = { .size = sizeof e };
			struct mv_ui_act a = { .size = sizeof a };
			if (mv_event(&e, 20000) != 1 || e.win != d) continue;
			first |= relook(&e);
			if (e.type == MV_EV_CLOSE || (e.type == MV_EV_KEY_DOWN && e.key == 0x29)) gone = 1;
			else if (mv_ui_event(du, &e, &a) == 1 && a.what == MV_UI_PRESS && a.id == joinb) { gone = 1; act = 2; }
		}
		if (gone) { if (r == J_RUNS) job_drop(); break; }
		if (J.op == MN_DROP) { job(MN_LIST, 0, 0, 0, 0); again = 1; continue; }
		int ok = r == J_OK;
		loaded = 1;
		n = ok ? JR.r.nitems : 0;
		if (n > MN_ITEMS) n = MN_ITEMS;
		memcpy(items, JR.items, sizeof items);
		mv_ui_enable(du, refresh, 1);
		mv_ui_enable(du, drop, n > 0);
		mv_ui_enable(du, openb, n > 0);
		for (int i = 1; i < n; i++)         /* my move first, then the latest, then by the code */
			for (int j = i; j > 0; j--) {
				struct mg_item *p = &items[j - 1], *q = &items[j];
				int pm = p->state == MG_PLAY && p->mine, qm = q->state == MG_PLAY && q->mine;
				if (pm > qm || (pm == qm && (p->last > q->last || (p->last == q->last && strcmp(p->code, q->code) <= 0)))) break;
				struct mg_item t = *p; *p = *q; *q = t;
			}
		int mine = 0;
		for (int k = 0; k < n; k++) {
			struct mg_item *it = &items[k];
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
			if (!ok) snprintf(t, sizeof t, "%s", gu_why(JR.r.why));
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
			int look = got && relook(&e), what = mv_ui_event(du, got ? &e : 0, &a);
			if (look) { job(MN_LIST, 0, 0, 0, 0); again = 1; break; }    /* its texts with the list, as by «Обновить» */
			if (what != 1) continue;
			int sel = mv_ui_get(du, tab);
			if (a.what == MV_UI_PRESS && a.id == refresh) { job(MN_LIST, 0, 0, 0, 0); again = 1; break; }
			if (a.what == MV_UI_PRESS && a.id == joinb) { act = 2; break; }
			if (sel < 0 || sel >= n) continue;
			if ((a.what == MV_UI_PRESS && a.id == openb) || (a.what == MV_UI_ENTER && a.id == tab)) {
				snprintf(pick, sizeof pick, "%s", items[sel].code);
				snprintf(pick_game, sizeof pick_game, "%s", items[sel].game);
				act = strcmp(pick_game, gu_g->id) ? 3 : 1;  /* another game's: opened by its program */
				if (act == 3 && !game_prog(pick_game)) { act = 0; continue; }
				break;
			}
			struct mn_status NS;
			mn_status(&NS);
			if (a.what == MV_UI_PRESS && a.id == drop && strcmp(items[sel].code, NS.code)) {
				job(MN_DROP, items[sel].code, 0, 0, 0);      /* (this window's own game stays) */
				again = 1;
				break;
			}
		}
	}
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

