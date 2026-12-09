/* О9.3 o9sc: Malvina Commander's screen layer (apps/mc/scr.c) and its keys (apps/mc/keys.c) on the host. What
 * sc_flush sends goes into the terminal's own model (apps/term/vt.c): after every flush the model's screen must be
 * the cells, cell by cell (character, colours, bold), and the cursor where wanted. Random screens, small changes,
 * a resize, invalidate; the bytes sent (a small change: a few, the same screen again: none). Keys: what term sends
 * (О9.1, as xterm) back to keys, ESC alone only on the timeout, Alt+x, UTF-8. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "scr.h"
#include "keys.h"
#include "vt.h"

static int checks, bad;
static void eq(const char *what, long got, long want)
{
	checks++;
	if (got != want) { bad++; printf("WRONG %s: %ld, want %ld\n", what, got, want); }
}
static struct vt V;
static uint32_t sent;
static void to_vt(void *c, const char *s, int n) { (void)c; vt_write(&V, (const uint8_t *)s, (uint32_t)n); sent += (uint32_t)n; }

static int same_as_vt(struct scr *s, const char *what)   /* the model's screen = the cells */
{
	int wrong = 0;
	for (int y = 0; y < s->rows && !wrong; y++) {
		const struct vt_cell *l = vt_line(&V, y, 0);
		for (int x = 0; x < s->cols; x++) {
			const struct sc_cell *c = &s->cell[y][x];
			int fg = l[x].fg, bg = l[x].bg, b = (l[x].attr & VT_BOLD) != 0;
			if (l[x].ch != c->ch || fg != c->fg || bg != c->bg || b != (c->attr & SC_BOLD)) {
				printf("WRONG %s: cell %d,%d: %04x %d/%d/%d, want %04x %d/%d/%d\n", what, x, y, l[x].ch, fg, bg, b, c->ch, c->fg, c->bg, c->attr);
				wrong = 1;
				break;
			}
		}
	}
	checks++;
	if (wrong) bad++;
	return !wrong;
}
static uint32_t rnd = 12345;
static uint32_t rn(uint32_t n) { rnd = rnd * 1103515245u + 12345u; return (rnd >> 8) % n; }
static const char *const words[] = { "Documents", "Программы", "readme.md", "╔═══╗", "│", "1 048 576", "ПАПКА", "x", "Ёжик" };

static uint32_t got[16];
static int ngot;
static void put(void *c, uint32_t k) { (void)c; if (ngot < 16) got[ngot++] = k; }
static struct kd D;
static int keys(const char *s)          /* fed whole; the keys in got */
{
	ngot = 0;
	for (; *s; s++) kd_feed(&D, (uint8_t)*s, put, 0);
	return ngot;
}

int main(void)
{
	static struct scr S;
	void *mem = malloc(vt_size());
	vt_init(&V, mem, 80, 25);
	sc_init(&S, 80, 25, to_vt, 0);
	sc_flush(&S);
	same_as_vt(&S, "a blank screen");
	eq("  the cursor hidden", V.cursor_on, 0);

	/* random screens and changes */
	for (int round = 0; round < 300; round++) {
		int n = round % 10 == 0 ? 200 : (int)rn(6);
		for (int k = 0; k < n; k++) {
			int x = (int)rn(84) - 2, y = (int)rn(26), fg = (int)rn(17), bg = (int)rn(17);
			if (rn(4) == 0) sc_fill(&S, x, y, (int)rn(20), (int)rn(5), (uint16_t)(0x2500 + rn(0x50)), fg, bg);
			else sc_put(&S, x, y, words[rn(9)], -1, fg, bg, (int)rn(2));
		}
		int on = (int)rn(2);
		sc_cursor(&S, (int)rn(80), (int)rn(25), on);
		sc_flush(&S);
		char w[32];
		snprintf(w, sizeof w, "round %d", round);
		if (!same_as_vt(&S, w)) break;
		if (on) eq("  the cursor there", V.cursor_on * 10000 + V.cy * 100 + V.cx, 10000 + S.cy * 100 + S.cx);
		else eq("  the cursor hidden", V.cursor_on, 0);
	}
	sent = 0;
	sc_flush(&S);
	eq("the same screen again: nothing sent but the cursor", sent <= 12, 1);
	sc_put(&S, 10, 5, "Z", -1, 3, 4, 0);
	sent = 0;
	sc_flush(&S);
	same_as_vt(&S, "one cell changed");
	eq("  a few bytes", sent < 40, 1);
	sc_clear(&S, SC_DEF, 4);
	sc_put(&S, 0, 0, "Malvina Commander", -1, 15, 4, 1);
	sent = 0;
	sc_flush(&S);
	same_as_vt(&S, "a whole new screen");
	printf("o9sc: cost: the whole screen 80 x 25 of one pen: %u bytes\n", (unsigned)sent);
	eq("  about a byte a cell", sent < 2300, 1);
	vt_write(&V, (const uint8_t *)"\033[2J\033[Hjunk", 11);   /* a program ran on the terminal */
	sc_invalidate(&S);
	sc_flush(&S);
	same_as_vt(&S, "invalidate: all sent again");
	vt_resize(&V, 97, 29);
	sc_resize(&S, 97, 29);
	sc_put(&S, 90, 28, "end", -1, 2, SC_DEF, 0);
	sc_flush(&S);
	same_as_vt(&S, "resized to 97 x 29");
	sc_put(&S, 95, 3, "abc", -1, 1, 0, 0);
	eq("sc_put: cut at the right edge, counted all", sc_width("abc"), 3);
	sc_flush(&S);
	same_as_vt(&S, "  drawn cut");
	sc_put(&S, 0, 2, "\xD0\xFF\xC3", -1, 7, 0, 0);
	sc_flush(&S);
	same_as_vt(&S, "broken UTF-8: U+FFFD");
	eq("  U+FFFD", S.cell[2][0].ch, 0xFFFD);
	eq("sc_put: Ж ╔ a as 3 cells", sc_put(&S, 0, 4, "Ж╔a", -1, 7, 0, 0), 3);
	eq("  their codes", S.cell[4][0].ch == 0x416 && S.cell[4][1].ch == 0x2554 && S.cell[4][2].ch == 'a', 1);

	/* keys */
	kd_init(&D);
	eq("F5", keys("\033[15~") == 1 && got[0] == K_F5, 1);
	eq("F10", keys("\033[21~") == 1 && got[0] == K_F10, 1);
	eq("Shift+F8", keys("\033[19;2~") == 1 && got[0] == (K_F8 | K_SHIFT), 1);
	eq("Ctrl+F3", keys("\033[1;5R") == 1 && got[0] == (K_F3 | K_CTRL), 1);
	eq("F1", keys("\033OP") == 1 && got[0] == K_F1, 1);
	eq("F2 F3 F4", keys("\033OQ\033OR\033OS") == 3 && got[0] == K_F2 && got[1] == K_F3 && got[2] == K_F4, 1);
	eq("Alt+Left", keys("\033[1;3D") == 1 && got[0] == (K_LEFT | K_ALT), 1);
	eq("Up Home Del PgDn", keys("\033[A\033[H\033[3~\033[6~") == 4 && got[0] == K_UP && got[1] == K_HOME && got[2] == K_DEL && got[3] == K_PGDN, 1);
	eq("Insert", keys("\033[2~") == 1 && got[0] == K_INS, 1);
	eq("Shift+Tab", keys("\033[Z") == 1 && got[0] == (K_TAB | K_SHIFT), 1);
	eq("Alt+x", keys("\033x") == 1 && got[0] == (K_ALT | 'x'), 1);
	eq("ESC: nothing before the timeout", keys("\033") == 0 && kd_pending(&D), 1);
	ngot = 0;
	kd_timeout(&D, put, 0);
	eq("  then ESC", ngot == 1 && got[0] == K_ESC, 1);
	eq("ESC ESC: the first at once", keys("\033\033") == 1 && got[0] == K_ESC, 1);
	ngot = 0;
	kd_timeout(&D, put, 0);
	eq("  the second on the timeout", ngot == 1 && got[0] == K_ESC, 1);
	eq("Enter Tab BS Ctrl+A", keys("\r\t\x7f\x01") == 4 && got[0] == K_ENTER && got[1] == K_TAB && got[2] == K_BS && got[3] == (K_CTRL | 'a'), 1);
	eq("Ctrl+H: not BS", keys("\x08") == 1 && got[0] == (K_CTRL | 'h'), 1);
	eq("Ctrl+1 Ctrl+2 (ESC [ 27 ; 5 ; c ~)", keys("\033[27;5;49~\033[27;5;50~") == 2 && got[0] == (K_CTRL | '1') && got[1] == (K_CTRL | '2'), 1);
	eq("UTF-8 Ж ё", keys("Жё") == 2 && got[0] == 0x416 && got[1] == 0x451, 1);
	eq("broken UTF-8, then a", keys("\xD0" "a") == 2 && got[0] == 0xFFFD && got[1] == 'a', 1);
	eq("a long parameter: no harm", keys("\033[999999999999~") == 1 && got[0] == K_UNKNOWN, 1);
	eq("CSI cut by the timeout", keys("\033[1;") == 0, 1);
	ngot = 0;
	kd_timeout(&D, put, 0);
	eq("  unknown, then plain again", ngot == 1 && got[0] == K_UNKNOWN && keys("q") == 1 && got[0] == 'q', 1);

	printf("o9sc: %d checks, %d wrong\n", checks, bad);
	free(mem);
	return bad != 0;
}
