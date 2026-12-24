/* Malvina OS: /disk/Programs/Clock.mvx, «Часы» (Б1.3, the approved sketch docs/sketches/b13-clock.png, icon A).
 * One window, 338 x 414 content, not resized; three tabs (ui's MV_UI_TABS; F1 / F2 / F3):
 *  - Часы: analog (the face from tools/mkclockart.py, the hands drawn here: clockcore.c clk_hand) or digital (the big
 *    digits, a table of 0-9 : , . in clockart.h), the date (the names from the catalog: mv_fmt_time is a stub), the zone;
 *  - Секундомер: Space start / stop, Enter a lap, Esc reset (stopped); the laps drawn here, the best green, the worst
 *    red, the wheel scrolls them;
 *  - Таймер: hours / minutes / seconds (MV_UI_NUMBER), quick ones, the sound (/disk/System/Sounds/timer-*.wav,
 *    tools/mksounds.py), repeated until «Стоп»; running: the ring (clockart.h RING_PX) and what is left; the end: the
 *    window «Время вышло» (its own, non-modal: the clock goes on) and the sound.
 * Own drawing is composed in an off-screen surface and copied (the window is a hardware layer). Everything ticks from
 * one loop: the next due time of the shown page, the timer and the sound. The settings: /disk/System/Settings/clock.cfg.
 * The texts: English, the catalog "clock" (as the file: Clock.mvx; ru: apps/clock/ru.cat). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "snd.h"
#include "locale.h"
#include "l10n.h"
#include "about.h"
#include "clockcore.h"
#include "clockart.h"

static mv_catalog_t *l10n_cat;

#define CFG "/disk/System/Settings/clock.cfg"
#define CW 338
#define CH 414
#define TOP 47                          /* the pages under the tabs */
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF646A74u, TD_DIM)
#define C_LINE TH(0xFF969EAAu, TD_LINE)
#define C_HEAD TH(0xFFF0F2F5u, 0xFF2A3346u)
#define C_GREEN TH(0xFF288C46u, 0xFF6CC88Au)
#define C_RED TH(0xFFC83228u, 0xFFF08078u)
#define P565(c) ((uint16_t)(((c) >> 8 & 0xF800) | ((c) >> 5 & 0x07E0) | ((c) >> 3 & 0x001F)))
#define INK565 0x2966                   /* (40, 44, 54) */
#define SEC565 0xD185                   /* (210, 50, 40) */
#define ACC565 0x3A71                   /* TK.ACC (56, 78, 136) */
#define TRACK565 0xDF1D                 /* (220, 224, 232) */

static mv_win_t *w;
static mv_ui_t *u;
static mv_surface_t *os, *gs, *ds;      /* off-screen page; the big digits' glyphs (A4); the axis (A4) */
static mv_surface_t *facebg;            /* О35: the face without hands in video memory; the hands drawn over it in os, each in its */
#define BAND 16                         /* box alone; the ring by bands of rows (was 385 KB of SRAM: the face twice, the ring) */
static uint16_t band[FACE * BAND];
static mv_font_t *r11, *r13, *r16, *b13, *r24;
static int gx[16];                      /* the glyphs' x in gs (even: mv_mask skips an odd first column) */

static int page, digital, secs = 1, h24 = 1, rep = 1, snd_kind;
static int32_t set_h, set_m = 5, set_s;
static struct sw S;
static struct tmr Tm;
static int lap_top;                     /* the laps scrolled: the first shown (from the newest) */
static int quit;
static int seen = 1;                    /* О55: 0: the window minimised or covered (MV_EV_VISIBLE): not drawn by the clock's running */

/* the ui's elements */
static int32_t e_tabs, e_lap, e_go, e_nh, e_nm, e_ns, e_q[5], e_snd, e_listen, e_rep, e_start, e_reset, e_pause;
static int32_t e_idle[24], n_idle;      /* the timer's setting elements (hidden while it runs): 17 */

/* ---------------------------------------------------------------- time */
static int64_t now_us(void) { return (int64_t)mv_time_us(); }
static int64_t local_s(void) { int64_t t = mv_clock(); return t + mv_tz_offset(t); }
static char dec_sign(void) { const char *d = T(30, "."); return d[0] ? d[0] : '.'; }

/* ---------------------------------------------------------------- drawing helpers */
static void fill(mv_surface_t *s, int32_t x, int32_t y, int32_t ww, int32_t hh, uint32_t c)
{
	mv_fill(s, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh }, c);
}
static void text_c(mv_surface_t *s, mv_font_t *f, int32_t cx, int32_t y, const char *t, uint32_t c)
{
	mv_text(s, f, cx - mv_text_width(f, t, -1) / 2, y, t, -1, c);
}
static void show(int32_t x, int32_t y, int32_t ww, int32_t hh)   /* the off-screen part onto the window */
{
	mv_surface_t *ws = mv_win_surface(w);
	mv_rect_t r = { (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh };
	if (ws) { mv_copy(ws, x, y, os, &r); mv_win_update(w, &r); }
}
static int glyph(char ch)
{
	const char *p = strchr(DIG_CHARS, ch);
	return p && ch ? (int)(p - DIG_CHARS) : -1;
}
static int32_t big_w(const char *t)
{
	int32_t n = 0;
	for (; *t; t++) { int g = glyph(*t); if (g >= 0) n += DIG_W[g]; }
	return n;
}
static void big(int32_t cx, int32_t base, const char *t, uint32_t c)   /* the big digits centred on cx, base: the baseline */
{
	int32_t x = cx - big_w(t) / 2, y = base - DIG_BASE;
	for (; *t; t++) {
		int g = glyph(*t);
		if (g < 0) continue;
		mv_mask(os, x, y, gs, &(mv_rect_t){ (int16_t)gx[g], 0, DIG_W[g], DIG_H }, c);
		x += DIG_W[g];
	}
}
static const int16_t COV[16] = { 0, 17, 34, 51, 68, 85, 102, 119, 136, 153, 170, 187, 204, 221, 238, 256 };   /* A4 -> 0..256: k * 256 / 15 */
static int a4at(const uint8_t *m, int32_t stride, int32_t x, int32_t y)
{
	uint8_t b = m[y * stride + x / 2];
	return x & 1 ? b & 15 : b >> 4;
}

/* ---------------------------------------------------------------- the pictures, once */
static void face_bg(void)               /* the analog clock on the page's colour */
{
	const uint16_t pg = P565(C_PAGE);
	const int32_t st = (FACE + 1) / 2;
	for (int32_t y0 = 0; y0 < FACE; y0 += BAND) {
		int32_t n = FACE - y0 < BAND ? FACE - y0 : BAND;
		for (int32_t y = y0; y < y0 + n; y++)
			for (int32_t x = 0; x < FACE; x++) {
				uint16_t c = pg;
				int d = a4at(FACE_DISC, st, x, y), k = a4at(FACE_INK, st, x, y);
				if (d) c = clk_mix(c, 0xFFFF, COV[d]);
				if (k) c = clk_mix(c, INK565, COV[k]);
				band[(y - y0) * FACE + x] = c;
			}
		mv_put(facebg, 0, y0, band, FACE, n, FACE * 2, MV_FMT_RGB565);
	}
}
/* a hand onto the face at (ox, oy) of os: the pixels of its box read back, drawn over, put again (as clk_hand over the whole
 * face: its pixels' centres are the same, shifted by whole pixels) */
static void hand(int32_t ox, int32_t oy, int32_t a, int32_t len, int32_t tail, int32_t w0, int32_t w1, uint16_t col)
{
	const int32_t C = FACE * 128;
	int32_t sn, cs;
	clk_sincos(a, &sn, &cs);
	int32_t hw = (w0 > w1 ? w0 : w1) / 2 + 256, lo[2] = { C, C }, hi[2] = { C, C };
	for (int i = 0; i < 4; i++) {           /* the corners of what it may touch: along -tail-256 .. len+256, across +-hw */
		int32_t t = i & 1 ? len + 256 : -tail - 256, u = i & 2 ? hw : -hw;
		int32_t x = C + (int32_t)(((int64_t)t * sn + (int64_t)u * cs) >> 14), y = C + (int32_t)(((int64_t)u * sn - (int64_t)t * cs) >> 14);
		if (x < lo[0]) lo[0] = x;
		if (x > hi[0]) hi[0] = x;
		if (y < lo[1]) lo[1] = y;
		if (y > hi[1]) hi[1] = y;
	}
	int32_t x0 = (lo[0] >> 8) - 2, y0 = (lo[1] >> 8) - 2, x1 = (hi[0] >> 8) + 3, y1 = (hi[1] >> 8) + 3;
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > FACE) x1 = FACE;
	if (y1 > FACE) y1 = FACE;
	int32_t w = x1 - x0, h = y1 - y0;
	if (w <= 0 || h <= 0) return;
	uint16_t *p = malloc((size_t)(w * h * 2));
	if (!p) return;
	mv_rect_t r = { (int16_t)(ox + x0), (int16_t)(oy + y0), (int16_t)w, (int16_t)h };
	if (!mv_get(os, &r, p, (uint32_t)w * 2)) {
		clk_hand(p, w, w, h, C - (x0 << 8), C - (y0 << 8), a, len, tail, w0, w1, col);
		mv_put(os, ox + x0, oy + y0, p, (uint32_t)w, (uint32_t)h, (uint32_t)w * 2, MV_FMT_RGB565);
	}
	free(p);
}
static int art(void)
{
	if (!(facebg = mv_surface_new(FACE, FACE, MV_FMT_RGB565, 0))) return -1;
	face_bg();
	int32_t gw = 0;
	for (int g = 0; DIG_CHARS[g]; g++) { gx[g] = gw; gw += (DIG_W[g] + 1) & ~1; }
	gs = mv_surface_new((uint32_t)gw, DIG_H, MV_FMT_A4, MV_SURF_CLEAR);
	ds = mv_surface_new(DOT, DOT, MV_FMT_A4, MV_SURF_CLEAR);
	os = mv_surface_new(CW, CH, MV_FMT_RGB565, 0);
	if (!gs || !ds || !os) return -1;
	for (int g = 0; DIG_CHARS[g]; g++) mv_put(gs, gx[g], 0, DIG_A4 + DIG_OFF[g], DIG_W[g], DIG_H, (DIG_W[g] + 1) / 2, MV_FMT_A4);
	mv_put(ds, 0, 0, DOT_A4, DOT, DOT, (DOT + 1) / 2, MV_FMT_A4);
	return 0;
}

/* ---------------------------------------------------------------- page 1: the clock */
static int64_t shown_s = -1;            /* the second (or minute) drawn */
static void date_line(char *b, size_t n, int32_t y, int32_t mo, int32_t d, int32_t wd)
{
	static const struct mv_tstr wdn[7] = { TS(40, "Monday"), TS(41, "Tuesday"), TS(42, "Wednesday"), TS(43, "Thursday"),
	                                       TS(44, "Friday"), TS(45, "Saturday"), TS(46, "Sunday") };
	static const struct mv_tstr mon[12] = { TS(47, "January"), TS(48, "February"), TS(49, "March"), TS(50, "April"),   /* ru: of the month */
	                                        TS(51, "May"), TS(52, "June"), TS(53, "July"), TS(54, "August"), TS(55, "September"),
	                                        TS(56, "October"), TS(57, "November"), TS(58, "December") };
	/* the catalog's 60: the order ("%W, %d %M %Y" in ru); en: "Thursday, December 10, 2026" */
	const char *f = T(60, "%W, %M %d, %Y");
	char *o = b, *e = b + n - 1;
	for (; *f && o < e; f++) {
		if (*f != '%' || !f[1]) { *o++ = *f; continue; }
		char t[40] = "";
		switch (*++f) {
		case 'W': snprintf(t, sizeof t, "%s", TT(wdn[wd])); break;
		case 'M': snprintf(t, sizeof t, "%s", TT(mon[mo - 1])); break;
		case 'd': snprintf(t, sizeof t, "%ld", (long)d); break;
		case 'Y': snprintf(t, sizeof t, "%ld", (long)y); break;
		}
		for (char *p = t; *p && o < e; p++) *o++ = *p;
	}
	*o = 0;
}
static void zone_line(char *b, size_t n)
{
	struct mv_locale_cfg c = { .size = sizeof c };
	long tz = mv_locale_get(&c) == 0 ? (long)c.tz : 0;
	long a = tz < 0 ? -tz : tz;
	char z[24];
	if (a % 3600) snprintf(z, sizeof z, "UTC%c%ld:%02ld", tz < 0 ? '-' : '+', a / 3600, a / 60 % 60);
	else if (a) snprintf(z, sizeof z, "UTC%c%ld", tz < 0 ? '-' : '+', a / 3600);
	else snprintf(z, sizeof z, "UTC");
	snprintf(b, n, "%s \xC2\xB7 %s", z, T(31, "board time"));
}
static void draw_clock(void)
{
	int64_t t = local_s();
	int32_t y, mo, d, wd, h, mi, s;
	clk_civil(t, &y, &mo, &d, &wd, &h, &mi, &s);
	shown_s = secs ? t : t / 60;
	char dl[80], zl[60];
	date_line(dl, sizeof dl, y, mo, d, wd);
	zone_line(zl, sizeof zl);
	fill(os, 0, TOP, CW, CH - TOP, C_PAGE);
	if (!digital) {
		const int32_t R = FACE * 128, X = (CW - FACE) / 2, Y = TOP + 13;
		mv_copy(os, X, Y, facebg, &(mv_rect_t){ 0, 0, FACE, FACE });
		hand(X, Y, ang_hour(h, mi), R * 52 / 100, 10 << 8, 7 << 8, 4 << 8, INK565);
		hand(X, Y, ang_min(mi, s), R * 78 / 100, 12 << 8, 5 << 8, 3 << 8, INK565);
		if (secs) hand(X, Y, ang_sec(s), R * 84 / 100, 18 << 8, 400, 400, SEC565);
		mv_mask(os, (CW - FACE) / 2 + FACE / 2 - DOT / 2, TOP + 13 + FACE / 2 - DOT / 2, ds, 0, secs ? TH(0xFFD23228u, 0xFFF0605Au) : TH(0xFF282C36u, TD_TXT));
		text_c(os, r16, CW / 2, TOP + 305, dl, C_TXT);
		text_c(os, r13, CW / 2, TOP + 329, zl, C_DIM);
	} else {
		char tb[16];
		int pm;
		clk_fmt_hm(tb, h, mi, s, 0, h24, &pm);
		int32_t cx = CW / 2 - (secs || !h24 ? 20 : 0);
		big(cx, TOP + 170, tb, C_TXT);
		int32_t rx = cx + big_w(tb) / 2 + 10;
		if (secs) { char sb[4] = { (char)('0' + s / 10), (char)('0' + s % 10), 0 }; mv_text(os, r24, rx, TOP + 170, sb, -1, C_DIM); }
		if (!h24) mv_text(os, r13, rx, TOP + 170 - 30, pm ? T(33, "PM") : T(32, "AM"), -1, C_DIM);
		text_c(os, r16, CW / 2, TOP + 214, dl, C_TXT);
		text_c(os, r13, CW / 2, TOP + 329, zl, C_DIM);
	}
	show(0, TOP, CW, CH - TOP);
}

/* ---------------------------------------------------------------- page 2: the stopwatch */
#define LAPS_Y (TOP + 150)
#define LAPS_H (CH - LAPS_Y - 8)
#define LAP_ROW 22
static int laps_rows(void) { return (LAPS_H - 24 - 22) / LAP_ROW; }
static void sw_buttons(void)
{
	mv_ui_text(u, e_go, S.running ? T(12, "Stop") : T(11, "Start"));
	mv_ui_text(u, e_lap, S.running || !sw_time(&S, now_us()) ? T(13, "Lap") : T(14, "Reset"));
	mv_ui_enable(u, e_lap, S.running || sw_time(&S, now_us()) != 0);
}
static void draw_sw_time(void)
{
	int64_t n = now_us();
	char tb[24], lb[24], sub[64];
	clk_fmt_sw(tb, sw_time(&S, n), dec_sign());
	fill(os, 0, TOP, CW, 104, C_PAGE);
	big(CW / 2, TOP + 70, tb, C_TXT);
	if (S.n || S.running) {
		clk_fmt_sw(lb, sw_lap_now(&S, n), dec_sign());
		snprintf(sub, sizeof sub, T(15, "lap %ld \xC2\xB7 %s"), (long)S.n + 1, lb);
		text_c(os, r13, CW / 2, TOP + 92, sub, C_DIM);
	}
	show(0, TOP, CW, 104);
}
static void draw_laps(void)
{
	int32_t x = 10, y = LAPS_Y, ww = CW - 20;
	fill(os, x, y, ww, LAPS_H, C_PAGE);
	fill(os, x, y, ww, 22, C_HEAD);
	mv_frame(os, &(mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)LAPS_H }, C_LINE);
	mv_text(os, b13, x + 12, y + 15, T(16, "No."), -1, C_TXT);
	mv_text(os, b13, x + 80, y + 15, T(17, "Lap"), -1, C_TXT);
	mv_text(os, b13, x + 210, y + 15, T(18, "Total"), -1, C_TXT);
	int32_t best = sw_best(&S), worst = sw_worst(&S), rows = laps_rows();
	if (lap_top > S.n - rows) lap_top = S.n - rows;
	if (lap_top < 0) lap_top = 0;
	int64_t tot = S.laps_sum;
	for (int32_t k = S.n - 1, r = 0; k >= 0; k--, r++) {   /* the newest on top */
		if (r >= lap_top && r < lap_top + rows) {
			int32_t yy = y + 24 + (r - lap_top) * LAP_ROW;
			char nb[8], lb[24], tb[24];
			snprintf(nb, sizeof nb, "%ld", (long)k + 1);
			clk_fmt_sw(lb, S.lap[k], dec_sign());
			clk_fmt_sw(tb, tot, dec_sign());
			mv_text(os, r13, x + 12, yy + 15, nb, -1, C_TXT);
			mv_text(os, r13, x + 80, yy + 15, lb, -1, k == best ? C_GREEN : k == worst ? C_RED : C_TXT);
			mv_text(os, r13, x + 210, yy + 15, tb, -1, C_DIM);
		}
		tot -= S.lap[k];
	}
	mv_text(os, r11, x + 6, y + LAPS_H - 8, T(19, "green: the best lap, red: the worst"), -1, C_DIM);
	show(x, y, ww, LAPS_H);
}

/* ---------------------------------------------------------------- page 3: the timer */
static void ring_draw(int32_t frac256, int32_t ox, int32_t oy)  /* into os at (ox, oy) by bands: the track, the part left in the accent */
{
	const uint16_t pg = P565(C_PAGE);
	const uint8_t *p = RING_PX, *e = RING_PX + 4 * RING_N;      /* by rows (tools: sorted by y) */
	for (int32_t y0 = 0; y0 < RING; y0 += BAND) {
		int32_t n = RING - y0 < BAND ? RING - y0 : BAND;
		for (int32_t k = 0; k < RING * n; k++) band[k] = pg;
		for (; p < e && p[1] < y0 + n; p += 4) {
			uint16_t *d = &band[(p[1] - y0) * RING + p[0]];
			*d = clk_mix(*d, p[3] < frac256 ? TH(ACC565, 0x6CBB) : TH(TRACK565, 0x2988), COV[p[2]]);
		}
		mv_put(os, ox, oy + y0, band, RING, (uint32_t)n, RING * 2, MV_FMT_RGB565);
	}
}
static int32_t shown_left = -1;
static void timer_idle(int on)          /* the setting shown (on) or the running view */
{
	for (int k = 0; k < n_idle; k++) mv_ui_show(u, e_idle[k], on);
	mv_ui_show(u, e_reset, !on);
	mv_ui_show(u, e_pause, !on);
}
static void draw_timer(void)
{
	if (Tm.state == TM_IDLE) return;        /* the setting: ui's elements only */
	int64_t n = now_us(), left = tm_left(&Tm, n);
	shown_left = (int32_t)((left + 999999) / 1000000);
	int32_t frac = Tm.total > 0 ? (int32_t)(left * 256 / Tm.total) : 0;
	if (Tm.state == TM_DONE) frac = 0;
	fill(os, 0, TOP, CW, 270, C_PAGE);
	ring_draw(frac, (CW - RING) / 2, TOP + 14);
	char tb[16], sub[64], tot[16], at[16];
	clk_fmt_left(tb, left);
	big(CW / 2, TOP + 152, tb, Tm.state == TM_PAUSE ? C_DIM : C_TXT);
	clk_fmt_left(tot, Tm.total);
	int64_t endt = local_s() + (left + 999999) / 1000000;
	int32_t y, mo, d, wd, h, mi, s;
	clk_civil(endt, &y, &mo, &d, &wd, &h, &mi, &s);
	clk_fmt_hm(at, h, mi, s, 0, 1, 0);
	if (Tm.state == TM_PAUSE) snprintf(sub, sizeof sub, T(24, "of %s \xC2\xB7 paused"), tot);
	else snprintf(sub, sizeof sub, T(25, "of %s \xC2\xB7 at %s"), tot, at);
	text_c(os, r13, CW / 2, TOP + 178, sub, C_DIM);
	show(0, TOP, CW, 270);
	fill(os, 0, CH - 30, CW, 30, C_PAGE);
	if (Tm.state == TM_RUN) mv_text(os, r11, 16, CH - 12, T(26, "the window may be minimised: the timer goes on"), -1, C_DIM);
	show(0, CH - 30, CW, 30);
}

/* ---------------------------------------------------------------- the sound */
static const char *const SND_FILE[3] = { "/disk/System/Sounds/timer-bell.wav", "/disk/System/Sounds/timer-chime.wav",
                                         "/disk/System/Sounds/timer-gong.wav" };
static struct {
	int16_t *pcm;
	uint32_t n, at, rate, ch;
	mv_stream_t *s;
	int loop;                       /* repeat until stopped */
	int64_t gap_end;                /* a pause between repeats */
} snd;
static void snd_stop(void)
{
	if (snd.s) { mv_snd_drop(snd.s); mv_snd_close(snd.s); }
	free(snd.pcm);
	memset(&snd, 0, sizeof snd);
}
static int snd_play(int kind, int loop)
{
	snd_stop();
	int32_t fd = mv_open(SND_FILE[kind], MV_O_RDONLY, 0);
	if (fd < 0) return fd;
	uint8_t h[12];
	uint32_t rate = 48000, ch = 1, bits = 16, len = 0;
	int ok = mv_read(fd, h, 12) == 12 && !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4);
	while (ok) {                            /* the chunks: "fmt ", then "data" */
		uint8_t c[8], f[16];
		if (mv_read(fd, c, 8) != 8) { ok = 0; break; }
		uint32_t n = c[4] | c[5] << 8 | c[6] << 16 | (uint32_t)c[7] << 24;
		if (!memcmp(c, "fmt ", 4) && n >= 16) {
			if (mv_read(fd, f, 16) != 16) { ok = 0; break; }
			ch = f[2] | f[3] << 8; rate = f[4] | f[5] << 8 | f[6] << 16 | (uint32_t)f[7] << 24; bits = f[14] | f[15] << 8;
			if (n > 16) mv_seek(fd, (int64_t)(n - 16), MV_SEEK_CUR, 0);
		} else if (!memcmp(c, "data", 4)) { len = n; break; }
		else mv_seek(fd, (int64_t)n, MV_SEEK_CUR, 0);
	}
	if (!ok || bits != 16 || (ch != 1 && ch != 2) || !len || len > 1u << 20 || !(snd.pcm = malloc(len))) { mv_close(fd); return MV_EINVAL; }
	int32_t got = mv_read(fd, snd.pcm, len);
	mv_close(fd);
	if (got <= 0) { free(snd.pcm); snd.pcm = 0; return MV_EIO; }
	uint8_t *b = (uint8_t *)snd.pcm;
	for (int32_t k = 0; k + 1 < got; k += 2) { uint8_t t = b[k]; b[k] = b[k + 1]; b[k + 1] = t; }   /* WAV: little-endian */
	struct mv_stream_new sn = { sizeof sn, rate, ch, MV_SND_S16, 0, 0 };
	if (!(snd.s = mv_snd_open(&sn))) { free(snd.pcm); snd.pcm = 0; return MV_EBUSY; }
	snd.n = (uint32_t)got / (2 * ch); snd.at = 0; snd.rate = rate; snd.ch = ch; snd.loop = loop;
	return 0;
}
static int snd_feed(void)               /* 1: still sounding */
{
	if (!snd.s) return 0;
	if (snd.gap_end) {
		if (now_us() < snd.gap_end) return 1;
		snd.gap_end = 0;
		snd.at = 0;
	}
	if (snd.at < snd.n) {
		int32_t sp = mv_snd_space(snd.s);
		if (sp > 0) {
			uint32_t k = snd.n - snd.at < (uint32_t)sp ? snd.n - snd.at : (uint32_t)sp;
			int32_t t = mv_snd_write(snd.s, snd.pcm + snd.at * snd.ch, k, 0);
			if (t > 0) snd.at += (uint32_t)t;
		}
		return 1;
	}
	if (snd.loop) { snd.gap_end = now_us() + 700000; return 1; }
	if (mv_snd_space(snd.s) < 0) { snd_stop(); return 0; }
	return 1;                               /* the tail still plays: closed with the next sound or at the end */
}

/* ---------------------------------------------------------------- «Время вышло» */
static mv_win_t *dw;
static mv_ui_t *du;
static int32_t d_more, d_stop;
static mv_surface_t *icon48(void)
{
	mv_surface_t *ic = mv_surface_new(48, 48, MV_FMT_ARGB4444, MV_SURF_CLEAR);
	if (ic) mv_put(ic, 0, 0, CLOCK_ICON48, 48, 48, 96, MV_FMT_ARGB4444);
	return ic;
}
static void done_close(void)
{
	if (du) mv_ui_free(du);
	if (dw) mv_win_close(dw);
	du = 0; dw = 0;
}
static void done_open(void)
{
	done_close();
	struct mv_win_new n = { sizeof n, T(0, "Clock"), MV_WIN_CENTER, MV_WIN_CENTER, 318, 124, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	if (!(dw = mv_win_open(&n))) return;
	if (!(du = mv_ui_new(dw))) { done_close(); return; }
	struct mv_ui_item it = { .size = sizeof it };
	it.kind = MV_UI_BUTTON; it.y = 124 - 38; it.h = 0;
	it.x = 318 - 112; it.w = 96; it.flags = MV_UI_DEFAULT; it.text = T(21, "Stop");
	d_stop = mv_ui_add(du, &it);
	it.x = 318 - 112 - 124; it.w = 116; it.flags = 0; it.text = T(22, "1 more min");
	d_more = mv_ui_add(du, &it);
	mv_ui_draw(du);
	mv_surface_t *s = mv_win_surface(dw), *ic = icon48();
	if (s) {
		if (ic) mv_blend(s, 16, 14, ic, 0);
		mv_text(s, mv_font_open(0, 16, MV_FONT_BOLD), 78, 34, T(20, "Time is up"), -1, C_TXT);
		char t[16], sub[64];
		clk_fmt_left(t, Tm.total);
		snprintf(sub, sizeof sub, T(23, "Timer for %s"), t);
		mv_text(s, r13, 78, 56, sub, -1, C_DIM);
		mv_win_update(dw, 0);
	}
	if (ic) mv_surface_free(ic);
}

/* ---------------------------------------------------------------- the pages */
static void draw_page(void)
{
	if (page == 0) draw_clock();
	else if (page == 1) { draw_sw_time(); draw_laps(); }
	else draw_timer();
}
static void set_page(int p)
{
	page = p;
	mv_ui_set(u, e_tabs, p);
	if (p == 2) timer_idle(Tm.state == TM_IDLE);
	if (p == 1) sw_buttons();
	draw_page();
}
static void timer_buttons(void) { mv_ui_text(u, e_pause, Tm.state == TM_PAUSE ? T(28, "Resume") : T(27, "Pause")); }
static void timer_start(void)
{
	int64_t total = ((int64_t)mv_ui_get(u, e_nh) * 3600 + mv_ui_get(u, e_nm) * 60 + mv_ui_get(u, e_ns)) * 1000000;
	if (tm_start(&Tm, total, now_us())) return;
	set_h = mv_ui_get(u, e_nh); set_m = mv_ui_get(u, e_nm); set_s = mv_ui_get(u, e_ns);
	mv_ui_show(u, e_pause, 1);
	mv_ui_focus(u, e_pause);                /* «Старт» hidden without the focus (ui draws the focused one again) */
	timer_idle(0);
	timer_buttons();
	draw_timer();
}
static void timer_reset(void)
{
	tm_reset(&Tm);
	snd_stop();
	done_close();
	if (page == 2) {
		fill(os, 0, TOP, CW, CH - TOP, C_PAGE);
		show(0, TOP, CW, CH - TOP);
		timer_idle(1);
		mv_ui_focus(u, e_start);
	}
}
static void timer_ended(void)
{
	snd_play(snd_kind, rep);
	done_open();
	if (page == 2) draw_timer();
}
static void sw_key(int k)               /* 0 start / stop, 1 lap / reset, 2 reset */
{
	int64_t n = now_us();
	if (k == 0) sw_toggle(&S, n);
	else if (k == 1 && S.running) { sw_lap(&S, n); lap_top = 0; }
	else if ((k == 1 || k == 2) && !S.running) { sw_reset(&S); lap_top = 0; }
	sw_buttons();
	draw_sw_time();
	draw_laps();
}

static void build(void)
{
	struct mv_ui_item it = { .size = sizeof it };
#define ADD(kind_, x_, y_, w_, h_, pg_, text_, val_) (it.kind = (kind_), it.x = (int16_t)(x_), it.y = (int16_t)(y_), \
	it.w = (int16_t)(w_), it.h = (int16_t)(h_), it.page = (uint8_t)(pg_), it.tabs = (int16_t)e_tabs, it.text = (text_), \
	it.value = (val_), mv_ui_add(u, &it))
	e_tabs = ADD(MV_UI_TABS, 10, 10, CW - 20, 28, 0, 0, page);
	const char *tn[3] = { T(1, "Clock"), T(2, "Stopwatch"), T(3, "Timer") };
	mv_ui_items(u, e_tabs, tn, 3);
	/* the stopwatch */
	e_lap = ADD(MV_UI_BUTTON, CW / 2 - 126, TOP + 108, 120, 0, 2, T(13, "Lap"), 0);
	it.flags = MV_UI_DEFAULT;
	e_go = ADD(MV_UI_BUTTON, CW / 2 + 6, TOP + 108, 120, 0, 2, T(11, "Start"), 0);
	it.flags = 0;
	/* the timer: the setting */
	n_idle = 0;
	static const struct mv_tstr unit[3] = { TS(4, "h"), TS(5, "min"), TS(6, "s") };
	for (int k = 0; k < 3; k++) {
		it.min = 0; it.max = k ? 59 : 23;
		int32_t id = ADD(MV_UI_NUMBER, 24 + k * 104, TOP + 30, 70, 0, 3, 0, k == 0 ? set_h : k == 1 ? set_m : set_s);
		if (k == 0) e_nh = id; else if (k == 1) e_nm = id; else e_ns = id;
		e_idle[n_idle++] = id;
		it.max = 0;
		e_idle[n_idle++] = ADD(MV_UI_LABEL, 24 + k * 104 + 74, TOP + 34, 28, 16, 3, TT(unit[k]), 0);
	}
	e_idle[n_idle++] = ADD(MV_UI_LABEL, 24, TOP + 82, 120, 16, 3, T(7, "Quick:"), 0);
	static const int qm[5] = { 1, 3, 5, 10, 25 };
	for (int k = 0; k < 5; k++) {
		char t[24];                     /* copied by ui */
		snprintf(t, sizeof t, T(8, "%d min"), qm[k]);
		e_q[k] = ADD(MV_UI_BUTTON, 24 + (k % 3) * 96, TOP + 102 + (k / 3) * 34, 88, 0, 3, t, 0);
		e_idle[n_idle++] = e_q[k];
	}
	e_idle[n_idle++] = ADD(MV_UI_LABEL, 24, TOP + 186, 60, 16, 3, T(9, "Sound:"), 0);
	e_snd = ADD(MV_UI_DROP, 84, TOP + 182, 140, 0, 3, 0, snd_kind);
	const char *sn[3] = { T(34, "Bell"), T(35, "Chime"), T(36, "Gong") };
	mv_ui_items(u, e_snd, sn, 3);
	e_idle[n_idle++] = e_snd;
	e_listen = ADD(MV_UI_BUTTON, 232, TOP + 182, 82, 0, 3, T(10, "Listen"), 0);
	e_idle[n_idle++] = e_listen;
	e_rep = ADD(MV_UI_CHECK, 24, TOP + 222, 280, 16, 3, T(29, "Repeat until «Stop»"), rep);
	e_idle[n_idle++] = e_rep;
	it.flags = MV_UI_DEFAULT;
	e_start = ADD(MV_UI_BUTTON, CW / 2 - 70, CH - 46, 140, 0, 3, T(11, "Start"), 0);
	e_idle[n_idle++] = e_start;
	/* the timer: running */
	it.flags = MV_UI_HIDDEN;
	e_reset = ADD(MV_UI_BUTTON, CW / 2 - 126, TOP + 280, 120, 0, 3, T(14, "Reset"), 0);
	it.flags = MV_UI_HIDDEN | MV_UI_DEFAULT;
	e_pause = ADD(MV_UI_BUTTON, CW / 2 + 6, TOP + 280, 120, 0, 3, T(27, "Pause"), 0);
	it.flags = 0;
#undef ADD
}

/* ---------------------------------------------------------------- settings, menus, about */
static void cfg_read(void)
{
	char b[512];
	int32_t fd = mv_open(CFG, MV_O_RDONLY, 0), n = fd < 0 ? fd : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	if (n <= 0) return;
	b[n] = 0;
	for (char *ln = b, *nl; *ln; ln = nl + 1) {
		if (!(nl = strchr(ln, '\n'))) nl = ln + strlen(ln) - 1;
		else *nl = 0;
		int v, v2, v3;
		if (sscanf(ln, "view = %d", &v) == 1) digital = v == 1;
		else if (sscanf(ln, "seconds = %d", &v) == 1) secs = v != 0;
		else if (sscanf(ln, "24h = %d", &v) == 1) h24 = v != 0;
		else if (sscanf(ln, "tab = %d", &v) == 1 && v >= 0 && v <= 2) page = v;
		else if (sscanf(ln, "timer = %d %d %d", &v, &v2, &v3) == 3 && v >= 0 && v <= 23 && v2 >= 0 && v2 <= 59 && v3 >= 0 && v3 <= 59) {
			set_h = v; set_m = v2; set_s = v3;
		} else if (sscanf(ln, "sound = %d", &v) == 1 && v >= 0 && v <= 2) snd_kind = v;
		else if (sscanf(ln, "repeat = %d", &v) == 1) rep = v != 0;
	}
}
static void cfg_write(void)
{
	char b[256];
	int n = snprintf(b, sizeof b, "# Clock's settings (it writes them at its end)\nview = %d\nseconds = %d\n24h = %d\ntab = %d\n"
	                 "timer = %ld %ld %ld\nsound = %d\nrepeat = %d\n", digital, secs, h24, page, (long)set_h, (long)set_m, (long)set_s,
	                 snd_kind, rep);
	mv_mkdir("/disk/System/Settings", 0755);
	int32_t fd = mv_open(CFG, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd >= 0) { mv_write(fd, b, (uint32_t)n); mv_close(fd); }
}

enum { M_CLOSE = 10, M_ANALOG, M_DIGITAL, M_SECS, M_24H, M_P0, M_P1, M_P2, M_ABOUT };
static struct mv_menu_item menu[20];
static int nmenu;
static void item(const char *t, uint32_t id, uint16_t fl, uint8_t lv, uint32_t key, uint32_t mods)
{
	menu[nmenu++] = (struct mv_menu_item){ t, id, fl, lv, 0, key, mods, 0, 0 };
}
static void menu_set(void)
{
	nmenu = 0;
	item(T(70, "File"), 1, 0, 0, 0, 0);
	item(T(71, "Close"), M_CLOSE, 0, 1, 0x1A, MV_MOD_CTRL);
	item(T(72, "View"), 2, 0, 0, 0, 0);
	item(T(73, "Analog"), M_ANALOG, digital ? 0 : MV_MENU_CHECKED, 1, 0x1E, MV_MOD_CTRL);
	item(T(74, "Digital"), M_DIGITAL, digital ? MV_MENU_CHECKED : 0, 1, 0x1F, MV_MOD_CTRL);
	item("", 90, MV_MENU_SEP, 1, 0, 0);
	item(T(75, "With seconds"), M_SECS, secs ? MV_MENU_CHECKED : 0, 1, 0x16, MV_MOD_CTRL);
	item(T(76, "24 hours"), M_24H, h24 ? MV_MENU_CHECKED : 0, 1, 0, 0);
	item("", 91, MV_MENU_SEP, 1, 0, 0);
	item(T(1, "Clock"), M_P0, 0, 1, 0x3A, 0);
	item(T(2, "Stopwatch"), M_P1, 0, 1, 0x3B, 0);
	item(T(3, "Timer"), M_P2, 0, 1, 0x3C, 0);
	item(T(77, "Help"), 3, 0, 0, 0, 0);
	item(T(78, "About"), M_ABOUT, 0, 1, 0, 0);
	if (w) mv_win_menu(w, menu, (uint32_t)nmenu);
}
static int ticks(void);
static uint32_t about_tick(int got)     /* the timer and the sound go on under it */
{
	(void)got;
	ticks();
	return 100000;
}
static void about(void)
{
	const char *const what[] = { T(79, "A clock, a stopwatch, a timer"), 0 };
	mv_about_show(&(struct mv_about){ .title = T(78, "About"), .name = T(0, "Clock"), .version = T(80, "Version %s"), .what = what, .tick = about_tick });
	seen = 1;                               /* its loop takes the window's events: MV_EV_VISIBLE too */
}

/* ---------------------------------------------------------------- the loop */
static int32_t ask_close;               /* the alert «Таймер идёт. Закрыть?», 0 none */
static void request_close(void)
{
	if (Tm.state == TM_RUN || Tm.state == TM_PAUSE) {
		const char *b[2] = { T(38, "Close"), T(39, "Cancel") };
		ask_close = mv_ui_alert(u, T(0, "Clock"), T(37, "The timer is running. Close?"), b, 2);
		if (ask_close > 0) return;
	}
	quit = 1;
}
static const char *cost_file;          /* CLOCK_COST (the test): the last redraw of the clock's page, us, written there */
static void cost_put(uint64_t us)
{
	char b[24];
	int n = snprintf(b, sizeof b, "%lu\n", (unsigned long)us);
	int32_t f = mv_open(cost_file, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (f >= 0) { mv_write(f, b, (uint32_t)n); mv_close(f); }
}
static int ticks(void)                  /* the due things; 1: something changed on the page */
{
	int64_t n = now_us();
	if (tm_tick(&Tm, n)) timer_ended();
	snd_feed();
	if (!seen) return 0;
	if (page == 0) {
		int64_t t = local_s();
		if ((secs ? t : t / 60) != shown_s) {
			uint64_t t0 = mv_time_us();
			draw_clock();
			if (cost_file) cost_put(mv_time_us() - t0);
			return 1;
		}
	} else if (page == 1 && S.running) draw_sw_time();
	else if (page == 2 && Tm.state != TM_IDLE && Tm.state != TM_DONE) {
		if ((int32_t)((tm_left(&Tm, n) + 999999) / 1000000) != shown_left) draw_timer();
	}
	return 0;
}
static void ui_act(const struct mv_ui_act *a)
{
	if (a->what == MV_UI_ANSWER && a->id == ask_close) { ask_close = 0; if (a->value == 0) quit = 1; return; }
	if (a->id == e_tabs && a->what == MV_UI_CHANGE) { set_page(a->value); return; }
	if (a->what == MV_UI_PRESS) {
		if (a->id == e_go) sw_key(0);
		else if (a->id == e_lap) sw_key(1);
		else if (a->id == e_start) timer_start();
		else if (a->id == e_reset) timer_reset();
		else if (a->id == e_pause) { tm_pause(&Tm, now_us()); timer_buttons(); draw_timer(); }
		else if (a->id == e_listen) snd_play(mv_ui_get(u, e_snd), 0);
		for (int k = 0; k < 5; k++)
			if (a->id == e_q[k]) {
				static const int qm[5] = { 1, 3, 5, 10, 25 };
				mv_ui_set(u, e_nh, 0); mv_ui_set(u, e_nm, qm[k]); mv_ui_set(u, e_ns, 0);
			}
		return;
	}
	if (a->what == MV_UI_CHANGE) {
		if (a->id == e_snd) snd_kind = a->value;
		else if (a->id == e_rep) rep = a->value;
	}
}
static void done_act(const struct mv_ui_act *a)
{
	if (a->what != MV_UI_PRESS) return;
	if (a->id == d_more) { snd_stop(); done_close(); tm_more(&Tm, 60000000, now_us()); if (page == 2) { timer_buttons(); draw_timer(); } }
	else if (a->id == d_stop) timer_reset();
}
static void menu_act(uint32_t id)
{
	switch (id) {
	case M_CLOSE: request_close(); break;
	case M_ANALOG: case M_DIGITAL: digital = id == M_DIGITAL; menu_set(); if (page == 0) draw_clock(); break;
	case M_SECS: secs = !secs; menu_set(); if (page == 0) draw_clock(); break;
	case M_24H: h24 = !h24; menu_set(); if (page == 0) draw_clock(); break;
	case M_P0: case M_P1: case M_P2: set_page((int)(id - M_P0)); break;
	case M_ABOUT: about(); break;
	}
}
static uint32_t due(void)               /* us to the next tick */
{
	uint32_t t = u ? mv_ui_timeout(u) : MV_FOREVER, d = 200000;
	if (!seen) d = 1000000;
	else if (page == 1 && S.running) d = 50000;
	else if (page == 2 && Tm.state == TM_RUN) d = 100000;
	if (snd.s) d = 40000;
	if (Tm.state == TM_RUN) { int64_t l = Tm.end - now_us(); if (l < 0) l = 0; if (l < d) d = (uint32_t)l; }
	if (du) { uint32_t dt = mv_ui_timeout(du); if (dt < d) d = dt; }
	return t < d ? t : d;
}
static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&r11, 0, 11, 0);
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
	th_font(&r16, 0, 16, 0);
	th_font(&r24, 0, 24, 0);
}
int main(void)
{
	l10n_cat = mv_cat_open("clock");        /* named as its file (mvx2_local_name: the top bar, the menus) */
	cfg_read();
	cost_file = mv_getenv("CLOCK_COST");
	th_take();
	fonts();
	sw_reset(&S);
	tm_reset(&Tm);
	if (art()) return 1;
	menu_set();
	struct mv_win_new n = { sizeof n, T(0, "Clock"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR | MV_WIN_VISIBILITY, MV_FMT_RGB565, 255, 0, 0 };
	if (!(w = mv_win_open(&n)) || !(u = mv_ui_new(w))) return 1;
	mv_win_menu(w, menu, (uint32_t)nmenu);
	build();
	mv_ui_draw(u);
	set_page(page);
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	while (!quit) {
		int got = mv_event(&e, due()) == 1;
		if (got && e.type == MV_EV_VISIBLE && e.win == w) { seen = e.key != 0; shown_s = shown_left = -1; }   /* seen again: ticks() draws */
		if (th_new()) { fonts(); face_bg(); mv_ui_draw(u); set_page(page); }
		ticks();
		if (!got) {
			if (mv_ui_event(u, 0, &a) == 1) ui_act(&a);
			if (du && mv_ui_event(du, 0, &a) == 1) done_act(&a);
			continue;
		}
		if (dw && e.win == dw) {
			if (e.type == MV_EV_CLOSE) { snd_stop(); done_close(); tm_reset(&Tm); if (page == 2) timer_reset(); continue; }
			if (du && mv_ui_event(du, &e, &a) == 1) done_act(&a);
			continue;
		}
		if (e.win != w) { if (mv_ui_event(u, &e, &a) == 1) ui_act(&a); continue; }   /* its alerts */
		switch (e.type) {
		case MV_EV_CLOSE: request_close(); break;
		case MV_EV_MENU:                        /* О16: a row of the timer's sound (ui's, 1..3; 0: closed) or the program's */
			if (e.key >= M_CLOSE) menu_act(e.key);
			else if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
			break;
		case MV_EV_KEY_DOWN:
			if (page == 1 && !(e.mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI))) {   /* the stopwatch's keys before ui's */
				if (e.key == 0x2C) { sw_key(0); break; }
				if (e.key == 0x28 || e.key == 0x58) { sw_key(1); break; }
				if (e.key == 0x29) { sw_key(2); break; }
			}
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
			break;
		case MV_EV_CHAR:
			if (page == 1 && e.ch == ' ') break;
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
			break;
		case MV_EV_WHEEL:
			if (page == 1) { lap_top += e.dy > 0 ? -1 : 1; draw_laps(); break; }
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
			break;
		default:
			if (mv_ui_event(u, &e, &a) == 1) ui_act(&a);
		}
	}
	if (Tm.state == TM_IDLE) { set_h = mv_ui_get(u, e_nh); set_m = mv_ui_get(u, e_nm); set_s = mv_ui_get(u, e_ns); }   /* as set */
	cfg_write();
	snd_stop();
	done_close();
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
