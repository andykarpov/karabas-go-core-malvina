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
#include "dlg.h"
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

	/* О9.5: the line being edited, the dialogs */
	{
		static struct le L;
		le_set(&L, "/disk/Документы", 0);
		le_key(&L, K_BS); le_key(&L, K_LEFT); le_key(&L, 0x436);   /* ж before the last */
		eq("le: BS, Left, a Cyrillic letter in", !strcmp(L.s, "/disk/Докуменжт") && L.c == (int)strlen("/disk/Докуменжт") - 2, 1);
		le_key(&L, K_HOME); le_key(&L, K_DEL);
		eq("  Home, Del", !strcmp(L.s, "disk/Докуменжт") && L.c == 0, 1);
		le_key(&L, K_END); le_key(&L, K_BS); le_key(&L, K_BS);
		eq("  End, BS BS: by characters", !strcmp(L.s, "disk/Докумен"), 1);
		le_set(&L, "Новая папка", 1);
		le_key(&L, 'x');
		eq("  all selected: a character replaces it", !strcmp(L.s, "x") && !L.all, 1);
		le_set(&L, "abc", 1);
		le_key(&L, K_LEFT); le_key(&L, 'Z');
		eq("  all selected, Left: to the start, kept", !strcmp(L.s, "Zabc"), 1);
		eq("  F5: not the line's", le_key(&L, K_F5), 0);
		le_set(&L, "", 0);
		for (int i = 0; i < 600; i++) le_key(&L, 0x416);
		eq("  full: no more (bytes < LE_MAX, whole characters)", L.n < LE_MAX && L.n % 2 == 0, 1);
		int cx = le_draw(&S, 0, 0, 10, &L, 0, 6);
		eq("  drawn scrolled: the caret at the end", cx, 9);

		static struct dlg G;
		dlg_init(&G, "Копирование", 56);
		dlg_text(&G, "Копировать «a.txt» в:", 0, 0);
		dlg_input(&G, "/disk/", 0);
		dlg_buttons(&G, "Копировать", "Отмена", 0, 0);
		eq("dlg: the input first", G.focus == 0 && dlg_on_button(&G) == -1, 1);
		eq("  typed into", dlg_key(&G, 'T') == DLG_GOING && !strcmp(G.in.s, "/disk/T"), 1);
		eq("  Enter in the input: the default", dlg_key(&G, K_ENTER), 0);
		eq("  Tab: Копировать", dlg_key(&G, K_TAB) == DLG_GOING && dlg_on_button(&G) == 0, 1);
		eq("  Right: Отмена, Enter", dlg_key(&G, K_RIGHT) == DLG_GOING && dlg_key(&G, K_ENTER) == 1, 1);
		eq("  Tab around: the input again", dlg_key(&G, K_TAB) == DLG_GOING && G.focus == 0, 1);
		eq("  Shift+Tab: Отмена", dlg_key(&G, K_TAB | K_SHIFT) == DLG_GOING && dlg_on_button(&G) == 1, 1);
		eq("  Esc", dlg_key(&G, K_ESC), DLG_CANCEL);
		sc_resize(&S, 80, 25);
		sc_clear(&S, 7, SC_DEF);
		G.focus = 0;
		dlg_draw(&S, &G);
		int x = (80 - 56) / 2, y = (25 - 7) / 2 - 1;
		eq("  drawn: the frame, its title", S.cell[y][x].ch == 0x2554 && S.cell[y][x + 55].ch == 0x2557 && S.cell[y][x + 22].ch == 0x41a, 1);
		eq("  the input: cyan, the cursor in it", S.cell[y + 3][x + 3].bg == 6 && S.cell[y + 3][x + 3].ch == '/' && S.cur_on && S.cy == y + 3 && S.cx == x + 3 + 7, 1);
		eq("  the shadow", S.cell[y + 3][x + 57].fg == 8 && S.cell[y + 3][x + 57].bg == 0 && S.cell[y + 7][x + 30].bg == 0, 1);
		eq("  in the input: the default button shown, Отмена not", S.cell[y + 5][x + 14].bg == 4 && S.cell[y + 5][x + 32].bg == 7, 1);
		eq("  the buttons' line", S.cell[y + 4][x].ch == 0x255F && S.cell[y + 5][x + 14].ch == '[', 1);
		dlg_key(&G, K_TAB);
		dlg_draw(&S, &G);
		eq("  the focused button: blue, no cursor", S.cell[y + 5][x + 14].bg == 4 && S.cell[y + 5][x + 14].fg == 15 && !S.cur_on, 1);

		/* О70.3 several inputs, each after its label, a password */
		dlg_init(&G, "FTP", 52);
		dlg_field(&G, "Адрес:", 9, "host", 0);
		dlg_field(&G, "Пароль:", 9, "", 1);
		dlg_field(&G, "Папка:", 9, "/", 0);
		dlg_check(&G, "запомнить", 0);
		dlg_buttons(&G, "Подключить", "Отмена", 0, 0);
		eq("dlg: the first of three inputs", G.focus == 0 && dlg_key(&G, 'a') == DLG_GOING && !strcmp(G.in.s, "a"), 1);
		dlg_key(&G, K_UP);
		eq("  Up at the first: round, on a button", dlg_on_button(&G) >= 0, 1);
		G.focus = 0;
		eq("  Down: the second", dlg_key(&G, K_DOWN) == DLG_GOING && G.focus == 1, 1);
		dlg_key(&G, 'p'); dlg_key(&G, 0x416); dlg_key(&G, 'w'); dlg_key(&G, K_LEFT);
		eq("  typed into", !strcmp(dlg_in(&G, 1)->s, "pЖw") && !strcmp(G.in.s, "a"), 1);
		sc_clear(&S, 7, SC_DEF);
		dlg_draw(&S, &G);
		x = (80 - 52) / 2; y = (25 - 9) / 2 - 1;
		eq("  drawn: the label, the input after it", S.cell[y + 2][x + 3].ch == 0x410 && S.cell[y + 2][x + 3 + 8].bg == 7 && S.cell[y + 2][x + 3 + 9].bg == 6 && S.cell[y + 2][x + 12].ch == 'a', 1);
		eq("  the password as dots", S.cell[y + 3][x + 12].ch == 0x2022 && S.cell[y + 3][x + 13].ch == 0x2022 && S.cell[y + 3][x + 14].ch == 0x2022 && S.cell[y + 3][x + 15].ch == ' ', 1);
		eq("  the caret in it", S.cur_on && S.cy == y + 3 && S.cx == x + 3 + 9 + 2, 1);
		eq("  Down Down: the box, Space", dlg_key(&G, K_DOWN) == DLG_GOING && dlg_key(&G, K_DOWN) == DLG_GOING && dlg_key(&G, ' ') == DLG_GOING && G.check == 1, 1);
		x = (80 - 56) / 2;
		G.focus = 2;
		eq("  Enter in the last: the default", dlg_key(&G, K_ENTER), 0);

		dlg_init(&G, "Копирование", 56);
		dlg_text(&G, "В /disk уже есть", 0, 0);
		dlg_check(&G, "так же для остальных", 0);
		dlg_buttons(&G, "Заменить", "Пропустить", "Стоп", 0);
		eq("dlg: a check box, the focus on the default button", dlg_on_button(&G), 0);
		eq("  Shift+Tab: the box, Space ticks", dlg_key(&G, K_TAB | K_SHIFT) == DLG_GOING && dlg_key(&G, ' ') == DLG_GOING && G.check == 1, 1);
		eq("  Enter there: the default", dlg_key(&G, K_ENTER), 0);
		eq("  Tab Tab Space: Пропустить", dlg_key(&G, K_TAB) == DLG_GOING && dlg_key(&G, K_TAB) == DLG_GOING && dlg_key(&G, ' ') == 1, 1);
		eq("  Right Right: Стоп, not further", dlg_key(&G, K_RIGHT) == DLG_GOING && dlg_key(&G, K_RIGHT) == DLG_GOING && dlg_on_button(&G) == 2, 1);
		dlg_init(&G, "Копирование", 56);
		dlg_bar(&G);
		dlg_buttons(&G, "Стоп", 0, 0, 0);
		G.bar = 500;
		dlg_draw(&S, &G);
		y = (25 - 6) / 2 - 1;
		eq("dlg: the bar half full", S.cell[y + 2][x + 3 + 24].ch == 0x2588 && S.cell[y + 2][x + 3 + 25].ch == 0x2591, 1);
	}

	printf("o9sc: %d checks, %d wrong\n", checks, bad);
	free(mem);
	return bad != 0;
}
