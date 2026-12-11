/* Б1.8 «Сапёр»: the game (minecore.h). No multiplies by a variable in the inner loops: the 68000 has no 32-bit ones. */
#include <stdio.h>
#include <string.h>
#include "minecore.h"

int mc_mines_max(int cols, int rows) { return (cols - 1) * (rows - 1); }

void mc_level(int level, int *cols, int *rows, int *n)
{
	static const uint8_t L[3][3] = { { 9, 9, 10 }, { 16, 16, 40 }, { 30, 16, 99 } };
	if (level < 0 || level > MC_HARD) level = MC_EASY;
	*cols = L[level][0]; *rows = L[level][1]; *n = L[level][2];
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void mc_new(struct mines *m, int cols, int rows, int n, uint32_t seed)
{
	memset(m, 0, sizeof *m);
	m->cols = clampi(cols, MC_COLS_MIN, MC_COLS_MAX);
	m->rows = clampi(rows, MC_ROWS_MIN, MC_ROWS_MAX);
	m->n = clampi(n, MC_MINES_MIN, mc_mines_max(m->cols, m->rows));
	m->seed = seed ? seed : 0x2545F491u;
	m->hit = -1;
	m->state = MC_READY;
}

static uint32_t rnd(struct mines *m)
{
	uint32_t x = m->seed;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	return m->seed = x;
}
static uint32_t below(struct mines *m, uint32_t k)    /* 0 .. k-1 without a divide: the top bits scaled */
{
	return (uint32_t)(((uint64_t)(rnd(m) >> 8) * k) >> 24);
}

static int near(int c, int r, int c0, int r0) { return c >= c0 - 1 && c <= c0 + 1 && r >= r0 - 1 && r <= r0 + 1; }

static void lay(struct mines *m, int c0, int r0)
{
	static int16_t free_[MC_CELLS];          /* the 3 x 3 around the first cell kept free: n <= (cols-1)(rows-1) leaves 17 */
	int nf = 0, i = 0;
	for (int r = 0; r < m->rows; r++)
		for (int c = 0; c < m->cols; c++, i++)
			if (!near(c, r, c0, r0)) free_[nf++] = (int16_t)i;
	for (int k = 0; k < m->n && nf > 0; k++) {     /* a partial shuffle: each pick out of the rest */
		int j = (int)below(m, (uint32_t)nf);
		m->cell[free_[j]] |= MC_MINE;
		free_[j] = free_[--nf];
	}
	i = 0;
	for (int r = 0; r < m->rows; r++)
		for (int c = 0; c < m->cols; c++, i++) {
			int k = 0;
			for (int dr = -1; dr <= 1; dr++)
				for (int dc = -1; dc <= 1; dc++) {
					int cc = c + dc, rr = r + dr;
					if ((dc || dr) && cc >= 0 && cc < m->cols && rr >= 0 && rr < m->rows && (m->cell[i + dr * m->cols + dc] & MC_MINE)) k++;
				}
			m->cell[i] = (uint8_t)((m->cell[i] & ~MC_NUM) | k);
		}
}

static void won_check(struct mines *m)
{
	if (m->state != MC_PLAY || m->opened != m->cols * m->rows - m->n) return;
	m->state = MC_WON;
	for (int i = 0; i < m->cols * m->rows; i++)     /* the mines flagged */
		if ((m->cell[i] & MC_MINE) && !(m->cell[i] & MC_FLAG)) { m->cell[i] |= MC_FLAG; m->flags++; }
}

static int open1(struct mines *m, int c0, int r0)     /* a closed, unflagged cell opened; zeros: their area */
{
	static int16_t st[MC_CELLS];
	int sp = 0, got = 0, cols = m->cols;
	int i0 = r0 * cols + c0;
	if (m->cell[i0] & (MC_OPEN | MC_FLAG)) return 0;
	if (m->cell[i0] & MC_MINE) {
		m->cell[i0] |= MC_OPEN;
		m->state = MC_LOST;
		m->hit = i0;
		return 1;
	}
	m->cell[i0] |= MC_OPEN;
	got++;
	if ((m->cell[i0] & MC_NUM) == 0) st[sp++] = (int16_t)i0;
	while (sp > 0) {
		int i = st[--sp], r = i / cols, c = i - r * cols;
		for (int dr = -1; dr <= 1; dr++)
			for (int dc = -1; dc <= 1; dc++) {
				int cc = c + dc, rr = r + dr;
				if (cc < 0 || cc >= cols || rr < 0 || rr >= m->rows) continue;
				int j = i + dr * cols + dc;
				if (m->cell[j] & (MC_OPEN | MC_FLAG)) continue;   /* a zero's neighbours: no mines */
				m->cell[j] |= MC_OPEN;
				got++;
				if ((m->cell[j] & MC_NUM) == 0) st[sp++] = (int16_t)j;
			}
	}
	m->opened += got;
	return got;
}

int mc_open(struct mines *m, int c, int r)
{
	if (c < 0 || c >= m->cols || r < 0 || r >= m->rows || m->state == MC_LOST || m->state == MC_WON) return 0;
	if (m->cell[r * m->cols + c] & (MC_OPEN | MC_FLAG)) return 0;
	if (m->state == MC_READY) { lay(m, c, r); m->state = MC_PLAY; }
	int got = open1(m, c, r);
	won_check(m);
	return got;
}

int mc_flag(struct mines *m, int c, int r)
{
	if (c < 0 || c >= m->cols || r < 0 || r >= m->rows || m->state == MC_LOST || m->state == MC_WON) return 0;
	uint8_t *p = &m->cell[r * m->cols + c];
	if (*p & MC_OPEN) return 0;
	*p ^= MC_FLAG;
	m->flags += (*p & MC_FLAG) ? 1 : -1;
	return 1;
}

int mc_chord(struct mines *m, int c, int r)
{
	if (c < 0 || c >= m->cols || r < 0 || r >= m->rows || m->state != MC_PLAY) return 0;
	int i = r * m->cols + c, v = m->cell[i];
	if (!(v & MC_OPEN) || !(v & MC_NUM)) return 0;
	int fl = 0;
	for (int dr = -1; dr <= 1; dr++)
		for (int dc = -1; dc <= 1; dc++) {
			int cc = c + dc, rr = r + dr;
			if ((dc || dr) && cc >= 0 && cc < m->cols && rr >= 0 && rr < m->rows && (m->cell[i + dr * m->cols + dc] & MC_FLAG)) fl++;
		}
	if (fl != (v & MC_NUM)) return 0;
	int got = 0;
	for (int dr = -1; dr <= 1; dr++)
		for (int dc = -1; dc <= 1; dc++) {
			int cc = c + dc, rr = r + dr;
			if (!(dc || dr) || cc < 0 || cc >= m->cols || rr < 0 || rr >= m->rows) continue;
			got += open1(m, cc, rr);
		}
	won_check(m);
	return got;
}

int mc_left(const struct mines *m) { return m->n - m->flags; }

void mc_best_clear(struct mc_best *b)
{
	for (int k = 0; k < MC_LEVELS; k++) { b->secs[k] = 0; b->day[k] = 0; }
	b->cols = b->rows = b->n = 0;
}

int mc_best_line(struct mc_best *b, const char *ln)
{
	int k;
	long s, d;
	int c = 0, r = 0, n = 0, got = sscanf(ln, "mines.best%d = %ld %ld %d %d %d", &k, &s, &d, &c, &r, &n);
	if (got < 3 || k < 0 || k >= MC_LEVELS || s <= 0 || s > 5999) return 0;
	if (k == MC_CUSTOM) {                   /* its size: within the limits, else not a record */
		struct mines t;
		mc_new(&t, c, r, n, 1);
		if (got != 6 || t.cols != c || t.rows != r || t.n != n) return 0;
		b->cols = (int16_t)c; b->rows = (int16_t)r; b->n = (int16_t)n;
	}
	b->secs[k] = (int32_t)s;
	b->day[k] = (int32_t)d;
	return 1;
}

int mc_best_put(struct mc_best *b, int level, int32_t secs, int32_t day, const struct mines *m)
{
	if (level < 0 || level >= MC_LEVELS || secs <= 0) return 0;
	int other = level == MC_CUSTOM && (b->cols != m->cols || b->rows != m->rows || b->n != m->n);
	if (b->secs[level] && b->secs[level] <= secs && !other) return 0;
	if (level == MC_CUSTOM) { b->cols = (int16_t)m->cols; b->rows = (int16_t)m->rows; b->n = (int16_t)m->n; }
	b->secs[level] = secs;
	b->day[level] = day;
	return 1;
}

int mc_time(char *out, int size, int32_t secs)
{
	if (secs < 0) secs = 0;
	if (secs > 5999) secs = 5999;
	return snprintf(out, (size_t)size, "%d:%02d", (int)(secs / 60), (int)(secs % 60));
}

int32_t mc_day(int64_t s)
{
	int64_t d = s / 86400;
	if (s % 86400 < 0) d--;
	d += 719468;                            /* days from 0000-03-01 (H. Hinnant's civil_from_days) */
	int64_t era = (d >= 0 ? d : d - 146096) / 146097;
	int64_t doe = d - era * 146097;
	int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	int64_t mp = (5 * doy + 2) / 153;
	int64_t day = doy - (153 * mp + 2) / 5 + 1, mon = mp < 10 ? mp + 3 : mp - 9;
	return (int32_t)((yoe + era * 400 + (mon <= 2)) * 10000 + mon * 100 + day);
}
