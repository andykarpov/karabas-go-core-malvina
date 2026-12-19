/* Malvina OS (О21.2): «Морской бой» without the screen (shipcore.h). Built on the PC too (tests/o21ships). */
#include <string.h>
#include "shipcore.h"

const int sh_len[SH_SHIPS] = { 4, 3, 3, 2, 2, 2, 1, 1, 1, 1 };

/* ---------------------------------------------------------------- the random numbers (xorshift32) */
void sh_rand_seed(uint32_t *rng, uint32_t seed) { *rng = seed ? seed : 0x2545F491u; }
uint32_t sh_rand(uint32_t *rng)
{
	uint32_t x = *rng;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return *rng = x;
}
static int rnd(uint32_t *rng, int n) { return n > 0 ? (int)(sh_rand(rng) % (uint32_t)n) : 0; }

/* ---------------------------------------------------------------- the fleet */
void sh_fleet_clear(struct sh_fleet *f) { memset(f, 0, sizeof *f); }

static int ship_cell(const struct sh_ship *s, int i)   /* cell i of a ship */
{
	return (s->r + (s->v ? i : 0)) * SH_N + s->c + (s->v ? 0 : i);
}
int sh_ship_at(const struct sh_fleet *f, int cell)
{
	for (int k = 0; k < SH_SHIPS; k++) {
		const struct sh_ship *s = &f->s[k];
		if (!s->on) continue;
		for (int i = 0; i < sh_len[k]; i++) if (ship_cell(s, i) == cell) return k;
	}
	return -1;
}
int sh_fits(const struct sh_fleet *f, int k, int c, int r, int v, int rules)
{
	int len = sh_len[k];
	if (c < 0 || r < 0 || (v ? r + len : c + len) > SH_N || (v ? c : r) >= SH_N) return 0;
	for (int i = 0; i < len; i++) {
		int cc = c + (v ? 0 : i), rr = r + (v ? i : 0);
		for (int dr = -1; dr <= 1; dr++)
			for (int dc = -1; dc <= 1; dc++) {
				int nc = cc + dc, nr = rr + dr;
				if (nc < 0 || nr < 0 || nc >= SH_N || nr >= SH_N) continue;
				if ((rules & SH_CORNERS) && dc && dr) continue;     /* the corners may touch */
				int o = sh_ship_at(f, nr * SH_N + nc);
				if (o >= 0 && o != k) return 0;
			}
	}
	return 1;
}
int sh_valid(const struct sh_fleet *f, int rules)
{
	for (int k = 0; k < SH_SHIPS; k++) {
		const struct sh_ship *s = &f->s[k];
		if (!s->on || (sh_len[k] == 1 && s->v) || !sh_fits(f, k, s->c, s->r, s->v, rules)) return 0;
	}
	return 1;
}
int sh_random(struct sh_fleet *f, int rules, uint32_t *rng)
{
	static int16_t opt[2 * SH_CELLS];
	for (int tries = 0; tries < 200; tries++) {
		sh_fleet_clear(f);
		int k = 0;
		for (; k < SH_SHIPS; k++) {
			int n = 0;
			for (int v = 0; v < (sh_len[k] > 1 ? 2 : 1); v++)
				for (int cell = 0; cell < SH_CELLS; cell++)
					if (sh_fits(f, k, cell % SH_N, cell / SH_N, v, rules)) opt[n++] = (int16_t)(cell | v << 8);
			if (!n) break;
			int o = opt[rnd(rng, n)];
			f->s[k] = (struct sh_ship){ (int8_t)((o & 0xFF) % SH_N), (int8_t)((o & 0xFF) / SH_N), (int8_t)(o >> 8), 1 };
		}
		if (k == SH_SHIPS) return 1;
	}
	sh_fleet_clear(f);
	return 0;
}
void sh_fleet_text(const struct sh_fleet *f, char out[SH_FLEETTXT])
{
	int n = 0;
	for (int k = 0; k < SH_SHIPS; k++) {
		if (k) out[n++] = '.';
		out[n++] = (char)('0' + f->s[k].c);
		out[n++] = (char)('0' + f->s[k].r);
		out[n++] = f->s[k].v ? 'v' : 'h';
	}
	out[n] = 0;
}
int sh_fleet_parse(struct sh_fleet *f, const char *t, int n)
{
	if (n != SH_SHIPS * 4 - 1) return 0;
	sh_fleet_clear(f);
	for (int k = 0; k < SH_SHIPS; k++) {
		const char *p = t + 4 * k;
		if ((k && p[-1] != '.') || p[0] < '0' || p[0] > '9' || p[1] < '0' || p[1] > '9' || (p[2] != 'h' && p[2] != 'v')) return 0;
		f->s[k] = (struct sh_ship){ (int8_t)(p[0] - '0'), (int8_t)(p[1] - '0'), (int8_t)(p[2] == 'v'), 1 };
	}
	return 1;
}
void sh_note(char out[SH_NOTE], const struct sh_fleet *f, const char *salt)
{
	char ft[SH_FLEETTXT];
	sh_fleet_text(f, ft);
	int n = 0;
	memcpy(out, "ships1 ", 7);
	n = 7;
	memcpy(out + n, ft, strlen(ft));
	n += (int)strlen(ft);
	out[n++] = ' ';
	for (int i = 0; i < SH_SALT && salt[i]; i++) out[n++] = salt[i];
	out[n] = 0;
}
void sh_hash(char out[65], const struct sh_fleet *f, const char *salt)
{
	static const char hx[] = "0123456789abcdef";
	char note[SH_NOTE];
	uint8_t d[32];
	sh_note(note, f, salt);
	sh_sha256(note, (uint32_t)strlen(note), d);
	for (int i = 0; i < 32; i++) { out[2 * i] = hx[d[i] >> 4]; out[2 * i + 1] = hx[d[i] & 15]; }
	out[64] = 0;
}

/* ---------------------------------------------------------------- a game */
void sh_new(struct sh_game *g, int rules, int me)
{
	memset(g, 0, sizeof *g);
	g->rules = rules & (SH_CORNERS | SH_AGAIN);
	g->me = me;
	g->pend = g->last_res = g->last_cell = g->winner = -1;
}
int sh_start(struct sh_game *g)
{
	if (g->state != SH_PLACE) return 0;
	if (g->me < 0) {                    /* here: both fleets */
		if (!sh_valid(&g->fleet[0], g->rules) || !sh_valid(&g->fleet[1], g->rules)) return 0;
		g->known[0] = g->known[1] = 1;
		g->state = SH_PLAY;
		g->turn = 0;
		return 1;
	}
	if (!sh_valid(&g->fleet[g->me], g->rules)) return 0;   /* over the net: mine; play once both hashes are in */
	g->known[g->me] = 1;
	return 1;
}
int sh_result(const struct sh_fleet *f, const uint8_t *hurt, int cell)
{
	int k = sh_ship_at(f, cell);
	if (k < 0) return SH_R_MISS;
	for (int i = 0; i < sh_len[k]; i++) {
		int c = ship_cell(&f->s[k], i);
		if (c != cell && !hurt[c]) return SH_R_HIT;
	}
	return SH_R_KILL;
}
int sh_left(const struct sh_game *g, int side, int len)
{
	int n = 0;
	for (int k = 0; k < SH_SHIPS; k++) n += sh_len[k] == len;
	return len >= 1 && len <= 4 ? n - g->klen[side][len] : 0;
}

/* the hit cells joined to cell in sea s (orthogonally): their count, the cells in g[]; 0 not in a line */
static int group(const uint8_t *s, int cell, int16_t *gr)
{
	int n = 0;
	gr[n++] = (int16_t)cell;
	for (int i = 0; i < n && n < SH_CELLS; i++) {
		int c = gr[i] % SH_N, r = gr[i] / SH_N;
		static const int dc[4] = { 1, -1, 0, 0 }, dr[4] = { 0, 0, 1, -1 };
		for (int d = 0; d < 4; d++) {
			int nc = c + dc[d], nr = r + dr[d], x = nr * SH_N + nc;
			if (nc < 0 || nr < 0 || nc >= SH_N || nr >= SH_N || s[x] != SH_HIT) continue;
			int seen = 0;
			for (int j = 0; j < n; j++) seen |= gr[j] == x;
			if (!seen) gr[n++] = (int16_t)x;
		}
	}
	int row = 1, col = 1;
	for (int i = 1; i < n; i++) { row &= gr[i] / SH_N == gr[0] / SH_N; col &= gr[i] % SH_N == gr[0] % SH_N; }
	return row || col ? n : 0;
}
static void around(uint8_t *s, const int16_t *gr, int n, int rules)  /* the cells about a killed ship: no ship there */
{
	for (int i = 0; i < n; i++) {
		int c = gr[i] % SH_N, r = gr[i] / SH_N;
		for (int dr = -1; dr <= 1; dr++)
			for (int dc = -1; dc <= 1; dc++) {
				int nc = c + dc, nr = r + dr;
				if (nc < 0 || nr < 0 || nc >= SH_N || nr >= SH_N || ((rules & SH_CORNERS) && dc && dr)) continue;
				if (s[nr * SH_N + nc] == SH_UNK) s[nr * SH_N + nc] = SH_AUTO;
			}
	}
}

/* the fleet of side s against its hash and every answer it gave: SH_V_OK / SH_V_CHEAT */
static int verify(const struct sh_game *g, int s)
{
	if (!sh_valid(&g->fleet[s], g->rules)) return SH_V_CHEAT;
	if (g->me >= 0) {
		char h[65];
		sh_hash(h, &g->fleet[s], g->salt[s]);
		if (strcmp(h, g->hash[s])) return SH_V_CHEAT;
	}
	uint8_t hurt[SH_CELLS];
	memset(hurt, 0, sizeof hurt);
	int o = 1 - s;
	for (int i = 0; i < g->nshots[o]; i++) {
		int cell = g->shot_at[o][i];
		if (g->res_of[o][i] < 0) break;             /* not answered */
		if (sh_result(&g->fleet[s], hurt, cell) != g->res_of[o][i]) return SH_V_CHEAT;
		hurt[cell] = 1;
	}
	return SH_V_OK;
}

static int num(const char *t, int n, int *at)   /* one digit 0..9 after a space */
{
	if (*at + 1 >= n || t[*at] != ' ' || t[*at + 1] < '0' || t[*at + 1] > '9') return -1;
	*at += 2;
	return t[*at - 1] - '0';
}
static int hexword(const char *t, int n, int at, int len)   /* len lowercase hex digits from at, then the end */
{
	if (at + len != n) return 0;
	for (int i = at; i < n; i++) if (!((t[i] >= '0' && t[i] <= '9') || (t[i] >= 'a' && t[i] <= 'f'))) return 0;
	return 1;
}
static int is(const char *t, int n, const char *w)
{
	int l = (int)strlen(w);
	return n >= l && !memcmp(t, w, (size_t)l) && (n == l || t[l] == ' ');
}
/* " <fleet> <salt>" at t[at..n): the fleet of side s opened; 0 not that */
static int opening(struct sh_game *g, int s, const char *t, int n, int at)
{
	if (at >= n || t[at] != ' ' || n - at != 1 + (SH_SHIPS * 4 - 1) + 1 + SH_SALT) return 0;
	struct sh_fleet f;
	if (!sh_fleet_parse(&f, t + at + 1, SH_SHIPS * 4 - 1)) return 0;
	at += 1 + SH_SHIPS * 4 - 1;
	if (t[at] != ' ' || !hexword(t, n, at + 1, SH_SALT)) return 0;
	if (g->known[s] && (g->me == s || g->me < 0) && memcmp(&f, &g->fleet[s], sizeof f)) return 0;   /* mine: as I placed it */
	g->fleet[s] = f;
	g->known[s] = 1;
	memcpy(g->salt[s], t + at + 1, SH_SALT);
	g->salt[s][SH_SALT] = 0;
	g->opened[s] = 1;
	g->check[s] = verify(g, s);
	return 1;
}

static int fail(struct sh_game *g, int side, int e)
{
	if (g->me < 0 || side != g->me) g->bad = e;     /* the opponent's: the game broken (mine: only refused) */
	return e;
}

int sh_move(struct sh_game *g, int side, const char *t, int n)
{
	if (side != 0 && side != 1) return fail(g, side, SH_E_SIDE);
	if (n <= 0 || n > 200) return fail(g, side, SH_E_TEXT);
	if (g->bad) return g->bad;
	int o = 1 - side, at;
	if (is(t, n, "timeout")) {              /* the server's: side did not move for 7 days */
		if (n != 7 || g->state == SH_END) return fail(g, side, SH_E_OVER);
		g->state = SH_END;
		g->how = 2;
		g->winner = g->moves ? o : -1;
		g->moves++;
		return SH_OK;
	}
	if (is(t, n, "resign")) {
		if (n != 6 || g->state == SH_END) return fail(g, side, SH_E_OVER);
		g->state = SH_END;
		g->how = 1;
		g->winner = o;
		g->moves++;
		return SH_OK;
	}
	if (is(t, n, "open")) {                 /* the winner's fleet, after the loser's */
		if (g->state != SH_END || g->how != 0 || side != g->winner || g->opened[side] || g->me < 0) return fail(g, side, SH_E_OPEN);
		if (!opening(g, side, t, n, 4)) return fail(g, side, SH_E_OPEN);
		g->moves++;
		return SH_OK;
	}
	if (g->state == SH_END) return fail(g, side, SH_E_OVER);
	if (is(t, n, "hash")) {
		if (g->me < 0 || g->state != SH_PLACE || g->hash[side][0]) return fail(g, side, SH_E_HASH);
		if (!hexword(t, n, 5, 64) || t[4] != ' ') return fail(g, side, SH_E_HASH);
		if (side == g->me) {                /* mine: my fleet's */
			char h[65];
			sh_hash(h, &g->fleet[side], g->salt[side]);
			if (!g->known[side] || memcmp(h, t + 5, 64)) return fail(g, side, SH_E_HASH);
		}
		memcpy(g->hash[side], t + 5, 64);
		g->hash[side][64] = 0;
		if (g->hash[o][0]) { g->state = SH_PLAY; g->turn = 0; }
		g->moves++;
		return SH_OK;
	}
	if (g->state != SH_PLAY) return fail(g, side, SH_E_TURN);
	if (is(t, n, "shot")) {
		at = 4;
		int c = num(t, n, &at), r = num(t, n, &at);
		if (c < 0 || r < 0 || at != n) return fail(g, side, SH_E_TEXT);
		if (g->pend >= 0 || side != g->turn) return fail(g, side, SH_E_TURN);
		int cell = r * SH_N + c;
		if (g->sea[side][cell] != SH_UNK) return fail(g, side, SH_E_CELL);
		g->pend = cell;
		g->shot_at[side][g->nshots[side]] = (int16_t)cell;
		g->res_of[side][g->nshots[side]] = -1;
		g->nshots[side]++;
		g->moves++;
		return SH_OK;
	}
	if (is(t, n, "res")) {                  /* side answers the other's shot */
		if (g->pend < 0 || side != 1 - g->turn) return fail(g, side, SH_E_TURN);
		if (n < 5 || t[3] != ' ') return fail(g, side, SH_E_TEXT);
		int res = t[4] == 'm' ? SH_R_MISS : t[4] == 'h' ? SH_R_HIT : t[4] == 'k' ? SH_R_KILL : -1;
		if (res < 0) return fail(g, side, SH_E_TEXT);
		int sh = g->turn, cell = g->pend;
		if (g->known[side] && !g->opened[side] && sh_result(&g->fleet[side], g->hurt[side], cell) != res) return fail(g, side, SH_E_CELL);
		uint8_t *s = g->sea[sh];
		int16_t gr[SH_CELLS];
		int len = 0;
		if (res != SH_R_MISS) {
			s[cell] = SH_HIT;
			len = group(s, cell, gr);
			if (!len || len > 4 || (res == SH_R_HIT && len == 4) || (res == SH_R_KILL && sh_left(g, sh, len) < 1)) {
				s[cell] = SH_UNK;
				return fail(g, side, SH_E_CELL);
			}
		}
		int last = res == SH_R_KILL && g->killed[sh] + 1 == SH_SHIPS;
		if (n > 5) {                        /* " open <fleet> <salt>": the last ship only, over the net */
			if (!last || g->me < 0 || !is(t + 4, n - 4, "k open")) { if (res != SH_R_MISS) s[cell] = SH_UNK; return fail(g, side, SH_E_OPEN); }
		} else if (last && g->me >= 0) { s[cell] = SH_UNK; return fail(g, side, SH_E_OPEN); }
		if (res == SH_R_MISS) s[cell] = SH_MISS;
		else if (res == SH_R_KILL) {
			for (int i = 0; i < len; i++) s[gr[i]] = SH_SUNK;
			around(s, gr, len, g->rules);
			g->killed[sh]++;
			g->klen[sh][len]++;
		}
		g->hurt[side][cell] = 1;
		g->res_of[sh][g->nshots[sh] - 1] = (int8_t)res;
		g->last_res = res;
		g->last_cell = cell;
		g->pend = -1;
		g->turn = res != SH_R_MISS && (g->rules & SH_AGAIN) ? sh : side;
		g->moves++;
		if (last) {
			g->state = SH_END;
			g->how = 0;
			g->winner = sh;
			g->turn = sh;
			if (n > 5 && !opening(g, side, t, n, 10)) { g->bad = SH_E_OPEN; return SH_E_OPEN; }
			if (g->me < 0) g->check[0] = g->check[1] = SH_V_OK;
		}
		return SH_OK;
	}
	return fail(g, side, SH_E_TEXT);
}

int sh_mine(struct sh_game *g, const char *note)
{
	int n = (int)strlen(note);
	if (g->me < 0 || n != 7 + SH_SHIPS * 4 - 1 + 1 + SH_SALT || memcmp(note, "ships1 ", 7) || note[7 + SH_SHIPS * 4 - 1] != ' ') return 0;
	if (!hexword(note, n, n - SH_SALT, SH_SALT)) return 0;
	struct sh_fleet f;
	if (!sh_fleet_parse(&f, note + 7, SH_SHIPS * 4 - 1) || !sh_valid(&f, g->rules)) return 0;
	g->fleet[g->me] = f;
	memcpy(g->salt[g->me], note + n - SH_SALT, SH_SALT + 1);
	g->known[g->me] = 1;
	return 1;
}

int sh_owes(const struct sh_game *g, int side)
{
	if (g->bad) return SH_O_NONE;
	if (g->state == SH_PLACE) return g->me >= 0 && side == g->me && g->known[side] && !g->hash[side][0] ? SH_O_HASH : SH_O_NONE;
	if (g->state == SH_END)
		return g->me >= 0 && g->how == 0 && side == g->winner && !g->opened[side] ? SH_O_OPEN : SH_O_NONE;
	if (g->pend >= 0) return side == 1 - g->turn ? SH_O_ANSWER : SH_O_NONE;
	return side == g->turn ? SH_O_SHOOT : SH_O_NONE;
}
static int put_open(const struct sh_game *g, int side, char *out, int size, int at)
{
	char ft[SH_FLEETTXT];
	sh_fleet_text(&g->fleet[side], ft);
	int k = at + 1 + (int)strlen(ft) + 1 + SH_SALT;
	if (k >= size) return 0;
	out[at++] = ' ';
	memcpy(out + at, ft, strlen(ft));
	at += (int)strlen(ft);
	out[at++] = ' ';
	memcpy(out + at, g->salt[side], SH_SALT);
	out[k] = 0;
	return k;
}
int sh_reply(const struct sh_game *g, int side, char *out, int size)
{
	if (size < 80) return 0;
	switch (sh_owes(g, side)) {
	case SH_O_HASH:
		memcpy(out, "hash ", 5);
		sh_hash(out + 5, &g->fleet[side], g->salt[side]);
		return 69;
	case SH_O_OPEN:
		memcpy(out, "open", 4);
		return put_open(g, side, out, size, 4);
	case SH_O_ANSWER: {
		if (!g->known[side]) return 0;
		int res = sh_result(&g->fleet[side], g->hurt[side], g->pend);
		memcpy(out, "res ", 4);
		out[4] = res == SH_R_MISS ? 'm' : res == SH_R_HIT ? 'h' : 'k';
		out[5] = 0;
		if (res == SH_R_KILL && g->killed[g->turn] + 1 == SH_SHIPS && g->me >= 0) {
			memcpy(out + 5, " open", 5);
			return put_open(g, side, out, size, 10);
		}
		return 5;
	}
	}
	return 0;
}
int sh_wire(const struct sh_game *g, int side, const char *t, char w[2], char e[2])
{
	static struct sh_game c;            /* big: not on the stack */
	c = *g;
	int n = (int)strlen(t);
	w[0] = e[0] = w[1] = e[1] = 0;
	if (sh_move(&c, side, t, n) != SH_OK) return 0;
	if (is(t, n, "resign") || is(t, n, "open")) { e[0] = (char)('0' + (is(t, n, "resign") ? 1 - side : side)); return 1; }
	if (c.state == SH_PLACE) w[0] = '-';
	else w[0] = (char)('0' + (c.pend >= 0 ? 1 - c.turn : c.turn));   /* the one to write next */
	return 1;
}

/* ---------------------------------------------------------------- the computer */
static int blocked(const uint8_t *s, int cell, int rules)   /* no ship can be there (by the rules) */
{
	if (s[cell] != SH_UNK) return 1;
	if (rules & SH_CORNERS) return 0;
	int c = cell % SH_N, r = cell / SH_N;   /* no touching: a cell on the corner of a hit is empty */
	for (int dr = -1; dr <= 1; dr += 2)
		for (int dc = -1; dc <= 1; dc += 2) {
			int nc = c + dc, nr = r + dr;
			if (nc >= 0 && nr >= 0 && nc < SH_N && nr < SH_N && (s[nr * SH_N + nc] == SH_HIT || s[nr * SH_N + nc] == SH_SUNK)) return 1;
		}
	return 0;
}
int sh_ai(const struct sh_game *g, int side, int level, uint32_t *rng)
{
	const uint8_t *s = g->sea[side];
	static int16_t opt[SH_CELLS];
	static int32_t w[SH_CELLS];
	int n = 0, hits = 0;
	for (int i = 0; i < SH_CELLS; i++) hits += s[i] == SH_HIT;
	if (level <= 0 && !(hits && !rnd(rng, 8))) {        /* easy: anywhere (a wounded ship: one time in 8) */
		for (int i = 0; i < SH_CELLS; i++) if (s[i] == SH_UNK) opt[n++] = (int16_t)i;
		return n ? opt[rnd(rng, n)] : -1;
	}
	if (level <= 1 || !hits) {
		if (hits) {                                     /* a wounded ship: along its line, else around */
			for (int i = 0; i < SH_CELLS; i++) {
				if (s[i] != SH_HIT) continue;
				int16_t gr[SH_CELLS];
				int len = group(s, i, gr), row = len > 1 && gr[1] / SH_N == gr[0] / SH_N, col = len > 1 && !row;
				for (int k = 0; k < len; k++) {
					int c = gr[k] % SH_N, r = gr[k] / SH_N;
					static const int dc[4] = { 1, -1, 0, 0 }, dr[4] = { 0, 0, 1, -1 };
					for (int d = 0; d < 4; d++) {
						if ((row && dr[d]) || (col && dc[d])) continue;
						int nc = c + dc[d], nr = r + dr[d];
						if (nc < 0 || nr < 0 || nc >= SH_N || nr >= SH_N || s[nr * SH_N + nc] != SH_UNK) continue;
						if (level >= 1 && blocked(s, nr * SH_N + nc, g->rules)) continue;
						opt[n++] = (int16_t)(nr * SH_N + nc);
					}
				}
				break;
			}
			if (n) return opt[rnd(rng, n)];
		}
		if (level <= 1) {                               /* normal: anywhere a ship may be */
			for (int i = 0; i < SH_CELLS; i++)
				if (!blocked(s, i, g->rules)) opt[n++] = (int16_t)i;
			if (!n) for (int i = 0; i < SH_CELLS; i++) if (s[i] == SH_UNK) opt[n++] = (int16_t)i;
			return n ? opt[rnd(rng, n)] : -1;
		}
	}
	/* strong: how many places of the ships left cover each cell (a wounded ship: only the places through its hits) */
	memset(w, 0, sizeof w);
	for (int len = 1; len <= 4; len++) {
		int left = sh_left(g, side, len);
		if (left <= 0) continue;
		for (int v = 0; v < (len > 1 ? 2 : 1); v++)
			for (int cell = 0; cell < SH_CELLS; cell++) {
				int c = cell % SH_N, r = cell / SH_N, through = 0, ok = 1;
				if ((v ? r + len : c + len) > SH_N) continue;
				for (int i = 0; i < len && ok; i++) {
					int x = cell + (v ? i * SH_N : i);
					if (s[x] == SH_HIT) through++;
					else if (blocked(s, x, g->rules)) ok = 0;
				}
				if (!ok || (hits && !through)) continue;
				for (int i = 0; i < len; i++) {
					int x = cell + (v ? i * SH_N : i);
					if (s[x] == SH_UNK) w[x] += left * (hits ? 1 + 50 * through : 1);
				}
			}
	}
	int32_t best = 0;
	for (int i = 0; i < SH_CELLS; i++) {
		if (s[i] != SH_UNK || w[i] < best || !w[i]) continue;
		if (w[i] > best) { best = w[i]; n = 0; }
		opt[n++] = (int16_t)i;
	}
	if (!n) for (int i = 0; i < SH_CELLS; i++) if (s[i] == SH_UNK) opt[n++] = (int16_t)i;
	return n ? opt[rnd(rng, n)] : -1;
}

/* ---------------------------------------------------------------- SHA-256 (FIPS 180-4) */
static const uint32_t K256[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
#define ROR(x, n) ((x) >> (n) | (x) << (32 - (n)))
static void block(uint32_t *h, const uint8_t *p)
{
	uint32_t m[64], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7];
	for (int i = 0; i < 16; i++) m[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
	for (int i = 16; i < 64; i++) {
		uint32_t s0 = ROR(m[i - 15], 7) ^ ROR(m[i - 15], 18) ^ (m[i - 15] >> 3);
		uint32_t s1 = ROR(m[i - 2], 17) ^ ROR(m[i - 2], 19) ^ (m[i - 2] >> 10);
		m[i] = m[i - 16] + s0 + m[i - 7] + s1;
	}
	for (int i = 0; i < 64; i++) {
		uint32_t t1 = k + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K256[i] + m[i];
		uint32_t t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
		k = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
	}
	h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += k;
}
void sh_sha256(const void *data, uint32_t n, uint8_t out[32])
{
	uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
	const uint8_t *p = data;
	uint8_t b[64];
	uint32_t i = 0;
	for (; i + 64 <= n; i += 64) block(h, p + i);
	uint32_t r = n - i;
	memset(b, 0, sizeof b);
	memcpy(b, p + i, r);
	b[r] = 0x80;
	if (r >= 56) { block(h, b); memset(b, 0, sizeof b); }
	uint64_t bits = (uint64_t)n * 8;
	for (int k = 0; k < 8; k++) b[63 - k] = (uint8_t)(bits >> (8 * k));
	block(h, b);
	for (int k = 0; k < 8; k++) { out[4 * k] = (uint8_t)(h[k] >> 24); out[4 * k + 1] = (uint8_t)(h[k] >> 16); out[4 * k + 2] = (uint8_t)(h[k] >> 8); out[4 * k + 3] = (uint8_t)h[k]; }
}
