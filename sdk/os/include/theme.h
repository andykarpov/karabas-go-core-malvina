/* Malvina OS (О27, OS-API 95): the theme and the small font for what a program draws itself (ui draws its elements in them).
 *
 *	th_take();                      at the start, before the first drawing
 *	if (th_new()) { the fonts opened again; mv_ui_draw(u); the rest drawn again; }      in the main loop, after mv_event
 *	#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)      a colour: the light theme's, the dark one's
 *	th_font(&r13, 0, 13, 0);        11 pixels with the small font (10 for 12 and 11; larger ones stay)
 *
 * MV_EV_LOOK wakes the loop. th_new asks and does not wait for the event, so a change while a dialog had its own loop is not lost.
 *
 * A program that never calls mv_look is drawn as before: light, the normal font, whatever the system's look is. */
#ifndef MV_THEME_H
#define MV_THEME_H
#include "gfx.h"
#include "wm.h"
static __attribute__((unused)) struct mv_look th_look = { .size = sizeof(struct mv_look) };
static __attribute__((unused)) void th_take(void) { th_look.size = sizeof th_look; mv_look(&th_look); }
/* 1: another theme or font since the last time */
static __attribute__((unused)) int th_new(void)
{
	uint32_t d = th_look.dark, s = th_look.small;
	th_take();
	return d != th_look.dark || s != th_look.small;
}
#define TH(l_, d_) (th_look.dark ? (d_) : (l_))
#define TH_PX(n) ((uint32_t)(!th_look.small ? (n) : (n) == 13 ? 11 : (n) == 12 || (n) == 11 ? 10 : (n)))
static __attribute__((unused)) void th_font(mv_font_t **f, const char *family, uint32_t px, uint32_t flags)
{
	mv_font_t *n = mv_font_open(family, family ? px : TH_PX(px), flags);     /* a text in columns (Malvina Mono) keeps its size */
	if (n) *f = n;
}
/* the dark theme's colours, as ui has them (docs/sketches/o27_look.py) */
#define TD_PAGE  0xFF212839u            /* a window's ground */
#define TD_FIELD 0xFF101829u            /* a field, a list */
#define TD_SIDE  0xFF182031u            /* a side list, a scroll bar's track */
#define TD_TXT   0xFFE0E7F2u
#define TD_MID   0xFFB8C4D6u            /* a header's text */
#define TD_DIM   0xFF94A3BAu            /* a second line */
#define TD_OFF   0xFF74839Bu
#define TD_SEP   0xFF364358u            /* a line between parts */
#define TD_LINE  0xFF50607Au            /* a frame */
#define TD_ACC   0xFF6E96DCu            /* the accent as a text or a line (a filled one stays 0xFF3C5A8C) */
#define TD_SEL   0xFF2E446Au            /* a selection under the normal text */
#define TD_THUMB 0xFF56667Fu
/* a small picture (ARGB4444, up to 24 x 24: a sign, a tool) drawn for a light ground: its dark greys light in the dark
 * theme, its colours as they are. Put again at a new look. */
static __attribute__((unused)) void th_put(mv_surface_t *s, int32_t x, int32_t y, const uint16_t *px, uint32_t n)
{
	static uint16_t b[24 * 24];
	if (th_look.dark && n <= 24) {
		for (uint32_t i = 0; i < n * n; i++) {
			uint32_t v = px[i], r = v >> 8 & 15, g = v >> 4 & 15, c = v & 15, hi = r > g ? r : g, lo = r < g ? r : g;
			if (c > hi) hi = c;
			if (c < lo) lo = c;
			b[i] = (uint16_t)(hi <= 8 && hi - lo <= 3 ? (v & 0xF000) | (14 - r) << 8 | (14 - g) << 4 | (15 - c) : v);
		}
		px = b;
	}
	mv_put(s, x, y, px, n, n, n * 2, MV_FMT_ARGB4444);
}
#endif
