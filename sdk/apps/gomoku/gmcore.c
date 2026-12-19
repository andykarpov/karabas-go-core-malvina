/* Malvina OS (О21.7): gomoku — the rules (gmcore.h). */
#include <string.h>
#include "gmcore.h"

static const int8_t DIR[4] = { 1, 16, 17, 15 };

int gm_cell(int f, int r) { return (r + 1) * 16 + f + 1; }
void gm_start(struct gm_game *g, int rules)
{
	memset(g, 0, sizeof *g);
	memset(g->b, 4, sizeof g->b);
	for (int r = 0; r < GM_N; r++) memset(g->b + gm_cell(0, r), 0, GM_N);
	g->rules = (uint8_t)rules;
}
static int run(const uint8_t *b, int q, int d, int v, int *ends)        /* stones v in a row through q, q as one; the first points past it */
{
	int a = q + d, z = q - d, n = 1;
	while (b[a] == v) { a += d; n++; }
	while (b[z] == v) { z -= d; n++; }
	ends[0] = a;
	ends[1] = z;
	return n;
}
int gm_wins(const uint8_t *b, int rules, int q, int c)
{
	int e[2], exact = rules == GM_EXACT || (rules == GM_RENJU && !c);
	for (int k = 0; k < 4; k++) {
		int n = run(b, q, DIR[k], c + 1, e);
		if (exact ? n == 5 : n >= 5) return 1;
	}
	return 0;
}
int gm_line(const struct gm_game *g, uint8_t *out)
{
	if (!g->ply) return 0;
	int q = g->log[g->ply - 1], c = g->side ^ 1, n = 0, own = 0, e[2], exact = g->rules == GM_EXACT || (g->rules == GM_RENJU && !c);
	for (int k = 0; k < 4; k++) {
		int l = run(g->b, q, DIR[k], c + 1, e);
		if (exact ? l != 5 : l < 5) continue;
		for (int p = e[1] + DIR[k]; p != e[0]; p += DIR[k]) if (p != q || !own) out[n++] = (uint8_t)p;
		own = 1;                        /* (the stone itself once) */
	}
	return n;
}
static int fives(uint8_t *b, int q, int d)      /* black's stone at q: the fours of that line it makes (two can be in one) */
{
	int e[2], x[2], n = run(b, q, d, 1, e), f = 0;
	for (int k = 0; k < 2; k++) if (!b[e[k]] && run(b, e[k], d, 1, x) == 5) f++;
	return n == 4 && f == 2 ? 1 : f;        /* four in a row, open at both ends: one */
}
static int three(uint8_t *b, int q, int d)      /* black's stone at q: an open three on that line: one more makes four in a row, five at either end */
{
	int e[2], x[2];
	run(b, q, d, 1, e);
	for (int k = 0; k < 2; k++) {
		int p = e[k];
		if (b[p] || run(b, p, d, 1, x) != 4 || b[x[0]] || b[x[1]]) continue;
		if (b[x[0] + d] == 1 || b[x[1] - d] == 1) continue;     /* six there, not five */
		if (gm_wins(b, GM_RENJU, p, 0)) continue;
		if (!gm_ban(b, p)) return 1;            /* (the point must be one black may take) */
	}
	return 0;
}
int gm_ban(uint8_t *b, int q)
{
	int e[2], six = 0, f = 0, t = 0, near = 0;
	for (int k = 0; k < 4; k++) {
		int n = run(b, q, DIR[k], 1, e);
		if (n == 5) return GM_OK;
		if (n > 5) six = 1;
		near += n - 1;
		for (int s = 0; s < 2; s++) if (!b[e[s]]) {     /* own stones over one free point too */
			int p = e[s] + (s ? -DIR[k] : DIR[k]);
			near += b[p] == 1;
		}
	}
	if (six) return GM_SIX;
	if (near < 2) return GM_OK;             /* two lines need a stone each */
	b[q] = 1;
	for (int k = 0; k < 4; k++) f += fives(b, q, DIR[k]);
	if (f < 2) for (int k = 0; k < 4 && t < 2; k++) if (!fives(b, q, DIR[k])) t += three(b, q, DIR[k]);
	b[q] = 0;
	return f > 1 ? GM_FOURS : t > 1 ? GM_THREES : GM_OK;
}
int gm_legal(struct gm_game *g, int q)
{
	if (q < 0 || q >= GM_CELLS || g->b[q]) return 0;
	return g->rules != GM_RENJU || g->side || !gm_ban(g->b, q);
}
void gm_make(struct gm_game *g, int q)
{
	g->b[q] = (uint8_t)(g->side + 1);
	g->log[g->ply++] = (uint8_t)q;
	g->side ^= 1;
}
void gm_unmake(struct gm_game *g)
{
	g->b[g->log[--g->ply]] = 0;
	g->side ^= 1;
}
int gm_state(struct gm_game *g, int *win)
{
	*win = -1;
	if (g->ply && gm_wins(g->b, g->rules, g->log[g->ply - 1], g->side ^ 1)) { *win = g->side ^ 1; return GM_FIVE; }
	if (g->base + g->ply >= GM_MAX) return GM_FULL;
	for (int q = 17; q < 256; q++) if (gm_legal(g, q)) return GM_PLAY;
	return GM_NONE;
}
void gm_text(int q, char *o)
{
	int n = 16 - (q >> 4);
	*o++ = (char)('a' + (q & 15) - 1);
	if (n > 9) { *o++ = '1'; n -= 10; }
	*o++ = (char)('0' + n);
	*o = 0;
}
static int point(const char **p)        /* "h8": its cell, -1 */
{
	const char *s = *p;
	int f = *s++ - 'a', n;
	if (f < 0 || f >= GM_N || *s < '1' || *s > '9') return -1;
	n = *s++ - '0';
	if (n == 1 && *s >= '0' && *s <= '5') n = 10 + *s++ - '0';
	*p = s;
	return gm_cell(f, GM_N - n);
}
int gm_fen(struct gm_game *g, int rules, const char *s)
{
	int n = 0;
	gm_start(g, rules);
	for (;; s++) {
		int q = point(&s);
		if (q < 0 || g->b[q] || n >= GM_MAX - 1) return 0;
		g->b[q] = (uint8_t)(1 + (n++ & 1));
		if (*s != ',') break;
	}
	g->base = n;
	g->side = (uint8_t)(n & 1);
	return !*s;
}
int gm_parse(struct gm_game *g, const char *s)
{
	int q = point(&s);
	return q < 0 || *s || !gm_legal(g, q) ? -1 : q;
}
