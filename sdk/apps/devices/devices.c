/* Malvina OS: /disk/Programs/Devices.mvx, «Проверка устройств» (О25.4, the approved sketch docs/sketches/o25-devices.png,
 * icon C). Four tabs, what OS-API 93 gives:
 *  - Геймпады и кнопки: mv_joy of both pads and of the board's buttons, what is pressed lit;
 *  - MIDI: the input taken (mv_midi_read), the notes on a keyboard, the messages in words; «Слышать…» sends them on to
 *    the synth (the system does not while a program reads); a chord to the synth, to the PC;
 *  - LED-матрица: drawn by the mouse, the brightness, four moving pictures (mv_matrix);
 *  - Порт USB: /dev/usb, lines or bytes; the debug console is silent meanwhile.
 * MIDI, the matrix and the port are taken only while their tab is shown; leaving it or the program gives them back
 * (the notes sent on are ended first). Taken by another program: said, tried again every second. A device the core does
 * not have (mv_hw_info): said instead of the tab. No settings file: a start on the port's tab would silence the console.
 * The texts: English, the catalog "devices" (ru: apps/devices/ru.cat). The test: tests/o25app. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "snd.h"
#include "locale.h"
#include "l10n.h"
#include "os/mvx2info.h"

static mv_catalog_t *l10n_cat;

#define CW 558                          /* the content (the sketch's window 560 x 440) */
#define CH 414
#define TOP 46                          /* the pages under the tabs; own drawing in their coordinates */
#define LINE_H 24                       /* the status line */
#define PH (CH - TOP - LINE_H)
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_WHITE TH(0xFFFFFFFFu, TD_FIELD)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF646A74u, TD_DIM)
#define C_LINE TH(0xFF969EAAu, TD_LINE)
#define C_SEP TH(0xFFD6DAE0u, TD_SEP)
#define C_ACC 0xFF384E88u
#define C_ACC_D 0xFF24385Cu
#define C_KEY TH(0xFFDEE2E8u, 0xFF323E54u)
#define C_PAD TH(0xFFF4F5F8u, 0xFF1C2536u)
#define C_HELD TH(0xFFAAC4ECu, 0xFF5474AAu)
#define C_GREEN TH(0xFF288C46u, 0xFF6CC88Au)
#define C_BOARD 0xFF1E2126u

enum { P_PADS, P_MIDI, P_MTX, P_USB, NPAGES };
static const uint32_t NEED[NPAGES] = { MV_HW_JOY, MV_HW_MIDI, MV_HW_MATRIX, MV_HW_SER };
static mv_win_t *w;
static mv_ui_t *u;
static mv_font_t *r11, *r12, *r13, *b12, *b13;
static mv_surface_t *ps;                /* the page composed (the window is a hardware layer) */
static struct mv_hw_info hw = { .size = sizeof hw };
static int page, quit, busy;            /* busy: another program has the page's device */
static uint64_t retry_us;
static int32_t e_tabs, e_hear, e_chs, e_chp, e_mclr, e_col[4], e_wipe, e_fill, e_br, e_show[4], e_field, e_send, e_hex, e_uclr;

static int have(int p) { return (hw.features & NEED[p]) != 0; }
static mv_rect_t rc(int32_t x, int32_t y, int32_t ww, int32_t h) { return (mv_rect_t){ (int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)h }; }
static void fill(int32_t x, int32_t y, int32_t ww, int32_t h, uint32_t c) { mv_rect_t r = rc(x, y, ww, h); mv_fill(ps, &r, c); }
static void frame(int32_t x, int32_t y, int32_t ww, int32_t h, uint32_t c)
{
	fill(x, y, ww, 1, c); fill(x, y + h - 1, ww, 1, c); fill(x, y, 1, h, c); fill(x + ww - 1, y, 1, h, c);
}
static void show(int32_t x, int32_t y, int32_t ww, int32_t h)   /* the page's part to the window */
{
	mv_rect_t r = rc(x, y, ww, h), t = rc(x, y + TOP, ww, h);
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	mv_copy(s, x, y + TOP, ps, &r);
	mv_win_update(w, &t);
}
static void status(int force)
{
	char t[240];
	if (page == P_PADS || !have(page)) {
		static const char *const B[4] = { "Karabas", "Karabas Go", "Karabas Mini", "Karabas Mini G" };
		const char *b = B[hw.board < 4 ? hw.board : 0];
		if (!hw.features) snprintf(t, sizeof t, "%s", T(20, "An old core: it has none of these devices"));
		else {
			int n = snprintf(t, sizeof t, T(21, "%s · core %s"), b, hw.build);
			const struct { uint32_t f; const char *s; } m[] = {
				{ MV_HW_JOY, T(22, "gamepads") }, { MV_HW_MIDI, T(23, "MIDI input") }, { MV_HW_PC, T(24, "MIDI to the computer") },
				{ MV_HW_MATRIX, T(25, "LED matrix") }, { MV_HW_SER, T(26, "USB port") }, { MV_HW_BTN, T(27, "buttons") } };
			int lack = 0;
			for (int k = 0; k < 6; k++) {
				if ((hw.features & m[k].f) || n > (int)sizeof t - 100) continue;
				if (!lack++) n += snprintf(t + n, sizeof t - (size_t)n, " · %s %s", T(28, "it has no:"), m[k].s);
				else n += snprintf(t + n, sizeof t - (size_t)n, ", %s", m[k].s);
			}
			if (!lack) snprintf(t + n, sizeof t - (size_t)n, " · %s", T(29, "all the devices are there"));
		}
	} else if (busy)
		snprintf(t, sizeof t, "%s", page == P_MIDI ? T(30, "MIDI is taken by another program") : page == P_MTX ? T(31, "The matrix is taken by another program")
		         : T(32, "The port is taken by another program"));
	else {
		extern uint32_t n_in, n_out, n_msg;
		if (page == P_MIDI) snprintf(t, sizeof t, T(33, "Messages received: %lu · this program has the MIDI input"), (unsigned long)n_msg);
		else if (page == P_MTX) snprintf(t, sizeof t, "%s", T(34, "The matrix 16×8 · this program draws"));
		else snprintf(t, sizeof t, T(35, "Bytes received: %lu · sent: %lu"), (unsigned long)n_in, (unsigned long)n_out);
	}
	static char shown[240];
	if (!force && !strcmp(shown, t)) return;
	strcpy(shown, t);
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	mv_rect_t r = rc(0, CH - LINE_H, CW, LINE_H), l = rc(0, CH - LINE_H, CW, 1);
	mv_fill(s, &r, C_PAGE);
	mv_fill(s, &l, C_SEP);
	mv_text(s, r12, 8, CH - LINE_H + 16, t, mv_text_fit(r12, t, -1, CW - 16), C_DIM);
	mv_win_update(w, &r);
}

/* ---------------------------------------------------------------- the pads and the buttons */
static uint32_t joy[3];
static void key(int32_t x, int32_t y, int32_t ww, int32_t h, const char *s, int on)
{
	fill(x, y, ww, h, on ? C_ACC : C_KEY);
	frame(x, y, ww, h, on ? C_ACC_D : C_LINE);
	mv_text(ps, b12, x + (ww - mv_text_width(b12, s, -1)) / 2, y + h / 2 + 4, s, -1, on ? 0xFFFFFFFFu : C_DIM);
}
static void pad(int32_t x, int32_t y, int n)
{
	uint32_t v = joy[n];
	char t[40];
	int on = (v & MV_JOY_ON) != 0;
	fill(x, y, 260, 206, C_PAD);
	frame(x, y, 260, 206, C_LINE);
	snprintf(t, sizeof t, T(40, "Gamepad %d"), n + 1);
	mv_text(ps, b13, x + 12, y + 22, t, -1, C_TXT);
	const char *s = on ? T(41, "connected") : T(42, "not connected");
	mv_text(ps, r12, x + 248 - mv_text_width(r12, s, -1), y + 22, s, -1, on ? C_GREEN : C_DIM);
	static const struct { int16_t x, y, w, h; uint16_t m; const char *s; } K[] = {
		{ 44, 46, 28, 28, MV_JOY_UP, "↑" }, { 44, 106, 28, 28, MV_JOY_DOWN, "↓" },
		{ 14, 76, 28, 28, MV_JOY_LEFT, "←" }, { 74, 76, 28, 28, MV_JOY_RIGHT, "→" },
		{ 140, 54, 30, 30, MV_JOY_X, "X" }, { 176, 54, 30, 30, MV_JOY_Y, "Y" }, { 212, 54, 30, 30, MV_JOY_Z, "Z" },
		{ 140, 92, 30, 30, MV_JOY_A, "A" }, { 176, 92, 30, 30, MV_JOY_B, "B" }, { 212, 92, 30, 30, MV_JOY_C, "C" },
		{ 14, 160, 90, 24, MV_JOY_START, "Start" }, { 140, 160, 102, 24, MV_JOY_MODE, "Mode" } };
	for (unsigned k = 0; k < sizeof K / sizeof K[0]; k++) key(x + K[k].x, y + K[k].y, K[k].w, K[k].h, K[k].s, (v & K[k].m) != 0);
}
static void panel(void)
{
	char t[4];
	for (int k = 0; k < 6; k++) {
		snprintf(t, sizeof t, "%d", k < 2 ? k + 1 : k - 1);
		key(k < 2 ? 12 + 60 * k : 284 + 60 * (k - 2), 250, 50, 26, t, joy[2] >> k & 1);
	}
}
static void pads_tick(int force)
{
	for (int k = 0; k < 3; k++) {
		uint32_t v = mv_joy((uint32_t)k);
		if (v == joy[k] && !force) continue;
		joy[k] = v;
		if (k == 2) { panel(); if (!force) show(12, 250, CW - 24, 26); }
		else { pad(k ? 284 : 12, 6, k); if (!force) show(k ? 284 : 12, 6, 260, 206); }
	}
}
static void pads_draw(void)
{
	pads_tick(1);
	mv_text(ps, b13, 12, 240, T(43, "The board's buttons"), -1, C_TXT);
	mv_text(ps, b13, 284, 240, T(44, "The LED matrix's buttons"), -1, C_TXT);
	mv_text(ps, r12, 12, 304, T(45, "A gamepad plugged in before the start shows after its first press."), -1, C_DIM);
	mv_text(ps, r12, 12, 322, T(46, "The board's buttons come if the firmware's settings give them to the «core»."), -1, C_DIM);
}

/* ---------------------------------------------------------------- a log: lines, the last in sight, a bar, the wheel */
#define LOG 200
struct line { char t[12], a[20], b[92]; uint8_t c; };   /* c: 0 grey, 1 received, 2 sent (the port) */
static struct log { struct line l[LOG]; int n, head, top, rows, rh, y, h, drag, dirty, live; } lm = { .rows = 6, .rh = 22, .y = 118, .h = 150 },
	lu = { .rows = 9, .rh = 20, .y = 32, .h = 200 };
#define LX 12
#define LW (CW - 24)
static int log_max(const struct log *g) { return g->n > g->rows ? g->n - g->rows : 0; }
static struct line *log_add(struct log *g)      /* a new last line; the text above stays in place if it is looked at */
{
	int end = g->top >= log_max(g);
	if (g->n < LOG) g->n++;
	else { g->head = (g->head + 1) % LOG; if (!end && g->top) g->top--; }
	if (end) g->top = log_max(g);
	g->dirty = 1;
	struct line *l = &g->l[(g->head + g->n - 1) % LOG];
	memset(l, 0, sizeof *l);
	return l;
}
static void log_clear(struct log *g) { g->n = g->head = g->top = 0; g->live = 0; g->dirty = 1; }
static void log_draw(struct log *g)
{
	fill(LX, g->y, LW, g->h, C_WHITE);
	for (int k = 0; k < g->rows && g->top + k < g->n; k++) {
		const struct line *l = &g->l[(g->head + g->top + k) % LOG];
		int32_t y = g->y + g->rh * (k + 1) - (g->rh > 20 ? 3 : 2);
		if (g == &lm) {
			mv_text(ps, r12, LX + 10, y, l->t, -1, C_DIM);
			mv_text(ps, b12, LX + 78, y, l->a, -1, C_TXT);
			mv_text(ps, r12, LX + 180, y, l->b, mv_text_fit(r12, l->b, -1, LW - 180 - 20), C_TXT);
		} else mv_text(ps, r12, LX + 10, y, l->b, mv_text_fit(r12, l->b, -1, LW - 30), l->c == 1 ? C_TXT : l->c ? C_ACC : C_DIM);
	}
	if (log_max(g)) {
		int32_t x = LX + LW - 15, h = g->h - 2, th = h * g->rows / g->n;
		if (th < 16) th = 16;
		fill(x, g->y + 1, 14, h, TH(0xFFECEEF2u, TD_SIDE));
		fill(x, g->y + 1, 1, h, C_SEP);
		fill(x + 3, g->y + 1 + (h - th) * g->top / log_max(g), 9, th, TH(0xFFB4BCC8u, TD_THUMB));
	}
	frame(LX, g->y, LW, g->h, C_LINE);
	g->dirty = 0;
}
static void log_show(struct log *g) { log_draw(g); show(LX, g->y, LW, g->h); }
static void log_to(struct log *g, int t)
{
	int m = log_max(g);
	t = t < 0 ? 0 : t > m ? m : t;
	if (t != g->top) { g->top = t; log_show(g); }
}
static int log_mouse(struct log *g, const struct mv_event *e)   /* 1: taken; e: the window's */
{
	int32_t x = e->x - LX, y = e->y - TOP - g->y;
	if (e->type == MV_EV_WHEEL) { if (x < 0 || x >= LW || y < 0 || y >= g->h) return 0; log_to(g, g->top - 3 * e->dy); return 1; }
	if (e->type == MV_EV_BUTTON_UP) { int r = g->drag; g->drag = 0; return r; }
	if (e->type == MV_EV_BUTTON_DOWN) {
		if (e->button != 1 || x < LW - 15 || x >= LW || y < 0 || y >= g->h) return 0;
		g->drag = 1;
	}
	if (!g->drag) return 0;
	if (!(e->buttons & 1)) { g->drag = 0; return 1; }
	int32_t h = g->h - 2, th = g->n ? h * g->rows / g->n : h;
	if (th < 16) th = 16;
	if (h > th) log_to(g, (y - th / 2) * log_max(g) / (h - th));
	return 1;
}

/* ---------------------------------------------------------------- MIDI */
uint32_t n_in, n_out, n_msg;
static uint8_t note_on[128];            /* the channels it sounds on: a bit each of 8 (16 folded) - for the picture */
static uint16_t ch_used;                /* sent on to the synth: to be ended */
static int hear = 1, midi_on, keys_dirty;
static uint64_t chord_off[2];           /* the chords' ends: the synth, the PC */
static const char *note_name(int n)
{
	static const char *const N[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
	static char b[8];
	snprintf(b, sizeof b, "%s%d", N[n % 12], n / 12 - 1);
	return b;
}
static void hush(void)                  /* what was sent on to the synth: ended */
{
	for (int c = 0; c < 16; c++) {
		if (!(ch_used >> c & 1)) continue;
		uint8_t m[6] = { (uint8_t)(0xB0 | c), 64, 0, (uint8_t)(0xB0 | c), 123, 0 };
		mv_midi_send(MV_MIDI_SYNTH, m, 6);
	}
	ch_used = 0;
}
static void chord(int to, int on)
{
	static const uint8_t N[3] = { 60, 64, 67 };
	uint8_t m[9];
	for (int k = 0; k < 3; k++) { m[3 * k] = on ? 0x90 : 0x80; m[3 * k + 1] = N[k]; m[3 * k + 2] = on ? 96 : 0; }
	mv_midi_send(to ? MV_MIDI_PC : MV_MIDI_SYNTH, m, 9);
	chord_off[to] = on ? mv_time_us() + 700000 : 0;
}
static void words(char *b, size_t z, const uint8_t *m, int n)  /* a message in words */
{
	int c = (m[0] & 15) + 1, d1 = n > 1 ? m[1] : 0, d2 = n > 2 ? m[2] : 0;
	switch (m[0] >> 4) {
	case 9: if (d2) { snprintf(b, z, T(50, "note %s, velocity %d, channel %d"), note_name(d1), d2, c); return; }   /* fall through */
	case 8: snprintf(b, z, T(51, "note %s released, channel %d"), note_name(d1), c); return;
	case 10: snprintf(b, z, T(52, "note %s, pressure %d, channel %d"), note_name(d1), d2, c); return;
	case 11: {
		const char *s = d1 == 1 ? T(53, "(modulation)") : d1 == 7 ? T(54, "(volume)") : d1 == 10 ? T(55, "(pan)") : d1 == 11 ? T(56, "(expression)")
			: d1 == 64 ? T(57, "(pedal)") : "";
		snprintf(b, z, T(58, "controller %d%s%s: %d, channel %d"), d1, *s ? " " : "", s, d2, c);
		return;
	}
	case 12: snprintf(b, z, T(59, "instrument %d, channel %d"), d1 + 1, c); return;
	case 13: snprintf(b, z, T(60, "pressure %d, channel %d"), d1, c); return;
	case 14: snprintf(b, z, T(61, "pitch bend %+d, channel %d"), (d2 << 7 | d1) - 8192, c); return;
	}
	if (m[0] == 0xF0) snprintf(b, z, "%s", T(62, "system exclusive (SysEx)"));
	else snprintf(b, z, "%s", m[0] == 0xFA ? T(63, "start") : m[0] == 0xFB ? T(64, "continue") : m[0] == 0xFC ? T(65, "stop") : T(66, "a system message"));
}
static void message(const uint8_t *m, int n)
{
	int c = m[0] & 15;
	n_msg++;
	if (m[0] < 0xF0) {
		if (hear) { mv_midi_send(MV_MIDI_SYNTH, m, (uint32_t)n); ch_used |= (uint16_t)(1u << c); }
		if (m[0] >> 4 == 9 || m[0] >> 4 == 8) {
			uint8_t b = (uint8_t)(1u << (c & 7));
			if (m[0] >> 4 == 9 && m[2]) note_on[m[1] & 127] |= b; else note_on[m[1] & 127] &= (uint8_t)~b;
			keys_dirty = 1;
		} else if (m[0] >> 4 == 11 && (m[1] == 123 || m[1] == 120)) { memset(note_on, 0, sizeof note_on); keys_dirty = 1; }
	}
	if (m[0] == 0xF8) return;               /* a clock: 24 a quarter, only counted */
	struct line *l = log_add(&lm);
	time_t t = (time_t)mv_clock();
	struct tm *tm = gmtime(&t);
	if (tm) snprintf(l->t, sizeof l->t, "%02d:%02d:%02d", tm->tm_hour, tm->tm_min, tm->tm_sec);
	for (int k = 0, i = 0; k < n && k < 4; k++) i += snprintf(l->a + i, sizeof l->a - (size_t)i, k ? " %02X" : "%02X", m[k]);
	if (n > 4) strcat(l->a, " …");
	words(l->b, sizeof l->b, m, n);
}
static int msg_len(uint8_t s)
{
	if (s < 0xC0 || s >> 4 == 14) return 3;
	if (s < 0xE0 || s == 0xF1 || s == 0xF3) return 2;
	return s == 0xF2 ? 3 : 1;
}
static void midi_take(void)
{
	static uint8_t b[512];
	for (int turn = 0; turn < 8; turn++) {
		int32_t n = mv_midi_read(b, sizeof b, 0);
		if (n == MV_EBUSY) { busy = 1; midi_on = 0; return; }
		if (n < 0) return;
		busy = 0;
		midi_on = 1;
		if (!n) return;
		for (int32_t i = 0; i < n; ) {
			int32_t k = i;
			if (b[i] == 0xF0 || b[i] < 0x80 || b[i] == 0xF7) {  /* a SysEx, perhaps by pieces: one line */
				int first = b[i] == 0xF0;
				while (k < n && b[k] != 0xF7 && (k == i || b[k] < 0x80)) k++;
				if (k < n && b[k] == 0xF7) k++;
				if (first) message(b + i, (int)(k - i));
			} else {
				k = i + msg_len(b[i]);
				if (k > n) return;
				message(b + i, (int)(k - i));
			}
			i = k;
		}
	}
}
static void keys_draw(void)             /* C2 .. B5 */
{
	static const uint8_t WN[7] = { 0, 2, 4, 5, 7, 9, 11 }, BN[5] = { 1, 3, 6, 8, 10 }, BP[5] = { 1, 2, 4, 5, 6 };
	const int32_t x = 27, y = 32;
	for (int o = 0; o < 4; o++) {
		char t[8];
		for (int k = 0; k < 7; k++) {
			fill(x + (7 * o + k) * 18, y, 18, 74, note_on[36 + 12 * o + WN[k]] ? 0xFFAAC4ECu : 0xFFFFFFFFu);
			frame(x + (7 * o + k) * 18, y, 19, 74, C_LINE);
		}
		snprintf(t, sizeof t, "C%d", o + 2);
		mv_text(ps, r11, x + 7 * o * 18 + 3, y + 69, t, -1, C_DIM);
		for (int k = 0; k < 5; k++) fill(x + (7 * o + BP[k]) * 18 - 5, y, 11, 46, note_on[36 + 12 * o + BN[k]] ? C_ACC : 0xFF282C32u);
	}
	keys_dirty = 0;
}
static void midi_draw(void)
{
	mv_text(ps, b13, 12, 20, T(67, "Input: a USB keyboard and the computer"), -1, C_TXT);
	keys_draw();
	log_draw(&lm);
}

/* ---------------------------------------------------------------- the LED matrix */
static uint8_t led[128];
static int color = MV_LED_RED, anim = -1, pen;
static int lx, ly;
static uint32_t phase;
static uint64_t anim_us;
static const uint32_t LED_C[4] = { 0xFF34383Eu, 0xFFEB3C32u, 0xFFF5C828u, 0xFF46C850u };
static mv_surface_t *dots;              /* 4 x 18 x 18 over the board's black */
static void led_dots(void)
{
	static uint16_t px[18 * 72];
	for (int c = 0; c < 4; c++)
		for (int y = 0; y < 18; y++)
			for (int x = 0; x < 18; x++) {
				int in = 0;                     /* 4 x 4 samples a pixel: a round edge */
				for (int s = 0; s < 16; s++) {
					int dx = 8 * x + 2 * (s & 3) + 1 - 72, dy = 8 * y + 2 * (s >> 2) + 1 - 72;
					in += dx * dx + dy * dy <= 72 * 72;
				}
				uint32_t v = 0;
				for (int k = 0; k < 24; k += 8) v |= (((LED_C[c] >> k & 255) * (uint32_t)in + (C_BOARD >> k & 255) * (uint32_t)(16 - in)) / 16) << k;
				px[72 * y + 18 * c + x] = (uint16_t)((v >> 8 & 0xF800) | (v >> 5 & 0x07E0) | (v >> 3 & 31));
			}
	dots = mv_surface_new(72, 18, MV_FMT_RGB565, 0);
	if (dots) mv_put(dots, 0, 0, px, 72, 18, 144, MV_FMT_RGB565);
}
static void led_board(void)
{
	fill(12, 8, 392, 200, C_BOARD);
	for (int k = 0; dots && k < 128; k++) {
		mv_rect_t r = rc(18 * led[k], 0, 18, 18);
		mv_copy(ps, 12 + 4 + 24 * (k & 15) + 3, 8 + 4 + 24 * (k >> 4) + 3, dots, &r);
	}
}
static void led_put(int bright)         /* to the matrix; bright 0: as it is */
{
	mv_err_t r = mv_matrix(led, (uint32_t)bright);
	busy = r == MV_EBUSY;
}
static void led_show(void) { led_put(0); led_board(); show(12, 8, 392, 200); }
static const uint8_t FONT[][5] = {      /* 5 x 7, columns, bit 0 the top: M A L V I N K R B S G O, a heart */
	{ 0x7F, 0x02, 0x0C, 0x02, 0x7F }, { 0x7E, 0x09, 0x09, 0x09, 0x7E }, { 0x7F, 0x40, 0x40, 0x40, 0x40 }, { 0x1F, 0x20, 0x40, 0x20, 0x1F },
	{ 0x00, 0x41, 0x7F, 0x41, 0x00 }, { 0x7F, 0x04, 0x08, 0x10, 0x7F }, { 0x7F, 0x08, 0x14, 0x22, 0x41 }, { 0x7F, 0x09, 0x19, 0x29, 0x46 },
	{ 0x7F, 0x49, 0x49, 0x49, 0x36 }, { 0x26, 0x49, 0x49, 0x49, 0x32 }, { 0x3E, 0x41, 0x49, 0x49, 0x7A }, { 0x3E, 0x41, 0x41, 0x41, 0x3E },
	{ 0x0E, 0x1F, 0x3E, 0x1F, 0x0E } };
static void anim_step(void)
{
	static const char *const F[2] = {       /* a face, its eyes open / shut */
		"................" "..g..g....g..g.." "..g..g....g..g.." "................" ".r....r..r....r." "..r..r....r..r.." "...yy......yy..." "................",
		"................" "................" ".ggggg...ggggg.." "................" ".r....r..r....r." "..r..r....r..r.." "...yy......yy..." "................" };
	static const char MSG[] = "MALVINA*KARABASGO*", SET[] = "MALVINKRBSGO*";
	uint32_t p = phase++;
	switch (anim) {
	case 0:
		for (int k = 0; k < 128; k++) { char c = F[p % 16 > 13][k]; led[k] = c == 'r' ? MV_LED_RED : c == 'y' ? MV_LED_YELLOW : c == 'g' ? MV_LED_GREEN : MV_LED_OFF; }
		break;
	case 1: {
		int len = (int)(sizeof MSG - 1) * 6;
		for (int x = 0; x < 16; x++) {
			int at = ((int)(p % (uint32_t)len) + x) % len, c = MSG[at / 6];
			uint8_t col = at % 6 == 5 ? 0 : FONT[strchr(SET, c) - SET][at % 6];
			for (int y = 0; y < 8; y++) led[16 * y + x] = y < 7 && (col >> y & 1) ? (c == '*' ? MV_LED_RED : at / 6 < 7 ? MV_LED_GREEN : MV_LED_YELLOW) : MV_LED_OFF;
		}
		break;
	}
	case 2: {
		static uint8_t h[9 * 16];       /* the heat, the row under the matrix its source */
		static uint32_t rnd = 12345;
		for (int x = 0; x < 16; x++) { rnd = rnd * 1103515245u + 12345u; h[128 + x] = (uint8_t)(130 + (rnd >> 16) % 126); }
		for (int y = 0; y < 8; y++)
			for (int x = 0; x < 16; x++) {
				rnd = rnd * 1103515245u + 12345u;
				int v = (h[16 * y + 16 + (x + 15) % 16] + 2 * h[16 * y + 16 + x] + h[16 * y + 16 + (x + 1) % 16]) / 4 - (int)((rnd >> 16) % 44);
				h[16 * y + x] = (uint8_t)(v < 0 ? 0 : v);
			}
		for (int k = 0; k < 128; k++) led[k] = h[k] > 110 ? MV_LED_YELLOW : h[k] > 50 ? MV_LED_RED : MV_LED_OFF;
		break;
	}
	case 3:
		for (int k = 0; k < 128; k++) led[k] = (uint8_t)(((k & 15) + (k >> 4) + (int)p) / 2 % 4);
		break;
	}
	led_show();
}
static const uint32_t ANIM_US[4] = { 200000, 80000, 80000, 150000 };
static void dot_at(int x, int y) { if (x >= 0 && x < 16 && y >= 0 && y < 8) led[16 * y + x] = (uint8_t)color; }
static int led_mouse(const struct mv_event *e)  /* 1: taken */
{
	int x = e->x - 16, y = e->y - TOP - 12;
	x = x < 0 ? -1 : x / 24; y = y < 0 ? -1 : y / 24;
	if (e->type == MV_EV_BUTTON_DOWN) {
		if (e->button != 1 || x < 0 || x > 15 || y < 0 || y > 7) return 0;
		pen = 1; anim = -1; lx = x; ly = y;
	} else if (e->type == MV_EV_BUTTON_UP) { int r = pen; pen = 0; return r; }
	if (!pen) return 0;
	if (!(e->buttons & 1)) { pen = 0; return 1; }
	int dx = abs(x - lx), dy = abs(y - ly), n = dx > dy ? dx : dy;
	for (int k = 0; k <= n; k++) dot_at(n ? lx + (x - lx) * k / n : x, n ? ly + (y - ly) * k / n : y);
	if (n || e->type == MV_EV_BUTTON_DOWN) led_show();
	lx = x; ly = y;
	return 1;
}
static void bright_text(int show_it)
{
	char t[40];
	snprintf(t, sizeof t, T(70, "%ld of 16"), (long)mv_ui_get(u, e_br));
	fill(316, 222, 120, 20, C_PAGE);
	mv_text(ps, r13, 316, 238, t, -1, C_TXT);
	if (show_it) show(316, 222, 120, 20);
}
static void mtx_draw(void)
{
	led_board();
	mv_text(ps, b13, 420, 22, T(71, "Colour"), -1, C_TXT);
	mv_text(ps, r13, 12, 238, T(76, "Brightness"), -1, C_TXT);
	bright_text(0);
	mv_text(ps, r13, 12, 274, T(77, "Show:"), -1, C_TXT);
	mv_text(ps, r12, 12, 322, T(78, "Draw with the mouse. Leave the tab: the level meter is back."), -1, C_DIM);
}

/* ---------------------------------------------------------------- the USB port */
static int32_t ufd = -1;
static int hex_on;
static char out[1024];
static uint32_t nout;
static int llen;                        /* bytes in the line being received (lu.live) */
static void u_note(const char *s) { struct line *l = log_add(&lu); snprintf(l->b, sizeof l->b, "%s", s); lu.live = 0; }
static void u_byte(uint8_t c)
{
	n_in++;
	if (!hex_on && c == '\n' && lu.live) { lu.live = 0; return; }
	if (!hex_on && c == '\r') return;
	int full = hex_on ? llen >= 72 : llen >= 76 && (c & 0xC0) != 0x80;
	if (!lu.live || full || llen > 84) { log_add(&lu)->c = 1; lu.live = 1; llen = 0; }
	if (!hex_on && c == '\n') { lu.live = 0; return; }      /* an empty line */
	struct line *l = &lu.l[(lu.head + lu.n - 1) % LOG];
	if (hex_on) llen += snprintf(l->b + llen, sizeof l->b - (size_t)llen, "%02X ", c);
	else l->b[llen++] = (char)(c == '\t' ? ' ' : c < 32 || c == 127 ? '.' : c);
	lu.dirty = 1;
}
static void u_flush(void)
{
	if (ufd < 0 || !nout) return;
	int32_t n = mv_write(ufd, out, nout);
	if (n <= 0) return;                     /* full: the next tick */
	n_out += (uint32_t)n;
	nout -= (uint32_t)n;
	memmove(out, out + n, nout);
}
static void u_send(void)
{
	char b[260];
	int32_t n = mv_ui_text_get(u, e_field, b, sizeof b - 1);
	if (ufd < 0 || n < 0) return;
	if (n > (int32_t)sizeof b - 2) n = (int32_t)sizeof b - 2;
	if (nout + (uint32_t)n + 1 > sizeof out) { u_note(T(82, "The computer does not take the bytes")); return; }
	b[n] = 0;
	struct line *l = log_add(&lu);
	l->c = 2;
	snprintf(l->b, sizeof l->b, "%s", b);
	for (int k = (int)strlen(l->b); b[k] && k > 0 && (l->b[k - 1] & 0x80); ) {  /* cut: whole characters */
		int lead = (uint8_t)l->b[--k] >= 0xC0;
		l->b[k] = 0;
		if (lead) break;
	}
	lu.live = 0;
	b[n++] = '\n';
	memcpy(out + nout, b, (size_t)n);
	nout += (uint32_t)n;
	mv_ui_text(u, e_field, "");
	u_flush();
}
static void u_take(void)
{
	static uint8_t b[256];
	if (ufd < 0) {
		ufd = mv_open("/dev/usb", MV_O_RDWR | MV_O_NONBLOCK, 0);
		busy = ufd == MV_EBUSY;
		if (ufd < 0) return;
		u_note(T(83, "The port is open"));
	}
	for (int turn = 0; turn < 8; turn++) {
		int32_t n = mv_read(ufd, b, sizeof b);
		if (n <= 0) break;
		for (int32_t k = 0; k < n; k++) u_byte(b[k]);
	}
	u_flush();
}
static void usb_draw(void)
{
	mv_text(ps, b13, 12, 20, T(80, "The board's USB port as a serial one"), -1, C_TXT);
	log_draw(&lu);
	mv_text(ps, r12, 12, 326, T(81, "While this tab is open, the system's debug messages do not go to the port."), -1, C_DIM);
}

/* ---------------------------------------------------------------- the pages */
static void leave(void)                 /* the page's device given back */
{
	if (!have(page)) return;
	if (page == P_MIDI) {
		for (int k = 0; k < 2; k++) if (chord_off[k]) chord(k, 0);
		hush();
		if (midi_on) mv_midi_read(0, 0, 0);
		midi_on = 0;
		memset(note_on, 0, sizeof note_on);
	} else if (page == P_MTX) { if (!busy) mv_matrix(0, 0); pen = 0; }
	else if (page == P_USB && ufd >= 0) {
		u_flush();
		mv_close(ufd);
		ufd = -1; nout = 0;
		u_note(T(84, "The port is closed"));
	}
	lm.drag = lu.drag = 0;
	busy = 0;
}
static const uint8_t COLS[4] = { MV_LED_RED, MV_LED_YELLOW, MV_LED_GREEN, MV_LED_OFF };
static void swatches(void)              /* over the radio buttons' texts: again after each event (ui draws them anew) */
{
	mv_surface_t *s = mv_win_surface(w);
	for (int k = 0; s && k < 4; k++) {
		mv_rect_t r = rc(444, TOP + 36 + 24 * k, 12, 12);
		mv_fill(s, &r, LED_C[COLS[k]]);
	}
	mv_rect_t a = rc(444, TOP + 36, 12, 84);
	if (s) mv_win_update(w, &a);
}
static void draw_page(void)
{
	mv_fill(ps, 0, C_PAGE);
	if (!have(page)) {
		const char *a = T(10, "This core does not know the device."), *b = T(11, "Put a newer malvina.kg on the board's card.");
		mv_text(ps, b13, (CW - mv_text_width(b13, a, -1)) / 2, 150, a, -1, C_TXT);
		mv_text(ps, r13, (CW - mv_text_width(r13, b, -1)) / 2, 174, b, -1, C_DIM);
	} else if (page == P_PADS) pads_draw();
	else if (page == P_MIDI) midi_draw();
	else if (page == P_MTX) mtx_draw();
	else usb_draw();
	mv_surface_t *s = mv_win_surface(w);
	if (s) { mv_rect_t r = rc(0, 0, CW, PH); mv_copy(s, 0, TOP, ps, &r); }
	mv_ui_draw(u);                          /* its elements over the page (MV_UI_OWN: kept) */
	if (page == P_MTX && have(page)) swatches();
	status(1);
	mv_win_update(w, 0);
}
static void tick(int now_too);
static void enter(int p)
{
	page = p;
	mv_ui_set(u, e_tabs, p);
	retry_us = 0;
	draw_page();
	if (have(p)) {
		if (p == P_MTX) led_put((int)mv_ui_get(u, e_br));
		if (p == P_USB) mv_ui_focus(u, e_field);
		tick(1);
	}
}
static void tick(int now_too)
{
	static uint64_t draw_us;
	uint64_t now = mv_time_us();
	if (!have(page)) return;
	if (busy && !now_too) {                 /* another program's: again in a second */
		if (now < retry_us) return;
		retry_us = now + 1000000;
		if (page == P_MTX) led_put((int)mv_ui_get(u, e_br));
	}
	if (page == P_MIDI) {
		midi_take();                    /* sent on at once; drawn at most 25 times a second */
		for (int k = 0; k < 2; k++) if (chord_off[k] && now >= chord_off[k]) chord(k, 0);
	} else if (page == P_USB) u_take();
	if (page == P_MTX && anim >= 0 && now >= anim_us) { anim_us = now + ANIM_US[anim]; anim_step(); }
	if (now < draw_us && !now_too) return;
	draw_us = now + 40000;
	if (page == P_PADS) pads_tick(0);
	if (page == P_MIDI && keys_dirty) { keys_draw(); show(27, 32, 505, 74); }
	if (page == P_MIDI && lm.dirty) log_show(&lm);
	if (page == P_USB && lu.dirty) log_show(&lu);
	status(0);
}
static uint32_t due(void)
{
	uint32_t t = mv_ui_timeout(u), d = !have(page) ? 1000000 : busy ? 200000 : page == P_MIDI ? 5000 : page == P_USB ? 20000 : page == P_PADS ? 20000 : anim >= 0 ? 20000 : 200000;
	return t < d ? t : d;
}
static int32_t add(int pg, int kind, int fl, int x, int y, int ww, const char *t, int32_t v, int32_t lo, int32_t hi)
{
	struct mv_ui_item it = { .size = sizeof it };
	it.kind = (uint16_t)kind; it.flags = (uint16_t)(fl | (pg && !have(pg - 1) ? MV_UI_HIDDEN : 0));
	it.x = (int16_t)x; it.y = (int16_t)(pg ? y + TOP : y); it.w = (int16_t)ww;
	it.page = (uint8_t)pg; it.tabs = (int16_t)e_tabs; it.group = kind == MV_UI_RADIO;
	it.text = t; it.value = v; it.min = lo; it.max = hi;
	if (kind == MV_UI_SLIDER) it.h = 18;
	return mv_ui_add(u, &it);
}
static void build(void)
{
	e_tabs = add(0, MV_UI_TABS, 0, 10, 10, CW - 20, 0, 0, 0, 0);
	const char *tn[NPAGES] = { T(1, "Gamepads and buttons"), T(2, "MIDI"), T(3, "LED matrix"), T(4, "USB port") };
	mv_ui_items(u, e_tabs, tn, NPAGES);
	struct mv_ui_item own = { .size = sizeof own, .kind = MV_UI_OWN, .y = TOP, .w = CW, .h = PH + LINE_H, .text = "" };
	mv_ui_add(u, &own);                     /* the page and the status line: the program's */
	e_hear = add(2, MV_UI_CHECK, 0, 12, 282, 0, T(68, "Hear it on the board's synthesizer"), 1, 0, 0);
	e_chs = add(2, MV_UI_BUTTON, 0, 12, 312, 170, T(69, "A chord to the synthesizer"), 0, 0, 0);
	e_chp = add(2, MV_UI_BUTTON, hw.features & MV_HW_PC ? 0 : MV_UI_OFF, 192, 312, 170, T(79, "A chord to the computer"), 0, 0, 0);
	e_mclr = add(2, MV_UI_BUTTON, 0, CW - 112, 312, 100, T(5, "Clear"), 0, 0, 0);
	const char *cn[4] = { T(72, "Red"), T(73, "Yellow"), T(74, "Green"), T(75, "Off") };
	for (int k = 0; k < 4; k++) {
		char t[60];
		snprintf(t, sizeof t, "     %s", cn[k]);        /* room for the colour's square */
		e_col[k] = add(3, MV_UI_RADIO, 0, 420, 34 + 24 * k, 0, t, k == 0, 0, 0);
	}
	e_wipe = add(3, MV_UI_BUTTON, 0, 420, 148, 120, T(6, "Wipe"), 0, 0, 0);
	e_fill = add(3, MV_UI_BUTTON, 0, 420, 180, 120, T(7, "Fill"), 0, 0, 0);
	e_br = add(3, MV_UI_SLIDER, 0, 80, 225, 220, "", 5, 1, 16);
	const char *sn[4] = { T(12, "Faces"), T(13, "Running text"), T(14, "Fire"), T(15, "All colours") };
	static const int16_t SX[4] = { 80, 178, 316, 414 }, SW[4] = { 90, 130, 90, 100 };
	for (int k = 0; k < 4; k++) e_show[k] = add(3, MV_UI_BUTTON, 0, SX[k], 256, SW[k], sn[k], 0, 0, 0);
	e_field = add(4, MV_UI_FIELD, 0, 12, 242, CW - 24 - 120, "", 0, 0, 200);
	e_send = add(4, MV_UI_BUTTON, MV_UI_DEFAULT, CW - 122, 241, 110, T(8, "Send"), 0, 0, 0);
	e_hex = add(4, MV_UI_CHECK, 0, 12, 280, 0, T(9, "Show bytes (hex)"), 0, 0, 0);
	e_uclr = add(4, MV_UI_BUTTON, 0, CW - 122, 275, 110, T(5, "Clear"), 0, 0, 0);
}

enum { M_CLOSE = 10, M_ABOUT };
static void menu_set(void)
{
	static struct mv_menu_item m[4];
	m[0] = (struct mv_menu_item){ T(100, "File"), 1, 0, 0, 0, 0, 0, 0, 0 };
	m[1] = (struct mv_menu_item){ T(101, "Close"), M_CLOSE, 0, 1, 0, 0x1A, MV_MOD_CTRL, 0, 0 };
	m[2] = (struct mv_menu_item){ T(102, "Help"), 2, 0, 0, 0, 0, 0, 0, 0 };
	m[3] = (struct mv_menu_item){ T(103, "About"), M_ABOUT, 0, 1, 0, 0, 0, 0, 0 };
	mv_win_menu(w, m, 4);
}
static void ui_act(const struct mv_ui_act *a)
{
	if (a->id == e_tabs && a->what == MV_UI_CHANGE) { int p = a->value; leave(); enter(p); return; }
	if (a->id == e_hear && a->what == MV_UI_CHANGE) { hear = a->value != 0; if (!hear) hush(); return; }
	if (a->id == e_br && a->what == MV_UI_CHANGE) { led_put(a->value); bright_text(1); return; }
	if (a->id == e_hex && a->what == MV_UI_CHANGE) { hex_on = a->value != 0; lu.live = 0; return; }
	if ((a->id == e_field && a->what == MV_UI_ENTER) || (a->id == e_send && a->what == MV_UI_PRESS)) { u_send(); tick(1); return; }
	for (int k = 0; k < 4; k++) {
		if (a->id == e_col[k] && a->what == MV_UI_CHANGE && a->value) { color = COLS[k]; return; }
		if (a->id == e_show[k] && a->what == MV_UI_PRESS) { anim = k; phase = 0; anim_us = 0; tick(1); return; }
	}
	if (a->what != MV_UI_PRESS) return;
	if (a->id == e_chs) chord(0, 1);
	else if (a->id == e_chp) chord(1, 1);
	else if (a->id == e_mclr) { log_clear(&lm); n_msg = 0; tick(1); }
	else if (a->id == e_uclr) { log_clear(&lu); n_in = n_out = 0; tick(1); }
	else if (a->id == e_wipe || a->id == e_fill) { anim = -1; memset(led, a->id == e_fill ? color : MV_LED_OFF, sizeof led); led_show(); }
}
static void about(void)
{
	struct mv_win_new n = { sizeof n, T(103, "About"), MV_WIN_CENTER, MV_WIN_CENTER, 340, 144, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	mv_win_t *d = mv_win_open(&n);
	if (!d) return;
	mv_ui_t *au = mv_ui_new(d);
	static uint16_t px[48 * 48];
	char p[96];
	mv_surface_t *ic = 0;
	if (mv_proc_path(mv_task_self(), p, sizeof p) > 0 && mvx2_info(p, 0, 0, 0, px) >= 0 && (ic = mv_surface_new(48, 48, MV_FMT_ARGB4444, 0)))
		mv_put(ic, 0, 0, px, 48, 48, 96, MV_FMT_ARGB4444);
	int32_t ok = -1;
	if (au) {
		struct mv_ui_item it = { sizeof it, MV_UI_BUTTON, MV_UI_DEFAULT, 340 - 96, 144 - 40, 80, 0, 0, 0, 0, "OK", 0, 0, 0, 0, 0 };
		ok = mv_ui_add(au, &it);
		mv_ui_draw(au);
	}
	mv_surface_t *s = mv_win_surface(d);
	if (s) {
		if (ic) mv_blend(s, 16, 16, ic, 0);
		mv_text(s, b13, 80, 34, T(0, "Device check"), -1, C_TXT);
		mv_text(s, r13, 80, 54, T(104, "Gamepads, MIDI, the matrix, the port"), -1, C_DIM);
		mv_text(s, r13, 80, 72, "Malvina, 2026", -1, C_DIM);
		mv_win_update(d, 0);
	}
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	for (;;) {
		uint32_t t = due(), t2 = au ? mv_ui_timeout(au) : MV_FOREVER;
		int got = mv_event(&e, t < t2 ? t : t2) == 1;
		tick(0);                        /* the devices go on under it */
		if (got && e.win != d) continue;        /* modal */
		if (got && e.type == MV_EV_CLOSE) break;
		if (got && e.type == MV_EV_KEY_DOWN && (e.key == 0x29 || e.key == 0x28)) break;
		if (au && mv_ui_event(au, got ? &e : 0, &a) == 1 && a.id == ok && a.what == MV_UI_PRESS) break;
	}
	if (ic) mv_surface_free(ic);
	if (au) mv_ui_free(au);
	mv_win_close(d);
}
static void fonts(void)                  /* the program's, by the system's look: at the start, at a new look */
{
	th_font(&r11, 0, 11, 0);
	th_font(&r12, 0, 12, 0);
	th_font(&r13, 0, 13, 0);
	th_font(&b12, 0, 12, MV_FONT_BOLD);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
}
int main(void)
{
	l10n_cat = mv_cat_open("devices");      /* named as its file (mvx2_local_name: the top bar, the menus) */
	mv_hw_info(&hw);
	th_take();
	fonts();
	struct mv_win_new n = { sizeof n, T(0, "Device check"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	if (!(ps = mv_surface_new(CW, PH, MV_FMT_RGB565, 0)) || !(w = mv_win_open(&n)) || !(u = mv_ui_new(w))) return 1;
	led_dots();
	menu_set();
	build();
	enter(P_PADS);
	struct mv_event e = { .size = sizeof e };
	struct mv_ui_act a = { .size = sizeof a };
	while (!quit) {
		int got = mv_event(&e, due()) == 1;
		if (th_new()) { fonts(); mv_ui_draw(u); draw_page(); status(1); }
		tick(0);
		if (got && e.win == w) {
			if (e.type == MV_EV_CLOSE) { quit = 1; break; }
			if (e.type == MV_EV_MENU) { if (e.key == M_CLOSE) quit = 1; else if (e.key == M_ABOUT) about(); continue; }
			if ((e.type >= MV_EV_MOUSE_MOVE && e.type <= MV_EV_WHEEL) && have(page)
			    && ((page == P_MTX && e.type != MV_EV_WHEEL && led_mouse(&e)) || (page == P_MIDI && log_mouse(&lm, &e)) || (page == P_USB && log_mouse(&lu, &e)))) continue;
		}
		if (mv_ui_event(u, got ? &e : 0, &a) == 1) ui_act(&a);
		if (got && page == P_MTX && have(page)) swatches();
	}
	leave();
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
