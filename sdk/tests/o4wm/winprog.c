/* О4.2 o4wm: a real program (MVX2, from the pack via mv_exec) with a window: gfx and wm through their
 * slot tables. argv: x y colour (hex) end|stay|key. end: returns with its window open; stay: keeps it
 * until killed; key (О4.3, from /disk): waits for a key, its HID code is the exit code. Else the exit
 * code: 0, or what went wrong. */
#include <stdlib.h>
#include "exec.h"
#include "gfx.h"
#include "wm.h"

int main(int argc, char **argv)
{
	if (argc < 5) return 1;
	int32_t x = atoi(argv[1]), y = atoi(argv[2]);
	uint32_t c = (uint32_t)strtoul(argv[3], 0, 16);
	struct mv_win_new n = { sizeof n, "winprog", x, y, 180, 120, MV_WIN_SHADOW | MV_WIN_HIDDEN, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *w = mv_win_open(&n);
	if (!w) return 2;
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return 3;
	mv_fill(s, 0, 0xFF000000u | c);
	for (int i = 0; i < 120; i += 8) mv_line(s, 0, i, 179, 119 - i, 0xFFFFFFFFu);
	mv_frame(s, &(mv_rect_t){ 0, 0, 180, 120 }, 0xFF000000u);
	mv_sync();
	mv_win_update(w, 0);
	if (mv_win_show(w, 2)) return 7;     /* shown once drawn: its layer means "drawn" */
	mv_rect_t r;
	if (mv_win_rect(w, &r, 0) || r.x != x || r.y != y || r.w != 180) return 4;
	if (argv[4][0] == 's') for (;;) mv_sleep_us(1000000);
	if (argv[4][0] == 'k') {
		struct mv_event e = { .size = sizeof e };
		while (mv_event(&e, MV_FOREVER) == 1)
			if (e.type == MV_EV_KEY_DOWN) return e.win == w ? (int)e.key : 5;
		return 6;
	}
	return 0;
}
