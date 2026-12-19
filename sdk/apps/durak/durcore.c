/* Malvina OS (О21.3): «Дурак», the game (durcore.h). No OS calls: built on the PC too (tests/o21durak). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "durcore.h"

uint32_t du_rand(uint32_t *rng)
{
	uint32_t x = *rng ? *rng : 0x9E3779B9u;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	return *rng = x;
}
/* c % per, c / per by tables: the 68000's 32-bit division is slow, the search asks them thousands of times */
static const uint8_t RK[2][DU_MAX] = { { 0, 1, 2, 3, 4, 5, 6, 7, 8, 0, 1, 2, 3, 4, 5, 6, 7, 8, 0, 1, 2, 3, 4, 5, 6, 7, 8, 0, 1, 2, 3, 4, 5, 6, 7, 8, 0, 1, 2, 3, 4, 5, 6, 7, 8, 0, 1, 2, 3, 4, 5, 6 },
                                       { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 } };
static const uint8_t ST[2][DU_MAX] = { { 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5, 5 },
                                       { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3 } };
int du_rank(const struct du_game *g, int c) { return c < 0 ? -1 : RK[g->per == 13][c]; }
int du_suit(const struct du_game *g, int c) { return c < 0 ? -1 : ST[g->per == 13][c]; }
static int is_trump(const struct du_game *g, int c) { return g->tsuit >= 0 && du_suit(g, c) == g->tsuit; }
static int value(const struct du_game *g, int c) { return du_rank(g, c) + (is_trump(g, c) ? g->per : 0); }
int du_beats(const struct du_game *g, int a, int b)
{
	if (du_suit(g, a) == du_suit(g, b)) return du_rank(g, b) > du_rank(g, a);
	return is_trump(g, b) && !is_trump(g, a);
}
static int hand_w(int side) { return side ? DU_W_HAND1 : DU_W_HAND0; }
static int fail(struct du_game *g, int side, int e)
{
	if (g->me < 0 || side != g->me) g->bad = e;     /* the opponent's (or here, any): the game broken */
	return e;
}

void du_new(struct du_game *g, int rules, int me)
{
	memset(g, 0, sizeof *g);
	g->rules = rules & (DU_TRANSFER | DU_52);
	g->d = g->rules & DU_52 ? 52 : 36;
	g->per = g->d / 4;
	g->me = me;
	g->state = DU_DEAL;
	g->trump = g->tsuit = -1;
	g->stock = g->d;
	g->low[0] = g->low[1] = -2;
	g->winner = -1;
	for (int i = 0; i < DU_TABLE; i++) g->ta[i] = g->tb[i] = -1;
}

/* "a.b.c": the cards (each < d, none twice); -1 not such a list */
static int parse_cards(const struct du_game *g, const char *p, int *out, int max)
{
	int k = 0;
	if (!*p) return 0;
	for (;;) {
		if (*p < '0' || *p > '9' || k >= max) return -1;
		int v = 0;
		while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); if (v >= g->d) return -1; p++; }
		for (int i = 0; i < k; i++) if (out[i] == v) return -1;
		out[k++] = v;
		if (!*p) return k;
		if (*p != '.') return -1;
		p++;
	}
}
static int known(const struct du_game *g, int side) { return g->me < 0 || g->me == side; }

/* the cards may leave side's hand (known there, or unseen and the hand has that many unseen) */
static int can_play(const struct du_game *g, int side, const int *c, int k)
{
	int un = 0;
	for (int i = 0; i < k; i++) {
		if (g->where[c[i]] == hand_w(side)) continue;
		if (g->where[c[i]] == DU_W_UNSEEN && !known(g, side)) { un++; continue; }
		return 0;
	}
	return un <= g->unseen[side];
}
static void play(struct du_game *g, int side, int c)
{
	if (g->where[c] == DU_W_UNSEEN) g->unseen[side]--;
	g->where[c] = DU_W_TABLE;
	g->n[side]--;
}
static int on_table(const struct du_game *g, int rank)
{
	for (int i = 0; i < g->nt; i++)
		if (du_rank(g, g->ta[i]) == rank || (g->tb[i] >= 0 && du_rank(g, g->tb[i]) == rank)) return 1;
	return 0;
}
static int uncovered(const struct du_game *g)
{
	int u = 0;
	for (int i = 0; i < g->nt; i++) u += g->tb[i] < 0;
	return u;
}
static int deck_empty(const struct du_game *g) { return g->stock == 0 && g->trump_taken; }

static void start_bout(struct du_game *g, int att)
{
	g->state = DU_PLAY;
	g->phase = DU_P_ATTACK;
	g->att = att;
	g->def = 1 - att;
	g->nt = 0;
	g->beaten = 0;
	for (int i = 0; i < DU_TABLE; i++) g->ta[i] = g->tb[i] = -1;
	g->limit = g->n[g->def] < DU_TABLE ? g->n[g->def] : DU_TABLE;
	g->bouts++;
}
static int ended(struct du_game *g)
{
	if (!deck_empty(g) || (g->n[0] && g->n[1])) return 0;
	g->state = DU_END;
	g->how = 0;
	g->winner = !g->n[0] && !g->n[1] ? -1 : !g->n[0] ? 0 : 1;
	return 1;
}
static void refill_on(struct du_game *g)        /* the next owed draw, or the next bout */
{
	while (g->nref) {
		int s = g->refill[0];
		if (g->n[s] < DU_HAND && (g->stock || !g->trump_taken)) return;
		g->refill[0] = g->refill[1];
		g->nref--;
	}
	if (!ended(g)) start_bout(g, g->att);
}
static void bout_end(struct du_game *g, int took)
{
	for (int i = 0; i < g->nt; i++) {
		int c[2] = { g->ta[i], g->tb[i] };
		for (int j = 0; j < 2; j++) {
			if (c[j] < 0) continue;
			if (took) { g->where[c[j]] = (uint8_t)hand_w(g->def); g->n[g->def]++; }
			else g->where[c[j]] = DU_W_OUT;
		}
	}
	g->nt = 0;
	for (int i = 0; i < DU_TABLE; i++) g->ta[i] = g->tb[i] = -1;
	int a = g->att, d = g->def;
	g->refill[0] = a;
	g->refill[1] = d;
	g->nref = 2;
	g->att = took ? a : d;              /* who attacks next */
	g->def = 1 - g->att;
	g->state = DU_REFILL;
	refill_on(g);
}

int du_turn(const struct du_game *g)
{
	switch (g->state) {
	case DU_DEAL: return g->step == 1 ? 1 : 0;
	case DU_LOW: return g->step == 0 ? 1 : 0;
	case DU_PLAY: return g->phase == DU_P_DEFEND ? g->def : g->att;
	case DU_REFILL: return g->nref ? g->refill[0] : -1;
	default: return -1;
	}
}
int du_owes(const struct du_game *g, int side)
{
	if (du_turn(g) != side) return DU_O_NONE;
	switch (g->state) {
	case DU_DEAL: return DU_O_DRAW;
	case DU_LOW: return DU_O_LOW;
	case DU_REFILL: return g->stock ? DU_O_DRAW : DU_O_TRUMP;
	case DU_PLAY: return g->phase == DU_P_ATTACK ? DU_O_ATTACK : g->phase == DU_P_DEFEND ? DU_O_DEFEND :
	                     g->phase == DU_P_THROW ? DU_O_THROW : DU_O_ADD;
	}
	return DU_O_NONE;
}
int du_draw_need(const struct du_game *g, int *pub)
{
	if (pub) *pub = 0;
	if (g->state == DU_DEAL) { if (g->step == 2) { if (pub) *pub = 1; return 1; } return DU_HAND; }
	if (g->state != DU_REFILL || !g->nref || !g->stock) return 0;
	int need = DU_HAND - g->n[g->refill[0]];
	return need < g->stock ? need : g->stock;
}

static int lowest_trump(const struct du_game *g, int side)
{
	int best = -1;
	for (int c = 0; c < g->d; c++)
		if (g->where[c] == hand_w(side) && is_trump(g, c) && (best < 0 || du_rank(g, c) < du_rank(g, best))) best = c;
	return best;
}

static int draw(struct du_game *g, int side, const char *p)
{
	int cnt = 0;
	if (*p < '1' || *p > '9') return fail(g, side, DU_E_TEXT);
	while (*p >= '0' && *p <= '9') cnt = cnt * 10 + (*p++ - '0');
	int c[DU_MAX], k = 0;
	if (*p == ' ') { k = parse_cards(g, p + 1, c, DU_MAX); if (k != cnt) return fail(g, side, DU_E_TEXT); }
	else if (*p) return fail(g, side, DU_E_TEXT);
	int pub = 0, need = du_draw_need(g, &pub);
	if (!need || cnt != need) return fail(g, side, DU_E_RULE);
	if (!k && (known(g, side) || pub)) return fail(g, side, DU_E_TEXT);     /* mine (or the trump) come with the cards */
	for (int i = 0; i < k; i++) if (g->where[c[i]] != DU_W_UNSEEN) return fail(g, side, DU_E_CARD);
	g->stock -= cnt;
	if (pub) {
		g->trump = c[0];
		g->tsuit = du_suit(g, c[0]);
		g->where[c[0]] = DU_W_TRUMP;
	} else {
		for (int i = 0; i < k; i++) g->where[c[i]] = (uint8_t)hand_w(side);
		g->n[side] += cnt;
		if (!k) g->unseen[side] += cnt;
	}
	if (g->state == DU_DEAL) { if (++g->step == 3) { g->state = DU_LOW; g->step = 0; } }
	else refill_on(g);
	return DU_OK;
}

static int low(struct du_game *g, int side, const char *p)
{
	int c = -1;
	if (strcmp(p, "-")) {
		int v[1];
		if (parse_cards(g, p, v, 1) != 1) return fail(g, side, DU_E_TEXT);
		c = v[0];
		if (!is_trump(g, c)) return fail(g, side, DU_E_RULE);
	}
	if (known(g, side)) {               /* every card of the hand known: the claim checked whole */
		if (lowest_trump(g, side) != c) return fail(g, side, DU_E_RULE);
	} else if (c >= 0 && g->where[c] != hand_w(side)) {     /* shown: in that hand from now on */
		if (g->where[c] != DU_W_UNSEEN || !g->unseen[side]) return fail(g, side, DU_E_CARD);
		g->where[c] = (uint8_t)hand_w(side);
		g->unseen[side]--;
	}
	g->low[side] = c;
	if (++g->step < 2) return DU_OK;
	int a = g->low[0], b = g->low[1], att = 0;
	if (a < 0 && b >= 0) att = 1;
	else if (a >= 0 && b >= 0 && du_rank(g, b) < du_rank(g, a)) att = 1;
	start_bout(g, att);
	return DU_OK;
}

static int bout_move(struct du_game *g, int side, const char *t)
{
	int c[DU_MAX], k = 0;
	char op = t[0];
	if (!strcmp(t, "take")) {
		if (g->phase != DU_P_DEFEND || side != g->def || !uncovered(g)) return fail(g, side, DU_E_RULE);
		g->phase = DU_P_ADD;
		return DU_OK;
	}
	if (!strcmp(t, "done")) {
		if (g->phase != DU_P_THROW || side != g->att) return fail(g, side, DU_E_RULE);
		bout_end(g, 0);
		return DU_OK;
	}
	if (!strcmp(t, "add")) op = 'A';
	else if (!strncmp(t, "add ", 4)) { op = 'A'; if ((k = parse_cards(g, t + 4, c, DU_TABLE)) <= 0) return fail(g, side, DU_E_TEXT); }
	else if ((op == 'a' || op == 'b' || op == 't') && t[1] == ' ') { if ((k = parse_cards(g, t + 2, c, DU_TABLE)) <= 0) return fail(g, side, DU_E_TEXT); }
	else return fail(g, side, DU_E_TEXT);
	if (!can_play(g, side, c, k)) return fail(g, side, DU_E_CARD);
	if (op == 'a' || op == 'A') {
		int ph = op == 'a' ? (g->nt ? DU_P_THROW : DU_P_ATTACK) : DU_P_ADD;
		if (g->phase != ph || side != g->att) return fail(g, side, DU_E_RULE);
		if (g->nt + k > g->limit || uncovered(g) + k > g->n[g->def]) return fail(g, side, DU_E_RULE);
		for (int i = 0; i < k; i++)
			if (ph == DU_P_ATTACK ? du_rank(g, c[i]) != du_rank(g, c[0]) : !on_table(g, du_rank(g, c[i]))) return fail(g, side, DU_E_RULE);
		for (int i = 0; i < k; i++) { play(g, side, c[i]); g->ta[g->nt] = (int8_t)c[i]; g->tb[g->nt++] = -1; }
		if (op == 'A') bout_end(g, 1);
		else g->phase = DU_P_DEFEND;
		return DU_OK;
	}
	if (g->phase != DU_P_DEFEND || side != g->def) return fail(g, side, DU_E_RULE);
	if (op == 't') {
		int r = du_rank(g, g->ta[0]);
		if (!(g->rules & DU_TRANSFER) || g->beaten || g->nt + k > DU_TABLE || g->nt + k > g->n[g->att]) return fail(g, side, DU_E_RULE);
		for (int i = 0; i < k; i++) if (du_rank(g, c[i]) != r) return fail(g, side, DU_E_RULE);
		for (int i = 0; i < k; i++) { play(g, side, c[i]); g->ta[g->nt] = (int8_t)c[i]; g->tb[g->nt++] = -1; }
		int a = g->att;
		g->att = g->def;
		g->def = a;
		g->limit = g->n[g->def] < DU_TABLE ? g->n[g->def] : DU_TABLE;
		if (g->limit < g->nt) g->limit = g->nt;
		return DU_OK;
	}
	/* 'b': the first k uncovered attacks covered, in order */
	if (k > uncovered(g)) return fail(g, side, DU_E_RULE);
	for (int i = 0, j = 0; i < g->nt && j < k; i++) {
		if (g->tb[i] >= 0) continue;
		if (!du_beats(g, g->ta[i], c[j])) return fail(g, side, DU_E_RULE);
		j++;
	}
	for (int i = 0, j = 0; i < g->nt && j < k; i++) {
		if (g->tb[i] >= 0) continue;
		play(g, side, c[j]);
		g->tb[i] = (int8_t)c[j++];
	}
	g->beaten = 1;
	if (!uncovered(g)) g->phase = DU_P_THROW;
	return DU_OK;
}

int du_move(struct du_game *g, int side, const char *t)
{
	if (side != 0 && side != 1) return fail(g, side, DU_E_SIDE);
	if (!t || strlen(t) > 200) return fail(g, side, DU_E_TEXT);
	if (!strcmp(t, "timeout")) {           /* (a broken game too: it ends) */           /* the server's: side did not move for 7 days */
		if (g->state == DU_END) return fail(g, side, DU_E_OVER);
		g->state = DU_END;
		g->how = 2;
		g->winner = g->moves ? 1 - side : -1;
		g->moves++;
		return DU_OK;
	}
	if (!strcmp(t, "resign")) {
		if (g->state == DU_END) return fail(g, side, DU_E_OVER);
		g->state = DU_END;
		g->how = 1;
		g->winner = 1 - side;
		g->moves++;
		return DU_OK;
	}
	if (g->bad) return g->bad;
	if (g->state == DU_END) return fail(g, side, DU_E_OVER);
	if (du_turn(g) != side) return fail(g, side, DU_E_TURN);
	int r;
	if (!strncmp(t, "draw ", 5)) r = draw(g, side, t + 5);
	else if (!strcmp(t, "trump")) {
		if (g->state != DU_REFILL || g->stock || g->trump_taken || g->n[side] >= DU_HAND) return fail(g, side, DU_E_RULE);
		g->where[g->trump] = (uint8_t)hand_w(side);
		g->n[side]++;
		g->trump_taken = 1;
		refill_on(g);
		r = DU_OK;
	} else if (!strncmp(t, "low ", 4)) r = g->state == DU_LOW ? low(g, side, t + 4) : fail(g, side, DU_E_RULE);
	else if (g->state == DU_PLAY) r = bout_move(g, side, t);
	else r = fail(g, side, DU_E_TEXT);
	if (r == DU_OK) g->moves++;
	return r;
}

int du_reply(const struct du_game *g, int side, char *out, int size)
{
	int o = du_owes(g, side);
	if (o == DU_O_TRUMP) return snprintf(out, (size_t)size, "trump");
	if (o != DU_O_LOW || !known(g, side)) return 0;
	int c = lowest_trump(g, side);
	return c < 0 ? snprintf(out, (size_t)size, "low -") : snprintf(out, (size_t)size, "low %d", c);
}
int du_wire(const struct du_game *g, int side, const char *t, char w[2], char e[2])
{
	struct du_game c = *g;
	c.me = 1 - side;                    /* a draw's text is its count only: as the opponent sees it */
	if (g->state == DU_DEAL && g->step == 2 && du_turn(g) == side && !strcmp(t, "draw 1")) {
		w[0] = '1'; w[1] = 0; e[0] = e[1] = 0;   /* the trump turned (its card not known before): side 1 claims */
		return 1;
	}
	if (du_move(&c, side, t) != DU_OK) return 0;
	int tn = du_turn(&c);
	w[0] = (char)(tn < 0 ? '-' : '0' + tn); w[1] = 0;
	e[0] = 0; e[1] = 0;
	if (c.state == DU_END) e[0] = (char)(c.winner < 0 ? 'd' : '0' + c.winner);
	return 1;
}

int du_cover_of(const struct du_game *g, int c)
{
	if (g->state != DU_PLAY || g->phase != DU_P_DEFEND) return -1;
	for (int i = 0; i < g->nt; i++) if (g->tb[i] < 0) return du_beats(g, g->ta[i], c) ? i : -1;
	return -1;
}
int du_can(const struct du_game *g, int side, int c)
{
	if (c < 0 || c >= g->d || g->where[c] != hand_w(side) || g->state != DU_PLAY || du_turn(g) != side) return 0;
	switch (g->phase) {
	case DU_P_ATTACK: return 1;
	case DU_P_THROW: return on_table(g, du_rank(g, c)) && g->nt < g->limit && uncovered(g) < g->n[g->def];
	case DU_P_ADD: return on_table(g, du_rank(g, c)) && g->nt < g->limit && uncovered(g) < g->n[g->def];
	case DU_P_DEFEND:
		if (du_cover_of(g, c) >= 0) return 1;
		return (g->rules & DU_TRANSFER) && !g->beaten && du_rank(g, c) == du_rank(g, g->ta[0]) &&
		       g->nt + 1 <= DU_TABLE && g->nt + 1 <= g->n[g->att];
	}
	return 0;
}
int du_cards(const struct du_game *g, int side, uint8_t *out)
{
	int k = 0;
	for (int pass = 0; pass < 2; pass++)        /* the plain suits, then the trumps; by suit, then rank */
		for (int s = 0; s < 4; s++) {
			if ((s == g->tsuit) != pass) continue;
			for (int r = 0; r < g->per; r++) {
				int c = s * g->per + r;
				if (g->where[c] == hand_w(side)) out[k++] = (uint8_t)c;
			}
		}
	return k;
}

int du_check(struct du_game *g, const char *const *log, const int *sides, int n)
{
	static struct du_game c;
	du_new(&c, g->rules, -1);
	g->check[0] = g->check[1] = DU_V_OK;
	for (int i = 0; i < n; i++) {
		if (!strncmp(log[i], "draw ", 5) && !strchr(log[i] + 5, ' ')) { g->check[0] = g->check[1] = DU_V_NONE; return 0; }
		if (du_move(&c, sides[i], log[i]) != DU_OK) { g->check[sides[i]] = DU_V_LIE; return 1; }
	}
	if (g->state == DU_END && g->how == 0 && (c.state != DU_END || c.winner != g->winner)) g->check[0] = g->check[1] = DU_V_LIE;
	return 1;
}

void du_deck_new(struct du_deck *k, int d, uint32_t *rng)
{
	k->n = d;
	k->top = 0;
	for (int i = 0; i < d; i++) k->c[i] = (uint8_t)i;
	for (int i = d - 1; i > 0; i--) { int j = (int)(du_rand(rng) % (uint32_t)(i + 1)); uint8_t t = k->c[i]; k->c[i] = k->c[j]; k->c[j] = t; }
}
int du_deck_draw(struct du_deck *k, int cnt, char *out, int size)
{
	if (cnt < 1 || k->top + cnt > k->n) return 0;
	int p = snprintf(out, (size_t)size, "draw %d ", cnt);
	for (int i = 0; i < cnt && p < size; i++) p += snprintf(out + p, (size_t)(size - p), i ? ".%d" : "%d", k->c[k->top + i]);
	k->top += cnt;
	return p < size;
}

/* ---------------------------------------------------------------- the computer */
static int hand_of(const struct du_game *g, int side, int *h)
{
	int k = 0;
	for (int c = 0; c < g->d; c++) if (g->where[c] == hand_w(side)) h[k++] = c;
	return k;
}
static int lowest(const struct du_game *g, const int *h, int k, int plain_only)
{
	int b = -1;
	for (int i = 0; i < k; i++) {
		if (plain_only && is_trump(g, h[i])) continue;
		if (b < 0 || value(g, h[i]) < value(g, b)) b = h[i];
	}
	return b;
}
static int list(char *out, int size, const char *op, const int *c, int k)
{
	int p = snprintf(out, (size_t)size, "%s", op);
	for (int i = 0; i < k && p < size; i++) p += snprintf(out + p, (size_t)(size - p), i ? ".%d" : " %d", c[i]);
	return p < size ? p : 0;
}

/* the strong level's end: the deck gone, every card's place known: a search to the end (a budget of nodes) */
static int nodes;
struct du_mv { char op; int8_t c; };    /* d done, k take, A add (c -1: none), a, b, t */
static int ai_moves(const struct du_game *g, int side, struct du_mv *m, int max)
{
	int n = 0, o = du_owes(g, side);
	if (o == DU_O_THROW) m[n++] = (struct du_mv){ 'd', -1 };
	if (o == DU_O_DEFEND) m[n++] = (struct du_mv){ 'k', -1 };
	if (o == DU_O_ADD) m[n++] = (struct du_mv){ 'A', -1 };
	for (int c = 0; c < g->d && n < max; c++) {
		if (g->where[c] != hand_w(side) || !du_can(g, side, c)) continue;
		if (o == DU_O_DEFEND) {
			if (du_cover_of(g, c) >= 0) m[n++] = (struct du_mv){ 'b', (int8_t)c };
			if (n < max && (g->rules & DU_TRANSFER) && !g->beaten && du_rank(g, c) == du_rank(g, g->ta[0]) &&
			    g->nt + 1 <= g->n[g->att] && g->nt + 1 <= DU_TABLE) m[n++] = (struct du_mv){ 't', (int8_t)c };
		} else m[n++] = (struct du_mv){ o == DU_O_ADD ? 'A' : 'a', (int8_t)c };
	}
	return n;
}
static void mv_text(struct du_mv m, char *t, int size)   /* (by hand: snprintf was much of the search's time) */
{
	const char *w = m.op == 'd' ? "done" : m.op == 'k' ? "take" : m.op == 'A' ? "add" : 0;
	int p = 0;
	(void)size;
	if (w) while (*w) t[p++] = *w++;
	else t[p++] = m.op;
	if (m.c >= 0) {
		t[p++] = ' ';
		if (m.c >= 10) t[p++] = (char)('0' + m.c / 10);
		t[p++] = (char)('0' + m.c % 10);
	}
	t[p] = 0;
}
#define DEPTH 40
static struct du_game sg[DEPTH + 1];    /* a position and its moves per depth: not on the stack (an app's is 8-16 KB, */
static struct du_mv sm[DEPTH + 1][DU_MAX + 3];   /* 40 levels of them overran it: the machine hung) */
static int search(const struct du_game *g, int me, int depth, int alpha, int beta)
{
	if (g->state == DU_END) return g->winner < 0 ? 0 : g->winner == me ? 1000 - depth : depth - 1000;
	if (--nodes < 0 || depth > DEPTH) return (g->n[1 - me] - g->n[me]) * 10;
	int side = du_turn(g);
	if (side < 0) return 0;
	struct du_game *c = &sg[depth];
	struct du_mv *m = sm[depth];
	char t[16];
	int n = ai_moves(g, side, m, DU_MAX + 3);
	if (!n) return 0;
	int best = side == me ? -10000 : 10000;
	for (int i = 0; i < n; i++) {
		*c = *g;
		mv_text(m[i], t, sizeof t);
		if (du_move(c, side, t) != DU_OK) continue;
		int v = search(c, me, depth + 1, alpha, beta);
		if (side == me) { if (v > best) best = v; if (best > alpha) alpha = best; }
		else { if (v < best) best = v; if (best < beta) beta = best; }
		if (alpha >= beta) break;
	}
	return best;
}
static int endgame(const struct du_game *g, int side, char *out, int size)
{
	struct du_game f = *g, c;
	int o = 1 - side;
	for (int i = 0; i < f.d; i++) if (f.where[i] == DU_W_UNSEEN) f.where[i] = (uint8_t)hand_w(o);   /* the rest: its */
	f.unseen[0] = f.unseen[1] = 0;
	f.me = -1;
	struct du_mv m[DU_MAX + 3];
	char t[16];
	int n = ai_moves(&f, side, m, DU_MAX + 3), bi = -1, best = -100000;
	nodes = 2000;                       /* the budget: at most ~1 s a move in the emulator (o21durak's cost line); 6000 plays no better */
	for (int i = 0; i < n; i++) {
		c = f;
		mv_text(m[i], t, sizeof t);
		if (du_move(&c, side, t) != DU_OK) continue;
		int v = search(&c, side, 1, -100000, 100000);
		if (v > best) { best = v; bi = i; }
	}
	if (bi < 0 || nodes < 0) return 0;  /* out of budget: the rules of thumb */
	mv_text(m[bi], out, size);
	return 1;
}

int du_ai(const struct du_game *g, int side, int level, uint32_t *rng, char *out, int size)
{
	int h[DU_MAX], k = hand_of(g, side, h), o = du_owes(g, side), c[DU_TABLE], n = 0;
	if (o < DU_O_ATTACK) return 0;
	if (level >= 2 && deck_empty(g) && endgame(g, side, out, size)) return 1;
	int cand[DU_MAX], nc = 0;
	for (int i = 0; i < k; i++) if (du_can(g, side, h[i])) cand[nc++] = h[i];
	switch (o) {
	case DU_O_ATTACK: {
		int x = level == 0 ? h[du_rand(rng) % (uint32_t)k] : lowest(g, h, k, 1);
		if (x < 0) x = lowest(g, h, k, 0);
		c[n++] = x;
		if (level >= 1)                 /* a pair of the same rank at once, when it is a plain low one */
			for (int i = 0; i < k && n < g->limit; i++)
				if (h[i] != x && du_rank(g, h[i]) == du_rank(g, x) && !is_trump(g, h[i]) && du_rank(g, x) < g->per / 2) c[n++] = h[i];
		return list(out, size, "a", c, n) > 0;
	}
	case DU_O_THROW: case DU_O_ADD: {
		int room = g->limit - g->nt, un = uncovered(g);
		for (int i = 0; i < nc && n < room && un + n < g->n[g->def]; i++) {
			int x = cand[i];
			int ok = level == 0 ? (du_rand(rng) & 1) :
			         !is_trump(g, x) && (deck_empty(g) || g->stock < 6 || du_rank(g, x) < g->per - 4);
			if (o == DU_O_THROW && n) break;    /* one at a time: the defender answers it */
			if (ok) c[n++] = x;
		}
		if (o == DU_O_ADD) return list(out, size, "add", c, n) > 0;
		if (!n) return snprintf(out, (size_t)size, "done") < size;
		return list(out, size, "a", c, n) > 0;
	}
	case DU_O_DEFEND: {
		int used[DU_MAX] = { 0 }, cover[DU_TABLE], nu = 0, all = 1, cost = 0;
		for (int i = 0; i < g->nt; i++) {
			if (g->tb[i] >= 0) continue;
			int b = -1, bi = -1;
			for (int j = 0; j < k; j++)
				if (!used[j] && du_beats(g, g->ta[i], h[j]) && (b < 0 || value(g, h[j]) < value(g, b))) { b = h[j]; bi = j; }
			if (b < 0) { all = 0; break; }
			used[bi] = 1;
			cover[nu++] = b;
			cost += is_trump(g, b) ? value(g, b) : 0;
		}
		if (level >= 1 && (g->rules & DU_TRANSFER) && !g->beaten)   /* a plain card of that rank passes it on */
			for (int i = 0; i < k; i++)
				if (!is_trump(g, h[i]) && du_rank(g, h[i]) == du_rank(g, g->ta[0]) && g->nt + 1 <= g->n[g->att] && g->nt + 1 <= DU_TABLE)
					return snprintf(out, (size_t)size, "t %d", h[i]) < size;
		if (all && level >= 1 && g->stock > 10 && cost > g->per + g->per / 2 && g->nt == 1 && du_rank(g, g->ta[0]) < g->per / 2)
			all = 0;                    /* a high trump for a low card early: rather take it */
		if (!all) return snprintf(out, (size_t)size, "take") < size;
		return list(out, size, "b", cover, nu) > 0;
	}
	}
	return 0;
}
