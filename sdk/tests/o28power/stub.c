/* О28 o28power: a program asked to close. argv[1]: quick - closes; ask - asks first (a dialog: y - closes, n - stays); old - a
 * dialog is open already, and the window's own close is lost while it is; hung - does not answer; slow - as ask, but y: the
 * question gone, 4 s of work (a file written, say) before it ends */
#include <string.h>
#include "exec.h"
#include "gfx.h"
#include "wm.h"

static mv_win_t *win(const char *t, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t f)
{
	struct mv_win_new n = { sizeof n, t, x, y, w, h, MV_WIN_DECOR | f, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *v = mv_win_open(&n);
	if (v) { mv_fill(mv_win_surface(v), 0, 0xFFC0D0E0u); mv_win_update(v, 0); }
	return v;
}
int main(int argc, char **argv)
{
	const char *m = argc > 1 ? argv[1] : "quick";
	int32_t k = m[0] == 'q' ? 0 : m[0] == 'a' || m[0] == 's' ? 1 : m[0] == 'o' ? 2 : 3;
	mv_app_name(m);
	mv_win_t *w = win(m, 60 + 40 * k, 60 + 40 * k, 300, 160, 0), *d = k == 2 ? win("old dialog", 240, 160, 200, 80, MV_WIN_DIALOG) : 0;
	struct mv_event e = { .size = sizeof e };
	while (k == 3) mv_sleep_us(1000000);
	while (mv_event(&e, MV_FOREVER) == 1) {
		if (d) {                                /* the dialog's own loop: what is not its is lost */
			if (e.win != d) continue;
			if (e.type == MV_EV_KEY_DOWN && e.key == 0x1C) {
				if (m[0] == 's') { mv_win_close(d); mv_sleep_us(4000000); }
				return 0;
			}
			if (e.type == MV_EV_CLOSE || (e.type == MV_EV_KEY_DOWN && e.key == 0x11)) { mv_win_close(d); d = 0; }
			continue;
		}
		if (e.win != w || e.type != MV_EV_CLOSE) continue;
		if (k != 1) return 0;
		d = win("ask question", 240, 160, 200, 80, MV_WIN_DIALOG);
	}
	return 0;
}
