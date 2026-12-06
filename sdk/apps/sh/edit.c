/* Malvina OS sh (О5.5): the line editor (edit.h). Every change redraws the one row: \r, the prompt, the part of
 * the line that fits, erase to the end, the cursor put back by \r and ESC [ n C - short (a row is at most 100
 * columns), and nothing depends on what the screen showed before. The last column stays empty: a VT100 would
 * wrap there. Keys (as apps/term/term.c sends them):
 *   Left / Right, Ctrl+B / F; Home / End, Ctrl+A / E; Up / Down, Ctrl+P / N (the history); Backspace, Del,
 *   Ctrl+D (Del; on an empty line the end); Ctrl+K / U (to the end / the start), Ctrl+W (the word before);
 *   Ctrl+L (clear the screen); Tab (names: the common part, a second Tab lists them); Enter; Ctrl+C. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "edit.h"

static int cont(char c) { return ((unsigned char)c & 0xC0) == 0x80; }
static int ncols(const char *s, int n) { int k = 0; for (int i = 0; i < n; i++) k += !cont(s[i]); return k; }
static int prompt_cols(const char *s)            /* ESC [ ... (colours) take no column */
{
	int k = 0;
	while (*s) {
		if (*s == 27 && s[1] == '[') {
			s += 2;
			while (*s && !(*s >= 0x40 && *s <= 0x7E)) s++;
			if (*s) s++;
			continue;
		}
		k += !cont(*s++);
	}
	return k;
}
static int byte_of(const char *s, int n, int col)          /* the byte where column col starts (n: none) */
{
	int k = 0;
	for (int i = 0; i < n; i++) {
		if (cont(s[i])) continue;
		if (k++ == col) return i;
	}
	return n;
}

static void put(struct ed *e, const char *s, size_t n)
{
	while (n) {
		if (e->on == sizeof e->obuf) ed_flush(e);
		size_t k = sizeof e->obuf - e->on;
		if (k > n) k = n;
		memcpy(e->obuf + e->on, s, k);
		e->on += k;
		s += k;
		n -= k;
	}
}
static void puts_(struct ed *e, const char *s) { put(e, s, strlen(s)); }
void ed_flush(struct ed *e)
{
	if (e->on && e->out) e->out(e->ctx, e->obuf, e->on);
	e->on = 0;
}

static void redraw(struct ed *e)
{
	int avail = e->cols - e->pcols - 1;
	if (avail < 8) avail = 8;
	int pc = ncols(e->line, e->pos), all = ncols(e->line, e->len);
	if (pc < e->off) e->off = pc;
	if (pc - e->off > avail) e->off = pc - avail;
	if (all - e->off < avail && e->off) e->off = all - avail > 0 ? all - avail : 0;   /* text was deleted: show more */
	if (pc < e->off) e->off = pc;
	int b0 = byte_of(e->line, e->len, e->off), b1 = byte_of(e->line, e->len, e->off + avail);
	puts_(e, "\r");
	puts_(e, e->prompt);
	put(e, e->line + b0, (size_t)(b1 - b0));
	puts_(e, "\033[K\r");
	int c = e->pcols + pc - e->off;
	if (c > 0) {
		char b[16];
		snprintf(b, sizeof b, "\033[%dC", c);
		puts_(e, b);
	}
}

void ed_init(struct ed *e, int cols)
{
	memset(e, 0, sizeof *e);
	e->cols = cols > 0 ? cols : 80;
	e->prompt = "";
}
void ed_free(struct ed *e)
{
	for (int i = 0; i < e->nhist; i++) free(e->hist[i]);
	free(e->saved);
	e->nhist = 0;
	e->saved = 0;
}
void ed_start(struct ed *e, const char *prompt)
{
	e->prompt = prompt;
	e->pcols = prompt_cols(prompt);
	e->len = e->pos = e->off = 0;
	e->line[0] = 0;
	e->esc = 0;
	e->tabs = 0;
	e->hpos = e->nhist;
	free(e->saved);
	e->saved = 0;
	redraw(e);
	ed_flush(e);
}
void ed_resize(struct ed *e, int cols)
{
	e->cols = cols > 0 ? cols : 80;
	redraw(e);
	ed_flush(e);
}

void ed_history_add(struct ed *e, const char *line)
{
	if (!*line || (e->nhist && !strcmp(e->hist[e->nhist - 1], line))) return;
	char *c = malloc(strlen(line) + 1);
	if (!c) return;
	strcpy(c, line);
	if (e->nhist == ED_HIST) {
		free(e->hist[0]);
		memmove(e->hist, e->hist + 1, sizeof e->hist[0] * (ED_HIST - 1));
		e->nhist--;
	}
	e->hist[e->nhist++] = c;
	e->hpos = e->nhist;
}

static void set_line(struct ed *e, const char *s)
{
	size_t n = strlen(s);
	if (n > ED_LINE) n = ED_LINE;
	memcpy(e->line, s, n);
	e->line[n] = 0;
	e->len = e->pos = (int)n;
	e->off = 0;
}
static void history(struct ed *e, int dir)
{
	if (dir < 0 && e->hpos > 0) {
		if (e->hpos == e->nhist) {
			free(e->saved);
			e->saved = malloc((size_t)e->len + 1);
			if (e->saved) { memcpy(e->saved, e->line, (size_t)e->len); e->saved[e->len] = 0; }
		}
		set_line(e, e->hist[--e->hpos]);
	} else if (dir > 0 && e->hpos < e->nhist) {
		e->hpos++;
		set_line(e, e->hpos == e->nhist ? (e->saved ? e->saved : "") : e->hist[e->hpos]);
	}
}

static void insert(struct ed *e, const char *s, int n)
{
	if (e->len + n > ED_LINE) return;
	memmove(e->line + e->pos + n, e->line + e->pos, (size_t)(e->len - e->pos));
	memcpy(e->line + e->pos, s, (size_t)n);
	e->len += n;
	e->pos += n;
	e->line[e->len] = 0;
}
static void cut(struct ed *e, int from, int to)       /* bytes [from, to) */
{
	memmove(e->line + from, e->line + to, (size_t)(e->len - to));
	e->len -= to - from;
	if (e->pos > to) e->pos -= to - from;
	else if (e->pos > from) e->pos = from;
	e->line[e->len] = 0;
}
static int prev_char(struct ed *e, int p) { if (p > 0) p--; while (p > 0 && cont(e->line[p])) p--; return p; }
static int next_char(struct ed *e, int p) { if (p < e->len) p++; while (p < e->len && cont(e->line[p])) p++; return p; }

static int sep(char c) { return c == ' ' || c == '\t' || c == ';' || c == '|' || c == '&' || c == '<' || c == '>'; }

static void complete(struct ed *e)
{
	if (!e->complete) return;
	int ws = e->pos;
	while (ws > 0 && !sep(e->line[ws - 1])) ws--;
	int b = ws;
	while (b > 0 && (e->line[b - 1] == ' ' || e->line[b - 1] == '\t')) b--;
	int cmd = b == 0 || e->line[b - 1] == ';' || e->line[b - 1] == '|' || e->line[b - 1] == '&';
	char *c[ED_CANDS];
	int k = e->complete(e->ctx, e->line + ws, (size_t)(e->pos - ws), cmd, c, ED_CANDS);
	if (k <= 0) return;
	size_t common = strlen(c[0]);
	for (int i = 1; i < k; i++) {
		size_t j = 0;
		while (j < common && c[i][j] == c[0][j]) j++;
		common = j;
	}
	size_t have = (size_t)(e->pos - ws);
	if (common > have) {
		insert(e, c[0] + have, (int)(common - have));
		if (k == 1 && c[0][common - 1] != '/') insert(e, " ", 1);
		e->tabs = 0;
		return;
	}
	if (k == 1) {                   /* the whole name is there already */
		if (c[0][common - 1] != '/' && (e->pos == e->len || e->line[e->pos] != ' ')) insert(e, " ", 1);
		return;
	}
	if (++e->tabs < 2) return;
	e->tabs = 0;
	size_t w = 0;
	for (int i = 0; i < k; i++) if (strlen(c[i]) > w) w = strlen(c[i]);
	w += 2;
	int per = (int)((size_t)e->cols / w);
	if (per < 1) per = 1;
	puts_(e, "\r\n");
	for (int i = 0; i < k; i++) {
		puts_(e, c[i]);
		if (i % per == per - 1 || i == k - 1) puts_(e, "\r\n");
		else for (size_t j = strlen(c[i]); j < w; j++) puts_(e, " ");
	}
}

static int act(struct ed *e, int what)          /* the keys by what they do */
{
	switch (what) {
	case 'L': e->pos = prev_char(e, e->pos); break;
	case 'R': e->pos = next_char(e, e->pos); break;
	case 'H': e->pos = 0; break;
	case 'E': e->pos = e->len; break;
	case 'U': history(e, -1); break;
	case 'D': history(e, 1); break;
	case 'X': if (e->pos < e->len) cut(e, e->pos, next_char(e, e->pos)); break;
	}
	return ED_NONE;
}

int ed_key(struct ed *e, unsigned char c)
{
	int r = ED_NONE;
	if (c != '\t') e->tabs = 0;
	if (e->esc == 1) {
		e->esc = c == '[' ? 2 : c == 'O' ? 3 : 0;
		e->parm = 0;
		e->nparm = 0;
		return ED_NONE;
	}
	if (e->esc == 2 || e->esc == 3) {
		if (e->esc == 2 && c >= '0' && c <= '9') { if (!e->nparm) e->parm = e->parm * 10 + (c - '0'); return ED_NONE; }
		if (e->esc == 2 && c == ';') { e->nparm++; return ED_NONE; }
		if (c < 0x40 || c > 0x7E) { e->esc = 0; return ED_NONE; }
		int mod = e->nparm;                 /* ESC [ 1 ; 5 C (Ctrl+Right ...): not ours */
		e->esc = 0;
		if (mod) return ED_NONE;
		switch (c) {
		case 'A': act(e, 'U'); break;
		case 'B': act(e, 'D'); break;
		case 'C': act(e, 'R'); break;
		case 'D': act(e, 'L'); break;
		case 'H': act(e, 'H'); break;
		case 'F': act(e, 'E'); break;
		case '~':
			if (e->parm == 1 || e->parm == 7) act(e, 'H');
			else if (e->parm == 4 || e->parm == 8) act(e, 'E');
			else if (e->parm == 3) act(e, 'X');
			else return ED_NONE;
			break;
		default: return ED_NONE;
		}
		redraw(e);
		ed_flush(e);
		return ED_NONE;
	}
	switch (c) {
	case 27: e->esc = 1; return ED_NONE;
	case '\r': case '\n':
		e->pos = e->len;
		redraw(e);
		puts_(e, "\r\n");
		ed_flush(e);
		e->hpos = e->nhist;
		return ED_DONE;
	case 3:
		puts_(e, "^C\r\n");
		e->len = e->pos = e->off = 0;
		e->line[0] = 0;
		e->hpos = e->nhist;
		ed_flush(e);
		return ED_INT;
	case 4:
		if (!e->len) { puts_(e, "\r\n"); ed_flush(e); return ED_EOF; }
		act(e, 'X');
		break;
	case 1: act(e, 'H'); break;
	case 5: act(e, 'E'); break;
	case 2: act(e, 'L'); break;
	case 6: act(e, 'R'); break;
	case 16: act(e, 'U'); break;
	case 14: act(e, 'D'); break;
	case 11: e->len = e->pos; e->line[e->len] = 0; break;
	case 21: cut(e, 0, e->pos); break;
	case 23: {
		int p = e->pos;
		while (p > 0 && (e->line[p - 1] == ' ' || e->line[p - 1] == '\t')) p--;
		while (p > 0 && e->line[p - 1] != ' ' && e->line[p - 1] != '\t') p--;
		cut(e, p, e->pos);
		break;
	}
	case 12: puts_(e, "\033[H\033[2J"); break;
	case 8: case 127:
		if (e->pos > 0) cut(e, prev_char(e, e->pos), e->pos);
		break;
	case '\t': complete(e); break;
	default:
		if (c < 0x20) return ED_NONE;
		insert(e, (const char *)&c, 1);
		if (c >= 0x80) {            /* a UTF-8 character not whole yet: no redraw (no U+FFFD for a moment) */
			int p = e->pos - 1;
			while (p > 0 && cont(e->line[p])) p--;
			unsigned char l = (unsigned char)e->line[p];
			int want = l >= 0xF0 ? 4 : l >= 0xE0 ? 3 : l >= 0xC0 ? 2 : 1;
			if (e->pos - p < want) return ED_NONE;
		}
	}
	redraw(e);
	ed_flush(e);
	return r;
}
