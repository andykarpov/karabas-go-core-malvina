/* Б1.8: the Minesweeper's core (apps/mines/minecore.c) on the PC. Exit 1 if any check is wrong. */
#include <stdio.h>
#include <string.h>
#include "minecore.h"
#include "gamecfg.h"

static int n, bad;
static void check(const char *what, long got, long want)
{
	n++;
	int ok = got == want;
	if (!ok) bad++;
	printf("%-70s %8ld %8ld  %s\n", what, got, want, ok ? "ok" : "WRONG");
}

static int mines_in(const struct mines *m)
{
	int k = 0;
	for (int i = 0; i < m->cols * m->rows; i++) k += (m->cell[i] & MC_MINE) != 0;
	return k;
}
static int count_around(const struct mines *m, int c, int r)
{
	int k = 0;
	for (int dr = -1; dr <= 1; dr++)
		for (int dc = -1; dc <= 1; dc++) {
			int cc = c + dc, rr = r + dr;
			if ((dc || dr) && cc >= 0 && cc < m->cols && rr >= 0 && rr < m->rows && (mc_at(m, cc, rr) & MC_MINE)) k++;
		}
	return k;
}
static int numbers_right(const struct mines *m)
{
	for (int r = 0; r < m->rows; r++)
		for (int c = 0; c < m->cols; c++)
			if ((mc_at(m, c, r) & MC_NUM) != count_around(m, c, r)) return 0;
	return 1;
}
/* the reference opening: from (c, r) every safe cell reachable through zeros, by repeated passes */
static int reach_ref(const struct mines *m, int c0, int r0, uint8_t *in)
{
	memset(in, 0, MC_CELLS);
	in[r0 * m->cols + c0] = 1;
	for (int changed = 1; changed;) {
		changed = 0;
		for (int r = 0; r < m->rows; r++)
			for (int c = 0; c < m->cols; c++) {
				if (!in[r * m->cols + c] || (mc_at(m, c, r) & MC_NUM)) continue;
				for (int dr = -1; dr <= 1; dr++)
					for (int dc = -1; dc <= 1; dc++) {
						int cc = c + dc, rr = r + dr;
						if (cc < 0 || cc >= m->cols || rr < 0 || rr >= m->rows || in[rr * m->cols + cc]) continue;
						if (mc_at(m, cc, rr) & MC_MINE) continue;
						in[rr * m->cols + cc] = 1;
						changed = 1;
					}
			}
	}
	int k = 0;
	for (int i = 0; i < m->cols * m->rows; i++) k += in[i];
	return k;
}
static int opened(const struct mines *m)
{
	int k = 0;
	for (int i = 0; i < m->cols * m->rows; i++) k += (m->cell[i] & MC_OPEN) != 0;
	return k;
}

int main(void)
{
	static struct mines m;
	static uint8_t ref[MC_CELLS];
	int c, r, k;

	mc_level(MC_EASY, &c, &r, &k);
	check("Новичок: 9 x 9, 10", c * 10000 + r * 100 + k, 90910);
	mc_level(MC_MEDIUM, &c, &r, &k);
	check("Любитель: 16 x 16, 40", c * 10000 + r * 100 + k, 161640);
	mc_level(MC_HARD, &c, &r, &k);
	check("Профи: 30 x 16, 99", c * 10000 + r * 100 + k, 301699);
	mc_level(7, &c, &r, &k);
	check("a wrong level: Новичок", c * 10000 + r * 100 + k, 90910);
	check("the most mines of 24 x 20: 23 x 19", mc_mines_max(24, 20), 437);

	mc_new(&m, 4, 40, 3, 1);
	check("new: 4 x 40, 3 clamped to 9 x 20, 10", m.cols * 10000 + m.rows * 100 + m.n, 92010);
	mc_new(&m, 30, 20, 9999, 1);
	check("new: 9999 mines of 30 x 20 clamped to 29 x 19", m.n, 551);
	check("  ready, nothing laid", m.state * 1000 + mines_in(&m), MC_READY * 1000);

	/* the first opening: never a mine, its 3 x 3 free (so a zero: an area), the count and the numbers right */
	int safe = 1, zero = 1, count = 1, nums = 1, flood = 1, same = 1;
	for (uint32_t seed = 1; seed <= 300; seed++) {
		int lv = (int)(seed % 3);
		mc_level(lv, &c, &r, &k);
		mc_new(&m, c, r, k, seed * 2654435761u);
		int c0 = (int)(seed * 7 % (uint32_t)c), r0 = (int)(seed * 13 % (uint32_t)r);
		if (seed % 10 == 0) { c0 = 0; r0 = 0; }                 /* corners */
		if (seed % 10 == 1) { c0 = c - 1; r0 = r - 1; }
		int got = mc_open(&m, c0, r0);
		if (m.state != MC_PLAY && m.state != MC_WON) safe = 0;
		if (mc_at(&m, c0, r0) & MC_NUM) zero = 0;
		if (mines_in(&m) != k) count = 0;
		if (!numbers_right(&m)) nums = 0;
		if (got != reach_ref(&m, c0, r0, ref) || got != opened(&m) || m.opened != got) flood = 0;
		for (int i = 0; i < c * r; i++)
			if (!!(m.cell[i] & MC_OPEN) != ref[i]) flood = 0;
		struct mines m2;
		mc_new(&m2, c, r, k, seed * 2654435761u);
		mc_open(&m2, c0, r0);
		if (memcmp(m.cell, m2.cell, sizeof m.cell)) same = 0;
	}
	check("300 fields: the first opening never a mine", safe, 1);
	check("  its 3 x 3 free: a zero", zero, 1);
	check("  exactly n mines", count, 1);
	check("  every number = the mines around", nums, 1);
	check("  the area opened = the reference's (and m.opened)", flood, 1);
	check("  the same seed: the same field", same, 1);
	mc_new(&m, 9, 9, 64, 5);
	mc_open(&m, 4, 4);
	check("a full field (64 of 81): the first cell still safe", m.state != MC_LOST && mines_in(&m) == 64, 1);

	/* a known field: seed 77, Новичок, opened at the middle */
	mc_new(&m, 9, 9, 10, 77);
	mc_open(&m, 4, 4);
	int mc_ = -1, mr_ = -1, nc = -1, nr = -1;               /* a mine and a closed safe number next to the area */
	for (int i = 0; i < 81 && mc_ < 0; i++) if (m.cell[i] & MC_MINE) { mc_ = i % 9; mr_ = i / 9; }
	for (int i = 0; i < 81 && nc < 0; i++)
		if (!(m.cell[i] & (MC_MINE | MC_OPEN))) { nc = i % 9; nr = i / 9; }
	int before = m.opened;
	check("flag a closed cell", mc_flag(&m, nc, nr), 1);
	check("  left 9", mc_left(&m), 9);
	check("  opening a flagged cell: nothing", mc_open(&m, nc, nr), 0);
	check("  flag again: off", mc_flag(&m, nc, nr) * 10 + mc_left(&m), 10 + 10);
	check("a flag on an open cell: no", mc_flag(&m, 4, 4), 0);
	check("opening an open cell: nothing", mc_open(&m, 4, 4) * 1000 + m.opened, before);
	check("open out of the field: nothing", mc_open(&m, -1, 3) + mc_open(&m, 9, 0) + mc_open(&m, 0, 9), 0);

	/* chord: an open number with its mines flagged opens the rest; with too few flags nothing; a wrong flag: lost */
	int ch_c = -1, ch_r = -1;
	for (int i = 0; i < 81 && ch_c < 0; i++) {
		int cc = i % 9, rr = i / 9;
		if (!(m.cell[i] & MC_OPEN) || !(m.cell[i] & MC_NUM)) continue;
		int closed_safe = 0;
		for (int dr = -1; dr <= 1; dr++)
			for (int dc = -1; dc <= 1; dc++) {
				int x = cc + dc, y = rr + dr;
				if (x >= 0 && x < 9 && y >= 0 && y < 9 && !(mc_at(&m, x, y) & (MC_OPEN | MC_MINE))) closed_safe++;
			}
		if (closed_safe) { ch_c = cc; ch_r = rr; }
	}
	check("a number with closed safe cells around found", ch_c >= 0, 1);
	struct mines keep = m;
	check("chord without flags: nothing", mc_chord(&m, ch_c, ch_r), 0);
	for (int dr = -1; dr <= 1; dr++)
		for (int dc = -1; dc <= 1; dc++) {
			int x = ch_c + dc, y = ch_r + dr;
			if (x >= 0 && x < 9 && y >= 0 && y < 9 && (mc_at(&m, x, y) & MC_MINE) && !(mc_at(&m, x, y) & MC_FLAG)) mc_flag(&m, x, y);
		}
	int o0 = m.opened;
	int got = mc_chord(&m, ch_c, ch_r);
	check("chord with its mines flagged: cells opened", got > 0 && m.opened == o0 + got && m.state != MC_LOST, 1);
	int all_open = 1;
	for (int dr = -1; dr <= 1; dr++)
		for (int dc = -1; dc <= 1; dc++) {
			int x = ch_c + dc, y = ch_r + dr;
			if (x >= 0 && x < 9 && y >= 0 && y < 9 && !(mc_at(&m, x, y) & (MC_OPEN | MC_MINE))) all_open = 0;
		}
	check("  all safe cells around open", all_open, 1);
	check("chord on a closed cell: nothing", mc_chord(&m, mc_, mr_), 0);
	{
		struct mines t = keep;                          /* a closed number, its mines flagged: still nothing */
		int qc = -1, qr = -1;
		for (int i = 0; i < 81 && qc < 0; i++)
			if (!(t.cell[i] & (MC_OPEN | MC_MINE)) && (t.cell[i] & MC_NUM)) { qc = i % 9; qr = i / 9; }
		for (int dr = -1; dr <= 1; dr++)
			for (int dc = -1; dc <= 1; dc++) {
				int x = qc + dc, y = qr + dr;
				if (qc >= 0 && x >= 0 && x < 9 && y >= 0 && y < 9 && (mc_at(&t, x, y) & MC_MINE)) mc_flag(&t, x, y);
			}
		int o = t.opened;
		check("chord on a closed number, its mines flagged: nothing", qc >= 0 && mc_chord(&t, qc, qr) == 0 && t.opened == o, 1);
	}

	m = keep;                                               /* a wrong flag: the chord opens a mine */
	int wrong = 0, mine_near = 0;
	for (int dr = -1; dr <= 1; dr++)
		for (int dc = -1; dc <= 1; dc++) {
			int x = ch_c + dc, y = ch_r + dr;
			if (x < 0 || x >= 9 || y < 0 || y >= 9 || (mc_at(&m, x, y) & MC_OPEN)) continue;
			if (mc_at(&m, x, y) & MC_MINE) mine_near++;
		}
	for (int dr = -1; dr <= 1 && wrong < mine_near; dr++)
		for (int dc = -1; dc <= 1 && wrong < mine_near; dc++) {
			int x = ch_c + dc, y = ch_r + dr;
			if (x < 0 || x >= 9 || y < 0 || y >= 9 || (mc_at(&m, x, y) & (MC_OPEN | MC_MINE))) continue;
			mc_flag(&m, x, y);
			wrong++;
		}
	if (wrong == mine_near && mine_near > 0) {
		mc_chord(&m, ch_c, ch_r);
		check("chord with wrong flags: a mine opened, lost", m.state == MC_LOST && (m.cell[m.hit] & MC_MINE), 1);
	} else check("chord with wrong flags: a mine opened, lost (case set up)", 0, 1);
	check("  lost: nothing more opens or flags", mc_open(&m, 0, 0) + mc_flag(&m, 0, 0) + mc_chord(&m, ch_c, ch_r), 0);

	/* a mine opened directly; the win */
	m = keep;
	mc_open(&m, mc_, mr_);
	check("a mine opened: lost, hit = it", m.state == MC_LOST && m.hit == mr_ * 9 + mc_, 1);
	m = keep;
	for (int i = 0; i < 81; i++) if (!(m.cell[i] & MC_MINE)) mc_open(&m, i % 9, i / 9);
	check("every safe cell opened: won", m.state, MC_WON);
	check("  the mines flagged, none left", mc_left(&m) * 100 + m.flags, 10);
	check("  opened = 71", m.opened, 71);
	check("  won: nothing more", mc_open(&m, mc_, mr_) + mc_flag(&m, mc_, mr_), 0);
	mc_new(&m, 9, 9, 10, 3);
	for (int y = 0; y < 9; y++) for (int x = 0; x < 9; x++) mc_flag(&m, x, y);
	check("flags before the first opening: 81, left -71", mc_left(&m), -71);
	check("  opening a flagged cell then: nothing, still ready", mc_open(&m, 4, 4) * 10 + m.state + mines_in(&m), MC_READY);

	/* the records */
	struct mc_best b;
	mc_best_clear(&b);
	check("records: a line read", mc_best_line(&b, "mines.best1 = 151 20261210"), 1);
	check("  its time and day", b.secs[1] == 151 && b.day[1] == 20261210, 1);
	check("  another program's line: no", mc_best_line(&b, "cards.best0 = 10 20261210"), 0);
	check("  a wrong level: no", mc_best_line(&b, "mines.best4 = 10 20261210") + mc_best_line(&b, "mines.best-1 = 10 1"), 0);
	check("  a zero or a huge time: no", mc_best_line(&b, "mines.best0 = 0 20261210") + mc_best_line(&b, "mines.best0 = 6000 1"), 0);
	struct mines s1, s2;
	mc_new(&s1, 16, 16, 40, 1);
	check("  a worse time: kept", mc_best_put(&b, 1, 200, 20261211, &s1) * 1000 + b.secs[1], 151);
	check("  the same time: kept (the older)", mc_best_put(&b, 1, 151, 20261211, &s1) * 100000000 + b.day[1], 20261210);
	check("  a better one: taken", mc_best_put(&b, 1, 98, 20261211, &s1) * 1000 + b.secs[1], 1098);
	mc_new(&s1, 24, 20, 90, 1);
	mc_new(&s2, 24, 20, 91, 1);
	check("  the own size's first: taken with its size", mc_best_put(&b, 3, 400, 20261211, &s1) * 1000000 + b.cols * 10000 + b.rows * 100 + b.n - 90, 1242000);
	check("  the same size, worse: kept", mc_best_put(&b, 3, 401, 20261212, &s1) * 1000 + b.secs[3], 400);
	check("  another size, worse: taken (its size)", mc_best_put(&b, 3, 500, 20261212, &s2) * 1000 + b.n, 1091);
	check("  a wrong level or time: no", mc_best_put(&b, 4, 1, 1, &s1) + mc_best_put(&b, 0, 0, 1, &s1), 0);
	mc_best_clear(&b);
	check("the own size's line read with its size", mc_best_line(&b, "mines.best3 = 362 20261211 24 20 90") * 1000 + b.secs[3], 1362);
	check("  its size", b.cols * 10000 + b.rows * 100 + b.n - 90, 242000);
	check("  without a size, or a size off the limits: no", mc_best_line(&b, "mines.best3 = 300 20261211")
	      + mc_best_line(&b, "mines.best3 = 300 20261211 24 25 90") + mc_best_line(&b, "mines.best3 = 300 20261211 24 20 999"), 0);
	check("  kept as it was", b.secs[3], 362);
	char t[16];
	mc_time(t, sizeof t, 0);
	check("time 0: 0:00", !strcmp(t, "0:00"), 1);
	mc_time(t, sizeof t, 67);
	check("time 67: 1:07", !strcmp(t, "1:07"), 1);
	mc_time(t, sizeof t, 99999);
	check("time 99999: 99:59", !strcmp(t, "99:59"), 1);

	check("day of 0: 19700101", mc_day(0), 19700101);
	check("day of 2026-12-11 18:01:24: 20261211", mc_day(1797012084), 20261211);
	check("day of 2024-02-29 23:59:59: 20240229", mc_day(1709251199), 20240229);
	check("day of -1: 19691231", mc_day(-1), 19691231);
	/* games.cfg (gamecfg.c) */
	char out[200], txt[100];
	k = gc_merge(out, sizeof out, "", "mines.", "mines.level = 1\n");
	check("games.cfg new: the remark, then the own line", !strncmp(out, "# ", 2) && strstr(out, "\nmines.level = 1\n") && k == (int)strlen(out), 1);
	gc_merge(out, sizeof out, "# x\ncards.best0 = 5 1\nmines.level = 0\nmines.sound = 1\nfifteen.n = 4", "mines.", "mines.level = 2\n");
	check("  the other lines kept (the last without its end too), the own replaced",
	      !strcmp(out, "# x\ncards.best0 = 5 1\nfifteen.n = 4\nmines.level = 2\n"), 1);
	k = gc_merge(out, 30, "cards.best0 = 5 1\n", "mines.", "mines.level = 2\nmines.sound = 1\n");
	check("  too long: whole lines left out (29 bytes at most)", !strcmp(out, "cards.best0 = 5 1\n") && k == 18, 1);
	strcpy(txt, "a\n\nbc\nd");
	char *p = txt, *l1 = gc_line(&p), *l2 = gc_line(&p), *l3 = gc_line(&p), *l4 = gc_line(&p), *l5 = gc_line(&p);
	check("gc_line: \"a\", \"\", \"bc\", \"d\", then NULL", !strcmp(l1, "a") && !strcmp(l2, "") && !strcmp(l3, "bc") && l4 && !strcmp(l4, "d") && !l5, 1);
	printf("minehost: %d checks ok, %d wrong\n", n - bad, bad);
	return bad != 0;
}
