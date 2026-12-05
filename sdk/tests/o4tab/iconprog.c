/* О4.7 o4tab, correction 52: a real program (MVX2 with an icon, from the pack via mv_exec) with one window,
 * built twice: "Рисовалка" and "Часы" (TITLE, X, Y, W, H, COLOUR from the Makefile). The content as the
 * test's own clients paint it (decocheck.py's): its colour, a red square at one corner, a blue at the other.
 * Waits until it is killed or its window closed. */
#include "exec.h"
#include "gfx.h"
#include "wm.h"

int main(void)
{
	struct mv_win_new n = { sizeof n, TITLE, X, Y, W, H, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *w = mv_win_open(&n);
	if (!w) return 2;
	mv_surface_t *s = mv_win_surface(w);
	mv_fill(s, 0, COLOUR);
	mv_fill(s, &(mv_rect_t){ -5, -5, 20, 20 }, 0xFFC03020u);
	mv_fill(s, &(mv_rect_t){ W - 10, H - 10, 40, 40 }, 0xFF2060C0u);
	mv_win_update(w, 0);
	struct mv_event e = { .size = sizeof e };
	for (;;)
		if (mv_event(&e, MV_FOREVER) == 1 && e.type == MV_EV_CLOSE) break;   /* its close button (the demo) */
	mv_win_close(w);
	return 0;
}
