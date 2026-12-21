/* Н3.3 n33audius: Audius.mvx (sketch n3-audius.png) in the emulator, its ZiFi32 dialling srv.py on the PC (the API
 * base by AUDIUS_API from /disk/api.txt), on the fonts' disk in Russian. The mode in /disk/mode.txt:
 * - "main" (--zifi --zifi-state 1): a1 the popular of the week (the covers in); F10 →: m1 «Вид», →: m2
 *   «Воспроизведение», → Enter: «О программе» (its frame: o31about); ↓ ↓ Enter: the 3rd played, 120 frames
 *   from it (the list in each; f2 «Подключение…» the 8th), a2 (the bar, the ▶ row);
 *   Space: paused; T: f1 the month's list loading (srv.py: 1.5 s); T T: the week asked, F2 the search asked while
 *   it is in flight (one list's ask keeps another's; the week's comes after the search's: « » then on in b1); F2, "lumen" Enter: b1 found; F3: c1 the genres; ↓ Enter: c2 the genre's list; Esc; F1, A: d1 the
 *   artist's tracks; F11: e1 full screen; F11: a3 the window again; Ctrl+W.
 * - "nonet" (--zifi --zifi-state 2: not joined): g1 «Нет сети»; "none" (no ZiFi32): g2 «Нет ZiFi32».
 * Shots: the whole screen (EMU SHOTS), AUDSHOT <name> lines (n33check.py). */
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
	quiet(150);
}
static void type(const char *t)
{
	for (; *t; t++) {
		char c = *t;
		if (c >= 'a' && c <= 'z') key(c - 'a' + 4, 0);
		else if (c == '\n') key(40, 0);
	}
}
static int titled(const char *t, int ms)
{
	for (int k = 0; k < ms / 10; k++) { if (__mv_wm_titled(t)) return 1; quiet(10); }
	return 0;
}
/* The screen still: its grab (without the top bar's clock, the bar's place and meters: they move while it plays) the
 * same for 2 s (a cover's decoding: ~0.8 s with nothing new on the screen), grabbed every 200 ms. The made-up API answers at the PC's pace, emulated time runs faster: the covers, the lists
 * come in at no fixed time. 0: not still after max_ms. */
static mv_surface_t *grab;
static uint32_t screen_sum(void)        /* every 3rd row, 2 pixels at a time (the 68000: ~0.1 s) */
{
	struct mv_surface_info si = { .size = sizeof si };
	uint32_t h = 0;
	if (!grab || mv_screen_grab(grab, 0, 0, 0, 0) || mv_surface_info(grab, &si)) return 0;
	const uint8_t *p = mv_surface_lock(grab);
	if (!p) return 0;
	for (int y = 25; y < 600; y += 3) {
		const uint32_t *r = (const uint32_t *)(p + (uint32_t)y * si.stride);
		for (int x = 0; x < 400; x++) {
			int px = 2 * x;
			if (y >= 470 && y < 520 && px >= 640) break;                  /* the meters */
			if (y >= 526 && y < 550 && px >= 94 && px < 740) continue;    /* the place */
			h = (h << 5 | h >> 27) + r[x];
		}
	}
	mv_surface_unlock(grab);
	return h | 1;
}
static uint32_t rect_sum(int x0, int y0, int w, int h)   /* the screen inside a rect (О16: «За неделю») */
{
	struct mv_surface_info si = { .size = sizeof si };
	uint32_t s = 0;
	if (!grab || mv_screen_grab(grab, 0, 0, 0, 0) || mv_surface_info(grab, &si)) return 0;
	const uint8_t *p = mv_surface_lock(grab);
	if (!p) return 0;
	for (int y = y0; y < y0 + h; y++)
		for (int x = x0; x < x0 + w; x++) s = (s << 5 | s >> 27) + ((const uint16_t *)(p + (uint32_t)y * si.stride))[x];
	mv_surface_unlock(grab);
	return s | 1;
}
static int settle(int max_ms)
{
	uint32_t was = 0;
	int same = 0;
	for (int t = 0; t < max_ms; t += 200) {
		uint32_t h = screen_sum();
		same = h && h == was ? same + 1 : 0;
		if (same >= 10) return 1;
		was = h;
		quiet(200);
	}
	return 0;
}
static void shot(const char *name, int wait_ms)   /* wait_ms > 0: at least that, then still (to 60 s); < 0: just -wait_ms */
{
	point(799, 599);
	if (wait_ms < 0) quiet(-wait_ms);
	else {
		quiet(wait_ms);
		char w[64];
		snprintf(w, sizeof w, "%s: the screen still", name);
		check(w, settle(60000), 1);
	}
	say("AUDSHOT %s\n", name);
	say("EMU SHOTS 1 %s\n", name);
	quiet(300);
}
static int read_file(const char *p, char *b, int n)
{
	int32_t fd = mv_open(p, MV_O_RDONLY, 0), r = 0;
	if (fd >= 0) { r = mv_read(fd, b, (uint32_t)n - 1); mv_close(fd); }
	b[r > 0 ? r : 0] = 0;
	for (char *c = b; *c; c++) if (*c == '\n') *c = 0;
	return fd >= 0;
}

int32_t k_init_task(void *arg)
{
	(void)arg;
	char mode[16], port[16], env[80];
	check("the fs task starts", __mv_fs_start(), 0);
	read_file("/disk/mode.txt", mode, sizeof mode);
	read_file("/disk/api.txt", port, sizeof port);
	int z = strcmp(mode, "none") != 0, main_ = !strcmp(mode, "main");
	check("the snd task starts", __mv_snd_start(), 0);
	check("the net task starts", __mv_net_start(), 0);
	__mv_wm_no_cursor = 1;
	check("the wm task starts", __mv_wm_start(), 0);
	quiet(40);
	mv_font_open(0, 13, 0); mv_font_open(0, 13, MV_FONT_BOLD); mv_font_open(0, 12, 0);
	mv_font_open(0, 15, MV_FONT_BOLD); mv_font_open(0, 14, MV_FONT_BOLD);
	check("the desktop on", __mv_wm_desktop(1), 0);
	grab = mv_surface_new(800, 600, MV_FMT_RGB565, 0);
	quiet(100);
	if (main_) {
		struct mv_net_status ns = { .size = sizeof ns };
		int up = 0;
		for (int k = 0; k < 2000 && !up; k++) { up = mv_net_status(&ns) == 0 && (ns.joined >> MV_NET_ESP32 & 1); if (!up) quiet(10); }
		check("ZiFi32 found, joined", up, 1);
	} else if (z) quiet(1500);
	snprintf(env, sizeof env, "AUDIUS_API=http://127.0.0.1:%s/v1", port);
	const char *av[] = { "Audius.mvx", 0 }, *ev[] = { env, 0 };
	struct mv_exec x = { sizeof x, "/disk/Programs/Audius.mvx", av, ev, "/disk", { -1, -1, -1 }, MV_EXEC_DETACH, MV_PRI_NORMAL, { 0 } };
	mv_tid_t app = mv_exec(&x);
	check("Audius.mvx: «Audius — Популярное»", titled("Audius — Популярное", 3000), 1);
	if (!main_) {
		shot(z ? "g1" : "g2", 2500);
		goto close;
	}
	shot("a1", 1000);                       /* the list and its covers */
	key(67, 0); key(79, 0);                 /* F10, →: «Вид» */
	shot("m1", 300);
	key(79, 0);                             /* →: «Воспроизведение» */
	shot("m2", 300);
	key(79, 0); key(40, 0);                 /* →: «Справка», Enter: «О программе» */
	check("Справка → «О программе»", titled("О программе", 2000), 1);
	quiet(300);
	key(41, 0);
	point(799, 599);
	key(81, 0); key(81, 0);
	say("EMU SHOTS 120 fl\n");             /* 2.4 s from Enter: «Подключение…», then it plays (ui built anew twice) */
	key(40, 0);                             /* ↓ ↓ Enter: the 3rd played */
	quiet(2600);
	say("AUDSERIES fl 120\n");             /* n33check: the list in each (no blank window, OS-API 82); fl 8: f2 */
	shot("a2", 3000);
	key(44, 0);                             /* Space: paused (the made-up stream's end would come at the PC's pace) */
	quiet(300);
	key(23, 0);                             /* T: the month */
	shot("f1", -60);                        /* «Загрузка списка…» */
	quiet(300); key(23, 0);                 /* all time (the same key twice at once would be one) */
	quiet(300); key(23, 0);                 /* the week again: asked while the month's is in flight (srv.py) */
	quiet(300);
	key(59, 0);                             /* F2 */
	check("F2: «Audius — Поиск»", titled("Audius — Поиск", 2000), 1);
	type("lumen\n");
	shot("b1", 1000);
	key(60, 0);                             /* F3 */
	check("F3: «Audius — Жанры»", titled("Audius — Жанры", 2000), 1);
	key(81, 0);
	shot("c1", 500);
	key(40, 0);                             /* Enter: Электроника */
	check("Enter: «Audius — Электроника»", titled("Audius — Электроника", 2000), 1);
	shot("c2", 1000);
	key(41, 0);                             /* Esc: the grid */
	check("Esc: «Audius — Жанры»", titled("Audius — Жанры", 2000), 1);
	key(58, 0);                             /* F1 */
	check("F1: «Audius — Популярное»", titled("Audius — Популярное", 2000), 1);
	key(81, 0); key(81, 0);                 /* ↓ ↓: the 3rd */
	key(4, 0);                              /* A: the selected row's artist */
	check("A: «Audius — Тихая гавань»", titled("Audius — Тихая гавань", 2000), 1);
	shot("d1", 1000);
	key(41, 0);
	key(68, 0);                             /* F11 */
	shot("e1", 1000);
	key(68, 0);                             /* F11: the window again */
	shot("a3", 1500);
	{       /* О16 (the user, the board): «За неделю» opened, nothing picked, two clicks on the tabs' empty strip: the
		 * tabs took the focus and their strip (the window's width) was drawn over the drop-down: it vanished */
		uint32_t was = rect_sum(642, 58, 144, 20);
		point(710, 68); say("EMU MOUSE 0 0 1 0\n"); quiet(40); say("EMU MOUSE 0 0 0 0\n"); quiet(400);   /* opened */
		for (int k = 0; k < 2; k++) { point(420, 70); say("EMU MOUSE 0 0 1 0\n"); quiet(40); say("EMU MOUSE 0 0 0 0\n"); quiet(400); }
		point(799, 599); quiet(300);
		check("«За неделю» still there after two clicks on the tabs' strip, closed (ui got the menu's 0)", rect_sum(642, 58, 144, 20) == was, 1);
		point(710, 68); say("EMU MOUSE 0 0 1 0\n"); quiet(40); say("EMU MOUSE 0 0 0 0\n"); quiet(400);
		point(700, 118); say("EMU MOUSE 0 0 1 0\n"); quiet(40); say("EMU MOUSE 0 0 0 0\n"); quiet(400);   /* «За месяц» */
		point(799, 599);
		check("the drop-down's row by the mouse: «Audius» asks the month", settle(60000) && rect_sum(642, 58, 144, 20) != was, 1);
	}
close:
	key(26, 224);                           /* Ctrl+W */
	for (int k = 0; k < 300 && __mv_alive(app); k++) quiet(10);
	check("Ctrl+W: the program ended", __mv_alive(app), 0);
	__mv_wm_quit(0);
	check("snd ends", __mv_snd_quit(), 0);
	check("net ends", __mv_net_quit(), 0);
	say("N33AUDIUS END %d WRONG\n", bad);
	__mv_fs_quit();
	quiet(60);
	return bad;
}
