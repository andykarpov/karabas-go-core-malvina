/* Malvina OS terminal (О5.3, sketch o5-term.png A): a window with a VT100 / ANSI screen (apps/term/vt.c) on
 * the master of a terminal (correction 55); the program it runs gets the slave as its 0-2.
 *   term [-hold | -quiet] PROGRAM [ARGS...]
 *   term --show FILE | --run FILE (OS-API 61 р: "Открыть с помощью"): -hold cat FILE; -quiet lua / basic FILE (by
 *   its extension: .lua, .bas (О10.5)), -hold sh FILE (.sh)
 * -quiet (О11.5): -hold with the window hidden until the program writes; a program that ends without a word: code 0
 * - the terminal goes unseen (a program with windows has no extra one), else shown with its code over the line.
 * -hold (OS-API 61 ж, "Файлы" open a script / a text with it): the program ended, the window stays with
 * "— Enter закрывает окно —" under its output; Enter or Esc closes it (the history and the selection still work).
 * Two tasks: the main one takes the window's events (keys to the master, the wheel, the size); the reader
 * waits in mv_read on the master, puts what came into the model and paints - all of it once per read, under
 * the semaphore. A changed row is drawn into a row surface and copied in one mv_copy (no flicker); a
 * whole-screen scroll is one mv_copy of the rest. The reader ends when the program and its children have
 * closed the slave: it tells the main task by MV_SIG_BREAK (mv_event gives MV_EINTR), the window closes.
 * The reader uses no stdio and no malloc (stdio of a process is not thread-safe, correction 24).
 * The mouse selects (the left button, by cells; a click alone clears it), Ctrl+Shift+C copies it (lines
 * without their trailing blanks), Ctrl+Shift+V pastes the clipboard's text: up to 4 KB, the master's ring
 * (correction 55: what does not fit is dropped), \n sent as \r. The wheel and Shift+PgUp / PgDn: the history. */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "vt.h"
#include "locale.h"
#include "l10n.h"

static mv_catalog_t *l10n_cat;          /* О6.3: the texts' catalog "terminal" (ru: apps/term/ru.cat) */

#define CW 8
#define CH 16
#define PAD 4
#define SB 16
#define BASE 12                         /* the baseline in a cell */
#define WHEEL 3                         /* lines per wheel step */

/* theme A (sketch o5-term.png): the background, the text, the cursor, the scroll bar, ANSI 0..15 */
static const mv_color_t SEL = 0xFF3C5A8Cu;
static const mv_color_t BG = 0xFF1E2228u, FG = 0xFFD0D4DAu, CUR = 0xFFD0D4DAu, SB_BG = 0xFF2A2F37u, SB_THUMB = 0xFF555D6Au, SB_ARROW = 0xFF9AA2AEu;
static const mv_color_t PAL[16] = {
	0xFF1E2228u, 0xFFE06C6Cu, 0xFF8CC86Eu, 0xFFE0B85Cu, 0xFF6C9CE8u, 0xFFC084D8u, 0xFF5CC0C8u, 0xFFD0D4DAu,
	0xFF5A626Eu, 0xFFFF8C8Cu, 0xFFACE88Eu, 0xFFFFD87Cu, 0xFF8CBCFFu, 0xFFE0A4F8u, 0xFF7CE0E8u, 0xFFFFFFFFu,
};

static struct vt V;
static int skip_char;                   /* the next MV_EV_CHAR: its key was sent already */
static mv_sem_t *lock;
static mv_win_t *win;
static mv_font_t *font, *bold;
static mv_surface_t *rowsurf;
static int32_t master = -1;
static mv_tid_t self;
static volatile int ended;
static int quiet, hidden, said;         /* -quiet; its window not shown yet; the program wrote (under the semaphore) */
static void show(void) { if (hidden && !mv_win_show(win, 2)) hidden = 0; }   /* MV_EBUSY (no layer): at the next word */
static int gone;                        /* the window closed: the reader paints no more */
static int back;                        /* lines of the history the view is up */
static int32_t wpx, hpx;                /* the content's size */
static int ocx = -1, ocy = -1, oback = -1, ohist = -1;   /* the cursor and the bar as last painted */
static int sel_on, sel_drag;            /* the selection: lines by number (vt total + row), cells inclusive */
static uint32_t sa_l, se_l;
static int sa_c, se_c;
#define CLIP "text/plain;charset=utf-8"

static uint32_t line_no(int r) { return V.total + (uint32_t)r - (uint32_t)back; }
static int in_sel(uint32_t l, int c)
{
	if (!sel_on) return 0;
	uint32_t al = sa_l, bl = se_l;
	int ac = sa_c, bc = se_c;
	if (al > bl || (al == bl && ac > bc)) { al = se_l; bl = sa_l; ac = se_c; bc = sa_c; }
	if (l < al || l > bl) return 0;
	if (l == al && c < ac) return 0;
	if (l == bl && c > bc) return 0;
	return 1;
}
static const struct vt_cell *line_by_no(uint32_t l)   /* NULL: gone from the history */
{
	if (l >= V.total) return l - V.total < (uint32_t)V.rows ? vt_line(&V, (int)(l - V.total), 0) : 0;
	uint32_t up = V.total - l;
	return up <= (uint32_t)V.hist ? vt_line(&V, 0, (int)up) : 0;
}

static void to_master(const char *s, int n) { if (master >= 0) mv_write(master, s, (uint32_t)n); }
static void on_reply(void *c, const char *s, int n) { (void)c; to_master(s, n); }
static void on_title(void *c, const char *s) { (void)c; mv_win_title(win, s); }

static int put_utf8(char *b, uint32_t u)
{
	if (u < 0x80) { b[0] = (char)u; return 1; }
	if (u < 0x800) { b[0] = (char)(0xC0 | u >> 6); b[1] = (char)(0x80 | (u & 63)); return 2; }
	b[0] = (char)(0xE0 | u >> 12); b[1] = (char)(0x80 | (u >> 6 & 63)); b[2] = (char)(0x80 | (u & 63));
	return 3;
}

/* one screen row: backgrounds first, then the text by runs of one look; the cursor a block */
static void draw_row(mv_surface_t *s, int r)
{
	const struct vt_cell *c = vt_line(&V, r, back);
	int cur = V.cursor_on && !back && r == V.cy ? V.cx : -1;
	uint32_t l = line_no(r);
	mv_fill(rowsurf, &(mv_rect_t){ 0, 0, (int16_t)(V.cols * CW), CH }, BG);
	mv_color_t fg[VT_MAXC], bg[VT_MAXC];
	for (int i = 0; i < V.cols; i++) {
		mv_color_t f = c[i].fg == VT_DEF ? FG : PAL[c[i].fg], b = c[i].bg == VT_DEF ? BG : PAL[c[i].bg];
		if (c[i].attr & VT_INV) { mv_color_t t = f; f = b; b = t; }
		if (in_sel(l, i)) b = SEL;
		if (i == cur) { f = BG; b = CUR; }
		fg[i] = f;
		bg[i] = b;
	}
	for (int i = 0; i < V.cols;) {
		int j = i;
		while (j < V.cols && bg[j] == bg[i]) j++;
		if (bg[i] != BG) mv_fill(rowsurf, &(mv_rect_t){ (int16_t)(i * CW), 0, (int16_t)((j - i) * CW), CH }, bg[i]);
		i = j;
	}
	for (int i = 0; i < V.cols;) {
		int j = i, n = 0;
		char t[VT_MAXC * 3];
		uint8_t a = c[i].attr & (VT_BOLD | VT_UNDER);
		while (j < V.cols && fg[j] == fg[i] && (c[j].attr & (VT_BOLD | VT_UNDER)) == a) n += put_utf8(t + n, c[j++].ch);
		int blank = 1;
		for (int k = i; k < j; k++) if (c[k].ch != 0x20) blank = 0;
		if (!blank) mv_text(rowsurf, (a & VT_BOLD) && bold ? bold : font, i * CW, BASE, t, n, fg[i]);
		if (a & VT_UNDER) mv_fill(rowsurf, &(mv_rect_t){ (int16_t)(i * CW), CH - 2, (int16_t)((j - i) * CW), 1 }, fg[i]);
		i = j;
	}
	mv_copy(s, PAD, PAD + r * CH, rowsurf, &(mv_rect_t){ 0, 0, (int16_t)(V.cols * CW), CH });
}

static void tri(mv_surface_t *s, int x, int y, int upward)
{
	for (int j = 0; j < 4; j++) {
		int k = upward ? j : 3 - j;
		mv_fill(s, &(mv_rect_t){ (int16_t)(x + 4 - k), (int16_t)(y + j), (int16_t)(2 * k + 1), 1 }, SB_ARROW);
	}
}
static void draw_bar(mv_surface_t *s)
{
	int x = wpx - SB, total = V.hist + V.rows, y0 = 18, y1 = hpx - 18;
	mv_fill(s, &(mv_rect_t){ (int16_t)x, 0, SB, (int16_t)hpx }, SB_BG);
	tri(s, x + 4, 6, 1);
	tri(s, x + 4, hpx - 10, 0);
	int th = (hpx - 32) * V.rows / total;
	if (th < 16) th = 16;
	if (th > y1 - y0) th = y1 - y0;
	int ty = V.hist ? y0 + (y1 - y0 - th) * (V.hist - back) / V.hist : y1 - th;
	mv_fill(s, &(mv_rect_t){ (int16_t)(x + 4), (int16_t)ty, SB - 8, (int16_t)th }, SB_THUMB);
}

/* what changed since the last paint, under the lock; all: the whole content again */
static void paint(int all)
{
	mv_surface_t *s = mv_win_surface(win);  /* asked every time: a resize replaces it */
	if (!s) return;
	if (all) {
		mv_fill(s, &(mv_rect_t){ 0, 0, (int16_t)(wpx - SB), (int16_t)hpx }, BG);
		memset(V.dirty, 1, (size_t)V.rows);
		V.scrolled = 0;
	} else if (V.scrolled && !back && V.scrolled < V.rows) {
		int k = V.scrolled;
		mv_copy(s, PAD, PAD, s, &(mv_rect_t){ PAD, (int16_t)(PAD + k * CH), (int16_t)(V.cols * CW), (int16_t)((V.rows - k) * CH) });
		if (ocy >= 0) ocy -= k;         /* the old cursor moved with its row */
	} else if (V.scrolled) memset(V.dirty, 1, (size_t)V.rows);
	V.scrolled = 0;
	if (ocy >= 0 && ocy < V.rows && (ocy != V.cy || ocx != V.cx || oback != back)) V.dirty[ocy] = 1;
	if (!back) V.dirty[V.cy] = 1;
	for (int r = 0; r < V.rows; r++) if (V.dirty[r]) { draw_row(s, r); V.dirty[r] = 0; }
	ocx = V.cx; ocy = V.cy;
	if (all || oback != back || ohist != V.hist) draw_bar(s);
	oback = back; ohist = V.hist;
	mv_win_update(win, 0);
}

static int32_t reader(void *arg)
{
	(void)arg;
	static uint8_t b[4096];
	for (;;) {
		int32_t n = mv_read(master, b, sizeof b);
		if (n == MV_EINTR) { mv_wait(MV_SIG_BREAK, 0); continue; }
		if (n <= 0) break;
		mv_sem_obtain(lock, MV_FOREVER);
		vt_write(&V, b, (uint32_t)n);
		said = 1;
		show();                         /* -quiet: the first word shows it */
		int all = back != 0;
		back = 0;                       /* output: the view goes back to the screen */
		if (!gone) paint(all);
		mv_sem_release(lock);
	}
	ended = 1;
	mv_signal(self, MV_SIG_BREAK);
	return 0;
}

static void grid_of(int32_t w, int32_t h, int *cols, int *rows)
{
	*cols = (w - 2 * PAD - SB) / CW;
	*rows = (h - 2 * PAD) / CH;
	if (*cols < 1) *cols = 1;
	if (*rows < 1) *rows = 1;
	if (*cols > VT_MAXC) *cols = VT_MAXC;
	if (*rows > VT_MAXR) *rows = VT_MAXR;
}
static void tell_size(void)
{
	struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
	if (mv_tty_get(master, &t)) return;
	t.cols = (uint16_t)V.cols;
	t.rows = (uint16_t)V.rows;
	mv_tty_set(master, &t);
}

static void copy(void)                  /* under the lock */
{
	static char t[16384];
	uint32_t n = 0, al = sa_l, bl = se_l;
	int ac = sa_c, bc = se_c;
	if (!sel_on) return;
	if (al > bl || (al == bl && ac > bc)) { al = se_l; bl = sa_l; ac = se_c; bc = sa_c; }
	for (uint32_t l = al; l <= bl && n < sizeof t - VT_MAXC * 3 - 2; l++) {
		const struct vt_cell *c = line_by_no(l);
		if (!c) continue;
		int a = l == al ? ac : 0, b = l == bl ? bc : V.cols - 1;
		uint32_t end = n;
		for (int i = a; i <= b; i++) {
			n += (uint32_t)put_utf8(t + n, c[i].ch);
			if (c[i].ch != 0x20) end = n;
		}
		n = end;
		if (l != bl) t[n++] = '\n';
	}
	mv_clip_put(CLIP, t, n);
}
static void paste(void)
{
	static char t[4096];
	int32_t n = mv_clip_get(CLIP, t, sizeof t);
	if (n <= 0) return;
	if ((uint32_t)n > sizeof t) n = sizeof t;
	int32_t k = 0;
	for (int32_t i = 0; i < n; i++) {
		if (t[i] == '\r' && i + 1 < n && t[i + 1] == '\n') continue;
		t[k++] = t[i] == '\n' ? '\r' : t[i];
	}
	to_master(t, k);
}
static void cell_at(int32_t x, int32_t y, int *c, int *r)
{
	*c = (x - PAD) / CW;
	*r = (y - PAD) / CH;
	if (x < PAD) *c = 0;
	if (y < PAD) *r = 0;
	if (*c >= V.cols) *c = V.cols - 1;
	if (*r >= V.rows) *r = V.rows - 1;
}
static void mouse(const struct mv_event *e)
{
	int c, r;
	if (e->type == MV_EV_BUTTON_DOWN && e->button == 1) {
		cell_at(e->x, e->y, &c, &r);
		mv_sem_obtain(lock, MV_FOREVER);
		sel_on = 1;
		sel_drag = 1;
		sa_l = se_l = line_no(r);
		sa_c = se_c = c;
		paint(1);
		mv_sem_release(lock);
	} else if (e->type == MV_EV_MOUSE_MOVE && sel_drag) {
		cell_at(e->x, e->y, &c, &r);
		mv_sem_obtain(lock, MV_FOREVER);
		uint32_t l = line_no(r), lo = l < se_l ? l : se_l, hi = l < se_l ? se_l : l;
		if (l != se_l || c != se_c) {
			se_l = l;
			se_c = c;
			for (uint32_t k = lo; k <= hi; k++) { int rr = (int)(k - line_no(0)); if (rr >= 0 && rr < V.rows) V.dirty[rr] = 1; }
			paint(0);
		}
		mv_sem_release(lock);
	} else if (e->type == MV_EV_BUTTON_UP && e->button == 1 && sel_drag) {
		mv_sem_obtain(lock, MV_FOREVER);
		sel_drag = 0;
		if (sa_l == se_l && sa_c == se_c) { sel_on = 0; paint(1); }   /* a click: no selection */
		mv_sem_release(lock);
	}
}

/* a key the window got: what a VT100 sends */
static void key(const struct mv_event *e)
{
	char b[8];
	if (e->type == MV_EV_CHAR) {
		if (skip_char) { skip_char = 0; return; }   /* its key sent already (Shift+Tab) */
		uint32_t u = e->ch;
		if (u == '\n') u = '\r';
		else if (u == '\b') u = 0x7F;
		to_master(b, put_utf8(b, u));
		return;
	}
	uint32_t k = e->key, m = e->mods;
	if ((m & (MV_MOD_CTRL | MV_MOD_SHIFT)) == (MV_MOD_CTRL | MV_MOD_SHIFT) && (k == 0x06 || k == 0x19)) {   /* Ctrl+Shift+C / V */
		if (k == 0x06) { mv_sem_obtain(lock, MV_FOREVER); copy(); mv_sem_release(lock); }
		else paste();
		return;
	}
	if ((m & MV_MOD_CTRL) && !(m & (MV_MOD_ALT | MV_MOD_GUI)) && k >= 0x04 && k <= 0x1D) {   /* Ctrl+A..Z */
		b[0] = (char)(k - 0x04 + 1);
		to_master(b, 1);
		return;
	}
	if ((m & MV_MOD_CTRL) && !(m & (MV_MOD_ALT | MV_MOD_GUI)) && k >= 0x2F && k <= 0x31) {   /* Ctrl+[ ] \: ESC, GS (telnet's
		                                         escape), FS */
		b[0] = (char)(k == 0x2F ? 0x1B : k == 0x30 ? 0x1D : 0x1C);
		to_master(b, 1);
		return;
	}
	if ((m & MV_MOD_CTRL) && !(m & (MV_MOD_ALT | MV_MOD_GUI)) && k >= 0x1E && k <= 0x27) {   /* Ctrl+1..0 (О9.4): as xterm's
		                                         "ESC [ 27 ; m ; c ~" (no C0 for them; Commander's volumes) */
		char q[16];
		int n = snprintf(q, sizeof q, "\033[27;%d;%d~", (m & MV_MOD_SHIFT) ? 6 : 5, k == 0x27 ? '0' : '1' + k - 0x1E);
		to_master(q, n);
		return;
	}
	if ((m & MV_MOD_SHIFT) && (k == 0x4B || k == 0x4E)) {   /* Shift+PgUp / PgDn: the history */
		mv_sem_obtain(lock, MV_FOREVER);
		back += k == 0x4B ? V.rows - 1 : -(V.rows - 1);
		if (back > V.hist) back = V.hist;
		if (back < 0) back = 0;
		paint(1);
		mv_sem_release(lock);
		return;
	}
	if (k == 0x2B && (m & MV_MOD_SHIFT) && !(m & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI))) {   /* Shift+Tab (О9.1) */
		to_master("\033[Z", 3);
		skip_char = 1;
		return;
	}
	/* О9.1: as xterm - the cursor keys, Home, End, F1..F4 "ESC [ 1 ; m X" with a modifier (else "ESC [ X" and
	 * "ESC O P..S"), the others "ESC [ n ~" / "ESC [ n ; m ~"; m = 1 + Shift 1 + Alt 2 + Ctrl 4 */
	static const struct { uint8_t key; char f; uint8_t n; } seq[] = {
		{ 0x52, 'A', 1 }, { 0x51, 'B', 1 }, { 0x4F, 'C', 1 }, { 0x50, 'D', 1 }, { 0x4A, 'H', 1 }, { 0x4D, 'F', 1 },
		{ 0x49, '~', 2 }, { 0x4C, '~', 3 }, { 0x4B, '~', 5 }, { 0x4E, '~', 6 },
		{ 0x3A, 'P', 1 }, { 0x3B, 'Q', 1 }, { 0x3C, 'R', 1 }, { 0x3D, 'S', 1 },
		{ 0x3E, '~', 15 }, { 0x3F, '~', 17 }, { 0x40, '~', 18 }, { 0x41, '~', 19 }, { 0x42, '~', 20 }, { 0x43, '~', 21 },
		{ 0x44, '~', 23 }, { 0x45, '~', 24 },
	};
	int mod = 1 + ((m & MV_MOD_SHIFT) ? 1 : 0) + ((m & MV_MOD_ALT) ? 2 : 0) + ((m & MV_MOD_CTRL) ? 4 : 0);
	for (unsigned i = 0; i < sizeof seq / sizeof seq[0]; i++)
		if (seq[i].key == k) {
			char q[16];
			int n;
			if (seq[i].f == '~') n = mod > 1 ? snprintf(q, sizeof q, "\033[%d;%d~", seq[i].n, mod) : snprintf(q, sizeof q, "\033[%d~", seq[i].n);
			else if (mod > 1) n = snprintf(q, sizeof q, "\033[1;%d%c", mod, seq[i].f);
			else n = snprintf(q, sizeof q, seq[i].f >= 'P' ? "\033O%c" : "\033[%c", seq[i].f);
			to_master(q, n);
			return;
		}
	if ((m & MV_MOD_ALT) && !(m & (MV_MOD_CTRL | MV_MOD_GUI)) && k >= 0x04 && k <= 0x27) {   /* Alt+a..z, 0..9: ESC first (Latin) */
		b[0] = 0x1B;
		b[1] = k <= 0x1D ? (char)((m & MV_MOD_SHIFT ? 'A' : 'a') + k - 0x04) : k == 0x27 ? '0' : (char)('1' + k - 0x1E);
		to_master(b, 2);
		return;
	}
}

/* the program when none is named: the shell (О5.5); built with -DTERM_MC it is «Commander» (О9.7): mc, its own
 * title, name and icon (Makefile) */
#ifdef TERM_MC
#define DEF_ARGV0 "mc"
#define DEF_PATH "/disk/System/Bin/mc.mvx"
#define WIN_TITLE "Commander"
#else
#define DEF_ARGV0 "sh"
#define DEF_PATH "/disk/System/Bin/sh.mvx"
#define WIN_TITLE T(0, "Terminal")
#endif

int main(int argc, char **argv)
{
	static const char *const shell[] = { DEF_ARGV0, 0 };
	static const char *verb[5];
	if (argc == 3 && (!strcmp(argv[1], "--show") || !strcmp(argv[1], "--run"))) {   /* OS-API 61 р */
		size_t l = strlen(argv[2]);
		int lua = l > 4 && !strcasecmp(argv[2] + l - 4, ".lua"), bas = l > 4 && !strcasecmp(argv[2] + l - 4, ".bas");
		verb[0] = argv[0]; verb[1] = argv[1][2] == 'r' && (lua || bas) ? "-quiet" : "-hold";   /* О11.5: a script with windows: no terminal for nothing */
		verb[2] = argv[1][2] == 's' ? "/disk/System/Bin/cat.mvx" : lua ? "/disk/System/Bin/lua.mvx" :
		          bas ? "/disk/System/Bin/basic.mvx" : "/disk/System/Bin/sh.mvx";   /* О10.5: .bas */
		verb[3] = argv[2]; verb[4] = 0;
		argv = (char **)verb; argc = 4;
	}
	quiet = argc > 1 && !strcmp(argv[1], "-quiet");
	int hold = quiet || (argc > 1 && !strcmp(argv[1], "-hold")), held = 0;
	hidden = quiet;
	const char *const *prog = argc < 2 + hold ? shell : (const char *const *)argv + 1 + hold;
	const char *path = argc < 2 + hold ? DEF_PATH : argv[1 + hold];
	self = mv_task_self();
	int cols = 80, rows = 25;
	wpx = 2 * PAD + cols * CW + SB;
	hpx = 2 * PAD + rows * CH;
	font = mv_font_open("Malvina Mono", 13, 0);
	bold = mv_font_open("Malvina Mono", 13, MV_FONT_BOLD);
#ifdef TERM_MC
#define TERM_HIST 100                   /* О15.4: Commander keeps little of its programs' output */
#else
#define TERM_HIST VT_HIST
#endif
	static void *ring;
	ring = mv_alloc(vt_size_h(TERM_HIST), 0);
	lock = mv_sem_create();
	rowsurf = mv_surface_new(VT_MAXC * CW, CH, MV_FMT_RGB565, 0);
	if (!font || !ring || !lock || !rowsurf) return 2;
	V.reply = on_reply;
	V.title = on_title;
	vt_init_h(&V, ring, cols, rows, TERM_HIST);
	l10n_cat = mv_cat_open("terminal");
	struct mv_win_new n = { sizeof n, WIN_TITLE, 40, 46, wpx, hpx, MV_WIN_DECOR | MV_WIN_RESIZE | MV_WIN_SHADOW | (quiet ? MV_WIN_HIDDEN : 0), MV_FMT_RGB565, 255,
	                        2 * PAD + 20 * CW + SB, 2 * PAD + 4 * CH };
	win = mv_win_open(&n);
	if (!win) return 3;
	mv_win_cursor(win, MV_CURSOR_TEXT);
	paint(1);

	int32_t slave;
	if (mv_pty_open(&master, &slave)) return 4;
	tell_size();
	struct mv_exec x = { sizeof x, path, prog, 0, 0, { slave, slave, slave }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t child = mv_exec(&x);
	if (child < 0) return 5;
	struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
	mv_forbid();                            /* the program's own mode (its tcsetattr meanwhile) not written back */
	mv_tty_get(slave, &t);
	t.fg_process = (uint32_t)child;         /* Ctrl+C reaches a program run without a shell */
	mv_tty_set(slave, &t);
	mv_permit();
	mv_close(slave);                        /* the master reads 0 once the program's side has gone */
	struct mv_spawn sp = { sizeof sp, reader, 0, 0, MV_PRI_NORMAL, { 0 }, "term reader" };
	if (mv_task_spawn(&sp) < 0) return 6;

	struct mv_event e = { sizeof e, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, { 0 } };
	for (;;) {
		if (ended && !hold) break;
		if (ended && !held) {           /* -hold: the program's output kept, the line under it */
			char line[240];
			int32_t code = 0;
			int silent = quiet && !said;   /* -quiet, no word: its code decides (the reader has ended: no race) */
			if (silent && mv_proc_wait(child, &code, 1000000) == child) {
				child = 0;
				if (code == 0) break;   /* unseen, its window never shown */
			} else if (silent) code = -1;   /* still there (its slave closed): shown */
			int k = silent ? snprintf(line, sizeof line, T(2, "The program ended with code %d."), (int)code) : 0;
			snprintf(line + k, sizeof line - (size_t)k, "\r\n\033[0;90m%s\033[0m\033[?25l", T(1, "— Enter closes the window —"));   /* no cursor */
			held = 1;
			mv_sem_obtain(lock, MV_FOREVER);
			show();
			int nl = silent || V.cx != 0;   /* the output ended with its line: no empty one */
			vt_write(&V, (const uint8_t *)line + (nl ? 0 : 2), strlen(line) - (nl ? 0 : 2));
			int all = back != 0;
			back = 0;
			paint(all);
			mv_sem_release(lock);
		}
		if (held && hidden) show();     /* the end to say, no layer for it yet: again every 0.5 s */
		int32_t r = mv_event(&e, held && hidden ? 500000 : MV_FOREVER);
		if (r == MV_EINTR) { mv_wait(MV_SIG_BREAK, 0); continue; }
		if (r != 1) continue;
		if (e.type == MV_EV_CLOSE) break;
		if (held && e.type == MV_EV_KEY_DOWN && (e.key == 0x28 || e.key == 0x29 || e.key == 0x58)) break;   /* Enter, Esc, keypad Enter */
		if (held && (e.type == MV_EV_KEY_DOWN || e.type == MV_EV_CHAR)) {
			if (e.type == MV_EV_KEY_DOWN && (e.mods & MV_MOD_SHIFT) && (e.key == 0x4B || e.key == 0x4E)) key(&e);   /* the history still */
			else if (e.type == MV_EV_KEY_DOWN && (e.mods & MV_MOD_CTRL) && (e.mods & MV_MOD_SHIFT) && e.key == 0x06) key(&e);   /* the copy (no paste: no program) */
			continue;
		}
		if (e.type == MV_EV_KEY_DOWN || e.type == MV_EV_CHAR) key(&e);
		else if (e.type == MV_EV_BUTTON_DOWN || e.type == MV_EV_BUTTON_UP || e.type == MV_EV_MOUSE_MOVE) mouse(&e);
		else if (e.type == MV_EV_WHEEL && e.dy) {
			mv_sem_obtain(lock, MV_FOREVER);
			back += e.dy * WHEEL;
			if (back > V.hist) back = V.hist;
			if (back < 0) back = 0;
			if (back != oback) paint(1);
			mv_sem_release(lock);
		} else if (e.type == MV_EV_RESIZE) {
			mv_sem_obtain(lock, MV_FOREVER);
			wpx = e.w;
			hpx = e.h;
			grid_of(wpx, hpx, &cols, &rows);
			vt_resize(&V, cols, rows);
			if (back > V.hist) back = V.hist;
			paint(1);
			mv_sem_release(lock);
			tell_size();
		}
	}
	/* closed with the program still there: it gets Ctrl+C and the end of its terminal; a moment, then it goes */
	mv_close(master);
	int32_t code;
	if (child && mv_proc_wait(child, &code, 300000) != child) { mv_task_kill(child); mv_proc_wait(child, &code, 300000); }
	mv_sem_obtain(lock, MV_FOREVER);
	gone = 1;
	mv_sem_release(lock);
	mv_win_close(win);
	return 0;
}
