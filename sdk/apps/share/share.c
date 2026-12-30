/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* Malvina OS: /disk/Programs/Share.mvx, «Общий доступ» (О70.1, the approved sketch docs/sketches/o70-share.png): the card SD2 as a folder of
 * the home network (SMB). The server runs in the ZiFi32 (smbelf.S: third_party/samba-server-0f9e9f3), a task of this program answers its file
 * requests (sharecore.c); the window only looks at what it does, so an open menu or alert never holds the server. Guests only, no password.
 * It starts by the button, not by itself; the window closed: stopped. The texts: English, the catalog "share". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "ui.h"
#include "net.h"
#include "theme.h"
#include "locale.h"
#include "l10n.h"
#include "about.h"
#include "sharecore.h"

static mv_catalog_t *l10n_cat;
extern const uint8_t smb_elf[], smb_elf_end[];

#define CW 498                          /* the content (the sketch's window 500 x 340) */
#define CH 314
#define VX 130                          /* the values' column */
#define VW (CW - VX - 18)
#define BAR_Y 156                       /* the progress bar */
#define BAR_H 14
#define ROOT "/sd2"
#define NAME "SD2"                      /* the folder's name in the network */
#define C_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define C_SEP TH(0xFFD6DAE0u, TD_SEP)
#define C_TXT TH(0xFF1E2228u, TD_TXT)
#define C_DIM TH(0xFF606874u, TD_DIM)
#define C_GOOD TH(0xFF288250u, 0xFF6CC88Au)
#define C_WARN TH(0xFFB47814u, 0xFFE6B45Au)
#define C_BAD TH(0xFFB4342Cu, 0xFFF08078u)
#define C_GREY TH(0xFF969CA6u, TD_OFF)

static mv_win_t *w;
static mv_ui_t *u;
static mv_surface_t *os;
static mv_font_t *r12, *r13, *b13;
static int quit;
static int32_t e_go, e_stop, e_bar, e_ro;

/* ---------------------------------------------------------------- the server's task */
enum { S_OFF, S_START, S_ON, S_STOP };
static volatile int state;
static volatile int stop;
static volatile int32_t why;            /* MV_E*: why it is off, 0 */
static mv_tid_t tid;
static uint8_t rq[SH_REQ] __attribute__((aligned(4))), an[SH_ANS] __attribute__((aligned(4)));
static struct mv_volume vol;            /* its free room may take seconds the first time: asked by a task */
static volatile int vol_known;

static void vol_look(void)
{
	struct mv_volume v = { .size = sizeof v };
	int32_t r = mv_volume_info(2, &v);
	mv_forbid();
	vol = v;
	if (r) vol.flags = 0;
	mv_permit();
	vol_known++;
}
static int32_t vol_task(void *arg) { (void)arg; vol_look(); return 0; }
static int32_t serve(void *arg)
{
	(void)arg;
	vol_look();                             /* the server waits 5 s for it, not more */
	int32_t r = vol.flags & MV_VOL_PRESENT ? 0 : MV_ENOMEDIUM;
	for (int k = 0; !r && !stop && k < 100; k++) {          /* just stopped: the module joins the network again */
		struct mv_net_status s = { .size = sizeof s };
		if (mv_net_status(&s) || !(s.modules >> MV_NET_ESP32 & 1) || s.joined >> MV_NET_ESP32 & 1) break;
		mv_sleep_us(100000);
	}
	int32_t fd = r ? r : stop ? MV_EINTR : mv_net_module(smb_elf, (uint32_t)(smb_elf_end - smb_elf), NAME);
	if (fd >= 0) {
		struct mv_locale_cfg lc = { .size = sizeof lc };        /* a clock in local time: the zone is only for those outside */
		sh_zone = mv_locale_get(&lc) == 0 && lc.rtc == MV_RTC_LOCAL ? lc.tz : 0;
		sh_start(ROOT);
		if (!stop) state = S_ON;
		for (;;) {
			uint32_t n = 0;
			r = stop ? 0 : mv_net_module_next(fd, rq, sizeof rq, 200);
			if (r == MV_ETIMEDOUT || (r == MV_EINTR && !stop)) continue;
			if (r <= 0) break;
			int s = sh_answer(rq, (uint32_t)r, an, &n);
			if ((r = mv_net_module_reply(fd, (uint32_t)s, an, n)) != 0) break;
		}
		if (!r && !stop) r = MV_ECONNRESET;     /* it ended by itself */
		mv_close(fd);
		sh_end();
		vol_look();
	} else r = fd;
	why = stop ? 0 : r;
	state = S_OFF;
	return 0;
}
static void go(void)
{
	int32_t code;
	if (state == S_STOP) return;
	if (state != S_OFF) {
		int was = state;
		stop = 1;
		state = S_STOP;
		if (was == S_START) mv_signal(tid, MV_SIG_BREAK);
		return;
	}
	if (tid > 0) mv_task_wait(tid, &code, 1000000);
	stop = 0;
	why = 0;
	state = S_START;
	struct mv_spawn sp = { sizeof sp, serve, 0, 12288, MV_PRI_NORMAL, { 0 }, "share server" };
	tid = mv_task_spawn(&sp);
	if (tid <= 0) { tid = 0; why = MV_ENOMEM; state = S_OFF; }
}

/* ---------------------------------------------------------------- the settings: share.cfg, "readonly 1" */
static char cfg[60];
static void cfg_read(void)
{
	char b[64];
	struct mv_stat st = { .size = sizeof st };
	snprintf(cfg, sizeof cfg, "%s/share.cfg", mv_stat("/sd2/malvina", &st) == 0 ? "/sd2/malvina/Settings" : "/disk/System/Settings");
	int32_t fd = mv_open(cfg, MV_O_RDONLY, 0), n = fd < 0 ? 0 : mv_read(fd, b, sizeof b - 1);
	if (fd >= 0) mv_close(fd);
	b[n > 0 ? n : 0] = 0;
	sh_readonly = !strncmp(b, "readonly 1", 10);
}
static void cfg_write(void)
{
	char b[64], dir[60];
	strcpy(dir, cfg);
	*strrchr(dir, '/') = 0;
	mv_mkdir(dir, 0755);
	int32_t fd = mv_open(cfg, MV_O_WRONLY | MV_O_CREAT | MV_O_TRUNC, 0644);
	if (fd < 0) return;
	mv_write(fd, b, (uint32_t)snprintf(b, sizeof b, "readonly %d\n", sh_readonly));
	mv_close(fd);
}

/* ---------------------------------------------------------------- the texts */
static struct mv_net_status net;
static const char *addr(char *b, size_t n)
{
	uint32_t ip = net.ip[MV_NET_ESP32];
	snprintf(b, n, "%lu.%lu.%lu.%lu", (unsigned long)(ip >> 24), (unsigned long)(ip >> 16 & 255), (unsigned long)(ip >> 8 & 255), (unsigned long)(ip & 255));
	return b;
}
static const char *address(char *b, size_t n, int win)
{
	char a[20];
	snprintf(b, n, win ? "\\\\%s\\" NAME : "smb://%s/" NAME, addr(a, sizeof a));
	return b;
}
static const char *num(char *b, size_t n, uint64_t v)           /* 1.7 GB, 214 KB */
{
	uint32_t k = (uint32_t)((v + 1023) >> 10), t;
	if (v < 1024) snprintf(b, n, T(20, "%lu\xC2\xA0" "B"), (unsigned long)v);
	else if (k < 1024) snprintf(b, n, T(21, "%lu\xC2\xA0" "KB"), (unsigned long)k);
	else if (k < 1024 * 1024) { t = (k * 10 + 512) >> 10; snprintf(b, n, T(22, "%lu.%lu\xC2\xA0" "MB"), (unsigned long)(t / 10), (unsigned long)(t % 10)); }
	else { t = ((k >> 10) * 10 + 512) >> 10; snprintf(b, n, T(23, "%lu.%lu\xC2\xA0" "GB"), (unsigned long)(t / 10), (unsigned long)(t % 10)); }
	return b;
}
static int has(void) { return (net.modules >> MV_NET_ESP32 & 1) != 0; }
static int joined(void) { return (net.joined >> MV_NET_ESP32 & 1) != 0; }
static const char *reason(void)
{
	switch (why) {
	case MV_ENODEV: return T(40, "The ZiFi32 does not answer.");
	case MV_ENETDOWN: case MV_EHOSTUNREACH: return T(41, "The ZiFi32 is not in a network: Settings, Network.");
	case MV_EBUSY: return T(42, "The ZiFi32 is busy: a radio or a tune plays through it.");
	case MV_ENOEXEC: return T(43, "The ZiFi32 did not take the server: a newer firmware is needed.");
	case MV_ENOMEDIUM: return T(44, "There is no card in SD2.");
	case MV_ENOMEM: return T(45, "Not enough memory.");
	case MV_ECONNRESET: return T(46, "The server stopped by itself: the ZiFi32 started again.");
	}
	return T(47, "The server does not start.");
}

/* ---------------------------------------------------------------- drawing */
static void fill(int32_t x, int32_t y, int32_t cw, int32_t ch, uint32_t c) { mv_rect_t r = { x, y, cw, ch }; mv_fill(os, &r, c); }
static void line(int k, const char *lab, const char *v, int bold)
{
	int32_t y = 72 + 24 * k;
	mv_font_t *f = bold ? b13 : r13;
	mv_text(os, r12, 16, y, lab, -1, C_DIM);
	mv_text(os, f, VX, y, v, mv_text_fit(f, v, -1, VW), C_TXT);
}
static int bar_on;
/* whole: the first time, a new look. Else only what is around the elements is copied: a copy over them wiped them until mv_ui_draw, and the
 * button and the tick blinked with every answer (the board, 2026-12-28) */
static void draw(int whole)
{
	char b[400], a[40], c[40];
	int st = state, bar = 0, k = 1;
	int32_t part = 0;
	uint32_t dot;
	const char *s;
	fill(0, 0, CW, CH, C_PAGE);
	if (st == S_ON) { dot = C_GOOD; s = T(1, "On"); }
	else if (st == S_START) { dot = C_WARN; s = T(2, "Starting: a few seconds…"); }
	else if (st == S_STOP) { dot = C_WARN; s = T(3, "Stopping…"); }
	else if (!has()) { dot = C_WARN; s = T(4, "The ZiFi32 module is needed"); }
	else { dot = why ? C_BAD : C_GREY; s = T(6, "Off"); }
	fill(16, 19, 9, 9, dot);
	mv_text(os, b13, 34, 28, s, -1, C_TXT);
	fill(16, 48, CW - 32, 1, C_SEP);
	struct mv_volume v;
	mv_forbid();
	v = vol;
	mv_permit();
	if (!vol_known) snprintf(b, sizeof b, "SD2");
	else if (!(v.flags & MV_VOL_PRESENT)) snprintf(b, sizeof b, "%s", T(44, "There is no card in SD2."));
	else snprintf(b, sizeof b, T(10, "SD2, %s free of %s"), num(a, sizeof a, v.free_bytes), num(c, sizeof c, v.total_bytes));
	line(0, T(11, "Disk:"), b, 0);
	if (st == S_ON) {
		line(k++, T(12, "Windows:"), address(b, sizeof b, 1), 1);
		line(k++, T(13, "Linux, macOS:"), address(b, sizeof b, 0), 1);
		static struct sh_info i;
		mv_forbid();
		i = sh_info;
		mv_permit();
		if (i.failed) {
			line(k, T(14, "Last:"), i.failed == MV_ENOSPC ? T(48, "No room on the card.") : i.failed == MV_EACCES ? T(49, "The card is write-protected.")
			     : i.failed == MV_ENOMEDIUM || i.failed == MV_ESTALE ? T(44, "There is no card in SD2.") : T(50, "The card gave an error."), 0);
		} else if (i.going) {
			line(k, i.what == SH_WRITE ? T(15, "Being written:") : T(16, "Being read:"), i.name, 0);
			if (i.size) {
				uint32_t got = i.got < i.size ? i.got : i.size;
				bar = 1;
				part = (int32_t)(got / (i.size / 1000 + 1));
				snprintf(b, sizeof b, T(17, "%s of %s"), num(a, sizeof a, got), num(c, sizeof c, i.size));
			} else num(b, sizeof b, i.got);
			mv_text(os, r12, VX, 72 + 24 * k + (bar ? 40 : 20), b, -1, C_DIM);
		} else if (i.what) {
			switch (i.what) {
			case SH_READ: snprintf(b, sizeof b, T(30, "read: %s, %s"), i.name, num(a, sizeof a, i.got)); break;
			case SH_WRITE: snprintf(b, sizeof b, T(31, "written: %s, %s"), i.name, num(a, sizeof a, i.got)); break;
			case SH_DELETED: snprintf(b, sizeof b, T(32, "deleted: %s"), i.name); break;
			case SH_MADE: snprintf(b, sizeof b, T(33, "a folder made: %s"), i.name); break;
			default: snprintf(b, sizeof b, T(34, "renamed to %s"), i.name);
			}
			line(k, T(14, "Last:"), b, 0);
		} else line(k, T(14, "Last:"), T(35, "nobody has come yet"), 0);
	} else {
		if (!has()) snprintf(b, sizeof b, "%s", net.modules & 1u << MV_NET_ESP8266 ? T(24, "no ZiFi32; the ESP8266 cannot do it") : T(25, "no ZiFi32"));
		else if (!joined()) snprintf(b, sizeof b, "%s", st == S_START ? T(26, "ZiFi32, joining the network") : T(27, "ZiFi32, not in a network"));
		else snprintf(b, sizeof b, "ZiFi32, %s", addr(a, sizeof a));
		line(k++, T(18, "Module:"), b, 0);
		if (why && st == S_OFF) mv_text(os, r12, 16, 72 + 24 * k, reason(), -1, C_BAD);
	}
	fill(0, CH - 62, CW, 1, C_SEP);
	mv_text(os, r12, 16, CH - 40, T(28, "No password: the disk is open to all in your network while the server is on."), -1, C_DIM);
	mv_text(os, r12, 16, CH - 20, T(29, "Close the window to stop the server."), -1, C_DIM);
	mv_surface_t *t = mv_win_surface(w);
	if (t && whole) mv_copy(t, 0, 0, os, 0);
	else if (t) {
		const mv_rect_t r[] = { { 0, 0, CW - 140, 50 }, { 0, 50, CW, BAR_Y - 50 }, { 0, BAR_Y, CW, BAR_H }, { 0, BAR_Y + BAR_H, CW, CH - 98 - BAR_Y - BAR_H } };
		for (int n = 0; n < 4; n++) if (n != 2 || !bar) mv_copy(t, r[n].x, r[n].y, os, &r[n]);
	}
	if (bar) mv_ui_set(u, e_bar, part);
	if (bar != bar_on) { mv_ui_show(u, e_bar, bar); bar_on = bar; }
	if (whole) mv_ui_draw(u);
	mv_win_update(w, 0);
}

/* ---------------------------------------------------------------- the menu, the elements */
enum { A_GO = 1, A_QUIT, A_WIN, A_SMB, A_HELP, A_ABOUT };
static const char *go_text(void) { return state == S_OFF ? T(7, "Turn on") : T(8, "Stop"); }
static int go_off(void) { return state == S_STOP || (state == S_OFF && !has()); }
static void menu_set(void)
{
	static struct mv_menu_item m[12];
	int n = 0;
	#define ITEM(t_, id_, fl_, lv_, key_, mods_) m[n++] = (struct mv_menu_item){ t_, id_, (uint16_t)(fl_), lv_, 0, key_, mods_, 0, 0 }
	ITEM(T(60, "File"), 90, 0, 0, 0, 0);
	ITEM(go_text(), A_GO, go_off() ? MV_MENU_OFF : 0, 1, 0, 0);
	ITEM("", 91, MV_MENU_SEP, 1, 0, 0);
	ITEM(T(61, "Close"), A_QUIT, 0, 1, 0x14, MV_MOD_CTRL);
	ITEM(T(62, "Edit"), 92, 0, 0, 0, 0);
	ITEM(T(63, "Copy the address for Windows"), A_WIN, state == S_ON ? 0 : MV_MENU_OFF, 1, 0x06, MV_MOD_CTRL);
	ITEM(T(64, "Copy the address for Linux, macOS"), A_SMB, state == S_ON ? 0 : MV_MENU_OFF, 1, 0, 0);
	ITEM(T(65, "Help"), 93, 0, 0, 0, 0);
	ITEM(T(66, "How to connect"), A_HELP, 0, 1, 0x3A, 0);
	ITEM(T(67, "About"), A_ABOUT, 0, 1, 0, 0);
	#undef ITEM
	mv_win_menu(w, m, (uint32_t)n);
}
static void states(void)                /* not built again: an open alert stays */
{
	mv_ui_show(u, e_go, state == S_OFF);
	mv_ui_show(u, e_stop, state != S_OFF);
	mv_ui_enable(u, e_go, !go_off());
	mv_ui_enable(u, e_stop, !go_off());
	menu_set();
}
static void build(void)
{
	if (u) mv_ui_free(u);
	u = mv_ui_new(w);
	if (!u) { quit = 1; return; }
	struct mv_ui_item it[] = {
		{ sizeof it[0], MV_UI_OWN, 0, 0, 0, CW, CH, 0, 0, 0, "", 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_DEFAULT, CW - 136, 11, 120, 0, 0, 0, 0, T(7, "Turn on"), 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_BUTTON, MV_UI_HIDDEN, CW - 136, 11, 120, 0, 0, 0, 0, T(8, "Stop"), 0, 0, 0, 0, 0 },
		{ sizeof it[0], MV_UI_PROGRESS, MV_UI_HIDDEN, VX, BAR_Y, VW, BAR_H, 0, 0, 0, "", 0, 0, 1000, 0, 0 },
		{ sizeof it[0], MV_UI_CHECK, 0, 16, CH - 94, CW - 32, 0, 0, 0, 0, T(9, "Read only: nothing can be changed from the network"), 0, sh_readonly, 0, 0, 0 },
	};
	int32_t own, *ids[] = { &own, &e_go, &e_stop, &e_bar, &e_ro };
	for (unsigned i = 0; i < 5; i++) *ids[i] = mv_ui_add(u, &it[i]);
	bar_on = 0;
	states();
}
static void copy(int win)
{
	char b[60];
	address(b, sizeof b, win);
	mv_clip_put("text/plain;charset=utf-8", b, (uint32_t)strlen(b));
}
static void act(uint32_t id)
{
	switch (id) {
	case A_GO: go(); break;
	case A_QUIT: quit = 1; break;
	case A_WIN: copy(1); break;
	case A_SMB: copy(0); break;
	case A_HELP: {
		const char *const what[] = { T(70, "On a PC of the same network type the address from this window:"), T(71, "Windows: in the address bar of the Explorer;"),
			T(72, "Linux, macOS: in the file manager, as a server's address."), T(73, "A name and a password are not needed."), 0 };
		const char *const more[] = { T(76, "Windows 11 Pro does not let guests in. As the administrator in PowerShell:"), "Set-SmbClientConfiguration -EnableInsecureGuestLogons $true",
			"Set-SmbClientConfiguration -RequireSecuritySignature $false", T(77, "Copy from one PC at a time."),
			T(78, "Names with letters that DOS had not are shown with ~ and four signs."), 0 };
		mv_about_show(&(struct mv_about){ .title = T(65, "Help"), .name = T(66, "How to connect"), .what = what, .more = more,
			.tail = T(79, "All of the card is seen, the settings of the programs in malvina too.") });
		break;
	}
	case A_ABOUT: {
		const char *const what[] = { T(68, "The card SD2 as a folder of the home network"), 0 };
		const char *const more[] = { T(74, "The server: SAMBA-Server by Alex Korochinskiy, MIT"), T(75, "with libsmb2 by Ronnie Sahlberg, LGPL 2.1"), 0 };
		mv_about_show(&(struct mv_about){ .title = T(67, "About"), .name = T(0, "File Sharing"), .version = T(69, "Version %s"), .what = what, .more = more });
		break;
	}
	}
}
static void fonts(void)
{
	th_font(&r12, 0, 12, 0);
	th_font(&r13, 0, 13, 0);
	th_font(&b13, 0, 13, MV_FONT_BOLD);
}
static void net_look(void) { net = (struct mv_net_status){ .size = sizeof net }; mv_net_status(&net); }
int main(void)
{
	l10n_cat = mv_cat_open("share");
	th_take();
	fonts();
	struct mv_win_new n = { sizeof n, T(0, "File Sharing"), MV_WIN_CENTER, MV_WIN_CENTER, CW, CH, MV_WIN_DECOR, MV_FMT_RGB565, 255, 0, 0 };
	os = mv_surface_new(CW, CH, MV_FMT_RGB565, 0);
	if (!os || !(w = mv_win_open(&n))) return 1;
	cfg_read();
	net_look();
	build();
	if (!quit) draw(1);
	struct mv_spawn sp = { sizeof sp, vol_task, 0, 4096, MV_PRI_NORMAL, { 0 }, "share disk" };
	mv_tid_t vt = mv_task_spawn(&sp);
	struct mv_event ev = { .size = sizeof ev };
	struct mv_ui_act a = { .size = sizeof a };
	uint32_t shown = 0, looked = 0;
	int was = state, was_has = has(), was_vol = 0;
	while (!quit) {
		uint32_t t = mv_ui_timeout(u);
		int got = mv_event(&ev, t < 200000 ? t : 200000) == 1, redraw = 0;
		uint32_t now = (uint32_t)(mv_time_us() / 1000);
		if (th_new()) { fonts(); build(); redraw = 2; }
		if (now - looked > 1000) {              /* the module may come later, its address may change */
			uint32_t ip = net.ip[MV_NET_ESP32], j = net.joined;
			looked = now;
			net_look();
			if (!redraw) redraw = ip != net.ip[MV_NET_ESP32] || j != net.joined;
		}
		if (state != was || has() != was_has) {
			was = state;
			was_has = has();
			states();
			if (!redraw) redraw = 1;
		}
		if (sh_count != shown || vol_known != was_vol) { shown = sh_count; was_vol = vol_known; if (!redraw) redraw = 1; }
		if (quit) break;
		if (redraw) draw(redraw == 2);
		if (got && ev.win == w) {
			if (ev.type == MV_EV_CLOSE) { quit = 1; continue; }
			if (ev.type == MV_EV_MENU) { act(ev.key); continue; }
		}
		if (mv_ui_event(u, got ? &ev : 0, &a) != 1) continue;
		if ((a.id == e_go || a.id == e_stop) && a.what == MV_UI_PRESS) go();
		else if (a.id == e_ro && a.what == MV_UI_CHANGE) { sh_readonly = a.value != 0; cfg_write(); }
	}
	int32_t code;
	if (state == S_START || state == S_ON) go();
	if (tid > 0) mv_task_wait(tid, &code, 30000000);
	if (vt > 0) mv_task_wait(vt, &code, 30000000);
	mv_ui_free(u);
	mv_win_close(w);
	return 0;
}
