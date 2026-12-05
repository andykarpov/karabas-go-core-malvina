/* О4.7 o4ui: a real program (MVX2, from the pack via mv_exec) that reaches ui only through its slot table
 * (library 8): a window, a set, a button and a field, values and text back, freed. Exit code 0, or the step
 * that went wrong. */
#include <string.h>
#include "exec.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"

int main(void)
{
	struct mv_win_new n = { sizeof n, "uiprog", 500, 300, 200, 100, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *w = mv_win_open(&n);
	if (!w) return 2;
	mv_ui_t *u = mv_ui_new(w);
	if (!u) return 3;
	struct mv_ui_item b = { sizeof b, MV_UI_BUTTON, MV_UI_DEFAULT, 10, 60, 80, 0 };
	b.text = "OK";
	struct mv_ui_item f = { sizeof f, MV_UI_FIELD, 0, 10, 10, 180, 0 };
	f.text = "текст";
	if (mv_ui_add(u, &b) != 1 || mv_ui_add(u, &f) != 2) return 4;
	mv_ui_draw(u);
	char t[32];
	if (mv_ui_text_get(u, 2, t, sizeof t) != 10 || strcmp(t, "текст")) return 5;
	if (mv_ui_set(u, 1, 5) || mv_ui_get(u, 1) != 5) return 6;
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
