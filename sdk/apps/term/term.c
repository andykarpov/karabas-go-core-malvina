/* Malvina OS terminal (О5.3, sketch o5-term.png A): a window with a VT100 / ANSI screen (apps/term/vt.c) on
 * the master of a terminal (correction 55); the program it runs gets the slave as its 0-2.
 *   term PROGRAM [ARGS...]
 * Two tasks: the main one takes the window's events (keys to the master, the wheel, the size); the reader
 * waits in mv_read on the master, puts what came into the model and paints - all of it once per read, under
 * the semaphore. A changed row is drawn into a row surface and copied in one mv_copy (no flicker); a
 * whole-screen scroll is one mv_copy of the rest. The reader ends when the program and its children have
 * closed the slave: it tells the main task by MV_SIG_BREAK (mv_event gives MV_EINTR), the window closes.
 * The reader uses no stdio and no malloc (stdio of a process is not thread-safe, correction 24). */
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "vt.h"

#define CW 8
#define CH 16
#define PAD 4
#define SB 16
#define BASE 12                         /* the baseline in a cell */
#define WHEEL 3                         /* lines per wheel step */

/* theme A (sketch o5-term.png): the background, the text, the cursor, the scroll bar, ANSI 0..15 */
static const mv_color_t BG = 0xFF1E2228u, FG = 0xFFD0D4DAu, CUR = 0xFFD0D4DAu, SB_BG = 0xFF2A2F37u, SB_THUMB = 0xFF555D6Au, SB_ARROW = 0xFF9AA2AEu;
static const mv_color_t PAL[16] = {
	0xFF1E2228u, 0xFFE06C6Cu, 0xFF8CC86Eu, 0xFFE0B85Cu, 0xFF6C9CE8u, 0xFFC084D8u, 0xFF5CC0C8u, 0xFFD0D4DAu,
	0xFF5A626Eu, 0xFFFF8C8Cu, 0xFFACE88Eu, 0xFFFFD87Cu, 0xFF8CBCFFu, 0xFFE0A4F8u, 0xFF7CE0E8u, 0xFFFFFFFFu,
};

static struct vt V;
static mv_sem_t *lock;
static mv_win_t *win;
static mv_font_t *font, *bold;
static mv_surface_t *rowsurf;
static int32_t master = -1;
static mv_tid_t self;
static volatile int ended;
static int gone;                        /* the window closed: the reader paints no more */
static int back;                        /* lines of the history the view is up */
static int32_t wpx, hpx;                /* the content's size */
static int ocx = -1, ocy = -1, oback = -1, ohist = -1;   /* the cursor and the bar as last painted */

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
	mv_fill(rowsurf, &(mv_rect_t){ 0, 0, (int16_t)(V.cols * CW), CH }, BG);
	mv_color_t fg[VT_MAXC], bg[VT_MAXC];
	for (int i = 0; i < V.cols; i++) {
		mv_color_t f = c[i].fg == VT_DEF ? FG : PAL[c[i].fg], b = c[i].bg == VT_DEF ? BG : PAL[c[i].bg];
		if (c[i].attr & VT_INV) { mv_color_t t = f; f = b; b = t; }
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

/* a key the window got: what a VT100 sends */
static void key(const struct mv_event *e)
{
	char b[8];
	if (e->type == MV_EV_CHAR) {
		uint32_t u = e->ch;
		if (u == '\n') u = '\r';
		else if (u == '\b') u = 0x7F;
		to_master(b, put_utf8(b, u));
		return;
	}
	uint32_t k = e->key, m = e->mods;
	if ((m & MV_MOD_CTRL) && !(m & (MV_MOD_ALT | MV_MOD_GUI)) && k >= 0x04 && k <= 0x1D) {   /* Ctrl+A..Z */
		b[0] = (char)(k - 0x04 + 1);
		to_master(b, 1);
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
	static const struct { uint8_t key; const char *s; } seq[] = {
		{ 0x52, "\033[A" }, { 0x51, "\033[B" }, { 0x4F, "\033[C" }, { 0x50, "\033[D" },
		{ 0x4A, "\033[H" }, { 0x4D, "\033[F" }, { 0x49, "\033[2~" }, { 0x4C, "\033[3~" },
		{ 0x4B, "\033[5~" }, { 0x4E, "\033[6~" },
		{ 0x3A, "\033OP" }, { 0x3B, "\033OQ" }, { 0x3C, "\033OR" }, { 0x3D, "\033OS" },
	};
	for (unsigned i = 0; i < sizeof seq / sizeof seq[0]; i++)
		if (seq[i].key == k) { to_master(seq[i].s, (int)strlen(seq[i].s)); return; }
}

int main(int argc, char **argv)
{
	if (argc < 2) return 1;
	self = mv_task_self();
	int cols = 80, rows = 25;
	wpx = 2 * PAD + cols * CW + SB;
	hpx = 2 * PAD + rows * CH;
	font = mv_font_open("Liberation Mono", 13, 0);
	bold = mv_font_open("Liberation Mono", 13, MV_FONT_BOLD);
	static void *ring;
	ring = mv_alloc(vt_size(), 0);
	lock = mv_sem_create();
	rowsurf = mv_surface_new(VT_MAXC * CW, CH, MV_FMT_RGB565, 0);
	if (!font || !ring || !lock || !rowsurf) return 2;
	V.reply = on_reply;
	V.title = on_title;
	vt_init(&V, ring, cols, rows);
	struct mv_win_new n = { sizeof n, "Терминал", 40, 46, wpx, hpx, MV_WIN_DECOR | MV_WIN_RESIZE | MV_WIN_SHADOW, MV_FMT_RGB565, 255,
	                        2 * PAD + 20 * CW + SB, 2 * PAD + 4 * CH };
	win = mv_win_open(&n);
	if (!win) return 3;
	mv_win_cursor(win, MV_CURSOR_TEXT);
	paint(1);

	int32_t slave;
	if (mv_pty_open(&master, &slave)) return 4;
	tell_size();
	struct mv_exec x = { sizeof x, argv[1], (const char *const *)argv + 1, 0, 0, { slave, slave, slave }, 0, MV_PRI_NORMAL, { 0 } };
	mv_tid_t child = mv_exec(&x);
	if (child < 0) return 5;
	struct mv_tty t = { sizeof t, 0, 0, 0, 0 };
	mv_tty_get(slave, &t);
	t.fg_process = (uint32_t)child;         /* Ctrl+C reaches a program run without a shell */
	mv_tty_set(slave, &t);
	mv_close(slave);                        /* the master reads 0 once the program's side has gone */
	struct mv_spawn sp = { sizeof sp, reader, 0, 0, MV_PRI_NORMAL, { 0 }, "term reader" };
	if (mv_task_spawn(&sp) < 0) return 6;

	struct mv_event e = { sizeof e, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, { 0 } };
	while (!ended) {
		int32_t r = mv_event(&e, MV_FOREVER);
		if (r == MV_EINTR) { mv_wait(MV_SIG_BREAK, 0); continue; }
		if (r != 1) continue;
		if (e.type == MV_EV_CLOSE) break;
		if (e.type == MV_EV_KEY_DOWN || e.type == MV_EV_CHAR) key(&e);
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
	if (mv_proc_wait(child, &code, 300000) != child) { mv_task_kill(child); mv_proc_wait(child, &code, 300000); }
	mv_sem_obtain(lock, MV_FOREVER);
	gone = 1;
	mv_sem_release(lock);
	mv_win_close(win);
	return 0;
}
