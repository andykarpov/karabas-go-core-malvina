/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: /disk/Programs/Plasma.mvx, «Плазма» (О46, the approved sketch docs/sketches/o46-online.png A - C): a terminal
 * of PLATO, the learning system of the 1960s - 80s (IRATA.ONLINE, Cyber1). The first page: the services (apps/online/online.h);
 * then the screen, 512 x 512 dot for dot, and the PLATO keys on the right. A click on the screen is a touch.
 * The protocol: platocore.c (built on the PC too: tests/o46plasma), the characters: platofont.h.
 * The picture (pic) is kept in the video memory in the colours shown. Another look («Оранжевая плазма»): what came since the
 * screen was last cleared is kept (hist) and drawn again in the new colours, from the state at that clear.
 * Ctrl + a letter is a PLATO key (as in PLATOTerm), so the menus have no such shortcuts of the usual kind. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "snd.h"
#include "theme.h"
#include "locale.h"
#include "l10n.h"
#include "about.h"
#include "platocore.h"
#include "platofont.h"

static mv_catalog_t *l10n_cat;
static mv_win_t *w;
static mv_ui_t *u;
static mv_font_t *r11, *r13, *b13;
#define ONL_NAME "plasma"
#define ONL_PORT 8005
#include "../online/online.h"

#define SCR 512
#define PANEL 150
#define SX 800
#define SY 600
#define ORANGE_R 255
#define ORANGE_G 122
#define ORANGE_B 24

static int quit, term, full;            /* term: the screen's page, else the services' */
static int keys_on = 1, orange;         /* the settings */
static int px0, py0;                    /* the screen's place in the window */
static uint64_t up_at;                  /* connected since; 0: not */
static const char *fixed_time;          /* PLASMA_TIME=hh:mm:ss (the test's frames) */
static char service[32];

/* ---------------------------------------------------------------- the screen */
static struct plato P;
static mv_surface_t *pic, *atlas, *big; /* RGB565; A4: 32 characters a row, M0, M1 (160), then the loaded (128); one drawn big or turned */
static uint8_t loaded[128][16];
static uint32_t rgb[2];                 /* the server's colours: ink, ground */
static int dx0 = SCR, dy0 = SCR, dx1, dy1;      /* changed, not shown yet (y down) */
static int replay;
static char cells[32][65];              /* the text on the screen, for «Копировать» */
/* since the last clear */
#define HIST 32768
static uint8_t *hist;
static uint32_t nhist;
static int hist_lost;
static struct { struct plato p; uint32_t rgb[2]; uint8_t loaded[128][16]; } snap;

static uint32_t shade(uint32_t c)
{
	if (!orange) return 0xFF000000u | c;
	uint32_t r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255, m = r > g ? r : g;
	if (b > m) m = b;
	m = (m + (r * 77 + g * 151 + b * 28) / 256) / 2;        /* between the brightness and the largest: blue stays seen */
	return 0xFF000000u | ORANGE_R * m / 255 << 16 | ORANGE_G * m / 255 << 8 | ORANGE_B * m / 255;
}
static uint32_t ink(void) { return shade(rgb[P.mode == PL_ERASE || P.mode == PL_INVERSE]); }
static void dirty(int x0, int y0, int x1, int y1)       /* x1, y1 past the end */
{
	if (x0 < dx0) dx0 = x0;
	if (y0 < dy0) dy0 = y0;
	if (x1 > dx1) dx1 = x1;
	if (y1 > dy1) dy1 = y1;
}
static void fill(int x, int y, int cw, int ch, uint32_t c)
{
	mv_rect_t r = { x, y, cw, ch };
	mv_fill(pic, &r, c);
	dirty(x, y, x + cw, y + ch);
}
static void glyph_rows(int n, const uint8_t *g)         /* the atlas's character n */
{
	uint8_t a[16][4];
	for (int r = 0; r < 16; r++)
		for (int c = 0; c < 4; c++) a[r][c] = (uint8_t)((g[r] >> (7 - 2 * c) & 1 ? 0xF0 : 0) | (g[r] >> (6 - 2 * c) & 1 ? 0x0F : 0));
	mv_put(atlas, n % 32 * 8, n / 32 * 16, a, 8, 16, 4, MV_FMT_A4);
}
static int glyph_of(int c) { return P.mem == 0 ? c - 32 : P.mem == 1 ? (c < 96 ? c + 64 : 0) : 160 + (c - 32) + (P.mem == 3 ? 64 : 0); }
static const uint8_t *glyph_bits(int n) { return n < 160 ? PLATO_FONT[n] : loaded[(n - 160) & 127]; }

static void op_send(void *x, const uint8_t *b, uint32_t n) { (void)x; if (!replay) onl_send(b, n); }
static void op_clear(void *x)
{
	(void)x;
	fill(0, 0, SCR, SCR, shade(rgb[1]));
	memset(cells, 0, sizeof cells);
}
static void op_block(void *x, int x0, int y0, int x1, int y1)
{
	(void)x;
	int l = x0 < x1 ? x0 : x1, r = x0 + x1 - l, b = y0 < y1 ? y0 : y1, t = y0 + y1 - b;
	fill(l, SCR - 1 - t, r - l + 1, t - b + 1, ink());
	for (int cy = (SCR - 1 - t + 8) / 16; cy < 32 && cy * 16 + 8 <= SCR - 1 - b; cy++)
		for (int cx = (l + 4) / 8; cx < 64 && cx * 8 + 4 <= r; cx++) cells[cy][cx] = 0;
}
static void op_dot(void *x, int px, int py)
{
	(void)x;
	mv_plot(pic, px, SCR - 1 - py, ink());
	dirty(px, SCR - 1 - py, px + 1, SCR - py);
}
static void op_line(void *x, int x0, int y0, int x1, int y1)
{
	(void)x;
	y0 = SCR - 1 - y0;
	y1 = SCR - 1 - y1;
	if (y0 == y1) { fill(x0 < x1 ? x0 : x1, y0, (x0 < x1 ? x1 - x0 : x0 - x1) + 1, 1, ink()); return; }
	mv_line(pic, x0, y0, x1, y1, ink());
	dirty(x0 < x1 ? x0 : x1, y0 < y1 ? y0 : y1, (x0 > x1 ? x0 : x1) + 1, (y0 > y1 ? y0 : y1) + 1);
}
static void text_big(int x, int y, int c)               /* a character of double size or turned (up the screen); x, y: its lower left corner */
{
	const uint8_t *g = glyph_bits(glyph_of(c));
	uint8_t a[32][16];
	int s = P.bold ? 2 : 1, cw = (P.rotate ? 16 : 8) * s, ch = (P.rotate ? 8 : 16) * s;
	memset(a, 0, sizeof a);
	for (int v = 0; v < ch; v++)
		for (int h = 0; h < cw; h++) {
			int gx = P.rotate ? 7 - v / s : h / s, gy = P.rotate ? h / s : v / s;
			if (g[gy] >> (7 - gx) & 1) a[v][h / 2] |= h & 1 ? 0x0F : 0xF0;
		}
	mv_put(big, 0, 0, a, 32, 32, 16, MV_FMT_A4);
	mv_rect_t from = { 0, 0, cw, ch };
	int left = P.rotate ? x - cw + 1 : x, top = SCR - y - ch;
	if (P.mode == PL_REWRITE || P.mode == PL_INVERSE) fill(left, top, cw, ch, shade(rgb[P.mode == PL_REWRITE]));
	mv_mask(pic, left, top, big, &from, ink());
	dirty(left, top, left + cw, top + ch);
}
static void op_text(void *x, int px, int py, const uint8_t *ch, int n)
{
	(void)x;
	if (P.bold || P.rotate) { for (int i = 0; i < n; i++) text_big(px, py, ch[i]); return; }
	int top = SCR - 16 - py;
	if (P.mode == PL_REWRITE || P.mode == PL_INVERSE) fill(px, top, 8 * n, 16, shade(rgb[P.mode == PL_REWRITE]));
	for (int i = 0; i < n; i++) {
		int g = glyph_of(ch[i]), cx = (px + 8 * i + 4) / 8, cy = (top + 8) / 16;
		mv_rect_t from = { g % 32 * 8, g / 32 * 16, 8, 16 };
		mv_mask(pic, px + 8 * i, top, atlas, &from, ink());
		if (P.mem == 0 && cx < 64 && cy >= 0 && cy < 32 && (ch[i] != ' ' || P.mode == PL_REWRITE || P.mode == PL_ERASE))
			cells[cy][cx] = P.mode == PL_ERASE ? 0 : (char)ch[i];
	}
	dirty(px, top, px + 8 * n, top + 16);
}
static void op_colour(void *x, int back, uint32_t c) { (void)x; rgb[back] = c; }
static void op_glyph(void *x, int n, const uint8_t *rows)
{
	(void)x;
	memcpy(loaded[n], rows, 16);
	glyph_rows(160 + n, rows);
}
static void op_beep(void *x) { (void)x; if (!replay) mv_beep(MV_BEEP_INFO); }
static void panel_state(void);
static void op_mode(void *x) { (void)x; if (!replay && term) panel_state(); }
/* the area of the place's colour filled with the ink: by runs, in the picture itself */
static void op_paint(void *x, int sx, int sy)
{
	static struct { int16_t x, y; } st[1024];
	struct mv_surface_info si = { .size = sizeof si };
	uint32_t c = ink();
	uint16_t to = (uint16_t)((c >> 8 & 0xF800) | (c >> 5 & 0x07E0) | (c >> 3 & 0x001F)), from;
	int n = 1, x0 = sx, x1 = sx, y0 = SCR - 1 - sy, y1 = y0;
	(void)x;
	mv_surface_info(pic, &si);
	uint32_t pitch = si.stride / 2;
	uint16_t *b = mv_surface_lock(pic);
	from = b[(uint32_t)y0 * pitch + (uint32_t)sx];
	st[0].x = (int16_t)sx;
	st[0].y = (int16_t)y0;
	if (from == to) n = 0;
	while (n) {
		int l = st[--n].x, y = st[n].y, r = l;
		uint16_t *row = b + (uint32_t)y * pitch;
		if (row[l] != from) continue;
		while (l > 0 && row[l - 1] == from) l--;
		while (r < SCR - 1 && row[r + 1] == from) r++;
		for (int i = l; i <= r; i++) row[i] = to;
		if (l < x0) x0 = l;
		if (r > x1) x1 = r;
		if (y < y0) y0 = y;
		if (y > y1) y1 = y;
		for (int d = -1; d <= 1; d += 2) {      /* the first dot of each run above, below */
			if (y + d < 0 || y + d >= SCR) continue;
			const uint16_t *q = d < 0 ? row - pitch : row + pitch;
			for (int i = l; i <= r; i++)
				if (q[i] == from && (i == l || q[i - 1] != from) && n < (int)(sizeof st / sizeof st[0])) { st[n].x = (int16_t)i; st[n++].y = (int16_t)(y + d); }
		}
	}
	mv_surface_unlock(pic);
	dirty(x0, y0, x1 + 1, y1 + 1);
}
static const struct plato_ops OPS = { op_send, op_clear, op_block, op_dot, op_line, op_text, op_colour, op_paint, op_glyph, op_beep, op_mode };

static void feed(const uint8_t *b, uint32_t n)
{
	for (uint32_t i = 0; i < n;) {
		uint32_t k = plato_feed(&P, b + i, n - i);
		if (P.cleared) {
			snap.p = P;
			memcpy(snap.rgb, rgb, sizeof rgb);
			memcpy(snap.loaded, loaded, sizeof loaded);
			nhist = 0;
			hist_lost = 0;
		} else if (!hist || nhist + k > HIST) hist_lost = 1;
		else { memcpy(hist + nhist, b + i, k); nhist += k; }
		i += k;
	}
}
static void look_again(void)            /* the other colours: the screen drawn again (too much of it: only what comes next) */
{
	if (hist_lost || !pic) return;
	struct plato now = P;
	replay = 1;
	P = snap.p;
	memcpy(rgb, snap.rgb, sizeof rgb);
	memcpy(loaded, snap.loaded, sizeof loaded);
	for (int i = 0; i < 128; i++) glyph_rows(160 + i, loaded[i]);
	op_clear(0);
	for (uint32_t i = 0; i < nhist;) i += plato_feed(&P, hist + i, nhist - i);
	P = now;
	replay = 0;
}
static void screen_new(void)            /* a connection: all as at the power on */
{
	rgb[0] = 0xFFFFFF;
	rgb[1] = 0;
	memset(loaded, 0, sizeof loaded);
	for (int i = 0; i < 128; i++) glyph_rows(160 + i, loaded[i]);
	plato_init(&P, &OPS, 0);
	feed(0, 0);
	snap.p = P;
	memcpy(snap.rgb, rgb, sizeof rgb);
	memset(snap.loaded, 0, sizeof snap.loaded);
	nhist = 0;
	hist_lost = 0;
}
static void show(void)                  /* what changed: to the window */
{
	if (dx0 < 0) dx0 = 0;
	if (dy0 < 0) dy0 = 0;
	if (dx1 > SCR) dx1 = SCR;
	if (dy1 > SCR) dy1 = SCR;
	mv_surface_t *s = mv_win_surface(w);
	if (term && s && dx1 > dx0 && dy1 > dy0) {
		mv_rect_t r = { dx0, dy0, dx1 - dx0, dy1 - dy0 };
		mv_copy(s, px0 + dx0, py0 + dy0, pic, &r);
		r.x += px0;
		r.y += py0;
		mv_win_update(w, &r);
	}
	dx0 = dy0 = SCR;
	dx1 = dy1 = 0;
}

/* ---------------------------------------------------------------- the page of the screen */
#define C_PAGE ONL_C_PAGE
#define C_TXT ONL_C_TXT
#define C_DIM ONL_C_DIM
#define C_SEP TH(0xFFD2D6DCu, TD_SEP)
#define C_ON TH(0xFF288250u, 0xFF6CC88Au)
#define NK 10
static const struct { const char *name, *key; uint8_t pk; } KEYS[NK] = {
	{ "NEXT", "Enter", PK_NEXT }, { "BACK", "Ctrl+B", PK_BACK }, { "HELP", "Ctrl+H", PK_HELP }, { "LAB", "Ctrl+L", PK_LAB }, { "DATA", "Ctrl+D", PK_DATA },
	{ "STOP", "Ctrl+S", PK_STOP }, { "EDIT", "Ctrl+E", PK_EDIT }, { "ANS", "Ctrl+A", PK_ANS }, { "TERM", "Ctrl+T", PK_TERM }, { "ERASE", "Backspace", PK_ERASE } };
static int32_t b_key[NK], c_shift, a_lost, d_save;
static uint32_t shown_s = ~0u;

static void panel_state(void)           /* the two lines under the keys */
{
	mv_surface_t *s = mv_win_surface(w);
	if (!term || !keys_on || !s) return;
	int32_t x = px0 + SCR + 10, y = py0 + 396;
	mv_rect_t r = { x, y, PANEL - 14, 40 };
	char b[64], t[16];
	uint32_t e = up_at ? (uint32_t)((mv_time_us() - up_at) / 1000000) : 0;
	shown_s = e;
	mv_fill(s, &r, C_PAGE);
	snprintf(t, sizeof t, "%02u:%02u:%02u", (unsigned)(e / 3600 % 100), (unsigned)(e / 60 % 60), (unsigned)(e % 60));
	if (up_at) snprintf(b, sizeof b, T(10, "connected %s"), fixed_time ? fixed_time : t);
	else snprintf(b, sizeof b, "%s", onl_busy() ? T(11, "connecting…") : T(12, "not connected"));
	uint32_t c = up_at ? C_ON : onl_busy() ? C_DIM : ONL_C_ERR;
	mv_rect_t dot[2] = { { x, y + 7, 6, 4 }, { x + 1, y + 6, 4, 6 } };
	mv_fill(s, &dot[0], c);
	mv_fill(s, &dot[1], c);
	mv_text(s, r11, x + 10, y + 13, b, -1, c);
	if (up_at) mv_text(s, r11, x, y + 31, P.touch ? T(13, "touch is on") : T(14, "touch is off"), -1, C_DIM);
	mv_win_update(w, &r);
}
static void term_draw(void)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	mv_ui_draw(u);
	if (full) {                             /* round the screen and the keys: black */
		int32_t cw = SCR + (keys_on ? PANEL : 0);
		mv_rect_t r[4] = { { 0, 0, SX, py0 }, { 0, py0 + SCR, SX, SY - py0 - SCR }, { 0, py0, px0, SCR }, { px0 + cw, py0, SX - px0 - cw, SCR } };
		for (int i = 0; i < 4; i++) mv_fill(s, &r[i], 0xFF000000u);
	}
	if (keys_on) {
		for (int i = 0; i < NK; i++) mv_text(s, r11, px0 + SCR + 88, py0 + 10 + 34 * i + 17, KEYS[i].key, -1, C_DIM);
		mv_rect_t l = { px0 + SCR + 10, py0 + 388, PANEL - 20, 1 };
		mv_fill(s, &l, C_SEP);
	}
	mv_win_update(w, 0);
	dirty(0, 0, SCR, SCR);
	show();
	panel_state();
}
static void term_page(void)
{
	int32_t cw = SCR + (keys_on ? PANEL : 0);
	struct mv_ui_item it = { .size = sizeof it };
	px0 = full ? (SX - cw) / 2 : 0;
	py0 = full ? (SY - SCR) / 2 : 0;
	it.kind = MV_UI_OWN; it.x = (int16_t)px0; it.y = (int16_t)py0; it.w = SCR; it.h = SCR;
	mv_ui_add(u, &it);
	if (keys_on) {
		it.kind = MV_UI_BUTTON; it.x = (int16_t)(px0 + SCR + 10); it.w = 70; it.h = 0;
		for (int i = 0; i < NK; i++) {
			it.y = (int16_t)(py0 + 10 + 34 * i); it.text = KEYS[i].name; it.flags = i ? 0 : MV_UI_DEFAULT;
			b_key[i] = mv_ui_add(u, &it);
		}
		it.kind = MV_UI_CHECK; it.y = (int16_t)(py0 + 358); it.w = PANEL - 20; it.flags = 0; it.text = T(15, "with SHIFT");
		c_shift = mv_ui_add(u, &it);
	}
	mv_ui_focus(u, 0);
	term_draw();
}
static void menu_set(void);
static mv_rect_t home;                  /* the services' window */
static void page(void)                  /* the page's elements anew, for the window as it is now */
{
	if (u) mv_ui_free(u);
	a_lost = d_save = 0;
	if (!(u = mv_ui_new(w))) { quit = 1; return; }
	if (term) term_page();
	else onl_page(T(16, "PLATO services:"));
	menu_set();
}
static void window(void)                /* its size and title by the page */
{
	char b[80];
	if (full && !term) { full = 0; mv_win_fullscreen(w, 0); }
	if (!full) {
		mv_win_resize(w, term ? SCR + (keys_on ? PANEL : 0) : ONL_W, term ? SCR : ONL_H);
		if (term) mv_win_move(w, 30, 24);
		else mv_win_move(w, home.x, home.y);
	}
	snprintf(b, sizeof b, term ? "%s — %s" : "%s", T(0, "Plasma"), service);
	mv_win_title(w, b);
	page();
}
static void to_services(void)
{
	onl_stop();
	up_at = 0;
	term = 0;
	onl_say("", 0);
	window();
}

/* ---------------------------------------------------------------- the settings */
static void cfg_line(const char *k, int v)
{
	if (!strcmp(k, "keys")) keys_on = v != 0;
	else if (!strcmp(k, "orange")) orange = v != 0;
}
static void cfg_save(void)
{
	char b[64];
	snprintf(b, sizeof b, "keys %d\norange %d\n", keys_on, orange);
	onl_cfg_write(b);
}

/* ---------------------------------------------------------------- the menu */
enum { A_SERV = 1, A_OFF, A_SAVE, A_QUIT, A_COPY, A_PASTE, A_FULL, A_PANEL, A_COLOUR, A_ORANGE, A_HELP, A_ABOUT, A_KEY = 100 };
static struct mv_menu_item menu[MV_MENU_ITEMS];
static int nmenu;
static void item(const char *t, uint32_t id, int fl, int lv, uint32_t key, uint32_t mods)
{
	menu[nmenu++] = (struct mv_menu_item){ t, id, (uint16_t)fl, (uint8_t)lv, 0, key, mods, 0, 0 };
}
static void menu_set(void)
{
	static const struct { const char *name; uint8_t pk, hid, shift; } MK[] = {
		{ "BACK", PK_BACK, 0x05, 0 }, { "HELP", PK_HELP, 0x0B, 0 }, { "LAB", PK_LAB, 0x0F, 0 }, { "DATA", PK_DATA, 0x07, 0 }, { "STOP", PK_STOP, 0x16, 0 },
		{ "EDIT", PK_EDIT, 0x08, 0 }, { "ANS", PK_ANS, 0x04, 0 }, { "TERM", PK_TERM, 0x17, 0 }, { "", 0, 0, 0 },
		{ "COPY", PK_COPY, 0x06, 0 }, { "FONT", PK_FONT, 0x09, 0 }, { "MICRO", PK_MICRO, 0x10, 0 }, { "SQUARE", PK_SQUARE, 0x14, 0 }, { "ACCESS", PK_ACCESS, 0x14, 1 },
		{ "SUPER", PK_SUPER, 0x13, 0 }, { "SUB", PK_SUB, 0x1C, 0 }, { "", 0, 0, 0 },
		{ "× MULTIPLY", PK_MULTIPLY, 0x1B, 0 }, { "÷ DIVIDE", PK_DIVIDE, 0x0A, 0 }, { "SIGMA", PK_PLUS | PK_SHIFT, 0x2E, 0 }, { "DELTA", PK_MINUS | PK_SHIFT, 0x2D, 0 } };
	int off = term && up_at ? 0 : MV_MENU_OFF, scr = term ? 0 : MV_MENU_OFF;
	nmenu = 0;
	item(T(20, "File"), 90, 0, 0, 0, 0);
	item(T(21, "Services…"), A_SERV, scr, 1, 0x3B, 0);                      /* F2 */
	item(T(22, "Disconnect"), A_OFF, off, 1, 0, 0);
	item("", 91, MV_MENU_SEP, 1, 0, 0);
	item(T(23, "Save the screen…"), A_SAVE, scr, 1, 0x3E, 0);               /* F5 */
	item("", 92, MV_MENU_SEP, 1, 0, 0);
	item(T(24, "Close"), A_QUIT, 0, 1, 0, 0);
	item(T(25, "Edit"), 93, 0, 0, 0, 0);
	item(T(26, "Copy the text"), A_COPY, scr, 1, 0x49, MV_MOD_CTRL);        /* Ctrl+Ins */
	item(T(27, "Paste"), A_PASTE, off, 1, 0x49, MV_MOD_SHIFT);
	item(T(28, "View"), 94, 0, 0, 0, 0);
	item(T(29, "Full screen"), A_FULL, scr | (full ? MV_MENU_CHECKED : 0), 1, 0x44, 0);
	item(T(30, "PLATO keys at the side"), A_PANEL, keys_on ? MV_MENU_CHECKED : 0, 1, 0, 0);
	item("", 95, MV_MENU_SEP, 1, 0, 0);
	item(T(31, "The server's colours"), A_COLOUR, orange ? 0 : MV_MENU_CHECKED, 1, 0, 0);
	item(T(32, "Orange plasma"), A_ORANGE, orange ? MV_MENU_CHECKED : 0, 1, 0, 0);
	item(T(33, "Keys"), 96, 0, 0, 0, 0);
	for (unsigned i = 0; i < sizeof MK / sizeof MK[0]; i++)
		item(MK[i].name, MK[i].pk ? (uint32_t)A_KEY + MK[i].pk : 200u + i, MK[i].pk ? off : MV_MENU_SEP, 1, MK[i].hid, MK[i].pk ? MV_MOD_CTRL | (MK[i].shift ? MV_MOD_SHIFT : 0) : 0);
	item(T(34, "Help"), 97, 0, 0, 0, 0);
	item(T(35, "PLATO keys"), A_HELP, 0, 1, 0x3A, 0);                       /* F1 */
	item(T(36, "About"), A_ABOUT, 0, 1, 0, 0);
	mv_win_menu(w, menu, (uint32_t)nmenu);
}

/* ---------------------------------------------------------------- the clipboard */
#define CLIP "text/plain;charset=utf-8"
static char paste[2048];
static int npaste, apaste;              /* sent by a few: the server answers each */
static void copy_text(void)
{
	static char b[32 * 65 + 1];
	int n = 0, end = 0;
	for (int y = 0; y < 32; y++) {
		int l = 64;
		while (l && (cells[y][l - 1] == 0 || cells[y][l - 1] == ' ')) l--;
		for (int x = 0; x < l; x++) b[n++] = cells[y][x] ? cells[y][x] : ' ';
		if (l) end = n;
		if (n) b[n++] = '\n';
	}
	mv_clip_put(CLIP, b, (uint32_t)end);
}
static void paste_take(void)
{
	int32_t n = mv_clip_get(CLIP, paste, sizeof paste);
	npaste = n < 0 ? 0 : n > (int32_t)sizeof paste ? (int)sizeof paste : (int)n;
	apaste = 0;
}
static void paste_some(void)
{
	static uint64_t t;
	if (apaste >= npaste || mv_time_us() < t) return;
	t = mv_time_us() + 60000;
	for (int i = 0; i < 4 && apaste < npaste; i++) {
		int c = (unsigned char)paste[apaste++];
		if (c == '\n') { plato_key(&P, PK_NEXT); break; }
		plato_char(&P, c);
	}
}

/* ---------------------------------------------------------------- what the user does */
static void full_set(int on)
{
	if (!term || on == full) return;
	full = on;
	if (mv_win_fullscreen(w, on) < 0) full = !on;
	window();
}
static void look_set(int on)
{
	if (on == orange) return;
	orange = on;
	look_again();
	show();
	cfg_save();
	menu_set();
}
static void lost(void)
{
	const char *b[3] = { T(40, "Again"), T(41, "Services"), T(42, "Close") };
	char t[200];
	snprintf(t, sizeof t, "%s", onl_why());
	onl_stop();
	up_at = 0;
	npaste = 0;
	panel_state();
	menu_set();
	a_lost = mv_ui_alert(u, service, t, b, 3);
}
static void again(void)
{
	if (onl_start(onl_s[onl_sel].host, onl_s[onl_sel].port) < 0) { to_services(); return; }
	panel_state();
}
static void act(uint32_t id)
{
	static const char *const ok[] = { "OK" };
	if (id >= A_KEY) { plato_key(&P, (int)(id - A_KEY)); return; }
	switch (id) {
	case A_SERV: to_services(); break;
	case A_OFF: onl_stop(); up_at = 0; npaste = 0; panel_state(); menu_set(); break;
	case A_SAVE: {
		struct mv_ui_file f = { sizeof f, MV_UI_FILE_SAVE, 0, "/disk/Pictures/plato.png", "PNG\tpng" };
		int32_t d = mv_ui_file(u, &f);
		if (d > 0) d_save = d;
		break;
	}
	case A_QUIT: quit = 1; break;
	case A_COPY: copy_text(); break;
	case A_PASTE: paste_take(); break;
	case A_FULL: full_set(!full); break;
	case A_PANEL: keys_on = !keys_on; cfg_save(); if (term) window(); else menu_set(); break;
	case A_COLOUR: look_set(0); break;
	case A_ORANGE: look_set(1); break;
	case A_HELP:
		mv_ui_alert(u, T(35, "PLATO keys"), T(43, "Enter: NEXT. Backspace: ERASE. Tab: TAB. Esc: ASSIGN. The arrows: w, a, d, x, as on the PLATO keyboard. Ctrl + a letter: the keys of the menu Keys; with Shift: the second ones (SHIFT-NEXT, SHIFT-BACK…). A click on the screen: a touch, when the lesson asks for it. The letters are English in any layout."), ok, 1);
		break;
	case A_ABOUT: {
		const char *const what[] = { T(37, "A terminal of PLATO: lessons, talks and games"), T(38, "of the computer learning system of the 1960s – 80s"), 0 };
		const char *const more[] = { T(39, "After PAD by Steve Peltz; characters from PLATOTerm by Thomas Cherryhomes"), 0 };
		mv_about_show(&(struct mv_about){ .title = T(36, "About"), .name = T(0, "Plasma"), .version = T(44, "Version %s"), .what = what, .more = more });
		break;
	}
	}
}
static uint32_t last_key;
static int key_down(const struct mv_event *e)   /* 1: a PLATO key */
{
	static const uint8_t CTRL[26] = { PK_ANS, PK_BACK, PK_COPY, PK_DATA, PK_EDIT, PK_FONT, PK_DIVIDE, PK_HELP, 0, 0, 0, PK_LAB, PK_MICRO,
		PK_NEXT, 0, PK_SUPER, PK_SQUARE, 0, PK_STOP, PK_TERM, 0, 0, 0, PK_MULTIPLY, PK_SUB, 0 };
	uint32_t k = e->key, m = e->mods;
	int sh = m & MV_MOD_SHIFT ? PK_SHIFT : 0, pk = 0;
	last_key = k;
	if (m & (MV_MOD_ALT | MV_MOD_GUI)) return 0;
	if (k == 0x43 && full) { full_set(0); return 0; }       /* F10: back to the window with its menu, as the system does */
	if (m & MV_MOD_CTRL) {
		if (k >= 0x04 && k <= 0x1D) pk = CTRL[k - 4];
		else if (k == 0x2E || k == 0x57) pk = PK_PLUS | PK_SHIFT;
		else if (k == 0x2D || k == 0x56) pk = PK_MINUS | PK_SHIFT;
		if (!pk) return 0;
	} else switch (k) {
	case 0x28: case 0x58: pk = PK_NEXT; break;
	case 0x2A: pk = PK_ERASE; break;
	case 0x2B: pk = PK_TAB; break;
	case 0x29: pk = PK_ASSIGN; sh = 0; break;
	case 0x52: plato_char(&P, 'w'); return 1;
	case 0x51: plato_char(&P, 'x'); return 1;
	case 0x50: plato_char(&P, 'a'); return 1;
	case 0x4F: plato_char(&P, 'd'); return 1;
	default: return 0;
	}
	plato_key(&P, pk | sh);
	return 1;
}
static void typed(const struct mv_event *e)     /* a character; another alphabet's: the English one of the key */
{
	static const char lo[] = "abcdefghijklmnopqrstuvwxyz1234567890", hi[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()";
	static const char lp[] = " -=[]\\\\;'`,./", hp[] = " _+{}||:\"~<>?";
	uint32_t c = e->ch, k = last_key;
	int sh = (e->mods & MV_MOD_SHIFT) != 0;
	if (e->mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI)) return;
	if (c > 126) {
		if (k >= 0x04 && k <= 0x27) c = (uint8_t)(sh ? hi : lo)[k - 4];
		else if (k >= 0x2C && k <= 0x38) c = (uint8_t)(sh ? hp : lp)[k - 0x2C];
		else return;
	}
	if (c >= 32) plato_char(&P, (int)c);
}
static void action(const struct mv_ui_act *a)
{
	if (!term) {
		if (a->what != MV_UI_PRESS) return;
		if (a->id == onl_b_go) { onl_go(); if (onl_busy()) cfg_save(); }
		else if (a->id == onl_b_add) onl_dlg_open();
		else if (a->id == onl_b_del) { onl_remove(); cfg_save(); }
		return;
	}
	if (a->what == MV_UI_ANSWER && a->id == a_lost) {
		a_lost = 0;
		if (a->value == 0) again();
		else if (a->value == 1) to_services();
	} else if (a->what == MV_UI_ANSWER && a->id == d_save) {
		char p[260];
		d_save = 0;
		if (a->value == 0 && mv_ui_file_path(u, p, sizeof p) > 0 && mv_image_save(pic, p) < 0) {
			static const char *const ok[] = { "OK" };
			mv_ui_alert(u, T(0, "Plasma"), T(45, "The picture was not saved"), ok, 1);
		}
	} else if (a->what == MV_UI_CHANGE) mv_ui_focus(u, 0);
	else if (a->what == MV_UI_PRESS)
		for (int i = 0; i < NK; i++) if (a->id == b_key[i]) {
			plato_key(&P, KEYS[i].pk | (mv_ui_get(u, c_shift) ? PK_SHIFT : 0));
			mv_ui_focus(u, 0);
		}
}
static void net(void)
{
	static uint8_t b[1024];
	static int stage;
	if (!onl_busy()) { stage = 0; return; }
	if (onl_n.stage == ONL_UP && stage != ONL_UP) {         /* in */
		stage = ONL_UP;
		snprintf(service, sizeof service, "%s", onl_s[onl_sel].name);
		up_at = mv_time_us();
		screen_new();
		if (!term) { term = 1; window(); } else { menu_set(); show(); panel_state(); }
	}
	for (int i = 0; i < 8; i++) {           /* at most 8 KB at a time: the window stays alive */
		int32_t k = onl_read(b, sizeof b);
		if (!k) break;
		if (k < 0) {
			stage = 0;
			show();
			if (term) lost(); else onl_fail();
			return;
		}
		feed(b, (uint32_t)k);
	}
	show();
	paste_some();
	if (up_at && (uint32_t)((mv_time_us() - up_at) / 1000000) != shown_s) panel_state();
}
static void fonts(void)
{
	th_font(&r11, 0, 11, 0);
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
}
static uint32_t due(void)
{
	uint32_t t = mv_ui_timeout(u), d = onl_dw ? mv_ui_timeout(onl_du) : MV_FOREVER;
	if (d < t) t = d;
	return onl_busy() && t > 20000 ? 20000 : t;
}
int main(void)
{
	l10n_cat = mv_cat_open("plasma");
	onl_add("IRATA.ONLINE", "irata.online", 8005, T(50, "For retro computers; a guest: guest / guest"), 0);
	onl_add("Cyber1", "cyberserv.org", 8005, T(51, "The classic PLATO: lessons and games of the 1970s – 80s"), 0);
	onl_cfg_read(cfg_line);
	fixed_time = mv_getenv("PLASMA_TIME");
	th_take();
	fonts();
	struct mv_win_new n = { sizeof n, T(0, "Plasma"), MV_WIN_CENTER, MV_WIN_CENTER, ONL_W, ONL_H, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	pic = mv_surface_new(SCR, SCR, MV_FMT_RGB565, 0);
	atlas = mv_surface_new(256, 144, MV_FMT_A4, 0);
	big = mv_surface_new(32, 32, MV_FMT_A4, 0);
	hist = malloc(HIST);
	if (!pic || !atlas || !big || !(w = mv_win_open(&n))) return 1;
	for (int i = 0; i < 160; i++) glyph_rows(i, PLATO_FONT[i]);
	mv_win_rect(w, 0, &home);
	page();
	struct mv_event ev = { .size = sizeof ev };
	struct mv_ui_act a = { .size = sizeof a };
	int hand = 0;
	while (!quit) {
		int got = mv_event(&ev, due()) == 1;
		if (th_new()) { fonts(); if (term) term_draw(); else onl_draw(); }
		net();
		if (!got) {
			if (mv_ui_event(u, 0, &a) == 1) action(&a);
			if (onl_dw && onl_dlg_event(0)) cfg_save();
			continue;
		}
		if (onl_dw && ev.win == onl_dw) { if (onl_dlg_event(&ev)) cfg_save(); continue; }
		if (ev.win == w) {
			int in = term && ev.x >= px0 && ev.x < px0 + SCR && ev.y >= py0 && ev.y < py0 + SCR;
			if (ev.type == MV_EV_CLOSE) { quit = 1; continue; }
			if (ev.type == MV_EV_MENU) { act(ev.key); continue; }
			if (ev.type == MV_EV_RESIZE) { page(); continue; }
			if (!term && onl_event(&ev)) { if (onl_busy()) cfg_save(); continue; }
			if (term && ev.type == MV_EV_KEY_DOWN) { key_down(&ev); continue; }
			if (term && ev.type == MV_EV_CHAR) { typed(&ev); continue; }
			if (in && ev.type == MV_EV_BUTTON_DOWN && ev.button == 1) { plato_touch(&P, ev.x - px0, SCR - 1 - (ev.y - py0)); continue; }
			if (ev.type == MV_EV_MOUSE_MOVE && hand != (in && P.touch && up_at)) {
				hand = !hand;
				mv_win_cursor(w, hand ? MV_CURSOR_HAND : MV_CURSOR_ARROW);
			}
		}
		if (mv_ui_event(u, &ev, &a) == 1) action(&a);
	}
	onl_stop();
	return 0;
}
