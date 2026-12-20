/* Malvina OS: /disk/System/Apps.mvx, "Все программы…" of the sign's menu (OS-API 61; sketch o6-launch.png B):
 * the programs of /disk/Programs and of its directories (Б1.9: Games; one level) (the menu's: .mvx files that are
 * MVX2 programs, by their names) in a grid,
 * their icons 48 or 32 (Вид), the common one for a program without its own; a double click, Enter or
 * Файл > Запустить starts the selected one detached and the window closes; Esc or the close button: closed. */
#include <string.h>
#include <strings.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "os/mvx2info.h"
#include "locale.h"
#include "l10n.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-const-variable"
#include "../../os/wm/desk.h"           /* desk_win48: the common icon */
#pragma GCC diagnostic pop

#define PMAX 256
#define CW 454                          /* the content (the sketch's window 456 x 330) */
#define CH 304
#define LINE_Y (CH - 44)
#define LINE_C 0xFFD6DAE0u
#define K_ESC 0x29

static char path[PMAX][48], name[PMAX][32];
static int np;
static uint16_t big[48 * 48];
static uint16_t small[32 * 32];
static mv_surface_t *ic48, *ic32;

/* 48 -> 32: each 3 x 3 to 2 x 2, the middle row / column half in each (weights 2:1 / 1:2 each way, 4 taps 4 2 2 1);
 * the 4 taps of one alpha (most of an icon): that alpha, a colour sum * rec[9] >> 15 (a table, no multiplication);
 * else alpha sum * rec[9] >> 15, a colour alpha-weighted: sum * rec[alpha sum] >> 15; rec = 32768 / n rounded */
static uint16_t rec[136];
static uint8_t am[16][16], d9[136];      /* alpha * colour; a sum of weights 9 -> its mean */
static void third(const uint16_t *s, uint16_t *d)
{
	if (!rec[1]) {
		for (int k = 1; k < 136; k++) rec[k] = (uint16_t)((32768 + k / 2) / k);
		for (int a = 0; a < 16; a++) for (int c = 0; c < 16; c++) am[a][c] = (uint8_t)(a * c);
		for (int k = 0; k < 136; k++) d9[k] = (uint8_t)(((uint32_t)k * rec[9] + 16384) >> 15);
	}
	static const uint8_t sh[4] = { 2, 1, 1, 0 };
	for (int y = 0; y < 32; y++)
		for (int x = 0; x < 32; x++) {
			const uint16_t *p = s + (y / 2 * 3 + (y & 1)) * 48 + x / 2 * 3 + (x & 1);   /* the 2 x 2 taps: the corner one weight 2 x 2 */
			uint16_t q[4] = { p[(x & 1) ? 1 : 0], p[(x & 1) ? 0 : 1], p[48 + ((x & 1) ? 1 : 0)], p[48 + ((x & 1) ? 0 : 1)] };
			if (y & 1) { uint16_t t = q[0]; q[0] = q[2]; q[2] = t; t = q[1]; q[1] = q[3]; q[3] = t; }
			uint16_t a0 = q[0] & 0xF000;
			if (a0 == (q[1] & 0xF000) && a0 == (q[2] & 0xF000) && a0 == (q[3] & 0xF000)) {   /* one alpha */
				if (!a0) { d[y * 32 + x] = 0; continue; }
				uint16_t sr = 0, sg = 0, sb = 0;
				for (int i = 0; i < 4; i++) { sr += (uint16_t)((q[i] >> 8 & 15) << sh[i]); sg += (uint16_t)((q[i] >> 4 & 15) << sh[i]); sb += (uint16_t)((q[i] & 15) << sh[i]); }
				d[y * 32 + x] = (uint16_t)(a0 | d9[sr] << 8 | d9[sg] << 4 | d9[sb]);
				continue;
			}
			uint16_t sa = 0, sr = 0, sg = 0, sb = 0;
			for (int i = 0; i < 4; i++) {
				const uint8_t *m = am[q[i] >> 12];
				sa += (uint16_t)((q[i] >> 12) << sh[i]);
				sr += (uint16_t)(m[q[i] >> 8 & 15] << sh[i]); sg += (uint16_t)(m[q[i] >> 4 & 15] << sh[i]); sb += (uint16_t)(m[q[i] & 15] << sh[i]);
			}
			uint16_t r = rec[sa];
			d[y * 32 + x] = (uint16_t)(d9[sa] << 12 | ((uint32_t)sr * r + 16384) >> 15 << 8 |
			                           ((uint32_t)sg * r + 16384) >> 15 << 4 | ((uint32_t)sb * r + 16384) >> 15);
		}
}

static int card;                        /* О23.4: a pass over /sd2/malvina/Programs, its files under the names of /disk/Programs (fs reads them so) */
static void scan_dir(const char *dir, int top)   /* top: /disk/Programs, its directories passed too (one level; Б1.9) */
{
	struct mv_dirent de = { .size = sizeof de };
	char sub[4][16];
	int ns = 0;
	size_t dl = strlen(dir);
	char real[64] = "/sd2/malvina";
	strcpy(real + 12, dir + 5);
	int32_t d = mv_opendir(card ? real : dir);
	if (d < 0) return;
	while (np < PMAX && mv_readdir(d, &de) == 0) {
		size_t l = strlen(de.name);
		if ((de.mode & MV_S_IFMT) == MV_S_IFDIR) {
			if (top && de.name[0] != '.' && l < sizeof sub[0] && ns < 4) memcpy(sub[ns++], de.name, l + 1);
			continue;
		}
		if (l < 5 || (strcmp(de.name + l - 4, ".mvx") && strcmp(de.name + l - 4, ".MVX")) || dl + 1 + l + 1 > sizeof path[0]) continue;
		memcpy(path[np], dir, dl); path[np][dl] = '/';
		memcpy(path[np] + dl + 1, de.name, l + 1);
		int had = 0;
		for (int i = 0; i < np && !had; i++) had = !strcasecmp(path[i], path[np]);
		if (had) continue;              /* on both */
		if (mvx2_info(path[np], name[np], sizeof name[0], 0, 0) < 0) continue;   /* not a program */
		int k = np++;                   /* in by name */
		while (k > 0 && strcmp(name[k - 1], name[k]) > 0) {
			char t[48];
			memcpy(t, name[k], 32); memcpy(name[k], name[k - 1], 32); memcpy(name[k - 1], t, 32);
			memcpy(t, path[k], 48); memcpy(path[k], path[k - 1], 48); memcpy(path[k - 1], t, 48);
			k--;
		}
	}
	mv_close(d);
	for (int j = 0; j < ns; j++) {          /* after: one directory open at a time */
		char p[40];
		size_t l = strlen(sub[j]);
		memcpy(p, dir, dl); p[dl] = '/'; memcpy(p + dl + 1, sub[j], l + 1);
		scan_dir(p, 0);
	}
}
static void scan(void) { scan_dir("/disk/Programs", 1); card = 1; scan_dir("/disk/Programs", 1); card = 0; }   /* the programs of /disk/Programs and of its directories, all by name */

/* the icons: 16 a row (OS-API 61: the side = the width / 16); 48 at the start from the files, 32 from them when first asked for */
static const uint16_t *icon48(int k)
{
	mvx2_info(path[k], 0, 0, 0, big);
	for (int i = 0; i < 48 * 48; i++) if (big[i]) return big;
	return desk_win48;
}
static mv_surface_t *icons(int side)
{
	uint32_t rows = np ? (uint32_t)(np + 15) / 16 : 1;
	mv_surface_t *ic = mv_surface_new((uint32_t)side * 16, (uint32_t)side * rows, MV_FMT_ARGB4444, 0);
	for (int k = 0; ic && k < np; k++) {
		const uint16_t *s = big;        /* 32: from the 48 already made (no disk) */
		if (side == 48) s = icon48(k);
		else mv_get(ic48, &(mv_rect_t){ (int16_t)(48 * (k % 16)), (int16_t)(48 * (k / 16)), 48, 48 }, big, 96);
		if (side == 32) third(s, small);
		mv_put(ic, side * (k % 16), side * (k / 16), side == 32 ? small : s, (uint32_t)side, (uint32_t)side, (uint32_t)side * 2, MV_FMT_ARGB4444);
	}
	return ic;
}

enum { M_RUN = 11, M_CLOSE, M_BIG = 21, M_SMALL };
static mv_catalog_t *l10n_cat;          /* О6.3: the texts' catalog "apps" (ru: apps/apps/ru.cat) */
static struct mv_menu_item menu[] = {  /* the texts at the start */
	{ 0, 0, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_RUN, 0, 1, 0, 0, 0, 0, 0 },
	{ 0, 0, MV_MENU_SEP, 1, 0, 0, 0, 0, 0 },
	{ 0, M_CLOSE, 0, 1, 0, 0x1A, MV_MOD_CTRL, 0, 0 },
	{ 0, 0, 0, 0, 0, 0, 0, 0, 0 },
	{ 0, M_BIG, MV_MENU_CHECKED, 1, 0, 0x1E, MV_MOD_CTRL, 0, 0 },
	{ 0, M_SMALL, 0, 1, 0, 0x1F, MV_MOD_CTRL, 0, 0 },
};

static mv_win_t *w;
static mv_ui_t *u;
static int32_t grid;
static void line(void)
{
	mv_fill(mv_win_surface(w), &(mv_rect_t){ 0, LINE_Y, CW, 1 }, LINE_C);
	mv_win_update(w, &(mv_rect_t){ 0, LINE_Y, CW, 1 });
}
static int run(int32_t k)              /* started: 1 (the window closes) */
{
	if (k < 0 || k >= np) return 0;
	const char *av[2] = { path[k], 0 };
	struct mv_exec x = { sizeof x, path[k], av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	if (mv_exec(&x) > 0) return 1;
	static const char *const ok[] = { "OK" };
	mv_ui_alert(u, T(0, "Programs"), T(1, "The program did not start."), ok, 1);
	return 0;
}
static void size(int big48)
{
	if (!big48 && !ic32 && !(ic32 = icons(32))) return;   /* no video memory: 48 stays */
	mv_ui_icons(u, grid, big48 ? ic48 : ic32);
	mv_win_menu_state(w, M_BIG, big48 ? MV_MENU_CHECKED : 0);
	mv_win_menu_state(w, M_SMALL, big48 ? 0 : MV_MENU_CHECKED);
}

int main(void)
{
	l10n_cat = mv_cat_open("apps");
	menu[0].text = T(10, "File");
	menu[1].text = T(11, "Run");
	menu[3].text = T(12, "Close");
	menu[4].text = T(13, "View");
	menu[5].text = T(14, "Large icons");
	menu[6].text = T(15, "Small icons");
	scan();
	struct mv_win_new n = { sizeof n, T(0, "Programs"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH,
	                        MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_SHADOW, MV_FMT_RGB565, 255, 0, 0 };
	if (!(ic48 = icons(48)) || !(w = mv_win_open(&n)) || !(u = mv_ui_new(w))) return 1;
	mv_win_menu(w, menu, sizeof menu / sizeof menu[0]);
	struct mv_ui_item g = { sizeof g, MV_UI_GRID, MV_UI_PLAIN, 0, 0, CW, LINE_Y - 2, 0, 0, 0, "", 0, np ? 0 : -1, 0, 0 };
	grid = mv_ui_add(u, &g);
	struct mv_ui_item h = { sizeof h, MV_UI_LABEL, MV_UI_OFF, 16, CH - 30, 0, 0, 0, 0, 0,
	                        np ? T(2, "A double click or Enter: run") : T(3, "No programs in /disk/Programs"), 0, 0, 0, 0 };
	mv_ui_add(u, &h);
	static struct mv_ui_row rows[PMAX];
	for (int k = 0; k < np; k++) rows[k] = (struct mv_ui_row){ name[k], 0, k, 0 };
	mv_ui_rows(u, grid, rows, (uint32_t)np);
	size(1);
	if (!np) mv_win_menu_state(w, M_RUN, MV_MENU_OFF);
	mv_ui_focus(u, grid);
	mv_ui_draw(u);
	line();
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	for (;;) {
		int got = mv_event(&e, mv_ui_timeout(u)) == 1;
		int r = got ? mv_ui_event(u, &e, &a) : mv_ui_event(u, 0, &a);
		if (got && e.type == MV_EV_CLOSE && e.win == w) break;
		if (got && e.type == MV_EV_KEY_DOWN && e.key == K_ESC && !e.mods) break;
		if (got && e.type == MV_EV_MENU) {
			if (e.key == M_CLOSE) break;
			if (e.key == M_RUN && run(mv_ui_get(u, grid))) break;
			if (e.key == M_BIG || e.key == M_SMALL) size(e.key == M_BIG);
		}
		if (r == 1 && a.what == MV_UI_ENTER && a.id == grid && run(a.value)) break;
	}
	mv_ui_free(u);
	mv_win_close(w);
	mv_surface_free(ic48);
	if (ic32) mv_surface_free(ic32);
	return 0;
}
