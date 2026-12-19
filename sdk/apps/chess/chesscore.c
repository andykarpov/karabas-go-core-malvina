/* Malvina OS (О21.4): chess — the rules (chesscore.h). */
#include <string.h>
#include "chesscore.h"
#include "chessint.h"

struct ch_cell ch_t[15 * 128];
uint8_t ch_att[240];
int8_t ch_step[240];
uint32_t ch_zside[2], ch_zcastle[16][2], ch_zep[8][2];
static uint8_t keep[128];               /* the castling rights a move from / to the square leaves */
static int ready;

static const int8_t STEPS[8] = { 1, -1, 16, -16, 15, 17, -15, -17 };
static const int8_t JUMPS[8] = { 14, 18, 31, 33, -14, -18, -31, -33 };

static uint32_t zseed;
static uint32_t zrand(void)
{
	zseed ^= zseed << 13;
	zseed ^= zseed >> 17;
	zseed ^= zseed << 5;
	return zseed;
}

/* the places' values, centipawns: from rank 1 (the own side) up, files a..d (the board is symmetrical) */
static const int8_t PM[6][8][4] = {     /* the middle game */
	{ { 0, 0, 0, 0 }, { -6, 4, 0, -14 }, { -4, 0, 2, 4 }, { -6, -2, 10, 22 }, { 0, 4, 14, 26 }, { 8, 14, 24, 32 }, { 30, 36, 42, 46 }, { 0, 0, 0, 0 } },
	{ { -44, -24, -18, -14 }, { -24, -14, 0, 4 }, { -16, 4, 14, 14 }, { -10, 6, 16, 22 }, { -6, 12, 22, 28 }, { -10, 10, 24, 28 }, { -22, -8, 8, 12 }, { -50, -24, -14, -10 } },
	{ { -14, -8, -14, -10 }, { 2, 14, 6, 6 }, { 0, 10, 10, 10 }, { -2, 6, 10, 20 }, { -4, 10, 12, 20 }, { -4, 6, 12, 12 }, { -14, -2, -2, -2 }, { -18, -10, -10, -10 } },
	{ { -6, -2, 6, 12 }, { -14, -4, 0, 4 }, { -10, -2, 0, 2 }, { -8, -2, 0, 2 }, { -6, 0, 4, 6 }, { -2, 4, 8, 10 }, { 12, 16, 18, 20 }, { 6, 8, 10, 12 } },
	{ { -14, -8, -4, 4 }, { -8, 0, 4, 4 }, { -4, 2, 2, 0 }, { -4, 0, 0, 2 }, { -2, 0, 4, 8 }, { 0, 4, 10, 12 }, { -8, -12, 8, 10 }, { 0, 4, 8, 10 } },
	{ { 22, 36, 12, -6 }, { 18, 14, -10, -22 }, { -16, -24, -32, -40 }, { -34, -42, -50, -58 }, { -46, -54, -62, -70 }, { -56, -62, -70, -76 }, { -62, -68, -74, -80 }, { -66, -72, -78, -84 } },
};
static const int8_t PE[6][8][4] = {     /* the ending */
	{ { 0, 0, 0, 0 }, { 2, 2, 2, 2 }, { 4, 4, 2, 2 }, { 10, 10, 8, 6 }, { 22, 22, 18, 16 }, { 44, 42, 38, 36 }, { 76, 74, 70, 68 }, { 0, 0, 0, 0 } },
	{ { -40, -26, -18, -14 }, { -24, -14, -8, -2 }, { -16, -4, 4, 10 }, { -12, 2, 12, 16 }, { -12, 4, 14, 18 }, { -16, -2, 8, 10 }, { -26, -12, -6, 0 }, { -46, -28, -18, -14 } },
	{ { -14, -10, -8, -6 }, { -10, -4, 0, 0 }, { -6, 2, 6, 8 }, { -4, 4, 8, 12 }, { -4, 4, 8, 12 }, { -6, 2, 6, 8 }, { -10, -4, 0, 0 }, { -16, -10, -8, -6 } },
	{ { -4, -2, 0, 0 }, { -4, -2, 0, 0 }, { -2, 0, 0, 0 }, { 2, 2, 2, 2 }, { 4, 4, 4, 4 }, { 6, 6, 6, 6 }, { 10, 10, 10, 10 }, { 8, 8, 8, 8 } },
	{ { -26, -20, -14, -10 }, { -18, -10, -4, 2 }, { -10, 0, 8, 12 }, { -6, 8, 18, 26 }, { -4, 12, 24, 32 }, { -8, 8, 18, 24 }, { -12, 2, 8, 14 }, { -14, -6, 0, 4 } },
	{ { -50, -32, -24, -20 }, { -28, -12, -4, 0 }, { -18, 0, 12, 16 }, { -14, 8, 22, 28 }, { -10, 14, 28, 34 }, { -10, 14, 26, 30 }, { -22, 4, 12, 14 }, { -46, -26, -18, -14 } },
};
const int16_t ch_val[7] = { 0, 100, 325, 335, 500, 975, 0 };
static const int16_t VE[7] = { 0, 115, 305, 325, 540, 985, 0 };
static const uint8_t MEN[7] = { 0, 0, 1, 1, 2, 4, 0 };

void ch_init(void)
{
	if (ready) return;
	zseed = 0x9E3779B9u;
	for (int p = CH_P; p <= CH_K; p++)
		for (int s = 0; s < 128; s++) {
			if (s & 0x88) continue;
			int r = s >> 4, f = s & 7, c = f < 4 ? f : 7 - f;
			struct ch_cell *w = &ch_t[p << 7 | s], *b = &ch_t[(p | CH_BLACK) << 7 | (s ^ 0x70)];
			w->mg = (int16_t)(ch_val[p] + PM[p - 1][r][c]);
			w->eg = (int16_t)(VE[p] + PE[p - 1][r][c]);
			b->mg = (int16_t)-w->mg;
			b->eg = (int16_t)-w->eg;
			w->lo = zrand(); w->hi = zrand();
			b->lo = zrand(); b->hi = zrand();
		}
	for (int i = 0; i < 2; i++) ch_zside[i] = zrand();
	for (int i = 1; i < 16; i++) { ch_zcastle[i][0] = zrand(); ch_zcastle[i][1] = zrand(); }
	for (int i = 0; i < 8; i++) { ch_zep[i][0] = zrand(); ch_zep[i][1] = zrand(); }
	for (int i = 0; i < 8; i++) {
		int d = STEPS[i];
		for (int k = 1; k < 8; k++) {
			int x = d * k + 119;
			if (x < 0 || x >= 240) continue;
			ch_att[x] |= (uint8_t)((i < 4 ? A_R : A_B) | (k == 1 ? A_K : 0));
			ch_step[x] = (int8_t)d;
		}
		ch_att[JUMPS[i] + 119] |= A_N;
	}
	ch_att[119 + 15] |= A_WP; ch_att[119 + 17] |= A_WP;
	ch_att[119 - 15] |= A_BP; ch_att[119 - 17] |= A_BP;
	memset(keep, 15, sizeof keep);
	keep[0x04] = 15 & ~3; keep[0x07] = 15 & ~1; keep[0x00] = 15 & ~2;
	keep[0x74] = 15 & ~12; keep[0x77] = 15 & ~4; keep[0x70] = 15 & ~8;
	ready = 1;
}

static const uint8_t REACH[16] = { 0, A_WP, A_N, A_B, A_R, A_B | A_R, A_K, 0, 0, A_BP, A_N, A_B, A_R, A_B | A_R, A_K, 0 };

int ch_attacked(const struct ch_game *g, int sq, int by)
{
	const uint8_t *s = g->sq[by], *e = s + g->n[by];
	const uint8_t *att = ch_att + 119 + sq;
	for (; s < e; s++) {
		int from = *s, p = g->b[from];
		int hit = att[-from] & REACH[p];
		if (!hit) continue;
		if (!(hit & (A_B | A_R))) return 1;
		int d = ch_step[119 + sq - from], q = from + d;
		while (q != sq && !g->b[q]) q += d;
		if (q == sq) return 1;
	}
	return 0;
}
int ch_check(const struct ch_game *g) { return ch_attacked(g, g->sq[g->side][0], g->side ^ 1); }

/* ---------------------------------------------------------------- the pieces on the board */
static inline void hash_piece(struct ch_game *g, const struct ch_cell *c, int p)
{
	g->lo ^= c->lo;
	g->hi ^= c->hi;
	if ((p & 7) == CH_P) g->pk ^= c->lo;
}
static void put(struct ch_game *g, int p, int s)
{
	const struct ch_cell *c = &ch_t[p << 7 | s];
	int w = p >> 3;
	g->b[s] = (uint8_t)p;
	g->slot[s] = g->n[w];
	g->sq[w][g->n[w]++] = (uint8_t)s;
	g->mg = (int16_t)(g->mg + c->mg);
	g->eg = (int16_t)(g->eg + c->eg);
	g->men[w] = (uint8_t)(g->men[w] + MEN[p & 7]);
	hash_piece(g, c, p);
}
static void take(struct ch_game *g, int s)
{
	int p = g->b[s], w = p >> 3;
	const struct ch_cell *c = &ch_t[p << 7 | s];
	int last = g->sq[w][--g->n[w]];     /* the last one into its place (the king, first, is never taken) */
	g->sq[w][g->slot[s]] = (uint8_t)last;
	g->slot[last] = g->slot[s];
	g->b[s] = 0;
	g->mg = (int16_t)(g->mg - c->mg);
	g->eg = (int16_t)(g->eg - c->eg);
	g->men[w] = (uint8_t)(g->men[w] - MEN[p & 7]);
	hash_piece(g, c, p);
}
static void go(struct ch_game *g, int from, int to)
{
	int p = g->b[from];
	const struct ch_cell *a = &ch_t[p << 7 | from], *c = &ch_t[p << 7 | to];
	g->b[from] = 0;
	g->b[to] = (uint8_t)p;
	g->slot[to] = g->slot[from];
	g->sq[p >> 3][g->slot[to]] = (uint8_t)to;
	g->mg = (int16_t)(g->mg + c->mg - a->mg);
	g->eg = (int16_t)(g->eg + c->eg - a->eg);
	hash_piece(g, a, p);
	hash_piece(g, c, p);
}
static void turn(struct ch_game *g)
{
	g->side ^= 1;
	g->lo ^= ch_zside[0];
	g->hi ^= ch_zside[1];
}
static void set_castle(struct ch_game *g, int c)
{
	if (c == g->castle) return;
	g->lo ^= ch_zcastle[g->castle][0] ^ ch_zcastle[c][0];
	g->hi ^= ch_zcastle[g->castle][1] ^ ch_zcastle[c][1];
	g->castle = (uint8_t)c;
}
static void set_ep(struct ch_game *g, int s)
{
	if (g->ep != 0xFF) { g->lo ^= ch_zep[g->ep & 7][0]; g->hi ^= ch_zep[g->ep & 7][1]; }
	g->ep = (uint8_t)s;
	if (s != 0xFF) { g->lo ^= ch_zep[s & 7][0]; g->hi ^= ch_zep[s & 7][1]; }
}
static void save(struct ch_game *g, struct ch_move m, int cap)
{
	struct ch_undo *u = &g->u[g->ply++];
	u->m = m;
	u->cap = (uint8_t)cap;
	u->castle = g->castle;
	u->ep = g->ep;
	u->half = g->half;
	u->lo = g->lo;
	u->hi = g->hi;
}

void ch_make(struct ch_game *g, struct ch_move m)
{
	int p = g->b[m.from], at = m.fl & CH_F_EP ? m.to ^ 0x10 : m.to;
	save(g, m, g->b[at]);
	g->half = (uint8_t)(g->half < 200 ? g->half + 1 : 200);
	if (g->b[at]) { take(g, at); g->half = 0; }
	if (m.prom) { take(g, m.from); put(g, m.prom | (p & 8), m.to); g->half = 0; }
	else {
		go(g, m.from, m.to);
		if ((p & 7) == CH_P) g->half = 0;
		if (m.fl & CH_F_CASTLE) go(g, m.to > m.from ? m.to + 1 : m.to - 2, (m.from + m.to) >> 1);
	}
	set_castle(g, g->castle & keep[m.from] & keep[m.to]);
	int ep = 0xFF;
	if (m.fl & CH_F_DOUBLE) {           /* the passed square counts only when a pawn stands to take there */
		int foe = CH_P | (~p & 8);
		if ((!((m.to + 1) & 0x88) && g->b[m.to + 1] == foe) || (!((m.to - 1) & 0x88) && g->b[m.to - 1] == foe)) ep = (m.from + m.to) >> 1;
	}
	set_ep(g, ep);
	turn(g);
}
void ch_unmake(struct ch_game *g)
{
	const struct ch_undo *u = &g->u[--g->ply];
	struct ch_move m = u->m;
	g->side ^= 1;
	if (m.prom) { take(g, m.to); put(g, CH_P | g->side << 3, m.from); }
	else {
		if (m.fl & CH_F_CASTLE) go(g, (m.from + m.to) >> 1, m.to > m.from ? m.to + 1 : m.to - 2);
		go(g, m.to, m.from);
	}
	if (u->cap) put(g, u->cap, m.fl & CH_F_EP ? m.to ^ 0x10 : m.to);
	g->castle = u->castle;
	g->ep = u->ep;
	g->half = u->half;
	g->lo = u->lo;
	g->hi = u->hi;
}
void ch_null(struct ch_game *g)
{
	save(g, (struct ch_move){ 0, 0, 0, 0 }, 0);
	g->half = 0;                        /* no repetition is looked for across it */
	set_ep(g, 0xFF);
	turn(g);
}
void ch_unnull(struct ch_game *g)
{
	const struct ch_undo *u = &g->u[--g->ply];
	g->side ^= 1;
	g->ep = u->ep;
	g->half = u->half;
	g->lo = u->lo;
	g->hi = u->hi;
}

/* ---------------------------------------------------------------- the moves */
static struct ch_move *pawn_to(struct ch_move *o, int from, int to, int fl)
{
	if (to < 0x10 || to >= 0x70) {
		for (int q = CH_Q; q >= CH_N; q--) *o++ = (struct ch_move){ (uint8_t)from, (uint8_t)to, (uint8_t)q, 0 };
		return o;
	}
	*o++ = (struct ch_move){ (uint8_t)from, (uint8_t)to, 0, (uint8_t)fl };
	return o;
}
/* every move by the pieces' ways; the king may be left in check (ch_ok after ch_make). caps: captures and queens only */
int ch_gen(const struct ch_game *g, struct ch_move *out, int caps)
{
	static const uint8_t FIRST[7] = { 0, 0, 0, 4, 0, 0, 0 }, LAST[7] = { 0, 0, 8, 8, 4, 8, 8 };
	struct ch_move *o = out;
	const uint8_t *b = g->b;
	int me = g->side << 3;
	for (int i = 0; i < g->n[g->side]; i++) {
		int from = g->sq[g->side][i], t = b[from] & 7;
		if (t == CH_P) {
			int d = me ? -16 : 16, to = from + d;
			if (!b[to] && (!caps || to < 0x10 || to >= 0x70)) {
				o = pawn_to(o, from, to, 0);
				if (!caps && (from >> 4) == (me ? 6 : 1) && !b[to + d]) *o++ = (struct ch_move){ (uint8_t)from, (uint8_t)(to + d), 0, CH_F_DOUBLE };
			}
			for (int k = -1; k <= 1; k += 2) {
				int s = to + k;
				if (s & 0x88) continue;
				if (b[s] ? (b[s] & 8) != me : s == g->ep) o = pawn_to(o, from, s, b[s] ? 0 : CH_F_EP);
			}
			continue;
		}
		const int8_t *d = (t == CH_N ? JUMPS : STEPS) + FIRST[t], *e = (t == CH_N ? JUMPS : STEPS) + LAST[t];
		int slide = t >= CH_B && t <= CH_Q;
		for (; d < e; d++) {
			int to = from + *d;
			while (!(to & 0x88)) {
				int x = b[to];
				if (x) {
					if ((x & 8) != me) *o++ = (struct ch_move){ (uint8_t)from, (uint8_t)to, 0, 0 };
					break;
				}
				if (!caps) *o++ = (struct ch_move){ (uint8_t)from, (uint8_t)to, 0, 0 };
				if (!slide) break;
				to += *d;
			}
		}
	}
	if (!caps && g->castle & (me ? 12 : 3)) {
		int k = me ? 0x74 : 0x04, foe = g->side ^ 1, r = me ? g->castle >> 2 : g->castle;
		int sh = r & 1 && !b[k + 1] && !b[k + 2], lg = r & 2 && !b[k - 1] && !b[k - 2] && !b[k - 3];
		if ((sh || lg) && !ch_attacked(g, k, foe)) {
			if (sh && !ch_attacked(g, k + 1, foe)) *o++ = (struct ch_move){ (uint8_t)k, (uint8_t)(k + 2), 0, CH_F_CASTLE };
			if (lg && !ch_attacked(g, k - 1, foe)) *o++ = (struct ch_move){ (uint8_t)k, (uint8_t)(k - 2), 0, CH_F_CASTLE };
		}
	}
	return (int)(o - out);
}
/* after ch_make(m): the mover's king is not in check. was: it was in check before */
int ch_ok(const struct ch_game *g, struct ch_move m, int was)
{
	int me = g->side ^ 1, k = g->sq[me][0];
	if (!was && k != m.to && !(m.fl & CH_F_EP) && !(ch_att[119 + m.from - k] & (A_B | A_R))) return 1;   /* not on a line with it */
	return !ch_attacked(g, k, g->side);
}
int ch_legal(struct ch_game *g, struct ch_move *out)
{
	int n = ch_gen(g, out, 0), k = 0, was = ch_check(g);
	for (int i = 0; i < n; i++) {
		struct ch_move m = out[i];
		ch_make(g, m);
		if (ch_ok(g, m, was)) out[k++] = m;
		ch_unmake(g);
	}
	return k;
}
uint32_t ch_perft(struct ch_game *g, int depth)
{
	struct ch_move l[CH_MOVES];
	uint32_t s = 0;
	int n = ch_gen(g, l, 0), was = ch_check(g);
	for (int i = 0; i < n; i++) {
		ch_make(g, l[i]);
		if (ch_ok(g, l[i], was)) s += depth > 1 ? ch_perft(g, depth - 1) : 1;
		ch_unmake(g);
	}
	return s;
}

/* ---------------------------------------------------------------- positions */
static void clear(struct ch_game *g)
{
	ch_init();
	memset(g, 0, sizeof *g);
	g->ep = 0xFF;
}
int ch_fen(struct ch_game *g, const char *f)
{
	static const char L[] = "?PNBRQK";
	clear(g);
	for (int pass = 0; pass < 2; pass++) {   /* the kings first in their lists */
		const char *p = f;
		int r = 7, c = 0;
		for (; *p && *p != ' '; p++) {
			if (*p == '/') { if (c != 8 || !r) return 0; r--; c = 0; continue; }
			if (*p >= '1' && *p <= '8') { c += *p - '0'; if (c > 8) return 0; continue; }
			int up = *p & ~0x20, t = 1;
			while (t <= CH_K && L[t] != up) t++;
			if (t > CH_K || c > 7) return 0;
			if (t == CH_P && (r == 0 || r == 7)) return 0;
			int w = *p & 0x20 ? 8 : 0;
			if ((t == CH_K) == !pass) {
				if (t == CH_K ? g->n[w >> 3] : g->n[w >> 3] >= 16) return 0;
				put(g, t | w, r << 4 | c);
			}
			c++;
		}
		if (r || c != 8) return 0;
		if (!pass && (!g->n[0] || !g->n[1])) return 0;
		if (!pass) continue;
		while (*p == ' ') p++;
		if (*p == 'b') turn(g);
		else if (*p != 'w') return 0;
		p++;
		while (*p == ' ') p++;
		int cs = 0;
		for (; *p && *p != ' '; p++) cs |= *p == 'K' ? 1 : *p == 'Q' ? 2 : *p == 'k' ? 4 : *p == 'q' ? 8 : 0;
		if (g->b[0x04] != CH_K) cs &= ~3;
		if (g->b[0x74] != (CH_K | 8)) cs &= ~12;
		if (g->b[0x07] != CH_R) cs &= ~1;
		if (g->b[0x00] != CH_R) cs &= ~2;
		if (g->b[0x77] != (CH_R | 8)) cs &= ~4;
		if (g->b[0x70] != (CH_R | 8)) cs &= ~8;
		set_castle(g, cs);
		while (*p == ' ') p++;
		if (p[0] >= 'a' && p[0] <= 'h' && p[1] == (g->side ? '3' : '6')) {
			int s = (p[1] - '1') << 4 | (p[0] - 'a'), at = s ^ 0x10, mine = CH_P | g->side << 3;
			if (g->b[at] == (mine ^ 8) && !g->b[s]
				&& ((!((at + 1) & 0x88) && g->b[at + 1] == mine) || (!((at - 1) & 0x88) && g->b[at - 1] == mine))) set_ep(g, s);
		}
		while (*p && *p != ' ') p++;
		while (*p == ' ') p++;
		int h = 0;
		for (; *p >= '0' && *p <= '9' && h < 100; p++) h = h * 10 + *p - '0';
		g->half = (uint8_t)(h > 100 ? 100 : h);
		while (*p == ' ') p++;
		int mv = 0;
		for (; *p >= '0' && *p <= '9' && mv < 1000; p++) mv = mv * 10 + *p - '0';
		g->first = (mv > 0 ? mv - 1 : 0) * 2 + g->side;
	}
	return !ch_attacked(g, g->sq[g->side ^ 1][0], g->side);   /* the side that moved left no check */
}
void ch_start(struct ch_game *g)
{
	ch_fen(g, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
}

int ch_same(const struct ch_game *g)    /* how many times this position was before in the game */
{
	int n = 0, lim = g->half < g->ply ? g->half : g->ply;
	for (int k = 4; k <= lim; k += 2) {
		const struct ch_undo *u = &g->u[g->ply - k];
		n += u->lo == g->lo && u->hi == g->hi;
	}
	return n;
}
int ch_dead(const struct ch_game *g)    /* no mate is possible: bare kings, one knight or bishop, bishops of one colour */
{
	int n = g->n[0] + g->n[1];
	if (n == 2) return 1;
	if (n > 4 || g->men[0] + g->men[1] > n - 2) return 0;
	int col = -1;
	for (int w = 0; w < 2; w++)
		for (int i = 1; i < g->n[w]; i++) {
			int s = g->sq[w][i], t = g->b[s] & 7;
			if (t != CH_N && t != CH_B) return 0;
			if (n == 3) return 1;
			if (t != CH_B || g->n[w] != 2) return 0;
			int c = ((s >> 4) + s) & 1;
			if (col >= 0 && c != col) return 0;
			col = c;
		}
	return 1;
}
int ch_state(struct ch_game *g)
{
	struct ch_move l[CH_MOVES];
	if (!ch_legal(g, l)) return ch_check(g) ? CH_MATE : CH_STALE;
	if (ch_dead(g)) return CH_MATERIAL;
	if (g->half >= 100) return CH_FIFTY;
	if (ch_same(g) >= 2) return CH_REP3;
	return g->ply >= CH_MAX ? CH_LONG : CH_PLAY;
}

/* ---------------------------------------------------------------- texts */
int ch_text(struct ch_move m, char o[6])
{
	o[0] = (char)('a' + (m.from & 7)); o[1] = (char)('1' + (m.from >> 4));
	o[2] = (char)('a' + (m.to & 7)); o[3] = (char)('1' + (m.to >> 4));
	o[4] = "\0\0nbrq"[m.prom];
	o[5] = 0;
	return m.prom ? 5 : 4;
}
int ch_parse(struct ch_game *g, const char *t, struct ch_move *m)
{
	struct ch_move l[CH_MOVES];
	char s[6];
	int n = ch_legal(g, l);
	for (int i = 0; i < n; i++) {
		ch_text(l[i], s);
		if (!strcmp(s, t)) { *m = l[i]; return 1; }
	}
	return 0;
}
int ch_san(struct ch_game *g, struct ch_move m, const struct ch_names *nm, char *out, int size)
{
	struct ch_move l[CH_MOVES];
	char s[32], *o = s;
	int t = g->b[m.from] & 7, cap = g->b[m.to] || m.fl & CH_F_EP;
#define ADD(x) do { for (const char *q = (x); *q && o < s + 24; ) *o++ = *q++; } while (0)
	if (m.fl & CH_F_CASTLE) ADD(m.to > m.from ? "O-O" : "O-O-O");
	else {
		if (t == CH_P) { if (cap) *o++ = (char)('a' + (m.from & 7)); }
		else {
			int n = ch_legal(g, l), same = 0, file = 0, rank = 0;
			ADD(nm->pc[t]);
			for (int i = 0; i < n; i++)
				if (l[i].to == m.to && l[i].from != m.from && (g->b[l[i].from] & 7) == t) {
					same = 1;
					file |= (l[i].from & 7) == (m.from & 7);
					rank |= (l[i].from >> 4) == (m.from >> 4);
				}
			if (same && (!file || rank)) *o++ = (char)('a' + (m.from & 7));
			if (same && file) *o++ = (char)('1' + (m.from >> 4));
		}
		if (cap) ADD(nm->cap);
		*o++ = (char)('a' + (m.to & 7));
		*o++ = (char)('1' + (m.to >> 4));
		if (m.prom) ADD(nm->pc[m.prom]);
	}
	ch_make(g, m);
	if (ch_check(g)) ADD(ch_legal(g, l) ? nm->check : nm->mate);
	ch_unmake(g);
#undef ADD
	int k = (int)(o - s);
	if (k >= size) k = size - 1;
	memcpy(out, s, (size_t)k);
	out[k] = 0;
	return k;
}
