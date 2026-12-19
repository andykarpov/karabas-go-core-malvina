/* Malvina OS (О21.5): checkers — the rules (ckcore.h). */
#include <stdio.h>
#include <string.h>
#include "ckcore.h"

static uint32_t z[8][CK_CELLS][2];
static int16_t worth[8][CK_CELLS];      /* a piece's worth and its place's, white's view */
static uint8_t cells[2][51];            /* the dark squares by number - 1, for 8 and 10; 0 ends */
static int ready = -1;
static const int8_t DIR[4] = { -13, -11, 11, 13 };
#define SIDE_LO 0x9E3779B9u
#define SIDE_HI 0x7F4A7C15u
#define ROW(c) ((c) / 12 - 1)
#define TAKEN 16                        /* on a piece taken by the move being looked for: it blocks */

static void tables(int rules)
{
	if (ready < 0) {
		uint32_t s = 0x2F6E2B1u;
		for (int p = 0; p < 8; p++)
			for (int c = 0; c < CK_CELLS; c++)
				for (int k = 0; k < 2; k++) {
					s ^= s << 13; s ^= s >> 17; s ^= s << 5;
					z[p][c][k] = s;
				}
		for (int t = 0; t < 2; t++) {
			int n = t ? 10 : 8, k = 0;
			for (int r = 0; r < n; r++)
				for (int f = 1 - (r & 1); f < n; f += 2) cells[t][k++] = (uint8_t)((r + 1) * 12 + f + 1);
		}
	}
	if (ready == rules) return;
	ready = rules;
	int n = rules == CK_INT ? 10 : 8;
	memset(worth, 0, sizeof worth);
	for (const uint8_t *c = cells[n == 10]; *c; c++) {
		int r = ROW(*c), f = *c % 12 - 1;
		int side = f < n - 1 - f ? f : n - 1 - f, mid = side > 2 ? 2 : side;
		for (int w = 0; w < 2; w++) {
			int up = w ? r : n - 1 - r;     /* rows gone */
			int man = 100 + up * 2 + mid * 2 + (up == n - 2 ? 14 : up == n - 3 ? 5 : 0) + (up == 0 ? 7 : 0);
			int king = rules == CK_EN ? 145 + mid * 5 + (up && up < n - 1 ? 4 : 0) : 310 + mid * 3;
			if (rules != CK_EN && r + f == n - 1) king += 14;       /* the long diagonal */
			worth[CK_WM + 4 * w][*c] = (int16_t)(w ? -man : man);
			worth[CK_WK + 4 * w][*c] = (int16_t)(w ? -king : king);
		}
	}
}
static void put(struct ck_game *g, int c, int p)
{
	g->b[c] = (uint8_t)p;
	g->lo ^= z[p][c][0];
	g->hi ^= z[p][c][1];
	g->val += worth[p][c];
}
static void lift(struct ck_game *g, int c)
{
	int p = g->b[c];
	g->b[c] = 0;
	g->lo ^= z[p][c][0];
	g->hi ^= z[p][c][1];
	g->val -= worth[p][c];
}
static int klass(const struct ck_game *g)       /* international: a lone king against three (1), two or one (2), a king among them */
{
	if (g->rules != CK_INT) return 0;
	for (int w = 0; w < 2; w++) {
		int o = g->men[w ^ 1] + g->kings[w ^ 1];
		if (!g->men[w] && g->kings[w] == 1 && g->kings[w ^ 1] && o <= 3) return o == 3 ? 1 : 2;
	}
	return 0;
}
static void empty(struct ck_game *g, int rules)
{
	tables(rules);
	memset(g, 0, sizeof *g);
	g->rules = (uint8_t)rules;
	g->n = rules == CK_INT ? 10 : 8;
	memset(g->b, 8, sizeof g->b);
	for (int r = 0; r < g->n; r++) memset(g->b + (r + 1) * 12 + 1, 0, g->n);
}
static void add(struct ck_game *g, int c, int p)
{
	put(g, c, p);
	if ((p & 3) == CK_WK) g->kings[p >> 2]++; else g->men[p >> 2]++;
}
static void turn(struct ck_game *g) { g->side ^= 1; g->lo ^= SIDE_LO; g->hi ^= SIDE_HI; }
void ck_start(struct ck_game *g, int rules)
{
	empty(g, rules);
	const uint8_t *c = cells[g->n == 10];
	int all = g->n * g->n / 2, k = g->n == 10 ? 20 : 12;
	for (int i = 0; i < k; i++) { add(g, c[i], CK_BM); add(g, c[all - 1 - i], CK_WM); }
	if (rules == CK_EN) { turn(g); g->begins = 1; }
}
int ck_cell(const struct ck_game *g, int f, int r) { return f < 0 || r < 0 || f >= g->n || r >= g->n ? 0 : (r + 1) * 12 + f + 1; }
void ck_name(const struct ck_game *g, int c, char o[4])
{
	int r = ROW(c), f = c % 12 - 1;
	if (g->rules == CK_RU) { o[0] = (char)('a' + f); o[1] = (char)('8' - r); o[2] = 0; return; }
	int k = r * (g->n >> 1) + (f >> 1) + 1, p = 0;
	if (k > 9) o[p++] = (char)('0' + k / 10);
	o[p++] = (char)('0' + k % 10);
	o[p] = 0;
}
static const char *square(const struct ck_game *g, const char *s, int *c)       /* a square's name read: the rest, 0 none */
{
	if (*s >= 'a' && *s <= 'h') {
		if (g->n != 8 || s[1] < '1' || s[1] > '8') return 0;
		int f = *s - 'a', r = '8' - s[1];
		if (!((r + f) & 1)) return 0;
		*c = ck_cell(g, f, r);
		return s + 2;
	}
	int k = 0;
	if (*s < '0' || *s > '9') return 0;
	while (*s >= '0' && *s <= '9' && k < 100) k = k * 10 + *s++ - '0';
	if (k < 1 || k > g->n * g->n / 2) return 0;
	*c = cells[g->n == 10][k - 1];
	return s;
}
int ck_fen(struct ck_game *g, int rules, const char *s)
{
	empty(g, rules);
	if ((*s != 'W' && *s != 'B') || s[1] != ':') return 0;
	if (*s == 'B') turn(g);
	g->begins = g->side;
	s += 2;
	while (*s) {
		if (*s != 'W' && *s != 'B') return 0;
		int w = *s++ == 'B';
		while (*s && *s != ':') {
			int k = *s == 'K', a, b;
			if (!(s = square(g, s + k, &a))) return 0;
			b = a;
			if (*s == '-' && !(s = square(g, s + 1, &b))) return 0;
			for (const uint8_t *c = cells[g->n == 10]; *c; c++) {
				if (*c < a || *c > b) continue;
				if (g->b[*c] || (!k && ROW(*c) == (w ? g->n - 1 : 0))) return 0;
				add(g, *c, (k ? CK_WK : CK_WM) | w << 2);
			}
			if (*s == ',') s++;
		}
		if (*s == ':') s++;
	}
	g->cls = (uint8_t)klass(g);
	return 1;
}

/* ---------------------------------------------------------------- the moves */
static struct {                         /* the takes being looked for */
	struct ck_game *g;
	struct ck_move *out, m;
	int n, all, most, foe, last;        /* last: the crowning row */
} Q;

int ck_same_move(const struct ck_move *a, const struct ck_move *b)
{
	if (a->from != b->from || a->to != b->to || a->n != b->n) return 0;
	for (int i = 0; i < a->n; i++) {
		int k = 0;
		while (k < b->n && b->cap[k] != a->cap[i]) k++;
		if (k == b->n) return 0;
	}
	return 1;
}
static void found(int to, int n, int king)
{
	if (Q.g->rules == CK_INT) {             /* the most */
		if (n < Q.most) return;
		if (n > Q.most) { Q.most = n; Q.n = 0; }
	}
	Q.m.to = (uint8_t)to;
	Q.m.n = (uint8_t)n;
	Q.m.king = (uint8_t)king;
	if (!Q.all && n > 1) for (int i = Q.n - 1; i >= 0 && Q.out[i].from == Q.m.from; i--) if (ck_same_move(&Q.out[i], &Q.m)) return;
	if (Q.n < CK_MOVES) Q.out[Q.n++] = Q.m;
}
static int foe(int p) { return p < 8 && p && p >> 2 == Q.foe; }
static int jumps(int c, int king, int was, int n)       /* the takes on from c; was: a king before the move. 0 none */
{
	uint8_t *b = Q.g->b;
	int any = 0, en = Q.g->rules == CK_EN;
	if (n >= CK_CAP) return 0;
	for (int k = 0; k < 4; k++) {           /* (an English man on the last row: forwards nothing is left) */
		int d = DIR[k], o = c + d;
		if (king && !en) {
			while (!b[o]) o += d;
			if (!foe(b[o]) || b[o + d]) continue;
			any = 1;
			b[o] |= TAKEN;
			Q.m.cap[n] = (uint8_t)o;
			int on = 0;
			for (int l = o + d; !b[l]; l += d) { Q.m.via[n] = (uint8_t)l; on |= jumps(l, 1, was, n + 1); }
			if (!on) for (int l = o + d; !b[l]; l += d) { Q.m.via[n] = (uint8_t)l; found(l, n + 1, !was); }
		} else {
			if (en && !king && (d > 0) == Q.foe) continue;  /* (Q.foe 1: white moves, up) */
			if (!foe(b[o]) || b[o + d]) continue;
			int l = o + d, crown = !king && ROW(l) == Q.last;
			any = 1;
			b[o] |= TAKEN;
			Q.m.cap[n] = (uint8_t)o;
			Q.m.via[n] = (uint8_t)l;
			if (!jumps(l, king || (crown && Q.g->rules == CK_RU), was, n + 1)) found(l, n + 1, !was && (king || crown));
		}
		b[o] &= (uint8_t)~TAKEN;
	}
	return any;
}
int ck_takes(const struct ck_game *g, int side)
{
	const uint8_t *b = g->b;
	int en = g->rules == CK_EN;
	Q.foe = side ^ 1;
	for (const uint8_t *s = cells[g->n == 10]; *s; s++) {
		int p = b[*s];
		if (!p || p >> 2 != side) continue;
		for (int k = 0; k < 4; k++) {
			int d = DIR[k], o = *s + d;
			if ((p & 3) == CK_WK && !en) while (!b[o]) o += d;
			else if (en && (p & 3) == CK_WM && (d > 0) != side) continue;
			if (foe(b[o]) && !b[o + d]) return 1;
		}
	}
	return 0;
}
int ck_legal(struct ck_game *g, struct ck_move *out, int all)
{
	const uint8_t *sq = cells[g->n == 10];
	int en = g->rules == CK_EN;
	Q.g = g;
	Q.out = out;
	Q.n = Q.most = 0;
	Q.all = all;
	Q.foe = g->side ^ 1;
	Q.last = g->side ? g->n - 1 : 0;
	for (const uint8_t *s = sq; *s; s++) {
		int p = g->b[*s];
		if (!p || p >> 2 != g->side) continue;
		g->b[*s] = 0;                   /* it may cross its own square */
		Q.m.from = *s;
		jumps(*s, (p & 3) == CK_WK, (p & 3) == CK_WK, 0);
		g->b[*s] = (uint8_t)p;
	}
	if (Q.n) return Q.n;
	for (const uint8_t *s = sq; *s; s++) {
		int p = g->b[*s], king = (p & 3) == CK_WK;
		if (!p || p >> 2 != g->side) continue;
		for (int k = king ? 0 : g->side * 2, e = king ? 4 : k + 2; k < e; k++)
			for (int t = *s + DIR[k]; !g->b[t] && Q.n < CK_MOVES; t += DIR[k]) {
				struct ck_move *m = &out[Q.n++];
				m->from = *s;
				m->to = (uint8_t)t;
				m->n = 0;
				m->king = !king && ROW(t) == Q.last;
				if (!king || en) break;
			}
	}
	return Q.n;
}
void ck_make(struct ck_game *g, const struct ck_move *m)
{
	struct ck_undo *u = &g->u[g->ply++];
	int p = g->b[m->from], w = p >> 2;
	u->from = m->from; u->to = m->to; u->pc = (uint8_t)p; u->n = m->n;
	u->lo = g->lo; u->hi = g->hi; u->val = g->val;
	u->half = g->half; u->few = g->few; u->cls = g->cls;
	u->kings = 0;
	lift(g, m->from);
	for (int i = 0; i < m->n; i++) {
		int c = u->cap[i] = m->cap[i];
		if ((g->b[c] & 3) == CK_WK) { u->kings |= (uint32_t)1 << i; g->kings[w ^ 1]--; } else g->men[w ^ 1]--;
		lift(g, c);
	}
	if (m->king) { g->men[w]--; g->kings[w]++; }
	put(g, m->to, m->king ? p + 1 : p);
	if (m->n || (p & 3) == CK_WM) g->half = 0; else if (g->half < 255) g->half++;
	int c = klass(g);
	if (c && c == g->cls) { if (g->few < 255) g->few++; } else g->few = 0;
	g->cls = (uint8_t)c;
	turn(g);
}
void ck_unmake(struct ck_game *g)
{
	const struct ck_undo *u = &g->u[--g->ply];
	int w = u->pc >> 2, king = g->b[u->to] != u->pc;
	g->b[u->to] = 0;
	g->b[u->from] = u->pc;
	if (king) { g->men[w]++; g->kings[w]--; }
	for (int i = 0; i < u->n; i++) {
		int k = u->kings >> i & 1;
		g->b[u->cap[i]] = (uint8_t)((k ? CK_WK : CK_WM) | (w ^ 1) << 2);
		if (k) g->kings[w ^ 1]++; else g->men[w ^ 1]++;
	}
	g->side ^= 1;
	g->lo = u->lo; g->hi = u->hi; g->val = u->val;
	g->half = u->half; g->few = u->few; g->cls = u->cls;
}
int ck_state(struct ck_game *g)
{
	static const uint8_t KINGS[3] = { 30, 50, 80 }, FEW[3] = { 0, 32, 10 };
	static struct ck_move l[CK_MOVES];
	if (!ck_legal(g, l, 0)) return g->men[g->side] + g->kings[g->side] ? CK_BLOCKED : CK_TAKEN;
	int same = 0;
	for (int32_t i = g->ply - 2; i >= 0 && i >= g->ply - g->half; i -= 2) same += g->u[i].lo == g->lo && g->u[i].hi == g->hi;
	if (same >= 2) return CK_REP3;
	if (g->half >= KINGS[g->rules]) return CK_KINGS;
	if (g->cls && g->few >= FEW[g->cls]) return CK_FEW;
	return g->ply >= CK_MAX - 80 ? CK_LONG : CK_PLAY;       /* (the search goes on from the last position) */
}

/* ---------------------------------------------------------------- the texts */
int ck_text(struct ck_game *g, const struct ck_move *m, int full, char *o, int size)
{
	static struct ck_move l[CK_MOVES];
	char a[4], b[4];
	if (!full && m->n > 1) {
		int n = ck_legal(g, l, 0);
		for (int i = 0; i < n; i++) if (l[i].from == m->from && l[i].to == m->to && !ck_same_move(&l[i], m)) full = 1;
	}
	ck_name(g, m->from, a);
	if (!m->n || !full) {
		ck_name(g, m->to, b);
		return snprintf(o, (size_t)size, "%s%c%s", a, !m->n ? '-' : g->rules == CK_RU ? ':' : 'x', b);
	}
	int p = snprintf(o, (size_t)size, "%s", a);
	for (int i = 0; i < m->n && p < size; i++) {
		ck_name(g, m->via[i], b);
		p += snprintf(o + p, (size_t)(size - p), "%c%s", g->rules == CK_RU ? ':' : 'x', b);
	}
	return p;
}
int ck_parse(struct ck_game *g, const char *s, struct ck_move *m)
{
	static struct ck_move l[CK_MOVES];
	uint8_t p[CK_CAP + 1];
	int k = 0, c, take = 0, hit = 0;
	while (k <= CK_CAP) {
		if (!(s = square(g, s, &c))) return 0;
		p[k++] = (uint8_t)c;
		if (!*s) break;
		if (*s != '-' && *s != ':' && *s != 'x') return 0;
		take |= *s++ != '-';
	}
	if (*s || k < 2 || (!take && k > 2)) return 0;
	int n = ck_legal(g, l, 1);
	for (int i = 0; i < n; i++) {
		if (l[i].from != p[0] || l[i].to != p[k - 1] || (l[i].n != 0) != take) continue;
		int at = 1;
		for (int j = 0; j < l[i].n && at < k; j++) if (l[i].via[j] == p[at]) at++;
		if (take && at < k) continue;
		if (take && k - 1 == l[i].n) { *m = l[i]; return 1; }       /* each jump named */
		if (hit && !ck_same_move(m, &l[i])) hit = 2;
		if (!hit) { hit = 1; *m = l[i]; }
	}
	return hit == 1;
}
