/* A Malvina OS program from the template: a window with a text and two buttons; «Ещё» counts, «Закрыть», Esc or the
 * window's close button end it. */
#include <stdio.h>
#include "exec.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"

#define W 300
#define H 120

int main(void)
{
	struct mv_win_new n = { .size = sizeof n, .title = "Hello", .x = MV_WIN_CENTER, .y = MV_WIN_CENTER, .w = W, .h = H,
	                        .flags = MV_WIN_DECOR, .format = MV_FMT_RGB565, .alpha = 255 };
	mv_win_t *w = mv_win_open(&n);
	if (!w) return 1;
	mv_fill(mv_win_surface(w), 0, 0xFFF7F7F7u);         /* the page: the elements are drawn on it */
	mv_ui_t *u = mv_ui_new(w);
	if (!u) return 1;

	struct mv_ui_item label = { .size = sizeof label, .kind = MV_UI_LABEL, .x = 16, .y = 20, .w = W - 32,
	                            .text = "Привет! Hello from a Malvina program." };
	struct mv_ui_item more = { .size = sizeof more, .kind = MV_UI_BUTTON, .flags = MV_UI_DEFAULT,
	                           .x = W - 196, .y = H - 44, .w = 84, .text = "Ещё" };
	struct mv_ui_item close = { .size = sizeof close, .kind = MV_UI_BUTTON, .flags = MV_UI_CANCEL,
	                            .x = W - 100, .y = H - 44, .w = 84, .text = "Закрыть" };
	int32_t id_label = mv_ui_add(u, &label), id_more = mv_ui_add(u, &more), id_close = mv_ui_add(u, &close);
	mv_ui_draw(u);
	mv_win_update(w, 0);

	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	int count = 0;
	for (;;) {
		int got = mv_event(&e, mv_ui_timeout(u));        /* 1 an event, 0 the set's tick, < 0 Ctrl+C */
		if (got < 0) break;
		if (mv_ui_event(u, got ? &e : 0, &a) == 1 && a.what == MV_UI_PRESS) {
			if (a.id == id_close) break;
			if (a.id == id_more) {
				char t[48];
				snprintf(t, sizeof t, "«Ещё» нажата: %d", ++count);
				mv_ui_text(u, id_label, t);       /* the element draws itself again */
			}
		}
		if (got && e.type == MV_EV_CLOSE) break;
	}
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
