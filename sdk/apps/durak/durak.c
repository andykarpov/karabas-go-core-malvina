/* Malvina OS: /disk/Programs/Games/Durak.mvx, «Дурак» (О21.3, the approved sketch docs/sketches/o21-games.png
 * G, H, icon B). Подкидной or переводной, 36 or 52 cards, two players: against the computer (Лёгкий / Обычный /
 * Сильный) or over the net through karabas.uk (MG1: apps/games; the server shuffles and deals, each side sees only its
 * own cards until the end, then every move is checked: durcore.c du_check). No game at one computer: the cards would be
 * seen. A card to the table: a click (or dragged up); «Беру» / «Бито» / «Бери» — the button on the right; the cards
 * that may go now are lifted. The cards: the «Атласная» deck of Косынка (/disk/System/Games/cards.deck). Settings and
 * the score: games.cfg ("durak." lines; "net." the player's name and token, shared by the net games). The texts:
 * English, the catalog "durak" (ru: apps/durak/ru.cat); the net dialogs: apps/games/gameui.c.
 * The tests (tests/o21durak): DURAK_SEED the shuffles, DURAK_SERVER the game server, DURAK_DUMP a file of the state,
 * DURAK_FAST the computer without its pause, DURAK_NOW the time «Мои партии» show (s). "--open CODE": that net game. */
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
#include "durcore.h"
#include "durapics.h"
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
#define C_FELT 0xFF246850u
#define C_FELT_T 0xFFD6ECDEu
#define C_HINT 0xFFFAE6AAu
#define C_GOLD 0xFFFAD25Au
#define C_SHADOW 0x40000000u
#define C_SUIT_FELT 0xFFFF8C82u          /* ♥ ♦ on the felt */

#define CW 678                          /* the window's content */
#define CH 508
#define BAR 34
#define STATUS 24
#define KW 72                           /* a card */
#define KH 108
#define TABX 200                        /* the table */
#define TABY 180
#define HANDY 356                       /* my hand (the playable lifted 14) */
#define LIFT 14
#define DECKX 22
#define DECKY 200
#define DECK "/disk/System/Games/cards.deck"

enum { OPP_AI, OPP_INVITE, OPP_JOIN, OPP_RESUME };
enum { PH_NONE, PH_PLAY, PH_END };

static struct du_game G;
static struct du_deck K;                /* the local game's deck */
static int opp = OPP_AI, choice = OPP_AI, level = 1, rules = 0, sound = 1;   /* opp: this game's; choice: the dialog's */
static int phase = PH_NONE, me;         /* me: this side (0 here) */
static int game_rules;                  /* the current game's */
static char opp_name[MG_NICK + 1] = "";
static uint32_t rng;
static uint64_t ai_at;
static int fast, ai_ms;                 /* the computer's longest move (ms): the dump's cost */
static const char *dump_file;
static uint8_t addsel[DU_MAX];          /* «вдогонку»: the cards picked */
static int cur = -1;                    /* the keyboard's card in my hand */
static int drag = -1, drag_x, drag_y, drag_ox, drag_oy, press_x, press_y, dragged;
static mv_surface_t *back, *scratch;    /* the window as it is put together; a step of the carried card (0: no memory) */
static int was_x, was_y, draws, drag_ms;        /* where the carried card was; whole redraws; the longest step of it */
static int32_t mx = -1, my = -1;

/* the net game */
static uint64_t wrote_at;
static int net, inflight, dropped_seen, net_err, mismatch, checked;
static char err_why[16];
static int32_t applied;
static char code[8];
static struct mn_status NS;

/* the score: per opponent (its id), against the computer per level; games counted once (their codes) */
#define NSCORE 12                       /* (12 lines of up to 79 bytes: games.cfg is shared, GC_SIZE) */
struct vs { char id[9]; int w, l; char name[MG_NICK + 1]; };   /* name: the opponent's last */
static struct vs score[NSCORE];
static int nscore, ai_w[3], ai_l[3];
static char done_codes[12][8];
static int counted;

static mv_win_t *w;
static mv_ui_t *u;
static int32_t e_act, e_again, e_other;
static mv_font_t *r12, *r13, *b12, *b13, *b18, *b24;
static mv_surface_t *deck, *tsurf;      /* the deck's faces (video memory); the trump turned */
static uint32_t key = 0xF81F;
static int tsurf_of = -1;

static const char *rules_text(int r)
{
	static const char *t[4] = { "podkidnoy,36", "perevodnoy,36", "podkidnoy,52", "perevodnoy,52" };
	return t[r & 3];
}
static int rules_of(const char *s)      /* -1: not a rules text of this game */
{
	for (int r = 0; r < 4; r++) if (!strcmp(s, rules_text(r))) return r;
	return -1;
}
static int deck_of(int r) { return r & DU_52 ? 52 : 36; }
static uint64_t now_us(void) { return mv_time_us(); }

/* ---------------------------------------------------------------- the settings, the score */
static void cfg_read(void)
{
	static char buf[GC_SIZE];
	char *p = buf, *ln;
	gc_load(buf, sizeof buf);
	while ((ln = gc_line(&p))) {
		int a, b, c, d, e, f;
		char id[16];
		if (sscanf(ln, "durak.level = %d", &a) == 1 && a >= 0 && a <= 2) level = a;
		else if (sscanf(ln, "durak.rules = %d", &a) == 1 && a >= 0 && a <= 3) rules = a;
		else if (sscanf(ln, "durak.opp = %d", &a) == 1 && a >= 0 && a <= 2) choice = a;
		else if (sscanf(ln, "durak.sound = %d", &a) == 1) sound = a != 0;
		else if (sscanf(ln, "durak.ai = %d %d %d %d %d %d", &a, &b, &c, &d, &e, &f) == 6) {
			ai_w[0] = a; ai_l[0] = b; ai_w[1] = c; ai_l[1] = d; ai_w[2] = e; ai_l[2] = f;
		} else if (sscanf(ln, "durak.vs.%8s = %d %d%n", id, &a, &b, &c) == 3 && nscore < NSCORE) {
			snprintf(score[nscore].id, sizeof score[nscore].id, "%s", id);
			score[nscore].w = a; score[nscore].l = b;
			const char *nm = ln + c;
			while (*nm == ' ') nm++;
			snprintf(score[nscore].name, sizeof score[nscore].name, "%s", nm);
			nscore++;
		} else if (!strncmp(ln, "durak.done =", 12)) {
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
	static char out[1600];
	int p = snprintf(out, sizeof out, "durak.level = %d\ndurak.rules = %d\ndurak.opp = %d\ndurak.sound = %d\ndurak.ai = %d %d %d %d %d %d\n",
	                 level, rules, choice, sound, ai_w[0], ai_l[0], ai_w[1], ai_l[1], ai_w[2], ai_l[2]);
	for (int k = 0; k < nscore && p < (int)sizeof out - 64; k++)
		p += snprintf(out + p, sizeof out - (size_t)p, "durak.vs.%s = %d %d %s\n", score[k].id, score[k].w, score[k].l, score[k].name);
	p += snprintf(out + p, sizeof out - (size_t)p, "durak.done =");
	for (int k = 0; k < 12 && done_codes[k][0] && p < (int)sizeof out - 16; k++) p += snprintf(out + p, sizeof out - (size_t)p, " %s", done_codes[k]);
	snprintf(out + p, sizeof out - (size_t)p, "\n");
	gc_save("durak.", out);
	gu_cfg_save();
}
static int *score_of(const char *id, int make)  /* {w, l} against that opponent; make: moved last (the latest) */
{
	for (int k = 0; k < nscore; k++)
		if (!strcmp(score[k].id, id)) {
			if (!make) return &score[k].w;
			struct vs t = score[k];
			memmove(score + k, score + k + 1, sizeof score[0] * (size_t)(nscore - 1 - k));
			score[nscore - 1] = t;
			return &score[nscore - 1].w;
		}
	if (!make) return 0;
	if (nscore == NSCORE) { memmove(score, score + 1, sizeof score[0] * (NSCORE - 1)); nscore--; }
	snprintf(score[nscore].id, sizeof score[nscore].id, "%s", id);
	score[nscore].w = score[nscore].l = 0;
	score[nscore].name[0] = 0;
	return &score[nscore++].w;
}
static void count_end(void)             /* the end into the score, once a game (a net game: once its code) */
{
	if (counted || G.state != DU_END) return;
	counted = 1;
	if (G.winner < 0 && G.how == 0) return;                      /* a draw: not counted */
	int won = G.winner == me;
	if (!net) { if (won) ai_w[level]++; else ai_l[level]++; cfg_write(); return; }
	if (G.check[1 - me] == DU_V_LIE) return;                      /* not an honest game: not counted */
	for (int k = 0; k < 12; k++) if (!strcmp(done_codes[k], code)) return;
	memmove(done_codes[1], done_codes[0], sizeof done_codes[0] * 11);
	snprintf(done_codes[0], sizeof done_codes[0], "%s", code);
	if (NS.opp_id[0]) {
		int *s = score_of(NS.opp_id, 1);
		s[won ? 0 : 1]++;
		if (opp_name[0]) snprintf(score[nscore - 1].name, sizeof score[0].name, "%s", opp_name);   /* (score_of: the last) */
	}
	cfg_write();
}

/* ---------------------------------------------------------------- the test's dump */
static int playable(int c);
static int my_turn(void);
static int transfer_card(void);
static int transfer_place(void);
static int cover_transfer(void);
static int dump_owed;
static void dump(void)
{
	if (!dump_file) return;
	static char b[1400];
	int n = snprintf(b, sizeof b, "phase=%d opp=%d state=%d turn=%d phase2=%d att=%d nt=%d n=%d,%d stock=%d trump=%d taken=%d winner=%d how=%d check=%d,%d bad=%d code=%s applied=%ld inflight=%d level=%d rules=%d err=%d mismatch=%d me=%d ai_ms=%d counted=%d draws=%d drag_ms=%d\nhand=",
	                 phase, opp, G.state, du_turn(&G), G.phase, G.att, G.nt, G.n[0], G.n[1], G.stock, G.trump, G.trump_taken,
	                 G.winner, G.how, G.check[0], G.check[1], G.bad, code, (long)applied, inflight, level, game_rules,
	                 net_err, mismatch, me, ai_ms, counted, draws, drag_ms);
	uint8_t h[DU_MAX];
	int k = du_cards(&G, me, h);
	for (int i = 0; i < k && n < (int)sizeof b - 8; i++) n += snprintf(b + n, sizeof b - (size_t)n, i ? ".%d" : "%d", h[i]);
	n += snprintf(b + n, sizeof b - (size_t)n, "\ntable=");
	for (int i = 0; i < G.nt && n < (int)sizeof b - 12; i++) n += snprintf(b + n, sizeof b - (size_t)n, "%s%d/%d", i ? " " : "", G.ta[i], G.tb[i]);
	n += snprintf(b + n, sizeof b - (size_t)n, "\ncan=");
	for (int i = 0, f = 0; i < k && n < (int)sizeof b - 8; i++) if (playable(h[i])) n += snprintf(b + n, sizeof b - (size_t)n, f++ ? ".%d" : "%d", h[i]);
	n += snprintf(b + n, sizeof b - (size_t)n, " btn=%d net=%d moves=%ld,%ld writing=%d dropped=%d,%d st=%d", my_turn() ? du_owes(&G, me) : -1,
	              net, (long)NS.moves, (long)mn_moves(), NS.writing, NS.dropped, dropped_seen, NS.state);
	int *vs = net && NS.opp_id[0] ? score_of(NS.opp_id, 0) : 0;
	n += snprintf(b + n, sizeof b - (size_t)n, "\nnext=%d tr=%d tc=%d vs=%d,%d\nscore=%d,%d,%d,%d,%d,%d\n", net && NS.next[0], transfer_card(), cover_transfer(),
	              vs ? vs[0] : 0, vs ? vs[1] : 0, ai_w[0], ai_l[0], ai_w[1], ai_l[1], ai_w[2], ai_l[2]);
	int32_t fd = mv_open(dump_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	dump_owed = fd < 0;                 /* the test reading it just now: written again on the next turn of the loop */
	if (fd >= 0) { dump_owed = mv_write(fd, b, (uint32_t)n) != n; mv_close(fd); }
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
static int face(int c)                  /* a card's place in cards.deck: ace-first, ♠ ♥ ♦ ♣ (durcore's suits in that order) */
{
	int v = du_rank(&G, c) + (G.d == 36 ? 6 : 2);           /* 2..14 */
	return du_suit(&G, c) * 13 + (v == 14 ? 0 : v - 1);
}
/* the suits: the system font has no ♠ ♥ ♦ ♣, so they are 9 x 9 pictures; in a text the bytes 1..4 (stext draws them) */
static const char *suit_sym(int s) { static const char *t[4] = { "\x01", "\x02", "\x03", "\x04" }; return t[s & 3]; }
static const uint16_t suit_bits[4][9] = {
	{ 0x010, 0x038, 0x07C, 0x0FE, 0x1FF, 0x1FF, 0x0D6, 0x010, 0x038 },     /* ♠ */
	{ 0x0C6, 0x1EF, 0x1FF, 0x1FF, 0x0FE, 0x07C, 0x038, 0x010, 0x000 },     /* ♥ */
	{ 0x010, 0x038, 0x07C, 0x0FE, 0x1FF, 0x0FE, 0x07C, 0x038, 0x010 },     /* ♦ */
	{ 0x038, 0x038, 0x0BA, 0x1FF, 0x1FF, 0x0AA, 0x010, 0x038, 0x000 } };   /* ♣ */
static void suit_at(mv_surface_t *s, int x, int y, int st, uint32_t c)   /* y: the text's baseline */
{
	for (int r = 0; r < 9; r++)
		for (int b = 0, run = -1; b <= 9; b++) {
			int on = b < 9 && (suit_bits[st][r] >> (8 - b) & 1);
			if (on && run < 0) run = b;
			if (!on && run >= 0) { mv_fill(s, &(mv_rect_t){ (int16_t)(x + run), (int16_t)(y - 9 + r), (int16_t)(b - run), 1 }, (mv_color_t)c); run = -1; }
		}
}
static int stext(mv_surface_t *s, mv_font_t *f, int x, int y, const char *t, uint32_t c, uint32_t red, int maxw)
{                                       /* a text with suits; its width (cut at maxw, 0: no limit) */
	int x0 = x;
	while (*t) {
		const char *e = t;
		while (*e && (unsigned char)*e > 4) e++;
		if (e > t) {
			int n = (int)(e - t);
			if (maxw) { int k = mv_text_fit(f, t, n, x0 + maxw - x); if (k < n) { n = k; e = t + n; if (!n) break; } }
			x += mv_text(s, f, x, y, t, n, (mv_color_t)c);
			if (!*e || (maxw && x - x0 >= maxw)) break;
		}
		if (*e) {
			int st = *e - 1;
			if (maxw && x + 10 - x0 > maxw) break;
			suit_at(s, x + 1, y, st, st == 1 || st == 2 ? red : c);
			x += 11;
			e++;
		}
		t = e;
	}
	return x - x0;
}
static int deck_load(void)              /* the faces into video memory, 16 rows at a time (as Косынка) */
{
	int32_t fd = mv_open(DECK, MV_O_RDONLY, 0);
	if (fd < 0) return 0;
	uint8_t h[20];
	int ok = 0;
	if (mv_read(fd, h, 20) == 20 && !memcmp(h, "MVDECK1", 8)) {
		uint32_t cw = (uint32_t)(h[8] << 8 | h[9]), chh = (uint32_t)(h[10] << 8 | h[11]);
		uint32_t cols = (uint32_t)(h[12] << 8 | h[13]), rows = (uint32_t)(h[14] << 8 | h[15]);
		key = (uint32_t)(h[16] << 8 | h[17]);
		uint32_t ww = cw * cols, hh = chh * rows;
		if (cw == KW && chh == KH && cols == 13 && rows == 5 && (deck = mv_surface_new(ww, hh, MV_FMT_RGB565, 0))) {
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
	return ok;
}
static void trump_load(int c)           /* the trump's face read from the file again and turned a quarter left */
{
	if (tsurf_of == c) return;
	tsurf_of = c;
	if (!tsurf) tsurf = mv_surface_new(KH, KW, MV_FMT_RGB565, 0);
	int32_t fd = mv_open(DECK, MV_O_RDONLY, 0);
	if (!tsurf || fd < 0) { if (fd >= 0) mv_close(fd); return; }
	static uint16_t row[KW], out[KW * KH];
	int f = face(c), col = f % 13, rw = f / 13;
	for (int y = 0; y < KH; y++) {
		mv_seek(fd, 20 + ((int64_t)(rw * KH + y) * 936 + col * KW) * 2, MV_SEEK_SET, 0);
		if (mv_read(fd, row, sizeof row) != (int32_t)sizeof row) break;
		for (int x = 0; x < KW; x++) out[(KW - 1 - x) * KH + y] = row[x];   /* (x, y) -> (y, KW - 1 - x) */
	}
	mv_close(fd);
	mv_put(tsurf, 0, 0, out, KH, KW, KH * 2, MV_FMT_RGB565);
}
static void card_at(mv_surface_t *s, int x, int y, int c, int up)   /* c: a card, up 0: its back */
{
	if (deck) {
		int f = up ? face(c) : 52;
		mv_copy_key(s, x, y, deck, &(mv_rect_t){ (int16_t)(f % 13 * KW), (int16_t)(f / 13 * KH), KW, KH }, key);
		return;
	}
	rect(s, x, y, KW, KH, up ? 0xFFFFFFFFu : 0xFF36548Cu);
	frame(s, x, y, KW, KH, 0xFF181C24u);
	if (up) {                           /* no deck: the rank and the suit as text */
		static const char *rk[13] = { "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K", "A" };
		char t[12];
		snprintf(t, sizeof t, "%s%s", rk[du_rank(&G, c) + (G.d == 36 ? 4 : 0)], suit_sym(du_suit(&G, c)));
		mv_text(s, b13, x + 6, y + 18, t, -1, (mv_color_t)(du_suit(&G, c) == 1 || du_suit(&G, c) == 2 ? 0xFFC42428u : 0xFF1E2228u));
	}
}

static const char *rank_name(int c)
{
	static const struct mv_tstr t[13] = { TS(60, "two"), TS(61, "three"), TS(62, "four"), TS(63, "five"), TS(64, "six"),
		TS(65, "seven"), TS(66, "eight"), TS(67, "nine"), TS(68, "ten"), TS(69, "jack"), TS(70, "queen"), TS(71, "king"), TS(72, "ace") };
	return TT(t[du_rank(&G, c) + (G.d == 36 ? 4 : 0)]);
}
static const char *higher(int s)
{
	static const struct mv_tstr t[4] = { TS(73, "a higher spade"), TS(74, "a higher heart"), TS(75, "a higher diamond"), TS(76, "a higher club") };
	return TT(t[s & 3]);
}
static const char *name_me(void) { return gu_nick[0] ? gu_nick : T(80, "You"); }
static const char *name_opp(void) { return net ? (opp_name[0] ? opp_name : T(81, "The opponent")) : T(82, "Computer"); }

/* the hand's places: x of card i of n, the step */
#define HANDW (CW - 2 * 130)            /* centred while it fits between the name and the button, */
#define HANDW2 (CW - 14 - 130)          /* else from the left edge to the button */
static int hand_step(int n) { int st = 44; if (n > 1 && (n - 1) * st > HANDW2 - KW) st = (HANDW2 - KW) / (n - 1); return st; }
static int hand_x(int i, int n)
{
	int st = hand_step(n), wd = (n - 1) * st + KW;
	return (wd <= HANDW ? CW / 2 - wd / 2 : 14) + i * st;
}
static int table_step(void) { int n = G.nt; return n > 1 && (n - 1) * 120 > CW - 20 - TABX - 90 ? (CW - 20 - TABX - 90) / (n - 1) : 120; }
static int opp_y(void) { return net ? BAR + 6 : 12; }

static int transfer_ok(int c)          /* переводной: c passes the attack on (du_can's other half: not a cover) */
{
	return (G.rules & DU_TRANSFER) && !G.beaten && G.nt && du_rank(&G, c) == du_rank(&G, G.ta[0]) &&
	       G.nt + 1 <= DU_TABLE && G.nt + 1 <= G.n[G.att];
}
static int my_turn(void) { return phase == PH_PLAY && G.state == DU_PLAY && du_turn(&G) == me && !inflight && !net_err && !mismatch && !G.bad; }
static int transfer_card(void)           /* my defence: the first card of mine that passes it on, -1 */
{
	if (!my_turn() || G.phase != DU_P_DEFEND) return -1;
	uint8_t h[DU_MAX];
	int k = du_cards(&G, me, h);
	for (int i = 0; i < k; i++) if (transfer_ok(h[i])) return h[i];
	return -1;
}
static int transfer_place(void) { return transfer_card() >= 0; }   /* «перевести» shown */
static int cover_transfer(void)          /* the test's: a card of mine that both covers and passes on (the drop decides), -1 */
{
	if (!transfer_place()) return -1;
	uint8_t h[DU_MAX];
	int k = du_cards(&G, me, h);
	for (int i = 0; i < k; i++) if (transfer_ok(h[i]) && du_cover_of(&G, h[i]) >= 0) return h[i];
	return -1;
}
static int playable(int c) { return my_turn() && (du_can(&G, me, c) || (G.phase == DU_P_ADD && addsel[c])); }

static void who_bar(mv_surface_t *s)
{
	mv_gradient(s, &(mv_rect_t){ 0, 0, CW, BAR }, TH(0xFFF8F9FBu, 0xFF2A3346u), TH(0xFFE8ECF2u, 0xFF222B3Du));
	rect(s, 0, BAR - 1, CW, 1, C_LINE);
	int tm = phase == PH_PLAY && du_turn(&G) == me && !net_err, lit_a = phase == PH_PLAY && tm, lit_b = phase == PH_PLAY && !tm && !net_err && NS.state == MG_PLAY;
	int x = 12;
	x += mv_text(s, lit_a ? b13 : r13, x, 22, name_me(), -1, (mv_color_t)(lit_a ? C_ACC : C_TXT)) + 10;
	x += mv_text(s, r13, x, 22, T(84, "against"), -1, (mv_color_t)C_DIM) + 10;
	mv_text(s, lit_b ? b13 : r13, x, 22, name_opp(), -1, (mv_color_t)(lit_b ? C_ACC : C_TXT));
	int rx = CW - 12;
	const char *t = NS.net ? T(85, "no connection") : "karabas.uk";
	int tw = mv_text_width(r12, t, -1);
	mv_text(s, r12, rx - tw, 22, t, -1, (mv_color_t)C_DIM);
	rect(s, rx - tw - 14, 13, 8, 8, NS.net ? 0xFFDC961Eu : C_GREEN);
	rx -= tw + 24;
	const char *st;
	if (phase == PH_END) st = T(87, "Game over");
	else if (G.bad) st = T(93, "Game broken");
	else if (net_err) st = T(94, "Game stopped");
	else if (NS.state == MG_WAIT) st = T(88, "Waiting");
	else if (G.state == DU_DEAL || G.state == DU_LOW) st = T(89, "Dealing");
	else st = tm ? T(91, "Your turn") : T(92, "Their turn");
	tw = mv_text_width(b13, st, -1);
	rect(s, rx - tw - 16, 6, tw + 16, 22, lit_a ? C_BADGE : C_BADGE2);
	frame(s, rx - tw - 16, 6, tw + 16, 22, lit_a ? C_ACC_L : C_LINE);
	mv_text(s, b13, rx - tw - 8, 22, st, -1, (mv_color_t)(lit_a ? C_ACC : C_TXT));
}

static void hint_text(char *t, int size)  /* the line over my hand: what I may do */
{
	t[0] = 0;
	if (phase != PH_PLAY || G.state != DU_PLAY) return;
	int tn = du_turn(&G);
	if (tn != me) {
		if (G.phase == DU_P_ADD) snprintf(t, (size_t)size, T(100, "You take; %s may add more"), name_opp());
		return;
	}
	if (G.bad || net_err || mismatch) return;                   /* (the banner, the status line) */
	if (inflight) { snprintf(t, (size_t)size, "%s", T(101, "The move is on its way…")); return; }
	switch (G.phase) {
	case DU_P_ATTACK: snprintf(t, (size_t)size, "%s", T(102, "Your move: any card")); break;
	case DU_P_THROW: snprintf(t, (size_t)size, "%s", T(103, "Add a card of a rank on the table — or «Done»")); break;
	case DU_P_ADD: snprintf(t, (size_t)size, T(104, "%s takes: pick cards to add — then «Take them»"), name_opp()); break;
	case DU_P_DEFEND: {
		int a = -1;
		for (int i = 0; i < G.nt; i++) if (G.tb[i] < 0) { a = G.ta[i]; break; }
		if (a < 0) break;
		char cn[40];
		snprintf(cn, sizeof cn, "%s %s", rank_name(a), suit_sym(du_suit(&G, a)));
		if (transfer_place()) snprintf(t, (size_t)size, T(107, "Defending: %s — beat it or transfer it (the card onto «transfer»)"), cn);
		else if (du_suit(&G, a) == G.tsuit) snprintf(t, (size_t)size, T(105, "Defending: %s — beat it with a higher trump"), cn);
		else snprintf(t, (size_t)size, T(106, "Defending: %s — beat it with %s or a trump %s"), cn, higher(du_suit(&G, a)), suit_sym(G.tsuit));
		break;
	}
	}
}
static void status_text(char *t, int size)
{
	char a[160];
	snprintf(a, sizeof a, "%s, %s", game_rules & DU_TRANSFER ? T(110, "Perevodnoy") : T(111, "Podkidnoy"),
	         game_rules & DU_52 ? T(112, "52 cards") : T(113, "36 cards"));
	if (net_err) { snprintf(t, (size_t)size, T(114, "The server refused the move (%s): the game cannot go on (Game: Give up)"), err_why); return; }
	if (mismatch) { snprintf(t, (size_t)size, "%s", T(115, "The server's end of the game does not follow from the moves")); return; }
	if (G.bad && G.state != DU_END) { snprintf(t, (size_t)size, "%s", T(126, "The opponent sent a wrong move: the game cannot go on (Game: Give up)")); return; }
	if (!net) {
		static const struct mv_tstr lv[3] = { TS(116, "easy"), TS(117, "normal"), TS(118, "strong") };
		int p = snprintf(t, (size_t)size, T(119, "%s · against: computer (%s)"), a, TT(lv[level]));
		if (phase == PH_PLAY && G.tsuit >= 0 && p < size)
			snprintf(t + p, (size_t)(size - p), T(120, " · Trump %s · %d in the deck"), suit_sym(G.tsuit), G.stock + !G.trump_taken);
		return;
	}
	int p = snprintf(t, (size_t)size, T(121, "%s · game %s · %s"), a, code, name_opp());
	if (p >= size) return;
	if (NS.state == MG_WAIT) snprintf(t + p, (size_t)(size - p), "%s", T(122, " · waiting for the opponent"));
	else if (phase == PH_PLAY && G.tsuit >= 0) snprintf(t + p, (size_t)(size - p), T(120, " · Trump %s · %d in the deck"), suit_sym(G.tsuit), G.stock + !G.trump_taken);
	else if (phase == PH_END && (G.how == 0 || G.check[1 - me] != DU_V_NONE))   /* (a given up game: once checked) */
		snprintf(t + p, (size_t)(size - p), "%s", G.check[1 - me] == DU_V_OK ? T(123, " · the opponent's cards checked: honest") :
		         G.check[1 - me] == DU_V_LIE ? T(124, " · the opponent's cards checked: NOT honest") : T(125, " · the opponent's cards: checking…"));
}

static void end_panel(mv_surface_t *s, int *bx, int *by)
{
	int x = CW / 2 - 160, y = TABY + 40;           /* its buttons: ui_place */
	*bx = x; *by = y;
	rect(s, x + 4, y + 4, 320, 130, C_SHADOW);
	rect(s, x, y, 320, 130, C_WHITE);
	frame(s, x, y, 320, 130, C_LINE);
	int lie = net && G.check[1 - me] == DU_V_LIE;
	const char *hd = lie ? T(137, "Not an honest game") : G.winner < 0 ? T(130, "A draw") : G.winner == me ? T(131, "You won!") : T(132, "You are the durak!");
	ctext(s, b18, x + 160, y + 36, hd, lie ? C_HIT : C_TXT);
	char t[160], mv[40];
	snprintf(mv, sizeof mv, P(200, G.bouts, "%d move", "%d moves"), G.bouts);
	if (lie) {
		ctext(s, r13, x + 160, y + 60, T(138, "The opponent's cards do not follow from its moves"), C_DIM);
		ctext(s, b12, x + 160, y + 78, T(139, "The game is not counted"), C_HIT);
		return;
	}
	if (net) {
		int *sc = NS.opp_id[0] ? score_of(NS.opp_id, 0) : 0;
		snprintf(t, sizeof t, T(136, "Score with this opponent: %d : %d · %s"), sc ? sc[0] : 0, sc ? sc[1] : 0, mv);
	} else snprintf(t, sizeof t, T(134, "Score with the computer: %d : %d · %s"), ai_w[level], ai_l[level], mv);
	ctext(s, r13, x + 160, y + 60, t, C_DIM);
	if (net && NS.next[0]) { snprintf(t, sizeof t, T(135, "%s offers a rematch"), name_opp()); ctext(s, b12, x + 160, y + 78, t, C_GREEN); }
}
static void end_line(char *t, int size)   /* over the felt at the end: how it ended */
{
	int o = 1 - me;
	if (G.how == 1) snprintf(t, (size_t)size, T(141, "%s gave up."), G.winner == me ? name_opp() : name_me());
	else if (G.how == 2) snprintf(t, (size_t)size, T(142, "%s did not move for 7 days."), G.winner == me ? name_opp() : name_me());
	else if (G.winner < 0) snprintf(t, (size_t)size, "%s", T(143, "Both are out of cards: a draw."));
	else if (G.winner == o) snprintf(t, (size_t)size, T(144, "%s is out: no cards left, the deck is empty."), name_opp());
	else snprintf(t, (size_t)size, "%s", T(145, "You are out: no cards left, the deck is empty."));
}

/* The window is put together in back and copied at once. A card carried: back keeps the window without it, a step of the
 * pointer copies the part under the card only, through scratch: nothing is seen half drawn */
static void paint(mv_surface_t *s)
{
	int o = 1 - me;
	rect(s, 0, 0, CW, CH - STATUS, C_FELT);
	if (net) who_bar(s);
	char t[240];
	if (phase != PH_NONE && G.state != DU_DEAL) {
		/* the opponent's hand: backs (at the end of a checked game its cards are known: faces) */
		int n = G.n[o], oy = opp_y(), st = n > 1 && (n - 1) * 30 > 420 - KW ? (420 - KW) / (n - 1) : 30;
		int show = phase == PH_END && (!net || NS.opened);
		uint8_t oc[DU_MAX];
		int kn = show ? du_cards(&G, o, oc) : 0;
		for (int i = 0; i < n; i++) card_at(s, 230 + i * st, oy, i < kn ? oc[i] : 0, i < kn);
		const char *act = phase != PH_PLAY || G.state != DU_PLAY || G.bad ? "" : du_turn(&G) != o ? "" :
		                  G.phase == DU_P_DEFEND ? T(150, " · defends") : T(151, " · moves");
		if (G.state == DU_PLAY && G.phase == DU_P_ADD && G.def == o && !G.bad) act = T(152, " · takes");
		char cn[40];
		snprintf(cn, sizeof cn, P(203, n, "%d card", "%d cards"), n);
		snprintf(t, sizeof t, "%s · %s%s", name_opp(), cn, act);
		mv_text(s, r13, 230, oy + KH + 20, t, -1, (mv_color_t)C_FELT_T);
		/* the deck: the trump across, under the back */
		if (G.tsuit >= 0 && !G.trump_taken) {
			trump_load(G.trump);
			if (tsurf && deck) mv_copy_key(s, DECKX, DECKY + 20, tsurf, &(mv_rect_t){ 0, 0, KH, KW }, key);
			else card_at(s, DECKX, DECKY + 20, G.trump, 1);
			if (G.stock) card_at(s, DECKX + 30, DECKY, 0, 0);
			snprintf(t, sizeof t, T(154, "%d in the deck"), G.stock + 1);
			mv_text(s, r13, DECKX, DECKY + 130, t, -1, (mv_color_t)C_FELT_T);
		} else if (G.tsuit >= 0) {
			snprintf(t, sizeof t, T(155, "The deck is empty · trump %s"), suit_sym(G.tsuit));
			stext(s, r13, DECKX, DECKY + 130, t, C_FELT_T, C_SUIT_FELT, 0);
		}
		/* the table */
		int ts = table_step(), first = -1;
		for (int i = 0; i < G.nt; i++) {
			int px = TABX + i * ts;
			card_at(s, px, TABY, G.ta[i], 1);
			if (G.tb[i] >= 0) card_at(s, px + 18, TABY + 20, G.tb[i], 1);
			else if (first < 0) first = i;
		}
		if (first >= 0 && my_turn() && G.phase == DU_P_DEFEND) {     /* the place of the cover asked for */
			int px = TABX + first * ts + 18;
			frame(s, px - 3, TABY + 17, KW + 6, KH + 6, C_GOLD);
			frame(s, px - 2, TABY + 18, KW + 4, KH + 4, C_GOLD);
		}
		if (transfer_place()) {                 /* «перевести»: a dashed card's place beside the pairs */
			int px = TABX + G.nt * ts + 18;
			for (int i = 0; i < KW; i += 8) { rect(s, px + i, TABY, 4, 1, C_FELT_T); rect(s, px + i, TABY + KH - 1, 4, 1, C_FELT_T); }
			for (int j = 0; j < KH; j += 8) { rect(s, px, TABY + j, 1, 4, C_FELT_T); rect(s, px + KW - 1, TABY + j, 1, 4, C_FELT_T); }
			ctext(s, r12, px + KW / 2, TABY + KH / 2 + 4, T(108, "transfer"), C_FELT_T);
		}
		if ((G.bad || net_err) && G.state != DU_END) {     /* the opponent's wrong move, or mine refused: only «Сдаться» */
			int bx2 = CW / 2 - 180, by2 = TABY + 120;
			rect(s, bx2, by2, 360, 28, TH(0xFFFCECE8u, 0xFF402428u));
			frame(s, bx2, by2, 360, 28, C_HIT);
			ctext(s, b13, bx2 + 180, by2 + 19, G.bad ? T(109, "The opponent sent a wrong move") : T(99, "The server refused the move"), C_HIT);
		}
		hint_text(t, sizeof t);
		if (t[0]) stext(s, b13, TABX, TABY + 155, t, C_HINT, C_SUIT_FELT, CW - TABX - 10);
		/* my hand */
		uint8_t h[DU_MAX];
		int k = du_cards(&G, me, h);
		for (int i = 0; i < k; i++) {
			if (h[i] == drag && dragged) continue;
			int x = hand_x(i, k), y = HANDY - (playable(h[i]) ? LIFT : 0) - (addsel[h[i]] ? LIFT : 0);
			card_at(s, x, y, h[i], 1);
			if (i == cur || addsel[h[i]]) { frame(s, x, y, KW, KH, C_ACC); frame(s, x + 1, y + 1, KW - 2, KH - 2, C_ACC); }
		}
		if (drag >= 0 && dragged && !scratch) card_at(s, drag_x - drag_ox, drag_y - drag_oy, drag, 1);
		char cn2[40];
		snprintf(cn2, sizeof cn2, P(203, k, "%d card", "%d cards"), k);
		snprintf(t, sizeof t, "%s · %s", name_me(), cn2);
		mv_text(s, r13, 14, CH - STATUS - 6, t, -1, (mv_color_t)C_FELT_T);
	} else if (phase != PH_NONE) {
		mv_text(s, b13, TABX, TABY + 60, net && NS.state == MG_WAIT ? T(156, "Waiting for the opponent…") : T(157, "Dealing…"), -1, (mv_color_t)C_HINT);
	}
	int bx = 0, by = 0;
	if (phase == PH_END) {
		end_line(t, sizeof t);
		mv_text(s, r13, 14, (net ? BAR : 0) + 26, t, -1, (mv_color_t)C_FELT_T);
		end_panel(s, &bx, &by);
	}
	status_text(t, sizeof t);
	rect(s, 0, CH - STATUS, CW, STATUS, C_PAGE);
	rect(s, 0, CH - STATUS, CW, 1, C_SEP);
	stext(s, r12, 8, CH - STATUS + 16, t, C_STAT, TH(0xFFC42428u, 0xFFF08078u), CW - 16);
}
static void drag_draw(void)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s || !scratch) return;
	uint64_t t0 = mv_time_us();
	int x = drag_x - drag_ox, y = drag_y - drag_oy;
	int ax = x < was_x ? x : was_x, ay = y < was_y ? y : was_y;
	int bx = (x > was_x ? x : was_x) + KW, by = (y > was_y ? y : was_y) + KH;
	was_x = x; was_y = y;
	if (ax < 0) ax = 0;
	if (ay < 0) ay = 0;
	if (bx > CW) bx = CW;
	if (by > CH) by = CH;
	if (ax >= bx || ay >= by) return;
	mv_rect_t r = { (int16_t)ax, (int16_t)ay, (int16_t)(bx - ax), (int16_t)(by - ay) };
	mv_copy(scratch, ax, ay, back, &r);
	mv_clip(scratch, &r);
	card_at(scratch, x, y, drag, 1);
	mv_clip(scratch, 0);
	mv_copy(s, ax, ay, scratch, &r);
	mv_win_update(w, &r);
	int ms = (int)((mv_time_us() - t0) / 1000);
	if (ms > drag_ms) drag_ms = ms;
}
static void redraw(void)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	draws++;
	int o2 = my_turn() ? du_owes(&G, me) : DU_O_NONE;
	const char *lb = o2 == DU_O_DEFEND ? T(160, "Take") : o2 == DU_O_THROW ? T(161, "Done") : o2 == DU_O_ADD ? T(162, "Take them") : 0;
	/* before anything is painted: hiding one draws the others, those still to be hidden too */
	if (u) {
		mv_ui_show(u, e_act, lb != 0 && phase == PH_PLAY);
		mv_ui_show(u, e_again, phase == PH_END);
		mv_ui_show(u, e_other, phase == PH_END);
	}
	paint(back ? back : s);
	if (back) mv_copy(s, 0, 0, back, &(mv_rect_t){ 0, 0, CW, CH });
	if (u) {
		if (lb) mv_ui_text(u, e_act, lb);
		if (phase == PH_END) {
			mv_ui_text(u, e_again, net && NS.next[0] ? T(167, "Accept the rematch") : net ? T(163, "Rematch") : T(164, "Again"));
			mv_ui_text(u, e_other, net ? T(165, "My games") : T(166, "New…"));
		}
		mv_ui_draw(u);
	}
	mv_win_update(w, 0);
	if (drag >= 0 && dragged && scratch) {  /* the buttons are in the window only: back takes them too */
		mv_copy(back, 0, 0, s, &(mv_rect_t){ 0, 0, CW, CH });
		was_x = drag_x - drag_ox; was_y = drag_y - drag_oy;
		drag_draw();
	}
}

/* ---------------------------------------------------------------- the game */
static void sfx(int what)               /* 0 won, 1 lost, 2 a take */
{
	static const uint8_t b[3] = { MV_BEEP_INFO, MV_BEEP_ERROR, MV_BEEP_WARNING };
	if (sound && !fast) mv_beep(b[what]);
}
static void ended(void)
{
	if (G.state != DU_END || phase == PH_END) return;
	phase = PH_END;
	cur = -1;
	memset(addsel, 0, sizeof addsel);
	sfx(G.winner == me ? 0 : 1);
	if (!net) count_end();
}
static void local_auto(void)            /* here: the draws, the claims, the trump taken at once */
{
	for (int k = 0; k < 64 && G.state != DU_END; k++) {
		int s = du_turn(&G), o = du_owes(&G, s), pub;
		char t[200];
		if (o == DU_O_DRAW) { if (!du_deck_draw(&K, du_draw_need(&G, &pub), t, sizeof t)) break; }
		else if (o == DU_O_LOW || o == DU_O_TRUMP) { if (!du_reply(&G, s, t, sizeof t)) break; }
		else break;
		if (du_move(&G, s, t) != DU_OK) break;
	}
	ended();
}
static void new_local(void)
{
	if (opp > OPP_AI) opp = OPP_AI;     /* a net choice that failed: the computer */
	net = inflight = net_err = mismatch = checked = 0;   /* (a net game stopped by an error: not this one's) */
	code[0] = 0;
	opp_name[0] = 0;
	game_rules = rules;
	me = 0;
	counted = 0;
	du_new(&G, game_rules, -1);
	tsurf_of = -1;
	du_deck_new(&K, G.d, &rng);
	memset(addsel, 0, sizeof addsel);
	cur = -1;
	phase = PH_PLAY;
	local_auto();
	ai_at = now_us() + (fast ? 0 : 600000);
}

/* the net game: the log is the game; this side's owed draws, claims and the trump written by itself */
static void net_apply(void)
{
	int32_t n = mn_moves();
	while (applied < n) {
		int side;
		const char *m = mn_move(applied, &side);
		if (!m) break;
		int was = G.state, take = !strcmp(m, "take");
		du_move(&G, side, m);
		applied++;
		if (side == me) inflight = 0;    /* my write came back (one at a time: this one) */
		if (take && side == me) sfx(2);
		if (G.state == DU_END && was != DU_END) ended();      /* counted once checked (net_tick), a resign too */
	}
}
static void net_write(const char *t)    /* a move of mine: the server's w / e from the core */
{
	char ww[2], ee[2];
	if (!du_wire(&G, me, t, ww, ee)) return;
	int ok = 0;
	if (!strncmp(t, "draw ", 5)) { int pub = 0, k = du_draw_need(&G, &pub); ok = mn_draw(k, pub, ww, ee); }   /* (pub set first) */
	else ok = mn_write(t, ww, ee);
	if (ok) { inflight = 1; wrote_at = now_us(); }
}
static void net_owe(void)
{
	if (!net || inflight || net_err || mismatch || G.bad || NS.writing || NS.state != MG_PLAY) return;
	int o = du_owes(&G, me), pub;
	char t[24];
	if (o == DU_O_DRAW) { snprintf(t, sizeof t, "draw %d", du_draw_need(&G, &pub)); net_write(t); }
	else if ((o == DU_O_LOW || o == DU_O_TRUMP) && du_reply(&G, me, t, sizeof t)) net_write(t);
}
static void net_tick(void)
{
	if (!net) return;
	uint64_t t = now_us();
	static uint64_t kicked;                 /* 10 s after my move: polled every 0.8 s (an opponent online answers at once) */
	if (wrote_at && t - wrote_at < 10000000 && t - kicked > 800000) { kicked = t; mn_kick(); }
	mn_status(&NS);
	if (NS.opp[0]) mg_nick(opp_name, NS.opp);
	if (NS.dropped != dropped_seen) {
		dropped_seen = NS.dropped;
		inflight = 0;
		if (strcmp(NS.why, "stale")) { net_err = 1; snprintf(err_why, sizeof err_why, "%s", NS.why); }   /* not again: shown */
	}
	net_apply();
	mismatch = 0;                       /* the server's end: judged on the whole log (read again after the end) */
	if (NS.state == MG_END && NS.opened && applied == mn_moves() && !NS.writing) {
		char r = G.winner < 0 ? 'd' : (char)('0' + G.winner);
		if (G.state != DU_END || (NS.res && NS.res != r)) mismatch = 1;
	}
	if (G.state == DU_END && NS.opened && !checked) {           /* every card open: the whole log again */
		static const char *lp[MN_LOG];
		static int sd[MN_LOG];
		int32_t n = mn_moves();
		for (int32_t i = 0; i < n && i < MN_LOG; i++) lp[i] = mn_move(i, &sd[i]);
		du_check(&G, lp, sd, (int)n);
		checked = 1;
		count_end();
	}
	if (phase == PH_PLAY) net_owe();
}
static void net_begin(int side, const char *rl, int how)
{
	net = 1;
	opp = how == GU_INVITE ? OPP_INVITE : how == GU_JOIN ? OPP_JOIN : OPP_RESUME;
	applied = 0;
	inflight = net_err = mismatch = checked = 0;
	mn_status(&NS);
	dropped_seen = NS.dropped;
	snprintf(code, sizeof code, "%s", NS.code);
	game_rules = rules_of(rl) < 0 ? rules : rules_of(rl);
	me = side;
	du_new(&G, game_rules, side);
	tsurf_of = -1;
	opp_name[0] = 0;
	counted = 0;
	for (int k = 0; k < 12; k++) if (!strcmp(done_codes[k], code)) counted = 1;
	memset(addsel, 0, sizeof addsel);
	cur = -1;
	phase = PH_PLAY;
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

/* a move of mine: over the net written, here applied (checked on a copy first: a wrong click is no move) */
static void play_move(const char *t)
{
	char ww[2], ee[2];
	if (!my_turn() || !du_wire(&G, me, t, ww, ee)) return;
	memset(addsel, 0, sizeof addsel);
	cur = -1;
	if (net) { net_write(t); return; }
	if (du_move(&G, me, t) != DU_OK) return;
	if (!strcmp(t, "take")) sfx(2);
	local_auto();
	ai_at = now_us() + (fast ? 0 : 600000);
}
static void card_played(int c, int transfer);
static void card_clicked(int c) { card_played(c, 0); }
static void card_played(int c, int transfer)   /* transfer: dropped beside the pairs (переводной: «перевести») */
{
	if (!my_turn()) return;
	char t[200];
	int o = du_owes(&G, me);
	if (o == DU_O_ADD) {
		if (addsel[c]) addsel[c] = 0;
		else if (du_can(&G, me, c)) {
			int n = 0;
			for (int i = 0; i < G.d; i++) n += addsel[i];
			int un = 0;
			for (int i = 0; i < G.nt; i++) un += G.tb[i] < 0;
			if (G.nt + n + 1 <= G.limit && un + n + 1 <= G.n[G.def]) addsel[c] = 1;
		}
		return;
	}
	if (!du_can(&G, me, c)) return;
	if (o == DU_O_DEFEND) snprintf(t, sizeof t, du_cover_of(&G, c) >= 0 && !transfer ? "b %d" : "t %d", c);
	else snprintf(t, sizeof t, "a %d", c);
	play_move(t);
}
static void act_pressed(void)
{
	if (!my_turn()) return;
	int o = du_owes(&G, me);
	if (o == DU_O_DEFEND) play_move("take");
	else if (o == DU_O_THROW) play_move("done");
	else if (o == DU_O_ADD) {
		char t[200];
		int p = snprintf(t, sizeof t, "add");
		for (int c = 0; c < G.d && p < (int)sizeof t - 4; c++) if (addsel[c]) p += snprintf(t + p, sizeof t - (size_t)p, p == 3 ? " %d" : ".%d", c);
		play_move(t);
	}
}
static void ai_move(void)
{
	char t[200];
	uint64_t t0 = now_us();
	if (!du_ai(&G, 1, level, &rng, t, sizeof t)) return;
	int ms = (int)((now_us() - t0) / 1000);
	if (ms > ai_ms) ai_ms = ms;
	char ww[2], ee[2];
	if (!du_wire(&G, 1, t, ww, ee) || du_move(&G, 1, t) != DU_OK) return;
	if (!strcmp(t, "take")) sfx(2);
	local_auto();
}
static void resign(void)
{
	if (phase != PH_PLAY || G.state == DU_END) return;
	if (net) {                          /* (a broken game too: du_move takes a resign) */
		char ww[2], ee[2];
		if (!inflight && du_wire(&G, me, "resign", ww, ee) && mn_write("resign", ww, ee)) inflight = 1;
		return;
	}
	if (du_move(&G, me, "resign") == DU_OK) ended();
}

/* ---------------------------------------------------------------- the shared net dialogs' hooks (gameui.h) */
static int rules_ok(const char *s) { return rules_of(s) >= 0; }
static void peek_line(char *t, int size, const char *rl, const char *by)
{
	int r = rules_of(rl);
	snprintf(t, (size_t)size, T(170, "Durak, %s, %s · invited by %s"), r & DU_TRANSFER ? T(171, "perevodnoy") : T(172, "podkidnoy"),
	         r & DU_52 ? T(112, "52 cards") : T(113, "36 cards"), by);
}
static void g_begin(int side, const char *rl, int how) { net_begin(side, rl, how); }
static const struct gu_game GAME = { "durak", "DURAK", rules_ok, peek_line, g_begin, new_local, net_tick, 0, cfg_write, net_idle };

/* «Новая игра» (A, without «at this computer»: the cards would be seen) */
static mv_ui_t *na_u;
static int32_t na_r[3], na_lv, na_nick, na_rules, na_deck;
static void na_on(const struct mv_ui_act *a)
{
	for (int k = 0; k < 3; k++)
		if (a->id == na_r[k] && a->what == MV_UI_CHANGE && a->value) {
			mv_ui_enable(na_u, na_lv, k == 0);
			mv_ui_enable(na_u, na_nick, k >= OPP_INVITE);
			mv_ui_enable(na_u, na_rules, k != OPP_JOIN);
			mv_ui_enable(na_u, na_deck, k != OPP_JOIN);
		}
}
static void new_dialog(void)
{
	enum { DW = 400, DH = 304 };
	mv_ui_t *du;
	mv_win_t *d = gu_dlg_open(T(175, "New game"), DW, DH, &du);
	if (!d) return;
	na_u = du;
	gu_add(du, MV_UI_LABEL, 0, 20, 20, 200, 16, T(176, "Opponent"), 0, 0);
	static const struct mv_tstr rn[3] = { TS(177, "Computer"), TS(178, "Over the net: invite by a code"), TS(179, "Over the net: join by a friend's code") };
	for (int k = 0; k < 3; k++) na_r[k] = gu_add(du, MV_UI_RADIO, 0, 20, 40 + 32 * k, 300, 0, TT(rn[k]), choice == k, 1);
	gu_add(du, MV_UI_LABEL, 0, 160, 44, 60, 16, T(180, "level"), 0, 0);
	na_lv = gu_add(du, MV_UI_DROP, choice ? MV_UI_OFF : 0, 220, 38, 150, 0, 0, level, 0);
	const char *lv[3] = { T(181, "Easy"), T(182, "Normal"), T(183, "Strong") };
	mv_ui_items(du, na_lv, lv, 3);
	gu_add(du, MV_UI_LABEL, 0, 44, 140, 120, 16, T(184, "Your name online:"), 0, 0);
	struct mv_ui_item f = { sizeof f, MV_UI_FIELD, choice >= OPP_INVITE ? 0 : MV_UI_OFF, 160, 134, 210, 0, 0, 0, 0, gu_nick, T(185, "a name"), 0, 40, 0, 0 };
	na_nick = mv_ui_add(du, &f);
	gu_add(du, MV_UI_LABEL, 0, 20, 174, 200, 16, T(186, "Rules"), 0, 0);
	na_rules = gu_add(du, MV_UI_DROP, choice == OPP_JOIN ? MV_UI_OFF : 0, 20, 192, 170, 0, 0, rules & DU_TRANSFER ? 1 : 0, 0);
	const char *rl[2] = { T(187, "Podkidnoy"), T(188, "Perevodnoy") };
	mv_ui_items(du, na_rules, rl, 2);
	na_deck = gu_add(du, MV_UI_DROP, choice == OPP_JOIN ? MV_UI_OFF : 0, 200, 192, 170, 0, 0, rules & DU_52 ? 1 : 0, 0);
	const char *dk[2] = { T(113, "36 cards"), T(112, "52 cards") };
	mv_ui_items(du, na_deck, dk, 2);
	int32_t cancel = gu_add(du, MV_UI_BUTTON, MV_UI_CANCEL, DW - 214, DH - 40, 96, 0, T(189, "Cancel"), 0, 0);
	int32_t ok = gu_add(du, MV_UI_BUTTON, MV_UI_DEFAULT, DW - 110, DH - 40, 96, 0, T(190, "Play"), 0, 0);
	mv_ui_draw(du);
	mv_win_update(d, 0);
	int go = gu_dialog_loop(d, du, ok, cancel, -1, 0, na_on);
	if (go) {
		for (int k = 0; k < 3; k++) if (mv_ui_get(du, na_r[k])) choice = k;
		level = mv_ui_get(du, na_lv);
		if (level < 0 || level > 2) level = 1;
		rules = (mv_ui_get(du, na_rules) == 1 ? DU_TRANSFER : 0) | (mv_ui_get(du, na_deck) == 1 ? DU_52 : 0);
		char nk[MG_NICK * 2];
		mv_ui_text_get(du, na_nick, nk, sizeof nk);
		if (nk[0]) mg_nick(gu_nick, nk);
	}
	mv_ui_free(du);
	na_u = 0;
	mv_win_close(d);
	if (!go) { redraw(); return; }
	cfg_write();
	if (choice == OPP_INVITE) gu_invite(rules_text(rules), deck_of(rules), 0);
	else if (choice == OPP_JOIN) gu_join(0);
	else { net_quit_game(); opp = OPP_AI; new_local(); }
	redraw();
	dump();
}
static void again(void)                 /* the end's first button: a rematch over the net, another game here */
{
	if (!net) { new_local(); return; }
	char prev[8];
	snprintf(prev, sizeof prev, "%s", code);
	gu_invite(rules_text(game_rules), deck_of(game_rules), prev);
}

static void about(void)
{
	mv_ui_t *du;
	mv_win_t *d = gu_dlg_open(T(195, "About"), 318, 144, &du);
	if (!d) return;
	mv_surface_t *ic = mv_surface_new(48, 48, MV_FMT_ARGB4444, MV_SURF_CLEAR), *s = mv_win_surface(d);
	int32_t ok = gu_add(du, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_CANCEL, 318 - 96, 144 - 40, 80, 0, "OK", 0, 0);
	mv_ui_draw(du);
	if (s) {
		if (ic) { mv_put(ic, 0, 0, icon48, 48, 48, 96, MV_FMT_ARGB4444); mv_blend(s, 16, 16, ic, 0); }
		mv_text(s, b13, 80, 34, T(0, "Durak"), -1, (mv_color_t)C_TXT);
		mv_text(s, r13, 80, 54, T(196, "With the computer or over the net"), -1, (mv_color_t)C_DIM);
		mv_text(s, r13, 80, 72, T(197, "The cards: «Атласная», Dmitry Fomin"), -1, (mv_color_t)C_DIM);
		mv_text(s, r13, 80, 90, "Malvina, 2026", -1, (mv_color_t)C_DIM);
		mv_win_update(d, 0);
	}
	gu_dialog_loop(d, du, ok, -1, -1, 0, 0);
	if (ic) mv_surface_free(ic);
	mv_ui_free(du);
	mv_win_close(d);
}

/* «Рекорды» (sketch o21-durak2 J): against the computer by level, over the net by opponent (the latest first) */
static int reset_ask(void)
{
	mv_ui_t *du;
	mv_win_t *d = gu_dlg_open(T(219, "Reset the records"), 400, 120, &du);
	if (!d) return 0;
	int32_t cancel = gu_add(du, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_CANCEL, 400 - 214, 120 - 40, 96, 0, T(189, "Cancel"), 0, 0);
	int32_t ok = gu_add(du, MV_UI_BUTTON, 0, 400 - 110, 120 - 40, 96, 0, T(221, "Reset"), 0, 0);
	mv_ui_draw(du);
	mv_surface_t *s = mv_win_surface(d);
	if (s) { mv_text(s, r13, 20, 34, T(220, "Clear the score with the computer and the opponents?"), -1, (mv_color_t)C_TXT); mv_win_update(d, 0); }
	int yes = 0;
	gu_dialog_loop(d, du, cancel, -1, ok, &yes, 0);   /* (Enter: «Отмена») */
	mv_ui_free(du);
	mv_win_close(d);
	return yes;
}
static void records(void)
{
	for (;;) {
		enum { DW = 420, NROWS = 6 };
		int rows = nscore < 1 ? 1 : nscore > NROWS ? NROWS : nscore, ny = 159 + 22 * rows + 14, DH = ny + 66;
		mv_ui_t *du;
		mv_win_t *d = gu_dlg_open(T(210, "Records"), DW, DH, &du);
		if (!d) return;
		int32_t reset = gu_add(du, MV_UI_BUTTON, 0, 20, DH - 40, 120, 0, T(216, "Reset…"), 0, 0);
		int32_t ok = gu_add(du, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_CANCEL, DW - 110, DH - 40, 96, 0, T(217, "Close"), 0, 0);
		mv_ui_draw(du);
		mv_surface_t *s = mv_win_surface(d);
		if (s) {
			char t[80];
			mv_text(s, b13, 20, 25, T(211, "Against the computer"), -1, (mv_color_t)C_TXT);
			static const struct mv_tstr lv[3] = { TS(181, "Easy"), TS(182, "Normal"), TS(183, "Strong") };
			for (int k = 0; k < 3; k++) {
				int y = 49 + 22 * k;
				mv_text(s, r13, 30, y, TT(lv[k]), -1, (mv_color_t)C_TXT);
				snprintf(t, sizeof t, T(213, "won %d · lost %d"), ai_w[k], ai_l[k]);
				mv_text(s, r13, 160, y, t, -1, (mv_color_t)C_TXT);
				if (ai_w[k] + ai_l[k]) snprintf(t, sizeof t, "%d%%", (200 * ai_w[k] + ai_w[k] + ai_l[k]) / (2 * (ai_w[k] + ai_l[k])));
				else snprintf(t, sizeof t, "—");
				mv_text(s, r13, 350, y, t, -1, (mv_color_t)C_DIM);
			}
			mv_text(s, b13, 20, 135, T(214, "Over the net"), -1, (mv_color_t)C_TXT);
			if (!nscore) mv_text(s, r13, 30, 159, T(218, "No net games yet"), -1, (mv_color_t)C_DIM);
			for (int k = 0; k < rows && k < nscore; k++) {
				const struct vs *v = &score[nscore - 1 - k];
				int y = 159 + 22 * k;
				mv_text(s, r13, 30, y, v->name[0] ? v->name : T(81, "The opponent"), -1, (mv_color_t)C_TXT);
				snprintf(t, sizeof t, "%d : %d", v->w, v->l);
				mv_text(s, r13, 160, y, t, -1, (mv_color_t)C_TXT);
			}
			mv_text(s, r12, 20, ny, T(215, "Games whose opponent's cards did not follow from its moves are not counted."), -1, (mv_color_t)C_DIM);
			mv_win_update(d, 0);
		}
		int again = 0;
		gu_dialog_loop(d, du, ok, -1, reset, &again, 0);
		mv_ui_free(du);
		mv_win_close(d);
		if (!again || !reset_ask()) return;
		memset(ai_w, 0, sizeof ai_w);
		memset(ai_l, 0, sizeof ai_l);
		nscore = 0;
		cfg_write();
	}
}

/* ---------------------------------------------------------------- the menu */
enum { M_NEW = 1001, M_INVITE, M_JOIN, M_GAMES, M_RECORDS, M_PODK, M_PEREV, M_36, M_52, M_RESIGN, M_SOUND, M_CLOSE, M_ABOUT, M_SEP = 1090 };
static struct mv_menu_item menu[20];
static int nmenu;
static void item(const char *t, uint32_t id, uint16_t fl, uint8_t lv, uint32_t k, uint32_t mods)
{
	menu[nmenu++] = (struct mv_menu_item){ t, id, fl, lv, 0, k, mods, 0, 0 };
}
static void menu_set(void)
{
	nmenu = 0;
	item(T(30, "Game"), 1, 0, 0, 0, 0);
	item(T(31, "New…"), M_NEW, 0, 1, 0x3B, 0);                      /* F2 */
	item(T(32, "Invite over the net…"), M_INVITE, 0, 1, 0, 0);
	item(T(33, "Join by code…"), M_JOIN, 0, 1, 0, 0);
	item(T(34, "My games…"), M_GAMES, 0, 1, 0x3E, 0);               /* F5 */
	item(T(39, "Records…"), M_RECORDS, 0, 1, 0, 0);
	item("", M_SEP, MV_MENU_SEP, 1, 0, 0);
	item(T(187, "Podkidnoy"), M_PODK, 0, 1, 0, 0);
	item(T(188, "Perevodnoy"), M_PEREV, 0, 1, 0, 0);
	item(T(113, "36 cards"), M_36, 0, 1, 0, 0);
	item(T(112, "52 cards"), M_52, 0, 1, 0, 0);
	item("", M_SEP + 1, MV_MENU_SEP, 1, 0, 0);
	item(T(35, "Give up"), M_RESIGN, 0, 1, 0, 0);
	item(T(36, "Sound"), M_SOUND, 0, 1, 0, 0);
	item("", M_SEP + 2, MV_MENU_SEP, 1, 0, 0);
	item(T(37, "Close"), M_CLOSE, 0, 1, 0x1A, MV_MOD_CTRL);
	item(T(38, "Help"), 2, 0, 0, 0, 0);
	item(T(195, "About"), M_ABOUT, 0, 1, 0, 0);
	mv_win_menu(w, menu, (uint32_t)nmenu);
}
static void menu_marks(void)
{
	mv_win_menu_state(w, M_SOUND, sound ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_PODK, rules & DU_TRANSFER ? 0 : MV_MENU_CHECKED);
	mv_win_menu_state(w, M_PEREV, rules & DU_TRANSFER ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_36, rules & DU_52 ? 0 : MV_MENU_CHECKED);
	mv_win_menu_state(w, M_52, rules & DU_52 ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_RESIGN, phase == PH_PLAY && G.state != DU_END ? 0 : MV_MENU_OFF);
}

/* ---------------------------------------------------------------- input */
static int card_under(int x, int y)     /* my hand's card at the point (the topmost), -1 */
{
	uint8_t h[DU_MAX];
	int k = du_cards(&G, me, h);
	for (int i = k - 1; i >= 0; i--) {
		int cx = hand_x(i, k), cy = HANDY - (playable(h[i]) ? LIFT : 0) - (addsel[h[i]] ? LIFT : 0);
		if (x >= cx && x < cx + KW && y >= cy && y < cy + KH) return h[i];
	}
	return -1;
}
static void on_key(const struct mv_event *e)
{
	uint8_t h[DU_MAX];
	int k = du_cards(&G, me, h);
	if (!k || phase != PH_PLAY) return;
	switch (e->key) {
	case 0x50: cur = cur <= 0 ? k - 1 : cur - 1; break;     /* Left */
	case 0x4F: cur = cur < 0 || cur >= k - 1 ? 0 : cur + 1; break;   /* Right */
	case 0x2C: case 0x28: if (cur >= 0 && cur < k) card_clicked(h[cur]); break;   /* Space, Enter */
	case 0x2A: act_pressed(); break;    /* Backspace: the button (Беру / Бито / Бери) */
	}
}
static void title(void)
{
	static char t[120], shown[120];
	if (net && opp_name[0]) snprintf(t, sizeof t, "%s — %s", T(0, "Durak"), opp_name);
	else snprintf(t, sizeof t, "%s", T(0, "Durak"));
	if (strcmp(t, shown)) { snprintf(shown, sizeof shown, "%s", t); mv_win_title(w, t); }
}
static void ui_place(void)
{
	if (!(u = mv_ui_new(w))) return;
	gu_add(u, MV_UI_OWN, 0, 0, 0, CW, CH, 0, 0, 0);       /* the felt, the cards: drawn here, kept by mv_ui_draw */
	e_act = gu_add(u, MV_UI_BUTTON, MV_UI_HIDDEN, CW - 120, CH - STATUS - 46, 104, 0, T(160, "Take"), 0, 0);
	int x = CW / 2 - 160, y = TABY + 40;
	e_again = gu_add(u, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_HIDDEN, x + 20, y + 130 - 42, 130, 0, T(163, "Rematch"), 0, 0);
	e_other = gu_add(u, MV_UI_BUTTON, MV_UI_HIDDEN, x + 170, y + 130 - 42, 130, 0, T(165, "My games"), 0, 0);
}
static uint32_t sig(void)               /* what the net task changed: redraw when it differs */
{
	return (uint32_t)applied * 131u + (uint32_t)NS.state * 17u + (uint32_t)NS.net * 7u + (uint32_t)inflight * 3u +
	       (uint32_t)(unsigned char)opp_name[0] * 1009u + (uint32_t)phase * 5u + (uint32_t)NS.opened * 11u +
	       (uint32_t)(unsigned char)NS.next[0] * 13u + (uint32_t)net_err * 19u + (uint32_t)mismatch * 23u + (uint32_t)checked * 29u;
}

static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&r12, 0, 12, 0);
	th_font(&r13, 0, 13, 0);
	th_font(&b12, 0, 12, MV_FONT_BOLD);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
	th_font(&b18, 0, 18, MV_FONT_BOLD);
	th_font(&b24, 0, 24, MV_FONT_BOLD);
}
int main(int argc, char **argv)
{
	l10n_cat = mv_cat_open("durak");
	const char *v;
	uint32_t seed = (uint32_t)mv_time_us();
	if ((v = mv_getenv("DURAK_SEED"))) seed = (uint32_t)strtoul(v, 0, 10);
	else { uint8_t e[4]; mv_entropy(e, 4); seed ^= (uint32_t)e[0] << 24 | (uint32_t)e[1] << 16 | (uint32_t)e[2] << 8 | e[3]; }
	rng = seed ? seed : 1;
	gu_server = (v = mv_getenv("DURAK_SERVER")) ? v : MG_BASE;
	dump_file = mv_getenv("DURAK_DUMP");
	fast = mv_getenv("DURAK_FAST") != 0;
	cfg_read();
	th_take();
	fonts();
	struct mv_win_new n = { sizeof n, T(0, "Durak"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	if (!(w = mv_win_open(&n))) return 1;
	if ((back = mv_surface_new(CW, CH, MV_FMT_RGB565, 0))) scratch = mv_surface_new(CW, CH, MV_FMT_RGB565, 0);
	menu_set();
	ui_place();
	gu_init(&GAME, u);
	gu_r12 = r12; gu_r13 = r13; gu_b24 = b24;
	gu_fast = fast;
	mv_surface_t *s0 = mv_win_surface(w);
	if (s0) {                           /* the felt at once, the deck loading */
		rect(s0, 0, 0, CW, CH, C_FELT);
		mv_win_update(w, 0);
	}
	deck_load();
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
		int ai = !net && phase == PH_PLAY && G.state == DU_PLAY && du_turn(&G) == 1;
		if (ai) { uint64_t t = now_us(); uint32_t us = ai_at > t ? (uint32_t)(ai_at - t) : 0; if (to > us) to = us; }
		int got = mv_event(&e, to) == 1, dirty = 0;
		if (th_new()) { fonts(); gu_r12 = r12; gu_r13 = r13; gu_b24 = b24; dirty = 1; }
		if (ai && now_us() >= ai_at) {
			ai_move();
			ai_at = now_us() + (fast ? 0 : 600000);
			dirty = 1;
		}
		if (net) {
			net_tick();
			uint32_t sg = sig();
			if (sg != last_sig) { last_sig = sg; dirty = 1; title(); }
		}
		if (got && e.win == w && u && mv_ui_event(u, &e, &a) == 1) {
			if (a.what == MV_UI_PRESS) {
				if (a.id == e_act) act_pressed();
				if (a.id == e_again && phase == PH_END) again();
				if (a.id == e_other && phase == PH_END) { if (net) gu_my_games(); else new_dialog(); }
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
				case M_INVITE: choice = OPP_INVITE; cfg_write(); gu_invite(rules_text(rules), deck_of(rules), 0); break;
				case M_JOIN: gu_join(0); break;
				case M_GAMES: gu_my_games(); break;
				case M_RECORDS: records(); break;
				case M_PODK: rules &= ~DU_TRANSFER; cfg_write(); break;
				case M_PEREV: rules |= DU_TRANSFER; cfg_write(); break;
				case M_36: rules &= ~DU_52; cfg_write(); break;
				case M_52: rules |= DU_52; cfg_write(); break;
				case M_RESIGN: resign(); break;
				case M_SOUND: sound = !sound; cfg_write(); break;
				case M_CLOSE: quit = 1; break;
				case M_ABOUT: about(); break;
				}
				dirty = 1;
				break;
			case MV_EV_KEY_DOWN: on_key(&e); dirty = 1; break;
			case MV_EV_MOUSE_MOVE:
				mx = e.x; my = e.y;
				if (drag >= 0) {
					int began = !dragged && (e.x - press_x) * (e.x - press_x) + (e.y - press_y) * (e.y - press_y) > 36;
					drag_x = e.x; drag_y = e.y;
					if (began) dragged = dirty = 1;
					else if (dragged && scratch && !dirty) drag_draw();
					else if (dragged) dirty = 1;
				}
				break;
			case MV_EV_BUTTON_DOWN:
				if (e.button == 1 && phase == PH_PLAY) {
					int c = card_under(e.x, e.y);
					if (c >= 0) {
						uint8_t h[DU_MAX];
						int k = du_cards(&G, me, h), i = 0;
						while (i < k && h[i] != c) i++;
						drag = c; dragged = 0;
						press_x = drag_x = e.x; press_y = drag_y = e.y;
						drag_ox = e.x - hand_x(i, k);
						drag_oy = e.y - (HANDY - (playable(c) ? LIFT : 0) - (addsel[c] ? LIFT : 0));
					}
				}
				break;
			case MV_EV_BUTTON_UP:
				if (drag >= 0) {
					int c = drag, was = dragged;
					drag = -1; dragged = 0;
					int beside = e.x >= TABX + G.nt * table_step() - 20 && e.y >= TABY - 10 && e.y < TABY + KH + 30;
					if (!was || e.y < HANDY - LIFT - 10) card_played(c, was && beside);   /* a click, or dropped over the table */
					dirty = 1;
				}
				break;
			}
		}
		if (dirty) { menu_marks(); title(); redraw(); dump(); }
		else if (dump_owed) dump();
	}
	cfg_write();
	net_flush();
	gu_stop();
	if (u) mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
