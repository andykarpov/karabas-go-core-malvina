/* Н2.3 n23play: Play.mvx («Проигрыватель», sketch n23-play.png) with the ZiFi32 of the emulator (src/emu/zifi32.c),
 * the net task running, on the fonts' disk in Russian with /disk/Snd of mkfiles.py (c.mod, r.m3u, s.mp3, t.xm, u.it).
 * mode "zifi" (--zifi --zifi-state 1): the sound taken by the test: Snd/s.mp3 «занят» (z0), given back, Space: played (z1: the ID3 name, the spectrum, MP3 · KB); PgDn t.xm by the
 * module's tracker (z2: its name, the volume off); PgDn u.it (z3: «IT не играет»); r.m3u opened (MV_EV_OPEN): the
 * list under the player (z4), PgDn PgDn: its radio line (z5: on the air, the buffer); Ctrl+L «Открыть адрес» (z6),
 * an address typed, Enter: the radio of it, the address in /System/Settings/play.cfg; Ctrl+L again: the recent one in its
 * field and list (z7), Esc; Ctrl+W. mode "none" (no ZiFi32): s.mp3 (n1: «нужен ZiFi32»); PgUp c.mod played by
 * micromod (the window 242 high, its title); Ctrl+W. Frames against ref/ (n23check.py). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "exec.h"
#include "dos.h"
#include "gfx.h"
#include "wm.h"
#include "snd.h"
#include "net.h"
#include "wmsrv.h"
#include "../kernel/kernel.h"
#include "mv/hw.h"

void __mv_kdebug(const char *s);
int32_t __mv_fs_start(void);
mv_err_t __mv_fs_quit(void);
int32_t __mv_snd_start(void);
mv_err_t __mv_snd_quit(void);
int32_t __mv_net_start(void);
mv_err_t __mv_net_quit(void);
int __mv_alive(mv_tid_t id);
extern int32_t __mv_wm_pointer[2];
extern int __mv_wm_no_cursor;
extern hw_win_t __mv_wm_hw[8];
int __mv_wm_titled(const char *t);
static int bad;
static void say(const char *f, ...)
{
	char b[400];
	va_list ap;
	va_start(ap, f);
	vsnprintf(b, sizeof b, f, ap);
	va_end(ap);
	__mv_kdebug(b);
}
static void check(const char *what, long got, long want)
{
	say("%-72s %10ld %10ld  %s\n", what, got, want, got == want ? "ok" : "WRONG");
	if (got != want) bad++;
}
static void quiet(int ms) { mv_sleep_us((uint32_t)ms * 1000); }
static void point(int x, int y)
{
	say("EMU MOUSE %d %d 0 0\n", x - (int)__mv_wm_pointer[0], y - (int)__mv_wm_pointer[1]);
	for (int k = 0; k < 500 && (__mv_wm_pointer[0] != x || __mv_wm_pointer[1] != y); k++) quiet(1);
	quiet(40);
}
static void key(int k, int mod)         /* a HID key, with a modifier (224 Ctrl, 225 Shift) or 0 */
{
	if (mod) say("EMU KEYS %d %d %du %du\n", mod, k, k, mod);
	else say("EMU KEYS %d %du\n", k, k);
	quiet(120);
}
static void type(const char *t)
{
	for (; *t; t++) {
		char c = *t;
		if (c >= 'a' && c <= 'z') key(c - 'a' + 4, 0);
		else if (c >= '1' && c <= '9') key(c - '1' + 30, 0);
		else if (c == '0') key(39, 0);
		else if (c == '/') key(56, 0);
		else if (c == '.') key(55, 0);
		else if (c == ':') key(51, 225);
		else if (c == '\n') key(40, 0);
	}
}
static int wx, wy, ww, wh_;             /* a window's content: where, how big */
static int win_of(int w)                /* the window w wide (with its frame) */
{
	for (int k = 0; k < 7; k++)
		if ((__mv_wm_hw[k].ctrl & 1) && __mv_wm_hw[k].w == w) {
			wx = __mv_wm_hw[k].x + 1; wy = __mv_wm_hw[k].y + 25; ww = w - 2; wh_ = __mv_wm_hw[k].h - 26;
			return 1;
		}
	return 0;
}
#define PLAY_W (418 + 2)
#define ADDR_W (440 + 2)
static int titled(const char *t)
{
	for (int k = 0; k < 300; k++) { if (__mv_wm_titled(t)) return 1; quiet(10); }
	return 0;
}
static int high(int h)                  /* the player's window h high (its content), within 3 s */
{
	for (int k = 0; k < 300; k++) { if (win_of(PLAY_W) && wh_ == h) return 1; quiet(10); }
	return 0;
}
static void shot(const char *name, int w, int moving)   /* moving: its time line changes, blanked by n23check.py */
{
	point(790, 590);
	quiet(600);
	win_of(w);
	say("PLAYSHOT %s %d %d %d %d %d\n", name, wx, wy, ww, wh_, moving);
	say("EMU SHOTS 1 %s\n", name);
	quiet(300);
}
static int read_file(const char *p, char *b, int n)
{
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), r = 0;
	if (fd >= 0) { r = mv_read(fd, b, (uint32_t)n - 1); mv_close(fd); }
	b[r > 0 ? r : 0] = 0;
	return fd >= 0;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	char mode[16], b[300];
	check("the fs task starts", __mv_fs_start(), 0);
	read_file("/disk/mode.txt", mode, sizeof mode);
	for (char *c = mode; *c; c++) if (*c == '\n') *c = 0;
	int z = !strcmp(mode, "zifi");
	check("the snd task starts", __mv_snd_start(), 0);
	check("the net task starts", __mv_net_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0);
	mv_font_open(0, 11, 0); mv_font_open(0, 11, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	quiet(100);
	if (z) {
		struct mv_net_status ns = { .size = sizeof ns };
		int up = 0;
		for (int k = 0; k < 2000 && !up; k++) { up = mv_net_status(&ns) == 0 && (ns.joined >> MV_NET_ESP32 & 1); if (!up) quiet(10); }
		check("ZiFi32 found, joined", up, 1);
	}

	int32_t q = -1;                         /* Н2.4: the sound taken here: the player says «занят», then ▶ plays */
	if (z) check("the test takes the ZiFi32's sound", (q = mv_net_play(MV_PLAY_RADIO, "http://radio.example/busy", 0)) >= 0, 1);
	const char *av[] = { "Play.mvx", "Snd/s.mp3", 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Play.mvx", av, 0, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	mv_tid_t app = mv_exec(&x);
	check("Play.mvx Snd/s.mp3: its window 242 high", high(242), 1);
	check("  titled Проигрыватель — s.mp3", titled("Проигрыватель — s.mp3"), 1);
	if (!z) {
		quiet(1000);
		shot("n1", PLAY_W, 0);              /* «нужен ZiFi32» */
		key(75, 0);                         /* PgUp: c.mod, by micromod */
		check("PgUp: Проигрыватель — c.mod", titled("Проигрыватель — c.mod"), 1);
		check("  the window 242 high", high(242), 1);
		quiet(1500);
		shot("n2", PLAY_W, 1);              /* played: its channels */
		goto close;
	}
	quiet(1000);
	shot("z0", PLAY_W, 0);                  /* «Звук ZiFi32 занят» */
	check("the test gives the sound back", mv_close(q), 0);
	key(44, 0);                             /* Space: ▶ again */
	quiet(2500);
	shot("z1", PLAY_W, 1);                  /* the box gone, the meters drawn (the board: the box stayed under them) */
	key(78, 0);                             /* PgDn: t.xm */
	check("PgDn: Проигрыватель — t.xm", titled("Проигрыватель — t.xm"), 1);
	quiet(600);                             /* the model's song: 2 s */
	shot("z2", PLAY_W, 1);
	key(78, 0);                             /* PgDn: u.it */
	check("PgDn: Проигрыватель — u.it", titled("Проигрыватель — u.it"), 1);
	quiet(500);
	shot("z3", PLAY_W, 0);
	key(78, 0);                             /* PgDn: v.ogg (Н2.4: its length from the file: 0:20, not 0:02) */
	check("PgDn: Проигрыватель — v.ogg", titled("Проигрыватель — v.ogg"), 1);
	quiet(1500);
	key(44, 0);                             /* Space: paused, the time line still: 0:01 of 0:20 */
	quiet(300);
	shot("z8", PLAY_W, 0);

	check("r.m3u opened (MV_EV_OPEN)", mv_app_open("/disk/Programs/Play.mvx", "/disk/Snd/r.m3u") >= 0, 1);
	check("  Проигрыватель — r.m3u (1 из 3)", titled("Проигрыватель — r.m3u (1 из 3)"), 1);
	check("  the window 242 + 132 high", high(242 + 132), 1);
	quiet(2000);
	shot("z4", PLAY_W, 1);
	key(78, 0);
	key(78, 0);                             /* PgDn PgDn: the radio */
	check("PgDn PgDn: Проигрыватель — r.m3u (3 из 3)", titled("Проигрыватель — r.m3u (3 из 3)"), 1);
	quiet(3000);
	shot("z5", PLAY_W, 1);

	key(15, 224);                           /* Ctrl+L */
	int d = 0;
	for (int k = 0; k < 300 && !(d = win_of(ADDR_W)); k++) quiet(10);
	check("Ctrl+L: «Открыть адрес»", d, 1);
	quiet(300);
	shot("z6", ADDR_W, 0);
	key(42, 0);                             /* Backspace: the field empty (its text all chosen) */
	type("http://radio.example/jazz\n");
	for (int k = 0; k < 300 && win_of(ADDR_W); k++) quiet(10);
	check("  Enter: the dialog gone", win_of(ADDR_W), 0);
	check("  Проигрыватель — http://radio.example/jazz", titled("Проигрыватель — http://radio.example/jazz"), 1);
	read_file("/disk/System/Settings/play.cfg", b, sizeof b);
	check("  /System/Settings/play.cfg: url http://radio.example/jazz", !strcmp(b, "url http://radio.example/jazz\n"), 1);
	quiet(2000);
	key(15, 224);                           /* Ctrl+L: the recent address */
	for (int k = 0; k < 300 && !(d = win_of(ADDR_W)); k++) quiet(10);
	check("Ctrl+L again", d, 1);
	quiet(300);
	shot("z7", ADDR_W, 0);
	key(41, 0);                             /* Esc */
	for (int k = 0; k < 300 && win_of(ADDR_W); k++) quiet(10);
	check("  Esc: the dialog gone", win_of(ADDR_W), 0);

close:
	key(26, 224);                           /* Ctrl+W */
	for (int k = 0; k < 300 && win_of(PLAY_W); k++) quiet(10);
	check("Ctrl+W: the window gone", win_of(PLAY_W), 0);
	quiet(500);
	check("  the program ended", __mv_alive(app), 0);
	__mv_wm_quit(0);
	check("snd ends", __mv_snd_quit(), 0);
	check("net ends", __mv_net_quit(), 0);
	say("N23PLAY END %d WRONG\n", bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
