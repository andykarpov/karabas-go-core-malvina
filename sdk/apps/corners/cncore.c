/* Malvina OS (О21.6): corners — the rules (cncore.h). */
#include <stddef.h>
#include <string.h>
#include "cncore.h"

static int16_t worth[3][2][CN_CELLS];
static uint32_t key[2][CN_CELLS][2], turn[2];
static const int8_t DIR[8] = { 1, -1, 10, -10, 11, -11, 9, -9 };
static uint8_t zone[3][CN_CELLS];       /* cn_zone: no division in the search */
static int ready;

int cn_cell(int f, int r) { return (r + 1) * 10 + f + 1; }
static void tables(void);
int cn_zone(int rules, int cell)
{
	if (!ready) tables();
	return zone[rules][cell];
}
static int zone_of(int rules, int cell)
{
	int f = cell % 10 - 1, r = 8 - cell / 10, w = rules == CN_12 ? 4 : 3;   /* r: from white's side */
	if (f < 0 || f > 7 || r < 0 || r > 7) return 0;
	return f < w && r < 3 ? 1 : f >= 8 - w && r >= 5 ? 2 : 0;
}
static void tables(void)
{
	uint32_t s = 0x2545F491;
	for (int i = 0; i < 2 * CN_CELLS * 2 + 2; i++) {
		s ^= s << 13; s ^= s >> 17; s ^= s << 5;
		if (i < 2 * CN_CELLS * 2) key[i & 1][i / 4][i >> 1 & 1] = s; else turn[i & 1] = s;
	}
	for (int k = 0; k < 3; k++) for (int q = 0; q < CN_CELLS; q++) zone[k][q] = (uint8_t)zone_of(k, q);
	for (int k = 0; k < 3; k++)
		for (int c = 0; c < 2; c++)
			for (int r = 0; r < 8; r++)
				for (int f = 0; f < 8; f++) {
					int x = c ? f : 7 - f, y = c ? 7 - r : r;       /* cells to the far corner */
					int dx = x - (k == CN_12 ? 3 : 2), dy = y - 2, d, q = cn_cell(f, r);
					if (dx < 0) dx = 0;
					if (dy < 0) dy = 0;
					d = k == CN_SLANT ? (dx > dy ? dx : dy) * 3 / 2 : dx + dy;
					worth[k][c][q] = (int16_t)(-(14 * d + d * d / 2 + 5 * (x + y) + (x > y ? x - y : y - x)) - (zone[k][q] == c + 1 ? 12 : 0));
				}
	ready = 1;
}
static void clear(struct cn_game *g, int rules)
{
	if (!ready) tables();
	memset(g, 0, offsetof(struct cn_game, u));
	memset(g->b, 8, sizeof g->b);
	for (int r = 0; r < 8; r++) memset(g->b + cn_cell(0, r), 0, 8);
	g->rules = (uint8_t)rules;
}
static int put(struct cn_game *g, int q, int c)
{
	if (g->b[q] || g->men[c] == 12) return 0;
	g->b[q] = c ? CN_B : CN_W;
	g->at[q] = g->men[c];
	g->man[c][g->men[c]++] = (uint8_t)q;
	int z = cn_zone(g->rules, q);
	if (z == c + 1) g->home[c]++;
	if (z == 2 - c) g->in[c]++;
	g->val = (int16_t)(g->val + (c ? -worth[g->rules][1][q] : worth[g->rules][0][q]));
	g->lo ^= key[c][q][0];
	g->hi ^= key[c][q][1];
	return 1;
}
void cn_start(struct cn_game *g, int rules)
{
	clear(g, rules);
	for (int c = 0; c < 2; c++) for (int q = 0; q < CN_CELLS; q++) if (cn_zone(rules, q) == c + 1) put(g, q, c);
}
int cn_fen(struct cn_game *g, int rules, const char *s)
{
	clear(g, rules);
	for (int c = 0; c < 2; c++) {
		if (*s++ != (c ? 'B' : 'W')) return 0;
		for (;; s++) {
			if (s[0] < 'a' || s[0] > 'h' || s[1] < '1' || s[1] > '8' || !put(g, cn_cell(s[0] - 'a', '8' - s[1]), c)) return 0;
			s += 2;
			if (*s != ',') break;
		}
		if (!c && *s++ != ':') return 0;
	}
	if (*s == ':') {
		int n = 0;
		for (s++; *s >= '0' && *s <= '9' && n < CN_LAST; s++) n = n * 10 + *s - '0';
		if (n >= CN_LAST) return 0;
		g->base = 2 * n;
	}
	return !*s;
}
static int from(struct cn_game *g, int q, struct cn_move *out)  /* the piece's moves: the steps, then the jumps, near first
 * (a chain goes by two cells: never beside where it began, so the piece itself is not jumped over) */
{
	int nd = g->rules == CN_SLANT ? 8 : 4, n = 0, done;
	if (!++g->stamp) { memset(g->seen, 0, sizeof g->seen); g->stamp = 1; }
	for (int k = 0; k < nd; k++) if (!g->b[q + DIR[k]]) out[n++] = (struct cn_move){ (uint8_t)q, (uint8_t)(q + DIR[k]) };
	done = n;
	for (int c = q;; c = out[done++].to) {
		for (int k = 0; k < nd; k++) {
			int o = c + DIR[k], t = o + DIR[k];
			if (!(g->b[o] & 7) || g->b[t] || g->seen[t] == g->stamp) continue;      /* (over a piece: the frame at most) */
			g->seen[t] = g->stamp;
			out[n++] = (struct cn_move){ (uint8_t)q, (uint8_t)t };
		}
		if (done == n) break;
	}
	return n;
}
int cn_legal(struct cn_game *g, struct cn_move *out)
{
	int n = 0;
	for (int i = 0; i < g->men[g->side]; i++) n += from(g, g->man[g->side][i], out + n);
	return n;
}
void cn_make(struct cn_game *g, struct cn_move m)
{
	struct cn_undo *u = &g->u[g->ply++];
	int c = g->side;
	const uint8_t *zn = zone[g->rules];
	const int16_t *ws = worth[g->rules][c];
	u->from = m.from; u->to = m.to;
	u->in[0] = g->in[0]; u->in[1] = g->in[1];
	u->home[0] = g->home[0]; u->home[1] = g->home[1];
	u->lo = g->lo; u->hi = g->hi; u->val = g->val;
	g->b[m.to] = g->b[m.from];
	g->b[m.from] = 0;
	g->at[m.to] = g->at[m.from];
	g->man[c][g->at[m.to]] = m.to;
	int a = zn[m.from], z = zn[m.to], v = ws[m.to] - ws[m.from];
	if (a != z) {
		if (a == c + 1) g->home[c]--;
		if (a == 2 - c) g->in[c]--;
		if (z == c + 1) g->home[c]++;
		if (z == 2 - c) g->in[c]++;
	}
	g->val = (int16_t)(g->val + (c ? -v : v));
	g->lo ^= key[c][m.from][0] ^ key[c][m.to][0] ^ turn[0];
	g->hi ^= key[c][m.from][1] ^ key[c][m.to][1] ^ turn[1];
	g->side ^= 1;
}
void cn_unmake(struct cn_game *g)
{
	const struct cn_undo *u = &g->u[--g->ply];
	g->side ^= 1;
	g->b[u->from] = g->b[u->to];
	g->b[u->to] = 0;
	g->at[u->from] = g->at[u->to];
	g->man[g->side][g->at[u->from]] = u->from;
	g->in[0] = u->in[0]; g->in[1] = u->in[1];
	g->home[0] = u->home[0]; g->home[1] = u->home[1];
	g->lo = u->lo;
	g->hi = u->hi;
	g->val = u->val;
}
static int can_move(struct cn_game *g)
{
	struct cn_move l[64];
	int nd = g->rules == CN_SLANT ? 8 : 4, c = g->side;
	for (int i = 0; i < g->men[c]; i++) for (int k = 0; k < nd; k++) if (!g->b[g->man[c][i] + DIR[k]]) return 1;
	for (int i = 0; i < g->men[c]; i++) if (from(g, g->man[c][i], l)) return 1;
	return 0;
}
static int black_fills(struct cn_game *g)       /* black, to move, can fill the corner now */
{
	struct cn_move l[64];
	if (g->in[1] != g->men[1] - 1) return 0;
	for (int i = 0; i < g->men[1]; i++) {
		if (cn_zone(g->rules, g->man[1][i]) == 1) continue;
		for (int n = from(g, g->man[1][i], l); n--;) if (cn_zone(g->rules, l[n].to) == 1) return 1;
	}
	return 0;
}
int cn_state(struct cn_game *g, int *win)
{
	int p = (int)(g->base + g->ply), last = g->side ^ 1, n = (p + 1) / 2, w = g->in[0] == g->men[0], b = g->in[1] == g->men[1];
	*win = -1;
	if (g->ply) {
		if (last && w) { if (b) return CN_BOTH; *win = 0; return CN_CORNER; }
		if (b) { *win = 1; return CN_CORNER; }
		if (w) { if (black_fills(g)) return CN_PLAY; *win = 0; return CN_CORNER; }
		if (n >= CN_HOME && g->home[last]) { *win = last ^ 1; return CN_STAY; }
		if (last && n >= CN_LAST) {
			if (g->in[0] == g->in[1]) return CN_EQUAL;
			*win = g->in[1] > g->in[0];
			return CN_COUNT;
		}
	}
	if (!can_move(g)) { *win = last; return CN_BLOCKED; }
	return CN_PLAY;
}
void cn_text(struct cn_move m, char *o)
{
	o[0] = (char)('a' + m.from % 10 - 1);
	o[1] = (char)('9' - m.from / 10);
	o[2] = '-';
	o[3] = (char)('a' + m.to % 10 - 1);
	o[4] = (char)('9' - m.to / 10);
	o[5] = 0;
}
int cn_parse(struct cn_game *g, const char *s, struct cn_move *m)
{
	struct cn_move l[64];
	char t[CN_TEXT];
	if (strlen(s) != 5 || s[0] < 'a' || s[0] > 'h' || s[1] < '1' || s[1] > '8') return 0;
	int q = cn_cell(s[0] - 'a', '8' - s[1]);
	if (!g->b[q] || g->b[q] >> 2 != g->side) return 0;
	for (int n = from(g, q, l); n--;) {
		cn_text(l[n], t);
		if (!strcmp(t, s)) { *m = l[n]; return 1; }
	}
	return 0;
}
