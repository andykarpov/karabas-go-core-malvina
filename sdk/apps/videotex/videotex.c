/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: /disk/Programs/Videotex.mvx, «Видеотекс» (О46, the approved sketch docs/sketches/o46-online.png D - F): a
 * terminal of viewdata services (NXtel, Telstar, TeeFax, CCl4). The first page: the services (apps/online/online.h); then the
 * screen, 40 x 24 characters of 16 x 20 dots (a television's look) or 12 x 20, and a line under it.
 * The protocol and the characters: vdcore.c (built on the PC too: tests/o46videotex).
 * No picture is kept: a place is drawn from its look (vd.look), the characters from an atlas filled as they come.
 * The keys of the page (Home, Alt+Left, F5, a number) are the service's own commands: struct service. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "theme.h"
#include "locale.h"
#include "l10n.h"
#include "about.h"
#include "vdcore.h"

static mv_catalog_t *l10n_cat;
static mv_win_t *w;
static mv_ui_t *u;
static mv_font_t *r11, *r13, *b13;
#define ONL_NAME "videotex"
#define ONL_PORT 6502
#include "../online/online.h"

#define SX 800
#define SY 600
#define SCR_H (VD_H * 20)
#define FOOT 26                         /* the line under the screen */

/* what a service is told: '_' (0x5F) is the key #; 0: it has no such command. The user's own services: the first row */
static const struct service { const char *host, *hello, *home, *back, *again, *go; int hex; } SERVICES[] = {
	{ "", "", "*0_", "*_", "*00_", "*%s_", 0 },
	{ "glasstty.com", "\xFF\xFD\x03", "*0_", "*_", "*00_", "*%s_", 0 },     /* Telstar: with a telnet greeting the page comes at once, without it at 1200 baud */
	{ "teletext.matrixnetwork.co.uk", "", "100", 0, 0, "%s", 1 },           /* TeeFax: teletext, three (hex) digits typed */
};
static const struct service *srv = SERVICES;

static int quit, term, full, reveal;    /* term: the screen's page, else the services' */
static int wide = 1;                    /* the setting: 16 dots a character, else 12 */
static int cw = 16, px0, py0;           /* a character's width; the screen's place in the window */
static uint64_t up_at;                  /* connected since; 0: not */
static const char *fixed_time;          /* VIDEOTEX_TIME=hh:mm:ss (the test's frames): nothing blinks then */
static char service[32];

/* ---------------------------------------------------------------- the screen */
static struct vd V;
static mv_surface_t *atlas;             /* A4: 32 characters a row; 96, the mosaics (64), the separate ones (64); whole, upper, lower halves */
#define NGLYPH 224
static uint8_t have[NGLYPH * 3];
static int phase = 1;                   /* the blinking places seen */
static int cur_x = -1, cur_y;           /* where the cursor is drawn; -1: nowhere */
static int dx0 = SX, dy0 = SY, dx1, dy1;        /* changed, not shown yet, in the window */
static int colours;                     /* the setting: the row of PAL */
static const uint32_t PAL[3][8] = {     /* docs/sketches/o46-videotex-palette.png; black red green yellow blue magenta cyan white */
	{ 0xFF101216u, 0xFFCC4A44u, 0xFF62BE6Cu, 0xFFECD272u, 0xFF3E62CCu, 0xFFC468C0u, 0xFF5CC4CCu, 0xFFECEAE2u },
	{ 0xFF08080Au, 0xFFE63A2Eu, 0xFF40CC50u, 0xFFF6DA3Cu, 0xFF2F55E6u, 0xFFDC50CCu, 0xFF40D0E0u, 0xFFF6F4ECu },
	{ 0xFF000000u, 0xFFFF0000u, 0xFF00FF00u, 0xFFFFFF00u, 0xFF0000FFu, 0xFFFF00FFu, 0xFF00FFFFu, 0xFFFFFFFFu },
};
#define RGB PAL[colours]

static int scr_w(void) { return VD_W * cw; }
static void dirty(int x, int y, int rw, int rh)
{
	if (x < dx0) dx0 = x;
	if (y < dy0) dy0 = y;
	if (x + rw > dx1) dx1 = x + rw;
	if (y + rh > dy1) dy1 = y + rh;
}
static void place(void *ctx, int x, int y, uint32_t l)
{
	mv_surface_t *s = mv_win_surface(w);
	mv_rect_t r = { px0 + x * cw, py0 + y * 20, cw, 20 };
	uint32_t c = VD_CH(l);
	(void)ctx;
	if (!s || !term) return;
	mv_fill(s, &r, RGB[VD_BG(l)]);
	dirty(r.x, r.y, cw, 20);
	if (c == ' ' || ((l & VD_CONCEAL) && !reveal) || ((l & VD_FLASH) && !phase)) return;
	int g = l & VD_MOSAIC ? 96 + (l & VD_SEP ? 64 : 0) + (int)((c & 0x1F) | (c & 0x40) >> 1) : (int)c - 32;
	g += l & VD_TOP ? NGLYPH : l & VD_BOTTOM ? 2 * NGLYPH : 0;
	mv_rect_t from = { g % 32 * cw, g / 32 * 20, cw, 20 };
	if (!have[g]) {
		uint8_t a[16 * 20], b[8 * 20];
		vd_glyph(l, cw, a);
		for (int i = 0; i < cw * 20; i += 2) b[i / 2] = (uint8_t)(a[i] << 4 | a[i + 1]);
		mv_put(atlas, from.x, from.y, b, cw, 20, (uint32_t)cw / 2, MV_FMT_A4);
		have[g] = 1;
	}
	mv_mask(s, r.x, r.y, atlas, &from, RGB[VD_FG(l)]);
}
static void cursor(void)                /* drawn where it is now, when it is to be seen */
{
	int x = V.cursor && phase && up_at ? V.x : -1;
	mv_surface_t *s = mv_win_surface(w);
	if (!term || !s) return;
	if (cur_x >= 0 && (cur_x != x || cur_y != V.y)) place(0, cur_x, cur_y, V.look[cur_y][cur_x]);
	cur_x = x;
	cur_y = V.y;
	if (x < 0) return;
	mv_rect_t r = { px0 + x * cw, py0 + V.y * 20 + 18, cw, 2 };
	mv_fill(s, &r, RGB[7]);
	dirty(r.x, r.y, cw, 2);
}
static void again_places(uint32_t which)        /* the places with one of these bits drawn again; 0: all */
{
	for (int y = 0; y < VD_H; y++)
		for (int x = 0; x < VD_W; x++) if (!which || (V.look[y][x] & which)) place(0, x, y, V.look[y][x]);
}
static void show(void)                  /* what came: to the window */
{
	if (term) {
		vd_show(&V, place, 0);
		cursor();
		if (dx1 > dx0 && dy1 > dy0) {
			mv_rect_t r = { dx0, dy0, dx1 - dx0, dy1 - dy0 };
			mv_win_update(w, &r);
		}
	}
	dx0 = SX;
	dy0 = SY;
	dx1 = dy1 = 0;
}
static void blink(void)
{
	static uint64_t t;
	uint64_t now = mv_time_us();
	if (!term || fixed_time || now < t) return;
	t = now + 500000;
	phase = !phase;
	again_places(VD_FLASH);
	show();
}
static void feed(const uint8_t *b, uint32_t n)
{
	uint32_t p = V.clears;
	vd_feed(&V, b, n);
	if (p != V.clears && reveal) { reveal = 0; again_places(VD_CONCEAL); }
}
static int atlas_new(void)              /* for the width as set */
{
	mv_surface_t *a = mv_surface_new(32 * (wide ? 16 : 12), 21 * 20, MV_FMT_A4, 0);
	if (!a) return 0;
	if (atlas) mv_surface_free(atlas);
	atlas = a;
	cw = wide ? 16 : 12;
	memset(have, 0, sizeof have);
	return 1;
}

/* ---------------------------------------------------------------- the page of the screen */
#define C_PAGE ONL_C_PAGE
#define C_DIM ONL_C_DIM
#define C_SEP TH(0xFFC8CCD4u, TD_SEP)
#define C_ON TH(0xFF288250u, 0xFF6CC88Au)
static int32_t a_lost, d_save;
static uint32_t shown_s = ~0u;

static void foot(void)                  /* the line under the screen: the connection, the keys */
{
	mv_surface_t *s = mv_win_surface(w);
	if (!term || !s) return;
	int32_t x = px0 + 8, y = py0 + SCR_H, e = up_at ? (int32_t)((mv_time_us() - up_at) / 1000000) : 0;
	mv_rect_t r = { px0, y, scr_w(), FOOT }, l = { px0, y, scr_w(), 1 };
	char b[200], t[16];
	shown_s = (uint32_t)e;
	mv_fill(s, &r, C_PAGE);
	mv_fill(s, &l, C_SEP);
	snprintf(t, sizeof t, "%02d:%02d:%02d", (int)(e / 3600 % 100), (int)(e / 60 % 60), (int)(e % 60));
	if (up_at) snprintf(b, sizeof b, "%s, %s", service, fixed_time ? fixed_time : t);
	else snprintf(b, sizeof b, "%s", onl_busy() ? T(11, "connecting…") : T(12, "not connected"));
	uint32_t c = up_at ? C_ON : onl_busy() ? C_DIM : ONL_C_ERR;
	mv_rect_t dot[2] = { { x, y + 12, 6, 4 }, { x + 1, y + 11, 4, 6 } };
	mv_fill(s, &dot[0], c);
	mv_fill(s, &dot[1], c);
	mv_text(s, r11, x + 10, y + 18, b, -1, c);
	int32_t left = x + 10 + mv_text_width(r11, b, -1) + 16;
	const char *h[4] = { "Enter — #", T(13, "Home — start"), srv->again ? T(14, "F5 — again") : 0, cw == 16 ? T(15, "F2 — hidden") : 0 };
	const char *cmd[4] = { 0, srv->home, srv->again, 0 };
	b[0] = 0;
	for (int i = 0; i < 4; i++) {
		if (!h[i]) continue;
		size_t n = strlen(b);
		if (n) n += (size_t)snprintf(b + n, sizeof b - n, "    ");
		n += (size_t)snprintf(b + n, sizeof b - n, "%s", h[i]);
		if (cw == 12 || !cmd[i]) continue;
		n += (size_t)snprintf(b + n, sizeof b - n, " (%s)", cmd[i]);
		if (b[n - 2] == '_') b[n - 2] = '#';
	}
	int32_t tx = px0 + scr_w() - 8 - mv_text_width(r11, b, -1);
	if (tx >= left) mv_text(s, r11, tx, y + 18, b, -1, C_DIM);
	mv_win_update(w, &r);
}
static void term_draw(void)
{
	mv_surface_t *s = mv_win_surface(w);
	if (!s) return;
	mv_ui_draw(u);
	if (full) {                             /* round the screen: black */
		int32_t ch = SCR_H + FOOT;
		mv_rect_t r[4] = { { 0, 0, SX, py0 }, { 0, py0 + ch, SX, SY - py0 - ch }, { 0, py0, px0, ch }, { px0 + scr_w(), py0, SX - px0 - scr_w(), ch } };
		for (int i = 0; i < 4; i++) mv_fill(s, &r[i], RGB[0]);
	}
	cur_x = -1;
	again_places(0);
	show();
	mv_win_update(w, 0);
	foot();
}
static void term_page(void)
{
	struct mv_ui_item it = { .size = sizeof it };
	px0 = full ? (SX - scr_w()) / 2 : 0;
	py0 = full ? (SY - SCR_H - FOOT) / 2 : 0;
	it.kind = MV_UI_OWN; it.x = (int16_t)px0; it.y = (int16_t)py0; it.w = (int16_t)scr_w(); it.h = SCR_H + FOOT;
	mv_ui_add(u, &it);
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
	else onl_page(T(16, "Viewdata services:"));
	menu_set();
}
static void window(void)                /* its size and title by the page */
{
	char b[80];
	if (full && !term) { full = 0; mv_win_fullscreen(w, 0); }
	if (!full) {
		mv_win_resize(w, term ? scr_w() : ONL_W, term ? SCR_H + FOOT : ONL_H);
		if (term) mv_win_move(w, (SX - scr_w()) / 2 - 20, 26);
		else mv_win_move(w, home.x, home.y);
	}
	snprintf(b, sizeof b, term ? "%s — %s" : "%s", T(0, "Videotex"), service);
	mv_win_title(w, b);
	page();
}
static void num_close(void);
static void to_services(void)
{
	num_close();
	onl_stop();
	up_at = 0;
	term = 0;
	onl_say("", 0);
	window();
}

/* ---------------------------------------------------------------- the settings */
static void cfg_line(const char *k, int v)
{
	if (!strcmp(k, "wide")) wide = v != 0;
	if (!strcmp(k, "colours") && v >= 0 && v < 3) colours = v;
}
static void cfg_save(void)
{
	char b[32];
	snprintf(b, sizeof b, "wide %d\ncolours %d\n", wide, colours);
	onl_cfg_write(b);
}

/* ---------------------------------------------------------------- the menu */
enum { A_SERV = 1, A_OFF, A_QUIT, A_COPY, A_PASTE, A_FULL, A_WIDE, A_NARROW, A_SOFT, A_TUBE, A_PURE, A_HOME, A_BACK, A_AGAIN, A_NUMBER, A_REVEAL, A_SAVE, A_HELP, A_ABOUT };
static struct mv_menu_item menu[MV_MENU_ITEMS];
static int nmenu;
static void item(const char *t, uint32_t id, int fl, int lv, uint32_t key, uint32_t mods)
{
	menu[nmenu++] = (struct mv_menu_item){ t, id, (uint16_t)fl, (uint8_t)lv, 0, key, mods, 0, 0 };
}
static void menu_set(void)
{
	int off = term && up_at ? 0 : MV_MENU_OFF, scr = term ? 0 : MV_MENU_OFF;
	nmenu = 0;
	item(T(20, "File"), 90, 0, 0, 0, 0);
	item(T(21, "Services…"), A_SERV, scr, 1, 0x12, MV_MOD_CTRL);            /* Ctrl+O */
	item(T(22, "Disconnect"), A_OFF, off, 1, 0, 0);
	item("", 91, MV_MENU_SEP, 1, 0, 0);
	item(T(24, "Close"), A_QUIT, 0, 1, 0x14, MV_MOD_CTRL);                  /* Ctrl+Q */
	item(T(25, "Edit"), 93, 0, 0, 0, 0);
	item(T(26, "Copy the text"), A_COPY, scr, 1, 0x06, MV_MOD_CTRL);
	item(T(27, "Paste"), A_PASTE, off, 1, 0x19, MV_MOD_CTRL);
	item(T(28, "View"), 94, 0, 0, 0, 0);
	item(T(29, "Full screen"), A_FULL, scr | (full ? MV_MENU_CHECKED : 0), 1, 0x44, 0);
	item("", 95, MV_MENU_SEP, 1, 0, 0);
	item(T(30, "As on a television (16 × 20)"), A_WIDE, wide ? MV_MENU_CHECKED : 0, 1, 0, 0);
	item(T(31, "Narrow characters (12 × 20)"), A_NARROW, wide ? 0 : MV_MENU_CHECKED, 1, 0, 0);
	item("", 100, MV_MENU_SEP, 1, 0, 0);
	item(T(55, "Soft colours"), A_SOFT, colours == 0 ? MV_MENU_CHECKED : 0, 1, 0, 0);
	item(T(56, "The colours of a picture tube"), A_TUBE, colours == 1 ? MV_MENU_CHECKED : 0, 1, 0, 0);
	item(T(57, "Pure colours"), A_PURE, colours == 2 ? MV_MENU_CHECKED : 0, 1, 0, 0);
	item(T(32, "Page"), 96, 0, 0, 0, 0);
	item(T(33, "Start"), A_HOME, srv->home ? off : MV_MENU_OFF, 1, 0x4A, 0);
	item(T(34, "Back"), A_BACK, srv->back ? off : MV_MENU_OFF, 1, 0x50, MV_MOD_ALT);
	item(T(35, "Show again"), A_AGAIN, srv->again ? off : MV_MENU_OFF, 1, 0x3E, 0);
	item(T(36, "Page number…"), A_NUMBER, off, 1, 0x0A, MV_MOD_CTRL);
	item("", 97, MV_MENU_SEP, 1, 0, 0);
	item(T(37, "Show what is hidden"), A_REVEAL, scr | (reveal ? MV_MENU_CHECKED : 0), 1, 0x3B, 0);
	item("", 98, MV_MENU_SEP, 1, 0, 0);
	item(T(38, "Save as a picture…"), A_SAVE, scr, 1, 0x16, MV_MOD_CTRL);
	item(T(39, "Help"), 99, 0, 0, 0, 0);
	item(T(40, "Keys"), A_HELP, 0, 1, 0x3A, 0);
	item(T(41, "About"), A_ABOUT, 0, 1, 0, 0);
	mv_win_menu(w, menu, (uint32_t)nmenu);
}

/* ---------------------------------------------------------------- the keys, the clipboard */
static void say(const char *s) { if (s && up_at) onl_send(s, (uint32_t)strlen(s)); }
static void typed_char(uint32_t c)
{
	uint8_t b;
	if (c == '#' || c == '\n') b = '_';     /* the key # of viewdata */
	else if (c == 0xA3) b = '#';            /* £ */
	else if (c < 32 || c > 126) return;
	else b = (uint8_t)c;
	onl_send(&b, 1);
}
#define CLIP "text/plain;charset=utf-8"
static char paste[2048];
static int npaste, apaste;              /* sent by a few: the server answers each */
static void copy_text(void)
{
	static char b[VD_H * (VD_W * 3 + 1) + 2];
	mv_clip_put(CLIP, b, (uint32_t)vd_text(&V, b, sizeof b));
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
		uint32_t c = (unsigned char)paste[apaste++];
		if (c == 0xC2 && apaste < npaste && (unsigned char)paste[apaste] == 0xA3) { apaste++; c = 0xA3; }
		typed_char(c);
	}
}

/* «Номер страницы…» */
static mv_win_t *nw;
static mv_ui_t *nu;
static int32_t n_f, n_ok, n_no;
static void num_close(void)
{
	if (nu) mv_ui_free(nu);
	if (nw) mv_win_close(nw);
	nu = 0;
	nw = 0;
}
static void num_open(void)
{
	const int32_t aw = 300, ah = 92;
	if (nw || !up_at) return;
	struct mv_win_new n = { sizeof n, T(42, "The page"), MV_WIN_CENTER, MV_WIN_CENTER, aw, ah, MV_WIN_DECOR | MV_WIN_DIALOG, MV_FMT_RGB565, 255, 0, 0 };
	if (!(nw = mv_win_open(&n))) return;
	if (!(nu = mv_ui_new(nw))) { num_close(); return; }
	struct mv_ui_item it = { .size = sizeof it };
	it.kind = MV_UI_LABEL; it.x = 15; it.y = 18; it.w = 130; it.text = T(43, "Page number:");
	mv_ui_add(nu, &it);
	it.kind = MV_UI_FIELD; it.x = 155; it.y = 12; it.w = aw - 170; it.text = ""; it.max = srv->hex ? 3 : 9;
	n_f = mv_ui_add(nu, &it);
	it.kind = MV_UI_BUTTON; it.y = ah - 40; it.x = aw - 15 - 110; it.w = 110; it.max = 0; it.flags = MV_UI_DEFAULT; it.text = T(44, "Go");
	n_ok = mv_ui_add(nu, &it);
	it.x -= 110; it.w = 100; it.flags = MV_UI_CANCEL; it.text = T(205, "Cancel");
	n_no = mv_ui_add(nu, &it);
	mv_ui_focus(nu, n_f);
	mv_ui_draw(nu);
}
static void num_go(void)
{
	char v[16], b[24];
	int n;
	mv_ui_text_get(nu, n_f, v, sizeof v);
	n = (int)strlen(v);
	if (!n || (int)strspn(v, srv->hex ? "0123456789abcdefABCDEF" : "0123456789") != n || (srv->hex && n != 3)) { mv_ui_focus(nu, n_f); return; }
	snprintf(b, sizeof b, srv->go, v);
	num_close();
	say(b);
}
static void num_event(const struct mv_event *ev)        /* its window's event, or 0: a tick */
{
	struct mv_ui_act a = { .size = sizeof a };
	if (ev && ev->type == MV_EV_CLOSE) { num_close(); return; }
	if (mv_ui_event(nu, ev, &a) != 1) return;
	if ((a.what == MV_UI_PRESS && a.id == n_ok) || a.what == MV_UI_ENTER) num_go();
	else if (a.what == MV_UI_PRESS && a.id == n_no) num_close();
}

/* ---------------------------------------------------------------- what the user does */
static void full_set(int on)
{
	if (!term || on == full) return;
	full = on;
	if (mv_win_fullscreen(w, on) < 0) full = !on;
	window();
}
static void wide_set(int on)
{
	if (on == wide) return;
	wide = on;
	if (!atlas_new()) { wide = !on; return; }
	cfg_save();
	if (term) window(); else menu_set();
}
static void colours_set(int k)
{
	if (k == colours) return;
	colours = k;
	cfg_save();
	if (term) term_draw();
	menu_set();
}
static void ended(void)                 /* no connection any more */
{
	onl_stop();
	num_close();
	up_at = 0;
	npaste = 0;
	show();
	foot();
	menu_set();
}
static void lost(void)
{
	const char *b[3] = { T(45, "Again"), T(46, "Services"), T(24, "Close") };
	char t[200];
	snprintf(t, sizeof t, "%s", onl_why());
	ended();
	a_lost = mv_ui_alert(u, service, t, b, 3);
}
static void connect_again(void)
{
	if (onl_start(onl_s[onl_sel].host, onl_s[onl_sel].port) < 0) { to_services(); return; }
	foot();
}
static int save(const char *path)
{
	mv_surface_t *t = mv_surface_new(scr_w(), SCR_H, MV_FMT_RGB565, 0);
	mv_rect_t r = { px0, py0, scr_w(), SCR_H };
	int bad = -1;
	if (!t) return bad;
	mv_copy(t, 0, 0, mv_win_surface(w), &r);
	bad = mv_image_save(t, path);
	mv_surface_free(t);
	return bad;
}
static void act(uint32_t id)
{
	static const char *const ok[] = { "OK" };
	switch (id) {
	case A_SERV: to_services(); break;
	case A_OFF: ended(); break;
	case A_QUIT: quit = 1; break;
	case A_COPY: copy_text(); break;
	case A_PASTE: paste_take(); break;
	case A_FULL: full_set(!full); break;
	case A_WIDE: wide_set(1); break;
	case A_NARROW: wide_set(0); break;
	case A_SOFT: case A_TUBE: case A_PURE: colours_set((int)(id - A_SOFT)); break;
	case A_HOME: say(srv->home); break;
	case A_BACK: say(srv->back); break;
	case A_AGAIN: say(srv->again); break;
	case A_NUMBER: num_open(); break;
	case A_REVEAL: reveal = !reveal; again_places(VD_CONCEAL); show(); menu_set(); break;
	case A_SAVE: {
		struct mv_ui_file f = { sizeof f, MV_UI_FILE_SAVE, 0, "/disk/Pictures/videotex.png", "PNG\tpng" };
		int32_t d = mv_ui_file(u, &f);
		if (d > 0) d_save = d;
		break;
	}
	case A_HELP:
		mv_ui_alert(u, T(40, "Keys"), T(47, "Enter or #: the key # of the service, the next page. A digit: a line of the page's menu. * number #: that page (Ctrl+G). *#: back (Alt+Left). TeeFax is teletext: there the three digits of a page are typed as they are. The letters are English in any layout."), ok, 1);
		break;
	case A_ABOUT: {
		const char *const what[] = { T(48, "A terminal of viewdata, the network pages"), T(49, "of the 1970s – 80s on a television"), 0 };
		const char *const more[] = { T(52, "Characters of the SAA5050 from Bedstead by Ben Harris and others"), 0 };
		mv_about_show(&(struct mv_about){ .title = T(41, "About"), .name = T(0, "Videotex"), .version = T(53, "Version %s"), .what = what, .more = more });
		break;
	}
	}
}
static uint32_t last_key;
static void key_down(const struct mv_event *e)
{
	uint32_t k = e->key, m = e->mods;
	const char *s = 0;
	last_key = k;
	if (m & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI)) return;
	switch (k) {
	case 0x43: if (full) full_set(0); break;        /* F10: back to the window with its menu, as the system does */
	case 0x28: case 0x58: s = "_"; break;
	case 0x2A: case 0x50: s = "\x08"; break;
	case 0x4F: s = "\x09"; break;
	case 0x51: s = "\x0A"; break;
	case 0x52: s = "\x0B"; break;
	}
	say(s);
}
static void typed(const struct mv_event *e)     /* a character; another alphabet's: the English one of the key (as in «Плазма») */
{
	static const char lo[] = "abcdefghijklmnopqrstuvwxyz1234567890", hi[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()";
	static const char lp[] = " -=[]\\\\;'`,./", hp[] = " _+{}||:\"~<>?";
	uint32_t c = e->ch, k = last_key;
	int sh = (e->mods & MV_MOD_SHIFT) != 0;
	if ((e->mods & (MV_MOD_CTRL | MV_MOD_ALT | MV_MOD_GUI)) || !up_at) return;
	if (c > 126 && c != 0xA3) {
		if (k >= 0x04 && k <= 0x27) c = (uint8_t)(sh ? hi : lo)[k - 4];
		else if (k >= 0x2C && k <= 0x38) c = (uint8_t)(sh ? hp : lp)[k - 0x2C];
		else return;
	}
	if (c >= 32) typed_char(c);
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
		if (a->value == 0) connect_again();
		else if (a->value == 1) to_services();          /* «Закрыть»: the question; the screen stays */
	} else if (a->what == MV_UI_ANSWER && a->id == d_save) {
		char p[260];
		d_save = 0;
		if (a->value == 0 && mv_ui_file_path(u, p, sizeof p) > 0 && save(p) < 0) {
			static const char *const ok[] = { "OK" };
			mv_ui_alert(u, T(0, "Videotex"), T(54, "The picture was not saved"), ok, 1);
		}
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
		srv = SERVICES;
		for (unsigned i = 1; i < sizeof SERVICES / sizeof SERVICES[0]; i++) if (!strcmp(SERVICES[i].host, onl_n.host)) srv = &SERVICES[i];
		up_at = mv_time_us();
		reveal = 0;
		vd_init(&V);
		if (!term) { term = 1; window(); } else { menu_set(); show(); foot(); }
		say(srv->hello);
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
	if (up_at && (uint32_t)((mv_time_us() - up_at) / 1000000) != shown_s) foot();
}
static void fonts(void)
{
	th_font(&r11, 0, 11, 0);
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
}
static uint32_t due(void)
{
	uint32_t t = mv_ui_timeout(u), d = onl_dw ? mv_ui_timeout(onl_du) : nw ? mv_ui_timeout(nu) : MV_FOREVER;
	if (d < t) t = d;
	if (term && !fixed_time && t > 100000) t = 100000;
	return onl_busy() && t > 20000 ? 20000 : t;
}
int main(void)
{
	l10n_cat = mv_cat_open("videotex");
	onl_add("NXtel", "nx.nxtel.org", 23280, T(60, "The ZX Spectrum Next community"), 0);
	onl_add("Telstar", "glasstty.com", 6502, T(61, "News, weather, articles"), 0);
	onl_add("TeeFax", "teletext.matrixnetwork.co.uk", 6502, T(62, "Teletext kept by enthusiasts"), 0);
	onl_add("CCl4", "fish.ccl4.org", 23, T(63, "A board of 1986; humour for adults; a guest: Guest"), 0);
	onl_cfg_read(cfg_line);
	fixed_time = mv_getenv("VIDEOTEX_TIME");
	th_take();
	fonts();
	vd_init(&V);
	struct mv_win_new n = { sizeof n, T(0, "Videotex"), MV_WIN_CENTER, MV_WIN_CENTER, ONL_W, ONL_H, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	if (!atlas_new() || !(w = mv_win_open(&n))) return 1;
	mv_win_rect(w, 0, &home);
	page();
	struct mv_event ev = { .size = sizeof ev };
	struct mv_ui_act a = { .size = sizeof a };
	while (!quit) {
		int got = mv_event(&ev, due()) == 1;
		if (th_new()) { fonts(); if (term) term_draw(); else onl_draw(); }
		net();
		blink();
		if (!got) {
			if (mv_ui_event(u, 0, &a) == 1) action(&a);
			if (onl_dw && onl_dlg_event(0)) cfg_save();
			if (nw) num_event(0);
			continue;
		}
		if (onl_dw && ev.win == onl_dw) { if (onl_dlg_event(&ev)) cfg_save(); continue; }
		if (nw && ev.win == nw) { num_event(&ev); continue; }
		if (ev.win == w) {
			if (ev.type == MV_EV_CLOSE) { quit = 1; continue; }
			if (ev.type == MV_EV_MENU) { act(ev.key); continue; }
			if (ev.type == MV_EV_RESIZE) { page(); continue; }
			if (!term && onl_event(&ev)) { if (onl_busy()) cfg_save(); continue; }
			if (term && ev.type == MV_EV_KEY_DOWN) { key_down(&ev); continue; }
			if (term && ev.type == MV_EV_CHAR) { typed(&ev); continue; }
		}
		if (mv_ui_event(u, &ev, &a) == 1) action(&a);
	}
	num_close();
	onl_stop();
	return 0;
}
