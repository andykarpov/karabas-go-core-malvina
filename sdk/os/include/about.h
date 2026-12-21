/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS (О31): the window "About" of a program, the same in all of them (docs/sketches/o31-about.png, A): the icon and
 * the version from the program's own file (mkmvx2.py --icon, --version), the name, what it is, whose work is in it, the
 * licence, OK. As wide as its longest line. Closed by OK, Enter, Esc and the cross.
 *
 *	static const char *const what[] = { "Pictures: PNG, BMP", 0 };          one line each, the texts by T() when it is called
 *	mv_about_show(&(struct mv_about){ .title = T(5, "About"), .name = T(0, "Paint"), .version = T(6, "Version %s"), .what = what });
 *
 * It waits for the window's end; tick: what the program goes on doing meanwhile. Not a slot of the OS: the code is in the
 * program, whose theme and font (mv_look) it takes by itself. */
#ifndef MV_ABOUT_H
#define MV_ABOUT_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "os/mvx2.h"

struct mv_about {
	const char *title, *name;       /* the window's title; the program's name */
	const char *version;            /* "Version %s"; the file has none: no such line */
	const char *const *what;        /* what it is: lines up to a 0 */
	const char *const *more;        /* whose work is in it (dim): lines up to a 0; NULL: none */
	const char *tail;               /* whose program, the year, the licence; NULL: Malvina's */
	uint32_t (*tick)(int got);      /* after each event (got 1) or wait (0): the longest wait from now, us; NULL: none */
};

/* the program's own file: its icon (48 x 48, malloc) and its version's text ("": none) */
static __attribute__((unused)) uint16_t *mv_about_file(char *ver, uint32_t size)
{
	char p[256];
	struct mvx2_header h;
	uint16_t *px = 0;
	ver[0] = 0;
	if (mv_proc_path(mv_task_self(), p, sizeof p) <= 0) return 0;
	int32_t fd = mv_open(p, MV_O_RDONLY, 0);
	if (fd < 0) return 0;
	if (mv_read(fd, &h, sizeof h) == (int32_t)sizeof h && h.magic == MVX2_MAGIC) {
		uint32_t n = h.strings_size < sizeof p - 1 ? h.strings_size : sizeof p - 1;   /* the name, the version */
		if (mv_seek(fd, h.header_size + h.image_size + 4 * h.reloc_count + 8 * h.import_count + 4 * h.require_count, 0, 0) == 0 &&
		    mv_read(fd, p, n) == (int32_t)n) {
			p[n] = 0;
			uint32_t k = (uint32_t)strlen(p) + 1;
			if (k < n) snprintf(ver, size, "%s", p + k);
		}
		if (h.icon && (px = malloc(48 * 48 * 2)) != 0 &&
		    (mv_seek(fd, h.icon, 0, 0) || mv_read(fd, px, 48 * 48 * 2) != 48 * 48 * 2)) { free(px); px = 0; }
	}
	mv_close(fd);
	return px;
}

static __attribute__((unused)) void mv_about_show(const struct mv_about *a)
{
	static const char *const none[] = { 0 };
	const char *const *part[2] = { a->what ? a->what : none, a->more ? a->more : none };
	const char *tail = a->tail ? a->tail : "Malvina, 2026 · GPL 3.0";
	char v[32], ver[64];
	uint16_t *px = mv_about_file(v, sizeof v);
	snprintf(ver, sizeof ver, a->version && v[0] ? a->version : "", v);
	int again;
	do {                                    /* once more: the system's look changed under it */
		struct mv_look k = { .size = sizeof k };
		mv_look(&k);
		uint32_t fpx = k.small ? 11 : 13;
		mv_font_t *f = mv_font_open(0, fpx, 0), *b = mv_font_open(0, fpx, MV_FONT_BOLD);
		mv_color_t txt = k.dark ? 0xFFE0E7F2u : 0xFF1E2228u, dim = k.dark ? 0xFF94A3BAu : 0xFF606874u;
		int32_t ww = 338, hh = 128 + 18, t;     /* the tail's line is always there */
		if ((t = 80 + mv_text_width(f, tail, -1) + 20) > ww) ww = t;
		if ((t = 80 + mv_text_width(b, a->name, -1) + 20) > ww) ww = t;
		for (int p = 0; p < 2; p++)
			for (int i = 0; part[p][i]; i++) {
				if ((t = 80 + mv_text_width(f, part[p][i], -1) + 20) > ww) ww = t;
				hh += p && !i ? 24 : 18;
			}
		struct mv_win_new n = { sizeof n, a->title, MV_WIN_CENTER, MV_WIN_CENTER, ww, hh, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
		mv_win_t *d = mv_win_open(&n);
		if (!d) break;
		mv_ui_t *u = mv_ui_new(d);
		mv_surface_t *s = mv_win_surface(d);
		int32_t ok = -1;
		if (s) mv_fill(s, 0, k.dark ? 0xFF212839u : 0xFFF7F7F7u);
		if (u) {
			struct mv_ui_item it = { sizeof it, MV_UI_BUTTON, MV_UI_DEFAULT | MV_UI_CANCEL, ww - 104, hh - 38, 90, 0, 0, 0, 0, "OK", 0, 0, 0, 0, 0 };
			ok = mv_ui_add(u, &it);
			mv_ui_draw(u);
		}
		if (s) {
			mv_surface_t *ic = px ? mv_surface_new(48, 48, MV_FMT_ARGB4444, 0) : 0;
			if (ic) {
				mv_put(ic, 0, 0, px, 48, 48, 96, MV_FMT_ARGB4444);
				mv_blend(s, 16, 16, ic, 0);
				mv_surface_free(ic);
			}
			mv_text(s, b, 80, 30, a->name, -1, txt);
			mv_text(s, f, 80, 48, ver, -1, dim);
			int32_t y = 74;
			for (int p = 0; p < 2; p++)
				for (int i = 0; part[p][i]; i++, y += 18) {
					if (p && !i) y += 6;
					mv_text(s, f, 80, y, part[p][i], -1, p ? dim : txt);
				}
			mv_text(s, f, 80, y, tail, -1, dim);
			mv_win_update(d, 0);
		}
		struct mv_event e = { .size = sizeof e };
		struct mv_ui_act act = { .size = sizeof act };
		uint32_t most = a->tick ? a->tick(1) : MV_FOREVER;
		for (again = 0;;) {
			uint32_t w = u ? mv_ui_timeout(u) : MV_FOREVER;
			int got = mv_event(&e, w < most ? w : most) == 1;
			if (a->tick) most = a->tick(got);
			if (got && e.type == MV_EV_CLOSE) break;        /* the program's window too: the next one is for the program */
			if (got && e.win != d) continue;                /* modal */
			if (got && e.type == MV_EV_LOOK) { again = 1; break; }
			if (got && e.type == MV_EV_KEY_DOWN && (e.key == 0x29 || e.key == 0x28)) break;
			if (u && mv_ui_event(u, got ? &e : 0, &act) == 1 && act.id == ok && act.what == MV_UI_PRESS) break;
		}
		if (u) mv_ui_free(u);
		mv_win_close(d);
	} while (again);
	free(px);
}
#endif
