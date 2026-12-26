/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: /disk/Programs/BBS.mvx, «BBS» (О49, the approved sketch docs/sketches/o49-bbs.png A - D): a telnet terminal for
 * bulletin boards. The first page: the BBSes (apps/online/online.h); then the screen, 80 x 25 characters of 8 x 16 dots, and a
 * line under it. Telnet, the code pages and the screen: bbscore.c (built on the PC too: tests/o49bbs). Files by ZMODEM: zfiles.h.
 * RIPscrip's pictures and buttons: ripscr.h. NAPLPS, pictures from the card: napscr.h.
 * What is seen is compared with what should be, a run of changed places is drawn in SRAM and put into the window.
 * The BBS takes nearly every Ctrl + letter, Esc and the F keys: the program's own keys are with Alt, Shift or Ins. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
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
#include "bbscore.h"
#include "zmodem.h"

static mv_catalog_t *l10n_cat;
static mv_win_t *w;
static mv_ui_t *u;
static mv_font_t *r11, *r13, *b13;
#define ONL_NAME "bbs"
#define ONL_PORT 23
#define ONL_W 578
#define ONL_ROWS 7
#define ONL_PAGES BB_CPS
#define ONL_MAX 64
#define ONL_T_PAGE T(60, "Characters:")
#define ONL_T_EDIT T(61, "Change…")
#define ONL_T_SAVE T(62, "Save")
#define ONL_T_CHANGE T(63, "A BBS of your own")
#define ONL_T_NEEDS T(64, "Needs the ESP8266 module. The BBS itself asks the name and the password. The connection is not encrypted.")
#include "../online/online.h"
static const char *const onl_pages[ONL_PAGES] = { "CP437", "CP866", "KOI8-R", "UTF-8", "PETSCII 40×25", "PETSCII 80×25", "ATASCII 40×24", "ATASCII 80×25" };

#define SX 800
#define SY 600
#define SCR_W (BB_W * 8)
#define SCR_H (BB_H * 16)
#define FOOT 26                         /* the line under the screen */
#define WHEEL 3                         /* lines a step */

static int quit, term, full, back;      /* term: the screen's page, else the list; back: lines up in what has scrolled away */
static int blinks = 1;                  /* the setting: blinking; else a bright ground instead, as a PC can be set */
static int px0, py0;                    /* the screen's place in the window */
static uint64_t up_at;                  /* connected since; 0: not */
static const char *fixed_time;          /* BBS_TIME=hh:mm:ss (the test's frames): nothing blinks then */
static char service[32];

/* ---------------------------------------------------------------- the screen */
static struct bb B;
static uint32_t *ring;
static uint32_t seen[BB_H][BB_W];       /* what is drawn in the window; NONE: nothing known */
#define NONE 0xFFFFFFFFu
static uint32_t seen_total;             /* B.total then */
static int phase = 1;                   /* the blinking places seen */
#define RGB565(r, g, b) ((uint32_t)((r) >> 3 << 11 | (g) >> 2 << 5 | (b) >> 3))
static const uint16_t PAL[16] = {       /* a PC's, in the order of ANSI: 1 red, 4 blue */
	RGB565(0, 0, 0), RGB565(170, 0, 0), RGB565(0, 170, 0), RGB565(170, 85, 0), RGB565(0, 0, 170), RGB565(170, 0, 170), RGB565(0, 170, 170), RGB565(170, 170, 170),
	RGB565(85, 85, 85), RGB565(255, 85, 85), RGB565(85, 255, 85), RGB565(255, 255, 85), RGB565(85, 85, 255), RGB565(255, 85, 255), RGB565(85, 255, 255), RGB565(255, 255, 255),
};
static uint32_t dots[16 * SCR_W / 2];   /* a row of the screen */
/* О63: PETSCII, ATASCII. The colours in the Commodore's order: the 40 columns' (measured by Philip "Pepto" Timmermann), the 80 columns' (a
 * PC's); an Atari's two */
#define RETRO BB_RETRO(B.cp)
static const uint16_t PALR[3][16] = { {
	RGB565(0, 0, 0), RGB565(255, 255, 255), RGB565(0x68, 0x37, 0x2B), RGB565(0x70, 0xA4, 0xB2), RGB565(0x6F, 0x3D, 0x86), RGB565(0x58, 0x8D, 0x43), RGB565(0x35, 0x28, 0x79), RGB565(0xB8, 0xC7, 0x6F),
	RGB565(0x6F, 0x4F, 0x25), RGB565(0x43, 0x39, 0), RGB565(0x9A, 0x67, 0x59), RGB565(0x44, 0x44, 0x44), RGB565(0x6C, 0x6C, 0x6C), RGB565(0x9A, 0xD2, 0x84), RGB565(0x6C, 0x5E, 0xB5), RGB565(0x95, 0x95, 0x95),
}, {
	RGB565(0, 0, 0), RGB565(255, 255, 255), RGB565(170, 0, 0), RGB565(85, 255, 255), RGB565(255, 85, 255), RGB565(0, 170, 0), RGB565(0, 0, 170), RGB565(255, 255, 85),
	RGB565(170, 0, 170), RGB565(170, 85, 0), RGB565(255, 85, 85), RGB565(0, 170, 170), RGB565(85, 85, 85), RGB565(85, 255, 85), RGB565(85, 85, 255), RGB565(170, 170, 170),
}, { [0] = RGB565(0x0A, 0x32, 0x86), [15] = RGB565(0x7C, 0xAE, 0xF0) } };
static const uint16_t *pal_r(void)
{
	static const uint16_t grey[16] = { [15] = RGB565(200, 200, 200) };      /* the XEP80 */
	return B.cp == BB_ATA80 ? grey : PALR[B.cp - BB_PET40];
}

static uint32_t wanted(uint32_t c)      /* a place as it is to be seen now: the glyph, the colours */
{
	uint32_t f = BB_FG(c), g = BB_BG(c), i = BB_GLYPH(c);
	if (RETRO) return c;
	if (c & BB_BLINK) {
		if (!blinks) g |= 8;
		else if (!phase) i = 0;
	}
	return i ? i | f << 18 | g << 22 : g << 22;     /* a blank has no colour of its letter */
}
static void glyph(uint32_t *d, uint32_t c)
{
	uint32_t f = PAL[BB_FG(c)], g = PAL[BB_BG(c)];
	const uint32_t t[4] = { g << 16 | g, g << 16 | f, f << 16 | g, f << 16 | f };
	const uint8_t *s = bb_font[BB_GLYPH(c)];
	for (int y = 0; y < 16; y++, d += SCR_W / 2) {
		uint32_t v = *s++;
		d[0] = t[v >> 6];
		d[1] = t[v >> 4 & 3];
		d[2] = t[v >> 2 & 3];
		d[3] = t[v & 3];
	}
}
static void glyph_r(uint32_t *d, uint32_t c)     /* 8 x 8, its lines twice; 40 columns: its dots too */
{
	const uint16_t *p = pal_r();
	const uint32_t f = p[BB_FG(c)], g = p[BB_BG(c)], t[4] = { g << 16 | g, g << 16 | f, f << 16 | g, f << 16 | f };
	const uint8_t *s = rt_font[BB_GLYPH(c)];
	const int wide = B.w == 40;
	for (int y = 0; y < 8; y++, d += SCR_W) {
		uint32_t v = *s++;
		if (wide) for (int i = 0; i < 8; i++, v <<= 1) d[i] = d[SCR_W / 2 + i] = t[v & 0x80 ? 3 : 0];
		else for (int i = 0; i < 4; i++, v <<= 2) d[i] = d[SCR_W / 2 + i] = t[v >> 6 & 3];
	}
}
static int ron, non;                    /* a picture is the screen: ripscr.h, napscr.h (it is over the other) */
static void r_show(void);
static void n_show(void);
static int scr_h(void);
static void forget(void) { memset(seen, 0xFF, sizeof seen); }
static void show(void)                  /* what has changed: to the window */
{
	static int cur_x = -1, cur_y;
	mv_surface_t *s = term ? mv_win_surface(w) : 0;
	const int W = B.w, H = B.h, cw = SCR_W / W, top = py0 + (BB_H - H) * 8;         /* places, the dots of one, the first row */
	int x0 = W, y0 = H, x1 = 0, y1 = 0;
	if (non) { n_show(); return; }
	if (ron) { r_show(); return; }
	if (!s) return;
	uint32_t gone = B.total - seen_total;
	seen_total = B.total;
	if (gone && back) { back += (int)gone; if (back > B.hist) back = B.hist; }      /* what is looked at stays */
	else if (gone && gone < (uint32_t)H) {         /* scrolled: the picture moves, the rest is compared */
		mv_rect_t r = { px0, top + (int)gone * 16, SCR_W, (H - (int)gone) * 16 };
		if (cur_x >= 0) seen[cur_y][cur_x] = NONE;
		cur_x = -1;
		mv_copy(s, px0, top, s, &r);
		memmove(seen, seen[gone], (H - gone) * sizeof seen[0]);
		memset(seen[H - gone], 0xFF, gone * sizeof seen[0]);
		x0 = y0 = 0;
		x1 = W;
		y1 = H;
	}
	int cx = B.cursor && phase && up_at && !back ? B.x : -1, block = RETRO && cx >= 0 ? cx : -1;    /* theirs: the place reversed */
	if (RETRO) cx = -1;
	if (cur_x >= 0 && (cur_x != cx || cur_y != B.y)) { seen[cur_y][cur_x] = NONE; cur_x = -1; }
	for (int y = 0; y < H; y++) {
		const uint32_t *l = bb_line(&B, y, back);
		uint32_t lc[BB_W];
		if (y == B.y && block >= 0) {
			memcpy(lc, l, sizeof lc);
			lc[block] = BB_GLYPH(l[block]) | BB_BG(l[block]) << 18 | BB_FG(l[block]) << 22;
			l = lc;
		}
		for (int x = 0; x < W; x++) {
			uint32_t c = wanted(l[x]);
			if (c == seen[y][x]) continue;
			int a = x, z = x;               /* a run: up to 3 places as they were are drawn with it */
			for (; x < W && x - z < 4; x++) {
				c = wanted(l[x]);
				if (c != seen[y][x]) z = x;
				seen[y][x] = c;
				if (RETRO) glyph_r(dots + x * (cw / 2), c); else glyph(dots + x * 4, c);
			}
			x--;
			mv_put(s, px0 + a * cw, top + y * 16, dots + a * (cw / 2), (uint32_t)((z - a + 1) * cw), 16, SCR_W * 2, MV_FMT_RGB565);
			if (cur_y == y && cur_x >= a && cur_x <= z) cur_x = -1;
			if (a < x0) x0 = a;
			if (z >= x1) x1 = z + 1;
			if (y < y0) y0 = y;
			y1 = y + 1;
		}
	}
	if (cx >= 0 && cur_x < 0) {
		mv_rect_t r = { px0 + cx * 8, py0 + B.y * 16 + 13, 8, 2 };
		mv_fill(s, &r, 0xFFAAAAAAu);
		cur_x = cx;
		cur_y = B.y;
		if (cx < x0) x0 = cx;
		if (cx >= x1) x1 = cx + 1;
		if (cur_y < y0) y0 = cur_y;
		if (cur_y >= y1) y1 = cur_y + 1;
	}
	if (x1 > x0 && y1 > y0) {
		mv_rect_t r = { px0 + x0 * cw, top + y0 * 16, (x1 - x0) * cw, (y1 - y0) * 16 };
		mv_win_update(w, &r);
	}
}
static void blink(void)
{
	static uint64_t t;
	uint64_t now = mv_time_us();
	if (!term || fixed_time || now < t) return;
	t = now + 500000;
	phase = !phase;
	show();
}

/* ---------------------------------------------------------------- the page of the screen */
#define C_PAGE ONL_C_PAGE
#define C_DIM ONL_C_DIM
#define C_SEP TH(0xFFC8CCD4u, TD_SEP)
#define C_ON TH(0xFF288250u, 0xFF6CC88Au)
static int32_t a_lost;
static uint32_t shown_s = ~0u;
static int z_busy(void);
static const char *z_how(void);
static int r43;
static const char *r_foot(char *b, size_t n);   /* ripscr.h: a picture that comes; 0: none */
static const char *n_foot(char *b, size_t n);   /* napscr.h: a file is looked at; 0: none */
static const char *v_name(void);                /* a picture from the card is looked at: its name, else 0 */

static void foot(void)                  /* the line under the screen: the connection, how it is read */
{
	mv_surface_t *s = mv_win_surface(w);
	if (!term || !s) return;
	int32_t x = px0 + 8, y = py0 + scr_h(), e = up_at ? (int32_t)((mv_time_us() - up_at) / 1000000) : 0;
	mv_rect_t r = { px0, y, SCR_W, FOOT }, l = { px0, y, SCR_W, 1 };
	char b[120], t[16];
	shown_s = (uint32_t)e;
	mv_fill(s, &r, C_PAGE);
	mv_fill(s, &l, C_SEP);
	snprintf(t, sizeof t, "%02d:%02d:%02d", (int)(e / 3600 % 100), (int)(e / 60 % 60), (int)(e % 60));
	if (up_at) snprintf(b, sizeof b, T(10, "connected %s"), fixed_time ? fixed_time : t);
	else snprintf(b, sizeof b, "%s", v_name() ? v_name() : onl_busy() ? T(11, "connecting…") : T(12, "not connected"));
	uint32_t c = up_at ? C_ON : v_name() || onl_busy() ? C_DIM : ONL_C_ERR;
	mv_rect_t dot[2] = { { x, y + 12, 6, 4 }, { x + 1, y + 11, 4, 6 } };
	mv_fill(s, &dot[0], c);
	mv_fill(s, &dot[1], c);
	mv_text(s, r11, x + 10, y + 18, b, -1, c);
	if (r_foot(b, sizeof b) || n_foot(b, sizeof b)) {}
	else if (back) snprintf(b, sizeof b, T(13, "%d lines up    Shift+PgDn — down"), back);
	else {
		const char *k = z_busy() ? z_how() : full ? T(14, "F11 — a window") : T(15, "F11 — full screen");
		if (non) snprintf(b, sizeof b, "NAPLPS    %s", k);
		else if (ron) snprintf(b, sizeof b, "RIP %s    %s", r43 ? "4:3" : "640×350", k);
		else if (RETRO) snprintf(b, sizeof b, "%s    %s", onl_pages[B.cp], k);
		else snprintf(b, sizeof b, "ANSI 80×25    %s    %s", onl_pages[B.cp], k);
	}
	mv_text(s, r11, px0 + SCR_W - 8 - mv_text_width(r11, b, -1), y + 18, b, -1, C_DIM);
	mv_win_update(w, &r);
}
static void r_all(void);
static void term_draw(void)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	mv_ui_draw(u);
	if (full) {                             /* round the screen: black */
		int32_t h = scr_h() + FOOT;
		mv_rect_t r[4] = { { 0, 0, SX, py0 }, { 0, py0 + h, SX, SY - py0 - h }, { 0, py0, px0, h }, { px0 + SCR_W, py0, SX - px0 - SCR_W, h } };
		for (int i = 0; i < 4; i++) mv_fill(s, &r[i], 0xFF000000u);
	}
	forget();
	if (RETRO && B.h < BB_H) {              /* 24 rows: a strip above and below */
		mv_rect_t r[2] = { { px0, py0, SCR_W, 8 }, { px0, py0 + SCR_H - 8, SCR_W, 8 } };
		for (int i = 0; i < 2; i++) mv_fill(s, &r[i], 0xFF0A3286u);
	}
	r_all();
	show();
	mv_win_update(w, 0);
	foot();
}
static void term_page(void)
{
	struct mv_ui_item it = { .size = sizeof it };
	px0 = full ? (SX - SCR_W) / 2 : 0;
	py0 = full ? (SY - scr_h() - FOOT) / 2 : 0;
	it.kind = MV_UI_OWN; it.x = (int16_t)px0; it.y = (int16_t)py0; it.w = SCR_W; it.h = (int16_t)(scr_h() + FOOT);
	mv_ui_add(u, &it);
	mv_ui_focus(u, 0);
	term_draw();
}
static void menu_set(void);
static void z_drop(void);
static int32_t z_file, v_file;
static mv_rect_t home;                  /* the list's window */
static void page(void)                  /* the page's elements anew, for the window as it is now */
{
	if (u) mv_ui_free(u);
	a_lost = z_file = v_file = 0;
	if (!(u = mv_ui_new(w))) { quit = 1; return; }
	if (term) term_page();
	else onl_page(T(16, "Where to call:"));
	menu_set();
}
static void window(void)                /* its size and title by the page */
{
	char b[80];
	if (full && !term) { full = 0; mv_win_fullscreen(w, 0); }
	if (!full) {
		mv_win_resize(w, term ? SCR_W : ONL_W, term ? scr_h() + FOOT : ONL_H);
		if (term) mv_win_move(w, 60, scr_h() == 480 ? 28 : 44);
		else mv_win_move(w, home.x, home.y);
	}
	snprintf(b, sizeof b, term ? "%s — %s" : "%s", T(0, "BBS"), service);
	mv_win_title(w, b);
	page();
}
static void r_drop(void);
static void n_drop(void);
static void to_list(void)
{
	z_drop();
	r_drop();
	n_drop();
	onl_stop();
	up_at = 0;
	term = back = 0;
	onl_say("", 0);
	window();
}
static void look_back(int lines)        /* up (> 0) or down in what has scrolled away */
{
	int k = ron || non ? 0 : back + lines;
	k = k < 0 ? 0 : k > B.hist ? B.hist : k;
	if (k == back) return;
	back = k;
	show();
	foot();
}

/* ---------------------------------------------------------------- the settings */
static void cfg_line(const char *k, int v)
{
	if (!strcmp(k, "blink")) blinks = v != 0;
	else if (!strcmp(k, "rip43")) r43 = v != 0;
}
static void cfg_save(void)
{
	char b[32];
	snprintf(b, sizeof b, "blink %d\nrip43 %d\n", blinks, r43);
	onl_cfg_write(b);
}

/* ---------------------------------------------------------------- the menu */
enum { A_LIST = 1, A_AGAIN, A_OFF, A_QUIT, A_COPY, A_PASTE, A_FULL, A_BLINK, A_BACK, A_HELP, A_ABOUT, A_SEND, A_RIP, A_43, A_NAP, A_OPEN, A_RECV, A_CP };
static struct mv_menu_item menu[MV_MENU_ITEMS];
static int nmenu;
static void item(const char *t, uint32_t id, int fl, int lv, uint32_t key, uint32_t mods)
{
	menu[nmenu++] = (struct mv_menu_item){ t, id, (uint16_t)fl, (uint8_t)lv, 0, key, mods, 0, 0 };
}
static void menu_set(void)
{
	int off = term && up_at ? 0 : MV_MENU_OFF, scr = term ? 0 : MV_MENU_OFF;
	char cp[BB_CPS][40];
	nmenu = 0;
	item(T(20, "File"), 90, 0, 0, 0, 0);
	item(T(120, "Open a picture…"), A_OPEN, onl_busy() ? MV_MENU_OFF : 0, 1, 0x12, MV_MOD_ALT);        /* Alt+O */
	item(T(24, "Close"), A_QUIT, 0, 1, 0x1B, MV_MOD_ALT);                   /* Alt+X */
	item(T(25, "Edit"), 93, 0, 0, 0, 0);
	item(T(26, "Copy the text"), A_COPY, ron || non ? MV_MENU_OFF : scr, 1, 0x49, MV_MOD_CTRL);        /* Ctrl+Ins */
	item(T(27, "Paste"), A_PASTE, off, 1, 0x49, MV_MOD_SHIFT);
	item(T(28, "View"), 94, 0, 0, 0, 0);
	item(T(29, "Full screen"), A_FULL, scr | (full ? MV_MENU_CHECKED : 0), 1, 0x44, 0);
	item("", 95, MV_MENU_SEP, 1, 0, 0);
	item(T(101, "RIP graphics"), A_RIP, scr | (v_name() || RETRO ? MV_MENU_OFF : 0) | (term && !RETRO && !(onl_s[onl_sel].plain & 1) ? MV_MENU_CHECKED : 0), 1, 0, 0);
	item(T(102, "Proportions 4:3"), A_43, (non ? MV_MENU_OFF : 0) | (r43 ? MV_MENU_CHECKED : 0), 1, 0, 0);
	item(T(103, "NAPLPS graphics"), A_NAP, scr | (v_name() || RETRO ? MV_MENU_OFF : 0) | (term && !RETRO && !(onl_s[onl_sel].plain & 2) ? MV_MENU_CHECKED : 0), 1, 0, 0);
	item("", 98, MV_MENU_SEP, 1, 0, 0);
	for (int i = 0; i < BB_CPS; i++) {
		if (i == BB_PET40) item("", 100, MV_MENU_SEP, 1, 0, 0);
		snprintf(cp[i], sizeof cp[i], BB_RETRO(i) ? "%s" : T(30, "Characters: %s"), onl_pages[i]);
		item(cp[i], (uint32_t)(A_CP + i), scr | (v_name() || non ? MV_MENU_OFF : 0) | (term && B.cp == i ? MV_MENU_CHECKED : 0), 1, 0, 0);
	}
	item("", 96, MV_MENU_SEP, 1, 0, 0);
	item(T(31, "Blinking"), A_BLINK, (non ? MV_MENU_OFF : 0) | (blinks ? MV_MENU_CHECKED : 0), 1, 0, 0);
	item(T(32, "What has scrolled away"), A_BACK, ron || non ? MV_MENU_OFF : scr, 1, 0x4B, MV_MOD_SHIFT);
	item(T(33, "Connection"), 97, 0, 0, 0, 0);
	item(T(34, "The list of BBSes"), A_LIST, scr, 1, 0x07, MV_MOD_ALT);     /* Alt+D */
	item(T(35, "Call again"), A_AGAIN, term && !onl_busy() && !v_name() ? 0 : MV_MENU_OFF, 1, 0x15, MV_MOD_ALT);  /* Alt+R */
	item(T(144, "Receive a file…"), A_RECV, z_busy() ? MV_MENU_OFF : off, 1, 0, 0);
	item(T(98, "Send a file…"), A_SEND, z_busy() ? MV_MENU_OFF : off, 1, 0, 0);
	item(T(36, "Hang up"), A_OFF, off, 1, 0x0B, MV_MOD_ALT);                /* Alt+H */
	item(T(39, "Help"), 99, 0, 0, 0, 0);
	item(T(40, "Keys"), A_HELP, 0, 1, 0, 0);
	item(T(41, "About"), A_ABOUT, 0, 1, 0, 0);
	mv_win_menu(w, menu, (uint32_t)nmenu);
}

/* ---------------------------------------------------------------- the keys, the clipboard */
static void z_put(const uint8_t *b, uint32_t n);
static void to_server(void *ctx, const uint8_t *b, uint32_t n)
{
	(void)ctx;
	if (!up_at) return;
	if (z_busy()) z_put(b, n); else onl_send(b, n);
}
static void n_skip(void);
static void say(const char *s, uint32_t n)
{
	if (z_busy()) return;
	n_skip();                               /* a pause of the picture ends */
	if (back) look_back(-back);
	to_server(0, (const uint8_t *)s, n);
}
#define CLIP "text/plain;charset=utf-8"
static char paste[2048];
static int npaste, apaste;              /* sent by a few: BBSes read slowly */
static void copy_text(void)
{
	static char b[BB_H * (BB_W * 3 + 1) + 8];
	mv_clip_put(CLIP, b, (uint32_t)bb_text(&B, back, b, sizeof b));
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
	const char *s = paste + apaste;
	uint32_t c;
	uint8_t b[8];
	for (int i = 0; i < 8 && bb_utf(&s, paste + npaste, &c); i++) {
		if (c == '\n') say(B.cp >= BB_ATA40 ? "\x9B" : "\r", 1);
		else say((const char *)b, (uint32_t)bb_key(&B, c, b));
	}
	apaste = (int)(s - paste);
}

#include "zfiles.h"
#include "ripscr.h"
#include "napscr.h"
static void r_all(void) { if (non) { n_cur = 0; nap_touch(N, 0, 0, NAP_W - 1, NAP_H_ - 1); } else if (ron) { r_cur = 0; rip_touch(G, 0, 0, RIP_W - 1, RIP_H_ - 1); } }

/* ---------------------------------------------------------------- what the user does */
static void full_set(int on)
{
	if (!term || on == full) return;
	full = on;
	if (mv_win_fullscreen(w, on) < 0) full = !on;
	window();
}
static void ended(void)                 /* no connection any more */
{
	z_drop();
	onl_stop();
	up_at = 0;
	npaste = 0;
	show();
	foot();
	menu_set();
}
static void lost(void)
{
	const char *b[3] = { T(45, "Again"), T(46, "The list"), T(24, "Close") };
	char t[300];
	int half = z_busy() && !z_pic && Z.why == ZM_RUN && Z.kind == ZM_RECV && z_fd >= 0;
	snprintf(t, sizeof t, half ? "%s. %s" : "%s", onl_why(), T(100, "The file was not received whole, it is not kept."));
	ended();
	a_lost = mv_ui_alert(u, service, t, b, 3);
}
static void connect_again(void)
{
	if (onl_busy()) return;
	if (onl_start(onl_s[onl_sel].host, onl_s[onl_sel].port) < 0) { to_list(); return; }
	foot();
	menu_set();
}
static void act(uint32_t id)
{
	static const char *const ok[] = { "OK" };
	switch (id) {
	case A_LIST: to_list(); break;
	case A_OPEN: v_ask(); break;
	case A_AGAIN: connect_again(); break;
	case A_OFF: ended(); break;
	case A_QUIT: quit = 1; break;
	case A_RECV: x_open(0); break;
	case A_SEND:
		if (z_wait && mv_time_us() - z_wait < 120000000) z_ask();
		else { z_wait = 0; z_ask(); }           /* О63: by XMODEM or Punter, x_open() */
		break;
	case A_COPY: copy_text(); break;
	case A_PASTE: paste_take(); break;
	case A_FULL: full_set(!full); break;
	case A_43:
		r43 = !r43;
		cfg_save();
		if (ron) window(); else menu_set();
		break;
	case A_RIP: {
		int was = ron && !non;
		onl_s[onl_sel].plain ^= 1;
		cfg_save();
		if (!(onl_s[onl_sel].plain & 1) && up_at) r_start(); else r_drop();
		if (was) window(); else menu_set();
		break;
	}
	case A_NAP:
		onl_s[onl_sel].plain ^= 2;
		n_plain = onl_s[onl_sel].plain >> 1;
		cfg_save();
		if (n_plain && non) { n_drop(); window(); } else menu_set();
		break;
	case A_BLINK: blinks = !blinks; cfg_save(); show(); menu_set(); break;
	case A_BACK: look_back(BB_H - 1); break;
	case A_HELP: {
		char t[1400];
		snprintf(t, sizeof t, ron && !non ? "%s %s" : "%s", T(47, "Every key goes to the BBS: Ctrl + a letter, Esc, F1 – F9 too. For the program: Alt+D the list, Alt+R call again, Alt+H hang up, Alt+X close; Ctrl+Ins copy, Shift+Ins paste; Shift+PgUp, Shift+PgDn or the wheel: what has scrolled away; F10 the menu, F11 the whole screen. Wrong letters: choose other characters in «View»."),
			T(124, "On a RIP picture Tab goes from button to button, Enter presses it."));
		mv_ui_alert(u, T(40, "Keys"), t, ok, 1);
		break;
	}
	case A_ABOUT: {
		const char *const what[] = { T(48, "A telnet terminal for bulletin boards,"), T(49, "the networks before the web"), 0 };
		const char *const more[] = { T(52, "Characters: the VGA font by Dmitry Bolkhovityanov"), T(118, "RIP: letters by A. V. Hershey, Unscii by Viznut"), T(119, "RIPscrip is a trademark of TeleGrafix Communications, Inc."), T(127, "NAPLPS: Terminus Font © 2010 Dimitar Zhekov, SIL OFL 1.1"), 0 };
		mv_about_show(&(struct mv_about){ .title = T(41, "About"), .name = T(0, "BBS"), .version = T(53, "Version %s"), .what = what, .more = more });
		break;
	}
	default:
		if (id < A_CP || id >= A_CP + BB_CPS || !term) break;
		{
			const int was = RETRO, pic = ron;
			bb_cp(&B, (int)id - A_CP);
			if (X) X->cp = B.cp;
			onl_s[onl_sel].cp = B.cp;
			cfg_save();
			if (was || RETRO) {             /* another machine: its pictures too */
				back = 0;
				seen_total = B.total;
				if (RETRO) r_drop(); else if (up_at) { r_start(); B.pic = n_feed; }
				if (pic) window(); else { term_draw(); menu_set(); }
				break;
			}
		}
		show();
		foot();
		menu_set();
	}
}
static uint32_t last_key;
static void key_down(const struct mv_event *e)
{
	static const struct { uint8_t key; const char *s; } K[] = {     /* as SyncTERM sends them */
		{ 0x28, "\r" }, { 0x58, "\r" }, { 0x29, "\033" }, { 0x2A, "\b" }, { 0x2B, "\t" }, { 0x4C, "\x7F" }, { 0x49, "\033[@" },
		{ 0x52, "\033[A" }, { 0x51, "\033[B" }, { 0x4F, "\033[C" }, { 0x50, "\033[D" }, { 0x4A, "\033[H" }, { 0x4D, "\033[K" },
		{ 0x4B, "\033[V" }, { 0x4E, "\033[U" }, { 0x3A, "\033[11~" }, { 0x3B, "\033[12~" }, { 0x3C, "\033[13~" }, { 0x3D, "\033[14~" },
		{ 0x3E, "\033[15~" }, { 0x3F, "\033[17~" }, { 0x40, "\033[18~" }, { 0x41, "\033[19~" }, { 0x42, "\033[20~" },
	};
	static const struct { uint8_t key, pet, ata; } KR[] = {         /* О63: a Commodore's, an Atari's */
		{ 0x28, 13, 155 }, { 0x58, 13, 155 }, { 0x29, 3, 27 }, { 0x2A, 20, 126 }, { 0x2B, 9, 127 }, { 0x4C, 20, 254 }, { 0x49, 148, 255 },
		{ 0x52, 145, 28 }, { 0x51, 17, 29 }, { 0x4F, 29, 31 }, { 0x50, 157, 30 }, { 0x4A, 19, 125 }, { 0x4D, 147, 125 },
		{ 0x3A, 133, 0 }, { 0x3B, 137, 0 }, { 0x3C, 134, 0 }, { 0x3D, 138, 0 }, { 0x3E, 135, 0 }, { 0x3F, 139, 0 }, { 0x40, 136, 0 }, { 0x41, 140, 0 },
	};
	uint32_t k = e->key, m = e->mods;
	last_key = k;
	if (z_busy() && z_pic) { if (k == 0x29) zm_cancel(&Z); return; }
	if (m & (MV_MOD_ALT | MV_MOD_GUI)) return;
	if (m & MV_MOD_CTRL) {
		char c = k >= 0x04 && k <= 0x1D ? (char)(k - 3) : k == 0x2F ? 27 : k == 0x31 ? 28 : k == 0x30 ? 29 : 0;
		if (c) say(&c, 1);
		return;
	}
	if ((m & MV_MOD_SHIFT) && k == 0x4E) { look_back(1 - BB_H); return; }
	if ((m & MV_MOD_SHIFT) && k == 0x2B) { if (!r_tab(-1)) say("\033[Z", 3); return; }
	if (k == 0x43 && full) { full_set(0); return; }         /* F10: back to the window with its menu, as the system does */
	if (RETRO) {
		for (unsigned i = 0; i < sizeof KR / sizeof KR[0]; i++) if (KR[i].key == k) {
			const char c = (char)(B.cp >= BB_ATA40 ? KR[i].ata : KR[i].pet);
			if (c) say(&c, 1);
		}
		return;
	}
	if (non && v_name()) {                                  /* a file: F5, the space */
		if (k == 0x3E) n_again(); else if (k == 0x2C) nap_skip(N);
		return;
	}
	for (unsigned i = 0; i < sizeof K / sizeof K[0]; i++) if (K[i].key == k) { if (!K[i].s[1] && r_key((uint8_t)K[i].s[0])) return; say(K[i].s, (uint32_t)strlen(K[i].s)); return; }
}
static void typed(const struct mv_event *e)     /* a character; not in the BBS's code page: the English one of the key */
{
	static const char lo[] = "abcdefghijklmnopqrstuvwxyz1234567890", hi[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()";
	static const char lp[] = " -=[]\\\\;'`,./", hp[] = " _+{}||:\"~<>?";
	uint32_t k = last_key;
	uint8_t b[8];
	int sh = (e->mods & MV_MOD_SHIFT) != 0, n;
	if ((e->mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI)) || !up_at || e->ch < 32) return;
	if (!(n = non && e->ch > 126 ? 0 : bb_key(&B, e->ch, b))) {     /* a picture's service knows no code pages */
		if (k >= 0x04 && k <= 0x27) b[0] = (uint8_t)(sh ? hi : lo)[k - 4];
		else if (k >= 0x2C && k <= 0x38) b[0] = (uint8_t)(sh ? hp : lp)[k - 0x2C];
		else return;
		n = RETRO ? bb_key(&B, b[0], b) : 1;
		if (!n) return;
	}
	if (n == 1 && r_key(b[0])) return;
	say((const char *)b, (uint32_t)n);
}
static void action(const struct mv_ui_act *a)
{
	if (a->what == MV_UI_ANSWER && v_file && a->id == v_file) { v_answer(a->value); return; }
	if (!term) {
		if (a->what != MV_UI_PRESS) return;
		if (a->id == onl_b_go) { onl_go(); if (onl_busy()) cfg_save(); }
		else if (a->id == onl_b_add) { onl_d_edit = -1; onl_dlg_open(); }
		else if (a->id == onl_b_edit) { onl_d_edit = onl_sel; onl_dlg_open(); }
		else if (a->id == onl_b_del) { onl_remove(); cfg_save(); }
		return;
	}
	if (a->what == MV_UI_ANSWER && z_file && a->id == z_file) { z_answer(a->value); return; }
	if (a->what == MV_UI_ANSWER && a->id == a_lost) {
		a_lost = 0;
		if (a->value == 0) connect_again();
		else if (a->value == 1) to_list();              /* «Закрыть»: the question; the screen stays */
	}
}
static void net(void)
{
	static uint8_t b[1024];
	static int stage;
	int news = 0;
	if (!onl_busy()) { stage = 0; v_go(); return; }
	if (onl_n.stage == ONL_UP && stage != ONL_UP) {         /* in */
		stage = ONL_UP;
		snprintf(service, sizeof service, "%s", onl_s[onl_sel].name);
		up_at = mv_time_us();
		back = 0;
		int pic = ron || non;
		r_drop();
		n_drop();
		bb_init(&B, ring, onl_s[onl_sel].cp);
		seen_total = 0;
		B.send = to_server;
		B.found = z_found;
		n_plain = onl_s[onl_sel].plain >> 1;
		if (!RETRO) { r_start(); B.pic = n_feed; }
		if (!term || pic) { term = 1; window(); } else { menu_set(); term_draw(); }
	}
	z_tick();
	if (F) ripf_tick(F);
	r_next();
	for (int i = 0; i < 4 && !r_dw && (!non || z_busy() || n_room()); i++) {  /* a question of the BBS: what follows it waits */           /* at most 4 KB at a time: the window stays alive */
		int32_t k = onl_read(b, sizeof b);
		if (!k) break;
		if (k < 0) {
			stage = 0;
			show();
			if (term) lost(); else onl_fail();
			return;
		}
		int file = z_busy();
		bb_feed(&B, b, (uint32_t)k);
		if (!file || !z_busy() || !Z.on) news = 1;      /* a file's bytes: nothing on the screen */
	}
	z_go();
	n_go();
	if (r_new || n_new) { r_new = n_new = 0; back = 0; window(); }
	int was = back;
	if (news && !non) show();               /* 2000 places to compare: not at each look */
	paste_some();
	if (up_at && ((!fixed_time && (uint32_t)((mv_time_us() - up_at) / 1000000) != shown_s) || back != was)) foot();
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
	if (zw && (d = mv_ui_timeout(zu)) < t) t = d;
	if (x_w && (d = mv_ui_timeout(x_u)) < t) t = d;
	if (r_dw && (d = mv_ui_timeout(r_du)) < t) t = d;
	if (z_busy() && t > 4000) t = 4000;
	if (v_fd >= 0 && !non) t = 0;
	if (non && (d = n_due()) < t) t = d;
	if (term && !fixed_time && t > 100000) t = 100000;
	return onl_busy() && t > 20000 ? 20000 : t;
}
static void bbs(const char *name, const char *host, int port, int cp, const char *about)
{
	onl_add(name, host, port, about, 0);
	onl_s[onl_ns - 1].cp = cp;
}
int main(void)
{
	l10n_cat = mv_cat_open("bbs");
	bbs("Level 29", "bbs.fozztexx.com", 23, BB_CP437, T(70, "RetroBattlestations; a guest: VISITOR"));
	bbs("Vertrauen", "vert.synchro.net", 23, BB_CP437, T(71, "The home of Synchronet; a guest: Guest"));
	bbs("Lost Chord", "tlcbbs.synchro.net", 6023, BB_CP437, T(72, "Searchlight BBS, a program of the 1990s"));
	onl_s[onl_ns - 1].tag = "RIP";
	bbs("Black Flag", "blackflag.acid.org", 23, BB_CP437, T(73, "Pictures of the ACiD group; press Esc twice at the start"));
	bbs("20 For Beers", "20forbeers.com", 1337, BB_CP437, T(74, "For old machines; press Esc twice at the start"));
	bbs("The Teletext", "videotex.teletext.ca", 1983, BB_CP437, T(77, "News and weather of Montreal"));
	onl_s[onl_ns - 1].tag = "NAPLPS";
	bbs("Elevenses", "elevenses.bbs.io", 23, BB_CP437, T(78, "Drawn in the spirit of Tolkien; a guest: Guest"));
	bbs("Eternal BBS", "bbs.eternalbbs.com", 2323, BB_CP437, T(79, "A museum of ANSI art; a guest: Guest, then Backspace"));
	bbs("Star Wars ASCII", "towel.blinkenlights.nl", 23, BB_CP437, T(65, "The film drawn in letters; nothing to type"));
	bbs("Telehack", "telehack.com", 23, BB_CP437, T(66, "The net of the 1980s; type aquarium, rain or rockets"));
	bbs("RetroCampus", "bbs.retrocampus.com", 6510, BB_PET40, T(130, "For a Commodore 64: news, Wikipedia, games; no name asked"));
	bbs("Atari BBS Gateway", "ataribbs.ddns.net", 6502, BB_ATA40, T(131, "The door to several boards on Ataris; no name asked"));
	bbs("OldChat", "bbs.oldchat.ru", 23, BB_CP866, T(75, "In Russian; a guest: Guest"));
	bbs("Hobbit Station", "wfido.ru", 1234, BB_CP866, T(76, "In Russian; runs on a Pentagon 512"));
	onl_cfg_read(cfg_line);
	fixed_time = mv_getenv("BBS_TIME");
	th_take();
	fonts();
	if (!(ring = malloc(BB_LINES * BB_W * sizeof *ring))) return 1;
	bb_init(&B, ring, 0);
	struct mv_win_new n = { sizeof n, T(0, "BBS"), MV_WIN_CENTER, MV_WIN_CENTER, ONL_W, ONL_H, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	if (!(w = mv_win_open(&n))) return 1;
	mv_win_rect(w, 0, &home);
	page();
	struct mv_event ev = { .size = sizeof ev };
	struct mv_ui_act a = { .size = sizeof a };
	while (!quit) {
		int got = mv_event(&ev, due()) == 1;
		if (th_new()) { fonts(); if (term) term_draw(); else onl_draw(); if (zw) { mv_ui_draw(zu); z_text(); } if (x_w) { mv_ui_draw(x_u); x_text(); } if (r_dw) { mv_ui_draw(r_du); r_d_draw(); } }
		net();
		blink();
		if (!got) {
			if (mv_ui_event(u, 0, &a) == 1) action(&a);
			if (onl_dw && onl_dlg_event(0)) cfg_save();
			if (zw) z_event(0);
			if (x_w) x_event(0);
			if (r_dw) r_d_event(0);
			continue;
		}
		if (zw && ev.win == zw) { z_event(&ev); continue; }
		if (x_w && ev.win == x_w) { x_event(&ev); continue; }
		if (r_dw && ev.win == r_dw) { r_d_event(&ev); continue; }
		if (onl_dw && ev.win == onl_dw) { if (onl_dlg_event(&ev)) cfg_save(); continue; }
		if (ev.win == w) {
			if (ev.type == MV_EV_CLOSE) { quit = 1; continue; }
			if (ev.type == MV_EV_MENU) { act(ev.key); continue; }
			if (ev.type == MV_EV_RESIZE) { page(); continue; }
			if (ev.type == MV_EV_FOCUS_IN && (zw || x_w || r_dw)) mv_win_show(zw ? zw : x_w ? x_w : r_dw, 2);        /* a file's window is not lost behind this one */
			if (!term && onl_event(&ev)) { if (onl_busy()) cfg_save(); continue; }
			if (term && ev.type == MV_EV_KEY_DOWN) { key_down(&ev); continue; }
			if (term && ev.type == MV_EV_CHAR) { typed(&ev); continue; }
			if (term && ron && r_mouse(&ev)) continue;
			if (term && ev.type == MV_EV_WHEEL && ev.dy) { look_back(ev.dy * WHEEL); continue; }
		}
		if (mv_ui_event(u, &ev, &a) == 1) action(&a);
	}
	z_drop();
	r_drop();
	n_drop();
	onl_stop();
	return 0;
}
