/* Malvina OS: the starters of the demos, /disk/Programs/Demos (О57.10): Shick.mvx, Lora.mvx (О58), TechDemo.mvx. A demo itself is a program
 * for the bare machine (MVX1, dos mv_boot, OS-API 91): it takes the whole machine, so this window asks first. One source, a program for
 * each demo (-DDEMO_SHICK / -DDEMO_LORA / -DDEMO_TECH); the texts are in one catalog. Enter or "Start", Esc or "Cancel". */
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "locale.h"
#include "l10n.h"
#include "os/mvx2info.h"

#define C_TEXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM  TH(0xFF6E747Eu, TD_DIM)
#define W 452
#define H 176
static mv_catalog_t *l10n_cat;
#ifdef DEMO_SHICK
#define NAME "Shick Megademo"
#define CAT  "demos"
#define BODY "/disk/System/Games/shick.mvx"
#define DATA "/disk/System/Games/shick.dat"
#define L1 T(20, "Shock Megademo for the ZX Spectrum (E.S.I., 1992),")
#define L2 T(21, "drawn and played anew: eight parts, MIDI music.")
#elif defined DEMO_LORA
#include "lora.h"                         /* its texts, for a catalog of its own: demos.cat is the package shick's */
#else
#define NAME "Malvina Tech Demo"
#define CAT  "techdemo"                 /* the same file under a name of its own: demos.cat is the package shick's, this comes with the system */
#define BODY "/disk/System/Games/malvdemo.mvx"
#define L1 T(30, "What the machine can do: about four minutes of pictures")
#define L2 T(31, "and music by MIDI.")
#endif

static mv_win_t *w; static mv_ui_t *u; static mv_font_t *r13, *b13, *b16;
static void fonts(void) { th_font(&r13, 0, 13, 0); th_font(&b13, 0, 13, MV_FONT_BOLD); if (!b16) b16 = mv_font_open(0, 16, MV_FONT_BOLD); }
static uint16_t icon[48 * 48];
static void paint(void)
{
	mv_ui_draw(u);
	mv_surface_t *s = mv_win_surface(w), *t = mv_surface_new(48, 48, MV_FMT_ARGB4444, 0);
	if (t) { mv_put(t, 0, 0, icon, 48, 48, 96, MV_FMT_ARGB4444); mv_blend(s, 16, 16, t, 0); mv_sync(); mv_surface_free(t); }
	mv_text(s, b16 ? b16 : b13, 80, 30, NAME, -1, C_TEXT);
	mv_text(s, r13, 80, 52, L1, -1, C_TEXT);
	mv_text(s, r13, 80, 70, L2, -1, C_TEXT);
	mv_text(s, r13, 80, 94, T(2, "Space: the next part. Esc: back to Malvina."), -1, C_DIM);
	mv_text(s, r13, 80, 112, T(3, "Malvina closes: what is not saved is lost."), -1, C_DIM);
	mv_win_update(w, 0);
}
static int32_t button(const char *t, int32_t *x, uint16_t flags)
{
	int32_t bw = mv_text_width(b13, t, -1) + 28;
	if (bw < 90) bw = 90;
	*x -= bw;
	struct mv_ui_item it = { sizeof it, MV_UI_BUTTON, flags, (int16_t)*x, H - 38, (int16_t)bw, 0 };
	it.text = t;
	*x -= 10;
	return mv_ui_add(u, &it);
}
int main(int argc, char **argv)
{
	(void)argc;
	th_take();
	l10n_cat = mv_cat_open(CAT);
	fonts();
	if (!r13 || !b13) return 1;
	mv_app_name(NAME);
	mvx2_info(argv[0], 0, 0, 0, icon);
	struct mv_win_new wn = { sizeof wn, NAME, MV_WIN_CENTER, MV_WIN_CENTER, W, H, MV_WIN_DECOR | MV_WIN_DIALOG | MV_WIN_HIDDEN, MV_FMT_RGB565, 255, 0, 0 };
	if (!(w = mv_win_open(&wn)) || !(u = mv_ui_new(w))) return 1;
	int32_t x = W - 14, start = button(T(4, "Start"), &x, MV_UI_DEFAULT), cancel = button(T(5, "Cancel"), &x, MV_UI_CANCEL);
	mv_win_opens(w, 1);
	paint();
	mv_win_show(w, 2);
	int32_t box = -1;                       /* the trouble's window */
	for (;;) {
		struct mv_event e = { .size = sizeof e };
		struct mv_ui_act a = { .size = sizeof a };
		int got = mv_event(&e, mv_ui_timeout(u)) == 1;
		if (th_new()) { fonts(); paint(); }
		int r = mv_ui_event(u, got ? &e : 0, &a);
		if (got && e.type == MV_EV_CLOSE && e.win == w) return 0;
		if (r != 1 || a.what != MV_UI_PRESS) continue;
		if (box >= 0) { if (a.id == box) box = -1; continue; }
		if (a.id == cancel) return 0;
		if (a.id != start) continue;
		int32_t why = 0;
#ifdef DATA
		struct mv_stat st = { .size = sizeof st };
		why = mv_stat(DATA, &st);
#endif
		if (why >= 0) why = mv_boot(BODY);  /* does not come back, unless it cannot */
		char s[200]; const char *b[] = { "OK" };
		snprintf(s, sizeof s, T(6, "The demo does not start (%d). Install it again from the Catalogue of programs."), (int)why);
		box = mv_ui_alert(u, NAME, s, b, 1);
	}
}
