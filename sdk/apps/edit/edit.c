/* Malvina OS: edit, the console text editor (О9.6; the sketch o9-mc.png A9: nano / mcedit alike). A terminal
 * program: `edit FILE [+LINE]` from the shell, F4 in Malvina Commander. The text: the editors' core
 * (apps/common/edcore.c); the screen and the keys: Commander's scr.c, keys.c; the questions: its dialogs (dlg.c).
 * The top line: the file, "*" when changed, the line / column, Insert / Replace; the bottom one: the F-keys.
 * F1 help, F2 / Ctrl+S save, F3 the mark, F5 / F6 the block copied / moved, F7 find (Shift+F7 the next), F8 delete,
 * F10 / Esc / Ctrl+Q out (changed: a question). The texts: English, the catalog "editor" (ru: apps/edit/ru.cat). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "exec.h"
#include "dos.h"
#include "locale.h"
#include "l10n.h"
#include "edcore.h"
#include "scr.h"
#include "keys.h"
#include "dlg.h"

mv_catalog_t *l10n_cat;
#define MAXFILE (1024 * 1024)           /* a text file at most (the machine: 16 MB) */
#define E_BIG (-1000)                   /* bigger than MAXFILE */
enum { C_TOPBG = 6, C_TOPFG = 0, C_TEXT = 7, C_SELFG = 15, C_SELBG = 4, C_CTL = 8, C_KNUM = 7, C_KBG = 6, C_KFG = 0 };
#define BG SC_DEF

static struct scr S;
static struct kd D;
static struct ed E;
static char path[512];
static int fresh;                       /* no such file: made at the first save */
static int quit;
enum { Q_NONE, Q_MSG, Q_FIND, Q_SAVE_QUIT, Q_HELP };
static int q;                           /* the dialog open */
static struct dlg G;
static char what[LE_MAX];               /* the last search */
static int exact;                       /* its case */
static uint32_t tty_mode0;
static const char *cost_file;          /* ED_COST (the test): the last draw's time and bytes written there */

static void out(void *c, const char *s, int n) { (void)c; while (n > 0) { int32_t k = mv_write(1, s, (uint32_t)n); if (k <= 0) return; s += k; n -= k; } }
static void outs(const char *s) { out(0, s, (int)strlen(s)); }
static void tty_set(uint32_t mode)
{
	struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
	if (mv_tty_get(0, &t) < 0) return;
	t.mode = mode;
	t.fg_process = (uint32_t)getpid();
	mv_tty_set(0, &t);
}
static void tty_size(int *c, int *r)
{
	struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
	*c = 80; *r = 25;
	if (mv_tty_get(0, &t) == 0 && t.cols && t.rows) { *c = t.cols; *r = t.rows; }
}

/* ---------------------------------------------------------------- the file */
static const char *why(int32_t r)
{
	return r == MV_ENOSPC ? T(20, "no room") : r == MV_EACCES || r == MV_EPERM ? T(21, "no access")
	     : r == MV_ENOMEDIUM ? T(22, "the card is out") : r == MV_EISDIR ? T(23, "a folder")
	     : r == MV_ENOMEM ? T(24, "no memory") : r == E_BIG ? T(25, "too big (1 MB at most)") : T(26, "an error");
}
static int32_t load(void)               /* 0, or an error (the text then empty) */
{
	struct mv_stat st = { .size = sizeof st };
	int32_t r = mv_stat(path, &st);
	if (r == MV_ENOENT) { fresh = 1; return 0; }
	if (r < 0) return r;
	if ((st.mode & MV_S_IFMT) == MV_S_IFDIR) return MV_EISDIR;
	if (st.bytes > MAXFILE) return E_BIG;
	char *b = malloc((size_t)st.bytes + 1);
	if (!b) return MV_ENOMEM;
	int32_t f = mv_open(path, MV_O_RDONLY, 0), n = 0;
	if (f < 0) { free(b); return f; }
	while (n < (int32_t)st.bytes) { int32_t k = mv_read(f, b + n, (uint32_t)st.bytes - (uint32_t)n); if (k < 0) { r = k; break; } if (!k) break; n += k; }
	mv_close(f);
	if (r >= 0 && ed_load(&E, b, n)) r = MV_ENOMEM;
	free(b);
	return r < 0 ? r : 0;
}
static int32_t save(void)
{
	int32_t n = ed_size(&E), r = 0;
	char *b = malloc((size_t)n + 1);
	if (!b) return MV_ENOMEM;
	ed_save(&E, b);
	int32_t f = mv_open(path, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (f < 0) { free(b); return f; }
	for (int32_t k = 0; k < n; ) { int32_t w = mv_write(f, b + k, (uint32_t)(n - k)); if (w <= 0) { r = w < 0 ? w : MV_ENOSPC; break; } k += w; }
	if (mv_close(f) < 0 && !r) r = MV_EIO;
	free(b);
	if (!r) { E.changed = 0; fresh = 0; }
	return r;
}

/* ---------------------------------------------------------------- the screen */
static const struct mv_tstr KEYS[10] = { TS(40, "Help"), TS(41, "Save"), TS(42, "Mark"), { 0, 0 }, TS(44, "Copy"),
	TS(45, "Move"), TS(46, "Find"), TS(47, "Delete"), { 0, 0 }, TS(49, "Quit") };
static void keybar(void)
{
	int w = S.cols / 10, x = 0;
	for (int i = 0; i < 10; i++) {
		int ww = i < 9 ? w : S.cols - x;
		char n[4];
		snprintf(n, sizeof n, "%d", i + 1);
		int l = (int)strlen(n);
		sc_put(&S, x, S.rows - 1, n, -1, C_KNUM, BG, 0);
		sc_fill(&S, x + l, S.rows - 1, ww - l, 1, ' ', C_KFG, C_KBG);
		sc_put(&S, x + l, S.rows - 1, KEYS[i].s ? TT(KEYS[i]) : "", ww - l, C_KFG, C_KBG, 0);
		x += ww;
	}
}
static void top_line(void)             /* " /disk/hello.lua *" ... "line 3  col 11   Insert" */
{
	char r[64];
	snprintf(r, sizeof r, "%s %d  %s %d   %s ", T(30, "line"), (int)E.y + 1, T(31, "col"), (int)ed_col(&E, E.y, E.x) + 1,
	         E.over ? T(33, "Replace") : T(32, "Insert"));
	int rw = sc_width(r), room = S.cols - rw - 3;
	sc_fill(&S, 0, 0, S.cols, 1, ' ', C_TOPFG, C_TOPBG);
	const char *p = path;
	int pw = sc_width(p);
	if (fresh) room -= sc_width(T(34, "(new)")) + 1;
	if (room < 4) room = 4;
	int x = 1;
	if (pw > room) {                        /* the path's end: "…/T/hello.lua" */
		sc_put(&S, x++, 0, "\xE2\x80\xA6", 1, C_TOPFG, C_TOPBG, SC_BOLD);
		while (pw > room - 1) { p++; while (((uint8_t)*p & 0xC0) == 0x80) p++; pw--; }
	}
	x += sc_put(&S, x, 0, p, -1, C_TOPFG, C_TOPBG, SC_BOLD);
	if (E.changed) x += sc_put(&S, x, 0, " *", -1, C_TOPFG, C_TOPBG, SC_BOLD);
	if (fresh) sc_put(&S, x + 1, 0, T(34, "(new)"), -1, C_TOPFG, C_TOPBG, 0);
	sc_put(&S, S.cols - rw, 0, r, -1, C_TOPFG, C_TOPBG, 0);
}
static uint32_t utf8(const char *s, int32_t n, int32_t *i)
{
	uint32_t c = (uint8_t)s[*i];
	int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
	(*i)++;
	if (c >= 0x80 && !more) return 0xFFFD;
	if (more) c &= 0x3F >> more;
	while (more-- && *i < n && ((uint8_t)s[*i] & 0xC0) == 0x80) c = c << 6 | ((uint8_t)s[(*i)++] & 0x3F);
	return c > 0xFFFF ? 0xFFFD : c;
}
static void text(void)
{
	int h = S.rows - 2;
	for (int r = 0; r < h; r++) {
		int32_t y = E.top + r;
		sc_fill(&S, 0, r + 1, S.cols, 1, ' ', C_TEXT, BG);
		if (y >= E.nl) continue;
		const struct ed_line *l = &E.l[y];
		int32_t col = 0, i = 0;
		while (i < l->n && col < E.left + S.cols) {
			int32_t at = i, w = 1;
			uint32_t c = utf8(l->s, l->n, &i);
			int fg = C_TEXT, bg = BG;
			if (ed_selected(&E, y, at)) { fg = C_SELFG; bg = C_SELBG; }
			if (c == '\t') { w = (col / ED_TAB + 1) * ED_TAB - col; c = ' '; }
			else if (c < 0x20 || c == 0x7F) { c = '?'; if (bg == BG) fg = C_CTL; }
			for (int32_t k = 0; k < w; k++, col++)
				if (col >= E.left && col < E.left + S.cols) sc_fill(&S, (int)(col - E.left), r + 1, 1, 1, (uint16_t)c, fg, bg);
		}
		if (y < E.nl - 1 && ed_selected(&E, y, l->n) && col >= E.left && col < E.left + S.cols)   /* the line's end selected */
			sc_fill(&S, (int)(col - E.left), r + 1, 1, 1, ' ', C_SELFG, C_SELBG);
	}
}
static void draw(void)
{
	ed_view(&E, S.cols, S.rows - 2);
	top_line();
	text();
	keybar();
	sc_cursor(&S, (int)(ed_col(&E, E.y, E.x) - E.left), (int)(E.y - E.top) + 1, 1);
	if (q) dlg_draw(&S, &G);
	sc_flush(&S);
}
static void draw_cost(void)             /* ED_COST: the time of a draw and the bytes it sent, into that file */
{
	uint64_t t0 = mv_time_us();
	uint32_t b0 = S.sent;
	draw();
	if (!cost_file) return;
	char b[64];
	int n = snprintf(b, sizeof b, "%u %u\n", (unsigned)(mv_time_us() - t0), (unsigned)(S.sent - b0));
	int32_t f = mv_open(cost_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (f >= 0) { mv_write(f, b, (uint32_t)n); mv_close(f); }
}

/* ---------------------------------------------------------------- the questions */
static const char *base(void) { const char *b = strrchr(path, '/'); return b ? b + 1 : path; }
static void msg(const char *title, const char *a, const char *b, int red)
{
	dlg_init(&G, title, 44);
	dlg_text(&G, a, 0, 0);
	if (b) dlg_text(&G, b, red ? 9 : 0, 0);
	dlg_buttons(&G, T(60, "OK"), 0, 0, 0);
	q = Q_MSG;
}
static void save_now(int then_quit)
{
	int32_t r = save();
	if (r < 0) {
		char t[160];
		snprintf(t, sizeof t, T(61, "Not saved \xC2\xAB%s\xC2\xBB:"), base());
		msg(T(62, "Error"), t, why(r), 1);
		return;
	}
	if (then_quit) quit = 1;
}
static void ask_quit(void)
{
	if (!E.changed) { quit = 1; return; }
	char t[160];
	snprintf(t, sizeof t, T(63, "Save the changes to \xC2\xAB%s\xC2\xBB?"), base());
	dlg_init(&G, T(64, "The file is changed"), 58);
	dlg_text(&G, t, 0, 0);
	dlg_buttons(&G, T(65, "Save"), T(66, "Don't save"), T(67, "Cancel"), 0);
	q = Q_SAVE_QUIT;
}
static void find_next(void)
{
	if (!what[0]) return;
	if (!ed_find(&E, what, !exact)) {
		char t[LE_MAX + 32];
		snprintf(t, sizeof t, T(70, "\xC2\xAB%s\xC2\xBB not found"), what);
		msg(T(71, "Find"), t, 0, 0);
	}
}
static void ask_find(void)
{
	dlg_init(&G, T(71, "Find"), 44);
	dlg_text(&G, T(72, "Find:"), 0, 0);
	dlg_input(&G, what, 1);
	dlg_check(&G, T(73, "Match case"), exact);
	dlg_buttons(&G, T(74, "Find"), T(67, "Cancel"), 0, 0);
	q = Q_FIND;
}
static void help(void)
{
	dlg_init(&G, T(80, "Help"), 64);
	dlg_text(&G, T(81, "Shift+arrows: select   F3: mark, again: keep the block"), 0, 0);
	dlg_text(&G, T(82, "F5 / F6: the block copied / moved to the cursor"), 0, 0);
	dlg_text(&G, T(83, "F8: delete it   Ctrl+C / X / V: copy, cut, paste"), 0, 0);
	dlg_text(&G, T(84, "Ctrl+Z / Ctrl+Y: undo / redo   Ins: insert / replace"), 0, 0);
	dlg_text(&G, T(85, "F7: find, Shift+F7: the next   Ctrl+A: all"), 0, 0);
	dlg_text(&G, T(86, "F2, Ctrl+S: save   F10, Esc, Ctrl+Q: quit"), 0, 0);
	dlg_buttons(&G, T(60, "OK"), 0, 0, 0);
	q = Q_HELP;
}
static void dlg_keyed(uint32_t k)
{
	int r = dlg_key(&G, k);
	if (r == DLG_GOING) return;
	int was = q;
	q = Q_NONE;
	if (was == Q_FIND && r == 0) {
		snprintf(what, sizeof what, "%s", G.in.s);
		exact = G.check;
		find_next();
	} else if (was == Q_SAVE_QUIT) {
		if (r == 0) save_now(1);
		else if (r == 1) quit = 1;
	}
}

/* ---------------------------------------------------------------- the keys */
static void key(void *c, uint32_t k)
{
	(void)c;
	if (q) { dlg_keyed(k); return; }
	int h = S.rows - 2;
	switch (k) {
	case K_F1: help(); return;
	case K_F2: case K_CTRL | 's': save_now(0); return;
	case K_F7: ask_find(); return;
	case K_F7 | K_SHIFT: if (what[0]) find_next(); else ask_find(); return;
	case K_F10: case K_ESC: case K_CTRL | 'q': ask_quit(); return;
	}
	ed_key(&E, k, h);
	if (E.oom) msg(T(62, "Error"), T(75, "Not done:"), why(MV_ENOMEM), 1);
}

int main(int argc, char **argv)
{
	l10n_cat = mv_cat_open("editor");
	int32_t line = 0;
	const char *file = 0;
	for (int i = 1; i < argc; i++) {
		if (argv[i][0] == '+') line = atoi(argv[i] + 1);
		else file = argv[i];
	}
	if (!file) { fprintf(stderr, "%s: edit %s [+%s]\n", T(1, "usage"), T(2, "FILE"), T(3, "LINE")); return 2; }
	struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
	if (mv_tty_get(0, &t) < 0) { fprintf(stderr, "edit: %s\n", T(4, "not a terminal")); return 1; }
	tty_mode0 = t.mode;
	if (file[0] == '/') snprintf(path, sizeof path, "%s", file);
	else {
		char cwd[256];
		if (mv_getcwd(cwd, sizeof cwd) <= 0) snprintf(cwd, sizeof cwd, "/disk");
		snprintf(path, sizeof path, "%s/%s", strcmp(cwd, "/") ? cwd : "", file);
	}
	if (ed_init(&E)) { fprintf(stderr, "edit: %s\n", why(MV_ENOMEM)); return 1; }
	int32_t r = load();
	if (r < 0) { fprintf(stderr, "edit: %s: %s\n", path, why(r)); return 1; }
	if (line > 0) ed_goto(&E, line);
	cost_file = mv_getenv("ED_COST");
	int c, rr;
	tty_size(&c, &rr);
	sc_init(&S, c, rr, out, 0);
	kd_init(&D);
	tty_set(0);                            /* raw: Ctrl+C is a key (copy), Ctrl+Q quits */
	outs("\033[?1049h");
	int dirty = 1;
	uint64_t esc_at = 0;
	while (!quit) {
		if (dirty) draw_cost();
		dirty = 0;
		struct mv_pollfd p = { 0, MV_POLL_IN, 0 };
		int32_t n = mv_poll(&p, 1, kd_pending(&D) ? 50000 : 100000);
		uint32_t s = mv_wait(MV_SIG_WINCH | MV_SIG_BREAK, 0);
		if (s & MV_SIG_WINCH) { tty_size(&c, &rr); sc_resize(&S, c, rr); dirty = 1; }
		if (n == 1) {
			dirty = 1;
			uint8_t b[64];
			int32_t k = mv_read(0, b, sizeof b);
			if (k <= 0) break;
			for (int32_t i = 0; i < k && !quit; i++) kd_feed(&D, b[i], key, 0);
			esc_at = kd_pending(&D) ? (esc_at ? esc_at : mv_time_us()) : 0;
		} else if (kd_pending(&D) && mv_time_us() - esc_at >= 50000) { kd_timeout(&D, key, 0); esc_at = 0; dirty = 1; }
	}
	outs("\033[0m\033[?1049l\033[?25h");
	tty_set(tty_mode0);
	ed_free(&E);
	return 0;
}
