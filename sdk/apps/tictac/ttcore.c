/* Malvina OS (О21.9): noughts and crosses — the rules (ttcore.h). */
#include <string.h>
#include "ttcore.h"

static const uint8_t LINE[8][3] = { { 0, 1, 2 }, { 3, 4, 5 }, { 6, 7, 8 }, { 0, 3, 6 }, { 1, 4, 7 }, { 2, 5, 8 }, { 0, 4, 8 }, { 2, 4, 6 } };

void tt_start(struct tt_game *g, int rules)
{
	memset(g, 0, sizeof *g);
	g->rules = (uint8_t)rules;
}
static int lines(const uint8_t *b, int v, uint8_t *out)         /* nine squares: those of v's threes in a row, each once */
{
	int on[9] = { 0 }, n = 0;
	for (int k = 0; k < 8; k++)
		if (b[LINE[k][0]] == v && b[LINE[k][1]] == v && b[LINE[k][2]] == v) for (int i = 0; i < 3; i++) on[LINE[k][i]] = 1;
	for (int q = 0; q < 9; q++) if (on[q]) { if (out) out[n] = (uint8_t)q; n++; }
	return n;
}
static int full(const uint8_t *b)
{
	for (int q = 0; q < 9; q++) if (!b[q]) return 0;
	return 1;
}
int tt_field(const struct tt_game *g)
{
	int f = g->ply ? g->log[g->ply - 1] % 9 : -1;
	return f >= 0 && g->won[f] ? -1 : f;
}
int tt_open(const struct tt_game *g, int f)
{
	int to = tt_field(g);
	return !g->won[f] && (to < 0 || to == f);
}
int tt_legal(const struct tt_game *g, int m)
{
	if (m < 0 || m >= (g->rules == TT_NINE ? TT_CELLS : 9) || g->b[m]) return 0;
	return g->rules != TT_NINE || tt_open(g, m / 9);
}
int tt_fade(const struct tt_game *g) { return g->rules == TT_VANISH && g->ply >= 6 ? g->log[g->ply - 6] : -1; }
void tt_make(struct tt_game *g, int m)
{
	int old = tt_fade(g), f = m / 9 * 9;
	if (old >= 0) g->b[old] = 0;
	g->b[m] = (uint8_t)(g->side + 1);
	g->log[g->ply++] = (uint8_t)m;
	if (g->rules == TT_NINE) g->won[m / 9] = (uint8_t)(lines(g->b + f, g->side + 1, 0) ? g->side + 1 : full(g->b + f) ? 3 : 0);
	g->side ^= 1;
}
void tt_unmake(struct tt_game *g)
{
	int m = g->log[--g->ply], old = tt_fade(g);
	g->side ^= 1;
	g->b[m] = 0;
	g->won[m / 9] = 0;
	if (old >= 0) g->b[old] = (uint8_t)(g->side + 1);
}
int tt_line(const struct tt_game *g, uint8_t out[9]) { return g->ply ? lines(g->rules == TT_NINE ? g->won : g->b, (g->side ^ 1) + 1, out) : 0; }
int tt_state(const struct tt_game *g, int *win)
{
	uint8_t l[9];
	*win = -1;
	if (tt_line(g, l)) { *win = g->side ^ 1; return TT_THREE; }
	if (g->rules == TT_VANISH) return g->ply >= TT_LONG_AT ? TT_LONG : TT_PLAY;
	return full(g->rules == TT_NINE ? g->won : g->b) ? TT_FULL : TT_PLAY;
}
void tt_text(int rules, int m, char *o)
{
	int f = m / 9, q = m % 9, nine = rules == TT_NINE;
	o[0] = (char)('a' + (nine ? f % 3 * 3 : 0) + q % 3);
	o[1] = (char)('0' + (nine ? 9 - f / 3 * 3 : 3) - q / 3);
	o[2] = 0;
}
static int point(int rules, const char *s)      /* its two letters */
{
	int n = rules == TT_NINE ? 9 : 3, x = s[0] - 'a', y = x < 0 || x >= n ? -1 : '0' + n - s[1];
	if (y < 0 || y >= n) return -1;
	return (y / 3 * 3 + x / 3) * 9 + y % 3 * 3 + x % 3;
}
int tt_parse(const struct tt_game *g, const char *s)
{
	int m = point(g->rules, s);
	return m < 0 || s[2] || !tt_legal(g, m) ? -1 : m;
}
int tt_fen(struct tt_game *g, int rules, const char *s)
{
	int win;
	tt_start(g, rules);
	for (;; s++) {
		int m = point(rules, s);
		if (m < 0 || !tt_legal(g, m)) return 0;
		tt_make(g, m);
		if (tt_state(g, &win)) return 0;
		s += 2;
		if (*s != ',') break;
	}
	g->base = g->ply;
	return !*s;
}
