/* Б1.8 b1cards: Solitaire.mvx («Косынка», sketch docs/sketches/b18-games.png D, E) on the fonts' disk in Russian,
 * cards.deck in /disk/System/Games, a games.cfg of another game's line. The game is played here too (cardcore.c
 * built in): every dump's piles = this copy's. CARDS_SEED: the first seed with a column-to-column move and an ace on
 * a column's top (found here); CARDS_TIME_CAP 7; CARDS_NOW 2026-12-11; CARDS_DUMP: the state after every change.
 *   the deal (k1); a run carried onto a column, held over it: lit (k2); dropped; a card dropped nowhere: back; the
 *   ace home by a double click; the stock clicked, Ctrl+Z, Space (k3); «Сдавать по три»: a new game, two deals: three
 *   fanned (k4); Ctrl+W: games.cfg (draw 3); again with CARDS_ORDER (an easy deck), «Сдавать по одной»: the stock's cards home
 *   one by one, the columns' tops home until nothing is hidden, the rest home by itself: won, a record (k5); the
 *   menu over it (k6); «Рекорды…» (k7); Ctrl+W: games.cfg (CFG lines: ref/games.cfg).
 * Frames: cardcheck.py against ref/ (cropped by CARDSHOT x y w h). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"
#include "../../apps/cards/cardcore.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
int __mv_wm_titled(const char *t);
int __mv_wm_title_rect(const char *t, int32_t r[4]);
int __mv_wm_menu_open(void);
void *k_test_realloc(void *p, size_t n);
void k_test_free(void *p);
static uint8_t pool[64 * 1024] __attribute__((aligned(4)));   /* cardcore's history here (no libc heap in the kernel) */
static uint32_t pool_used;
void *k_test_realloc(void *p, size_t n)  /* a bump: the old copied, never given back (a few KB for the test) */
{
	n = (n + 3) & ~(size_t)3;
	if (pool_used + n > sizeof pool) return 0;
	void *q = pool + pool_used;
	pool_used += (uint32_t)n;
	if (p) memcpy(q, p, n / 2);             /* the old block: half of the new (the history doubles) */
	return q;
}
void k_test_free(void *p) { (void)p; }
static int bad;
static void say(const char *f, ...)
{
	char b[400];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-72s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static void point(int x, int y, int buttons)
{
	say("EMU MOUSE %d %d %d 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1], buttons);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
static int wx, wy, ww, wh;
static int win_once(const char *t, int w, int h)
{
	int32_t r[4];
	if (!__mv_wm_title_rect(t, r) || r[2] != w + 2 || r[3] != h + 26) return 0;
	wx = r[0]; wy = r[1]; ww = r[2]; wh = r[3];
	return 1;
}
static int win_of(const char *t, int w, int h)
{
	for (int k = 0; k < 300; k++) {
		if (win_once(t, w, h)) {
			int x = wx, y = wy;
			quiet(100);
			if (win_once(t, w, h) && wx == x && wy == y) return 1;
		}
		quiet(10);
	}
	return 0;
}
static mv_tid_t app;
static void settled(void)
{
	uint64_t us = ~0ull;
	int still = 0;
	for (int k = 0; k < 100 && still < 3; k++) {
		quiet(100);
		struct mv_task_info ti = { .size = sizeof ti };
		if (mv_task_info(app, &ti)) return;
		still = ti.cpu_us == us ? still + 1 : 0;
		us = ti.cpu_us;
	}
}
static void keys(const char *s) { say("EMU KEYS %s\n", s); quiet(150); settled(); }
static void shot(const char *name, int x, int y, int w, int h)
{
	settled();
	say("CARDSHOT %s %d %d %d %d\n", name, x, y, w, h);
	say("EMU SHOTS 1 %s\n", name);
	quiet(400);
}
static void menu_pick(int down)
{
	keys("67 67u");
	char b[200];
	int n = 0;
	for (int k = 0; k < down; k++) n += snprintf(b + n, sizeof b - (size_t)n, "81 81u ");
	snprintf(b + n, sizeof b - (size_t)n, "40 40u");
	keys(b);
}

/* the dump: "draw=… state=… moves=… …\n", then a pile a line: "<down>: As Kh …" */
static char dmp[2000];
static void dump_get(void)
{
	for (int k = 0; k < 40; k++) {
		int32_t fd = mv_open("/disk/cards.dump", MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, dmp + 1, sizeof dmp - 2);
		if (fd >= 0) mv_close(fd);
		dmp[0] = ' ';
		dmp[n > 0 ? n + 1 : 1] = 0;
		int lines = 0;
		for (char *p = dmp; *p; p++) lines += *p == '\n';
		if (strstr(dmp, " deck=") && lines == 14) return;
		quiet(25);
	}
}
static long num(const char *key)
{
	char k[24];
	snprintf(k, sizeof k, " %s=", key);
	dump_get();
	const char *p = strstr(dmp, k);
	long v = -999;
	if (p) sscanf(p + strlen(k), "%ld", &v);
	return v;
}
static struct cards K;                  /* the game, played here too */
static uint8_t K_ord[52];               /* the easy deck */
static int same(void)                   /* every pile of the dump = K's */
{
	char want[200];
	dump_get();
	const char *p = strchr(dmp, '\n');
	for (int q = 0; q < CC_PILES; q++) {
		if (!p) return 0;
		int n = snprintf(want, sizeof want, "%d:", K.p[q].down);
		for (int i = 0; i < K.p[q].n; i++) {
			int c = K.p[q].c[i];
			want[n++] = ' '; want[n++] = "A23456789TJQK"[CC_RANK(c)]; want[n++] = "shdc"[CC_SUIT(c)];
		}
		want[n++] = '\n'; want[n] = 0;
		if (strncmp(p + 1, want, (size_t)n)) { say("  pile %d: want %s", q, want); return 0; }
		p = strchr(p + 1, '\n');
	}
	return 1;
}
static void wait_moves(long m) { for (int k = 0; k < 60 && num("moves") != m; k++) quiet(50); }

/* the table's places (as cards.c) */
#define CW 72
#define CH 108
static int colx(int k) { return 14 + k * (CW + 14); }
static void pos(int p, int i, int *x, int *y)
{
	*x = p == CC_STOCK ? colx(0) : p == CC_WASTE ? colx(1) : p < CC_COL ? colx(3 + p - CC_HOME) : colx(p - CC_COL);
	*y = p < CC_COL ? 12 : 134;
	if (p == CC_WASTE) {
		int f = K.fan ? K.fan : 1, sh = f < K.p[1].n ? f : K.p[1].n, first = K.p[1].n - sh;
		if (i > first) *x += 16 * (i - first);
	} else if (p >= CC_COL) {
		int dn, up;
		cc_spacing(&K, p, CH, 350, &dn, &up);
		for (int j = 0; j < i; j++) *y += j < K.p[p].down ? dn : up;
	}
	*x += wx + 1;
	*y += wy + 25;
}
static void click_at(int x, int y) { point(x, y, 1); point(x, y, 0); }
static void click_card(int p, int i) { int x, y; pos(p, i, &x, &y); click_at(x + 36, y + 10); }
static void dclick_top(int p)           /* a double click on the pile's top */
{
	int x, y;
	pos(p, K.p[p].n - 1, &x, &y);
	click_at(x + 36, y + 40); click_at(x + 36, y + 40);
	quiet(100);
}
static char cfgtext[1000];
static void cfg_lines(int print)
{
	int32_t fd = mv_open("/disk/System/Settings/games.cfg", MV_O_RDONLY, 0), n = 0;
	if (fd >= 0) { n = mv_read(fd, cfgtext, sizeof cfgtext - 1); mv_close(fd); }
	cfgtext[n > 0 ? n : 0] = 0;
	static char t[1000];
	memcpy(t, cfgtext, sizeof t);
	for (char *p = t, *e; print && *p; p = e + 1) {
		if (!(e = strchr(p, '\n'))) break;
		*e = 0;
		say("CFG %s\n", p);
	}
}
static void close_app(void)
{
	keys("224 26 26u 224u");                            /* Ctrl+W */
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	check("the fs task starts", __mv_fs_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);

	/* the seed: a column-to-column move and an ace on a column's top in its first deal */
	uint32_t seed = 0;
	int mf = -1, mn = 0, mt = -1, ace = -1;
	for (uint32_t s = 1; s < 5000 && !seed; s++) {
		cc_new(&K, 1, s);
		mf = mt = ace = -1;
		for (int f = CC_COL; f < CC_PILES && mf < 0; f++)
			for (int t = CC_COL; t < CC_PILES && mf < 0; t++)
				if (cc_can(&K, f, 1, t) && f - CC_COL < 6) { mf = f; mn = 1; mt = t; }
		for (int c = CC_COL; c < CC_PILES && ace < 0; c++) if (c != mf && c != mt && cc_home_of(&K, c) >= 0) ace = c;
		if (mf >= 0 && ace >= 0) seed = s;
	}
	char sv[16];
	snprintf(sv, sizeof sv, "%lu", (unsigned long)seed);
	say("the seed: %s (column %d onto %d, the ace on %d)\n", sv, mf - CC_COL, mt - CC_COL, ace - CC_COL);
	mv_setenv("CARDS_DUMP", "/disk/cards.dump");
	mv_setenv("CARDS_SEED", sv);
	mv_setenv("CARDS_TIME_CAP", "7");
	mv_setenv("CARDS_NOW", "1797012084");
	const char *pre = "mines.level = 1\n";
	int32_t fd = mv_open("/disk/System/Settings/games.cfg", MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, pre, (uint32_t)strlen(pre)); mv_close(fd); }

	const char *av[] = { "Solitaire.mvx", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Solitaire.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	uint64_t t0 = mv_time_us();
	app = mv_exec(&x);
	int came = win_of("Косынка", 618, 514);
	say("cost: Solitaire.mvx started, its window came: %lu ms\n", (unsigned long)((mv_time_us() - t0) / 1000));
	check("Solitaire.mvx starts: «Косынка», 618 x 514", came, 1);
	if (!came) goto end;
	settled();
	check("  the deck loaded, draw 1, ready", num("deck") * 100 + num("draw") * 10 + num("state"), 110 + CC_READY);
	char cost[80] = "";
	fd = mv_open("/disk/cards.cost", MV_O_RDONLY, 0);
	if (fd >= 0) { int32_t n = mv_read(fd, cost, sizeof cost - 1); cost[n > 0 ? n : 0] = 0; mv_close(fd); }
	say("cost: %s\n", cost);
	cc_new(&K, 1, seed);
	check("  the deal as cardcore's of the seed", same(), 1);
	point(wx + ww / 2, wy + wh + 30 < 600 ? wy + wh + 30 : 599, 0);
	shot("k1", wx, wy, ww, wh);

	/* 1) a card carried onto a column: lit while over it; dropped */
	int fx, fy, tx, ty;
	pos(mf, K.p[mf].n - mn, &fx, &fy);
	pos(mt, K.p[mt].n - 1, &tx, &ty);
	point(fx + 30, fy + 20, 1);
	point(fx + 30 + (tx - fx) / 2, fy + 20 + (ty + 30 - fy) / 2, 1);
	point(tx + 30, ty + 20 + 26, 1);
	check("carried: the dump says so", num("carried"), 1);
	shot("k2", wx, wy, ww, wh);
	point(tx + 30, ty + 20 + 26, 0);
	cc_move(&K, mf, mn, mt);
	wait_moves(1);
	say("cost: the dearest step of carrying a card: %ld us\n", num("carry_us"));
	check("  dropped on the column: moved, the column's top turned", same() && num("moves") == 1 && num("state") == CC_PLAY, 1);
	int lone = ace;                                     /* the ace (it may go home) dropped on the felt: back where it was */
	pos(lone, K.p[lone].n - 1, &fx, &fy);
	point(fx + 30, fy + 20, 1);
	point(fx + 30, fy + 60, 1);
	point(colx(0) + wx + 1 + 36, wy + 25 + 400, 1);    /* the felt under the first column: far from every place */
	point(colx(0) + wx + 1 + 36, wy + 25 + 400, 0);
	quiet(200);
	check("  a card dropped on the felt: back, no move", same() && num("moves") == 1 && num("carried") == 0, 1);
	dclick_top(ace);
	cc_move(&K, ace, 1, cc_home_of(&K, ace));
	wait_moves(2);
	check("a double click on the ace: home", same() && num("moves") == 2, 1);
	click_card(CC_STOCK, 0);
	cc_deal(&K);
	wait_moves(3);
	check("the stock clicked: a card on the waste", same() && num("moves") == 3, 1);
	keys("224 29 29u 224u");                            /* Ctrl+Z */
	cc_undo(&K);
	wait_moves(2);
	check("  Ctrl+Z: back on the stock", same() && num("moves") == 2, 1);
	keys("44 44u");                                     /* Space */
	cc_deal(&K);
	wait_moves(3);
	check("  Space: dealt again", same() && num("moves") == 3, 1);
	point(wx + ww / 2, wy + wh + 30 < 600 ? wy + wh + 30 : 599, 0);
	shot("k3", wx, wy, ww, wh);

	/* 2) draw three: a new game */
	menu_pick(3);                                       /* Новая, Отменить ход, по одной, по три */
	cc_new(&K, 3, seed + 0x9E3779B9u);
	check("«Сдавать по три»: a new game, draw 3", num("draw") * 100 + num("moves") + num("state") * 10, 300 + CC_READY * 10);
	check("  the deal as cardcore's", same(), 1);
	click_card(CC_STOCK, 0);
	quiet(500);                                         /* not a double click */
	click_card(CC_STOCK, 0);
	cc_deal(&K); cc_deal(&K);
	wait_moves(2);
	check("  two deals: six on the waste, three fanned", same() && num("fan") == 3, 1);
	point(wx + ww / 2, wy + wh + 30 < 600 ? wy + wh + 30 : 599, 0);
	shot("k4", wx, wy, ww, wh);
	close_app();
	check("Ctrl+W: the program ended", __mv_alive(app), 0);
	cfg_lines(0);
	check("  games.cfg: the other game's line kept, draw 3, no record", strstr(cfgtext, "mines.level = 1\n") && strstr(cfgtext, "cards.draw = 3\n")
	      && !strstr(cfgtext, "cards.best"), 1);

	/* 3) an easy deck: A..6 in the stock, 7..K in the columns, each column rising downwards */
	{
		uint8_t *ord = K_ord;
		int up[28], k = 0, col[7][7], cn[7] = { 0 };
		for (int r = 6; r <= 12; r++) for (int su = 0; su < 4; su++) up[k++] = su * 13 + r;
		k = 27;
		for (int c = 0; c < 7; c++) for (int i = 0; i <= c; i++) col[c][i] = up[k--];
		int i = 0;
		for (int r = 0; r < 7; r++) for (int c = r; c < 7; c++) ord[i++] = (uint8_t)col[c][cn[c]++];
		for (int r = 0; r < 6; r++) for (int su = 0; su < 4; su++) ord[i++] = (uint8_t)(su * 13 + r);
		static char hex[105];
		for (int j = 0; j < 52; j++) snprintf(hex + 2 * j, 3, "%02x", ord[j]);
		mv_setenv("CARDS_ORDER", hex);
		cc_free(&K);
		cc_new_order(&K, 1, ord);
	}
	app = mv_exec(&x);
	check("started again: draw 3 from games.cfg, the easy deck", win_of("Косынка", 618, 514) && (settled(), same()) && num("draw") == 3, 1);
	menu_pick(1);                                       /* Новая, (Отменить ход: off, skipped), по одной */
	check("«Сдавать по одной»: a new game, draw 1, the same deck", num("draw") * 10 + num("moves") + same(), 11);
	int homes = 0;
	for (int j = 0; j < 24; j++) {
		click_card(CC_STOCK, 0);
		cc_deal(&K);
		quiet(500);
		dclick_top(CC_WASTE);
		homes += cc_move(&K, CC_WASTE, 1, cc_home_of(&K, CC_WASTE));
	}
	wait_moves(48);
	check("the stock's 24 cards home by double clicks", homes == 24 && same(), 1);
	for (int step = 0; step < 40 && !cc_auto_ready(&K); step++) {
		int c = CC_COL;
		while (c < CC_PILES && cc_home_of(&K, c) < 0) c++;
		if (c == CC_PILES) break;
		quiet(500);
		dclick_top(c);
		cc_move(&K, c, 1, cc_home_of(&K, c));
	}
	check("the columns' tops home until nothing is hidden", cc_auto_ready(&K), 1);
	for (int k = 0; k < 200 && num("state") != CC_WON; k++) quiet(50);
	check("  the rest home by itself: won, 0:07, a record", num("state") * 1000 + num("time") * 10 + num("record"), CC_WON * 1000 + 71);
	while (cc_auto_step(&K)) {}
	check("  the homes full", same(), 1);
	point(wx + ww / 2, wy + wh + 30 < 600 ? wy + wh + 30 : 599, 0);
	shot("k5", wx, wy, ww, wh);
	keys("67 67u");
	check("F10: the menu over it", __mv_wm_menu_open(), 1);
	shot("k6", 0, 0, wx + ww, wy + wh);
	keys("41 41u");
	menu_pick(4);                                       /* Новая, Отменить ход, по одной, по три, Рекорды */
	check("«Рекорды…»: its dialog", win_of("Рекорды", 328, 120), 1);
	shot("k7", wx, wy, ww, wh);
	keys("40 40u");
	for (int k = 0; k < 100 && __mv_wm_titled("Рекорды"); k++) quiet(20);
	check("  Enter: closed", __mv_wm_titled("Рекорды"), 0);
	win_of("Косынка", 618, 514);                       /* wx, wy: the game's window again */
	cfg_lines(0);
	check("  games.cfg written at the win (not only at the end)", strstr(cfgtext, "cards.best0 = 7 ") != 0, 1);
	keys("224 29 29u 224u");                            /* Ctrl+Z after the win */
	cc_undo(&K);
	for (int k = 0; k < 40 && num("state") != CC_PLAY; k++) quiet(50);
	check("Ctrl+Z after the win: playing, the box and its button gone", num("state") * 10 + num("again") + same() * 100, 100 + CC_PLAY * 10);
	int kc = CC_COL;
	while (kc < CC_PILES && cc_home_of(&K, kc) < 0) kc++;
	quiet(500);
	dclick_top(kc);
	cc_move(&K, kc, 1, cc_home_of(&K, kc));
	for (int k = 0; k < 100 && num("state") != CC_WON; k++) quiet(50);
	check("  the king home again: won, no new record, the button back", num("state") * 10 + num("record") + num("again") * 100 + same() * 1000,
	      1100 + CC_WON * 10);
	click_at(wx + 1 + 618 / 2, wy + 25 + 262);           /* «Новая игра» on the box */
	for (int k = 0; k < 40 && num("state") != CC_READY; k++) quiet(50);
	check("«Новая игра» on the box: a new deal, no moves, the button gone", num("state") * 100 + num("moves") * 10 + num("again"), CC_READY * 100);
	cc_new_order(&K, 1, K_ord);
	check("  the easy deck dealt again (CARDS_ORDER)", same(), 1);
	point(wx + ww / 2, wy + wh + 30 < 600 ? wy + wh + 30 : 599, 0);
	shot("k8", wx, wy, ww, wh);
	close_app();
	check("Ctrl+W: ended", __mv_alive(app), 0);
	cfg_lines(1);
	check("  the record of draw 1: 7 s, 2026-12-11", strstr(cfgtext, "cards.best0 = 7 20261211\n") != 0, 1);
end:
	cc_free(&K);
	say("B1CARDS END %d WRONG\n", bad);
	__mv_wm_quit(0);
	__mv_fs_quit();
	return 0;
}
